// The player's disc from a file, on a computer (host-disc.h): what kit/copy/disc.js, cd.js, gcm.js, cso.js and chd.js
// are to the page, carried into C for an ISO, a GameCube disc (GCM), a BIN, a .cue with the files beside it, a CSO or
// a ZSO, and a CHD, so the game is given the same sectors, byte for byte, as in the browser. What a packed file's pieces
// are packed with is undone by host-unpack.c. It's built only for a computer, and only for a console whose games come on
// discs.
//
// The game's side is disc.c, unchanged: it says which sectors it wants, pauses partway through its frame when it can't
// go on without them, and is given them here, where the page would fetch them.

// the system's own calls for a file bigger than 2 GB, which plain C11 leaves out
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "host-disc.h"
#include "host.h"
#include "host-unpack.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// what the page calls, by name (disc.c)
void dp_disc(int disc_kind, uint32_t count, uint32_t second_layer);
void dp_disc_track(int number, int type, uint32_t first, uint32_t pregap, uint32_t count);
uint32_t dp_disc_wanted(void);
uint32_t dp_disc_wanted_lba(void);
uint8_t *dp_disc_buffer(void);
void dp_disc_have(void);

// --- a CD's sectors as its drive reads them (kit/copy/cd.js) -------------------------------------------------------

#define RAW 2352
#define DATA 2048
// how many sectors a disc's first track starts after 00:00:00: two seconds' worth
#define LEAD 150
// how many sectors a single-layer DVD holds: a disc with more has two layers
#define DVD_LAYER 2295104u

static const uint8_t SYNC[12] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };
static uint8_t bcd(uint32_t n) { return (uint8_t)((n / 10) << 4 | n % 10); }
// a sector's address as minutes, seconds and frames, 75 frames a second, in BCD as its header holds it
static void msf(uint32_t lba, uint8_t *to) {
  uint32_t at = lba + LEAD;
  to[0] = bcd(at / 4500);
  to[1] = bcd(at / 75 % 60);
  to[2] = bcd(at % 75);
}

// the EDC's table, a CRC of 32 bits with its polynomial reversed, and the ECC's two, sums in the field of 256 the code
// works in, made the first time one is needed
static uint32_t EDC[256];
static uint8_t ECC_F[256], ECC_B[256];
static int tables_made;
static void make_tables(void) {
  if (tables_made) return;
  for (uint32_t i = 0; i < 256; i++) {
    uint32_t edc = i;
    for (int bit = 0; bit < 8; bit++) edc = (edc >> 1) ^ (edc & 1 ? 0xD8018001u : 0);
    EDC[i] = edc;
    uint32_t j = (i << 1) ^ (i & 0x80 ? 0x11D : 0);
    ECC_F[i] = (uint8_t)j;
    ECC_B[(i ^ j) & 0xFF] = (uint8_t)i;
  }
  tables_made = 1;
}
static void put_edc(uint8_t *sector, int from, int to, int at) {
  uint32_t edc = 0;
  for (int i = from; i < to; i++) edc = (edc >> 8) ^ EDC[(edc ^ sector[i]) & 0xFF];
  sector[at] = (uint8_t)edc;
  sector[at + 1] = (uint8_t)(edc >> 8);
  sector[at + 2] = (uint8_t)(edc >> 16);
  sector[at + 3] = (uint8_t)(edc >> 24);
}
// one layer of ECC over the 2340 bytes after the sync, into `at`: P is 86 columns of 24, Q 52 diagonals of 43
static void ecc_layer(uint8_t *sector, int majors, int minors, int major_step, int minor_step, int at) {
  int size = majors * minors;
  for (int major = 0; major < majors; major++) {
    int index = (major >> 1) * major_step + (major & 1);
    uint8_t a = 0, b = 0;
    for (int minor = 0; minor < minors; minor++) {
      uint8_t byte = sector[12 + index];
      index += minor_step;
      if (index >= size) index -= size;
      a ^= byte;
      b ^= byte;
      a = ECC_F[a];
    }
    a = ECC_B[ECC_F[a] ^ b];
    sector[at + major] = a;
    sector[at + major + majors] = a ^ b;
  }
}
static void put_ecc(uint8_t *sector) {
  ecc_layer(sector, 86, 24, 2, 86, 0x81C);
  ecc_layer(sector, 52, 43, 86, 88, 0x8C8);
}
// Makes the parts of data sector `lba` that a copy keeping only its data leaves out: its sync, its header, a Mode 2
// sector's subheader, twice, its EDC and its ECC. The data is already in place: from byte 16 in Mode 1, from byte 24
// in Mode 2. `form` is 1 or 2, for Mode 2.
static void make_sector(uint8_t *s, uint32_t lba, int mode, int form) {
  make_tables();
  memcpy(s, SYNC, 12);
  msf(lba, s + 12);
  s[15] = (uint8_t)mode;
  if (mode == 1) {
    put_edc(s, 0, 0x810, 0x810);
    memset(s + 0x814, 0, 8);
    put_ecc(s);
    return;
  }
  // data of Form 1, or of Form 2
  const uint8_t subheader[4] = { 0, 0, (uint8_t)(form == 2 ? 0x28 : 0x08), 0 };
  memcpy(s + 16, subheader, 4);
  memcpy(s + 20, subheader, 4);
  if (form == 2) {
    put_edc(s, 16, 0x92C, 0x92C);
    return;
  }
  put_edc(s, 16, 0x818, 0x818);
  // Mode 2's ECC is worked out with the header as zeros, as the header isn't part of what it guards
  uint8_t header[4];
  memcpy(header, s + 12, 4);
  memset(s + 12, 0, 4);
  put_ecc(s);
  memcpy(s + 12, header, 4);
}

// what a compressed copy keeps of a CD sector's sync and ECC, made again from the rest (makeSyncAndEcc, cd.js)
static void make_sync_and_ecc(uint8_t *s) {
  make_tables();
  memcpy(s, SYNC, 12);
  if (s[15] == 2) {
    uint8_t header[4];
    memcpy(header, s + 12, 4);
    memset(s + 12, 0, 4);
    put_ecc(s);
    memcpy(s + 12, header, 4);
  } else put_ecc(s);
}

// --- the disc's files ----------------------------------------------------------------------------------------------

#define PATH_MOST 4096
#define FILES_MOST 99
#define TRACKS_MOST 99
// what a disc's sectors are read from when its file is a CSO, a ZSO or a CHD: the bytes it holds, unpacked
#define PACKED (-1)

typedef struct {
  FILE *file;
  uint64_t size;
  char *path;
} disc_file;

// `count` sectors from `lba`, kept `size` bytes each, the first from byte `at` of a file or of what a packed one holds,
// and each `stride` bytes after the one before, as a CHD keeps a CD's frames with their subchannel between them
typedef struct {
  uint32_t lba, count, size, stride;
  int file, swap, type;
  uint64_t at;
} extent;

static struct {
  int open, kind;
  uint32_t sectors, layer_break;
  kit_track tracks[TRACKS_MOST];
  extent extents[TRACKS_MOST];
  int track_count, extent_count;
  disc_file files[FILES_MOST];
  int file_count;
} disc;

static int went_wrong(const char *what, const char *path, int reason) {
  kit_host_said(what, path, reason);
  return -1;
}

static int seek_to(FILE *file, uint64_t at) {
#if defined(_WIN32)
  return _fseeki64(file, (long long)at, SEEK_SET) == 0;
#else
  return fseeko(file, (off_t)at, SEEK_SET) == 0;
#endif
}
// the file at `path`, kept open, and which of the disc's it is, or -1
static int open_file(const char *path) {
  if (disc.file_count == FILES_MOST) return went_wrong("The disc has more files than a disc has tracks", path, 0);
  size_t length = strlen(path);
  char *kept = malloc(length + 1);
  if (!kept) return went_wrong("There's no memory to open the disc", path, 0);
  memcpy(kept, path, length + 1);
  FILE *file = fopen(path, "rb");
  if (!file) {
    int reason = errno;
    free(kept);
    return went_wrong("Can't read the disc", path, reason);
  }
  long long size = -1;
#if defined(_WIN32)
  if (_fseeki64(file, 0, SEEK_END) == 0) size = _ftelli64(file);
#else
  if (fseeko(file, 0, SEEK_END) == 0) size = (long long)ftello(file);
#endif
  if (size < 0) {
    int reason = errno;
    fclose(file);
    free(kept);
    return went_wrong("Can't tell how big the disc's file is", path, reason);
  }
  disc.files[disc.file_count].file = file;
  disc.files[disc.file_count].size = (uint64_t)size;
  disc.files[disc.file_count].path = kept;
  return disc.file_count++;
}
// `length` bytes of a file from byte `at`, with zeros for what's past its end, as the page's reader gives fewer there,
// and in `*got` how many the file had. 0 when it can't be read, which is said.
static int file_read(int which, uint64_t at, uint8_t *to, size_t length, size_t *got) {
  disc_file *f = &disc.files[which];
  memset(to, 0, length);
  *got = 0;
  if (at >= f->size) return 1;
  size_t there = f->size - at < length ? (size_t)(f->size - at) : length;
  if (!seek_to(f->file, at) || fread(to, 1, there, f->file) != there) {
    went_wrong("Can't read the disc", f->path, errno);
    return 0;
  }
  *got = there;
  return 1;
}

