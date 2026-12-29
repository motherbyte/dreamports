/*
 * Player copy verification, slot auto-matching, disabled-extras reporting,
 * and atomic remembered-path persistence for the Dreamports native launcher.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "copies.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <direct.h>
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static void set_msg(char *buf, size_t size, const char *msg) {
  if (!buf || !size) return;
  snprintf(buf, size, "%s", msg ? msg : "");
}

static int eq_sha1_nocase(const char *a, const char *b) {
  if (!a || !b) return 0;
  for (int i = 0; i < 40; i++) {
    if (!a[i] || !b[i]) return 0;
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
  }
  return a[40] == '\0' && b[40] == '\0';
}

static const char *base_name_of(const char *path) {
  if (!path) return "";
  const char *s1 = strrchr(path, '/');
  const char *s2 = strrchr(path, '\\');
  const char *sep = s1 > s2 ? s1 : s2;
  return sep ? sep + 1 : path;
}

static int eq_nocase_n(const char *a, const char *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
  }
  return 1;
}

static int path_matches_extensions(const char *path, const char *extensions) {
  if (!extensions || !extensions[0]) return 1;
  if (!path || !path[0]) return 0;
  const char *base = base_name_of(path);
  size_t blen = strlen(base);
  const char *p = extensions;
  while (*p) {
    while (*p == ',' || *p == ';' || *p == ' ') p++;
    if (!*p) break;
    const char *start = p;
    while (*p && *p != ',' && *p != ';' && *p != ' ') p++;
    const char *tok = start;
    size_t tlen = (size_t)(p - start);
    if (tlen > 0 && tok[0] == '.') {
      tok++;
      tlen--;
    }
    if (tlen > 0 && blen > tlen && base[blen - tlen - 1] == '.' &&
        eq_nocase_n(base + blen - tlen, tok, tlen)) {
      return 1;
    }
  }
  return 0;
}

static int slot_fits_unpinned(const dp_copy_slot *slot, const char *path, uint64_t size_bytes) {
  if (!slot || slot->version_count != 0u) return 0;
  if (!path_matches_extensions(path, slot->extensions)) return 0;
  if (slot->max_bytes > 0u && size_bytes > slot->max_bytes) return 0;
  return 1;
}

static int find_open_unpinned_slot(
  const dp_copies_state *st,
  const uint8_t *assigned,
  const char *path,
  uint64_t size_bytes
) {
  for (uint32_t s = 0; s < st->slot_count; s++) {
    if (!st->slots[s].ready && !assigned[s] && slot_fits_unpinned(&st->info->copies[s], path, size_bytes)) {
      return (int)s;
    }
  }
  for (uint32_t s = 0; s < st->slot_count; s++) {
    if (!assigned[s] && slot_fits_unpinned(&st->info->copies[s], path, size_bytes)) {
      return (int)s;
    }
  }
  return -1;
}

static int is_compressed_archive_file(const char *path) {
  if (!path || !path[0]) return 0;
  if (path_matches_extensions(path, ".zip,.7z,.rar")) return 1;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  uint8_t magic[8];
  size_t got = fread(magic, 1u, sizeof magic, f);
  fclose(f);
  if (got >= 4u && magic[0] == 'P' && magic[1] == 'K' && (magic[2] == 3u || magic[2] == 5u || magic[2] == 7u)) {
    return 1;
  }
  if (got >= 6u && magic[0] == '7' && magic[1] == 'z' && magic[2] == 0xBCu &&
      magic[3] == 0xAFu && magic[4] == 0x27u && magic[5] == 0x1Cu) {
    return 1;
  }
  if (got >= 7u && memcmp(magic, "Rar!\x1A\x07", 6u) == 0) {
    return 1;
  }
  return 0;
}

static int slot_mentions_snes_ext(const dp_copy_slot *slot) {
  if (!slot || !slot->extensions) return 0;
  return strstr(slot->extensions, "sfc") != NULL || strstr(slot->extensions, "smc") != NULL ||
         strstr(slot->extensions, "SFC") != NULL || strstr(slot->extensions, "SMC") != NULL;
}

static int looks_like_snes_copier_header(const dp_copy_slot *slot, uint64_t size_bytes) {
  if (!slot || slot->kind != DP_COPY_CARTRIDGE) return 0;
  if (size_bytes <= 512u || (size_bytes % 1024u) != 512u) return 0;
  if (slot_mentions_snes_ext(slot)) return 1;
  if (slot->versions) {
    for (uint32_t i = 0u; i < slot->version_count; i++) {
      if (slot->versions[i].size_bytes > 0u && slot->versions[i].size_bytes == size_bytes - 512u) {
        return 1;
      }
    }
  }
  return 0;
}

static void format_expected_versions(const dp_copy_slot *slot, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  out[0] = '\0';
  if (!slot || !slot->versions || slot->version_count == 0u) return;
  size_t pos = 0u;
  uint32_t shown = 0u;
  uint32_t named = 0u;
  for (uint32_t i = 0u; i < slot->version_count; i++) {
    const char *nm = slot->versions[i].name;
    if (!nm || !nm[0]) continue;
    named++;
    if (shown >= 2u) continue;
    int w = snprintf(out + pos, out_sz - pos, "%s%.48s", shown ? ", " : "", nm);
    if (w > 0 && pos + (size_t)w < out_sz) {
      pos += (size_t)w;
      shown++;
    }
  }
  if (named > shown && pos + 16u < out_sz) {
    snprintf(out + pos, out_sz - pos, " (+%u more)", (unsigned)(named - shown));
  }
}

static void format_mismatch_diagnostic(
  const dp_copy_slot *slot,
  const char *path,
  const dp_hash_result *hr,
  char *err,
  size_t err_size
) {
  if (!err || err_size == 0u) return;
  const char *base = base_name_of(path);
  const char *lbl = (slot && slot->label && slot->label[0]) ? slot->label : "slot";
  char short_hash[13];
  snprintf(short_hash, sizeof short_hash, "%.12s", (hr && hr->sha1[0]) ? hr->sha1 : "");

  if (is_compressed_archive_file(path)) {
    snprintf(err, err_size,
             "%s is a compressed archive and did not match %s. Unzip it first and choose the game file inside.",
             base, lbl);
    return;
  }
  if (slot && slot->kind == DP_COPY_DISC && path_matches_extensions(path, ".bin") &&
      (!hr || strcmp(hr->format, "cue") != 0)) {
    snprintf(err, err_size,
             "%s is a loose .bin track and did not match %s. Choose its .cue sheet (or a .chd/.iso) instead.",
             base, lbl);
    return;
  }
  if (slot && hr && looks_like_snes_copier_header(slot, hr->size_bytes)) {
    snprintf(err, err_size,
             "%s has an extra 512-byte copier header and did not match %s. Use an unheadered .sfc copy (SHA-1 %s).",
             base, lbl, short_hash);
    return;
  }
  char expected[128];
  format_expected_versions(slot, expected, sizeof expected);
  if (expected[0]) {
    snprintf(err, err_size, "%s did not match %s (expected %s; SHA-1 %s).", base, lbl, expected, short_hash);
  } else {
    snprintf(err, err_size, "%s did not match supported version for %s (SHA-1 %s).", base, lbl, short_hash);
  }
}

static void format_unpinned_rejection(
  const dp_copy_slot *slot,
  const char *slot_label,
  const char *path,
  uint64_t size_bytes,
  char *err,
  size_t err_size
) {
  const char *lbl = (slot_label && slot_label[0]) ? slot_label : ((slot->label && slot->label[0]) ? slot->label : "slot");
  if (slot->extensions && slot->extensions[0] && !path_matches_extensions(path, slot->extensions)) {
    set_msg(err, err_size, "");
    if (err && err_size) {
      if (is_compressed_archive_file(path)) {
        snprintf(err, err_size,
                 "%s is a compressed archive and is not a supported file type for %s. Unzip it first (expected %s).",
                 base_name_of(path), lbl, slot->extensions);
      } else {
        snprintf(err, err_size, "%s is not a supported file type for %s (expected %s).",
                 base_name_of(path), lbl, slot->extensions);
      }
    }
    return;
  }
  if (slot->max_bytes > 0u && size_bytes > slot->max_bytes) {
    if (err && err_size) snprintf(err, err_size, "%s is too large for %s.", base_name_of(path), lbl);
    return;
  }
  if (err && err_size) snprintf(err, err_size, "%s did not match %s.", base_name_of(path), lbl);
}

static void refresh_slot_disabled_extras(dp_copies_state *st, uint32_t slot_idx) {
  if (!st || slot_idx >= st->slot_count) return;
  dp_copy_slot_state *slot = &st->slots[slot_idx];
  slot->disabled_extras[0] = '\0';
  if (slot->ready || !st->info || !st->info->extras) return;

  size_t pos = 0;
  for (uint32_t i = 0; i < st->extra_count; i++) {
    const dp_extra_desc *ex = &st->info->extras[i];
    if (!ex->needs_copy || strcmp(ex->needs_copy, slot->id) != 0) continue;
    const char *ename = (ex->name && ex->name[0]) ? ex->name : (ex->id ? ex->id : "Extra");
    if (pos > 0 && pos + 2u < sizeof slot->disabled_extras) {
      snprintf(slot->disabled_extras + pos, sizeof slot->disabled_extras - pos, ", ");
      pos = strlen(slot->disabled_extras);
    }
    if (pos < sizeof slot->disabled_extras) {
      snprintf(slot->disabled_extras + pos, sizeof slot->disabled_extras - pos, "%s", ename);
      pos = strlen(slot->disabled_extras);
    }
  }
}

static void refresh_all_disabled_extras(dp_copies_state *st) {
  for (uint32_t i = 0; i < st->slot_count; i++) {
    refresh_slot_disabled_extras(st, i);
  }
  if (!st->info || !st->info->extras) return;
  for (uint32_t i = 0; i < st->extra_count; i++) {
    if (!dp_copies_extra_available(st, i)) st->extra_enabled[i] = 0u;
  }
}

static void activate_slot(
  dp_copies_state *st,
  uint32_t idx,
  const char *path,
  const dp_hash_result *hash,
  const char *ver_name,
  int mark_saved,
  const char *status_msg
) {
  dp_copy_slot_state *slot = &st->slots[idx];
  slot->ready = 1;
  slot->saved = mark_saved ? 1 : 0;
  slot->missing_saved = 0;
  snprintf(slot->path, sizeof slot->path, "%s", path ? path : "");
  snprintf(slot->sha1, sizeof slot->sha1, "%s", hash->sha1);
  slot->size_bytes = hash->size_bytes;
  snprintf(slot->mark, sizeof slot->mark, "%s", hash->mark);
  if (ver_name && ver_name[0]) {
    snprintf(slot->version_name, sizeof slot->version_name, "%s", ver_name);
  } else {
    snprintf(slot->version_name, sizeof slot->version_name, "%s", base_name_of(path));
  }
  slot->status_is_error = 0;
  if (status_msg && status_msg[0]) {
    snprintf(slot->status, sizeof slot->status, "%.255s", status_msg);
  } else {
    char tmp_msg[256];
    snprintf(tmp_msg, sizeof tmp_msg, "%.240s ready", slot->version_name);
    snprintf(slot->status, sizeof slot->status, "%s", tmp_msg);
  }

  /* Unlock default_on extras gated on this optional slot when attaching cleanly. */
  if (st->info && st->info->extras) {
    for (uint32_t i = 0; i < st->extra_count; i++) {
      const dp_extra_desc *ex = &st->info->extras[i];
      if (ex->needs_copy && strcmp(ex->needs_copy, slot->id) == 0 && ex->default_on) {
        st->extra_enabled[i] = 1u;
      }
    }
  }
  refresh_all_disabled_extras(st);
}

