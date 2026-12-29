/*
 * Account-free, forge-independent signed module downloader for Dreamports.
 * Verifies manifest and module Ed25519 signatures BEFORE installing into
 * <profile>/modules/. Pure C11, MIT licensed, zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#define _FILE_OFFSET_BITS 64
#endif

#include "downloads.h"
#include "ed25519.h"
#include "module.h"
#include "net.h"
#include "profile.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <direct.h>
#include <io.h>
#include <process.h>
#include <windows.h>
#include <winhttp.h>
#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 0x00000800
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#endif
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <curl/curl.h>
#include <mach-o/dyld.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#endif
#endif

static atomic_uint s_stage_seq = 0;

static void make_stage_tag(char *out, size_t out_sz) {
  unsigned seq = atomic_fetch_add(&s_stage_seq, 1u) + 1u;
#ifdef _WIN32
  unsigned long pid = (unsigned long)_getpid();
#else
  unsigned long pid = (unsigned long)getpid();
#endif
  snprintf(out, out_sz, "%lu-%u", pid, seq);
}

static void fsync_parent_dir(const char *path) {
#ifdef _WIN32
  (void)path;
#else
  if (!path || !path[0]) return;
  const char *slash = strrchr(path, '/');
  char dir[2048];
  if (!slash) {
    snprintf(dir, sizeof dir, ".");
  } else if (slash == path) {
    snprintf(dir, sizeof dir, "/");
  } else {
    size_t dlen = (size_t)(slash - path);
    if (dlen >= sizeof dir) return;
    memcpy(dir, path, dlen);
    dir[dlen] = '\0';
  }
  int flags = O_RDONLY;
#ifdef O_DIRECTORY
  flags |= O_DIRECTORY;
#endif
  int fd = open(dir, flags);
  if (fd >= 0) {
    (void)fsync(fd);
    close(fd);
  }
#endif
}

static void set_err(char *buf, size_t sz, const char *msg) {
  if (!buf || sz == 0u) return;
  snprintf(buf, sz, "%s", msg ? msg : "Download failed.");
}

static int ensure_dir_private(const char *path) {
  if (!path || !path[0]) return 0;
#ifdef _WIN32
  if (_mkdir(path) == 0 || errno == EEXIST) return 1;
#else
  if (mkdir(path, 0700) == 0 || errno == EEXIST) return 1;
#endif
  return 0;
}

static int atomic_move_file(const char *src, const char *dst) {
#ifdef _WIN32
  return MoveFileExA(src, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ? 1 : 0;
#else
  if (rename(src, dst) != 0) return 0;
  fsync_parent_dir(dst);
  return 1;
#endif
}

static int file_exists_regular(const char *path) {
  if (!path || !path[0]) return 0;
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) ? 1 : 0;
#else
  struct stat st;
  return (stat(path, &st) == 0 && S_ISREG(st.st_mode)) ? 1 : 0;
#endif
}

int dp_downloads_valid_game_id(const char *s) {
  if (!s || !s[0]) return 0;
  size_t len = strlen(s);
  if (len == 0u || len > 64u) return 0;
  if (!((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= '0' && s[0] <= '9'))) return 0;
  for (size_t i = 1u; i < len; i++) {
    char c = s[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return 0;
  }
  return 1;
}

int dp_downloads_valid_filename(const char *s) {
  if (!s || !s[0]) return 0;
  const char *dot = strrchr(s, '.');
  if (!dot || dot == s) return 0;
  if (strcmp(dot, ".so") != 0 && strcmp(dot, ".dylib") != 0 && strcmp(dot, ".dll") != 0) return 0;
  size_t stem_len = (size_t)(dot - s);
  if (stem_len == 0u || stem_len > 64u) return 0;
  if (!((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= '0' && s[0] <= '9'))) return 0;
  for (size_t i = 1u; i < stem_len; i++) {
    char c = s[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return 0;
  }
  return 1;
}

static int parse_ver_parts(const char *s, uint32_t out_nums[3], const char **out_pre, size_t *out_pre_len) {
  if (!s || !s[0]) return 0;
  size_t len = strlen(s);
  if (len == 0u || len > 31u) return 0;
  const char *p = s;
  for (int k = 0; k < 3; k++) {
    if (!isdigit((unsigned char)*p)) return 0;
    uint32_t v = 0u;
    while (isdigit((unsigned char)*p)) {
      uint32_t d = (uint32_t)(*p - '0');
      if (v > (UINT32_MAX - d) / 10u) return 0;
      v = v * 10u + d;
      p++;
    }
    out_nums[k] = v;
    if (k < 2) {
      if (*p != '.') return 0;
      p++;
    }
  }
  const char *pre = NULL;
  size_t pre_len = 0u;
  if (*p == '-') {
    p++;
    if (!*p || *p == '+') return 0;
    pre = p;
    while (*p && *p != '+') {
      char c = *p;
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-')) {
        return 0;
      }
      p++;
    }
    pre_len = (size_t)(p - pre);
  }
  if (*p == '+') {
    p++;
    if (!*p) return 0;
    while (*p) {
      char c = *p;
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-')) {
        return 0;
      }
      p++;
    }
  }
  if (*p != '\0') return 0;
  if (out_pre) *out_pre = pre;
  if (out_pre_len) *out_pre_len = pre_len;
  return 1;
}

int dp_downloads_valid_version(const char *s) {
  uint32_t nums[3];
  return parse_ver_parts(s, nums, NULL, NULL);
}

int dp_downloads_compare_versions(const char *a, const char *b) {
  uint32_t na[3], nb[3];
  const char *pa = NULL, *pb = NULL;
  size_t la = 0u, lb = 0u;
  int va = parse_ver_parts(a, na, &pa, &la);
  int vb = parse_ver_parts(b, nb, &pb, &lb);
  if (!va && !vb) return 0;
  if (!va) return -1;
  if (!vb) return 1;
  for (int k = 0; k < 3; k++) {
    if (na[k] < nb[k]) return -1;
    if (na[k] > nb[k]) return 1;
  }
  if (!pa && !pb) return 0;
  if (!pa) return 1;
  if (!pb) return -1;
  size_t n = la < lb ? la : lb;
  int c = memcmp(pa, pb, n);
  if (c != 0) return c < 0 ? -1 : 1;
  if (la < lb) return -1;
  if (la > lb) return 1;
  return 0;
}

static int eq_nocase_suffix(const char *s, const char *suf) {
  size_t sl = strlen(s), xl = strlen(suf);
  if (sl < xl) return 0;
  const char *p = s + (sl - xl);
  for (size_t i = 0u; i < xl; i++) {
    if (tolower((unsigned char)p[i]) != tolower((unsigned char)suf[i])) return 0;
  }
  return 1;
}

int dp_downloads_valid_launcher_filename(const char *s) {
  if (!s || !s[0]) return 0;
  size_t len = strlen(s);
  if (len == 0u || len > 127u) return 0;
  if (!((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= '0' && s[0] <= '9'))) {
    return 0;
  }
  if (strstr(s, "..") != NULL) return 0;
  for (size_t i = 1u; i < len; i++) {
    char c = s[i];
    int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
             (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
    if (!ok) return 0;
  }
  if (eq_nocase_suffix(s, ".so") || eq_nocase_suffix(s, ".dylib") || eq_nocase_suffix(s, ".dll")) return 0;
  return 1;
}

static int parse_iso8601_utc(const char *s, uint64_t *out_ms) {
  if (!s || !out_ms) return 0;
  /* Strict YYYY-MM-DDTHH:MM:SS[.fff]Z */
  if (strlen(s) < 20u) return 0;
  for (int i = 0; i < 19; i++) {
    if (i == 4 || i == 7) {
      if (s[i] != '-') return 0;
    } else if (i == 10) {
      if (s[i] != 'T' && s[i] != 't') return 0;
    } else if (i == 13 || i == 16) {
      if (s[i] != ':') return 0;
    } else if (!isdigit((unsigned char)s[i])) {
      return 0;
    }
  }
  int yr = (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0');
  int mo = (s[5] - '0') * 10 + (s[6] - '0');
  int dy = (s[8] - '0') * 10 + (s[9] - '0');
  int hr = (s[11] - '0') * 10 + (s[12] - '0');
  int mn = (s[14] - '0') * 10 + (s[15] - '0');
  int sc = (s[17] - '0') * 10 + (s[18] - '0');
  if (yr < 1970 || mo < 1 || mo > 12 || hr > 23 || mn > 59 || sc > 59) return 0;
  static const int mdays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  int leap = (yr % 4 == 0 && (yr % 100 != 0 || yr % 400 == 0)) ? 1 : 0;
  int maxd = mdays[mo - 1] + (mo == 2 ? leap : 0);
  if (dy < 1 || dy > maxd) return 0;

  const char *p = s + 19;
  uint64_t ms = 0u;
  if (*p == '.') {
    p++;
    if (!isdigit((unsigned char)*p)) return 0;
    int mult = 100;
    while (isdigit((unsigned char)*p)) {
      if (mult >= 1) {
        ms += (uint64_t)((*p - '0') * mult);
        mult /= 10;
      }
      p++;
    }
  }
  if ((*p != 'Z' && *p != 'z') || p[1] != '\0') return 0;

  /* Howard Hinnant days-from-civil algorithm (pure integer UTC epoch seconds). */
  int64_t y = (int64_t)yr - (mo <= 2 ? 1 : 0);
  int64_t era = (y >= 0 ? y : y - 399) / 400;
  int64_t yoe = y - era * 400;
  int64_t doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + dy - 1;
  int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  int64_t days = era * 146097 + doe - 719468;
  if (days < 0) return 0;
  uint64_t secs = (uint64_t)days * 86400u + (uint64_t)hr * 3600u + (uint64_t)mn * 60u + (uint64_t)sc;
  *out_ms = secs * 1000u + ms;
  return 1;
}

int dp_downloads_compare_manifests(const dp_download_list *a, const dp_download_list *b) {
  if (!a && !b) return 0;
  if (!a) return -1;
  if (!b) return 1;
  if (a->manifest_serial > 0u && b->manifest_serial > 0u) {
    if (a->manifest_serial != b->manifest_serial) {
      return (a->manifest_serial > b->manifest_serial) ? 1 : -1;
    }
  } else if (a->manifest_serial > 0u) {
    return 1;
  } else if (b->manifest_serial > 0u) {
    return -1;
  }
  uint64_t ams = 0u, bms = 0u;
  int aok = parse_iso8601_utc(a->generated_at, &ams);
  int bok = parse_iso8601_utc(b->generated_at, &bms);
  if (aok && bok) {
    if (ams != bms) return (ams > bms) ? 1 : -1;
  } else if (aok) {
    return 1;
  } else if (bok) {
    return -1;
  }
  return 0;
}

static int valid_sha256_hex(const char *s, char out[65]) {
  if (!s) return 0;
  for (size_t i = 0u; i < 64u; i++) {
    char c = s[i];
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) out[i] = c;
    else if (c >= 'A' && c <= 'F') out[i] = (char)(c - 'A' + 'a');
    else return 0;
  }
  if (s[64] != '\0') return 0;
  out[64] = '\0';
  return 1;
}

static int valid_sha1_hex(const char *s, char out[41]) {
  if (!s) return 0;
  for (size_t i = 0u; i < 40u; i++) {
    char c = s[i];
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) out[i] = c;
    else if (c >= 'A' && c <= 'F') out[i] = (char)(c - 'A' + 'a');
    else return 0;
  }
  if (s[40] != '\0') return 0;
  out[40] = '\0';
  return 1;
}

static int valid_rad_nid(const char *s) {
  if (!s) return 0;
  size_t len = strlen(s);
  if (s[0] != 'z' || len < 21u || len > 65u) return 0;
  for (size_t i = 1u; i < len; i++) {
    char c = s[i];
    int ok = (c >= '1' && c <= '9') || (c >= 'A' && c <= 'H') ||
             (c >= 'J' && c <= 'N') || (c >= 'P' && c <= 'Z') ||
             (c >= 'a' && c <= 'k') || (c >= 'm' && c <= 'z');
    if (!ok) return 0;
  }
  return 1;
}

static int eq_nocase_prefix(const char *s, const char *p) {
  while (*p) {
    if (tolower((unsigned char)*s) != tolower((unsigned char)*p)) return 0;
    s++;
    p++;
  }
  return 1;
}

/* Splits a full release/asset URL into validated server origin + path/query, refusing downgrades. */
static int split_url_checked(
  const char *full_url,
  const char *base_hint,
  char *out_origin,
  size_t origin_sz,
  char *out_path,
  size_t path_sz
) {
  if (!full_url || !full_url[0] || !out_origin || !out_path) return 0;
  int base_https = base_hint && eq_nocase_prefix(base_hint, "https://");

  int is_https = eq_nocase_prefix(full_url, "https://");
  int is_http = eq_nocase_prefix(full_url, "http://");
  if (!is_https && !is_http) return 0;
  if (base_https && !is_https) return 0;

  const char *rest = full_url + (is_https ? 8u : 7u);
  const char *slash = strchr(rest, '/');
  size_t auth_len = slash ? (size_t)(slash - rest) : strlen(rest);
  if (auth_len == 0u || auth_len >= 240u) return 0;

  char raw_origin[256];
  snprintf(raw_origin, sizeof raw_origin, "%s://%.*s", is_https ? "https" : "http", (int)auth_len, rest);
  if (!dp_profile_normalize_server_url(raw_origin, out_origin, origin_sz)) return 0;

  const char *path = slash ? slash : "/";
  if (strlen(path) >= path_sz) return 0;
  snprintf(out_path, path_sz, "%s", path);
  return 1;
}

/* --- Strict Minimal JSON Scanner for Signed modules-manifest.json ---------------------- */

static const char *skip_ws(const char *p, const char *end) {
  while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
  return p;
}

static int parse_json_string(const char **pp, const char *end, char *out, size_t cap) {
  const char *p = skip_ws(*pp, end);
  if (p >= end || *p != '"') return 0;
  p++;
  size_t out_len = 0u;
  while (p < end) {
    char c = *p++;
    if (c == '"') {
      if (out && cap > 0u) out[out_len < cap ? out_len : cap - 1u] = '\0';
      *pp = p;
      return 1;
    }
    if (c == '\\') {
      if (p >= end) return 0;
      char esc = *p++;
      if (esc == '"' || esc == '\\' || esc == '/') c = esc;
      else if (esc == 'n') c = '\n';
      else if (esc == 'r') c = '\r';
      else if (esc == 't') c = '\t';
      else if (esc == 'u') {
        if (p + 4 > end) return 0;
        unsigned val = 0u;
        for (int k = 0; k < 4; k++) {
          char h = p[k];
          unsigned d;
          if (h >= '0' && h <= '9') d = (unsigned)(h - '0');
          else if (h >= 'a' && h <= 'f') d = 10u + (unsigned)(h - 'a');
          else if (h >= 'A' && h <= 'F') d = 10u + (unsigned)(h - 'A');
          else return 0;
          val = (val << 4) | d;
        }
        p += 4;
        c = (val >= 0x20u && val < 0x7Fu) ? (char)val : ' ';
      } else {
        return 0;
      }
    }
    if (out && out_len + 1u < cap) out[out_len++] = c;
  }
  return 0;
}

static int parse_json_u64(const char **pp, const char *end, uint64_t *out) {
  const char *p = skip_ws(*pp, end);
  if (p >= end || !isdigit((unsigned char)*p)) return 0;
  uint64_t v = 0u;
  while (p < end && isdigit((unsigned char)*p)) {
    uint64_t d = (uint64_t)(*p - '0');
    if (v > (UINT64_MAX - d) / 10u) return 0;
    v = v * 10u + d;
    p++;
  }
  *pp = p;
  *out = v;
  return 1;
}

static int skip_json_value(const char **pp, const char *end) {
  const char *p = skip_ws(*pp, end);
  if (p >= end) return 0;
  if (*p == '"') return parse_json_string(pp, end, NULL, 0u);
  if (*p == '{' || *p == '[') {
    char close = (*p == '{') ? '}' : ']';
    int depth = 0;
    int in_str = 0;
    while (p < end) {
      char c = *p++;
      if (in_str) {
        if (c == '\\') {
          if (p >= end) return 0;
          p++;
        } else if (c == '"') {
          in_str = 0;
        }
      } else {
        if (c == '"') in_str = 1;
        else if (c == '{' || c == '[') depth++;
        else if (c == '}' || c == ']') {
          depth--;
          if (depth == 0) {
            if (c != close) return 0;
            *pp = p;
            return 1;
          }
        }
      }
    }
    return 0;
  }
  if (isdigit((unsigned char)*p) || *p == '-') {
    if (*p == '-') p++;
    if (p >= end || !isdigit((unsigned char)*p)) return 0;
    while (p < end && (isdigit((unsigned char)*p) || *p == '.' || *p == 'e' || *p == 'E' || *p == '+' || *p == '-')) p++;
    *pp = p;
    return 1;
  }
  if (p + 4 <= end && memcmp(p, "true", 4) == 0) { *pp = p + 4; return 1; }
  if (p + 5 <= end && memcmp(p, "false", 5) == 0) { *pp = p + 5; return 1; }
  if (p + 4 <= end && memcmp(p, "null", 4) == 0) { *pp = p + 4; return 1; }
  return 0;
}

static void sanitize_single_line(char *s) {
  if (!s) return;
  for (size_t i = 0u; s[i]; i++) {
    if ((unsigned char)s[i] < 0x20u) s[i] = ' ';
  }
}