static int packed_read(uint64_t at, uint8_t *to, size_t length);
static uint64_t packed_size(void);
static void packed_close(void);

// what a disc's sectors are read from: one of its files, or what a packed one holds (PACKED), with zeros past its end
static int read_at(int which, uint64_t at, uint8_t *to, size_t length) {
  size_t got;
  return which == PACKED ? packed_read(at, to, length) : file_read(which, at, to, length, &got);
}
static uint64_t size_of(int which) { return which == PACKED ? packed_size() : disc.files[which].size; }

void kit_host_disc_close(void) {
  packed_close();
  for (int i = 0; i < disc.file_count; i++) {
    fclose(disc.files[i].file);
    free(disc.files[i].path);
  }
  memset(&disc, 0, sizeof disc);
}

static void add_track(int number, int type, uint32_t start, uint32_t pregap, uint32_t count) {
  kit_track *t = &disc.tracks[disc.track_count++];
  t->number = (uint8_t)number;
  t->type = (uint8_t)type;
  t->first = start + pregap;
  t->pregap = pregap;
  t->sectors = count;
}
static void add_extent(uint32_t lba, uint32_t count, uint32_t size, int file, uint64_t at, uint32_t stride, int swap, int type) {
  extent *e = &disc.extents[disc.extent_count++];
  e->lba = lba;
  e->count = count;
  e->size = size;
  e->stride = stride;
  e->file = file;
  e->at = at;
  e->swap = swap;
  e->type = type;
}
// a CD is as long as its last track's end, its lead-out
static void cd_done(void) {
  const kit_track *last = &disc.tracks[disc.track_count - 1];
  disc.kind = KIT_DISC_CD;
  disc.sectors = last->first + last->sectors;
  disc.layer_break = 0;
}

static int has(const uint8_t *bytes, size_t size, size_t at, const char *words) {
  size_t n = strlen(words);
  return at + n <= size && memcmp(bytes + at, words, n) == 0;
}
// numbers kept highest byte first, as a CHD keeps them, and lowest first, as a CSO does
static uint32_t be16(const uint8_t *b) { return (uint32_t)b[0] << 8 | b[1]; }
static uint32_t be32(const uint8_t *b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }
static uint64_t be48(const uint8_t *b) { return (uint64_t)be16(b) << 32 | be32(b + 2); }
static uint64_t be64(const uint8_t *b) { return (uint64_t)be32(b) << 32 | be32(b + 4); }
static uint32_t le32(const uint8_t *b) { return (uint32_t)b[3] << 24 | (uint32_t)b[2] << 16 | (uint32_t)b[1] << 8 | b[0]; }
static uint64_t le64(const uint8_t *b) { return (uint64_t)le32(b + 4) << 32 | le32(b); }

// --- an ISO, or a BIN ----------------------------------------------------------------------------------------------

// a disc in 2048-byte sectors: a CD kept as its data only, or a DVD, in a file or in what a packed one holds
static int sector_disc(int file, const char *path) {
  uint64_t count = size_of(file) / DATA;
  if (count > 0xFFFFFFFFu) return went_wrong("The disc has more sectors than a disc can", path, 0);
  uint32_t sectors = (uint32_t)count;
  uint8_t volume[DATA], sector[DATA];
  if (!read_at(file, 16 * (uint64_t)DATA, volume, DATA)) return -1;
  // whose disc it is, with the spaces before it left out
  const uint8_t *system = volume + 8;
  size_t length = 32;
  while (length && (*system == ' ' || (*system >= '\t' && *system <= '\r'))) system++, length--;
  // a DVD has the UDF's marks after its volume, as every PlayStation 2 DVD does; a UMD is read as a DVD is
  int dvd = sectors > 400000 || has(system, length, 0, "PSP");
  for (uint32_t lba = 17; !dvd && lba < 32; lba++) {
    if (!read_at(file, lba * (uint64_t)DATA, sector, DATA)) return -1;
    if (has(sector, DATA, 1, "BEA01") || has(sector, DATA, 1, "NSR0")) dvd = 1;
    else if (!has(sector, DATA, 1, "CD001") && !has(sector, DATA, 1, "TEA01") && !has(sector, DATA, 1, "BOOT2") && !has(sector, DATA, 1, "CDW02")) break;
  }
  if (!dvd) {
    // a CD kept as its data only: a PlayStation's in Mode 2 Form 1, any other in Mode 1
    int type = has(system, length, 0, "PLAYSTATION") ? KIT_TRACK_MODE2 : KIT_TRACK_MODE1;
    add_track(1, type, 0, 0, sectors);
    add_extent(0, sectors, DATA, file, 0, DATA, 0, type);
    cd_done();
    return 1;
  }
  // two layers: the first's volume ends where the second's volume descriptor is, 16 sectors on
  uint32_t layer_break = 0;
  if (sectors > DVD_LAYER) {
    uint32_t volume_sectors = (uint32_t)volume[80] | (uint32_t)volume[81] << 8 | (uint32_t)volume[82] << 16 | (uint32_t)volume[83] << 24;
    if (volume_sectors > 16 && volume_sectors < sectors) {
      if (!read_at(file, (uint64_t)volume_sectors * DATA, sector, DATA)) return -1;
      if (has(sector, DATA, 1, "CD001")) layer_break = volume_sectors - 16;
    }
  }
  disc.kind = KIT_DISC_DVD;
  disc.sectors = sectors;
  disc.layer_break = layer_break;
  add_track(1, KIT_TRACK_MODE1, 0, 0, sectors);
  add_extent(0, sectors, DATA, file, 0, DATA, 0, KIT_TRACK_MODE1);
  return 1;
}

// --- a .cue and the files it names ---------------------------------------------------------------------------------

// the sectors of a .cue's kinds of track, as its file keeps them, and what kind of track each is
static const struct { const char *name; uint32_t size; int type; } CUE_TRACKS[] = {
  { "MODE1/2048", 2048, KIT_TRACK_MODE1 }, { "MODE1/2352", 2352, KIT_TRACK_MODE1 }, { "MODE2/2048", 2048, KIT_TRACK_MODE2 }, { "MODE2/2324", 2324, KIT_TRACK_MODE2 },
  { "MODE2/2336", 2336, KIT_TRACK_MODE2 }, { "MODE2/2352", 2352, KIT_TRACK_MODE2 }, { "CDI/2336", 2336, KIT_TRACK_MODE2 }, { "CDI/2352", 2352, KIT_TRACK_MODE2 }, { "AUDIO", 2352, KIT_TRACK_AUDIO },
};
// a .cue's own picture of the disc before its files are measured
typedef struct {
  int number, type, has0, has1;
  uint32_t size, index0, index1, pregap, postgap;
} cue_track;
typedef struct {
  char name[PATH_MOST];
  int swap, first, count;
} cue_file;