int dp_copies_store_default_path(char *out, size_t out_size) {
  if (!out || out_size < 16u) return 0;
#ifdef _WIN32
  const char *appdata = getenv("APPDATA");
  if (!appdata || !appdata[0]) return 0;
  int n = snprintf(out, out_size, "%s\\dreamports\\copies.tsv", appdata);
  return n > 0 && (size_t)n < out_size;
#else
  const char *xdg = getenv("XDG_CONFIG_HOME");
  if (xdg && xdg[0]) {
    int n = snprintf(out, out_size, "%s/dreamports/copies.tsv", xdg);
    return n > 0 && (size_t)n < out_size;
  }
  const char *home = getenv("HOME");
  if (!home || !home[0]) return 0;
  int n = snprintf(out, out_size, "%s/.config/dreamports/copies.tsv", home);
  return n > 0 && (size_t)n < out_size;
#endif
}

void dp_copies_init(dp_copies_state *st, const dp_module_info *info, const char *store_path) {
  if (!st) return;
  memset(st, 0, sizeof *st);
  st->info = info;
  st->remember = 1;
  if (store_path && store_path[0]) {
    snprintf(st->store_path, sizeof st->store_path, "%s", store_path);
  }
  if (!info) return;

  uint32_t sc = info->copy_count;
  if (sc > DP_COPIES_MAX_SLOTS) sc = DP_COPIES_MAX_SLOTS;
  st->slot_count = sc;
  for (uint32_t i = 0; i < sc; i++) {
    const dp_copy_slot *src = &info->copies[i];
    dp_copy_slot_state *dst = &st->slots[i];
    snprintf(dst->id, sizeof dst->id, "%s", src->id && src->id[0] ? src->id : (i == 0 ? "main" : "extra"));
    snprintf(dst->label, sizeof dst->label, "%s", src->label && src->label[0] ? src->label : dst->id);
    dst->kind = src->kind;
    dst->required = src->required ? 1 : 0;
  }

  uint32_t ec = info->extra_count;
  if (ec > DP_COPIES_MAX_EXTRAS) ec = DP_COPIES_MAX_EXTRAS;
  st->extra_count = ec;
  for (uint32_t i = 0; i < ec; i++) {
    const dp_extra_desc *ex = &info->extras[i];
    st->extra_enabled[i] = (!ex->needs_copy && ex->default_on) ? 1u : 0u;
  }
  refresh_all_disabled_extras(st);
}