static int validate_companion_asset(
  const dp_download_asset *asset,
  const char *expected_a,
  const char *expected_b,
  size_t max_bytes,
  const char *base_hint,
  int *out_present,
  char *err,
  size_t err_size
) {
  *out_present = 0;
  int any = asset->filename[0] || asset->url[0] || asset->size_bytes != 0u || asset->sha256[0];
  if (!any) return 1;
  int name_ok = (expected_a && strcmp(asset->filename, expected_a) == 0) ||
                (expected_b && strcmp(asset->filename, expected_b) == 0);
  if (!name_ok || asset->size_bytes == 0u || asset->size_bytes > max_bytes || !asset->sha256[0]) {
    set_err(err, err_size, "Release manifest rejected: unsafe companion asset metadata.");
    return 0;
  }
  char orig[256];
  char *path_buf = (char *)malloc(1024u);
  if (!path_buf) return 0;
  int url_ok = split_url_checked(asset->url, base_hint, orig, sizeof orig, path_buf, 1024u);
  free(path_buf);
  if (!url_ok) {
    set_err(err, err_size, "Release manifest rejected: unsafe companion asset URL.");
    return 0;
  }
  *out_present = 1;
  return 1;
}

static int parse_module_object(
  const char **pp,
  const char *end,
  const char *base_hint,
  dp_download_item *out,
  char *err,
  size_t err_size
) {
  memset(out, 0, sizeof *out);
  const char *p = skip_ws(*pp, end);
  if (p >= end || *p != '{') return 0;
  p++;
  p = skip_ws(p, end);
  int first = 1;
  while (p < end && *p != '}') {
    if (!first) {
      if (*p != ',') return 0;
      p = skip_ws(p + 1, end);
    }
    first = 0;
    char key[64];
    if (!parse_json_string(&p, end, key, sizeof key)) return 0;
    p = skip_ws(p, end);
    if (p >= end || *p != ':') return 0;
    p = skip_ws(p + 1, end);

    if (strcmp(key, "game_id") == 0) {
      if (!parse_json_string(&p, end, out->game_id, sizeof out->game_id)) return 0;
    } else if (strcmp(key, "title") == 0) {
      if (!parse_json_string(&p, end, out->title, sizeof out->title)) return 0;
    } else if (strcmp(key, "platform") == 0) {
      if (!parse_json_string(&p, end, out->platform, sizeof out->platform)) return 0;
    } else if (strcmp(key, "year") == 0) {
      if (!parse_json_string(&p, end, out->year, sizeof out->year)) return 0;
    } else if (strcmp(key, "developer") == 0) {
      if (!parse_json_string(&p, end, out->developer, sizeof out->developer)) return 0;
    } else if (strcmp(key, "summary") == 0) {
      if (!parse_json_string(&p, end, out->summary, sizeof out->summary)) return 0;
    } else if (strcmp(key, "glow") == 0) {
      if (!parse_json_string(&p, end, out->glow, sizeof out->glow)) return 0;
    } else if (strcmp(key, "target") == 0) {
      if (!parse_json_string(&p, end, out->target, sizeof out->target)) return 0;
    } else if (strcmp(key, "abi_version") == 0) {
      uint64_t av = 0u;
      if (!parse_json_u64(&p, end, &av)) return 0;
      out->abi_version = (uint32_t)av;
    } else if (strcmp(key, "filename") == 0) {
      if (!parse_json_string(&p, end, out->filename, sizeof out->filename)) return 0;
    } else if (strcmp(key, "url") == 0) {
      if (!parse_json_string(&p, end, out->url, sizeof out->url)) return 0;
    } else if (strcmp(key, "sig_url") == 0) {
      if (!parse_json_string(&p, end, out->sig_url, sizeof out->sig_url)) return 0;
    } else if (strcmp(key, "size_bytes") == 0) {
      if (!parse_json_u64(&p, end, &out->size_bytes)) return 0;
    } else if (strcmp(key, "sha256") == 0) {
      char raw_hex[80];
      if (!parse_json_string(&p, end, raw_hex, sizeof raw_hex)) return 0;
      if (!valid_sha256_hex(raw_hex, out->sha256)) {
        set_err(err, err_size, "Release manifest contains invalid module sha256.");
        return 0;
      }
    } else if (strcmp(key, "entry_filename") == 0) {
      if (!parse_json_string(&p, end, out->entry_asset.filename, sizeof out->entry_asset.filename)) return 0;
    } else if (strcmp(key, "entry_url") == 0) {
      if (!parse_json_string(&p, end, out->entry_asset.url, sizeof out->entry_asset.url)) return 0;
    } else if (strcmp(key, "entry_size_bytes") == 0) {
      if (!parse_json_u64(&p, end, &out->entry_asset.size_bytes)) return 0;
    } else if (strcmp(key, "entry_sha256") == 0) {
      char raw_hex[80];
      if (!parse_json_string(&p, end, raw_hex, sizeof raw_hex)) return 0;
      if (!valid_sha256_hex(raw_hex, out->entry_asset.sha256)) {
        set_err(err, err_size, "Release manifest contains invalid entry sha256.");
        return 0;
      }
    } else if (strcmp(key, "preview_filename") == 0) {
      if (!parse_json_string(&p, end, out->preview_asset.filename, sizeof out->preview_asset.filename)) return 0;
    } else if (strcmp(key, "preview_url") == 0) {
      if (!parse_json_string(&p, end, out->preview_asset.url, sizeof out->preview_asset.url)) return 0;
    } else if (strcmp(key, "preview_size_bytes") == 0) {
      if (!parse_json_u64(&p, end, &out->preview_asset.size_bytes)) return 0;
    } else if (strcmp(key, "preview_sha256") == 0) {
      char raw_hex[80];
      if (!parse_json_string(&p, end, raw_hex, sizeof raw_hex)) return 0;
      if (!valid_sha256_hex(raw_hex, out->preview_asset.sha256)) {
        set_err(err, err_size, "Release manifest contains invalid preview sha256.");
        return 0;
      }
    } else if (strcmp(key, "proof_filename") == 0) {
      if (!parse_json_string(&p, end, out->proof_asset.filename, sizeof out->proof_asset.filename)) return 0;
    } else if (strcmp(key, "proof_url") == 0) {
      if (!parse_json_string(&p, end, out->proof_asset.url, sizeof out->proof_asset.url)) return 0;
    } else if (strcmp(key, "proof_size_bytes") == 0) {
      if (!parse_json_u64(&p, end, &out->proof_asset.size_bytes)) return 0;
    } else if (strcmp(key, "proof_sha256") == 0) {
      char raw_hex[80];
      if (!parse_json_string(&p, end, raw_hex, sizeof raw_hex)) return 0;
      if (!valid_sha256_hex(raw_hex, out->proof_asset.sha256)) {
        set_err(err, err_size, "Release manifest contains invalid proof sha256.");
        return 0;
      }
    } else {
      if (!skip_json_value(&p, end)) return 0;
    }
    p = skip_ws(p, end);
  }
  if (p >= end || *p != '}') return 0;
  *pp = p + 1;

  if (!dp_downloads_valid_game_id(out->game_id) ||
      !dp_downloads_valid_filename(out->filename) ||
      out->size_bytes == 0u || out->size_bytes > DP_VERIFY_MAX_MODULE_BYTES ||
      !out->sha256[0]) {
    set_err(err, err_size, "Release manifest rejected: unsafe module filename or invalid entry fields.");
    return 0;
  }

  char orig[256];
  char *path_buf = (char *)malloc(1024u);
  if (!path_buf) return 0;
  int urls_ok = split_url_checked(out->url, base_hint, orig, sizeof orig, path_buf, 1024u) &&
                split_url_checked(out->sig_url, base_hint, orig, sizeof orig, path_buf, 1024u);
  free(path_buf);
  if (!urls_ok) {
    set_err(err, err_size, "Release manifest rejected: unsafe asset download URL.");
    return 0;
  }

  char exp_a[128], exp_b[128];
  snprintf(exp_a, sizeof exp_a, "%s.entry.md", out->game_id);
  if (!validate_companion_asset(&out->entry_asset, exp_a, NULL, DP_VERIFY_MAX_ENTRY_BYTES,
                                base_hint, &out->entry_asset.present, err, err_size)) {
    return 0;
  }
  snprintf(exp_a, sizeof exp_a, "%s.webp", out->game_id);
  snprintf(exp_b, sizeof exp_b, "%s.png", out->game_id);
  if (!validate_companion_asset(&out->preview_asset, exp_a, exp_b, DP_VERIFY_MAX_PREVIEW_BYTES,
                                base_hint, &out->preview_asset.present, err, err_size)) {
    return 0;
  }
  snprintf(exp_a, sizeof exp_a, "%s.proof.json", out->game_id);
  if (!validate_companion_asset(&out->proof_asset, exp_a, NULL, DP_VERIFY_MAX_PROOF_BYTES,
                                base_hint, &out->proof_asset.present, err, err_size)) {
    return 0;
  }

  sanitize_single_line(out->title);
  sanitize_single_line(out->platform);
  sanitize_single_line(out->year);
  sanitize_single_line(out->developer);
  sanitize_single_line(out->summary);
  sanitize_single_line(out->glow);
  if (!out->title[0]) snprintf(out->title, sizeof out->title, "%s", out->game_id);
  return 1;
}

static int parse_launcher_object(
  const char **pp,
  const char *end,
  const char *base_hint,
  dp_launcher_release *out,
  char *err,
  size_t err_size
) {
  memset(out, 0, sizeof *out);
  const char *p = skip_ws(*pp, end);
  if (p >= end || *p != '{') return 0;
  p++;
  p = skip_ws(p, end);
  int first = 1;
  while (p < end && *p != '}') {
    if (!first) {
      if (*p != ',') return 0;
      p = skip_ws(p + 1, end);
    }
    first = 0;
    char key[64];
    if (!parse_json_string(&p, end, key, sizeof key)) return 0;
    p = skip_ws(p, end);
    if (p >= end || *p != ':') return 0;
    p = skip_ws(p + 1, end);

    if (strcmp(key, "version") == 0) {
      if (!parse_json_string(&p, end, out->version, sizeof out->version)) return 0;
    } else if (strcmp(key, "target") == 0) {
      if (!parse_json_string(&p, end, out->target, sizeof out->target)) return 0;
    } else if (strcmp(key, "filename") == 0) {
      if (!parse_json_string(&p, end, out->filename, sizeof out->filename)) return 0;
    } else if (strcmp(key, "url") == 0) {
      if (!parse_json_string(&p, end, out->url, sizeof out->url)) return 0;
    } else if (strcmp(key, "sig_url") == 0) {
      if (!parse_json_string(&p, end, out->sig_url, sizeof out->sig_url)) return 0;
    } else if (strcmp(key, "size_bytes") == 0) {
      if (!parse_json_u64(&p, end, &out->size_bytes)) return 0;
    } else if (strcmp(key, "sha256") == 0) {
      char raw_hex[80];
      if (!parse_json_string(&p, end, raw_hex, sizeof raw_hex)) return 0;
      if (!valid_sha256_hex(raw_hex, out->sha256)) {
        set_err(err, err_size, "Release manifest contains invalid launcher sha256.");
        return 0;
      }
    } else {
      if (!skip_json_value(&p, end)) return 0;
    }
    p = skip_ws(p, end);
  }
  if (p >= end || *p != '}') return 0;
  *pp = p + 1;

  if (!dp_downloads_valid_version(out->version) ||
      !dp_downloads_valid_launcher_filename(out->filename) ||
      out->size_bytes == 0u || out->size_bytes > DP_VERIFY_MAX_LAUNCHER_BYTES ||
      !out->sha256[0]) {
    set_err(err, err_size, "Release manifest rejected: unsafe launcher entry fields.");
    return 0;
  }

  char orig[256];
  char *path_buf = (char *)malloc(1024u);
  if (!path_buf) return 0;
  int urls_ok = split_url_checked(out->url, base_hint, orig, sizeof orig, path_buf, 1024u) &&
                split_url_checked(out->sig_url, base_hint, orig, sizeof orig, path_buf, 1024u);
  free(path_buf);
  if (!urls_ok) {
    set_err(err, err_size, "Release manifest rejected: unsafe launcher download URL.");
    return 0;
  }
  return 1;
}

static int parse_manifest_json(
  const char *json,
  size_t len,
  const char *base_hint,
  const char *target_triple,
  dp_download_list *out,
  char *err,
  size_t err_size
) {
  const char *p = skip_ws(json, json + len);
  const char *end = json + len;
  if (p >= end || *p != '{') {
    set_err(err, err_size, "Malformed release manifest JSON.");
    return 0;
  }
  p = skip_ws(p + 1, end);

  uint64_t version = 0u;
  int saw_modules = 0;
  int first = 1;
  dp_download_item *tmp_item = (dp_download_item *)malloc(sizeof *tmp_item);
  dp_launcher_release *tmp_launcher = (dp_launcher_release *)malloc(sizeof *tmp_launcher);
  if (!tmp_item || !tmp_launcher) {
    free(tmp_item);
    free(tmp_launcher);
    return 0;
  }

  while (p < end && *p != '}') {
    if (!first) {
      if (*p != ',') { free(tmp_item); free(tmp_launcher); return 0; }
      p = skip_ws(p + 1, end);
    }
    first = 0;
    char key[64];
    if (!parse_json_string(&p, end, key, sizeof key)) {
      free(tmp_item);
      free(tmp_launcher);
      set_err(err, err_size, "Malformed release manifest key.");
      return 0;
    }
    p = skip_ws(p, end);
    if (p >= end || *p != ':') { free(tmp_item); free(tmp_launcher); return 0; }
    p = skip_ws(p + 1, end);

    if (strcmp(key, "version") == 0) {
      if (!parse_json_u64(&p, end, &version)) { free(tmp_item); free(tmp_launcher); return 0; }
    } else if (strcmp(key, "serial") == 0) {
      if (!parse_json_u64(&p, end, &out->manifest_serial)) { free(tmp_item); free(tmp_launcher); return 0; }
    } else if (strcmp(key, "generated_at") == 0) {
      if (!parse_json_string(&p, end, out->generated_at, sizeof out->generated_at)) {
        free(tmp_item); free(tmp_launcher); return 0;
      }
      sanitize_single_line(out->generated_at);
    } else if (strcmp(key, "modules") == 0) {
      saw_modules = 1;
      if (p >= end || *p != '[') { free(tmp_item); free(tmp_launcher); return 0; }
      p = skip_ws(p + 1, end);
      int af = 1;
      while (p < end && *p != ']') {
        if (!af) {
          if (*p != ',') { free(tmp_item); free(tmp_launcher); return 0; }
          p = skip_ws(p + 1, end);
        }
        af = 0;
        if (!parse_module_object(&p, end, base_hint, tmp_item, err, err_size)) {
          free(tmp_item);
          free(tmp_launcher);
          return 0;
        }
        if (strcmp(tmp_item->target, target_triple) == 0 &&
            tmp_item->abi_version == DP_MODULE_ABI_VERSION &&
            out->count < DP_DOWNLOADS_MAX) {
          out->items[out->count++] = *tmp_item;
        }
        p = skip_ws(p, end);
      }
      if (p >= end || *p != ']') { free(tmp_item); free(tmp_launcher); return 0; }
      p++;
    } else if (strcmp(key, "launchers") == 0) {
      if (p >= end || *p != '[') { free(tmp_item); free(tmp_launcher); return 0; }
      p = skip_ws(p + 1, end);
      int af = 1;
      while (p < end && *p != ']') {
        if (!af) {
          if (*p != ',') { free(tmp_item); free(tmp_launcher); return 0; }
          p = skip_ws(p + 1, end);
        }
        af = 0;
        if (!parse_launcher_object(&p, end, base_hint, tmp_launcher, err, err_size)) {
          free(tmp_item);
          free(tmp_launcher);
          return 0;
        }
        if (strcmp(tmp_launcher->target, target_triple) == 0) {
          if (!out->launcher.present ||
              dp_downloads_compare_versions(tmp_launcher->version, out->launcher.version) > 0) {
            out->launcher = *tmp_launcher;
            out->launcher.present = 1;
          }
        }
        p = skip_ws(p, end);
      }
      if (p >= end || *p != ']') { free(tmp_item); free(tmp_launcher); return 0; }
      p++;
    } else {
      if (!skip_json_value(&p, end)) { free(tmp_item); free(tmp_launcher); return 0; }
    }
    p = skip_ws(p, end);
  }
  free(tmp_item);
  free(tmp_launcher);
  if (p >= end || *p != '}' || version != 1u || !saw_modules) {
    set_err(err, err_size, "Unsupported or malformed release manifest version.");
    return 0;
  }
  return 1;
}

typedef struct dl_xfer_ctx {
  volatile int *cancel_flag;
  dp_downloads_progress_fn on_progress;
  void *progress_userdata;
  const char *phase;
  uint64_t expected_size;
} dl_xfer_ctx;

static int dl_canceled(const dl_xfer_ctx *xfer) {
  return (xfer && xfer->cancel_flag && *xfer->cancel_flag != 0) ? 1 : 0;
}

static void dl_http_progress_bridge(uint64_t done, uint64_t total, void *userdata) {
  const dl_xfer_ctx *xfer = (const dl_xfer_ctx *)userdata;
  if (!xfer || !xfer->on_progress) return;
  uint64_t eff_total = total > 0u ? total : xfer->expected_size;
  xfer->on_progress(done, eff_total, xfer->phase ? xfer->phase : "Downloading", xfer->progress_userdata);
}

