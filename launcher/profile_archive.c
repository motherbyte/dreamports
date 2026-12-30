/*
 * Portable single-file profile export and security-hardened import (.dpprofile)
 * for the Dreamports native launcher. Pure C11 with zero SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "profile_archive.h"
#include "achievements.h"
#include "controls.h"
#include "disc_hash.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <io.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#define DP_ARCHIVE_HEADER_BYTES 16u
#define DP_ARCHIVE_SHA1_BYTES 40u
#define DP_ARCHIVE_PATH_LEN_MAX 128u

typedef struct archive_entry {
  char path[DP_ARCHIVE_PATH_LEN_MAX + 1u];
  uint16_t path_len;
  uint32_t data_len;
  uint8_t *owned_data;
  const uint8_t *view_data;
} archive_entry;

static void set_err(char *buf, size_t sz, const char *msg) {
  if (!buf || sz == 0u) return;
  snprintf(buf, sz, "%s", msg ? msg : "");
}

static void put16be(uint8_t *dst, uint16_t v) {
  dst[0] = (uint8_t)(v >> 8);
  dst[1] = (uint8_t)(v & 0xFFu);
}

static void put32be(uint8_t *dst, uint32_t v) {
  dst[0] = (uint8_t)(v >> 24);
  dst[1] = (uint8_t)((v >> 16) & 0xFFu);
  dst[2] = (uint8_t)((v >> 8) & 0xFFu);
  dst[3] = (uint8_t)(v & 0xFFu);
}

static uint16_t get16be(const uint8_t *src) {
  return (uint16_t)(((uint16_t)src[0] << 8) | (uint16_t)src[1]);
}

static uint32_t get32be(const uint8_t *src) {
  return ((uint32_t)src[0] << 24) | ((uint32_t)src[1] << 16) |
         ((uint32_t)src[2] << 8) | (uint32_t)src[3];
}

int dp_profile_archive_path_valid(const char *path) {
  if (!path || !path[0]) return 0;
  if (strcmp(path, "settings.tsv") == 0) return 1;
  if (strcmp(path, "controls.tsv") == 0) return 1;
  if (strcmp(path, "achievements.jsonl") == 0) return 1;
  if (strcmp(path, "history.tsv") == 0) return 1;

  if (strncmp(path, "saves/", 6) != 0) return 0;
  const char *rest = path + 6;
  size_t rlen = strlen(rest);
  if (rlen <= 4u || rlen > DP_ACHIEVEMENT_ID_MAX + 4u) return 0;
  if (strcmp(rest + (rlen - 4u), ".sav") != 0) return 0;

  char game_id[DP_ACHIEVEMENT_ID_MAX + 1u];
  size_t glen = rlen - 4u;
  memcpy(game_id, rest, glen);
  game_id[glen] = '\0';
  return dp_achievement_id_valid(game_id);
}

static int path_is_symlink(const char *path) {
  if (!path || !path[0]) return 0;
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  if (attr == INVALID_FILE_ATTRIBUTES) return 0;
  return (attr & FILE_ATTRIBUTE_REPARSE_POINT) ? 1 : 0;
#else
  struct stat st;
  if (lstat(path, &st) != 0) return 0;
  return S_ISLNK(st.st_mode) ? 1 : 0;
#endif
}

static int dir_safe_existing(const char *path, char *err, size_t err_size) {
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  if (attr == INVALID_FILE_ATTRIBUTES) return 1;
  if (attr & FILE_ATTRIBUTE_REPARSE_POINT) {
    set_err(err, err_size, "Refusing to access symlinked profile folder.");
    return 0;
  }
  if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) {
    set_err(err, err_size, "Profile path is not a folder.");
    return 0;
  }
  return 1;
#else
  struct stat st;
  if (lstat(path, &st) != 0) {
    if (errno == ENOENT) return 1;
    set_err(err, err_size, "Can't inspect profile folder.");
    return 0;
  }
  if (S_ISLNK(st.st_mode)) {
    set_err(err, err_size, "Refusing to access symlinked profile folder.");
    return 0;
  }
  if (!S_ISDIR(st.st_mode)) {
    set_err(err, err_size, "Profile path is not a folder.");
    return 0;
  }
  return 1;
#endif
}

static int target_file_safe_for_write(const char *path, char *err, size_t err_size) {
  if (!path || !path[0]) {
    set_err(err, err_size, "Missing destination path.");
    return 0;
  }
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  if (attr == INVALID_FILE_ATTRIBUTES) return 1;
  if (attr & FILE_ATTRIBUTE_REPARSE_POINT) {
    set_err(err, err_size, "Refusing to overwrite a symlink.");
    return 0;
  }
  if (attr & FILE_ATTRIBUTE_DIRECTORY) {
    set_err(err, err_size, "Destination path is a folder.");
    return 0;
  }
  return 1;
#else
  struct stat st;
  if (lstat(path, &st) != 0) {
    if (errno == ENOENT) return 1;
    set_err(err, err_size, "Can't inspect destination file.");
    return 0;
  }
  if (S_ISLNK(st.st_mode)) {
    set_err(err, err_size, "Refusing to overwrite a symlink.");
    return 0;
  }
  if (!S_ISREG(st.st_mode)) {
    set_err(err, err_size, "Destination path is not a regular file.");
    return 0;
  }
  return 1;
#endif
}

/* Reads a regular non-symlink file; sets *out_exists=0 if absent or symlinked. */
static int read_regular_nonsymlink_file(
  const char *path,
  size_t max_bytes,
  int *out_exists,
  uint8_t **out_data,
  uint32_t *out_len,
  char *err,
  size_t err_size
) {
  if (out_exists) *out_exists = 0;
  if (out_data) *out_data = NULL;
  if (out_len) *out_len = 0u;

#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  if (attr == INVALID_FILE_ATTRIBUTES) return 1;
  if ((attr & FILE_ATTRIBUTE_REPARSE_POINT) || (attr & FILE_ATTRIBUTE_DIRECTORY)) return 1;
  FILE *f = fopen(path, "rb");
  if (!f) {
    if (errno == ENOENT) return 1;
    set_err(err, err_size, "Can't open profile file for export.");
    return 0;
  }
  struct _stat64 st;
  if (_fstat64(_fileno(f), &st) != 0 || (st.st_mode & _S_IFMT) != _S_IFREG || st.st_size < 0) {
    fclose(f);
    set_err(err, err_size, "Can't read profile file size.");
    return 0;
  }
  uint64_t fsz = (uint64_t)st.st_size;
#else
  struct stat lst;
  if (lstat(path, &lst) != 0) {
    if (errno == ENOENT) return 1;
    set_err(err, err_size, "Can't inspect profile file.");
    return 0;
  }
  if (!S_ISREG(lst.st_mode)) return 1;

  int flags = O_RDONLY;
#ifdef O_NOFOLLOW
  flags |= O_NOFOLLOW;
#endif
  int fd = open(path, flags);
  if (fd < 0) {
    if (errno == ENOENT || errno == ELOOP) return 1;
    set_err(err, err_size, "Can't open profile file for export.");
    return 0;
  }
  struct stat fst;
  if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) || fst.st_size < 0) {
    close(fd);
    set_err(err, err_size, "Profile file is not a regular file.");
    return 0;
  }
  FILE *f = fdopen(fd, "rb");
  if (!f) {
    close(fd);
    set_err(err, err_size, "Can't stream profile file.");
    return 0;
  }
  uint64_t fsz = (uint64_t)fst.st_size;