static int is_space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
static char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
// whether `word`, `length` long, is `name` whatever its capitals
static int is_word(const char *word, size_t length, const char *name) {
  if (strlen(name) != length) return 0;
  for (size_t i = 0; i < length; i++) if (upper(word[i]) != name[i]) return 0;
  return 1;
}
// a time as a .cue writes it, minutes:seconds:frames, as sectors
static uint32_t cue_time(const char *words) {
  uint32_t part[3] = { 0, 0, 0 };
  for (int i = 0; i < 3; i++) {
    while (*words >= '0' && *words <= '9') part[i] = part[i] * 10 + (uint32_t)(*words++ - '0');
    if (*words == ':') words++;
  }
  return (part[0] * 60 + part[1]) * 75 + part[2];
}
// the start of the next word, and its length
static const char *word_at(const char *at, size_t *length) {
  while (is_space(*at)) at++;
  const char *end = at;
  while (*end && !is_space(*end)) end++;
  *length = (size_t)(end - at);
  return at;
}

// Whether a .cue may name this file: one beside it or in a folder beside it, by a path that never leaves the .cue's
// own folder. A .cue is a file a player was given, and what it names is opened and read, so a path from the top of the
// computer, one that climbs out with "..", or one with a drive's letter is refused, whatever it would have reached.
static int stays_beside(const char *name) {
  if (!name[0] || name[0] == '/' || name[0] == '\\') return 0;
  for (const char *part = name; *part;) {
    const char *end = part;
    while (*end && *end != '/' && *end != '\\') end++;
    if (end - part == 2 && part[0] == '.' && part[1] == '.') return 0;
    // a colon is a drive's letter, or another stream of a file, or a device, on Windows
    for (const char *c = part; c < end; c++) if (*c == ':') return 0;
    part = *end ? end + 1 : end;
  }
  return 1;
}

// whether these bytes, a file's first, are a .cue's words
static int looks_like_cue(const uint8_t *head, size_t size) {
  if (size > 4096) size = 4096;
  int file = 0, track = 0;
  for (size_t i = 0; i < size; i++) if (head[i] <= 0x08 || (head[i] >= 0x0E && head[i] <= 0x1F)) return 0;
  for (size_t at = 0; at < size;) {
    size_t end = at;
    while (end < size && head[end] != '\n' && head[end] != '\r') end++;
    size_t word = at;
    while (word < end && is_space((char)head[word])) word++;
    size_t stop = word;
    while (stop < end && !is_space((char)head[stop])) stop++;
    // FILE and then something, TRACK and then a number
    if (stop < end && is_word((const char *)head + word, stop - word, "FILE")) file = 1;
    if (stop < end && is_word((const char *)head + word, stop - word, "TRACK")) {
      while (stop < end && is_space((char)head[stop])) stop++;
      if (stop < end && head[stop] >= '0' && head[stop] <= '9') track = 1;
    }
    at = end + 1;
  }
  return file && track;
}

static int cue_disc(const char *path, int cue) {
  uint64_t size = disc.files[cue].size;
  size_t length = size > 0x100000 ? 0x100000 : (size_t)size;
  char *words = malloc(length + 1);
  cue_file *files = calloc(FILES_MOST, sizeof *files);
  cue_track *tracks = calloc(TRACKS_MOST, sizeof *tracks);
  int file_count = 0, track_count = 0, result = -1;
  cue_file *file = NULL;
  cue_track *current = NULL;
  if (!words || !files || !tracks) {
    went_wrong("There's no memory to read the .cue", path, 0);
    goto done;
  }
  if (!read_at(cue, 0, (uint8_t *)words, length)) goto done;
  words[length] = 0;
  // a zero in the middle would end it early: a .cue is words, and looks_like_cue found none in its first
  for (size_t i = 0; i < length; i++) if (!words[i]) words[i] = ' ';

  for (char *line = words; line && *line;) {
    char *end = line;
    while (*end && *end != '\n') end++;
    char *next = *end ? end + 1 : NULL;
    if (end > line && end[-1] == '\r') end--;
    *end = 0;
    size_t command_length;
    const char *command = word_at(line, &command_length), *rest = command + command_length;
    while (is_space(*rest)) rest++;
    if (is_word(command, command_length, "FILE")) {
      // its name, in quotes or one word, and how its bytes are kept
      const char *name = rest, *name_end;
      if (*name == '"') {
        name_end = strchr(++name, '"');
        if (!name_end) name_end = name + strlen(name);
        rest = *name_end ? name_end + 1 : name_end;
      } else {
        size_t n;
        name = word_at(rest, &n);
        name_end = name + n;
        rest = name_end;
      }
      size_t kind_length;
      const char *kind = word_at(rest, &kind_length);
      int motorola = is_word(kind, kind_length, "MOTOROLA");
      if (kind_length && !motorola && !is_word(kind, kind_length, "BINARY")) {
        went_wrong("The .cue keeps a track as a kind of file that isn't read here, where a BIN of it can be", path, 0);
        goto done;
      }
      if (file_count == FILES_MOST || (size_t)(name_end - name) >= PATH_MOST) {
        went_wrong("The .cue names more files, or a longer one, than can be read", path, 0);
        goto done;
      }
      file = &files[file_count++];
      memcpy(file->name, name, (size_t)(name_end - name));
      file->name[name_end - name] = 0;
      file->swap = motorola;
      file->first = track_count;
      file->count = 0;
    } else if (is_word(command, command_length, "TRACK")) {
      size_t number_length, mode_length;
      const char *number = word_at(rest, &number_length), *mode = word_at(number + number_length, &mode_length);
      int kind = -1;
      for (size_t i = 0; i < sizeof CUE_TRACKS / sizeof *CUE_TRACKS; i++) if (is_word(mode, mode_length, CUE_TRACKS[i].name)) kind = (int)i;
      if (kind < 0) {
        went_wrong("The .cue has a track of a kind that isn't read here", path, 0);
        goto done;
      }
      if (!file) {
        went_wrong("The .cue names a track before its file", path, 0);
        goto done;
      }
      if (track_count == TRACKS_MOST) {
        went_wrong("The .cue has more tracks than a disc can", path, 0);
        goto done;
      }
      current = &tracks[track_count++];
      memset(current, 0, sizeof *current);
      current->number = atoi(number);
      current->size = CUE_TRACKS[kind].size;
      current->type = CUE_TRACKS[kind].type;
      file->count++;
    } else if (is_word(command, command_length, "INDEX") && current) {
      size_t n_length, at_length;
      const char *n = word_at(rest, &n_length), *at = word_at(n + n_length, &at_length);
      int index = atoi(n);
      if (index == 0) current->has0 = 1, current->index0 = cue_time(at);
      else if (index == 1) current->has1 = 1, current->index1 = cue_time(at);
    } else if (is_word(command, command_length, "PREGAP") && current) current->pregap = cue_time(rest);
    else if (is_word(command, command_length, "POSTGAP") && current) current->postgap = cue_time(rest);
    line = next;
  }
  if (!track_count) {
    result = 0;
    goto done;
  }

  // the .cue's own folder, with its last slash, which every file it names is beside
  size_t folder_length = strlen(path);
  while (folder_length && path[folder_length - 1] != '/' && path[folder_length - 1] != '\\') folder_length--;
  if (folder_length >= PATH_MOST) {
    went_wrong("The .cue's path is too long", path, 0);
    goto done;
  }
  // each file's tracks follow one another in it, each from its first index, and the files follow one another on the disc
  uint32_t lba = 0;
  for (int which = 0; which < file_count; which++) {
    cue_file *f = &files[which];
    if (!stays_beside(f->name)) {
      went_wrong("The .cue names a file that isn't beside it, which is never opened", f->name, 0);
      goto done;
    }
    static char beside[PATH_MOST * 2];
    snprintf(beside, sizeof beside, "%.*s%s", (int)folder_length, path, f->name);
    // a .cue whose files have moved isn't a disc any more
    int source = open_file(beside);
    if (source < 0) goto done;
    uint64_t byte = 0;
    for (int i = 0; i < f->count; i++) {
      cue_track *t = &tracks[f->first + i], *after = i + 1 < f->count ? t + 1 : NULL;
      uint32_t starts_at = t->has0 ? t->index0 : t->has1 ? t->index1 : 0;
      uint32_t after_at = after ? (after->has0 ? after->index0 : after->has1 ? after->index1 : 0) : 0;
      uint64_t kept = after ? (after_at >= starts_at ? after_at - starts_at : 0) : (disc.files[source].size > byte ? (disc.files[source].size - byte) / t->size : 0);
      uint32_t stored_pregap = (t->has1 ? t->index1 : starts_at) - starts_at;
      if (kept > 0xFFFFFFFFu || kept < stored_pregap) {
        went_wrong("The .cue's tracks don't fit its file", f->name, 0);
        goto done;
      }
      // a pregap the .cue says is there that the file doesn't keep comes first, as silence or empty sectors
      uint32_t start = lba;
      lba += t->pregap;
      // what's after a track's last sector up to the next is its own, as a postgap is
      add_track(t->number, t->type, start, t->pregap + stored_pregap, (uint32_t)kept - stored_pregap + t->postgap);
      add_extent(lba, (uint32_t)kept, t->size, source, byte, t->size, f->swap, t->type);
      byte += kept * t->size;
      lba += (uint32_t)kept + t->postgap;
    }
  }
  cd_done();
  result = 1;
done:
  free(words);
  free(files);
  free(tracks);
  return result;
}