static int fetch_url_bytes(
  const char *full_url,
  const char *accept,
  size_t max_bytes,
  int is_large,
  const dl_xfer_ctx *xfer,
  dp_http_res *out,
  char *err,
  size_t err_size
) {
  if (dl_canceled(xfer)) {
    set_err(err, err_size, "Download cancelled.");
    return 0;
  }
  char orig[256];
  char *path_q = (char *)malloc(1024u);
  if (!path_q) {
    set_err(err, err_size, "Out of memory building download URL.");
    return 0;
  }
  if (!split_url_checked(full_url, full_url, orig, sizeof orig, path_q, 1024u)) {
    free(path_q);
    set_err(err, err_size, "Invalid or insecure release URL.");
    return 0;
  }
  dp_http_req req;
  memset(&req, 0, sizeof req);
  req.method = "GET";
  req.server_url = orig;
  req.path_query = path_q;
  req.max_redirects = DP_NET_MAX_REDIRECTS;
  req.max_response_bytes = max_bytes;
  req.accept = accept;
  if (is_large) {
    req.timeout_ms = 600000;
    req.idle_timeout_ms = 30000;
  } else {
    req.timeout_ms = 20000;
    req.idle_timeout_ms = 0;
  }
  if (xfer) {
    req.cancel_flag = xfer->cancel_flag;
    if (xfer->on_progress) {
      req.on_progress = dl_http_progress_bridge;
      req.progress_userdata = (void *)xfer;
    }
  }
  int ok = dp_http_request(&req, out, err, err_size);
  free(path_q);
  return ok;
}

/*
 * A file of a source that is a folder, read as a web answer is: 200 with its bytes, or 404 when it is not
 * there. A file over `max_bytes` is refused, as an answer that long is.
 */
static int read_local_file(
  const char *path,
  size_t max_bytes,
  const dl_xfer_ctx *xfer,
  dp_http_res *out,
  char *err,
  size_t err_size
) {
  memset(out, 0, sizeof *out);
  if (dl_canceled(xfer)) {
    set_err(err, err_size, "Download cancelled.");
    return 0;
  }
  FILE *f = fopen(path, "rb");
  if (!f) {
    out->status_code = 404;
    return 1;
  }
  uint64_t total_hint = xfer ? xfer->expected_size : 0u;
  if (total_hint == 0u && fseek(f, 0, SEEK_END) == 0) {
    long fsz = ftell(f);
    if (fsz > 0) total_hint = (uint64_t)fsz;
    (void)fseek(f, 0, SEEK_SET);
  }
  size_t cap = max_bytes > 0u ? max_bytes : DP_NET_MAX_RESPONSE_BYTES;
  size_t have = 0u;
  size_t room = 65536u < cap + 1u ? 65536u : cap + 1u;
  char *buf = (char *)malloc(room + 1u);
  if (!buf) {
    fclose(f);
    set_err(err, err_size, "Out of memory reading a release file.");
    return 0;
  }
  for (;;) {
    if (dl_canceled(xfer)) {
      free(buf);
      fclose(f);
      set_err(err, err_size, "Download cancelled.");
      return 0;
    }
    size_t chunk = room - have;
    if (chunk > 65536u) chunk = 65536u;
    size_t got = fread(buf + have, 1u, chunk, f);
    have += got;
    if (have > cap) {
      free(buf);
      fclose(f);
      set_err(err, err_size, "A release file in that folder is larger than a release file may be.");
      return 0;
    }
    if (got > 0u && xfer && xfer->on_progress) {
      xfer->on_progress((uint64_t)have, total_hint, xfer->phase ? xfer->phase : "Reading", xfer->progress_userdata);
    }
    if (got == 0u) break;
    if (have == room) {
      size_t more = room * 2u < cap + 1u ? room * 2u : cap + 1u;
      char *grown = (char *)realloc(buf, more + 1u);
      if (!grown) {
        free(buf);
        fclose(f);
        set_err(err, err_size, "Out of memory reading a release file.");
        return 0;
      }
      buf = grown;
      room = more;
    }
  }
  int bad = ferror(f);
  fclose(f);
  if (bad) {
    free(buf);
    set_err(err, err_size, "Could not read a release file in that folder.");
    return 0;
  }
  buf[have] = '\0';
  out->status_code = 200;
  out->body = buf;
  out->body_len = have;
  return 1;
}

/* A release file from wherever it is: over the web, or in a folder. */
static int fetch_location(
  const char *location,
  const char *accept,
  size_t max_bytes,
  int is_large,
  const dl_xfer_ctx *xfer,
  dp_http_res *out,
  char *err,
  size_t err_size
) {
  if (dp_profile_source_is_web(location)) return fetch_url_bytes(location, accept, max_bytes, is_large, xfer, out, err, err_size);
  return read_local_file(location, max_bytes, xfer, out, err, err_size);
}

/* --- Strict Minimal JSON Scanner for radicle-httpd v1 APIs ------------------------------- */

static void parse_radicle_meta_head(const char **pp, const char *end, char out_head[41]) {
  const char *p = skip_ws(*pp, end);
  if (p >= end || *p != '{') { (void)skip_json_value(pp, end); return; }
  p = skip_ws(p + 1, end);
  int first = 1;
  while (p < end && *p != '}') {
    if (!first) { if (*p != ',') break; p = skip_ws(p + 1, end); }
    first = 0;
    char key[64];
    if (!parse_json_string(&p, end, key, sizeof key)) break;
    p = skip_ws(p, end);
    if (p >= end || *p != ':') break;
    p = skip_ws(p + 1, end);
    if (strcmp(key, "head") == 0) {
      char val[64];
      if (parse_json_string(&p, end, val, sizeof val)) (void)valid_sha1_hex(val, out_head);
      else if (!skip_json_value(&p, end)) break;
    } else if (!skip_json_value(&p, end)) break;
    p = skip_ws(p, end);
  }
  if (p < end && *p == '}') *pp = p + 1;
}

static void parse_radicle_project_payload(const char **pp, const char *end, char out_head[41]) {
  const char *p = skip_ws(*pp, end);
  if (p >= end || *p != '{') { (void)skip_json_value(pp, end); return; }
  p = skip_ws(p + 1, end);
  int first = 1;
  while (p < end && *p != '}') {
    if (!first) { if (*p != ',') break; p = skip_ws(p + 1, end); }
    first = 0;
    char key[64];
    if (!parse_json_string(&p, end, key, sizeof key)) break;
    p = skip_ws(p, end);
    if (p >= end || *p != ':') break;
    p = skip_ws(p + 1, end);
    if (strcmp(key, "meta") == 0) parse_radicle_meta_head(&p, end, out_head);
    else if (!skip_json_value(&p, end)) break;
    p = skip_ws(p, end);
  }
  if (p < end && *p == '}') *pp = p + 1;
}

static void parse_radicle_payloads(const char **pp, const char *end, char out_head[41]) {
  const char *p = skip_ws(*pp, end);
  if (p >= end || *p != '{') { (void)skip_json_value(pp, end); return; }
  p = skip_ws(p + 1, end);
  int first = 1;
  while (p < end && *p != '}') {
    if (!first) { if (*p != ',') break; p = skip_ws(p + 1, end); }
    first = 0;
    char key[96];
    if (!parse_json_string(&p, end, key, sizeof key)) break;
    p = skip_ws(p, end);
    if (p >= end || *p != ':') break;
    p = skip_ws(p + 1, end);
    if (strcmp(key, "xyz.radicle.project") == 0) parse_radicle_project_payload(&p, end, out_head);
    else if (!skip_json_value(&p, end)) break;
    p = skip_ws(p, end);
  }
  if (p < end && *p == '}') *pp = p + 1;
}

static void parse_radicle_sha_map(
  const char **pp,
  const char *end,
  const char *k1,
  const char *k2,
  char out_sha[41]
) {
  const char *p = skip_ws(*pp, end);
  if (p >= end || *p != '{') { (void)skip_json_value(pp, end); return; }
  p = skip_ws(p + 1, end);
  int first = 1;
  while (p < end && *p != '}') {
    if (!first) { if (*p != ',') break; p = skip_ws(p + 1, end); }
    first = 0;
    char key[160];
    if (!parse_json_string(&p, end, key, sizeof key)) break;
    p = skip_ws(p, end);
    if (p >= end || *p != ':') break;
    p = skip_ws(p + 1, end);
    if ((k1 && strcmp(key, k1) == 0) || (k2 && strcmp(key, k2) == 0)) {
      char val[64];
      if (parse_json_string(&p, end, val, sizeof val)) (void)valid_sha1_hex(val, out_sha);
      else if (!skip_json_value(&p, end)) break;
    } else if (!skip_json_value(&p, end)) break;
    p = skip_ws(p, end);
  }
  if (p < end && *p == '}') *pp = p + 1;
}

static void parse_radicle_refs_obj(const char **pp, const char *end, const char *want_ref, char out_ref_sha[41]) {
  const char *p = skip_ws(*pp, end);
  if (p >= end || *p != '{') { (void)skip_json_value(pp, end); return; }
  char head_key[128], tag_key[128];
  snprintf(head_key, sizeof head_key, "refs/heads/%s", want_ref);
  snprintf(tag_key, sizeof tag_key, "refs/tags/%s", want_ref);
  p = skip_ws(p + 1, end);
  int first = 1;
  while (p < end && *p != '}') {
    if (!first) { if (*p != ',') break; p = skip_ws(p + 1, end); }
    first = 0;
    char key[64];
    if (!parse_json_string(&p, end, key, sizeof key)) break;
    p = skip_ws(p, end);
    if (p >= end || *p != ':') break;
    p = skip_ws(p + 1, end);
    if (strcmp(key, "refs") == 0) parse_radicle_sha_map(&p, end, head_key, tag_key, out_ref_sha);
    else if (strcmp(key, "tags") == 0 && !out_ref_sha[0]) parse_radicle_sha_map(&p, end, want_ref, tag_key, out_ref_sha);
    else if (!skip_json_value(&p, end)) break;
    p = skip_ws(p, end);
  }
  if (p < end && *p == '}') *pp = p + 1;
}

static void add_delegate_id(const char *raw, char nids[8][80], int *io_count) {
  if (!raw || !io_count || *io_count >= 8) return;
  const char *nid = raw;
  if (strncmp(nid, "did:key:", 8) == 0) nid += 8;
  if (!valid_rad_nid(nid)) return;
  for (int i = 0; i < *io_count; i++) {
    if (strcmp(nids[i], nid) == 0) return;
  }
  snprintf(nids[*io_count], 80u, "%s", nid);
  (*io_count)++;
}

static void parse_radicle_delegates(const char **pp, const char *end, char nids[8][80], int *out_count) {
  const char *p = skip_ws(*pp, end);
  if (p >= end || *p != '[') { (void)skip_json_value(pp, end); return; }
  p = skip_ws(p + 1, end);
  int first = 1;
  while (p < end && *p != ']') {
    if (!first) { if (*p != ',') break; p = skip_ws(p + 1, end); }
    first = 0;
    p = skip_ws(p, end);
    if (p < end && *p == '"') {
      char did[128];
      if (!parse_json_string(&p, end, did, sizeof did)) break;
      add_delegate_id(did, nids, out_count);
    } else if (p < end && *p == '{') {
      p = skip_ws(p + 1, end);
      int kf = 1;
      while (p < end && *p != '}') {
        if (!kf) { if (*p != ',') break; p = skip_ws(p + 1, end); }
        kf = 0;
        char k[64];
        if (!parse_json_string(&p, end, k, sizeof k)) break;
        p = skip_ws(p, end);
        if (p >= end || *p != ':') break;
        p = skip_ws(p + 1, end);
        if (strcmp(k, "id") == 0) {
          char did[128];
          if (parse_json_string(&p, end, did, sizeof did)) add_delegate_id(did, nids, out_count);
          else if (!skip_json_value(&p, end)) break;
        } else if (!skip_json_value(&p, end)) break;
        p = skip_ws(p, end);
      }
      if (p < end && *p == '}') p++;
    } else if (!skip_json_value(&p, end)) break;
    p = skip_ws(p, end);
  }
  if (p < end && *p == ']') *pp = p + 1;
}

static int parse_radicle_repo_json(
  const char *json,
  size_t len,
  const char *want_ref,
  char out_head_sha[41],
  char out_ref_sha[41],
  char nids[8][80],
  int *out_nid_count
) {
  out_head_sha[0] = '\0';
  out_ref_sha[0] = '\0';
  *out_nid_count = 0;
  const char *end = json + len;
  const char *p = skip_ws(json, end);
  if (p >= end || *p != '{') return 0;
  p = skip_ws(p + 1, end);
  int first = 1;
  while (p < end && *p != '}') {
    if (!first) { if (*p != ',') return 0; p = skip_ws(p + 1, end); }
    first = 0;
    char key[64];
    if (!parse_json_string(&p, end, key, sizeof key)) return 0;
    p = skip_ws(p, end);
    if (p >= end || *p != ':') return 0;
    p = skip_ws(p + 1, end);
    if (strcmp(key, "payloads") == 0) parse_radicle_payloads(&p, end, out_head_sha);
    else if (strcmp(key, "refs") == 0) parse_radicle_refs_obj(&p, end, want_ref, out_ref_sha);
    else if (strcmp(key, "delegates") == 0) parse_radicle_delegates(&p, end, nids, out_nid_count);
    else if (!skip_json_value(&p, end)) return 0;
    p = skip_ws(p, end);
  }
  return (p < end && *p == '}') ? 1 : 0;
}

static int parse_radicle_remote_json(const char *json, size_t len, const char *want_ref, char out_ref_sha[41]) {
  out_ref_sha[0] = '\0';
  const char *end = json + len;
  const char *p = skip_ws(json, end);
  if (p >= end || *p != '{') return 0;
  p = skip_ws(p + 1, end);
  int first = 1;
  while (p < end && *p != '}') {
    if (!first) { if (*p != ',') return 0; p = skip_ws(p + 1, end); }
    first = 0;
    char key[64];
    if (!parse_json_string(&p, end, key, sizeof key)) return 0;
    p = skip_ws(p, end);
    if (p >= end || *p != ':') return 0;
    p = skip_ws(p + 1, end);
    if (strcmp(key, "heads") == 0) parse_radicle_sha_map(&p, end, want_ref, NULL, out_ref_sha);
    else if (!skip_json_value(&p, end)) return 0;
    p = skip_ws(p, end);
  }
  return (p < end && *p == '}') ? 1 : 0;
}

static int format_radicle_raw_base(
  const char *seed_origin,
  const char *rid,
  const char *rev,
  const char *subpath_opt,
  char *out_base_url,
  size_t out_base_url_size
) {
  const char *sub = (subpath_opt && subpath_opt[0]) ? subpath_opt : NULL;
  int n = snprintf(out_base_url, out_base_url_size, "%s/raw/%s/%s%s%s",
                   seed_origin, rid, rev, sub ? "/" : "", sub ? sub : "");
  return (n > 0 && (size_t)n < out_base_url_size) ? 1 : 0;
}

static int resolve_radicle_base_internal(
  const char *seed_origin,
  const char *rid,
  const char *ref_opt,
  const char *subpath_opt,
  volatile int *cancel_flag,
  char *out_base_url,
  size_t out_base_url_size,
  char *out_commit_sha,
  size_t out_commit_sha_size,
  char *err,
  size_t err_size
) {
  if (out_base_url && out_base_url_size > 0u) out_base_url[0] = '\0';
  if (out_commit_sha && out_commit_sha_size > 0u) out_commit_sha[0] = '\0';
  if (cancel_flag && *cancel_flag) {
    set_err(err, err_size, "Download cancelled.");
    return 0;
  }
  if (!seed_origin || !rid || !out_base_url || out_base_url_size == 0u) {
    set_err(err, err_size, "Invalid Radicle seed or repository identifier.");
    return 0;
  }

  char clean_origin[256];
  if (!dp_profile_normalize_server_url(seed_origin, clean_origin, sizeof clean_origin)) {
    set_err(err, err_size, "Invalid Radicle seed address.");
    return 0;
  }
  if (strncmp(rid, "rad:", 4) != 0 || !valid_rad_nid(rid + 4)) {
    set_err(err, err_size, "Invalid Radicle repository identifier.");
    return 0;
  }

  if (ref_opt && strcmp(ref_opt, "head") == 0) {
    if (!format_radicle_raw_base(clean_origin, rid, "head", subpath_opt, out_base_url, out_base_url_size)) {
      set_err(err, err_size, "Radicle release URL is too long.");
      return 0;
    }
    return 1;
  }
  char direct_sha[41];
  if (ref_opt && valid_sha1_hex(ref_opt, direct_sha)) {
    if (out_commit_sha && out_commit_sha_size > 0u) snprintf(out_commit_sha, out_commit_sha_size, "%s", direct_sha);
    if (!format_radicle_raw_base(clean_origin, rid, direct_sha, subpath_opt, out_base_url, out_base_url_size)) {
      set_err(err, err_size, "Radicle release URL is too long.");
      return 0;
    }
    return 1;
  }

  const char *want_ref = (ref_opt && ref_opt[0]) ? ref_opt : "releases";
  char repo_path[256];
  snprintf(repo_path, sizeof repo_path, "/api/v1/repos/%.80s", rid);

  dp_http_req req;
  dp_http_res res;
  memset(&req, 0, sizeof req);
  memset(&res, 0, sizeof res);
  req.method = "GET";
  req.server_url = clean_origin;
  req.path_query = repo_path;
  req.max_redirects = DP_NET_MAX_REDIRECTS;
  req.max_response_bytes = DP_NET_MAX_RESPONSE_BYTES;
  req.accept = "application/json";
  req.timeout_ms = 15000;
  req.cancel_flag = cancel_flag;
  if (!dp_http_request(&req, &res, err, err_size)) return 0;
  if (res.status_code != 200) {
    if (err && err_size > 0u) {
      snprintf(err, err_size, "Radicle seed returned HTTP %d for %s.", res.status_code, rid);
    }
    dp_http_res_free(&res);
    return 0;
  }

  char head_sha[41], ref_sha[41];
  char nids[8][80];
  int n_nids = 0;
  int parsed = parse_radicle_repo_json(res.body, res.body_len, want_ref, head_sha, ref_sha, nids, &n_nids);
  dp_http_res_free(&res);
  if (!parsed) {
    set_err(err, err_size, "Radicle seed returned an unexpected repository response.");
    return 0;
  }

  for (int i = 0; i < n_nids && !ref_sha[0]; i++) {
    if (cancel_flag && *cancel_flag) {
      set_err(err, err_size, "Download cancelled.");
      return 0;
    }
    char rem_path[256];
    snprintf(rem_path, sizeof rem_path, "/api/v1/repos/%.80s/remotes/%.80s", rid, nids[i]);
    memset(&req, 0, sizeof req);
    memset(&res, 0, sizeof res);
    req.method = "GET";
    req.server_url = clean_origin;
    req.path_query = rem_path;
    req.max_redirects = DP_NET_MAX_REDIRECTS;
    req.max_response_bytes = DP_NET_MAX_RESPONSE_BYTES;
    req.accept = "application/json";
    req.timeout_ms = 15000;
    req.cancel_flag = cancel_flag;
    if (dp_http_request(&req, &res, NULL, 0u)) {
      if (res.status_code == 200) (void)parse_radicle_remote_json(res.body, res.body_len, want_ref, ref_sha);
      dp_http_res_free(&res);
    }
  }

  const char *resolved = NULL;
  if (ref_sha[0]) {
    resolved = ref_sha;
  } else if (ref_opt && ref_opt[0]) {
    if (err && err_size > 0u) snprintf(err, err_size, "Radicle repository %s has no ref named %s.", rid, ref_opt);
    return 0;
  } else if (head_sha[0]) {
    resolved = head_sha;
  } else {
    resolved = "head";
  }

  if (out_commit_sha && out_commit_sha_size > 0u && valid_sha1_hex(resolved, direct_sha)) {
    snprintf(out_commit_sha, out_commit_sha_size, "%s", direct_sha);
  }
  if (!format_radicle_raw_base(clean_origin, rid, resolved, subpath_opt, out_base_url, out_base_url_size)) {
    set_err(err, err_size, "Radicle release URL is too long.");
    return 0;
  }
  return 1;
}