#endif

  if (fsz > (uint64_t)max_bytes) {
    fclose(f);
    set_err(err, err_size, "Profile file exceeds maximum supported size (16 MiB).");
    return 0;
  }

  size_t len = (size_t)fsz;
  uint8_t *buf = (uint8_t *)malloc(len > 0u ? len : 1u);
  if (!buf) {
    fclose(f);
    set_err(err, err_size, "Out of memory reading profile file.");
    return 0;
  }

  size_t done = 0u;
  while (done < len) {
    size_t got = fread(buf + done, 1u, len - done, f);
    if (got == 0u) {
      free(buf);
      fclose(f);
      set_err(err, err_size, "Failed reading profile file.");
      return 0;
    }
    done += got;
  }
  uint8_t extra_byte = 0u;
  if (fread(&extra_byte, 1u, 1u, f) != 0u) {
    free(buf);
    fclose(f);
    set_err(err, err_size, "Profile file changed during export.");
    return 0;
  }
  fclose(f);

  *out_exists = 1;
  *out_data = buf;
  *out_len = (uint32_t)len;
  return 1;
}

static int flush_fd_close(FILE *f) {
  int ok = (fflush(f) == 0);
#ifdef _WIN32
  if (ok && _commit(_fileno(f)) != 0) ok = 0;
#else
  if (ok && fsync(fileno(f)) != 0) ok = 0;
#endif
  if (fclose(f) != 0) ok = 0;
  return ok;
}

#ifndef _WIN32
static void fsync_parent_dir(const char *path) {
  if (!path || !path[0]) return;
  const char *slash = strrchr(path, '/');
  char dir[DP_PROFILE_PATH_MAX];
  if (!slash) {
    snprintf(dir, sizeof dir, ".");
  } else if (slash == path) {
    snprintf(dir, sizeof dir, "/");
  } else {
    size_t len = (size_t)(slash - path);
    if (len >= sizeof dir) return;
    memcpy(dir, path, len);
    dir[len] = '\0';
  }
  int dfd = open(dir, O_RDONLY);
  if (dfd >= 0) {
    (void)fsync(dfd);
    close(dfd);
  }
}
#endif