// --- a CSO or a ZSO, and a CHD: a disc's bytes packed a block or a hunk at a time (kit/copy/cso.js, chd.js) ---------

// a CD frame in a CHD: a sector's 2352 bytes and its 96 of subchannel
#define FRAME 2448
#define SUBCODE 96
// what's read at most: a block or hunk bigger than any made, and more hunks than any disc has
#define UNIT_MOST (1u << 24)
#define HUNKS_MOST ((uint64_t)1 << 24)
// how many blocks or hunks are kept unpacked, as a drive reads on from where it read
#define UNITS_KEPT 16

#define TAG(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))
#define CODEC_ZLIB TAG('z', 'l', 'i', 'b')
#define CODEC_LZMA TAG('l', 'z', 'm', 'a')
#define CODEC_HUFF TAG('h', 'u', 'f', 'f')
#define CODEC_FLAC TAG('f', 'l', 'a', 'c')
#define CODEC_ZSTD TAG('z', 's', 't', 'd')
#define CODEC_CD_ZLIB TAG('c', 'd', 'z', 'l')
#define CODEC_CD_LZMA TAG('c', 'd', 'l', 'z')
#define CODEC_CD_FLAC TAG('c', 'd', 'f', 'l')
#define CODEC_CD_ZSTD TAG('c', 'd', 'z', 's')

enum { PACKED_NONE, PACKED_CSO, PACKED_CHD };

// a CD's track as a CHD's metadata gives it (CHT2, or CHTR in older ones)
typedef struct {
  int number, type, pregap_stored;
  uint32_t data_size;
  uint64_t frames, pregap, postgap;
} chd_track;

static struct {
  int kind;
  uint64_t size;            // the bytes it holds: the disc's
  uint32_t unit;            // a block's or a hunk's
  int kept_count;
  uint8_t *kept;            // the last few units, unpacked
  uint64_t keys[UNITS_KEPT];
  uint32_t ages[UNITS_KEPT], clock;
  uint8_t *in;              // one unit as it's packed
  size_t in_room;
  // a CSO's or a ZSO's
  int zso, version, align;
  uint64_t blocks;
  uint32_t *index;
  // a CHD's
  int chd_version;
  uint32_t codecs[4], compression, unit_bytes;
  uint64_t hunks;
  uint8_t *types;
  uint64_t *offsets;
  uint32_t *lengths, *crcs;
  uint8_t *sectors, *subcode;   // a CD codec's two parts of one hunk
  chd_track tracks[TRACKS_MOST];
  int track_count;
} packed;

static uint64_t packed_size(void) { return packed.kind ? packed.size : 0; }

static void packed_close(void) {
  free(packed.kept);
  free(packed.in);
  free(packed.index);
  free(packed.types);
  free(packed.offsets);
  free(packed.lengths);
  free(packed.crcs);
  free(packed.sectors);
  free(packed.subcode);
  memset(&packed, 0, sizeof packed);
}

// room for `length` bytes of a unit as it's packed
static int packed_room(size_t length) {
  if (length <= packed.in_room) return 1;
  uint8_t *in = realloc(packed.in, length);
  if (!in) {
    went_wrong("There's no memory to unpack the disc", disc.files[0].path, 0);
    return 0;
  }
  packed.in = in;
  packed.in_room = length;
  return 1;
}
// room to keep the last few units unpacked, once a unit's size is known
static int packed_start(int kind, uint32_t unit) {
  packed.kind = kind;
  packed.unit = unit;
  packed.kept_count = unit <= (1u << 18) ? UNITS_KEPT : 2;
  packed.kept = malloc((size_t)packed.kept_count * unit);
  if (!packed.kept) {
    went_wrong("There's no memory to unpack the disc", disc.files[0].path, 0);
    return 0;
  }
  for (int i = 0; i < UNITS_KEPT; i++) packed.keys[i] = UINT64_MAX;
  return 1;
}

static int cso_block(uint64_t n, uint8_t *to);
static int chd_hunk(uint64_t n, int depth, uint8_t *to);

// unit `n`, unpacked, kept among the last few, or NULL when it can't be, which is said
static const uint8_t *unit_of(uint64_t n) {
  int victim = 0;
  for (int i = 0; i < packed.kept_count; i++) {
    if (packed.keys[i] == n) {
      packed.ages[i] = ++packed.clock;
      return packed.kept + (size_t)i * packed.unit;
    }
    if (packed.ages[i] < packed.ages[victim]) victim = i;
  }
  uint8_t *to = packed.kept + (size_t)victim * packed.unit;
  packed.keys[victim] = UINT64_MAX;
  if (!(packed.kind == PACKED_CSO ? cso_block(n, to) : chd_hunk(n, 0, to))) return NULL;
  packed.keys[victim] = n;
  packed.ages[victim] = ++packed.clock;
  return to;
}

// what a packed disc holds, `length` bytes from `at`, with zeros past its end, as a disc's file is read
static int packed_read(uint64_t at, uint8_t *to, size_t length) {
  memset(to, 0, length);
  if (at >= packed.size) return 1;
  if (length > packed.size - at) length = (size_t)(packed.size - at);
  for (size_t done = 0; done < length;) {
    uint64_t n = (at + done) / packed.unit;
    size_t within = (size_t)((at + done) % packed.unit), take = packed.unit - within;
    if (take > length - done) take = length - done;
    const uint8_t *bytes = unit_of(n);
    if (!bytes) return 0;
    memcpy(to + done, bytes + within, take);
    done += take;
  }
  return 1;
}

// A CSO, versions 1 and 2, or a ZSO: a header, where each block of the disc starts, then the blocks, each deflated,
// kept as it was, or, in a ZSO and a CSO 2, packed with LZ4.
static int cso_open(const char *path) {
  uint8_t head[24];
  size_t got;
  if (!file_read(0, 0, head, sizeof head, &got)) return -1;
  packed.zso = head[0] == 'Z';
  packed.version = head[20];
  packed.align = head[21];
  uint32_t header = le32(head + 4), block = le32(head + 16);
  uint64_t size = le64(head + 8);
  if (!block || (block & (block - 1))) return went_wrong("The CSO's blocks have a size they can't have", path, 0);
  if (!packed.zso && packed.version > 2) return went_wrong("The CSO is of a version that isn't read, where versions 1 and 2 are", path, 0);
  if (block > UNIT_MOST) return went_wrong("The CSO's blocks are bigger than any are made", path, 0);
  if (packed.align > 31) return went_wrong("The CSO's blocks are further apart than a file can hold", path, 0);
  packed.blocks = size / block + (size % block != 0);
  uint64_t index_at = header ? header : 24, file_size = disc.files[0].size;
  if (index_at > file_size || packed.blocks >= (file_size - index_at) / 4) return went_wrong("The CSO's list of where its blocks are doesn't fit in its file", path, 0);
  size_t entries = (size_t)packed.blocks + 1;
  uint8_t *bytes = malloc(entries * 4);
  packed.index = malloc(entries * sizeof *packed.index);
  if (!bytes || !packed.index) {
    free(bytes);
    return went_wrong("There's no memory to read the CSO", path, 0);
  }
  int read = file_read(0, index_at, bytes, entries * 4, &got);
  for (size_t i = 0; read && i < entries; i++) packed.index[i] = le32(bytes + i * 4);
  free(bytes);
  if (!read) return -1;
  packed.size = size;
  return packed_start(PACKED_CSO, block) ? 1 : -1;
}