int dp_downloads_resolve_radicle_base(
  const char *seed_origin,
  const char *rid,
  const char *ref_opt,
  const char *subpath_opt,
  char *out_base_url,
  size_t out_base_url_size,
  char *out_commit_sha,
  size_t out_commit_sha_size,
  char *err,
  size_t err_size
) {
  return resolve_radicle_base_internal(
    seed_origin, rid, ref_opt, subpath_opt, NULL,
    out_base_url, out_base_url_size, out_commit_sha, out_commit_sha_size, err, err_size
  );
}

static void rewrite_asset_url(
  const char *base_url,
  dp_download_asset *asset
) {
  if (!asset || !asset->present) return;
  snprintf(asset->alt_url, sizeof asset->alt_url, "%s", asset->url);
  int n = snprintf(asset->url, sizeof asset->url, "%s/%s", base_url, asset->filename);
  if (n <= 0 || (size_t)n >= sizeof asset->url) {
    snprintf(asset->url, sizeof asset->url, "%s", asset->alt_url);
  }
}

static void rewrite_release_urls(
  const char *base_url,
  const char *filename,
  char *url,
  size_t url_sz,
  char *sig_url,
  size_t sig_sz,
  char *alt_url,
  size_t alt_sz,
  char *alt_sig_url,
  size_t alt_sig_sz
) {
  snprintf(alt_url, alt_sz, "%s", url);
  snprintf(alt_sig_url, alt_sig_sz, "%s", sig_url);
  int n1 = snprintf(url, url_sz, "%s/%s", base_url, filename);
  int n2 = snprintf(sig_url, sig_sz, "%s/%s.sig", base_url, filename);
  if (n1 <= 0 || n2 <= 0 || (size_t)n1 >= url_sz || (size_t)n2 >= sig_sz) {
    snprintf(url, url_sz, "%s", alt_url);
    snprintf(sig_url, sig_sz, "%s", alt_sig_url);
  }
}

static int try_fetch_from_base(
  const char *base_url,
  const dp_verify_policy *pol,
  const dl_xfer_ctx *xfer,
  dp_download_list *out,
  int *out_sig_failed,
  int *out_missing,
  char *err,
  size_t err_size
) {
  if (out_sig_failed) *out_sig_failed = 0;
  if (out_missing) *out_missing = 0;
  if (dl_canceled(xfer)) {
    set_err(err, err_size, "Download cancelled.");
    return 0;
  }
  char *man_url = (char *)malloc(512u);
  char *sig_url = (char *)malloc(512u);
  if (!man_url || !sig_url) {
    free(man_url);
    free(sig_url);
    return 0;
  }
  snprintf(man_url, 512u, "%s/modules-manifest.json", base_url);
  snprintf(sig_url, 512u, "%s/modules-manifest.json.sig", base_url);

  dp_http_res man_res, sig_res;
  memset(&man_res, 0, sizeof man_res);
  memset(&sig_res, 0, sizeof sig_res);

  int web = dp_profile_source_is_web(base_url);
  if (!fetch_location(man_url, "application/json", DP_NET_MAX_RESPONSE_BYTES, 0, xfer, &man_res, err, err_size)) {
    free(man_url); free(sig_url);
    return 0;
  }
  if (man_res.status_code != 200) {
    int code = man_res.status_code;
    dp_http_res_free(&man_res);
    free(man_url); free(sig_url);
    if (out_missing && (!web || code == 404 || code == 410 || code == 500)) *out_missing = 1;
    if (err && err_size > 0u) {
      if (web) snprintf(err, err_size, "Release server returned HTTP %d for manifest.", code);
      else snprintf(err, err_size, "That folder has no modules-manifest.json in it.");
    }
    return 0;
  }

  if (!fetch_location(sig_url, "text/plain", DP_VERIFY_MAX_SIG_FILE_BYTES, 0, xfer, &sig_res, err, err_size)) {
    dp_http_res_free(&man_res);
    free(man_url); free(sig_url);
    return 0;
  }
  free(man_url);
  free(sig_url);

  if (sig_res.status_code != 200) {
    if (out_sig_failed) *out_sig_failed = 1;
    dp_http_res_free(&man_res);
    dp_http_res_free(&sig_res);
    set_err(err, err_size, web ? "Release manifest signature file is missing from server."
                               : "That folder has no modules-manifest.json.sig in it.");
    return 0;
  }

  /* Verify Ed25519 signature strictly BEFORE parsing a single byte of manifest JSON. */
  if (!dp_verify_manifest_bytes(man_res.body, man_res.body_len, sig_res.body, sig_res.body_len, pol, err, err_size)) {
    if (out_sig_failed) *out_sig_failed = 1;
    dp_http_res_free(&man_res);
    dp_http_res_free(&sig_res);
    return 0;
  }
  dp_http_res_free(&sig_res);

  const char *target = (pol && pol->target_triple && pol->target_triple[0])
    ? pol->target_triple : dp_verify_target_triple();
  int parsed = parse_manifest_json(man_res.body, man_res.body_len, base_url, target, out, err, err_size);
  dp_http_res_free(&man_res);
  if (!parsed) {
    if (out_sig_failed) *out_sig_failed = 1;
    return 0;
  }
  snprintf(out->source_url, sizeof out->source_url, "%s", base_url);
  /*
   * Each game's file is read from the source that served the list, whose signature says what the file must
   * be. The addresses inside the list are kept as a second place to look.
   */
  for (uint32_t i = 0u; i < out->count; i++) {
    dp_download_item *it = &out->items[i];
    rewrite_release_urls(
      base_url, it->filename, it->url, sizeof it->url, it->sig_url, sizeof it->sig_url,
      it->alt_url, sizeof it->alt_url, it->alt_sig_url, sizeof it->alt_sig_url
    );
    rewrite_asset_url(base_url, &it->entry_asset);
    rewrite_asset_url(base_url, &it->preview_asset);
    rewrite_asset_url(base_url, &it->proof_asset);
  }
  if (out->launcher.present) {
    dp_launcher_release *lr = &out->launcher;
    rewrite_release_urls(
      base_url, lr->filename, lr->url, sizeof lr->url, lr->sig_url, sizeof lr->sig_url,
      lr->alt_url, sizeof lr->alt_url, lr->alt_sig_url, sizeof lr->alt_sig_url
    );
  }
  return 1;
}

static int try_fetch_from_radicle(
  const char *rad_source,
  const dp_verify_policy *pol,
  const dl_xfer_ctx *xfer,
  dp_download_list *out,
  int *out_sig_failed,
  int *out_missing,
  char *err,
  size_t err_size
) {
  if (out_sig_failed) *out_sig_failed = 0;
  if (out_missing) *out_missing = 0;
  if (dl_canceled(xfer)) {
    set_err(err, err_size, "Download cancelled.");
    return 0;
  }
  char seed_origin[256], rid[80], ref_opt[80], subpath[256];
  if (!dp_profile_parse_radicle_source(rad_source, seed_origin, sizeof seed_origin,
                                       rid, sizeof rid, ref_opt, sizeof ref_opt,
                                       subpath, sizeof subpath)) {
    set_err(err, err_size, "Invalid Radicle release source.");
    return 0;
  }

  char seeds[DP_DOWNLOADS_MAX_SOURCES][256];
  int n_seeds = 0;
  if (seed_origin[0]) {
    snprintf(seeds[n_seeds++], sizeof seeds[0], "%s", seed_origin);
  } else {
    for (const char *p = DP_DOWNLOADS_DEFAULT_RADICLE_SEEDS; *p && n_seeds < DP_DOWNLOADS_MAX_SOURCES;) {
      const char *nl = strchr(p, '\n');
      size_t len = nl ? (size_t)(nl - p) : strlen(p);
      if (len > 0u && len < sizeof seeds[0]) {
        memcpy(seeds[n_seeds], p, len);
        seeds[n_seeds][len] = '\0';
        n_seeds++;
      }
      p = nl ? nl + 1 : p + len;
    }
  }

  int any_missing = 0;
  int any_transport_fail = 0;
  for (int i = 0; i < n_seeds; i++) {
    if (dl_canceled(xfer)) {
      set_err(err, err_size, "Download cancelled.");
      return 0;
    }
    char raw_base[512];
    if (!resolve_radicle_base_internal(seeds[i], rid,
                                       ref_opt[0] ? ref_opt : NULL,
                                       subpath[0] ? subpath : NULL,
                                       xfer ? xfer->cancel_flag : NULL,
                                       raw_base, sizeof raw_base, NULL, 0u,
                                       err, err_size)) {
      if (dl_canceled(xfer)) return 0;
      if (err && (strstr(err, "HTTP 404") || strstr(err, "HTTP 500") || strstr(err, "no ref named"))) {
        any_missing = 1;
      } else {
        any_transport_fail = 1;
      }
      continue;
    }
    int sig_fail = 0;
    int seed_missing = 0;
    out->count = 0u;
    memset(&out->launcher, 0, sizeof out->launcher);
    if (try_fetch_from_base(raw_base, pol, xfer, out, &sig_fail, &seed_missing, err, err_size)) {
      return 1;
    }
    if (dl_canceled(xfer)) return 0;
    if (sig_fail && out_sig_failed) *out_sig_failed = 1;
    if (seed_missing) any_missing = 1;
    else if (!sig_fail) any_transport_fail = 1;
  }
  if (out_missing && any_missing && !any_transport_fail) *out_missing = 1;
  return 0;
}

int dp_downloads_fetch_manifest_ex(
  const char *sources_opt,
  const dp_verify_policy *policy,
  dp_download_list *out,
  volatile int *cancel_flag,
  dp_downloads_progress_fn on_progress,
  void *progress_userdata,
  char *err,
  size_t err_size
) {
  if (!out) return 0;
  memset(out, 0, sizeof *out);
  if (cancel_flag && *cancel_flag) {
    set_err(err, err_size, "Download cancelled.");
    return 0;
  }
  const dp_verify_policy *pol = policy ? policy : dp_verify_global_policy();

  /* The sources to try, in order: the player's, or the built-in ones when there are none. */
  int using_defaults = !(sources_opt && sources_opt[0] && strcmp(sources_opt, DP_PROFILE_DEFAULT_RELEASES) != 0);
  const char *spec = using_defaults ? DP_DOWNLOADS_DEFAULT_SOURCES : sources_opt;
  char (*cands)[DP_PROFILE_SOURCE_MAX] = calloc((size_t)DP_DOWNLOADS_MAX_SOURCES, sizeof *cands);
  if (!cands) {
    set_err(err, err_size, "Out of memory listing the sources.");
    return 0;
  }
  int n_cands = 0;
  for (const char *p = spec; *p && n_cands < DP_DOWNLOADS_MAX_SOURCES;) {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    char raw[DP_PROFILE_SOURCE_MAX];
    if (len > 0u && len < sizeof raw) {
      memcpy(raw, p, len);
      raw[len] = '\0';
      if (!dp_profile_normalize_source(raw, cands[n_cands], sizeof cands[n_cands])) {
        free(cands);
        set_err(err, err_size,
                "A source must be https://..., http://127.0.0.1/localhost, rad:<rid>, rad://<seed>/<rid>, or a folder's full path.");
        return 0;
      }
      n_cands++;
    }
    p = nl ? nl + 1 : p + len;
  }
  if (n_cands == 0) {
    free(cands);
    set_err(err, err_size, "There is no source to look for games in.");
    return 0;
  }

  /*
   * No source counts for more than another. Check all configured sources, pass over and name any whose
   * list is not signed by the release key, and keep the newest signed manifest (serial, then generated_at;
   * ties keep the earlier source in the player's order).
   */
  dp_download_list *best = (dp_download_list *)calloc(1u, sizeof *best);
  dp_download_list *cand = (dp_download_list *)calloc(1u, sizeof *cand);
  if (!best || !cand) {
    free(best);
    free(cand);
    free(cands);
    set_err(err, err_size, "Out of memory reading release manifests.");
    return 0;
  }

  dl_xfer_ctx xfer;
  memset(&xfer, 0, sizeof xfer);
  xfer.cancel_flag = cancel_flag;
  xfer.phase = "Checking sources";

  char sig_err[256];
  char warning[sizeof out->warning];
  sig_err[0] = '\0';
  warning[0] = '\0';
  int have_best = 0;
  uint32_t skipped_older = 0u;
  int any_missing = 0;
  int any_transport_fail = 0;
  for (int i = 0; i < n_cands; i++) {
    if (cancel_flag && *cancel_flag) {
      free(cand);
      free(cands);
      free(best);
      set_err(err, err_size, "Download cancelled.");
      return 0;
    }
    if (on_progress) {
      on_progress((uint64_t)i, (uint64_t)n_cands, "Checking sources", progress_userdata);
    }
    int sig_fail = 0;
    int cand_missing = 0;
    memset(cand, 0, sizeof *cand);
    int ok = dp_profile_source_is_radicle(cands[i])
      ? try_fetch_from_radicle(cands[i], pol, &xfer, cand, &sig_fail, &cand_missing, err, err_size)
      : try_fetch_from_base(cands[i], pol, &xfer, cand, &sig_fail, &cand_missing, err, err_size);
    if (cancel_flag && *cancel_flag) {
      free(cand);
      free(cands);
      free(best);
      set_err(err, err_size, "Download cancelled.");
      return 0;
    }
    if (ok) {
      snprintf(cand->configured_source, sizeof cand->configured_source, "%s", cands[i]);
      if (!have_best) {
        *best = *cand;
        have_best = 1;
      } else {
        int cmp = dp_downloads_compare_manifests(cand, best);
        if (cmp > 0) {
          *best = *cand;
          skipped_older++;
        } else if (cmp < 0) {
          skipped_older++;
        }
      }
    } else if (sig_fail && !warning[0]) {
      snprintf(sig_err, sizeof sig_err, "%s", (err && err[0]) ? err : "Its list is not signed by the release key.");
      snprintf(warning, sizeof warning, "Passed over %.900s: its list of games is not signed by the release key.",
               cands[i]);
    } else if (!sig_fail) {
      if (cand_missing) any_missing = 1;
      else any_transport_fail = 1;
    }
  }
  free(cand);
  free(cands);
  if (have_best) {
    *out = *best;
    free(best);
    out->skipped_older_sources = skipped_older;
    snprintf(out->warning, sizeof out->warning, "%s", warning);
    if (on_progress) on_progress((uint64_t)n_cands, (uint64_t)n_cands, "Checking sources", progress_userdata);
    return 1;
  }
  free(best);
  out->count = 0u;
  if (sig_err[0]) {
    set_err(err, err_size, sig_err);
  } else if (using_defaults && any_missing && !any_transport_fail) {
    set_err(err, err_size, "No signed Dreamports are published online yet.");
  }
  return 0;
}

int dp_downloads_fetch_manifest(
  const char *sources_opt,
  const dp_verify_policy *policy,
  dp_download_list *out,
  char *err,
  size_t err_size
) {
  return dp_downloads_fetch_manifest_ex(sources_opt, policy, out, NULL, NULL, NULL, err, err_size);
}

static int file_sha256_hex(const char *path, char out[65]) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
  long sz = ftell(f);
  if (sz <= 0 || (unsigned long)sz > DP_VERIFY_MAX_MODULE_BYTES || fseek(f, 0, SEEK_SET) != 0) {
    fclose(f);
    return 0;
  }
  uint8_t *buf = (uint8_t *)malloc((size_t)sz);
  if (!buf) { fclose(f); return 0; }
  size_t got = fread(buf, 1u, (size_t)sz, f);
  fclose(f);
  if (got != (size_t)sz) { free(buf); return 0; }
  uint8_t d[32];
  dp_net_sha256(buf, got, d);
  free(buf);
  dp_ed25519_bytes_to_hex(d, sizeof d, out);
  return 1;
}

