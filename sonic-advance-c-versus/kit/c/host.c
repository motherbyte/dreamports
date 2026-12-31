// What the page does for a game in C, on a computer (host.h): the player's copy from a file, the start point's words,
// the save memory in a file that is always a whole save, and a frame called again while the game is paused partway
// through it. It's the computer's side of what kit/c/game.js is in the browser, and it's built only for a computer.

// the system's own calls for a file bigger than 2 GB and for sending one to the disk, which plain C11 leaves out
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "host.h"
#include "kit.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

// what the page calls, by name (kit.c, and the console's own)
uint8_t *dp_rom(uint32_t size);
char *dp_start_point(uint32_t size);
void dp_step(uint32_t buttons);

#define PATH_MOST 4096
static char problem[PATH_MOST + 160];
static int has_problem;

const char *kit_host_problem(void) { return has_problem ? problem : NULL; }
void kit_host_forget(void) { has_problem = 0; }

// what went wrong, the file it went wrong with, and the system's word for it when it has one
void kit_host_said(const char *what, const char *path, int reason) {
  const char *colon = path[0] ? ": " : "";
  if (reason) snprintf(problem, sizeof problem, "%s%s%s (%s)", what, colon, path, strerror(reason));
  else snprintf(problem, sizeof problem, "%s%s%s", what, colon, path);
  has_problem = 1;
}
static int went_wrong(const char *what, const char *path, int reason) {
  kit_host_said(what, path, reason);
  return 0;
}

int kit_host_copy(const char *path) {
  FILE *file = fopen(path, "rb");
  if (!file) return went_wrong("Can't read the copy", path, errno);
  // its size, by going to its end, which a file too big for this computer's numbers says no to
  long long size = -1;
#if defined(_WIN32)
  if (_fseeki64(file, 0, SEEK_END) == 0) size = _ftelli64(file);
  if (size >= 0 && _fseeki64(file, 0, SEEK_SET) != 0) size = -1;
#else
  if (fseeko(file, 0, SEEK_END) == 0) size = (long long)ftello(file);
  if (size >= 0 && fseeko(file, 0, SEEK_SET) != 0) size = -1;
#endif
  if (size < 0) {
    int reason = errno;
    fclose(file);
    return went_wrong("Can't tell how big the copy is", path, reason);
  }
  if (size > 0xFFFFFFFFLL) {
    fclose(file);
    return went_wrong("The copy is more than 4 GB, which only a disc is, and a disc is read as the game asks for it", path, 0);
  }
  // a game built from its module that has stopped gives no room, and has said why (host-module.c)
  uint8_t *bytes = dp_rom((uint32_t)size);
  if (!bytes) {
    fclose(file);
    return 0;
  }
  size_t got = size ? fread(bytes, 1, (size_t)size, file) : 0;
  // and nothing after it: a file that grew or shrank while it was read isn't the copy that was asked for
  int more = fgetc(file) != EOF, reason = ferror(file) ? errno : 0;
  fclose(file);
  if (got != (size_t)size || more) {
    // the game is left with no copy, never part of one
    dp_rom(0);
    return went_wrong("Can't read the copy to its end", path, reason);
  }
  return 1;
}

#define MAX_OPTIONAL_SLOTS 8u
typedef struct {
  FILE *file;
  uint32_t size;
} host_optional_slot;
static host_optional_slot optional_slots[MAX_OPTIONAL_SLOTS];

void kit_host_optional_clear(uint32_t slot) {
  if (slot >= MAX_OPTIONAL_SLOTS) return;
  if (optional_slots[slot].file) {
    fclose(optional_slots[slot].file);
    optional_slots[slot].file = NULL;
  }
  optional_slots[slot].size = 0u;
}

int kit_host_optional_at(uint32_t slot, const char *path) {
  if (slot == 0u || slot >= MAX_OPTIONAL_SLOTS || !path || !path[0]) {
    kit_host_said("Bad optional copy slot", path ? path : "", 0);
    return 0;
  }
  kit_host_optional_clear(slot);
  FILE *file = fopen(path, "rb");
  if (!file) return went_wrong("Can't read the copy", path, errno);
  long long size = -1;
#if defined(_WIN32)
  if (_fseeki64(file, 0, SEEK_END) == 0) size = _ftelli64(file);
  if (size >= 0 && _fseeki64(file, 0, SEEK_SET) != 0) size = -1;
#else
  if (fseeko(file, 0, SEEK_END) == 0) size = (long long)ftello(file);
  if (size >= 0 && fseeko(file, 0, SEEK_SET) != 0) size = -1;
#endif
  if (size <= 0 || size > 0xFFFFFFFFLL) {
    int reason = errno;
    fclose(file);
    return went_wrong(size == 0 ? "The copy file is empty" : "Can't tell how big the copy is", path, size < 0 ? reason : 0);
  }
  optional_slots[slot].file = file;
  optional_slots[slot].size = (uint32_t)size;
  return 1;
}