static int cso_block(uint64_t n, uint8_t *to) {
  const char *path = disc.files[0].path;
  uint32_t value = packed.index[n], next = packed.index[n + 1];
  uint64_t start = (uint64_t)(value & 0x7FFFFFFFu) << packed.align, end = (uint64_t)(next & 0x7FFFFFFFu) << packed.align;
  if (end < start) return went_wrong("A block of the CSO ends before it starts", path, 0) + 1;
  uint64_t stored = end - start, block = packed.unit, room = 2 * block + ((uint64_t)1 << packed.align);
  size_t length = (size_t)(packed.size - n * block < block ? packed.size - n * block : block);
  int flag = value >= 0x80000000u;
  // a block may be followed by zeros up to where the next starts, which neither LZ4 nor deflate reads, and no block
  // packs to more than twice its size, so no more of what follows is read than that
  if (room > 4 * block + 65536) room = 4 * block + 65536;
  size_t want = (size_t)(stored < room ? stored : room), got;
  if (!packed_room(want ? want : 1) || !file_read(0, start, packed.in, want, &got)) return 0;
  int plain = packed.zso ? flag : packed.version == 2 ? !flag && stored >= block : flag;
  int lz4 = packed.zso ? !flag : packed.version == 2 && flag;
  const char *wrong = NULL;
  if (plain) {
    if (got < length) wrong = "A block of the CSO is cut short";
    else memcpy(to, packed.in, length);
  } else if (lz4) wrong = kit_unpack_lz4(packed.in, got, to, length);
  else wrong = kit_unpack_deflate(packed.in, got, to, length);
  return wrong ? went_wrong(wrong, path, 0) + 1 : 1;
}

// the CRC of 16 bits each hunk of a version 5 CHD and its map are checked by, and of 32 a version 3 or 4's hunks are
static uint16_t CRC16[256];
static uint32_t CRC32[256];
static int crcs_made;
static void make_crcs(void) {
  if (crcs_made) return;
  for (uint32_t i = 0; i < 256; i++) {
    uint32_t crc = i << 8, crc32 = i;
    for (int bit = 0; bit < 8; bit++) {
      crc = crc & 0x8000 ? (crc << 1) ^ 0x1021 : crc << 1;
      crc32 = crc32 & 1 ? (crc32 >> 1) ^ 0xEDB88320u : crc32 >> 1;
    }
    CRC16[i] = (uint16_t)crc;
    CRC32[i] = crc32;
  }
  crcs_made = 1;
}
static uint16_t crc16_on(uint16_t crc, const uint8_t *bytes, size_t length) {
  for (size_t i = 0; i < length; i++) crc = (uint16_t)((crc << 8) ^ CRC16[((crc >> 8) ^ bytes[i]) & 0xFF]);
  return crc;
}
static uint32_t crc32_of(const uint8_t *bytes, size_t length) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < length; i++) crc = (crc >> 8) ^ CRC32[(crc ^ bytes[i]) & 0xFF];
  return ~crc;
}

static int is_cd_codec(uint32_t codec) { return codec == CODEC_CD_ZLIB || codec == CODEC_CD_LZMA || codec == CODEC_CD_FLAC || codec == CODEC_CD_ZSTD; }
static int is_codec(uint32_t codec) {
  return is_cd_codec(codec) || codec == CODEC_ZLIB || codec == CODEC_LZMA || codec == CODEC_HUFF || codec == CODEC_FLAC || codec == CODEC_ZSTD;
}

static int chd_wrong(const char *path) { return went_wrong("The CHD's map isn't what it was when it was made", path, 0); }

// a version 5 CHD's map, compressed: each hunk's kind in Huffman codes with runs, then each one's length, place and CRC,
// checked as chdman checks it, by the CRC of 12 bytes a hunk
static int chd_map_v5(const char *path, uint64_t map_at, uint32_t hunk) {
  uint64_t file_size = disc.files[0].size, hunks = packed.hunks;
  size_t got;
  if (!packed.codecs[0]) {
    // a CHD with no codec: where each hunk is, a word each, or nowhere for zeros
    if (map_at > file_size || hunks > (file_size - map_at) / 4) return went_wrong("The CHD's map doesn't fit in its file", path, 0);
    uint8_t word[4];
    for (uint64_t n = 0; n < hunks; n++) {
      if (!file_read(0, map_at + n * 4, word, 4, &got)) return -1;
      packed.offsets[n] = (uint64_t)be32(word) * hunk;
    }
    return 1;
  }
  uint8_t top[16];
  if (!file_read(0, map_at, top, sizeof top, &got)) return -1;
  if (got < sizeof top) return went_wrong("The CHD's map doesn't fit in its file", path, 0);
  uint32_t map_bytes = be32(top), map_crc = be16(top + 10);
  uint64_t first = be48(top + 4);
  int length_bits = top[12], self_bits = top[13], parent_bits = top[14];
  if (length_bits > 32 || self_bits > 32 || parent_bits > 32) return chd_wrong(path);
  if (map_bytes > file_size - map_at - 16) return went_wrong("The CHD's map doesn't fit in its file", path, 0);
  uint8_t *map = malloc(map_bytes ? map_bytes : 1);
  if (!map) return went_wrong("There's no memory to read the CHD's map", path, 0);
  int result = -1;
  if (!file_read(0, map_at + 16, map, map_bytes, &got)) goto done;
  kit_bits bits;
  kit_bits_start(&bits, map, map_bytes);
  uint32_t lookup[1 << 8];
  kit_huffman kinds = { 16, 8, { 0 }, lookup };
  const char *wrong = kit_huffman_runs(&kinds, &bits);
  if (wrong) {
    went_wrong(wrong, path, 0);
    goto done;
  }
  enum { RLE_SMALL = 7, RLE_LARGE = 8, SELF_0 = 9, SELF_1 = 10, PARENT_SELF = 11, PARENT_0 = 12, PARENT_1 = 13 };
  uint32_t repeat = 0, last = 0;
  for (uint64_t n = 0; n < hunks; n++) {
    if (repeat > 0) {
      packed.types[n] = (uint8_t)last;
      repeat--;
      continue;
    }
    uint32_t kind = kit_huffman_decode(&kinds, &bits);
    if (kind == RLE_SMALL) {
      packed.types[n] = (uint8_t)last;
      repeat = 2 + kit_huffman_decode(&kinds, &bits);
    } else if (kind == RLE_LARGE) {
      packed.types[n] = (uint8_t)last;
      repeat = 2 + 16 + (kit_huffman_decode(&kinds, &bits) << 4);
      repeat += kit_huffman_decode(&kinds, &bits);
    } else packed.types[n] = (uint8_t)(last = kind);
  }
  make_crcs();
  uint16_t crc = 0xFFFF;
  uint64_t at = first, last_self = 0, last_parent = 0;
  for (uint64_t n = 0; n < hunks; n++) {
    uint64_t offset = at;
    uint32_t length = 0, check = 0;
    switch (packed.types[n]) {
      case 0: case 1: case 2: case 3:
        length = kit_bits_read(&bits, length_bits);
        at += length;
        check = kit_bits_read(&bits, 16);
        break;
      case 4:
        length = hunk;
        at += length;
        check = kit_bits_read(&bits, 16);
        break;
      case 5:
        offset = last_self = kit_bits_read(&bits, self_bits);
        break;
      case 6:
        offset = last_parent = kit_bits_read(&bits, parent_bits);
        break;
      case SELF_1:
        last_self++;
        // falls through
      case SELF_0:
        packed.types[n] = 5;
        offset = last_self;
        break;
      case PARENT_SELF:
        if (!packed.unit_bytes) goto broken;
        packed.types[n] = 6;
        offset = last_parent = n * hunk / packed.unit_bytes;
        break;
      case PARENT_1:
        if (!packed.unit_bytes) goto broken;
        last_parent += hunk / packed.unit_bytes;
        // falls through
      case PARENT_0:
        packed.types[n] = 6;
        offset = last_parent;
        break;
      default:
        went_wrong("The CHD's map names a kind of hunk that doesn't exist", path, 0);
        goto done;
    }
    packed.offsets[n] = offset;
    packed.lengths[n] = length;
    packed.crcs[n] = check;
    const uint8_t entry[12] = {
      packed.types[n], (uint8_t)(length >> 16), (uint8_t)(length >> 8), (uint8_t)length,
      (uint8_t)(offset >> 40), (uint8_t)(offset >> 32), (uint8_t)(offset >> 24), (uint8_t)(offset >> 16), (uint8_t)(offset >> 8), (uint8_t)offset,
      (uint8_t)(check >> 8), (uint8_t)check,
    };
    crc = crc16_on(crc, entry, sizeof entry);
  }
  if (bits.over || crc != map_crc) goto broken;
  result = 1;
  goto done;
broken:
  chd_wrong(path);
done:
  free(map);
  return result;
}