static int companion_matches_disk(const dp_download_asset *asset, const char *modules_dir, char *path_buf, size_t buf_sz) {
  if (!asset || !asset->present) return 1;
  if (!asset->filename[0] || !asset->sha256[0]) return 0;
  snprintf(path_buf, buf_sz, "%s/%s", modules_dir, asset->filename);
  char hex[65];
  if (!file_sha256_hex(path_buf, hex)) return 0;
  return strcmp(hex, asset->sha256) == 0;
}

void dp_downloads_compare_installed(dp_download_list *list, const char *modules_dir) {
  if (!list) return;
  for (uint32_t i = 0u; i < list->count; i++) {
    dp_download_item *it = &list->items[i];
    if (!modules_dir || !modules_dir[0] || !dp_downloads_valid_filename(it->filename)) {
      it->state = DP_DL_STATE_AVAILABLE;
      continue;
    }
    char *path = (char *)malloc(2048u);
    if (!path) {
      it->state = DP_DL_STATE_AVAILABLE;
      continue;
    }
    snprintf(path, 2048u, "%s/%s", modules_dir, it->filename);
    char hex[65];
    if (!file_sha256_hex(path, hex)) {
      it->state = DP_DL_STATE_AVAILABLE;
    } else if (strcmp(hex, it->sha256) == 0 &&
               companion_matches_disk(&it->entry_asset, modules_dir, path, 2048u) &&
               companion_matches_disk(&it->preview_asset, modules_dir, path, 2048u) &&
               companion_matches_disk(&it->proof_asset, modules_dir, path, 2048u)) {
      it->state = DP_DL_STATE_INSTALLED;
    } else {
      it->state = DP_DL_STATE_UPDATE;
    }
    free(path);
  }
}

static int write_exact_file(const char *path, const void *data, size_t len) {
  FILE *f = fopen(path, "wb");
  if (!f) return 0;
  size_t w = len > 0u ? fwrite(data, 1u, len, f) : 0u;
  int ok = (w == len) && (fflush(f) == 0);
#ifdef _WIN32
  if (ok && _commit(_fileno(f)) != 0) ok = 0;
#else
  if (ok && fsync(fileno(f)) != 0) ok = 0;
#endif
  int saved_errno = errno;
  if (fclose(f) != 0) {
    if (ok) saved_errno = errno;
    ok = 0;
  }
  if (!ok) {
    remove(path);
    errno = saved_errno;
    return 0;
  }
  fsync_parent_dir(path);
  return 1;
}

static int copy_file_durable(const char *src_path, const char *dst_path) {
  FILE *src = fopen(src_path, "rb");
  if (!src) return 0;
  FILE *dst = fopen(dst_path, "wb");
  if (!dst) {
    fclose(src);
    return 0;
  }
  uint8_t *buf = (uint8_t *)malloc(65536u);
  if (!buf) {
    fclose(src);
    fclose(dst);
    remove(dst_path);
    return 0;
  }
  int ok = 1;
  for (;;) {
    size_t got = fread(buf, 1u, 65536u, src);
    if (got > 0u && fwrite(buf, 1u, got, dst) != got) {
      ok = 0;
      break;
    }
    if (got < 65536u) {
      if (ferror(src)) ok = 0;
      break;
    }
  }
  free(buf);
  fclose(src);
  if (ok && fflush(dst) != 0) ok = 0;
#ifdef _WIN32
  if (ok && _commit(_fileno(dst)) != 0) ok = 0;
#else
  if (ok && fsync(fileno(dst)) != 0) ok = 0;
#endif
  if (fclose(dst) != 0) ok = 0;
  if (!ok) {
    remove(dst_path);
    return 0;
  }
  fsync_parent_dir(dst_path);
  return 1;
}

/* A release file from one place, kept only when its size and SHA-256 match the signed list. */
static int fetch_asset_checked(
  const char *label,
  const char *filename,
  uint64_t expected_size,
  const char *expected_sha256,
  size_t max_bytes,
  int is_large,
  const char *location,
  const dl_xfer_ctx *xfer,
  dp_http_res *res,
  char *err,
  size_t err_size
) {
  dl_xfer_ctx ax;
  if (xfer) {
    ax = *xfer;
    ax.expected_size = expected_size;
  } else {
    memset(&ax, 0, sizeof ax);
    ax.expected_size = expected_size;
  }
  if (!fetch_location(location, "application/octet-stream", max_bytes, is_large, &ax, res, err, err_size)) {
    return 0;
  }
  if (res->status_code != 200) {
    if (err && err_size > 0u) {
      if (dp_profile_source_is_web(location)) {
        snprintf(err, err_size, "Server returned HTTP %d downloading %s.", res->status_code, filename);
      } else {
        snprintf(err, err_size, "That folder has no %s in it.", filename);
      }
    }
    return 0;
  }
  if ((uint64_t)res->body_len != expected_size) {
    if (err && err_size > 0u) {
      snprintf(err, err_size, "Downloaded %s byte size did not match signed manifest.", label);
    }
    return 0;
  }
  uint8_t digest[32];
  char hex[65];
  dp_net_sha256(res->body, res->body_len, digest);
  dp_ed25519_bytes_to_hex(digest, sizeof digest, hex);
  if (strcmp(hex, expected_sha256) != 0) {
    if (err && err_size > 0u) {
      snprintf(err, err_size, "Downloaded %s SHA-256 did not match signed manifest.", label);
    }
    return 0;
  }
  return 1;
}

static int fetch_verified_asset_and_sig(
  const char *label,
  const char *filename,
  uint64_t expected_size,
  const char *expected_sha256,
  size_t max_bytes,
  const char *url,
  const char *sig_url,
  const char *alt_url,
  const char *alt_sig_url,
  const dl_xfer_ctx *xfer,
  dp_http_res *bin_res,
  dp_http_res *sig_res,
  char *err,
  size_t err_size
) {
  const char *sig_from = sig_url;
  int got = fetch_asset_checked(label, filename, expected_size, expected_sha256, max_bytes, 1, url, xfer, bin_res, err, err_size);
  if (!got && !dl_canceled(xfer) && alt_url && alt_url[0] && dp_profile_source_is_web(url) && strcmp(alt_url, url) != 0) {
    dp_http_res_free(bin_res);
    memset(bin_res, 0, sizeof *bin_res);
    got = fetch_asset_checked(label, filename, expected_size, expected_sha256, max_bytes, 1, alt_url, xfer, bin_res, err, err_size);
    if (got && alt_sig_url && alt_sig_url[0]) sig_from = alt_sig_url;
  }
  if (!got) return 0;

  dl_xfer_ctx sig_xfer;
  memset(&sig_xfer, 0, sizeof sig_xfer);
  if (xfer) sig_xfer.cancel_flag = xfer->cancel_flag;
  if (!fetch_location(sig_from, "text/plain", DP_VERIFY_MAX_SIG_FILE_BYTES, 0, &sig_xfer, sig_res, err, err_size)) {
    return 0;
  }
  if (sig_res->status_code != 200) {
    if (err && err_size > 0u) {
      if (dp_profile_source_is_web(sig_from)) {
        snprintf(err, err_size, "Server returned HTTP %d downloading %s.sig.", sig_res->status_code, filename);
      } else {
        snprintf(err, err_size, "That folder has no %s.sig in it.", filename);
      }
    }
    return 0;
  }
  return 1;
}

static int fetch_verified_companion(
  const char *label,
  const dp_download_asset *asset,
  size_t max_bytes,
  const dl_xfer_ctx *xfer,
  dp_http_res *out_res,
  char *err,
  size_t err_size
) {
  int is_large = max_bytes > DP_NET_MAX_RESPONSE_BYTES ? 1 : 0;
  int got = fetch_asset_checked(label, asset->filename, asset->size_bytes, asset->sha256,
                                max_bytes, is_large, asset->url, xfer, out_res, err, err_size);
  if (!got && !dl_canceled(xfer) && asset->alt_url[0] && dp_profile_source_is_web(asset->url) &&
      strcmp(asset->alt_url, asset->url) != 0) {
    dp_http_res_free(out_res);
    memset(out_res, 0, sizeof *out_res);
    got = fetch_asset_checked(label, asset->filename, asset->size_bytes, asset->sha256,
                              max_bytes, is_large, asset->alt_url, xfer, out_res, err, err_size);
  }
  return got;
}

int dp_downloads_install_game_ex(
  const dp_download_item *item,
  const char *modules_dir,
  const dp_verify_policy *policy,
  volatile int *cancel_flag,
  dp_downloads_progress_fn on_progress,
  void *progress_userdata,
  char *err,
  size_t err_size
) {
  if (!item || !modules_dir || !modules_dir[0]) {
    set_err(err, err_size, "Download target or modules directory missing.");
    return 0;
  }
  if (cancel_flag && *cancel_flag) {
    set_err(err, err_size, "Download cancelled.");
    return 0;
  }
  if (!dp_downloads_valid_game_id(item->game_id) || !dp_downloads_valid_filename(item->filename)) {
    set_err(err, err_size, "Refused invalid module name or game ID.");
    return 0;
  }
  if (item->size_bytes == 0u || item->size_bytes > DP_VERIFY_MAX_MODULE_BYTES) {
    set_err(err, err_size, "Refused module with invalid size limit.");
    return 0;
  }

  char *staging_root = (char *)malloc(2048u);
  char *staging_dir = (char *)malloc(2048u);
  char *st_bin = (char *)malloc(2048u);
  char *st_sig = (char *)malloc(2048u);
  char *st_ent = (char *)malloc(2048u);
  char *st_prev = (char *)malloc(2048u);
  char *st_proof = (char *)malloc(2048u);
  char *bak_bin = (char *)malloc(2048u);
  char *bak_sig = (char *)malloc(2048u);
  char *dst_bin = (char *)malloc(2048u);
  char *dst_sig = (char *)malloc(2048u);
  char *dst_ent = (char *)malloc(2048u);
  char *dst_prev = (char *)malloc(2048u);
  char *dst_proof = (char *)malloc(2048u);
  if (!staging_root || !staging_dir || !st_bin || !st_sig || !st_ent || !st_prev || !st_proof ||
      !bak_bin || !bak_sig || !dst_bin || !dst_sig || !dst_ent || !dst_prev || !dst_proof) {
    free(staging_root); free(staging_dir); free(st_bin); free(st_sig); free(st_ent); free(st_prev); free(st_proof);
    free(bak_bin); free(bak_sig);
    free(dst_bin); free(dst_sig); free(dst_ent); free(dst_prev); free(dst_proof);
    set_err(err, err_size, "Out of memory preparing module install.");
    return 0;
  }

  char tag[64];
  make_stage_tag(tag, sizeof tag);
  snprintf(staging_root, 2048u, "%s/.staging", modules_dir);
  snprintf(staging_dir, 2048u, "%s/%s", staging_root, tag);
  if (!ensure_dir_private(modules_dir) || !ensure_dir_private(staging_root) || !ensure_dir_private(staging_dir)) {
    free(staging_root); free(staging_dir); free(st_bin); free(st_sig); free(st_ent); free(st_prev); free(st_proof);
    free(bak_bin); free(bak_sig);
    free(dst_bin); free(dst_sig); free(dst_ent); free(dst_prev); free(dst_proof);
    set_err(err, err_size, "Could not create modules staging folder.");
    return 0;
  }

  snprintf(st_bin, 2048u, "%s/%s", staging_dir, item->filename);
  snprintf(st_sig, 2048u, "%s/%s.sig", staging_dir, item->filename);
  snprintf(st_ent, 2048u, "%s/%s.entry.md", staging_dir, item->game_id);
  snprintf(bak_bin, 2048u, "%s/old.%s", staging_dir, item->filename);
  snprintf(bak_sig, 2048u, "%s/old.%s.sig", staging_dir, item->filename);
  snprintf(dst_bin, 2048u, "%s/%s", modules_dir, item->filename);
  snprintf(dst_sig, 2048u, "%s/%s.sig", modules_dir, item->filename);
  snprintf(dst_ent, 2048u, "%s/%s.entry.md", modules_dir, item->game_id);
  st_prev[0] = '\0'; dst_prev[0] = '\0';
  st_proof[0] = '\0'; dst_proof[0] = '\0';
  if (item->preview_asset.present) {
    snprintf(st_prev, 2048u, "%s/%s", staging_dir, item->preview_asset.filename);
    snprintf(dst_prev, 2048u, "%s/%s", modules_dir, item->preview_asset.filename);
    remove(st_prev);
  }
  if (item->proof_asset.present) {
    snprintf(st_proof, 2048u, "%s/%s", staging_dir, item->proof_asset.filename);
    snprintf(dst_proof, 2048u, "%s/%s", modules_dir, item->proof_asset.filename);
    remove(st_proof);
  }
  remove(st_bin);
  remove(st_sig);
  remove(st_ent);
  remove(bak_bin);
  remove(bak_sig);

  dp_http_res bin_res, sig_res, ent_res, prev_res, proof_res;
  memset(&bin_res, 0, sizeof bin_res);
  memset(&sig_res, 0, sizeof sig_res);
  memset(&ent_res, 0, sizeof ent_res);
  memset(&prev_res, 0, sizeof prev_res);
  memset(&proof_res, 0, sizeof proof_res);
  int ok = 0;

  dl_xfer_ctx xfer;
  memset(&xfer, 0, sizeof xfer);
  xfer.cancel_flag = cancel_flag;
  xfer.on_progress = on_progress;
  xfer.progress_userdata = progress_userdata;
  xfer.phase = "Downloading module";

  if (!fetch_verified_asset_and_sig(
        "module", item->filename, item->size_bytes, item->sha256, DP_VERIFY_MAX_MODULE_BYTES,
        item->url, item->sig_url, item->alt_url, item->alt_sig_url,
        &xfer, &bin_res, &sig_res, err, err_size)) {
    goto cleanup;
  }

  if (cancel_flag && *cancel_flag) {
    set_err(err, err_size, "Download cancelled.");
    goto cleanup;
  }
  if (on_progress) on_progress(item->size_bytes, item->size_bytes, "Verifying signature", progress_userdata);

  if (!write_exact_file(st_bin, bin_res.body, bin_res.body_len) ||
      !write_exact_file(st_sig, sig_res.body, sig_res.body_len)) {
    set_err(err, err_size, "Failed writing downloaded module to staging folder.");
    goto cleanup;
  }

  /* Verify Ed25519 module signature BEFORE moving out of .staging/. */
  if (!dp_verify_module_file(st_bin, st_sig, policy, err, err_size)) {
    goto cleanup;
  }

  dl_xfer_ctx comp_xfer;
  memset(&comp_xfer, 0, sizeof comp_xfer);
  comp_xfer.cancel_flag = cancel_flag;
  comp_xfer.phase = "Downloading extras";

  int have_entry = 0;
  if (item->entry_asset.present) {
    if (!fetch_verified_companion("entry", &item->entry_asset, DP_VERIFY_MAX_ENTRY_BYTES,
                                  &comp_xfer, &ent_res, err, err_size)) {
      goto cleanup;
    }
    if (!write_exact_file(st_ent, ent_res.body, ent_res.body_len)) {
      set_err(err, err_size, "Failed writing game entry to staging folder.");
      goto cleanup;
    }
    have_entry = 1;
  } else if (item->title[0] || item->platform[0] || item->glow[0]) {
    char *ebuf = (char *)malloc(2048u);
    if (ebuf) {
      int elen = snprintf(
        ebuf, 2048u,
        "---\n%s%s%s%s%s%s%s%s%s%s%s%s%s%s%s%s%s%s---\n",
        item->title[0] ? "title: " : "", item->title, item->title[0] ? "\n" : "",
        item->platform[0] ? "platform: " : "", item->platform, item->platform[0] ? "\n" : "",
        item->year[0] ? "year: " : "", item->year, item->year[0] ? "\n" : "",
        item->developer[0] ? "developer: " : "", item->developer, item->developer[0] ? "\n" : "",
        item->summary[0] ? "summary: " : "", item->summary, item->summary[0] ? "\n" : "",
        item->glow[0] ? "glow: \"" : "", item->glow, item->glow[0] ? "\"\n" : ""
      );
      if (elen > 0 && (size_t)elen < 2048u && write_exact_file(st_ent, ebuf, (size_t)elen)) {
        have_entry = 1;
      }
      free(ebuf);
    }
  }

  if (item->preview_asset.present) {
    if (!fetch_verified_companion("preview", &item->preview_asset, DP_VERIFY_MAX_PREVIEW_BYTES,
                                  &comp_xfer, &prev_res, err, err_size)) {
      goto cleanup;
    }
    if (!write_exact_file(st_prev, prev_res.body, prev_res.body_len)) {
      set_err(err, err_size, "Failed writing game preview to staging folder.");
      goto cleanup;
    }
  }

  if (item->proof_asset.present) {
    if (!fetch_verified_companion("proof", &item->proof_asset, DP_VERIFY_MAX_PROOF_BYTES,
                                  &comp_xfer, &proof_res, err, err_size)) {
      goto cleanup;
    }
    if (!write_exact_file(st_proof, proof_res.body, proof_res.body_len)) {
      set_err(err, err_size, "Failed writing game proof snapshot to staging folder.");
      goto cleanup;
    }
  }

  if (cancel_flag && *cancel_flag) {
    set_err(err, err_size, "Download cancelled.");
    goto cleanup;
  }
  if (on_progress) on_progress(item->size_bytes, item->size_bytes, "Installing", progress_userdata);

  /*
   * Safe paired swap: back up existing binary and .sig first, move the new binary BEFORE the new .sig,
   * and roll back both on any failure so an old binary is never left paired with a new .sig (or vice versa).
   */
  int had_old_bin = file_exists_regular(dst_bin);
  int had_old_sig = file_exists_regular(dst_sig);
  if (had_old_bin && !copy_file_durable(dst_bin, bak_bin)) {
    set_err(err, err_size, "Failed backing up existing module binary before update.");
    goto cleanup;
  }
  if (had_old_sig && !copy_file_durable(dst_sig, bak_sig)) {
    set_err(err, err_size, "Failed backing up existing module signature before update.");
    goto cleanup;
  }
  if (!atomic_move_file(st_bin, dst_bin)) {
    set_err(err, err_size, "Failed moving verified module binary into modules directory.");
    goto cleanup;
  }
  if (!atomic_move_file(st_sig, dst_sig)) {
    if (had_old_bin) (void)atomic_move_file(bak_bin, dst_bin);
    else (void)remove(dst_bin);
    if (had_old_sig) (void)atomic_move_file(bak_sig, dst_sig);
    set_err(err, err_size, "Failed moving verified module signature into modules directory.");
    goto cleanup;
  }
  if (have_entry) {
    (void)atomic_move_file(st_ent, dst_ent);
  }
  if (item->preview_asset.present) {
    if (atomic_move_file(st_prev, dst_prev)) {
      size_t plen = strlen(item->preview_asset.filename);
      if (plen > 5u && strcmp(item->preview_asset.filename + plen - 5u, ".webp") == 0) {
        snprintf(st_prev, 2048u, "%s/%s.png", modules_dir, item->game_id);
        remove(st_prev);
      } else {
        snprintf(st_prev, 2048u, "%s/%s.webp", modules_dir, item->game_id);
        remove(st_prev);
      }
      st_prev[0] = '\0';
    }
  }
  if (item->proof_asset.present) {
    (void)atomic_move_file(st_proof, dst_proof);
  }
  ok = 1;

cleanup:
  remove(st_bin);
  remove(st_sig);
  remove(st_ent);
  remove(bak_bin);
  remove(bak_sig);
  if (st_prev[0]) remove(st_prev);
  if (st_proof[0]) remove(st_proof);
#ifdef _WIN32
  _rmdir(staging_dir);
  _rmdir(staging_root);
#else
  rmdir(staging_dir);
  rmdir(staging_root);
#endif
  dp_http_res_free(&bin_res);
  dp_http_res_free(&sig_res);
  dp_http_res_free(&ent_res);
  dp_http_res_free(&prev_res);
  dp_http_res_free(&proof_res);
  free(staging_root); free(staging_dir); free(st_bin); free(st_sig); free(st_ent); free(st_prev); free(st_proof);
  free(bak_bin); free(bak_sig);
  free(dst_bin); free(dst_sig); free(dst_ent); free(dst_prev); free(dst_proof);
  return ok;
}