/* --- Reading a copy once -------------------------------------------------------------------- */

/*
 * The last copies this run has read, so one is never read twice while it stays as it was: a file tried in one slot and
 * then another, or a copy kept for this visit only, which the store on disk doesn't hold.
 */
#define DP_READ_COPIES 8u
typedef struct read_copy {
  char path[DP_COPIES_PATH_MAX];
  int as_disc;
  dp_hash_result hash;
} read_copy;
static read_copy s_read_copies[DP_READ_COPIES];
static uint32_t s_read_copies_next;

#ifdef _WIN32
static INIT_ONCE s_read_copies_once = INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION s_read_copies_cs;
static BOOL CALLBACK init_read_copies_cs(PINIT_ONCE once, PVOID param, PVOID *ctx) {
  (void)once;
  (void)param;
  (void)ctx;
  InitializeCriticalSection(&s_read_copies_cs);
  return TRUE;
}
static void read_copies_lock(void) {
  (void)InitOnceExecuteOnce(&s_read_copies_once, init_read_copies_cs, NULL, NULL);
  EnterCriticalSection(&s_read_copies_cs);
}
static void read_copies_unlock(void) {
  LeaveCriticalSection(&s_read_copies_cs);
}
#else
static pthread_mutex_t s_read_copies_mu = PTHREAD_MUTEX_INITIALIZER;
static void read_copies_lock(void) {
  pthread_mutex_lock(&s_read_copies_mu);
}
static void read_copies_unlock(void) {
  pthread_mutex_unlock(&s_read_copies_mu);
}
#endif

/* dp_hash_file_image_ex(), but for a file whose mark is the one in `known` (may be NULL) or one this run has read. */
static int hash_once(
  const char *path,
  int as_disc,
  uint64_t max_bytes,
  const dp_hash_result *known,
  volatile int *cancel_flag,
  dp_hash_progress_fn on_progress,
  void *progress_userdata,
  dp_hash_result *out,
  char *err,
  size_t err_size
) {
  char mark[DP_IMAGE_MARK_SIZE];
  if (dp_image_mark(path, as_disc, mark)) {
    int hit = 0;
    if (known && strcmp(known->mark, mark) == 0) {
      *out = *known;
      hit = 1;
    } else {
      read_copies_lock();
      for (uint32_t i = 0; i < DP_READ_COPIES; i++) {
        const read_copy *r = &s_read_copies[i];
        if (r->as_disc == as_disc && strcmp(r->hash.mark, mark) == 0 && strcmp(r->path, path) == 0) {
          *out = r->hash;
          hit = 1;
          break;
        }
      }
      read_copies_unlock();
    }
    if (hit) {
      if (max_bytes > 0u && out->size_bytes > max_bytes) {
        set_msg(err, err_size, "The file is larger than the slot allows.");
        return 0;
      }
      if (on_progress) on_progress(out->size_bytes, out->size_bytes, progress_userdata);
      return 1;
    }
  }
  if (!dp_hash_file_image_ex(path, as_disc, max_bytes, cancel_flag, on_progress, progress_userdata, out, err, err_size)) {
    return 0;
  }
  if (out->mark[0] && strlen(path) < DP_COPIES_PATH_MAX) {
    read_copies_lock();
    read_copy *r = &s_read_copies[s_read_copies_next++ % DP_READ_COPIES];
    snprintf(r->path, sizeof r->path, "%s", path);
    r->as_disc = as_disc;
    r->hash = *out;
    read_copies_unlock();
  }
  return 1;
}

static int verify_slot_checked(
  const dp_copy_slot *slot,
  const char *path,
  const dp_hash_result *hr,
  char *out_version,
  size_t ver_size,
  char *err,
  size_t err_size
) {
  if (slot->max_bytes > 0u && hr->size_bytes > slot->max_bytes) {
    set_msg(err, err_size, "The file is larger than the slot allows.");
    return 0;
  }
  if (slot->version_count > 0 && slot->versions) {
    for (uint32_t i = 0; i < slot->version_count; i++) {
      const dp_copy_version *v = &slot->versions[i];
      if (!v->sha1 || !v->sha1[0]) continue;
      if (eq_sha1_nocase(hr->sha1, v->sha1)) {
        if (out_version && ver_size) {
          snprintf(out_version, ver_size, "%s", (v->name && v->name[0]) ? v->name : base_name_of(path));
        }
        return 1;
      }
    }
    format_mismatch_diagnostic(slot, path, hr, err, err_size);
    return 0;
  }
  if (slot->version_count == 0u && slot->extensions && slot->extensions[0] &&
      !path_matches_extensions(path, slot->extensions)) {
    format_unpinned_rejection(slot, slot->label, path, hr->size_bytes, err, err_size);
    return 0;
  }
  if (out_version && ver_size) {
    snprintf(out_version, ver_size, "%s", base_name_of(path));
  }
  return 1;
}