// an older map, 16 bytes a hunk: its place, its CRC, its length and its kind
static int chd_map_v34(const char *path, uint64_t map_at) {
  uint64_t file_size = disc.files[0].size, hunks = packed.hunks;
  if (map_at > file_size || hunks > (file_size - map_at) / 16) return went_wrong("The CHD's map doesn't fit in its file", path, 0);
  uint8_t entries[16 * 256];
  for (uint64_t n = 0; n < hunks; n += 256) {
    uint64_t count = hunks - n < 256 ? hunks - n : 256;
    size_t got;
    if (!file_read(0, map_at + n * 16, entries, (size_t)count * 16, &got)) return -1;
    for (uint64_t i = 0; i < count; i++) {
      const uint8_t *e = entries + i * 16;
      packed.offsets[n + i] = be64(e);
      packed.crcs[n + i] = be32(e + 8);
      packed.lengths[n + i] = be16(e + 12) | (uint32_t)e[14] << 16;
      packed.types[n + i] = e[15] & 15;
    }
  }
  return 1;
}

// a number as a CHD's metadata writes one: digits, or nothing for 0; -1 for anything else
static int64_t chd_number(const char *word, int there) {
  if (!there) return -1;
  int64_t value = 0;
  for (; *word; word++) {
    if (*word < '0' || *word > '9' || value > 0x7FFFFFFF) return -1;
    value = value * 10 + (*word - '0');
  }
  return value;
}
// what the CHD says of one of its CD's tracks, as words of NAME:VALUE; 0 when it doesn't say what a track needs
static int chd_track_of(char *text, chd_track *t) {
  // each name's value, the last of that name, as the page's reader takes them
  const char *names[6] = { "TRACK", "TYPE", "FRAMES", "PREGAP", "PGTYPE", "POSTGAP" };
  const char *values[6] = { NULL };
  int said[6] = { 0 };
  for (char *word = text; *word;) {
    while (is_space(*word)) word++;
    if (!*word) break;
    char *end = word;
    while (*end && !is_space(*end)) end++;
    char *colon = word;
    while (colon < end && *colon != ':') colon++;
    // the value is what's between the first colon and the next
    char *value = colon < end ? colon + 1 : NULL, *value_end = value;
    while (value && value_end < end && *value_end != ':') value_end++;
    int last = *end != 0;
    for (int i = 0; i < 6; i++) {
      if ((size_t)(colon - word) == strlen(names[i]) && !strncmp(word, names[i], strlen(names[i]))) {
        said[i] = 1;
        values[i] = value;
        if (value) *value_end = 0;
      }
    }
    *colon = 0;
    word = last ? end + 1 : end;
  }
  int64_t number = chd_number(values[0], said[0] && values[0]), frames = chd_number(values[2], said[2] && values[2]);
  int64_t pregap = said[3] && values[3] ? chd_number(values[3], 1) : 0, postgap = said[5] && values[5] ? chd_number(values[5], 1) : 0;
  if (number < 0 || number > 255 || frames < 0 || pregap < 0 || postgap < 0 || !values[1]) return 0;
  static const struct { const char *name; uint32_t size; } SIZES[] = {
    { "MODE1", 2048 }, { "MODE1_RAW", 2352 }, { "MODE2", 2336 }, { "MODE2_FORM1", 2048 }, { "MODE2_FORM2", 2324 }, { "MODE2_FORM_MIX", 2336 }, { "MODE2_RAW", 2352 }, { "AUDIO", 2352 },
  };
  t->number = (int)number;
  t->frames = (uint64_t)frames;
  t->pregap = (uint64_t)pregap;
  t->postgap = (uint64_t)postgap;
  t->pregap_stored = said[4] && values[4] && values[4][0] == 'V';
  t->type = !strcmp(values[1], "AUDIO") ? KIT_TRACK_AUDIO : !strncmp(values[1], "MODE1", 5) ? KIT_TRACK_MODE1 : KIT_TRACK_MODE2;
  t->data_size = 2352;
  for (size_t i = 0; i < sizeof SIZES / sizeof *SIZES; i++) if (!strcmp(values[1], SIZES[i].name)) t->data_size = SIZES[i].size;
  return 1;
}

// what the CHD says of itself, a list of tags and their words, from which a CD's tracks are kept
static int chd_metadata(const char *path, uint64_t at) {
  for (int steps = 0; at; steps++) {
    if (steps == 4096) return went_wrong("The CHD's list of what it says of itself goes round in a circle", path, 0);
    uint8_t entry[16];
    size_t got;
    if (!file_read(0, at, entry, sizeof entry, &got)) return -1;
    if (got < sizeof entry) return went_wrong("What the CHD says of itself is cut short", path, 0);
    uint32_t tag = be32(entry), length = (uint32_t)entry[5] << 16 | (uint32_t)entry[6] << 8 | entry[7];
    if (tag == TAG('C', 'H', 'T', '2') || tag == TAG('C', 'H', 'T', 'R')) {
      if (packed.track_count == TRACKS_MOST) return went_wrong("The CHD has more tracks than a disc can", path, 0);
      if (length > 4096) return went_wrong("The CHD says more of a track than a track has", path, 0);
      char text[4097];
      if (!file_read(0, at + 16, (uint8_t *)text, length, &got)) return -1;
      // its words, up to the zero that ends them
      text[got] = 0;
      if (!chd_track_of(text, &packed.tracks[packed.track_count++])) return went_wrong("The CHD says what one of its tracks is in a way that isn't read", path, 0);
    }
    at = be64(entry + 8);
  }
  return 1;
}

static int chd_open(const char *path) {
  uint8_t head[124];
  size_t got;
  if (!file_read(0, 0, head, sizeof head, &got)) return -1;
  uint32_t version = be32(head + 12), hunk, hunk_count = 0;
  uint64_t logical, map_at, meta_at;
  int parent = 0;
  if (version == 5) {
    for (int i = 0; i < 4; i++) packed.codecs[i] = be32(head + 16 + i * 4);
    logical = be64(head + 32);
    map_at = be64(head + 40);
    meta_at = be64(head + 48);
    hunk = be32(head + 56);
    packed.unit_bytes = be32(head + 60);
    for (int i = 104; i < 124; i++) if (head[i]) parent = 1;
  } else if (version == 3 || version == 4) {
    parent = be32(head + 16) & 1;
    packed.compression = be32(head + 20);
    hunk_count = be32(head + 24);
    logical = be64(head + 28);
    meta_at = be64(head + 36);
    hunk = version == 3 ? be32(head + 76) : be32(head + 44);
    map_at = version == 3 ? 120 : 108;
    packed.unit_bytes = hunk;
  } else return went_wrong("The CHD is of a version that isn't read, where versions 3, 4 and 5 are", path, 0);
  if (parent) return went_wrong("The CHD holds only changes to another one, its parent, so it can't be read alone", path, 0);
  if (!hunk) return went_wrong("The CHD has no hunk size", path, 0);
  if (hunk > UNIT_MOST) return went_wrong("The CHD's hunks are bigger than any are made", path, 0);
  packed.chd_version = (int)version;
  packed.hunks = version == 5 ? logical / hunk + (logical % hunk != 0) : hunk_count;
  if (packed.hunks > HUNKS_MOST) return went_wrong("The CHD has more hunks than any disc", path, 0);
  // each codec it names is one that's read, a CD's in whole frames and FLAC's in whole samples
  for (int i = 0; i < 4; i++) {
    uint32_t codec = packed.codecs[i];
    if (!codec) continue;
    if (!is_codec(codec)) {
      char what[96], name[5];
      for (int c = 0; c < 4; c++) {
        uint8_t letter = (uint8_t)(codec >> (24 - 8 * c));
        name[c] = letter >= 0x20 && letter < 0x7F ? (char)letter : '?';
      }
      name[4] = 0;
      snprintf(what, sizeof what, "The CHD is packed with %s, which isn't read", name);
      return went_wrong(what, path, 0);
    }
    if (is_cd_codec(codec) && hunk % FRAME) return went_wrong("The CHD keeps a CD in hunks that aren't whole frames", path, 0);
    if (codec == CODEC_FLAC && hunk % 4) return went_wrong("The CHD keeps sound in hunks that aren't whole samples", path, 0);
    if (is_cd_codec(codec) && !packed.sectors) {
      packed.sectors = malloc(hunk);
      packed.subcode = malloc(hunk);
      if (!packed.sectors || !packed.subcode) return went_wrong("There's no memory to read the CHD", path, 0);
    }
  }
  size_t hunks = (size_t)packed.hunks + 1;
  packed.types = calloc(hunks, 1);
  packed.offsets = calloc(hunks, sizeof *packed.offsets);
  packed.lengths = calloc(hunks, sizeof *packed.lengths);
  packed.crcs = calloc(hunks, sizeof *packed.crcs);
  if (!packed.types || !packed.offsets || !packed.lengths || !packed.crcs) return went_wrong("There's no memory to read the CHD's map", path, 0);
  int found = version == 5 ? chd_map_v5(path, map_at, hunk) : chd_map_v34(path, map_at);
  if (found != 1) return found;
  if ((found = chd_metadata(path, meta_at)) != 1) return found;
  packed.size = logical;
  return packed_start(PACKED_CHD, hunk) ? 1 : -1;
}