int dp_downloads_install_game(
  const dp_download_item *item,
  const char *modules_dir,
  const dp_verify_policy *policy,
  char *err,
  size_t err_size
) {
  return dp_downloads_install_game_ex(item, modules_dir, policy, NULL, NULL, NULL, err, err_size);
}

int dp_downloads_current_exe_path(const char *argv0, char *out_path, size_t out_size) {
  if (!out_path || out_size == 0u) return 0;
  out_path[0] = '\0';
#ifdef _WIN32
  DWORD n = GetModuleFileNameA(NULL, out_path, (DWORD)out_size);
  if (n > 0u && n < (DWORD)out_size) return 1;
  out_path[0] = '\0';
  if (argv0 && argv0[0] && _fullpath(out_path, argv0, out_size)) return 1;
  return 0;
#else
#ifdef __linux__
  const char *appimage = getenv("APPIMAGE");
  if (appimage && appimage[0]) {
    struct stat st;
    if (stat(appimage, &st) == 0 && S_ISREG(st.st_mode)) {
      int w = snprintf(out_path, out_size, "%s", appimage);
      if (w > 0 && (size_t)w < out_size) return 1;
    }
  }
  char *linkbuf = (char *)malloc(4096u);
  if (linkbuf) {
    ssize_t len = readlink("/proc/self/exe", linkbuf, 4095u);
    if (len > 0 && (size_t)len < out_size) {
      linkbuf[len] = '\0';
      memcpy(out_path, linkbuf, (size_t)len + 1u);
      free(linkbuf);
      return 1;
    }
    free(linkbuf);
  }
#elif defined(__APPLE__)
  char *macbuf = (char *)malloc(4096u);
  if (macbuf) {
    uint32_t msz = 4096u;
    if (_NSGetExecutablePath(macbuf, &msz) == 0) {
      char *resolved = realpath(macbuf, NULL);
      if (resolved) {
        int w = snprintf(out_path, out_size, "%s", resolved);
        free(resolved);
        free(macbuf);
        if (w > 0 && (size_t)w < out_size) return 1;
      } else {
        int w = snprintf(out_path, out_size, "%s", macbuf);
        free(macbuf);
        if (w > 0 && (size_t)w < out_size) return 1;
      }
    } else {
      free(macbuf);
    }
  }
#endif
  if (argv0 && argv0[0]) {
    char *resolved = realpath(argv0, NULL);
    if (resolved) {
      int w = snprintf(out_path, out_size, "%s", resolved);
      free(resolved);
      if (w > 0 && (size_t)w < out_size) return 1;
    }
    int w = snprintf(out_path, out_size, "%s", argv0);
    if (w > 0 && (size_t)w < out_size) return 1;
  }
  return 0;
#endif
}

void dp_downloads_compare_launcher(
  dp_download_list *list,
  const char *current_version,
  const char *current_exe_path
) {
  (void)current_exe_path;
  if (!list || !list->launcher.present) return;
  const char *cur = (current_version && current_version[0]) ? current_version : DP_LAUNCHER_VERSION;
  int cmp = dp_downloads_compare_versions(list->launcher.version, cur);
  list->launcher.state = (cmp > 0) ? DP_DL_STATE_UPDATE : DP_DL_STATE_INSTALLED;
}

int dp_downloads_update_launcher_ex(
  const dp_launcher_release *rel,
  const char *target_exe_path,
  const char *current_version,
  const dp_verify_policy *policy,
  volatile int *cancel_flag,
  dp_downloads_progress_fn on_progress,
  void *progress_userdata,
  char *err,
  size_t err_size
) {
  if (!rel || !rel->present || !target_exe_path || !target_exe_path[0]) {
    set_err(err, err_size, "Launcher update target or executable path missing.");
    return 0;
  }
  if (cancel_flag && *cancel_flag) {
    set_err(err, err_size, "Update cancelled.");
    return 0;
  }
  if (!dp_downloads_valid_version(rel->version) || !dp_downloads_valid_launcher_filename(rel->filename)) {
    set_err(err, err_size, "Refused launcher update with invalid version or filename.");
    return 0;
  }
  if (rel->size_bytes == 0u || rel->size_bytes > DP_VERIFY_MAX_LAUNCHER_BYTES) {
    set_err(err, err_size, "Refused launcher update with invalid size limit.");
    return 0;
  }
  const char *cur = (current_version && current_version[0]) ? current_version : DP_LAUNCHER_VERSION;
  if (dp_downloads_valid_version(cur) && dp_downloads_compare_versions(rel->version, cur) < 0) {
    if (err && err_size > 0u) {
      snprintf(err, err_size, "Refused launcher downgrade from %s to %s.", cur, rel->version);
    }
    return 0;
  }

  char *exe_dir = (char *)malloc(2048u);
  char *st_bin = (char *)malloc(2048u);
  char *st_sig = (char *)malloc(2048u);
  char *old_bin = (char *)malloc(2048u);
  if (!exe_dir || !st_bin || !st_sig || !old_bin) {
    free(exe_dir); free(st_bin); free(st_sig); free(old_bin);
    set_err(err, err_size, "Out of memory preparing launcher update.");
    return 0;
  }

  const char *s1 = strrchr(target_exe_path, '/');
  const char *s2 = strrchr(target_exe_path, '\\');
  const char *sep = (!s1 || (s2 && s2 > s1)) ? s2 : s1;
  if (sep) {
    size_t dlen = (size_t)(sep - target_exe_path);
    if (dlen == 0u) snprintf(exe_dir, 2048u, "/");
    else if (dlen >= 2048u) {
      free(exe_dir); free(st_bin); free(st_sig); free(old_bin);
      set_err(err, err_size, "Launcher path too long.");
      return 0;
    } else {
      memcpy(exe_dir, target_exe_path, dlen);
      exe_dir[dlen] = '\0';
    }
  } else {
    snprintf(exe_dir, 2048u, ".");
  }

  char tag[64];
  make_stage_tag(tag, sizeof tag);
  if (snprintf(st_bin, 2048u, "%s/.dreamports-update-%s.tmp", exe_dir, tag) >= 2048 ||
      snprintf(st_sig, 2048u, "%s/.dreamports-update-%s.tmp.sig", exe_dir, tag) >= 2048 ||
      snprintf(old_bin, 2048u, "%s.old", target_exe_path) >= 2048) {
    free(exe_dir); free(st_bin); free(st_sig); free(old_bin);
    set_err(err, err_size, "Launcher update path too long.");
    return 0;
  }
  remove(st_bin);
  remove(st_sig);

  dp_http_res bin_res, sig_res;
  memset(&bin_res, 0, sizeof bin_res);
  memset(&sig_res, 0, sizeof sig_res);
  int ok = 0;

  dl_xfer_ctx xfer;
  memset(&xfer, 0, sizeof xfer);
  xfer.cancel_flag = cancel_flag;
  xfer.on_progress = on_progress;
  xfer.progress_userdata = progress_userdata;
  xfer.phase = "Downloading update";

  if (!fetch_verified_asset_and_sig(
        "launcher", rel->filename, rel->size_bytes, rel->sha256, DP_VERIFY_MAX_LAUNCHER_BYTES,
        rel->url, rel->sig_url, rel->alt_url, rel->alt_sig_url,
        &xfer, &bin_res, &sig_res, err, err_size)) {
    goto cleanup;
  }

  if (cancel_flag && *cancel_flag) {
    set_err(err, err_size, "Update cancelled.");
    goto cleanup;
  }
  if (on_progress) on_progress(rel->size_bytes, rel->size_bytes, "Verifying signature", progress_userdata);

  errno = 0;
  if (!write_exact_file(st_bin, bin_res.body, bin_res.body_len)) {
    int e = errno;
    set_err(err, err_size,
            (e == EACCES || e == EROFS)
              ? "This launcher install folder is read-only. Update through your package manager or install to a user folder."
              : "Failed writing downloaded launcher update to staging file.");
    goto cleanup;
  }
  if (!write_exact_file(st_sig, sig_res.body, sig_res.body_len)) {
    set_err(err, err_size, "Failed writing launcher signature to staging file.");
    goto cleanup;
  }

  if (!dp_verify_launcher_file(st_bin, st_sig, rel->version, rel->filename, policy, err, err_size)) {
    goto cleanup;
  }
  remove(st_sig);

  if (cancel_flag && *cancel_flag) {
    set_err(err, err_size, "Update cancelled.");
    goto cleanup;
  }
  if (on_progress) on_progress(rel->size_bytes, rel->size_bytes, "Installing", progress_userdata);

#ifdef _WIN32
  int had_existing = (GetFileAttributesA(target_exe_path) != INVALID_FILE_ATTRIBUTES) ? 1 : 0;
  if (had_existing && !MoveFileExA(target_exe_path, old_bin, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    DWORD gle = GetLastError();
    set_err(err, err_size,
            (gle == ERROR_ACCESS_DENIED || gle == ERROR_WRITE_PROTECT)
              ? "This launcher install folder is read-only. Update through your package manager or install to a user folder."
              : "Could not move current launcher binary aside before updating.");
    goto cleanup;
  }
  if (!MoveFileExA(st_bin, target_exe_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    if (had_existing) (void)MoveFileExA(old_bin, target_exe_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    set_err(err, err_size, "Failed replacing launcher binary.");
    goto cleanup;
  }
#else
  struct stat st_cur;
  mode_t mode = 0755;
  if (stat(target_exe_path, &st_cur) == 0) mode = st_cur.st_mode & 0777;
  mode |= S_IXUSR | S_IXGRP | S_IXOTH;
  if (chmod(st_bin, mode) != 0) {
    set_err(err, err_size, "Failed marking launcher update executable.");
    goto cleanup;
  }
  errno = 0;
  if (rename(st_bin, target_exe_path) != 0) {
    int e = errno;
    set_err(err, err_size,
            (e == EACCES || e == EROFS)
              ? "This launcher install folder is read-only. Update through your package manager or install to a user folder."
              : "Failed replacing launcher binary.");
    goto cleanup;
  }
  fsync_parent_dir(target_exe_path);
#endif
  ok = 1;

cleanup:
  if (!ok) remove(st_bin);
  remove(st_sig);
  dp_http_res_free(&bin_res);
  dp_http_res_free(&sig_res);
  free(exe_dir); free(st_bin); free(st_sig); free(old_bin);
  return ok;
}

int dp_downloads_update_launcher(
  const dp_launcher_release *rel,
  const char *target_exe_path,
  const char *current_version,
  const dp_verify_policy *policy,
  char *err,
  size_t err_size
) {
  return dp_downloads_update_launcher_ex(rel, target_exe_path, current_version, policy, NULL, NULL, NULL, err, err_size);
}

void dp_downloads_cleanup_old_launcher(const char *exe_path) {
  if (!exe_path || !exe_path[0]) return;
  size_t len = strlen(exe_path) + 8u;
  char *old_path = (char *)malloc(len);
  if (!old_path) return;
  snprintf(old_path, len, "%s.old", exe_path);
  (void)remove(old_path);
  free(old_path);
}

/* --- Cached Auto-Update Check (<profile>/update-cache.tsv) & Self-Relaunch --------------- */

static uint64_t dl_now_utc_ms(void) {
#ifdef _WIN32
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  uint64_t v = ((uint64_t)ft.dwHighDateTime << 32) | (uint64_t)ft.dwLowDateTime;
  const uint64_t epoch_diff = 116444736000000000ULL;
  return v >= epoch_diff ? (v - epoch_diff) / 10000ULL : 0ULL;
#else
  struct timespec ts;
  if (clock_gettime(CLOCK_REALTIME, &ts) != 0) return (uint64_t)time(NULL) * 1000ULL;
  return ts.tv_sec >= 0 ? ((uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L)) : 0ULL;
#endif
}

static int dl_parse_u64(const char *s, uint64_t *out) {
  if (!s || !s[0] || !isdigit((unsigned char)s[0])) return 0;
  uint64_t v = 0u;
  for (const char *p = s; *p; p++) {
    if (!isdigit((unsigned char)*p)) return 0;
    uint64_t d = (uint64_t)(*p - '0');
    if (v > (UINT64_MAX - d) / 10u) return 0;
    v = v * 10u + d;
  }
  *out = v;
  return 1;
}

static void dl_sanitize_tsv_value(char *s) {
  if (!s) return;
  for (size_t i = 0u; s[i]; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x20u || c == 0x7Fu) s[i] = ' ';
  }
}

static int dl_update_cache_path(const char *profile_dir, char *out, size_t out_sz) {
  if (!profile_dir || !profile_dir[0] || !out || out_sz < 24u) return 0;
  size_t blen = strlen(profile_dir);
  while (blen > 1u && (profile_dir[blen - 1u] == '/' || profile_dir[blen - 1u] == '\\')) blen--;
#ifdef _WIN32
  char sep = '\\';
#else
  char sep = '/';
#endif
  int n = snprintf(out, out_sz, "%.*s%cupdate-cache.tsv", (int)blen, profile_dir, sep);
  return n > 0 && (size_t)n < out_sz;
}

int dp_downloads_load_update_cache(
  const char *profile_dir,
  dp_update_check_result *out
) {
  if (!out) return 0;
  memset(out, 0, sizeof *out);
  if (!profile_dir || !profile_dir[0]) return 0;

  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!path) return 0;
  if (!dl_update_cache_path(profile_dir, path, DP_PROFILE_PATH_MAX)) {
    free(path);
    return 0;
  }
  FILE *f = fopen(path, "r");
  free(path);
  if (!f) return 0;

  char line[1024];
  int saw_header = 0;
  while (fgets(line, sizeof line, f)) {
    size_t len = strlen(line);
    while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) line[--len] = '\0';
    if (len == 0u || line[0] == '#') continue;
    if (!saw_header) {
      if (strcmp(line, "dp-update-cache-v1") != 0) {
        fclose(f);
        memset(out, 0, sizeof *out);
        return 0;
      }
      saw_header = 1;
      continue;
    }
    char *tab = strchr(line, '\t');
    if (!tab) continue;
    *tab = '\0';
    const char *key = line;
    const char *val = tab + 1;
    if (strcmp(key, "checked_at_ms") == 0) {
      (void)dl_parse_u64(val, &out->checked_at_ms);
    } else if (strcmp(key, "manifest_serial") == 0) {
      (void)dl_parse_u64(val, &out->manifest_serial);
    } else if (strcmp(key, "generated_at") == 0) {
      snprintf(out->generated_at, sizeof out->generated_at, "%s", val);
    } else if (strcmp(key, "source_url") == 0) {
      snprintf(out->source_url, sizeof out->source_url, "%s", val);
    } else if (strcmp(key, "sources_hash") == 0) {
      snprintf(out->sources_hash, sizeof out->sources_hash, "%s", val);
    } else if (strcmp(key, "etag") == 0) {
      snprintf(out->etag, sizeof out->etag, "%s", val);
    } else if (strcmp(key, "last_modified") == 0) {
      snprintf(out->last_modified, sizeof out->last_modified, "%s", val);
    } else if (strcmp(key, "launcher_update_available") == 0) {
      out->launcher_update_available = atoi(val) ? 1 : 0;
    } else if (strcmp(key, "launcher_version") == 0) {
      snprintf(out->launcher_version, sizeof out->launcher_version, "%s", val);
    } else if (strcmp(key, "outdated_game") == 0) {
      if (dp_downloads_valid_game_id(val) && out->outdated_count < DP_UPDATES_MAX_OUTDATED) {
        snprintf(out->outdated_game_ids[out->outdated_count++], 80u, "%s", val);
      }
    }
  }
  fclose(f);
  if (!saw_header || out->checked_at_ms == 0u) {
    memset(out, 0, sizeof *out);
    return 0;
  }
  return 1;
}