static int verify_slot(
  const dp_copy_slot *slot,
  const char *path,
  const dp_hash_result *known,
  dp_hash_result *hr,
  char *out_version,
  size_t ver_size,
  char *err,
  size_t err_size
) {
  if (!hash_once(path, slot->kind == DP_COPY_DISC, slot->max_bytes, known, NULL, NULL, NULL, hr, err, err_size)) {
    return 0;
  }
  return verify_slot_checked(slot, path, hr, out_version, ver_size, err, err_size);
}

int dp_copies_verify_slot_with_hash(
  const dp_copy_slot *slot,
  const char *path,
  const dp_hash_result *precomputed_hash,
  dp_hash_result *out_hash,
  char *out_version,
  size_t ver_size,
  char *err,
  size_t err_size
) {
  if (!slot || !path || !path[0]) {
    set_msg(err, err_size, "Missing copy slot or path.");
    return 0;
  }
  if (precomputed_hash && precomputed_hash->sha1[0]) {
    if (out_hash) *out_hash = *precomputed_hash;
    return verify_slot_checked(slot, path, precomputed_hash, out_version, ver_size, err, err_size);
  }
  dp_hash_result tmp_hash;
  return verify_slot(slot, path, NULL, out_hash ? out_hash : &tmp_hash, out_version, ver_size, err, err_size);
}

int dp_copies_verify_slot(
  const dp_copy_slot *slot,
  const char *path,
  dp_hash_result *out_hash,
  char *out_version,
  size_t ver_size,
  char *err,
  size_t err_size
) {
  return dp_copies_verify_slot_with_hash(slot, path, NULL, out_hash, out_version, ver_size, err, err_size);
}

/* --- TSV Escaping & Atomic File Store ------------------------------------------------------- */

/*
 * A line of the store. The last two, the copy's size as the game reads it and its mark, are only on a line whose copy has
 * a mark. A launcher from before #2667 reads the first five of any line, and gives none of the last two.
 */
typedef struct stored_entry {
  char game_id[128];
  char slot_id[128];
  char sha1[41];
  char version_name[256];
  char path[DP_COPIES_PATH_MAX];
  uint64_t size_bytes;
  char mark[DP_IMAGE_MARK_SIZE];
} stored_entry;

static int is_sha1_hex(const char *s) {
  for (int i = 0; i < 40; i++) {
    if (!isxdigit((unsigned char)s[i])) return 0;
  }
  return s[40] == '\0';
}

static void write_escaped(FILE *f, const char *s) {
  if (!s) return;
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '\\') fputs("\\\\", f);
    else if (c == '\t') fputs("\\t", f);
    else if (c == '\n') fputs("\\n", f);
    else if (c == '\r') fputs("\\r", f);
    else fputc((int)c, f);
  }
}

static const char *read_escaped_field(const char *p, char *out, size_t out_sz) {
  size_t pos = 0;
  while (*p && *p != '\t' && *p != '\n' && *p != '\r') {
    char ch = *p++;
    if (ch == '\\' && *p) {
      char esc = *p++;
      if (esc == 't') ch = '\t';
      else if (esc == 'n') ch = '\n';
      else if (esc == 'r') ch = '\r';
      else if (esc == '\\') ch = '\\';
      else ch = esc;
    }
    if (pos + 1u < out_sz) out[pos++] = ch;
  }
  out[pos] = '\0';
  if (*p == '\t') p++;
  return p;
}

static int parse_store_file(const char *store_path, stored_entry **out_entries, size_t *out_count) {
  *out_entries = NULL;
  *out_count = 0;
  if (!store_path || !store_path[0]) return 1;

  FILE *f = fopen(store_path, "r");
  if (!f) {
    if (errno == ENOENT) return 1;
    return 0;
  }

  size_t cap = 16u;
  stored_entry *arr = (stored_entry *)calloc(cap, sizeof *arr);
  if (!arr) {
    fclose(f);
    return 0;
  }

  char line[8192];
  size_t n = 0;
  while (fgets(line, sizeof line, f)) {
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
    if (len == 0 || line[0] == '#' || strcmp(line, "dp-copies-v1") == 0) continue;

    stored_entry e;
    memset(&e, 0, sizeof e);
    const char *p = line;
    p = read_escaped_field(p, e.game_id, sizeof e.game_id);
    p = read_escaped_field(p, e.slot_id, sizeof e.slot_id);
    p = read_escaped_field(p, e.sha1, sizeof e.sha1);
    p = read_escaped_field(p, e.version_name, sizeof e.version_name);
    p = read_escaped_field(p, e.path, sizeof e.path);
    if (!e.game_id[0] || !e.slot_id[0] || !e.path[0]) continue;
    char size_text[32];
    p = read_escaped_field(p, size_text, sizeof size_text);
    read_escaped_field(p, e.mark, sizeof e.mark);
    e.size_bytes = strtoull(size_text, NULL, 10);
    if (e.size_bytes == 0u || !is_sha1_hex(e.sha1) || !is_sha1_hex(e.mark)) {
      e.size_bytes = 0u;
      e.mark[0] = '\0';
    }

    if (n == cap) {
      cap *= 2u;
      stored_entry *grown = (stored_entry *)realloc(arr, cap * sizeof *arr);
      if (!grown) {
        free(arr);
        fclose(f);
        return 0;
      }
      arr = grown;
    }
    arr[n++] = e;
  }

  fclose(f);
  *out_entries = arr;
  *out_count = n;
  return 1;
}