static int replace_atomic(const char *tmp_path, const char *target_path) {
#ifdef _WIN32
  return MoveFileExA(tmp_path, target_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
  if (rename(tmp_path, target_path) != 0) return 0;
  fsync_parent_dir(target_path);
  return 1;
#endif
}

static unsigned s_atomic_seq = 0u;

static int write_file_atomic_mode0600(
  const char *target_path,
  const uint8_t *data,
  size_t len,
  char *err,
  size_t err_size
) {
  if (!target_file_safe_for_write(target_path, err, err_size)) return 0;

  char tmp[DP_PROFILE_PATH_MAX + 48u];
#ifdef _WIN32
  unsigned long pid = (unsigned long)GetCurrentProcessId();
#else
  unsigned long pid = (unsigned long)getpid();
#endif
  unsigned seq = ++s_atomic_seq;
  if (snprintf(tmp, sizeof tmp, "%s.tmp.%lu.%u", target_path, pid, seq) >= (int)sizeof tmp) {
    set_err(err, err_size, "Destination path is too long.");
    return 0;
  }
  if (!target_file_safe_for_write(tmp, err, err_size)) return 0;

#ifdef _WIN32
  FILE *f = fopen(tmp, "wb");
  if (!f) {
    set_err(err, err_size, "Can't create temporary output file.");
    return 0;
  }
#else
  int flags = O_WRONLY | O_CREAT | O_EXCL;
#ifdef O_NOFOLLOW
  flags |= O_NOFOLLOW;
#endif
  int fd = open(tmp, flags, 0600);
  if (fd < 0 && errno == EEXIST) {
    flags = (flags & ~O_EXCL) | O_TRUNC;
    fd = open(tmp, flags, 0600);
  }
  if (fd < 0) {
    set_err(err, err_size, "Can't create temporary output file.");
    return 0;
  }
  (void)fchmod(fd, 0600);
  FILE *f = fdopen(fd, "wb");
  if (!f) {
    close(fd);
    remove(tmp);
    set_err(err, err_size, "Can't stream temporary output file.");
    return 0;
  }
#endif

  size_t off = 0u;
  int ok = 1;
  while (off < len) {
    size_t chunk = len - off;
    if (chunk > 65536u) chunk = 65536u;
    if (fwrite(data + off, 1u, chunk, f) != chunk) {
      ok = 0;
      break;
    }
    off += chunk;
  }
  if (!flush_fd_close(f)) ok = 0;
  if (ok && !replace_atomic(tmp, target_path)) ok = 0;
  if (!ok) {
    remove(tmp);
    set_err(err, err_size, "Failed writing output file cleanly.");
    return 0;
  }
  return 1;
}

static void chmod_0600_if_posix(const char *path) {
#ifdef _WIN32
  (void)path;
#else
  if (path && path[0] && !path_is_symlink(path)) (void)chmod(path, 0600);
#endif
}

static int read_entire_archive(
  const char *archive_path,
  uint8_t **out_buf,
  size_t *out_len,
  char *err,
  size_t err_size
) {
  *out_buf = NULL;
  *out_len = 0u;
  if (!archive_path || !archive_path[0]) {
    set_err(err, err_size, "Missing profile archive path.");
    return 0;
  }

  FILE *f = fopen(archive_path, "rb");
  if (!f) {
    set_err(err, err_size, "Can't open profile archive file.");
    return 0;
  }

  uint64_t fsz = 0u;
#ifdef _WIN32
  struct _stat64 st;
  if (_fstat64(_fileno(f), &st) != 0 || (st.st_mode & _S_IFMT) != _S_IFREG || st.st_size < 0) {
    fclose(f);
    set_err(err, err_size, "Profile archive must be a regular file.");
    return 0;
  }
  fsz = (uint64_t)st.st_size;
#else
  struct stat st;
  if (fstat(fileno(f), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0) {
    fclose(f);
    set_err(err, err_size, "Profile archive must be a regular file.");
    return 0;
  }
  fsz = (uint64_t)st.st_size;
#endif

  if (fsz < DP_ARCHIVE_HEADER_BYTES + DP_ARCHIVE_SHA1_BYTES) {
    fclose(f);
    set_err(err, err_size, "Profile archive is too small or truncated.");
    return 0;
  }
  if (fsz > DP_PROFILE_ARCHIVE_MAX_BYTES) {
    fclose(f);
    set_err(err, err_size, "Profile archive exceeds 64 MiB limit.");
    return 0;
  }

  size_t len = (size_t)fsz;
  uint8_t *buf = (uint8_t *)malloc(len);
  if (!buf) {
    fclose(f);
    set_err(err, err_size, "Out of memory reading profile archive.");
    return 0;
  }
  size_t done = 0u;
  while (done < len) {
    size_t got = fread(buf + done, 1u, len - done, f);
    if (got == 0u) {
      free(buf);
      fclose(f);
      set_err(err, err_size, "Profile archive appears truncated.");
      return 0;
    }
    done += got;
  }
  uint8_t extra = 0u;
  if (fread(&extra, 1u, 1u, f) != 0u) {
    free(buf);
    fclose(f);
    set_err(err, err_size, "Profile archive size changed during import.");
    return 0;
  }
  fclose(f);

  *out_buf = buf;
  *out_len = len;
  return 1;
}

static int compare_entries_by_path(const void *a, const void *b) {
  const archive_entry *ea = (const archive_entry *)a;
  const archive_entry *eb = (const archive_entry *)b;
  return strcmp(ea->path, eb->path);
}

static void free_entries(archive_entry *entries, uint32_t count) {
  if (!entries) return;
  for (uint32_t i = 0u; i < count; i++) free(entries[i].owned_data);
  free(entries);
}

static int collect_save_names(
  const char *saves_dir,
  char names[][128],
  uint32_t max_names,
  uint32_t *out_count
) {
  *out_count = 0u;
  if (!saves_dir || !saves_dir[0]) return 1;
  if (path_is_symlink(saves_dir)) return 1;

#ifdef _WIN32
  char pat[DP_PROFILE_PATH_MAX + 8u];
  if (snprintf(pat, sizeof pat, "%s\\*.sav", saves_dir) >= (int)sizeof pat) return 0;
  WIN32_FIND_DATAA fd;
  HANDLE h = FindFirstFileA(pat, &fd);
  if (h == INVALID_HANDLE_VALUE) return 1;
  do {
    if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
    char rel[160];
    if (snprintf(rel, sizeof rel, "saves/%s", fd.cFileName) >= (int)sizeof rel) continue;
    if (!dp_profile_archive_path_valid(rel)) continue;
    if (*out_count < max_names && strlen(fd.cFileName) < 128u) {
      size_t nlen = strlen(fd.cFileName);
      memcpy(names[*out_count], fd.cFileName, nlen + 1u);
      (*out_count)++;
    }
  } while (FindNextFileA(h, &fd));
  FindClose(h);
  return 1;
#else
  DIR *d = opendir(saves_dir);
  if (!d) return 1;
  struct dirent *de;
  while ((de = readdir(d)) != NULL) {
    if (de->d_name[0] == '.') continue;
    char rel[160];
    if (snprintf(rel, sizeof rel, "saves/%s", de->d_name) >= (int)sizeof rel) continue;
    if (!dp_profile_archive_path_valid(rel)) continue;
    char full[DP_PROFILE_PATH_MAX];
    if (snprintf(full, sizeof full, "%s/%s", saves_dir, de->d_name) >= (int)sizeof full) continue;
    struct stat st;
    if (lstat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
    if (*out_count < max_names && strlen(de->d_name) < 128u) {
      size_t nlen = strlen(de->d_name);
      memcpy(names[*out_count], de->d_name, nlen + 1u);
      (*out_count)++;
    }
  }
  closedir(d);
  return 1;
#endif
}

void dp_profile_archive_stats(
  const dp_profile *profile,
  uint32_t *out_saves,
  uint32_t *out_achievements
) {
  if (out_saves) *out_saves = 0u;
  if (out_achievements) *out_achievements = 0u;
  if (!profile) return;

  if (out_saves && profile->saves_dir[0]) {
    char (*names)[128] = (char (*)[128])calloc(DP_PROFILE_ARCHIVE_MAX_ENTRIES, sizeof *names);
    if (names) {
      uint32_t cnt = 0u;
      if (collect_save_names(profile->saves_dir, names, DP_PROFILE_ARCHIVE_MAX_ENTRIES, &cnt)) {
        *out_saves = cnt;
      }
      free(names);
    }
  }
  if (out_achievements && profile->achievements_path[0] && !path_is_symlink(profile->achievements_path)) {
    dp_achievements_store st;
    dp_achievements_init(&st, profile->achievements_path);
    char err[128];
    if (dp_achievements_load(&st, profile->achievements_path, err, sizeof err)) {
      *out_achievements = st.count;
    }
    dp_achievements_free(&st);
  }
}

static int add_export_file(
  archive_entry *entries,
  uint32_t *io_count,
  const char *archive_rel_path,
  const char *disk_path,
  char *err,
  size_t err_size
) {
  if (*io_count >= DP_PROFILE_ARCHIVE_MAX_ENTRIES) {
    set_err(err, err_size, "Profile exceeds 512 portable entries.");
    return 0;
  }
  int exists = 0;
  uint8_t *data = NULL;
  uint32_t len = 0u;
  if (!read_regular_nonsymlink_file(disk_path, DP_PROFILE_ARCHIVE_MAX_ENTRY_BYTES, &exists, &data, &len, err, err_size)) {
    return 0;
  }
  if (!exists) return 1;

  archive_entry *e = &entries[*io_count];
  memset(e, 0, sizeof *e);
  snprintf(e->path, sizeof e->path, "%s", archive_rel_path);
  e->path_len = (uint16_t)strlen(e->path);
  e->data_len = len;
  e->owned_data = data;
  e->view_data = data;
  (*io_count)++;
  return 1;
}

int dp_profile_export(
  const dp_profile *profile,
  const char *out_path,
  dp_profile_archive_summary *out_summary,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (out_summary) memset(out_summary, 0, sizeof *out_summary);
  if (!profile || !profile->dir[0] || !out_path || !out_path[0]) {
    set_err(err, err_size, "Missing profile or export file path.");
    return 0;
  }
  if (!dir_safe_existing(profile->dir, err, err_size) ||
      !dir_safe_existing(profile->saves_dir, err, err_size)) {
    return 0;
  }
  if (!target_file_safe_for_write(out_path, err, err_size)) return 0;

  archive_entry *entries = (archive_entry *)calloc(DP_PROFILE_ARCHIVE_MAX_ENTRIES, sizeof *entries);
  if (!entries) {
    set_err(err, err_size, "Out of memory preparing profile export.");
    return 0;
  }
  uint32_t count = 0u;
  dp_profile_archive_summary sum;
  memset(&sum, 0, sizeof sum);

  if (profile->settings_path[0]) {
    uint32_t before = count;
    if (!add_export_file(entries, &count, "settings.tsv", profile->settings_path, err, err_size)) {
      free_entries(entries, count);
      return 0;
    }
    if (count > before) sum.has_settings = 1;
  }
  if (profile->controls_path[0]) {
    uint32_t before = count;
    if (!add_export_file(entries, &count, "controls.tsv", profile->controls_path, err, err_size)) {
      free_entries(entries, count);
      return 0;
    }
    if (count > before) sum.has_controls = 1;
  }
  if (profile->achievements_path[0]) {
    uint32_t before = count;
    if (!add_export_file(entries, &count, "achievements.jsonl", profile->achievements_path, err, err_size)) {
      free_entries(entries, count);
      return 0;
    }
    if (count > before) {
      sum.has_achievements = 1;
      dp_achievements_store ast;
      dp_achievements_init(&ast, NULL);
      if (dp_achievements_load(&ast, profile->achievements_path, err, err_size)) {
        sum.achievement_count = ast.count;
      }
      dp_achievements_free(&ast);
    }
  }
  {
    char *hpath = (char *)malloc(DP_PROFILE_PATH_MAX + 24u);
    if (!hpath) {
      free_entries(entries, count);
      set_err(err, err_size, "Out of memory preparing history export.");
      return 0;
    }
    if (profile->history_path[0]) {
      snprintf(hpath, DP_PROFILE_PATH_MAX + 24u, "%s", profile->history_path);
    } else {
#ifdef _WIN32
      snprintf(hpath, DP_PROFILE_PATH_MAX + 24u, "%s\\history.tsv", profile->dir);
#else
      snprintf(hpath, DP_PROFILE_PATH_MAX + 24u, "%s/history.tsv", profile->dir);
#endif
    }
    int hok = add_export_file(entries, &count, "history.tsv", hpath, err, err_size);
    free(hpath);
    if (!hok) {
      free_entries(entries, count);
      return 0;
    }
  }

  if (profile->saves_dir[0] && !path_is_symlink(profile->saves_dir)) {
    char (*names)[128] = (char (*)[128])calloc(DP_PROFILE_ARCHIVE_MAX_ENTRIES, sizeof *names);
    if (!names) {
      free_entries(entries, count);
      set_err(err, err_size, "Out of memory scanning saves.");
      return 0;
    }
    uint32_t save_names = 0u;
    (void)collect_save_names(profile->saves_dir, names, DP_PROFILE_ARCHIVE_MAX_ENTRIES, &save_names);
    for (uint32_t i = 0u; i < save_names; i++) {
      char rel[160];
      char full[DP_PROFILE_PATH_MAX];
#ifdef _WIN32
      char sep = '\\';
#else
      char sep = '/';
#endif
      snprintf(rel, sizeof rel, "saves/%s", names[i]);
      if (snprintf(full, sizeof full, "%s%c%s", profile->saves_dir, sep, names[i]) >= (int)sizeof full) {
        free(names);
        free_entries(entries, count);
        set_err(err, err_size, "Save path too long for export.");
        return 0;
      }
      uint32_t before = count;
      if (!add_export_file(entries, &count, rel, full, err, err_size)) {
        free(names);
        free_entries(entries, count);
        return 0;
      }
      if (count > before) sum.save_count++;
    }
    free(names);
  }

  if (count > 1u) qsort(entries, count, sizeof entries[0], compare_entries_by_path);

  uint64_t total_bytes = (uint64_t)DP_ARCHIVE_HEADER_BYTES + (uint64_t)DP_ARCHIVE_SHA1_BYTES;
  for (uint32_t i = 0u; i < count; i++) {
    total_bytes += 6ULL + (uint64_t)entries[i].path_len + (uint64_t)entries[i].data_len;
  }
  if (total_bytes > DP_PROFILE_ARCHIVE_MAX_BYTES) {
    free_entries(entries, count);
    set_err(err, err_size, "Exported profile exceeds 64 MiB archive limit.");
    return 0;
  }

  uint8_t *out_buf = (uint8_t *)malloc((size_t)total_bytes);
  if (!out_buf) {
    free_entries(entries, count);
    set_err(err, err_size, "Out of memory building profile archive.");
    return 0;
  }

  size_t pos = 0u;
  memcpy(out_buf + pos, DP_PROFILE_ARCHIVE_MAGIC, 8u);
  pos += 8u;
  put32be(out_buf + pos, DP_PROFILE_ARCHIVE_VERSION);
  pos += 4u;
  put32be(out_buf + pos, count);
  pos += 4u;

  for (uint32_t i = 0u; i < count; i++) {
    const archive_entry *e = &entries[i];
    put16be(out_buf + pos, e->path_len);
    pos += 2u;
    put32be(out_buf + pos, e->data_len);
    pos += 4u;
    memcpy(out_buf + pos, e->path, e->path_len);
    pos += e->path_len;
    if (e->data_len > 0u && e->view_data) {
      memcpy(out_buf + pos, e->view_data, e->data_len);
      pos += e->data_len;
    }
  }

  dp_sha1_ctx ctx;
  dp_sha1_init(&ctx);
  dp_sha1_update(&ctx, out_buf, pos);
  char hex[41];
  dp_sha1_final_hex(&ctx, hex);
  memcpy(out_buf + pos, hex, DP_ARCHIVE_SHA1_BYTES);
  pos += DP_ARCHIVE_SHA1_BYTES;

  int ok = write_file_atomic_mode0600(out_path, out_buf, pos, err, err_size);
  free(out_buf);
  free_entries(entries, count);
  if (!ok) return 0;

  sum.archive_bytes = total_bytes;
  if (out_summary) *out_summary = sum;
  return 1;
}

static int validate_achievements_payload(
  const uint8_t *data,
  uint32_t len,
  uint32_t *out_records,
  char *err,
  size_t err_size
) {
  if (out_records) *out_records = 0u;
  if (len == 0u) return 1;
  const char *text = (const char *)data;
  if (memchr(text, '\0', len) != NULL) {
    set_err(err, err_size, "Imported achievements log contains binary bytes.");
    return 0;
  }

  uint32_t count = 0u;
  size_t pos = 0u;
  while (pos < (size_t)len) {
    const char *nl = (const char *)memchr(text + pos, '\n', (size_t)len - pos);
    size_t line_len = nl ? (size_t)(nl - (text + pos)) : ((size_t)len - pos);
    while (line_len > 0u && text[pos + line_len - 1u] == '\r') line_len--;
    if (line_len >= 2048u) {
      set_err(err, err_size, "Imported achievements record line is too long.");
      return 0;
    }
    if (line_len > 0u) {
      char line[2048];
      memcpy(line, text + pos, line_len);
      line[line_len] = '\0';
      char gid[128];
      char aid[DP_ACHIEVEMENT_ID_MAX + 1u];
      int64_t ts = 0;
      if (!dp_achievements_parse_line(line, gid, sizeof gid, aid, sizeof aid, &ts) ||
          !dp_achievement_id_valid(gid) || !dp_achievement_id_valid(aid)) {
        set_err(err, err_size, "Imported achievements log contains an invalid record.");
        return 0;
      }
      count++;
    }
    pos = nl ? (size_t)(nl - text) + 1u : (size_t)len;
  }

  if (out_records) *out_records = count;
  return 1;
}

static int files_equal_bytes(const char *path, const uint8_t *data, size_t len, int *out_exists, int *out_equal) {
  *out_exists = 0;
  *out_equal = 0;
  FILE *f = fopen(path, "rb");
  if (!f) {
    if (errno == ENOENT) return 1;
    return 0;
  }
  *out_exists = 1;

  uint8_t buf[16384];
  size_t pos = 0u;
  for (;;) {
    size_t got = fread(buf, 1u, sizeof buf, f);
    if (got > 0u) {
      if (pos + got > len || memcmp(buf, data + pos, got) != 0) {
        fclose(f);
        *out_equal = 0;
        return 1;
      }
      pos += got;
    }
    if (got < sizeof buf) {
      int bad = ferror(f);
      fclose(f);
      if (bad) return 0;
      *out_equal = (pos == len) ? 1 : 0;
      return 1;
    }
  }
}

static int path_exists_any(const char *path) {
  if (!path || !path[0]) return 0;
#ifdef _WIN32
  return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
#else
  struct stat st;
  return lstat(path, &st) == 0;
#endif
}

/* Picks <base>.bak first, then <base>.bak.1, .2, ... so repeat imports never overwrite an earlier backup. */
static int choose_backup_path(const char *base_path, char *out, size_t out_sz, char *err, size_t err_size) {
  if (snprintf(out, out_sz, "%s.bak", base_path) >= (int)out_sz) {
    set_err(err, err_size, "Destination backup path is too long.");
    return 0;
  }
  if (!target_file_safe_for_write(out, err, err_size)) return 0;
  if (!path_exists_any(out)) return 1;
  for (unsigned n = 1u; n <= 999u; n++) {
    if (snprintf(out, out_sz, "%s.bak.%u", base_path, n) >= (int)out_sz) {
      set_err(err, err_size, "Destination backup path is too long.");
      return 0;
    }
    if (!target_file_safe_for_write(out, err, err_size)) return 0;
    if (!path_exists_any(out)) return 1;
  }
  set_err(err, err_size, "Too many existing backup files.");
  return 0;
}

static int backup_existing_file(const char *src_path, const char *bak_path, char *err, size_t err_size) {
  int exists = 0;
  uint8_t *data = NULL;
  uint32_t len = 0u;
  if (!read_regular_nonsymlink_file(src_path, DP_PROFILE_ARCHIVE_MAX_ENTRY_BYTES, &exists, &data, &len, err, err_size)) {
    return 0;
  }
  if (!exists) {
    set_err(err, err_size, "Can't back up displaced local file.");
    return 0;
  }
  int ok = write_file_atomic_mode0600(bak_path, data, len, err, err_size);
  free(data);
  return ok;
}

int dp_profile_import(
  const dp_profile *profile,
  const char *archive_path,
  dp_profile_archive_summary *out_summary,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (out_summary) memset(out_summary, 0, sizeof *out_summary);
  if (!profile || !profile->dir[0] || !archive_path || !archive_path[0]) {
    set_err(err, err_size, "Missing profile or archive file path.");
    return 0;
  }

  /* Stage 1: Complete read and strict pre-flight validation BEFORE touching profile/. */
  int ok = 0;
  uint8_t *buf = NULL;
  size_t total_len = 0u;
  archive_entry *entries = NULL;
  dp_profile_settings *parsed_settings = NULL;
  dp_controls_store *parsed_controls = NULL;
  dp_profile *tmp_prof = NULL;
  dp_achievements_store local_ach;
  int local_ach_init = 0;
  dp_history_store parsed_hist;
  dp_history_store local_hist;
  dp_history_store_init(&parsed_hist);
  dp_history_store_init(&local_hist);
  char *hist_dst_path = NULL;

  if (!read_entire_archive(archive_path, &buf, &total_len, err, err_size)) goto cleanup;

  if (memcmp(buf, DP_PROFILE_ARCHIVE_MAGIC, 8u) != 0) {
    set_err(err, err_size, "Not a valid Dreamports profile archive.");
    goto cleanup;
  }
  uint32_t version = get32be(buf + 8u);
  if (version != DP_PROFILE_ARCHIVE_VERSION) {
    set_err(err, err_size, "Unsupported profile archive version.");
    goto cleanup;
  }
  uint32_t entry_count = get32be(buf + 12u);
  if (entry_count > DP_PROFILE_ARCHIVE_MAX_ENTRIES) {
    set_err(err, err_size, "Profile archive has too many entries.");
    goto cleanup;
  }

  size_t payload_end = total_len - DP_ARCHIVE_SHA1_BYTES;
  for (size_t i = 0u; i < DP_ARCHIVE_SHA1_BYTES; i++) {
    uint8_t c = buf[payload_end + i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
      set_err(err, err_size, "Profile archive integrity trailer is invalid.");
      goto cleanup;
    }
  }
  dp_sha1_ctx sha;
  dp_sha1_init(&sha);
  dp_sha1_update(&sha, buf, payload_end);
  char actual_hex[41];
  dp_sha1_final_hex(&sha, actual_hex);
  if (memcmp(actual_hex, buf + payload_end, DP_ARCHIVE_SHA1_BYTES) != 0) {
    set_err(err, err_size, "Profile archive is damaged or failed checksum verification.");
    goto cleanup;
  }

  if (entry_count > 0u) {
    entries = (archive_entry *)calloc(entry_count, sizeof *entries);
    if (!entries) {
      set_err(err, err_size, "Out of memory parsing profile archive.");
      goto cleanup;
    }
  }

  size_t pos = DP_ARCHIVE_HEADER_BYTES;
  const archive_entry *settings_entry = NULL;
  const archive_entry *controls_entry = NULL;
  const archive_entry *ach_entry = NULL;
  const archive_entry *hist_entry = NULL;

  for (uint32_t i = 0u; i < entry_count; i++) {
    if (payload_end - pos < 6u) {
      set_err(err, err_size, "Profile archive entry header is truncated.");
      goto cleanup;
    }
    uint16_t plen = get16be(buf + pos);
    uint32_t dlen = get32be(buf + pos + 2u);
    pos += 6u;
    if (plen == 0u || plen > DP_ARCHIVE_PATH_LEN_MAX || dlen > DP_PROFILE_ARCHIVE_MAX_ENTRY_BYTES) {
      set_err(err, err_size, "Profile archive entry size or path length is invalid.");
      goto cleanup;
    }
    if (payload_end - pos < (size_t)plen || (payload_end - pos - (size_t)plen) < (size_t)dlen) {
      set_err(err, err_size, "Profile archive entry data is truncated.");
      goto cleanup;
    }
    if (memchr(buf + pos, '\0', plen) != NULL) {
      set_err(err, err_size, "Profile archive contains an unsafe filename.");
      goto cleanup;
    }

    archive_entry *e = &entries[i];
    memcpy(e->path, buf + pos, plen);
    e->path[plen] = '\0';
    e->path_len = plen;
    e->data_len = dlen;
    e->view_data = buf + pos + plen;
    pos += (size_t)plen + (size_t)dlen;

    if (!dp_profile_archive_path_valid(e->path)) {
      set_err(err, err_size, "Profile archive contains a disallowed file path.");
      goto cleanup;
    }
    for (uint32_t prev = 0u; prev < i; prev++) {
      if (strcmp(entries[prev].path, e->path) == 0) {
        set_err(err, err_size, "Profile archive contains duplicate entry paths.");
        goto cleanup;
      }
    }

    if (strcmp(e->path, "settings.tsv") == 0) settings_entry = e;
    else if (strcmp(e->path, "controls.tsv") == 0) controls_entry = e;
    else if (strcmp(e->path, "achievements.jsonl") == 0) ach_entry = e;
    else if (strcmp(e->path, "history.tsv") == 0) hist_entry = e;
  }

  if (pos != payload_end) {
    set_err(err, err_size, "Profile archive has trailing unexpected bytes.");
    goto cleanup;
  }

  if (settings_entry) {
    parsed_settings = (dp_profile_settings *)calloc(1u, sizeof *parsed_settings);
    if (!parsed_settings) {
      set_err(err, err_size, "Out of memory validating settings.");
      goto cleanup;
    }
    if (!dp_profile_parse_settings_text(parsed_settings, (const char *)settings_entry->view_data, settings_entry->data_len)) {
      set_err(err, err_size, "Imported settings.tsv payload is invalid.");
      goto cleanup;
    }
  }
  if (controls_entry) {
    parsed_controls = (dp_controls_store *)calloc(1u, sizeof *parsed_controls);
    if (!parsed_controls) {
      set_err(err, err_size, "Out of memory validating controls.");
      goto cleanup;
    }
    if (!dp_controls_parse_text(parsed_controls, (const char *)controls_entry->view_data, controls_entry->data_len)) {
      set_err(err, err_size, "Imported controls.tsv payload is invalid.");
      goto cleanup;
    }
  }
  if (hist_entry) {
    if (!dp_profile_parse_history_text(&parsed_hist, (const char *)hist_entry->view_data, hist_entry->data_len)) {
      set_err(err, err_size, "Imported history.tsv payload is invalid.");
      goto cleanup;
    }
    hist_dst_path = (char *)malloc(DP_PROFILE_PATH_MAX + 24u);
    if (!hist_dst_path) {
      set_err(err, err_size, "Out of memory validating history path.");
      goto cleanup;
    }
    if (profile->history_path[0]) {
      snprintf(hist_dst_path, DP_PROFILE_PATH_MAX + 24u, "%s", profile->history_path);
    } else {
#ifdef _WIN32
      snprintf(hist_dst_path, DP_PROFILE_PATH_MAX + 24u, "%s\\history.tsv", profile->dir);
#else
      snprintf(hist_dst_path, DP_PROFILE_PATH_MAX + 24u, "%s/history.tsv", profile->dir);
#endif
    }
  }

  dp_profile_archive_summary sum;
  memset(&sum, 0, sizeof sum);
  sum.archive_bytes = (uint64_t)total_len;

  if (ach_entry) {
    if (!validate_achievements_payload(ach_entry->view_data, ach_entry->data_len, &sum.achievement_count, err, err_size)) {
      goto cleanup;
    }
    sum.has_achievements = 1;
  }

  /* Pre-flight target symlink safety checks before mutating anything on disk. */
  if (!dir_safe_existing(profile->dir, err, err_size) ||
      !dir_safe_existing(profile->saves_dir, err, err_size) ||
      (settings_entry && !target_file_safe_for_write(profile->settings_path, err, err_size)) ||
      (controls_entry && !target_file_safe_for_write(profile->controls_path, err, err_size)) ||
      (ach_entry && !target_file_safe_for_write(profile->achievements_path, err, err_size)) ||
      (hist_entry && !target_file_safe_for_write(hist_dst_path, err, err_size))) {
    goto cleanup;
  }

  for (uint32_t i = 0u; i < entry_count; i++) {
    const archive_entry *e = &entries[i];
    if (strncmp(e->path, "saves/", 6) != 0) continue;
    char dst[DP_PROFILE_PATH_MAX];
    char bak[DP_PROFILE_PATH_MAX + 24u];
#ifdef _WIN32
    char sep = '\\';
#else
    char sep = '/';
#endif
    if (snprintf(dst, sizeof dst, "%s%c%s", profile->saves_dir, sep, e->path + 6) >= (int)sizeof dst) {
      set_err(err, err_size, "Destination save path is too long.");
      goto cleanup;
    }
    if (!target_file_safe_for_write(dst, err, err_size) ||
        !choose_backup_path(dst, bak, sizeof bak, err, err_size)) {
      goto cleanup;
    }
  }
  if (settings_entry && path_exists_any(profile->settings_path)) {
    char sbak[DP_PROFILE_PATH_MAX + 24u];
    if (!choose_backup_path(profile->settings_path, sbak, sizeof sbak, err, err_size)) {
      goto cleanup;
    }
  }

  /* Stage 2: Pre-flight passed cleanly; create profile folders and apply non-destructively. */
  if (!dp_profile_ensure_dirs(profile->dir, err, err_size)) goto cleanup;

  for (uint32_t i = 0u; i < entry_count; i++) {
    const archive_entry *e = &entries[i];
    if (strncmp(e->path, "saves/", 6) != 0) continue;
    char dst[DP_PROFILE_PATH_MAX];
    char bak[DP_PROFILE_PATH_MAX + 24u];
#ifdef _WIN32
    char sep = '\\';
#else
    char sep = '/';
#endif
    if (snprintf(dst, sizeof dst, "%s%c%s", profile->saves_dir, sep, e->path + 6) >= (int)sizeof dst) {
      set_err(err, err_size, "Destination save path is too long.");
      goto cleanup;
    }

    int exists = 0;
    int equal = 0;
    if (!files_equal_bytes(dst, e->view_data, e->data_len, &exists, &equal)) {
      set_err(err, err_size, "Can't inspect existing local save file.");
      goto cleanup;
    }
    if (exists && !equal) {
      if (!choose_backup_path(dst, bak, sizeof bak, err, err_size)) goto cleanup;
      if (!backup_existing_file(dst, bak, err, err_size)) goto cleanup;
      sum.backup_count++;
    }
    if (!exists || !equal) {
      if (!write_file_atomic_mode0600(dst, e->view_data, e->data_len, err, err_size)) goto cleanup;
    }
    sum.save_count++;
  }

  if (ach_entry && ach_entry->data_len > 0u) {
    dp_achievements_init(&local_ach, profile->achievements_path);
    local_ach_init = 1;
    if (!dp_achievements_load(&local_ach, profile->achievements_path, err, err_size)) goto cleanup;
    const char *text = (const char *)ach_entry->view_data;
    size_t apos = 0u;
    while (apos < (size_t)ach_entry->data_len) {
      const char *nl = (const char *)memchr(text + apos, '\n', (size_t)ach_entry->data_len - apos);
      size_t llen = nl ? (size_t)(nl - (text + apos)) : ((size_t)ach_entry->data_len - apos);
      while (llen > 0u && text[apos + llen - 1u] == '\r') llen--;
      if (llen > 0u && llen < 2048u) {
        char line[2048];
        memcpy(line, text + apos, llen);
        line[llen] = '\0';
        char gid[128];
        char aid[DP_ACHIEVEMENT_ID_MAX + 1u];
        int64_t ts = 0;
        if (dp_achievements_parse_line(line, gid, sizeof gid, aid, sizeof aid, &ts)) {
          int mres = dp_achievements_merge_unlock(&local_ach, gid, aid, ts, err, err_size);
          if (mres < 0) goto cleanup;
          if (mres > 0) sum.achievement_added++;
        }
      }
      apos = nl ? (size_t)(nl - text) + 1u : (size_t)ach_entry->data_len;
    }
    chmod_0600_if_posix(profile->achievements_path);
  }

  if (settings_entry && parsed_settings) {
    tmp_prof = (dp_profile *)calloc(1u, sizeof *tmp_prof);
    if (!tmp_prof) {
      set_err(err, err_size, "Out of memory saving settings.");
      goto cleanup;
    }
    *tmp_prof = *profile;

    /* Back up existing settings.tsv and preserve machine-local display/server keys on import. */
    int set_exists = 0;
    int set_equal = 0;
    if (!files_equal_bytes(profile->settings_path, settings_entry->view_data, settings_entry->data_len,
                           &set_exists, &set_equal)) {
      set_err(err, err_size, "Can't inspect existing local settings.tsv.");
      goto cleanup;
    }
    if (set_exists) {
      if (!set_equal) {
        char set_bak[DP_PROFILE_PATH_MAX + 24u];
        if (!choose_backup_path(profile->settings_path, set_bak, sizeof set_bak, err, err_size) ||
            !backup_existing_file(profile->settings_path, set_bak, err, err_size)) {
          goto cleanup;
        }
      }
      if (dp_profile_load_settings(tmp_prof, err, err_size)) {
        parsed_settings->window_scale = tmp_prof->settings.window_scale;
        parsed_settings->integer_scale = tmp_prof->settings.integer_scale;
        parsed_settings->display_scale = tmp_prof->settings.display_scale;
        snprintf(parsed_settings->server_url, sizeof parsed_settings->server_url, "%s",
                 tmp_prof->settings.server_url);
        snprintf(parsed_settings->releases_url, sizeof parsed_settings->releases_url, "%s",
                 tmp_prof->settings.releases_url);
      }
    }

    tmp_prof->settings = *parsed_settings;
    if (!dp_profile_save_settings(tmp_prof, err, err_size)) goto cleanup;
    chmod_0600_if_posix(profile->settings_path);
    sum.has_settings = 1;
  }

  if (controls_entry && parsed_controls) {
    if (!dp_controls_save(parsed_controls, profile->controls_path, err, err_size)) goto cleanup;
    chmod_0600_if_posix(profile->controls_path);
    sum.has_controls = 1;
  }

  if (hist_entry) {
    if (!dp_profile_load_history(profile, &local_hist, err, err_size)) goto cleanup;
    if (!dp_history_store_merge(&local_hist, &parsed_hist)) {
      set_err(err, err_size, "Out of memory merging play history.");
      goto cleanup;
    }
    if (!dp_profile_save_history(profile, &local_hist, err, err_size)) goto cleanup;
    chmod_0600_if_posix(hist_dst_path);
  }

  if (out_summary) *out_summary = sum;
  ok = 1;

cleanup:
  if (local_ach_init) dp_achievements_free(&local_ach);
  dp_history_store_free(&local_hist);
  dp_history_store_free(&parsed_hist);
  free(hist_dst_path);
  free(tmp_prof);
  free(parsed_controls);
  free(parsed_settings);
  free(entries);
  free(buf);
  return ok;
}