int dp_downloads_save_update_cache(
  const char *profile_dir,
  const dp_update_check_result *cache,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!profile_dir || !profile_dir[0] || !cache) {
    set_err(err, err_size, "Missing profile folder or update cache.");
    return 0;
  }
  if (!ensure_dir_private(profile_dir)) {
    set_err(err, err_size, "Could not create profile folder for update cache.");
    return 0;
  }
  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *tmp = (char *)malloc(DP_PROFILE_PATH_MAX + 64u);
  if (!path || !tmp) {
    free(tmp); free(path);
    set_err(err, err_size, "Out of memory saving update cache.");
    return 0;
  }
  char tag[64];
  make_stage_tag(tag, sizeof tag);
  if (!dl_update_cache_path(profile_dir, path, DP_PROFILE_PATH_MAX) ||
      snprintf(tmp, DP_PROFILE_PATH_MAX + 64u, "%s.tmp.%s", path, tag) >= (int)(DP_PROFILE_PATH_MAX + 64u)) {
    free(tmp); free(path);
    set_err(err, err_size, "Update cache path too long.");
    return 0;
  }

  FILE *f = fopen(tmp, "wb");
  if (!f) {
    free(tmp); free(path);
    set_err(err, err_size, "Can't create temporary update cache file.");
    return 0;
  }
  fprintf(f, "dp-update-cache-v1\n");
  fprintf(f, "checked_at_ms\t%llu\n", (unsigned long long)cache->checked_at_ms);
  fprintf(f, "manifest_serial\t%llu\n", (unsigned long long)cache->manifest_serial);
  fprintf(f, "generated_at\t%s\n", cache->generated_at);
  fprintf(f, "source_url\t%s\n", cache->source_url);
  fprintf(f, "sources_hash\t%s\n", cache->sources_hash);
  fprintf(f, "etag\t%s\n", cache->etag);
  fprintf(f, "last_modified\t%s\n", cache->last_modified);
  fprintf(f, "launcher_update_available\t%d\n", cache->launcher_update_available ? 1 : 0);
  fprintf(f, "launcher_version\t%s\n", cache->launcher_version);
  for (uint32_t i = 0u; i < cache->outdated_count && i < DP_UPDATES_MAX_OUTDATED; i++) {
    if (dp_downloads_valid_game_id(cache->outdated_game_ids[i])) {
      fprintf(f, "outdated_game\t%s\n", cache->outdated_game_ids[i]);
    }
  }

  int ok = !ferror(f) && fflush(f) == 0;
#ifdef _WIN32
  if (ok && _commit(_fileno(f)) != 0) ok = 0;
#else
  if (ok && fsync(fileno(f)) != 0) ok = 0;
#endif
  if (fclose(f) != 0) ok = 0;
  if (ok && !atomic_move_file(tmp, path)) ok = 0;
  if (!ok) {
    remove(tmp);
    free(tmp); free(path);
    set_err(err, err_size, "Failed saving update cache.");
    return 0;
  }
  free(tmp);
  free(path);
  return 1;
}

/* --- Lightweight Conditional HEAD Probe (ETag / If-Modified-Since / HTTP 304) ------------ */

typedef struct dl_head_res {
  int status_code;
  char etag[128];
  char last_modified[64];
  char location[512];
} dl_head_res;

static const char *dl_find_nocase(const char *hay, size_t hay_len, const char *needle) {
  size_t nlen = strlen(needle);
  if (nlen == 0u || hay_len < nlen) return NULL;
  for (size_t i = 0u; i + nlen <= hay_len; i++) {
    size_t j = 0u;
    while (j < nlen && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) j++;
    if (j == nlen) return hay + i;
  }
  return NULL;
}

static void dl_extract_hdr(const char *hdr, size_t hdr_len, const char *name_colon, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  out[0] = '\0';
  const char *p = dl_find_nocase(hdr, hdr_len, name_colon);
  if (!p) return;
  p += strlen(name_colon);
  const char *end = hdr + hdr_len;
  const char *eol = (const char *)memchr(p, '\r', (size_t)(end - p));
  if (!eol) eol = (const char *)memchr(p, '\n', (size_t)(end - p));
  if (!eol) eol = end;
  while (p < eol && (*p == ' ' || *p == '\t')) p++;
  while (eol > p && (eol[-1] == ' ' || eol[-1] == '\t')) eol--;
  size_t len = (size_t)(eol - p);
  if (len > 0u && len < out_sz) {
    memcpy(out, p, len);
    out[len] = '\0';
    dl_sanitize_tsv_value(out);
  }
}

static int dl_parse_head_response(const char *raw, size_t raw_len, dl_head_res *out) {
  memset(out, 0, sizeof *out);
  if (!raw || raw_len < 12u || strncmp(raw, "HTTP/1.", 7) != 0) return 0;
  const char *sp = (const char *)memchr(raw, ' ', raw_len);
  if (!sp || !isdigit((unsigned char)sp[1])) return 0;
  out->status_code = atoi(sp + 1);
  dl_extract_hdr(raw, raw_len, "\r\netag:", out->etag, sizeof out->etag);
  dl_extract_hdr(raw, raw_len, "\r\nlast-modified:", out->last_modified, sizeof out->last_modified);
  dl_extract_hdr(raw, raw_len, "\r\nlocation:", out->location, sizeof out->location);
  return 1;
}

static int dl_split_origin_host_port(const char *norm_origin, int *out_https, char *out_host, size_t host_sz, int *out_port) {
  const char *rest = NULL;
  if (strncmp(norm_origin, "https://", 8) == 0) {
    *out_https = 1;
    rest = norm_origin + 8;
    *out_port = 443;
  } else if (strncmp(norm_origin, "http://", 7) == 0) {
    *out_https = 0;
    rest = norm_origin + 7;
    *out_port = 80;
  } else {
    return 0;
  }
  const char *colon = strchr(rest, ':');
  size_t hlen = colon ? (size_t)(colon - rest) : strlen(rest);
  if (hlen == 0u || hlen >= host_sz) return 0;
  memcpy(out_host, rest, hlen);
  out_host[hlen] = '\0';
  if (colon) *out_port = atoi(colon + 1);
  return *out_port > 0 && *out_port <= 65535;
}

static int dl_head_once_http_plain(
  const char *host,
  int port,
  const char *path_q,
  const char *etag_opt,
  const char *ims_opt,
  volatile int *cancel_flag,
  dl_head_res *out
) {
  if (cancel_flag && *cancel_flag) return 0;
#ifdef _WIN32
  WSADATA wsa;
  (void)WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
  char port_str[16];
  snprintf(port_str, sizeof port_str, "%d", port);
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *ai_res = NULL;
  if (getaddrinfo(host, port_str, &hints, &ai_res) != 0 || !ai_res) return 0;

#ifdef _WIN32
  SOCKET sock = INVALID_SOCKET;
#else
  int sock = -1;
#endif
  for (struct addrinfo *ai = ai_res; ai; ai = ai->ai_next) {
#ifdef _WIN32
    SOCKET s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (s == INVALID_SOCKET) continue;
    DWORD tv = 5000;
    (void)setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv);
    (void)setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof tv);
    if (connect(s, ai->ai_addr, (int)ai->ai_addrlen) == 0) { sock = s; break; }
    closesocket(s);
#else
    int s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (s < 0) continue;
    struct timeval tv = { 5, 0 };
    (void)setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    (void)setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (connect(s, ai->ai_addr, (socklen_t)ai->ai_addrlen) == 0) { sock = s; break; }
    close(s);
#endif
  }
  freeaddrinfo(ai_res);
#ifdef _WIN32
  if (sock == INVALID_SOCKET) return 0;
#else
  if (sock < 0) return 0;
#endif

  char *req_buf = (char *)malloc(2048u);
  char *resp_buf = (char *)malloc(8192u);
  if (!req_buf || !resp_buf) {
    free(resp_buf); free(req_buf);
#ifdef _WIN32
    closesocket(sock);
#else
    close(sock);
#endif
    return 0;
  }

  char host_hdr[240];
  if (port == 80) snprintf(host_hdr, sizeof host_hdr, "%s", host);
  else snprintf(host_hdr, sizeof host_hdr, "%s:%d", host, port);

  int rlen = snprintf(
    req_buf, 2048u,
    "HEAD %s HTTP/1.1\r\n"
    "Host: %s\r\n"
    "User-Agent: DreamportsLauncher/1\r\n"
    "Accept: application/json\r\n"
    "%s%s%s"
    "%s%s%s"
    "Connection: close\r\n\r\n",
    path_q, host_hdr,
    (etag_opt && etag_opt[0]) ? "If-None-Match: " : "",
    (etag_opt && etag_opt[0]) ? etag_opt : "",
    (etag_opt && etag_opt[0]) ? "\r\n" : "",
    (ims_opt && ims_opt[0]) ? "If-Modified-Since: " : "",
    (ims_opt && ims_opt[0]) ? ims_opt : "",
    (ims_opt && ims_opt[0]) ? "\r\n" : ""
  );
  int ok = 0;
  if (rlen > 0 && (size_t)rlen < 2048u) {
    size_t sent = 0u;
    int send_ok = 1;
    while (sent < (size_t)rlen) {
      if (cancel_flag && *cancel_flag) { send_ok = 0; break; }
#ifdef _WIN32
      int n = send(sock, req_buf + sent, (int)((size_t)rlen - sent), 0);
#else
      int flags = 0;
#ifdef MSG_NOSIGNAL
      flags = MSG_NOSIGNAL;
#endif
      ssize_t n = send(sock, req_buf + sent, (size_t)rlen - sent, flags);
#endif
      if (n <= 0) { send_ok = 0; break; }
      sent += (size_t)n;
    }
    if (send_ok) {
      size_t got_total = 0u;
      while (got_total < 8191u) {
        if (cancel_flag && *cancel_flag) break;
#ifdef _WIN32
        int n = recv(sock, resp_buf + got_total, (int)(8191u - got_total), 0);
#else
        ssize_t n = recv(sock, resp_buf + got_total, 8191u - got_total, 0);
#endif
        if (n <= 0) break;
        got_total += (size_t)n;
        resp_buf[got_total] = '\0';
        if (strstr(resp_buf, "\r\n\r\n") != NULL) break;
      }
      if (got_total >= 12u) ok = dl_parse_head_response(resp_buf, got_total, out);
    }
  }
#ifdef _WIN32
  closesocket(sock);
#else
  close(sock);
#endif
  free(resp_buf);
  free(req_buf);
  return ok;
}

#if defined(__linux__) && !defined(__ANDROID__)
static int dl_head_once_https_openssl(
  const char *host,
  int port,
  const char *path_q,
  const char *etag_opt,
  const char *ims_opt,
  volatile int *cancel_flag,
  dl_head_res *out
) {
  if (cancel_flag && *cancel_flag) return 0;
  char port_str[16];
  snprintf(port_str, sizeof port_str, "%d", port);
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *ai_res = NULL;
  if (getaddrinfo(host, port_str, &hints, &ai_res) != 0 || !ai_res) return 0;

  int sock = -1;
  for (struct addrinfo *ai = ai_res; ai; ai = ai->ai_next) {
    int s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (s < 0) continue;
    struct timeval tv = { 5, 0 };
    (void)setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    (void)setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (connect(s, ai->ai_addr, (socklen_t)ai->ai_addrlen) == 0) { sock = s; break; }
    close(s);
  }
  freeaddrinfo(ai_res);
  if (sock < 0) return 0;

  SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
  if (!ctx) { close(sock); return 0; }
  SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
  if (!SSL_CTX_set_default_verify_paths(ctx)) { SSL_CTX_free(ctx); close(sock); return 0; }
  SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, NULL);

  SSL *ssl = SSL_new(ctx);
  if (!ssl) { SSL_CTX_free(ctx); close(sock); return 0; }
  SSL_set_fd(ssl, sock);
  (void)SSL_set_tlsext_host_name(ssl, host);
  X509_VERIFY_PARAM *vp = SSL_get0_param(ssl);
  if (!vp || X509_VERIFY_PARAM_set1_host(vp, host, 0) != 1 || SSL_connect(ssl) != 1) {
    SSL_free(ssl);
    SSL_CTX_free(ctx);
    close(sock);
    return 0;
  }

  char *req_buf = (char *)malloc(2048u);
  char *resp_buf = (char *)malloc(8192u);
  int ok = 0;
  if (req_buf && resp_buf) {
    char host_hdr[240];
    if (port == 443) snprintf(host_hdr, sizeof host_hdr, "%s", host);
    else snprintf(host_hdr, sizeof host_hdr, "%s:%d", host, port);
    int rlen = snprintf(
      req_buf, 2048u,
      "HEAD %s HTTP/1.1\r\n"
      "Host: %s\r\n"
      "User-Agent: DreamportsLauncher/1\r\n"
      "Accept: application/json\r\n"
      "%s%s%s"
      "%s%s%s"
      "Connection: close\r\n\r\n",
      path_q, host_hdr,
      (etag_opt && etag_opt[0]) ? "If-None-Match: " : "",
      (etag_opt && etag_opt[0]) ? etag_opt : "",
      (etag_opt && etag_opt[0]) ? "\r\n" : "",
      (ims_opt && ims_opt[0]) ? "If-Modified-Since: " : "",
      (ims_opt && ims_opt[0]) ? ims_opt : "",
      (ims_opt && ims_opt[0]) ? "\r\n" : ""
    );
    if (rlen > 0 && (size_t)rlen < 2048u && SSL_write(ssl, req_buf, rlen) == rlen) {
      size_t got_total = 0u;
      while (got_total < 8191u) {
        if (cancel_flag && *cancel_flag) break;
        int n = SSL_read(ssl, resp_buf + got_total, (int)(8191u - got_total));
        if (n <= 0) break;
        got_total += (size_t)n;
        resp_buf[got_total] = '\0';
        if (strstr(resp_buf, "\r\n\r\n") != NULL) break;
      }
      if (got_total >= 12u) ok = dl_parse_head_response(resp_buf, got_total, out);
    }
  }
  free(resp_buf);
  free(req_buf);
  SSL_shutdown(ssl);
  SSL_free(ssl);
  SSL_CTX_free(ctx);
  close(sock);
  return ok;
}
#elif defined(_WIN32)
static int dl_head_once_https_winhttp(
  const char *host,
  int port,
  const char *path_q,
  const char *etag_opt,
  const char *ims_opt,
  dl_head_res *out
) {
  memset(out, 0, sizeof *out);
  wchar_t whost[256];
  wchar_t *wpath = (wchar_t *)malloc(1024u * sizeof(wchar_t));
  if (!wpath) return 0;
  if (MultiByteToWideChar(CP_UTF8, 0, host, -1, whost, 256) <= 0 ||
      MultiByteToWideChar(CP_UTF8, 0, path_q, -1, wpath, 1024) <= 0) {
    free(wpath);
    return 0;
  }
  HINTERNET sess = WinHttpOpen(L"DreamportsLauncher/1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!sess) { free(wpath); return 0; }
  DWORD protos = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
  (void)WinHttpSetOption(sess, WINHTTP_OPTION_SECURE_PROTOCOLS, &protos, sizeof protos);
  (void)WinHttpSetTimeouts(sess, 5000, 5000, 5000, 5000);
  HINTERNET conn = WinHttpConnect(sess, whost, (INTERNET_PORT)port, 0);
  HINTERNET req = conn ? WinHttpOpenRequest(conn, L"HEAD", wpath, NULL, WINHTTP_NO_REFERER,
                                            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
  free(wpath);
  int ok = 0;
  if (req) {
    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    (void)WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof redir);
    wchar_t hdr_w[320];
    if (etag_opt && etag_opt[0]) {
      char h[200];
      snprintf(h, sizeof h, "If-None-Match: %s\r\n", etag_opt);
      if (MultiByteToWideChar(CP_UTF8, 0, h, -1, hdr_w, 320) > 0) {
        (void)WinHttpAddRequestHeaders(req, hdr_w, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
      }
    }
    if (ims_opt && ims_opt[0]) {
      char h[160];
      snprintf(h, sizeof h, "If-Modified-Since: %s\r\n", ims_opt);
      if (MultiByteToWideChar(CP_UTF8, 0, h, -1, hdr_w, 320) > 0) {
        (void)WinHttpAddRequestHeaders(req, hdr_w, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
      }
    }
    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, NULL)) {
      DWORD sc = 0, sc_sz = sizeof sc;
      if (WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                              WINHTTP_HEADER_NAME_BY_INDEX, &sc, &sc_sz, WINHTTP_NO_HEADER_INDEX)) {
        out->status_code = (int)sc;
        ok = 1;
        wchar_t val_w[512];
        DWORD vsz = sizeof val_w;
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_ETAG, WINHTTP_HEADER_NAME_BY_INDEX,
                                val_w, &vsz, WINHTTP_NO_HEADER_INDEX)) {
          (void)WideCharToMultiByte(CP_UTF8, 0, val_w, -1, out->etag, (int)sizeof out->etag, NULL, NULL);
          dl_sanitize_tsv_value(out->etag);
        }
        vsz = sizeof val_w;
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_LAST_MODIFIED, WINHTTP_HEADER_NAME_BY_INDEX,
                                val_w, &vsz, WINHTTP_NO_HEADER_INDEX)) {
          (void)WideCharToMultiByte(CP_UTF8, 0, val_w, -1, out->last_modified, (int)sizeof out->last_modified, NULL, NULL);
          dl_sanitize_tsv_value(out->last_modified);
        }
        vsz = sizeof val_w;
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                val_w, &vsz, WINHTTP_NO_HEADER_INDEX)) {
          (void)WideCharToMultiByte(CP_UTF8, 0, val_w, -1, out->location, (int)sizeof out->location, NULL, NULL);
          dl_sanitize_tsv_value(out->location);
        }
      }
    }
    WinHttpCloseHandle(req);
  }
  if (conn) WinHttpCloseHandle(conn);
  WinHttpCloseHandle(sess);
  return ok;
}
#elif defined(__APPLE__)
static size_t dl_curl_hdr_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
  size_t total = size * nmemb;
  dl_head_res *res = (dl_head_res *)userdata;
  if (!res || total == 0u) return total;
  char line[600];
  size_t n = total < sizeof line - 1u ? total : sizeof line - 1u;
  memcpy(line, ptr, n);
  line[n] = '\0';
  while (n > 0u && (line[n - 1u] == '\r' || line[n - 1u] == '\n')) line[--n] = '\0';
  if (eq_nocase_prefix(line, "etag:")) {
    const char *v = line + 5;
    while (*v == ' ' || *v == '\t') v++;
    snprintf(res->etag, sizeof res->etag, "%s", v);
    dl_sanitize_tsv_value(res->etag);
  } else if (eq_nocase_prefix(line, "last-modified:")) {
    const char *v = line + 14;
    while (*v == ' ' || *v == '\t') v++;
    snprintf(res->last_modified, sizeof res->last_modified, "%s", v);
    dl_sanitize_tsv_value(res->last_modified);
  } else if (eq_nocase_prefix(line, "location:")) {
    const char *v = line + 9;
    while (*v == ' ' || *v == '\t') v++;
    snprintf(res->location, sizeof res->location, "%s", v);
    dl_sanitize_tsv_value(res->location);
  }
  return total;
}