uint32_t host_optional_size(uint32_t slot) {
  if (slot >= MAX_OPTIONAL_SLOTS || !optional_slots[slot].file) return 0u;
  return optional_slots[slot].size;
}

uint32_t host_optional_read(uint32_t slot, uint32_t offset, uint8_t *dst, uint32_t size) {
  if (slot >= MAX_OPTIONAL_SLOTS || !optional_slots[slot].file || !dst || size == 0u) return 0u;
  uint32_t total = optional_slots[slot].size;
  if (offset >= total) return 0u;
  uint32_t avail = total - offset;
  uint32_t want = size < avail ? size : avail;
  FILE *file = optional_slots[slot].file;
#if defined(_WIN32)
  if (_fseeki64(file, (long long)offset, SEEK_SET) != 0) return 0u;
#else
  if (fseeko(file, (off_t)offset, SEEK_SET) != 0) return 0u;
#endif
  size_t got = fread(dst, 1u, (size_t)want, file);
  return (uint32_t)got;
}

void kit_host_start_point(const char *words) {
  size_t length = strlen(words);
  char *to = dp_start_point((uint32_t)length);
  if (to) memcpy(to, words, length);
}

static char save_path[PATH_MOST], save_new[PATH_MOST + 8];
static uint32_t saves, saves_lost;
static kit_host_save_hook save_hook;
static void *save_with;
static int in_frame;
static uint8_t *pending_save;
static uint32_t pending_save_size;
static uint32_t pending_save_cap;
static int pending_save_dirty;

static void release_pending_save(void) {
  free(pending_save);
  pending_save = NULL;
  pending_save_size = 0u;
  pending_save_cap = 0u;
  pending_save_dirty = 0;
}

void kit_host_on_save(kit_host_save_hook hook, void *with) {
  save_hook = hook;
  save_with = with;
  if (!hook && !with && !in_frame && !pending_save_dirty) {
    release_pending_save();
  }
}

static kit_unlock_fn unlock_hook;
static void *unlock_with;

void kit_host_on_unlock(kit_unlock_fn fn, void *userdata) {
  unlock_hook = fn;
  unlock_with = userdata;
}

static int valid_achievement_id(const char *id, size_t len) {
  if (!id || len == 0 || len > 64) return 0;
  for (size_t i = 0; i < len; i++) {
    char c = id[i];
    int lower = c >= 'a' && c <= 'z';
    int digit = c >= '0' && c <= '9';
    if (i == 0 ? !(lower || digit) : !(lower || digit || c == '-')) return 0;
  }
  return 1;
}

void host_unlock(const char *id, uint32_t size) {
  if (!id || size == 0 || size > 64u) return;
  if (!valid_achievement_id(id, size)) return;
  if (!unlock_hook) return;
  char buf[65];
  memcpy(buf, id, size);
  buf[size] = '\0';
  unlock_hook(buf, unlock_with);
}

int kit_host_save_at(const char *path) {
  if (strlen(path) >= sizeof save_path) return went_wrong("The save's path is too long", path, 0);
  strcpy(save_path, path);
  snprintf(save_new, sizeof save_new, "%s.tmp", path);
  release_pending_save();
  return 1;
}
uint32_t kit_host_saves(void) { return saves; }
uint32_t kit_host_saves_lost(void) { return saves_lost; }

// What the kit asks of the page (page.h). The bytes the file has, into the save memory the kit made, which holds 0xFF
// where the file has none: a file that isn't there is a cartridge never written, and one that can't be read is said.
void host_save_read(uint8_t *bytes, uint32_t size) {
  if (!save_path[0]) return;
  FILE *file = fopen(save_path, "rb");
#if defined(__vita__) || defined(__psp__) || defined(PSP) || defined(__3ds__) || defined(_3DS) || defined(DP_TEST_FAT32_SWAP)
  if (!file && errno == ENOENT) {
    char bak[PATH_MOST + 12];
    if (snprintf(bak, sizeof bak, "%s.bak", save_path) < (int)sizeof bak) {
      FILE *bf = fopen(bak, "rb");
      if (bf) {
        fclose(bf);
        if (rename(bak, save_path) == 0) {
          file = fopen(save_path, "rb");
        } else {
          file = fopen(bak, "rb");
        }
      }
    }
  }
#endif
  if (!file) {
    if (errno != ENOENT) went_wrong("Can't read the save", save_path, errno);
    return;
  }
  size_t got = fread(bytes, 1, size, file);
  (void)got;
  if (ferror(file)) went_wrong("Can't read the save", save_path, errno);
  fclose(file);
}