static int ensure_parent_dir(const char *file_path) {
  char buf[DP_COPIES_PATH_MAX];
  if (snprintf(buf, sizeof buf, "%s", file_path) >= (int)sizeof buf) return 0;

  char *s1 = strrchr(buf, '/');
  char *s2 = strrchr(buf, '\\');
  char *sep = s1 > s2 ? s1 : s2;
  if (!sep) return 1;
  *sep = '\0';
  if (!buf[0]) return 1;

  for (char *p = buf + 1; *p; p++) {
    if (*p == '/' || *p == '\\') {
#ifdef _WIN32
      if (p == buf + 2 && buf[1] == ':') continue;
#endif
      char saved = *p;
      *p = '\0';
#ifdef _WIN32
      if (_mkdir(buf) != 0 && errno != EEXIST) return 0;
#else
      if (mkdir(buf, 0755) != 0 && errno != EEXIST) return 0;
#endif
      *p = saved;
    }
  }
#ifdef _WIN32
  if (_mkdir(buf) != 0 && errno != EEXIST) return 0;
#else
  if (mkdir(buf, 0755) != 0 && errno != EEXIST) return 0;
#endif
  return 1;
}

static int write_store_entries(const char *store_path, const stored_entry *entries, size_t count, char *err, size_t err_sz) {
  if (!ensure_parent_dir(store_path)) {
    set_msg(err, err_sz, "Can't create folder for remembered copies.");
    return 0;
  }
  char tmp[DP_COPIES_PATH_MAX + 8];
  if (snprintf(tmp, sizeof tmp, "%s.tmp", store_path) >= (int)sizeof tmp) {
    set_msg(err, err_sz, "Copy store path too long.");
    return 0;
  }

  FILE *f = fopen(tmp, "wb");
  if (!f) {
    set_msg(err, err_sz, "Can't open temporary copy store file.");
    return 0;
  }
  fputs("dp-copies-v1\n", f);
  for (size_t i = 0; i < count; i++) {
    write_escaped(f, entries[i].game_id);
    fputc('\t', f);
    write_escaped(f, entries[i].slot_id);
    fputc('\t', f);
    write_escaped(f, entries[i].sha1);
    fputc('\t', f);
    write_escaped(f, entries[i].version_name);
    fputc('\t', f);
    write_escaped(f, entries[i].path);
    if (entries[i].mark[0]) fprintf(f, "\t%llu\t%s", (unsigned long long)entries[i].size_bytes, entries[i].mark);
    fputc('\n', f);
  }
  if (fflush(f) != 0 || ferror(f)) {
    fclose(f);
    remove(tmp);
    set_msg(err, err_sz, "Failed writing copy store file.");
    return 0;
  }
#ifdef _WIN32
  int synced = (_commit(_fileno(f)) == 0);
#else
  int synced = (fsync(fileno(f)) == 0);
#endif
  if (fclose(f) != 0 || !synced) {
    remove(tmp);
    set_msg(err, err_sz, "Failed closing copy store file.");
    return 0;
  }
#ifdef _WIN32
  if (!MoveFileExA(tmp, store_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    remove(tmp);
    set_msg(err, err_sz, "Failed replacing copy store file.");
    return 0;
  }
#else
  if (rename(tmp, store_path) != 0) {
    remove(tmp);
    set_msg(err, err_sz, "Failed replacing copy store file.");
    return 0;
  }
  {
    const char *slash = strrchr(store_path, '/');
    if (slash) {
      char dir[DP_COPIES_PATH_MAX];
      size_t dlen = (size_t)(slash - store_path);
      if (dlen == 0u) snprintf(dir, sizeof dir, "/");
      else if (dlen < sizeof dir) {
        memcpy(dir, store_path, dlen);
        dir[dlen] = '\0';
      } else {
        dir[0] = '\0';
      }
      if (dir[0]) {
        int dfd = open(dir, O_RDONLY);
        if (dfd >= 0) {
          (void)fsync(dfd);
          close(dfd);
        }
      }
    }
  }
#endif
  return 1;
}

int dp_copies_load_remembered(dp_copies_state *st, char *err, size_t err_size) {
  if (!st || !st->info) return 0;
  if (!st->store_path[0]) return 1;

  stored_entry *entries = NULL;
  size_t count = 0;
  if (!parse_store_file(st->store_path, &entries, &count)) {
    set_msg(err, err_size, "Can't read remembered copies file.");
    return 0;
  }

  const char *gid = (st->info->game_id && st->info->game_id[0]) ? st->info->game_id : "game";
  int learned = 0;
  for (size_t i = 0; i < count; i++) {
    if (strcmp(entries[i].game_id, gid) != 0) continue;
    int idx = dp_copies_find_slot(st, entries[i].slot_id);
    if (idx < 0) continue;

    dp_hash_result known, hr;
    memset(&known, 0, sizeof known);
    memset(&hr, 0, sizeof hr);
    memcpy(known.sha1, entries[i].sha1, sizeof known.sha1);
    memcpy(known.mark, entries[i].mark, sizeof known.mark);
    known.size_bytes = entries[i].size_bytes;
    char ver[256];
    char verr[256];
    int fits = verify_slot(&st->info->copies[idx], entries[i].path, &known, &hr, ver, sizeof ver, verr, sizeof verr);
    /* what was read is kept even when it no longer fits, so a changed copy isn't read whole at every start either */
    if (hr.sha1[0] && (strcmp(hr.mark, entries[i].mark) != 0 || strcmp(hr.sha1, entries[i].sha1) != 0)) {
      memcpy(entries[i].sha1, hr.sha1, sizeof entries[i].sha1);
      memcpy(entries[i].mark, hr.mark, sizeof entries[i].mark);
      entries[i].size_bytes = hr.size_bytes;
      learned = 1;
    }
    if (fits) {
      activate_slot(st, (uint32_t)idx, entries[i].path, &hr, ver, 1, "Remembered on this device");
    } else {
      dp_copy_slot_state *slot = &st->slots[idx];
      slot->ready = 0;
      slot->saved = 1;
      slot->missing_saved = 1;
      slot->status_is_error = 1;
      snprintf(slot->path, sizeof slot->path, "%s", entries[i].path);
      snprintf(slot->status, sizeof slot->status, "Saved copy missing or changed: %s", base_name_of(entries[i].path));
    }
  }

  if (learned) (void)write_store_entries(st->store_path, entries, count, NULL, 0u);
  free(entries);
  refresh_all_disabled_extras(st);
  return 1;
}

int dp_copies_save(const dp_copies_state *st, char *err, size_t err_size) {
  if (!st || !st->info) return 0;
  if (!st->store_path[0]) return 1;

  stored_entry *existing = NULL;
  size_t ex_cnt = 0;
  if (!parse_store_file(st->store_path, &existing, &ex_cnt)) {
    set_msg(err, err_size, "Can't read existing copy store.");
    return 0;
  }

  const char *gid = (st->info->game_id && st->info->game_id[0]) ? st->info->game_id : "game";
  stored_entry *merged = (stored_entry *)calloc(ex_cnt + st->slot_count + 1u, sizeof *merged);
  if (!merged) {
    free(existing);
    set_msg(err, err_size, "Out of memory saving copy store.");
    return 0;
  }

  size_t out_n = 0;
  for (size_t i = 0; i < ex_cnt; i++) {
    if (strcmp(existing[i].game_id, gid) == 0) continue;
    merged[out_n++] = existing[i];
  }
  free(existing);

  if (st->remember) {
    for (uint32_t i = 0; i < st->slot_count; i++) {
      const dp_copy_slot_state *s = &st->slots[i];
      if (!s->ready || !s->saved || !s->path[0]) continue;
      stored_entry ne;
      memset(&ne, 0, sizeof ne);
      snprintf(ne.game_id, sizeof ne.game_id, "%s", gid);
      snprintf(ne.slot_id, sizeof ne.slot_id, "%s", s->id);
      snprintf(ne.sha1, sizeof ne.sha1, "%s", s->sha1);
      snprintf(ne.version_name, sizeof ne.version_name, "%s", s->version_name);
      snprintf(ne.path, sizeof ne.path, "%s", s->path);
      ne.size_bytes = s->size_bytes;
      snprintf(ne.mark, sizeof ne.mark, "%s", s->mark);
      merged[out_n++] = ne;
    }
  }

  int ok = write_store_entries(st->store_path, merged, out_n, err, err_size);
  free(merged);
  return ok;
}

/* --- Multi-file slot auto-matching and cue-track filtering ---------------------------------- */

static int same_file_path(const char *a, const char *b) {
  if (!a || !b) return 0;
#ifdef _WIN32
  while (*a && *b) {
    char ca = (*a == '\\') ? '/' : (char)tolower((unsigned char)*a);
    char cb = (*b == '\\') ? '/' : (char)tolower((unsigned char)*b);
    if (ca != cb) return 0;
    a++;
    b++;
  }
  return *a == '\0' && *b == '\0';
#else
  return strcmp(a, b) == 0;
#endif
}

static int find_matching_sha1_slot(const dp_copies_state *st, const char *sha1, int preferred_idx, const uint8_t *used, char *ver_out, size_t ver_sz) {
  if (!st || !st->info) return -1;
  if (preferred_idx >= 0 && (uint32_t)preferred_idx < st->slot_count) {
    const dp_copy_slot *sl = &st->info->copies[preferred_idx];
    for (uint32_t v = 0; v < sl->version_count; v++) {
      if (sl->versions[v].sha1 && eq_sha1_nocase(sha1, sl->versions[v].sha1)) {
        snprintf(ver_out, ver_sz, "%s", sl->versions[v].name ? sl->versions[v].name : "");
        return preferred_idx;
      }
    }
  }
  for (int pass = 0; pass < 2; pass++) {
    for (uint32_t i = 0; i < st->slot_count; i++) {
      if (pass == 0 && used[i]) continue;
      const dp_copy_slot *sl = &st->info->copies[i];
      for (uint32_t v = 0; v < sl->version_count; v++) {
        if (sl->versions[v].sha1 && eq_sha1_nocase(sha1, sl->versions[v].sha1)) {
          snprintf(ver_out, ver_sz, "%s", sl->versions[v].name ? sl->versions[v].name : "");
          return (int)i;
        }
      }
    }
  }
  (void)used;
  return -1;
}

int dp_copies_add_files_ex(
  dp_copies_state *st,
  const char *const *paths,
  int count,
  const char *preferred_slot_id,
  int persist,
  volatile int *cancel_flag,
  dp_hash_progress_fn on_progress,
  void *progress_userdata,
  char *note_buf,
  size_t note_size
) {
  if (note_buf && note_size) note_buf[0] = '\0';
  if (!st || !st->info || !paths || count <= 0 || st->slot_count == 0u) return 0;

  int has_disc_slot = 0;
  uint64_t max_allowed = 0;
  for (uint32_t i = 0; i < st->slot_count; i++) {
    if (st->info->copies[i].kind == DP_COPY_DISC) has_disc_slot = 1;
    uint64_t mb = st->info->copies[i].max_bytes;
    if (mb == 0u) {
      max_allowed = 0u;
      break;
    }
    if (mb > max_allowed) max_allowed = mb;
  }

  /* Collect track paths belonging to any .cue sheet present in the drop batch. */
  char (*cue_tracks)[4096] = calloc(128, sizeof *cue_tracks);
  int cue_track_count = 0;
  if (has_disc_slot && cue_tracks) {
    char (*tmp_tr)[4096] = calloc(99, sizeof *tmp_tr);
    if (tmp_tr) {
      for (int i = 0; i < count; i++) {
        int ntr = 0;
        char cerr[128];
        if (dp_cue_list_tracks(paths[i], tmp_tr, 99, &ntr, cerr, sizeof cerr)) {
          for (int k = 0; k < ntr && cue_track_count < 128; k++) {
            snprintf(cue_tracks[cue_track_count++], 4096, "%s", tmp_tr[k]);
          }
        }
      }
      free(tmp_tr);
    }
  }

  int pref_idx = preferred_slot_id ? dp_copies_find_slot(st, preferred_slot_id) : -1;
  uint8_t assigned[DP_COPIES_MAX_SLOTS] = {0};
  int accepted = 0;

  for (int i = 0; i < count; i++) {
    if (cancel_flag && *cancel_flag) {
      set_msg(note_buf, note_size, "Cancelled.");
      break;
    }
    const char *p = paths[i];
    if (!p || !p[0]) continue;

    int skip_track = 0;
    for (int k = 0; k < cue_track_count; k++) {
      if (same_file_path(p, cue_tracks[k])) {
        skip_track = 1;
        break;
      }
    }
    if (skip_track) continue;

    dp_hash_result hr;
    char err[256];
    if (!hash_once(p, has_disc_slot, max_allowed, NULL, cancel_flag, on_progress, progress_userdata, &hr, err, sizeof err)) {
      if (pref_idx >= 0) {
        st->slots[pref_idx].status_is_error = 1;
        snprintf(st->slots[pref_idx].status, sizeof st->slots[pref_idx].status, "%s", err);
      }
      set_msg(note_buf, note_size, err);
      if (cancel_flag && *cancel_flag) break;
      continue;
    }

    char ver[256] = {0};
    int match_idx = find_matching_sha1_slot(st, hr.sha1, pref_idx, assigned, ver, sizeof ver);

    if (match_idx < 0) {
      /* No fixed SHA-1 claimed this file: check preferred unpinned slot, else open unpinned slot. */
      if (pref_idx >= 0 && st->info->copies[pref_idx].version_count == 0u) {
        if (slot_fits_unpinned(&st->info->copies[pref_idx], p, hr.size_bytes)) {
          match_idx = pref_idx;
        } else {
          match_idx = find_open_unpinned_slot(st, assigned, p, hr.size_bytes);
          if (match_idx < 0) {
            char msg[256];
            format_unpinned_rejection(&st->info->copies[pref_idx], st->slots[pref_idx].label, p, hr.size_bytes, msg, sizeof msg);
            st->slots[pref_idx].status_is_error = 1;
            snprintf(st->slots[pref_idx].status, sizeof st->slots[pref_idx].status, "%s", msg);
            set_msg(note_buf, note_size, msg);
            continue;
          }
        }
      } else if (pref_idx >= 0 && count == 1) {
        /* Single file dropped onto a SHA-1-pinned slot that didn't match any slot's SHA-1. */
        char verr[256];
        const dp_copy_slot *pslot = &st->info->copies[pref_idx];
        int same_kind = ((pslot->kind == DP_COPY_DISC) == (hr.is_disc != 0)) ||
                        strcmp(hr.format, "disc") == 0 || strcmp(hr.format, "rom") == 0;
        dp_copies_verify_slot_with_hash(pslot, p, same_kind ? &hr : NULL, NULL, NULL, 0, verr, sizeof verr);
        st->slots[pref_idx].status_is_error = 1;
        snprintf(st->slots[pref_idx].status, sizeof st->slots[pref_idx].status, "%s", verr);
        set_msg(note_buf, note_size, verr);
        continue;
      } else {
        match_idx = find_open_unpinned_slot(st, assigned, p, hr.size_bytes);
      }
    }

    if (match_idx < 0) {
      char msg[256];
      const dp_copy_slot *matched_ext_slot = NULL;
      uint32_t matched_ext_idx = 0u;
      for (uint32_t s = 0; s < st->slot_count; s++) {
        if (st->info->copies[s].version_count == 0u &&
            path_matches_extensions(p, st->info->copies[s].extensions)) {
          matched_ext_slot = &st->info->copies[s];
          matched_ext_idx = s;
          break;
        }
      }
      if (matched_ext_slot && matched_ext_slot->max_bytes > 0u && hr.size_bytes > matched_ext_slot->max_bytes) {
        snprintf(msg, sizeof msg, "%s is too large for %s.", base_name_of(p), st->slots[matched_ext_idx].label);
      } else {
        const dp_copy_slot *diag_slot = (pref_idx >= 0) ? &st->info->copies[pref_idx] : &st->info->copies[0];
        format_mismatch_diagnostic(diag_slot, p, &hr, msg, sizeof msg);
      }
      if (pref_idx >= 0) {
        st->slots[pref_idx].status_is_error = 1;
        snprintf(st->slots[pref_idx].status, sizeof st->slots[pref_idx].status, "%s", msg);
      }
      set_msg(note_buf, note_size, msg);
      continue;
    }

    const dp_copy_slot *slot_desc = &st->info->copies[match_idx];
    if (slot_desc->max_bytes > 0u && hr.size_bytes > slot_desc->max_bytes) {
      char msg[256];
      snprintf(msg, sizeof msg, "%s is too large for %s.", base_name_of(p), st->slots[match_idx].label);
      st->slots[match_idx].status_is_error = 1;
      snprintf(st->slots[match_idx].status, sizeof st->slots[match_idx].status, "%s", msg);
      set_msg(note_buf, note_size, msg);
      continue;
    }

    assigned[match_idx] = 1u;
    int routed = (pref_idx >= 0 && pref_idx != match_idx && count == 1);
    activate_slot(st, (uint32_t)match_idx, p, &hr, ver, st->remember, NULL);
    accepted++;

    if (routed) {
      char rmsg[256];
      snprintf(rmsg, sizeof rmsg, "That was %s, so it went to its own row.", st->slots[match_idx].label);
      st->slots[pref_idx].status_is_error = 0;
      snprintf(st->slots[pref_idx].status, sizeof st->slots[pref_idx].status, "%s", rmsg);
      set_msg(note_buf, note_size, rmsg);
    } else if (!note_buf || !note_buf[0]) {
      set_msg(note_buf, note_size, st->slots[match_idx].status);
    }
  }

  free(cue_tracks);
  if (accepted > 0 && persist) {
    char serr[256];
    if (!dp_copies_save(st, serr, sizeof serr) && note_buf && note_size) {
      snprintf(note_buf, note_size, "%s", serr);
    }
  }
  return accepted;
}

int dp_copies_add_files(
  dp_copies_state *st,
  const char *const *paths,
  int count,
  const char *preferred_slot_id,
  int persist,
  char *note_buf,
  size_t note_size
) {
  return dp_copies_add_files_ex(st, paths, count, preferred_slot_id, persist, NULL, NULL, NULL, note_buf, note_size);
}

int dp_copies_remove_slot(dp_copies_state *st, const char *slot_id, int persist, char *note_buf, size_t note_size) {
  if (!st || !st->info) return 0;
  int idx = dp_copies_find_slot(st, slot_id);
  if (idx < 0) return 0;

  dp_copy_slot_state *s = &st->slots[idx];
  s->ready = 0;
  s->saved = 0;
  s->missing_saved = 0;
  s->path[0] = '\0';
  s->sha1[0] = '\0';
  s->size_bytes = 0u;
  s->mark[0] = '\0';
  s->version_name[0] = '\0';
  s->status_is_error = 0;

  refresh_all_disabled_extras(st);

  char msg[256];
  if (!s->required && s->disabled_extras[0]) {
    snprintf(msg, sizeof msg, "%.96s was removed; %.128s left off.", s->label, s->disabled_extras);
  } else {
    snprintf(msg, sizeof msg, "%.230s was removed.", s->label);
  }
  snprintf(s->status, sizeof s->status, "%s", msg);
  set_msg(note_buf, note_size, s->status);

  if (persist) {
    char serr[256];
    (void)dp_copies_save(st, serr, sizeof serr);
  }
  return 1;
}

int dp_copies_forget_all(dp_copies_state *st, char *err, size_t err_size) {
  if (!st || !st->info) return 0;
  for (uint32_t i = 0; i < st->slot_count; i++) {
    st->slots[i].saved = 0;
    st->slots[i].missing_saved = 0;
    if (!st->slots[i].ready) st->slots[i].path[0] = '\0';
  }
  int prev = st->remember;
  st->remember = 0;
  int ok = dp_copies_save(st, err, err_size);
  st->remember = prev;
  return ok;
}

int dp_copies_ready(const dp_copies_state *st) {
  if (!st) return 0;
  for (uint32_t i = 0; i < st->slot_count; i++) {
    if (st->slots[i].required && !st->slots[i].ready) return 0;
  }
  return 1;
}

int dp_copies_any_saved(const dp_copies_state *st) {
  if (!st) return 0;
  for (uint32_t i = 0; i < st->slot_count; i++) {
    if (st->slots[i].saved) return 1;
  }
  return 0;
}

int dp_copies_find_slot(const dp_copies_state *st, const char *slot_id) {
  if (!st || !slot_id) return -1;
  for (uint32_t i = 0; i < st->slot_count; i++) {
    if (strcmp(st->slots[i].id, slot_id) == 0) return (int)i;
  }
  return -1;
}

int dp_copies_extra_available(const dp_copies_state *st, uint32_t extra_index) {
  if (!st || !st->info || extra_index >= st->extra_count || !st->info->extras) return 0;
  const char *needs = st->info->extras[extra_index].needs_copy;
  if (!needs || !needs[0]) return 1;
  int idx = dp_copies_find_slot(st, needs);
  return idx >= 0 && st->slots[idx].ready;
}

int dp_copies_set_extra(dp_copies_state *st, const char *extra_id, int enabled, char *err, size_t err_size) {
  if (!st || !st->info || !extra_id || !st->info->extras) {
    set_msg(err, err_size, "Unknown extra.");
    return 0;
  }
  for (uint32_t i = 0; i < st->extra_count; i++) {
    if (st->info->extras[i].id && strcmp(st->info->extras[i].id, extra_id) == 0) {
      if (enabled && !dp_copies_extra_available(st, i)) {
        const char *needs = st->info->extras[i].needs_copy;
        int idx = dp_copies_find_slot(st, needs);
        const char *label = idx >= 0 ? st->slots[idx].label : needs;
        if (err && err_size) {
          snprintf(err, err_size, "%s stays off because %s is missing.", st->info->extras[i].name ? st->info->extras[i].name : extra_id, label);
        }
        return 0;
      }
      st->extra_enabled[i] = enabled ? 1u : 0u;
      return 1;
    }
  }
  set_msg(err, err_size, "Unknown extra.");
  return 0;
}

void dp_copies_disabled_extras_summary(const dp_copies_state *st, const char *slot_id, char *out, size_t out_size) {
  if (!out || !out_size) return;
  out[0] = '\0';
  if (!st || !st->info || !st->info->extras) return;

  size_t pos = 0;
  for (uint32_t i = 0; i < st->extra_count; i++) {
    const dp_extra_desc *ex = &st->info->extras[i];
    if (!ex->needs_copy || !ex->needs_copy[0]) continue;
    if (slot_id && strcmp(ex->needs_copy, slot_id) != 0) continue;
    if (dp_copies_extra_available(st, i)) continue;
    const char *ename = (ex->name && ex->name[0]) ? ex->name : (ex->id ? ex->id : "Extra");
    if (pos > 0 && pos + 2u < out_size) {
      snprintf(out + pos, out_size - pos, ", ");
      pos = strlen(out);
    }
    if (pos < out_size) {
      snprintf(out + pos, out_size - pos, "%s", ename);
      pos = strlen(out);
    }
  }
}

int dp_copies_apply_to_module(const dp_copies_state *st, const dp_module_api *api, char *err, size_t err_size) {
  if (!st || !api || !st->info) {
    set_msg(err, err_size, "Invalid launcher copy state or module API.");
    return 0;
  }
  for (uint32_t i = 0; i < st->slot_count; i++) {
    const dp_copy_slot_state *s = &st->slots[i];
    if (s->required && !s->ready) {
      if (err && err_size) snprintf(err, err_size, "Required copy is missing: %s", s->label);
      return 0;
    }
    if (s->ready) {
      if (!api->attach_copy(s->id, s->path)) {
        set_msg(err, err_size, api->last_error() ? api->last_error() : "Failed to attach copy.");
        return 0;
      }
    }
  }
  for (uint32_t i = 0; i < st->extra_count; i++) {
    const dp_extra_desc *ex = &st->info->extras[i];
    if (!ex->id) continue;
    int avail = dp_copies_extra_available(st, i);
    int want = (avail && st->extra_enabled[i]) ? 1 : 0;
    if (avail || api->extra_get(ex->id) != 0) {
      if (!api->extra_set(ex->id, want)) {
        set_msg(err, err_size, api->last_error() ? api->last_error() : "Failed to apply extra state.");
        return 0;
      }
    }
  }
  return 1;
}