static int dl_head_once_https_curl(
  const char *full_url,
  const char *etag_opt,
  const char *ims_opt,
  dl_head_res *out
) {
  memset(out, 0, sizeof *out);
  CURL *curl = curl_easy_init();
  if (!curl) return 0;
  struct curl_slist *hdrs = NULL;
  if (etag_opt && etag_opt[0]) {
    char h[200];
    snprintf(h, sizeof h, "If-None-Match: %s", etag_opt);
    hdrs = curl_slist_append(hdrs, h);
  }
  if (ims_opt && ims_opt[0]) {
    char h[160];
    snprintf(h, sizeof h, "If-Modified-Since: %s", ims_opt);
    hdrs = curl_slist_append(hdrs, h);
  }
  curl_easy_setopt(curl, CURLOPT_URL, full_url);
  curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);
  curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, dl_curl_hdr_cb);
  curl_easy_setopt(curl, CURLOPT_HEADERDATA, out);
  if (hdrs) curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
  CURLcode rc = curl_easy_perform(curl);
  long code = 0;
  if (rc == CURLE_OK) {
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    out->status_code = (int)code;
  }
  if (hdrs) curl_slist_free_all(hdrs);
  curl_easy_cleanup(curl);
  return rc == CURLE_OK && out->status_code > 0;
}
#endif

static int dl_conditional_head_probe(
  const char *manifest_url,
  const char *etag_opt,
  const char *ims_opt,
  volatile int *cancel_flag,
  dl_head_res *out
) {
  memset(out, 0, sizeof *out);
  if (!manifest_url || !dp_profile_source_is_web(manifest_url)) return 0;

  char *cur_orig = (char *)malloc(256u);
  char *cur_path = (char *)malloc(1024u);
  char *next_orig = (char *)malloc(256u);
  char *next_path = (char *)malloc(1024u);
  if (!cur_orig || !cur_path || !next_orig || !next_path) {
    free(next_path); free(next_orig); free(cur_path); free(cur_orig);
    return 0;
  }
  if (!split_url_checked(manifest_url, manifest_url, cur_orig, 256u, cur_path, 1024u)) {
    free(next_path); free(next_orig); free(cur_path); free(cur_orig);
    return 0;
  }

  int ok = 0;
  for (int hop = 0; hop <= DP_NET_MAX_REDIRECTS; hop++) {
    if (cancel_flag && *cancel_flag) break;
    int is_https = 0, port = 80;
    char host[224];
    if (!dl_split_origin_host_port(cur_orig, &is_https, host, sizeof host, &port)) break;

    dl_head_res step;
    memset(&step, 0, sizeof step);
    int step_ok = 0;
    if (!is_https) {
      step_ok = dl_head_once_http_plain(host, port, cur_path, etag_opt, ims_opt, cancel_flag, &step);
    } else {
#if defined(__linux__) && !defined(__ANDROID__)
      step_ok = dl_head_once_https_openssl(host, port, cur_path, etag_opt, ims_opt, cancel_flag, &step);
#elif defined(_WIN32)
      step_ok = dl_head_once_https_winhttp(host, port, cur_path, etag_opt, ims_opt, &step);
#elif defined(__APPLE__)
      char *full = (char *)malloc(1400u);
      if (full) {
        snprintf(full, 1400u, "%s%s", cur_orig, cur_path);
        step_ok = dl_head_once_https_curl(full, etag_opt, ims_opt, &step);
        free(full);
      }
#endif
    }
    if (!step_ok) break;

    int is_redir = (step.status_code == 301 || step.status_code == 302 ||
                    step.status_code == 303 || step.status_code == 307 || step.status_code == 308);
    if (is_redir && step.location[0] && hop < DP_NET_MAX_REDIRECTS) {
      char rerr[128];
      if (!dp_net_resolve_redirect(cur_orig, cur_path, step.location,
                                   next_orig, 256u, next_path, 1024u, rerr, sizeof rerr)) {
        break;
      }
      snprintf(cur_orig, 256u, "%s", next_orig);
      snprintf(cur_path, 1024u, "%s", next_path);
      continue;
    }
    *out = step;
    ok = 1;
    break;
  }

  free(next_path);
  free(next_orig);
  free(cur_path);
  free(cur_orig);
  return ok;
}

int dp_downloads_check_updates_cached(
  const char *profile_dir,
  const char *sources_opt,
  const char *modules_dir,
  const char *current_version,
  const dp_verify_policy *policy,
  uint64_t now_ms,
  int force_refresh,
  volatile int *cancel_flag,
  dp_update_check_result *out,
  dp_download_list *out_list,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!out) {
    set_err(err, err_size, "Missing update check output struct.");
    return 0;
  }
  memset(out, 0, sizeof *out);
  if (cancel_flag && *cancel_flag) {
    set_err(err, err_size, "Update check cancelled.");
    return 0;
  }

  uint64_t cur_ms = now_ms ? now_ms : dl_now_utc_ms();
  const char *cur_ver = (current_version && current_version[0]) ? current_version : DP_LAUNCHER_VERSION;
  int using_defaults = !(sources_opt && sources_opt[0] && strcmp(sources_opt, DP_PROFILE_DEFAULT_RELEASES) != 0);
  const char *spec = using_defaults ? DP_DOWNLOADS_DEFAULT_SOURCES : sources_opt;

  uint8_t sdigest[32];
  char sources_hash[65];
  dp_net_sha256(spec, strlen(spec), sdigest);
  dp_ed25519_bytes_to_hex(sdigest, sizeof sdigest, sources_hash);

  dp_update_check_result *cached = (dp_update_check_result *)calloc(1u, sizeof *cached);
  if (!cached) {
    set_err(err, err_size, "Out of memory checking updates.");
    return 0;
  }
  int have_cache = (profile_dir && profile_dir[0]) ? dp_downloads_load_update_cache(profile_dir, cached) : 0;
  int same_sources = have_cache && strcmp(cached->sources_hash, sources_hash) == 0;

  /* 1. Fresh 12-hour TTL cache hit (when caller does not need a fresh full download list). */
  if (!force_refresh && !out_list && same_sources &&
      cached->checked_at_ms > 0u && cur_ms >= cached->checked_at_ms &&
      (cur_ms - cached->checked_at_ms) < DP_UPDATES_TTL_MS) {
    cached->from_cache = 1;
    cached->not_modified = 0;
    cached->launcher_update_available =
      (cached->launcher_version[0] && dp_downloads_compare_versions(cached->launcher_version, cur_ver) > 0) ? 1 : 0;
    *out = *cached;
    free(cached);
    return 1;
  }

  /* 2. Conditional ETag / If-Modified-Since revalidation on HTTP/HTTPS sources. */
  char probed_etag[128];
  char probed_lm[64];
  probed_etag[0] = '\0';
  probed_lm[0] = '\0';
  if (!out_list && same_sources && cached->source_url[0] &&
      dp_profile_source_is_web(cached->source_url) &&
      (cached->etag[0] || cached->last_modified[0])) {
    char *man_url = (char *)malloc(600u);
    if (man_url) {
      snprintf(man_url, 600u, "%s/modules-manifest.json", cached->source_url);
      dl_head_res hres;
      if (dl_conditional_head_probe(man_url, cached->etag, cached->last_modified, cancel_flag, &hres)) {
        if (hres.status_code == 304) {
          free(man_url);
          cached->checked_at_ms = cur_ms;
          cached->from_cache = 1;
          cached->not_modified = 1;
          if (hres.etag[0]) snprintf(cached->etag, sizeof cached->etag, "%s", hres.etag);
          if (hres.last_modified[0]) snprintf(cached->last_modified, sizeof cached->last_modified, "%s", hres.last_modified);
          cached->launcher_update_available =
            (cached->launcher_version[0] && dp_downloads_compare_versions(cached->launcher_version, cur_ver) > 0) ? 1 : 0;
          if (profile_dir && profile_dir[0]) {
            (void)dp_downloads_save_update_cache(profile_dir, cached, NULL, 0u);
          }
          *out = *cached;
          free(cached);
          return 1;
        }
        if (hres.status_code == 200) {
          snprintf(probed_etag, sizeof probed_etag, "%s", hres.etag);
          snprintf(probed_lm, sizeof probed_lm, "%s", hres.last_modified);
        }
      }
      free(man_url);
    }
  }
  free(cached);

  /* 3. Full signed manifest fetch + Ed25519 verification + installed comparison. */
  dp_download_list *list = (dp_download_list *)calloc(1u, sizeof *list);
  if (!list) {
    set_err(err, err_size, "Out of memory fetching manifest for update check.");
    return 0;
  }
  if (!dp_downloads_fetch_manifest_ex(sources_opt, policy, list, cancel_flag, NULL, NULL, err, err_size)) {
    free(list);
    return 0;
  }
  dp_downloads_compare_installed(list, modules_dir);
  dp_downloads_compare_launcher(list, cur_ver, NULL);

  /* Capture ETag / Last-Modified validators for web sources when not already probed. */
  if (!probed_etag[0] && !probed_lm[0] && list->source_url[0] && dp_profile_source_is_web(list->source_url)) {
    char *man_url = (char *)malloc(600u);
    if (man_url) {
      snprintf(man_url, 600u, "%s/modules-manifest.json", list->source_url);
      dl_head_res hres;
      if (dl_conditional_head_probe(man_url, NULL, NULL, cancel_flag, &hres) && hres.status_code == 200) {
        snprintf(probed_etag, sizeof probed_etag, "%s", hres.etag);
        snprintf(probed_lm, sizeof probed_lm, "%s", hres.last_modified);
      }
      free(man_url);
    }
  }

  out->from_cache = 0;
  out->not_modified = 0;
  out->launcher_update_available = (list->launcher.present && list->launcher.state == DP_DL_STATE_UPDATE) ? 1 : 0;
  if (list->launcher.present) {
    snprintf(out->launcher_version, sizeof out->launcher_version, "%s", list->launcher.version);
  }
  out->outdated_count = 0u;
  for (uint32_t i = 0u; i < list->count && out->outdated_count < DP_UPDATES_MAX_OUTDATED; i++) {
    if (list->items[i].state == DP_DL_STATE_UPDATE) {
      snprintf(out->outdated_game_ids[out->outdated_count++], 80u, "%s", list->items[i].game_id);
    }
  }
  out->checked_at_ms = cur_ms;
  out->manifest_serial = list->manifest_serial;
  snprintf(out->generated_at, sizeof out->generated_at, "%s", list->generated_at);
  snprintf(out->source_url, sizeof out->source_url, "%s", list->source_url);
  snprintf(out->sources_hash, sizeof out->sources_hash, "%s", sources_hash);
  snprintf(out->etag, sizeof out->etag, "%s", probed_etag);
  snprintf(out->last_modified, sizeof out->last_modified, "%s", probed_lm);

  if (profile_dir && profile_dir[0]) {
    (void)dp_downloads_save_update_cache(profile_dir, out, NULL, 0u);
  }
  if (out_list) *out_list = *list;
  free(list);
  return 1;
}

#ifdef _WIN32
static int append_win_arg_quoted(wchar_t **io_buf, size_t *io_len, size_t *io_cap, const wchar_t *arg) {
  size_t alen = wcslen(arg);
  size_t need = *io_len + alen * 2u + 8u;
  if (need > *io_cap) {
    size_t ncap = *io_cap ? *io_cap * 2u : 512u;
    while (ncap < need) ncap *= 2u;
    wchar_t *grown = (wchar_t *)realloc(*io_buf, ncap * sizeof(wchar_t));
    if (!grown) return 0;
    *io_buf = grown;
    *io_cap = ncap;
  }
  wchar_t *b = *io_buf;
  if (*io_len > 0u) b[(*io_len)++] = L' ';
  b[(*io_len)++] = L'"';
  size_t bs = 0u;
  for (size_t i = 0u; i < alen; i++) {
    if (arg[i] == L'\\') {
      bs++;
    } else if (arg[i] == L'"') {
      for (size_t k = 0u; k < bs * 2u + 1u; k++) b[(*io_len)++] = L'\\';
      b[(*io_len)++] = L'"';
      bs = 0u;
    } else {
      for (size_t k = 0u; k < bs; k++) b[(*io_len)++] = L'\\';
      b[(*io_len)++] = arg[i];
      bs = 0u;
    }
  }
  for (size_t k = 0u; k < bs * 2u; k++) b[(*io_len)++] = L'\\';
  b[(*io_len)++] = L'"';
  b[*io_len] = L'\0';
  return 1;
}
#endif

int dp_downloads_relaunch_self(int argc, char **argv) {
#ifdef _WIN32
  wchar_t *exe_w = (wchar_t *)malloc(4096u * sizeof(wchar_t));
  if (!exe_w) return 0;
  DWORD n = GetModuleFileNameW(NULL, exe_w, 4096u);
  if (n == 0u || n >= 4096u) {
    free(exe_w);
    return 0;
  }
  wchar_t *cmd = NULL;
  size_t cmd_len = 0u, cmd_cap = 0u;
  int ok = append_win_arg_quoted(&cmd, &cmd_len, &cmd_cap, exe_w);
  for (int i = 1; ok && argv && i < argc; i++) {
    const char *a = argv[i] ? argv[i] : "";
    int wlen = MultiByteToWideChar(CP_UTF8, 0, a, -1, NULL, 0);
    if (wlen <= 0) { ok = 0; break; }
    wchar_t *wa = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!wa) { ok = 0; break; }
    if (MultiByteToWideChar(CP_UTF8, 0, a, -1, wa, wlen) > 0) {
      ok = append_win_arg_quoted(&cmd, &cmd_len, &cmd_cap, wa);
    } else {
      ok = 0;
    }
    free(wa);
  }
  if (!ok || !cmd) {
    free(cmd);
    free(exe_w);
    return 0;
  }
  fflush(NULL);
  STARTUPINFOW si;
  PROCESS_INFORMATION pi;
  memset(&si, 0, sizeof si);
  memset(&pi, 0, sizeof pi);
  si.cb = sizeof si;
  BOOL launched = CreateProcessW(exe_w, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
  if (launched) {
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
  }
  free(cmd);
  free(exe_w);
  return launched ? 1 : 0;
#else
  char *exe_path = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!exe_path) return 0;
  const char *arg0 = (argc > 0 && argv && argv[0]) ? argv[0] : NULL;
  if (!dp_downloads_current_exe_path(arg0, exe_path, DP_PROFILE_PATH_MAX) || !exe_path[0]) {
    free(exe_path);
    return 0;
  }
  int out_argc = (argc > 0 && argv) ? argc : 1;
  char **exec_argv = (char **)calloc((size_t)out_argc + 1u, sizeof(char *));
  if (!exec_argv) {
    free(exe_path);
    return 0;
  }
  exec_argv[0] = exe_path;
  for (int i = 1; i < out_argc; i++) {
    exec_argv[i] = argv[i];
  }
  exec_argv[out_argc] = NULL;
  fflush(NULL);
  (void)execv(exe_path, exec_argv);
  free(exec_argv);
  free(exe_path);
  return 0;
#endif
}