// hunk `n`'s trouble, said with its number
static int hunk_wrong(uint64_t n, const char *trouble) {
  char what[160];
  snprintf(what, sizeof what, "The CHD's hunk %llu %s", (unsigned long long)n, trouble);
  went_wrong(what, disc.files[0].path, 0);
  return 0;
}

// a hunk of a version 5 CHD, from how its codec packed it
static const char *chd_unpack(uint32_t codec, const uint8_t *in, size_t length, uint8_t *out) {
  uint32_t hunk = packed.unit;
  if (codec == CODEC_ZLIB) return kit_unpack_deflate(in, length, out, hunk);
  if (codec == CODEC_LZMA) return kit_unpack_lzma(in, length, out, hunk);
  if (codec == CODEC_HUFF) return kit_unpack_huffman(in, length, out, hunk);
  if (codec == CODEC_FLAC) {
    size_t end;
    if (!length || (in[0] != 'L' && in[0] != 'B')) return "A FLAC hunk in the CHD says neither byte order";
    return kit_unpack_flac(in, length, 1, hunk / 4, out, in[0] == 'B', &end);
  }
  if (codec == CODEC_ZSTD || codec == CODEC_CD_ZSTD) {
    return "The CHD is packed with zstd, which isn't undone on a computer yet, as in a browser: chdman makes it again with the usual codecs, chdman copy -c cdlz,cdzl,cdfl";
  }
  // a CD's: which frames lost their sync and ECC, how long the sectors' part is, the sectors, then the subchannel
  size_t frames = hunk / FRAME, sector_bytes = frames * RAW, subcode_bytes = frames * SUBCODE;
  const char *wrong;
  if (codec == CODEC_CD_FLAC) {
    size_t end;
    wrong = kit_unpack_flac(in, length, 0, (uint32_t)(sector_bytes / 4), packed.sectors, 1, &end);
    if (!wrong) wrong = kit_unpack_deflate(in + end, length - end, packed.subcode, subcode_bytes);
  } else {
    size_t ecc_bytes = (frames + 7) >> 3, length_bytes = hunk < 65536 ? 2 : 3;
    if (length < ecc_bytes + length_bytes) return "A CD hunk in the CHD is cut short";
    size_t base_length = be16(in + ecc_bytes), start = ecc_bytes + length_bytes;
    if (length_bytes > 2) base_length = base_length << 8 | in[ecc_bytes + 2];
    if (base_length > length - start) return "A CD hunk in the CHD is cut short";
    wrong = codec == CODEC_CD_LZMA ? kit_unpack_lzma(in + start, base_length, packed.sectors, sector_bytes) : kit_unpack_deflate(in + start, base_length, packed.sectors, sector_bytes);
    if (!wrong) wrong = kit_unpack_deflate(in + start + base_length, length - start - base_length, packed.subcode, subcode_bytes);
    if (!wrong) for (size_t f = 0; f < frames; f++) if (in[f >> 3] & (1u << (f & 7))) make_sync_and_ecc(packed.sectors + f * RAW);
  }
  if (wrong) return wrong;
  for (size_t f = 0; f < frames; f++) {
    memcpy(out + f * FRAME, packed.sectors + f * RAW, RAW);
    memcpy(out + f * FRAME + RAW, packed.subcode + f * SUBCODE, SUBCODE);
  }
  return NULL;
}

// hunk `n`, into `to`, from where the map says and how; a hunk that's another's is that one, at most 8 deep
static int chd_hunk(uint64_t n, int depth, uint8_t *to) {
  if (n >= packed.hunks) return hunk_wrong(n, "isn't there");
  for (int i = 0; i < packed.kept_count; i++) {
    if (packed.keys[i] == n) {
      memcpy(to, packed.kept + (size_t)i * packed.unit, packed.unit);
      return 1;
    }
  }
  make_crcs();
  const char *path = disc.files[0].path;
  uint32_t hunk = packed.unit, length = packed.lengths[n], type = packed.types[n];
  uint64_t offset = packed.offsets[n];
  size_t got;
  if (packed.chd_version == 5) {
    if (!packed.codecs[0]) {
      // a CHD with no codec: each hunk where the map says, or zeros
      if (offset) return file_read(0, offset, to, hunk, &got);
      memset(to, 0, hunk);
      return 1;
    }
    if (type <= 3) {
      if (!packed.codecs[type]) return hunk_wrong(n, "uses a codec the CHD doesn't name");
      if (length > 2 * (uint64_t)hunk + 65536) return hunk_wrong(n, "is longer packed than it could be");
      if (!packed_room(length ? length : 1) || !file_read(0, offset, packed.in, length, &got)) return 0;
      const char *wrong = chd_unpack(packed.codecs[type], packed.in, got, to);
      if (wrong) return went_wrong(wrong, path, 0) + 1;
      return crc16_on(0xFFFF, to, hunk) == packed.crcs[n] ? 1 : hunk_wrong(n, "isn't what it was when it was made");
    }
    if (type == 4) {
      if (!file_read(0, offset, to, hunk, &got)) return 0;
      return crc16_on(0xFFFF, to, hunk) == packed.crcs[n] ? 1 : hunk_wrong(n, "isn't what it was when it was made");
    }
    if (type == 5 && depth < 8) return chd_hunk(offset, depth + 1, to);
    return hunk_wrong(n, "needs a parent CHD");
  }
  // versions 3 and 4: deflated, or not, or eight bytes again and again, or another hunk's. Each that's kept is
  // checked by its CRC, as MAME's own reader checks it
  if (type == 1 || type == 2) {
    if (type == 1 && packed.compression != 1 && packed.compression != 2) return went_wrong("The CHD is packed with a codec that isn't read", path, 0) + 1;
    if (type == 1 && length > 2 * (uint64_t)hunk + 65536) return hunk_wrong(n, "is longer packed than it could be");
    if (type == 1) {
      if (!packed_room(length ? length : 1) || !file_read(0, offset, packed.in, length, &got)) return 0;
      const char *wrong = kit_unpack_deflate(packed.in, got, to, hunk);
      if (wrong) return went_wrong(wrong, path, 0) + 1;
    } else if (!file_read(0, offset, to, hunk, &got)) return 0;
    return crc32_of(to, hunk) == packed.crcs[n] ? 1 : hunk_wrong(n, "isn't what it was when it was made");
  }
  if (type == 3) {
    for (uint32_t i = 0; i < hunk; i++) to[i] = (uint8_t)(offset >> (56 - 8 * (i % 8)));
    return 1;
  }
  if (type == 4 && depth < 8) return chd_hunk(offset, depth + 1, to);
  return hunk_wrong(n, "is of a kind that isn't read");
}