// on its way to the disk, not only to the system's own memory, before it takes the old save's place
static int on_disk(FILE *file) {
  if (fflush(file) != 0) return 0;
#if defined(_WIN32)
  return _commit(_fileno(file)) == 0;
#elif defined(__vita__) || defined(__psp__) || defined(PSP) || defined(__3ds__) || defined(_3DS) || defined(DP_TEST_FAT32_SWAP)
  return fsync(fileno(file)) == 0 || errno == ENOSYS || errno == EINVAL;
#else
  return fsync(fileno(file)) == 0;
#endif
}
// the new file in the old one's place, in one step, which the system either does or doesn't
static int takes_place(const char *from, const char *to) {
#if defined(_WIN32)
  // rename() there says no when the name is taken
  return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#elif defined(__vita__) || defined(__psp__) || defined(PSP) || defined(__3ds__) || defined(_3DS) || defined(DP_TEST_FAT32_SWAP)
  char bak[PATH_MOST + 12];
  if (snprintf(bak, sizeof bak, "%s.bak", to) >= (int)sizeof bak) return 0;
  (void)remove(bak);
  int had_old = (rename(to, bak) == 0);
  if (!had_old && errno != ENOENT) return 0;
  if (rename(from, to) != 0) {
    int reason = errno;
    if (had_old) (void)rename(bak, to);
    errno = reason;
    return 0;
  }
  if (had_old) (void)remove(bak);
  return 1;
#else
  return rename(from, to) == 0;
#endif
}

static void write_save_now(const uint8_t *bytes, uint32_t size) {
  if (!save_path[0]) return;
  FILE *file = fopen(save_new, "wb");
  int ok = file != NULL, reason = ok ? 0 : errno;
  if (ok && (fwrite(bytes, 1, size, file) != size || !on_disk(file))) {
    ok = 0;
    reason = errno;
  }
  if (file && fclose(file) != 0 && ok) {
    ok = 0;
    reason = errno;
  }
  if (ok && !takes_place(save_new, save_path)) {
    ok = 0;
#if defined(_WIN32)
    reason = 0;
#else
    reason = errno;
#endif
  }
  if (ok) {
    saves++;
    if (save_hook) save_hook(bytes, size, save_with);
    return;
  }
  // the save from before is still whole in its file: only the new one is lost, and what's left of it goes
  remove(save_new);
  saves_lost++;
  went_wrong("Can't keep the save", save_path, reason);
}

void kit_host_save_flush(void) {
  if (!pending_save_dirty) return;
  pending_save_dirty = 0;
  write_save_now(pending_save, pending_save_size);
}

void host_save_write(const uint8_t *bytes, uint32_t size) {
  if (!save_path[0]) return;
  if (in_frame) {
    if (size > pending_save_cap) {
      uint8_t *grown = (uint8_t *)realloc(pending_save, size ? size : 1u);
      if (!grown) {
        pending_save_dirty = 0;
        write_save_now(bytes, size);
        return;
      }
      pending_save = grown;
      pending_save_cap = size;
    }
    if (size && bytes) memcpy(pending_save, bytes, size);
    pending_save_size = size;
    pending_save_dirty = 1;
    return;
  }
  pending_save_dirty = 0;
  write_save_now(bytes, size);
}

int kit_host_frame(uint32_t buttons, kit_host_answer answer, void *with) {
  int again = 0;
  in_frame = 1;
  // a frame left paused by an answer that couldn't goes on from there, as the page's next call does
  if (kit_frame_paused()) {
    if (answer && !answer(with)) {
      in_frame = 0;
      kit_host_save_flush();
      return -1;
    }
    again++;
  }
  dp_step(buttons);
  while (kit_frame_paused()) {
    if (answer && !answer(with)) {
      in_frame = 0;
      kit_host_save_flush();
      return -1;
    }
    again++;
    dp_step(buttons);
  }
  in_frame = 0;
  kit_host_save_flush();
  return again;
}