// a CHD of a CD, laid out from its tracks as kit/copy/disc.js lays it out: each track's frames, padded to four in the
// CHD, a pregap the CHD keeps among them or one it doesn't before them, and a gap after
static int chd_disc(const char *path) {
  int found = chd_open(path);
  if (found != 1) return found;
  if (!packed.track_count) return sector_disc(PACKED, path);
  chd_track *tracks = packed.tracks;
  for (int i = 1; i < packed.track_count; i++) {
    for (int j = i; j > 0 && tracks[j - 1].number > tracks[j].number; j--) {
      chd_track swap = tracks[j];
      tracks[j] = tracks[j - 1];
      tracks[j - 1] = swap;
    }
  }
  uint64_t lba = 0, frame = 0;
  for (int i = 0; i < packed.track_count; i++) {
    const chd_track *t = &tracks[i];
    uint64_t start = lba;
    if (!t->pregap_stored) lba += t->pregap;
    if (t->pregap_stored && t->pregap > t->frames) return went_wrong("The CHD's tracks say more of their pregaps than they keep", path, 0);
    uint64_t count = t->frames - (t->pregap_stored ? t->pregap : 0);
    if (lba + t->frames + t->postgap > 0x7FFFFFFF) return went_wrong("The CHD's tracks are longer than any disc", path, 0);
    add_track(t->number, t->type, (uint32_t)start, (uint32_t)t->pregap, (uint32_t)count);
    add_extent((uint32_t)lba, (uint32_t)t->frames, t->data_size, PACKED, frame * FRAME, FRAME, t->type == KIT_TRACK_AUDIO, t->type);
    lba += t->frames + t->postgap;
    disc.tracks[disc.track_count - 1].sectors += (uint32_t)t->postgap;
    frame += (t->frames + 3) / 4 * 4;
  }
  cd_done();
  return 1;
}

static int cso_disc(const char *path) {
  int found = cso_open(path);
  return found == 1 ? sector_disc(PACKED, path) : found;
}

// a GameCube disc (kit/copy/gcm.js): 0xC2339F3D at 0x1C, read as a DVD of 2048-byte sectors, zero-padded past its end
static int is_gcm(const uint8_t *head, size_t there) { return there >= 0x20 && be32(head + 0x1C) == 0xC2339F3Du; }

static int gcm_disc(int file, const char *path) {
  uint64_t count = (disc.files[file].size + DATA - 1) / DATA;
  if (count > 0xFFFFFFFFu) return went_wrong("The disc has more sectors than a disc can", path, 0);
  uint32_t sectors = (uint32_t)count;
  disc.kind = KIT_DISC_DVD;
  disc.sectors = sectors;
  disc.layer_break = 0;
  add_track(1, KIT_TRACK_MODE1, 0, 0, sectors);
  add_extent(0, sectors, DATA, file, 0, DATA, 0, KIT_TRACK_MODE1);
  return 1;
}

// --- opening one ---------------------------------------------------------------------------------------------------

int kit_host_disc(const char *path) {
  kit_host_disc_close();
  int file = open_file(path);
  if (file < 0) return -1;
  static uint8_t head[0x9400];
  size_t there = disc.files[file].size < sizeof head ? (size_t)disc.files[file].size : sizeof head;
  int found = 0;
  if (!read_at(file, 0, head, sizeof head)) found = -1;
  else if (has(head, there, 0, "MComprHD")) found = chd_disc(path);
  else if (has(head, there, 0, "CISO") || has(head, there, 0, "ZISO")) found = cso_disc(path);
  else if (looks_like_cue(head, there)) found = cue_disc(path, file);
  else if (is_gcm(head, there)) found = gcm_disc(file, path);
  else {
    // a BIN: raw sectors, the mode in the first one's header, or where its volume is
    int mode = there >= 16 && memcmp(head, SYNC, 12) == 0 && (head[15] == 1 || head[15] == 2) ? head[15] : has(head, there, 16 * RAW + 25, "CD001") ? 2 : has(head, there, 16 * RAW + 17, "CD001") ? 1 : 0;
    if (mode) {
      uint64_t sectors = disc.files[file].size / RAW;
      int type = mode == 1 ? KIT_TRACK_MODE1 : KIT_TRACK_MODE2;
      add_track(1, type, 0, 0, (uint32_t)sectors);
      add_extent(0, (uint32_t)sectors, RAW, file, 0, RAW, 0, type);
      cd_done();
      found = 1;
    } else if (has(head, there, 0x8001, "CD001")) found = sector_disc(file, path);
  }
  if (found != 1) {
    kit_host_disc_close();
    return found;
  }
  disc.open = 1;
  // what the page tells the game of its disc before the game starts (kit/c/game.js)
  dp_disc(disc.kind, disc.sectors, disc.layer_break);
  for (int i = 0; i < disc.track_count; i++) dp_disc_track(disc.tracks[i].number, disc.tracks[i].type, disc.tracks[i].first, disc.tracks[i].pregap, disc.tracks[i].sectors);
  return 1;
}

// --- reading it ----------------------------------------------------------------------------------------------------

// the kind of track sector `lba` is in, its pregap with it
static int type_at(uint32_t lba) {
  int type = disc.tracks[0].type;
  for (int i = 0; i < disc.track_count; i++) if (lba + disc.tracks[i].pregap >= disc.tracks[i].first) type = disc.tracks[i].type;
  return type;
}
static const extent *extent_at(uint32_t lba) {
  for (int i = 0; i < disc.extent_count; i++) if (lba >= disc.extents[i].lba && lba - disc.extents[i].lba < disc.extents[i].count) return &disc.extents[i];
  return NULL;
}

// one CD sector as the drive reads it, 2352 bytes, from what its file keeps of it
static int cd_sector(uint32_t lba, uint8_t *sector) {
  const extent *e = extent_at(lba);
  int type = type_at(lba);
  memset(sector, 0, RAW);
  if (!e) {
    // between what's kept, as a pregap a .cue says is there and isn't in its file: silence, or an empty sector
    if (type != KIT_TRACK_AUDIO) make_sector(sector, lba, type == KIT_TRACK_MODE1 ? 1 : 2, 1);
    return 1;
  }
  uint8_t stored[RAW];
  if (!read_at(e->file, e->at + (uint64_t)(lba - e->lba) * e->stride, stored, e->size)) return 0;
  // sound kept with its bytes the other way round
  if (e->swap) {
    for (uint32_t i = 0; i + 1 < e->size; i += 2) {
      uint8_t low = stored[i];
      stored[i] = stored[i + 1];
      stored[i + 1] = low;
    }
  }
  if (e->size == RAW) memcpy(sector, stored, RAW);
  else if (e->size == DATA) {
    memcpy(sector + (type == KIT_TRACK_MODE1 ? 16 : 24), stored, DATA);
    make_sector(sector, lba, type == KIT_TRACK_MODE1 ? 1 : 2, 1);
  } else if (e->size == 2336) {
    // Mode 2 without its sync and header: its subheader, data, EDC and ECC are kept, so only those two are made
    memcpy(sector, SYNC, 12);
    msf(lba, sector + 12);
    sector[15] = 2;
    memcpy(sector + 16, stored, 2336);
  } else if (e->size == 2324) {
    memcpy(sector + 24, stored, 2324);
    make_sector(sector, lba, 2, 2);
  }
  return 1;
}

uint32_t kit_host_disc_read(uint32_t lba, uint32_t count, uint8_t *to) {
  if (!disc.open || lba >= disc.sectors) return 0;
  if (count > disc.sectors - lba) count = disc.sectors - lba;
  if (disc.kind == KIT_DISC_DVD) {
    return read_at(disc.extents[0].file, (uint64_t)lba * DATA, to, (size_t)count * DATA) ? count : 0;
  }
  for (uint32_t i = 0; i < count; i++) {
    if (!cd_sector(lba + i, to + (size_t)i * RAW)) return i;
  }
  return count;
}

int kit_host_disc_serve(void) {
  if (!disc.open) return 1;
  // every run of sectors the game has asked for, the one it waits for first (disc.c)
  for (uint32_t count; (count = dp_disc_wanted());) {
    uint32_t lba = dp_disc_wanted_lba(), there = lba < disc.sectors ? disc.sectors - lba : 0;
    // where they go is asked only now, as the page asks once it has read them
    uint8_t *to = dp_disc_buffer();
    if (!to || kit_host_disc_read(lba, count, to) != (count < there ? count : there)) return 0;
    dp_disc_have();
  }
  return 1;
}

int kit_host_disc_answer(void *unused) {
  (void)unused;
  return kit_host_disc_serve();
}
