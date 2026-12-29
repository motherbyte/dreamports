/*
 * Player profile folder, atomic settings persistence, legacy copy-store
 * migration, and external-modification save backup guard.
 *
 * SPDX-License-Identifier: MIT
 */

#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "profile.h"
#include "theme.h"
#include "disc_hash.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <direct.h>
#include <io.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

static void set_err(char *buf, size_t sz, const char *msg) {
  if (!buf || !sz) return;
  snprintf(buf, sz, "%s", msg ? msg : "");
}

static int clamp_touch_opacity(int pct) {
  if (pct < 20) return 20;
  if (pct > 100) return 100;
  int snapped = ((pct + 2) / 5) * 5;
  if (snapped < 20) snapped = 20;
  if (snapped > 100) snapped = 100;
  return snapped;
}

static int clamp_display_scale_val(int scale) {
  if (scale >= DP_DISPLAY_SCALE_1X && scale <= DP_DISPLAY_SCALE_FIT) return scale;
  return DP_DISPLAY_SCALE_1X;
}

static const char *display_scale_str(int scale) {
  switch (clamp_display_scale_val(scale)) {
    case DP_DISPLAY_SCALE_2X: return "2x";
    case DP_DISPLAY_SCALE_3X: return "3x";
    case DP_DISPLAY_SCALE_4X: return "4x";
    case DP_DISPLAY_SCALE_AUTO: return "auto";
    case DP_DISPLAY_SCALE_FIT: return "fit";
    case DP_DISPLAY_SCALE_1X:
    default: return "1x";
  }
}

static int parse_display_scale_str(const char *s, int *out_ok) {
  if (out_ok) *out_ok = 0;
  if (!s || !s[0]) return DP_DISPLAY_SCALE_1X;
  if (strcmp(s, "1x") == 0 || strcmp(s, "1") == 0) { if (out_ok) *out_ok = 1; return DP_DISPLAY_SCALE_1X; }
  if (strcmp(s, "2x") == 0 || strcmp(s, "2") == 0) { if (out_ok) *out_ok = 1; return DP_DISPLAY_SCALE_2X; }
  if (strcmp(s, "3x") == 0 || strcmp(s, "3") == 0) { if (out_ok) *out_ok = 1; return DP_DISPLAY_SCALE_3X; }
  if (strcmp(s, "4x") == 0 || strcmp(s, "4") == 0) { if (out_ok) *out_ok = 1; return DP_DISPLAY_SCALE_4X; }
  if (strcmp(s, "auto") == 0 || strcmp(s, "integer") == 0) { if (out_ok) *out_ok = 1; return DP_DISPLAY_SCALE_AUTO; }
  if (strcmp(s, "fit") == 0) { if (out_ok) *out_ok = 1; return DP_DISPLAY_SCALE_FIT; }
  return DP_DISPLAY_SCALE_1X;
}

static void defaults_of(dp_profile_settings *s) {
  memset(s, 0, sizeof *s);
  snprintf(s->name, sizeof s->name, "Player");
  s->volume = 1.0f;
  s->muted = 0;
  s->window_scale = 0;
  s->integer_scale = 0;
  s->display_scale = DP_DISPLAY_SCALE_1X;
  snprintf(s->theme, sizeof s->theme, "system");
  s->menu_sounds = 0;
  snprintf(s->motion, sizeof s->motion, "full");
  s->early_dreamports = 0;
  snprintf(s->transition, sizeof s->transition, "pixels");
  snprintf(s->logo_pose, sizeof s->logo_pose, "leap");
  snprintf(s->logo_colour, sizeof s->logo_colour, "deep");
  s->touch_opacity = 60;
  s->sync_enabled = 0;
  snprintf(s->server_url, sizeof s->server_url, "%s", DP_PROFILE_DEFAULT_SERVER);
  snprintf(s->releases_url, sizeof s->releases_url, "%s", DP_PROFILE_DEFAULT_RELEASES);
}

void dp_profile_forget_choices(dp_profile_settings *s) {
  if (!s) return;
  snprintf(s->theme, sizeof s->theme, "system");
  s->menu_sounds = 0;
  snprintf(s->motion, sizeof s->motion, "full");
  s->early_dreamports = 0;
  snprintf(s->transition, sizeof s->transition, "pixels");
  snprintf(s->logo_pose, sizeof s->logo_pose, "leap");
  snprintf(s->logo_colour, sizeof s->logo_colour, "deep");
  s->touch_opacity = 60;
}

static char path_sep_of(dp_profile_os os_kind) {
  return os_kind == DP_PROFILE_OS_WINDOWS ? '\\' : '/';
}

static int join_two(char *out, size_t out_sz, const char *base, char sep, const char *leaf) {
  if (!base || !base[0] || !leaf || !leaf[0]) return 0;
  size_t blen = strlen(base);
  while (blen > 1u && (base[blen - 1u] == '/' || base[blen - 1u] == '\\')) blen--;
  int n = snprintf(out, out_sz, "%.*s%c%s", (int)blen, base, sep, leaf);
  return n > 0 && (size_t)n < out_sz;
}

int dp_profile_resolve_dir_env(
  const char *cli_dir,
  dp_profile_os os_kind,
  const dp_profile_env *env,
  char *out,
  size_t out_size
) {
  if (!out || out_size < 8u) return 0;
  out[0] = '\0';

  if (cli_dir && cli_dir[0]) {
    int n = snprintf(out, out_size, "%s", cli_dir);
    return n > 0 && (size_t)n < out_size;
  }
  if (env && env->dreamports_profile && env->dreamports_profile[0]) {
    int n = snprintf(out, out_size, "%s", env->dreamports_profile);
    return n > 0 && (size_t)n < out_size;
  }
  if (!env) return 0;

  char sep = path_sep_of(os_kind);
  if (os_kind == DP_PROFILE_OS_MACOS) {
    if (!env->home || !env->home[0]) return 0;
    return join_two(out, out_size, env->home, '/', "Library/Application Support/Dreamports");
  }
  if (os_kind == DP_PROFILE_OS_WINDOWS) {
    const char *base = (env->appdata && env->appdata[0]) ? env->appdata : env->localappdata;
    if (!base || !base[0]) return 0;
    return join_two(out, out_size, base, '\\', "Dreamports");
  }
  if (env->xdg_data_home && env->xdg_data_home[0]) {
    return join_two(out, out_size, env->xdg_data_home, sep, "dreamports");
  }
  if (!env->home || !env->home[0]) return 0;
  return join_two(out, out_size, env->home, sep, ".local/share/dreamports");
}

int dp_profile_resolve_dir(const char *cli_dir, char *out, size_t out_size) {
  dp_profile_env env;
  env.dreamports_profile = getenv("DREAMPORTS_PROFILE");
  env.xdg_data_home = getenv("XDG_DATA_HOME");
  env.home = getenv("HOME");
  env.appdata = getenv("APPDATA");
  env.localappdata = getenv("LOCALAPPDATA");
#if defined(_WIN32)
  dp_profile_os os_kind = DP_PROFILE_OS_WINDOWS;
#elif defined(__APPLE__)
  dp_profile_os os_kind = DP_PROFILE_OS_MACOS;
#else
  dp_profile_os os_kind = DP_PROFILE_OS_LINUX;
#endif
  return dp_profile_resolve_dir_env(cli_dir, os_kind, &env, out, out_size);
}

static int mkdir_one_mode(const char *dir, int restricted_0700) {
#ifdef _WIN32
  (void)restricted_0700;
  if (_mkdir(dir) == 0) return 1;
  return errno == EEXIST;
#else
  mode_t m = restricted_0700 ? 0700 : 0755;
  if (mkdir(dir, m) == 0) {
    if (restricted_0700) (void)chmod(dir, 0700);
    return 1;
  }
  if (errno == EEXIST) {
    struct stat st;
    if (stat(dir, &st) == 0 && S_ISDIR(st.st_mode)) {
      if (restricted_0700) (void)chmod(dir, 0700);
      return 1;
    }
  }
  return 0;
#endif
}

static int ensure_dir_tree(const char *dir_path, int leaf_0700) {
  char buf[DP_PROFILE_PATH_MAX];
  if (!dir_path || !dir_path[0] || snprintf(buf, sizeof buf, "%s", dir_path) >= (int)sizeof buf) return 0;

  size_t len = strlen(buf);
  while (len > 1u && (buf[len - 1u] == '/' || buf[len - 1u] == '\\')) buf[--len] = '\0';

  for (size_t i = 1u; i < len; i++) {
    if (buf[i] == '/' || buf[i] == '\\') {
#ifdef _WIN32
      if (i == 2u && buf[1] == ':') continue;
#endif
      char saved = buf[i];
      buf[i] = '\0';
      if (!mkdir_one_mode(buf, 0)) return 0;
      buf[i] = saved;
    }
  }
  return mkdir_one_mode(buf, leaf_0700);
}

int dp_profile_ensure_dirs(const char *profile_dir, char *err, size_t err_size) {
  if (!profile_dir || !profile_dir[0]) {
    set_err(err, err_size, "Missing profile folder path.");
    return 0;
  }
  if (!ensure_dir_tree(profile_dir, 1)) {
    set_err(err, err_size, "Can't create profile folder.");
    return 0;
  }
  char saves[DP_PROFILE_PATH_MAX];
#ifdef _WIN32
  char sep = '\\';
#else
  char sep = '/';
#endif
  if (!join_two(saves, sizeof saves, profile_dir, sep, "saves") || !mkdir_one_mode(saves, 1)) {
    set_err(err, err_size, "Can't create profile saves folder.");
    return 0;
  }
  return 1;
}

int dp_profile_init(dp_profile *profile, const char *profile_dir, int create_dirs, char *err, size_t err_size) {
  if (!profile) return 0;
  memset(profile, 0, sizeof *profile);
  defaults_of(&profile->settings);

  if (!profile_dir || !profile_dir[0]) {
    set_err(err, err_size, "Missing profile directory.");
    return 0;
  }
  if (snprintf(profile->dir, sizeof profile->dir, "%s", profile_dir) >= (int)sizeof profile->dir) {
    set_err(err, err_size, "Profile path too long.");
    return 0;
  }

#ifdef _WIN32
  char sep = '\\';
#else
  char sep = '/';
#endif
  if (!join_two(profile->saves_dir, sizeof profile->saves_dir, profile->dir, sep, "saves") ||
      !join_two(profile->reports_dir, sizeof profile->reports_dir, profile->dir, sep, "reports") ||
      !join_two(profile->copies_path, sizeof profile->copies_path, profile->dir, sep, "copies.tsv") ||
      !join_two(profile->settings_path, sizeof profile->settings_path, profile->dir, sep, "settings.tsv") ||
      !join_two(profile->controls_path, sizeof profile->controls_path, profile->dir, sep, "controls.tsv") ||
      !join_two(profile->achievements_path, sizeof profile->achievements_path, profile->dir, sep, "achievements.jsonl") ||
      !join_two(profile->auth_path, sizeof profile->auth_path, profile->dir, sep, "auth.tsv")) {
    set_err(err, err_size, "Profile subpath too long.");
    return 0;
  }

  if (create_dirs && !dp_profile_ensure_dirs(profile->dir, err, err_size)) return 0;
  return 1;
}

int dp_profile_save_path(const dp_profile *profile, const char *game_id, char *out, size_t out_size) {
  if (!profile || !profile->saves_dir[0] || !out || out_size < 16u) return 0;
  char clean[128];
  size_t pos = 0;
  if (game_id && game_id[0]) {
    for (const char *p = game_id; *p && pos + 5u < sizeof clean; p++) {
      unsigned char c = (unsigned char)*p;
      if (c == '.' && (p[1] == '.' || pos == 0 || clean[pos - 1u] == '_')) clean[pos++] = '_';
      else if (isalnum(c) || c == '-' || c == '_' || c == '.') clean[pos++] = (char)c;
      else clean[pos++] = '_';
    }
  }
  clean[pos] = '\0';
  if (clean[0] == '\0' || strcmp(clean, ".") == 0 || strcmp(clean, "..") == 0) {
    snprintf(clean, sizeof clean, "game");
  }
  char fname[136];
  snprintf(fname, sizeof fname, "%s.sav", clean);
#ifdef _WIN32
  char sep = '\\';
#else
  char sep = '/';
#endif
  return join_two(out, out_size, profile->saves_dir, sep, fname);
}

static int on_disk(FILE *f) {
  if (fflush(f) != 0) return 0;
#ifdef _WIN32
  return _commit(_fileno(f)) == 0;
#else
  return fsync(fileno(f)) == 0;
#endif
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

static int atomic_replace_file(const char *tmp_path, const char *target_path) {
#ifdef _WIN32
  return MoveFileExA(tmp_path, target_path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
  if (rename(tmp_path, target_path) != 0) return 0;
  fsync_parent_dir(target_path);
  return 1;
#endif
}

int dp_profile_migrate_legacy_copies(const dp_profile *profile, const char *legacy_copies_path, char *err, size_t err_size) {
  if (!profile || !profile->copies_path[0]) return 0;
  if (!legacy_copies_path || !legacy_copies_path[0]) return 1;
  if (strcmp(profile->copies_path, legacy_copies_path) == 0) return 1;

  FILE *dst_chk = fopen(profile->copies_path, "rb");
  if (dst_chk) {
    fclose(dst_chk);
    return 1;
  }

  FILE *src = fopen(legacy_copies_path, "rb");
  if (!src) return 1;

  if (!dp_profile_ensure_dirs(profile->dir, err, err_size)) {
    fclose(src);
    return 0;
  }

  char tmp[DP_PROFILE_PATH_MAX + 8u];
  if (snprintf(tmp, sizeof tmp, "%s.tmp", profile->copies_path) >= (int)sizeof tmp) {
    fclose(src);
    set_err(err, err_size, "Profile copy path too long.");
    return 0;
  }

  FILE *dst = fopen(tmp, "wb");
  if (!dst) {
    fclose(src);
    set_err(err, err_size, "Can't create temporary copies file in profile.");
    return 0;
  }

  uint8_t buf[8192];
  int ok = 1;
  for (;;) {
    size_t got = fread(buf, 1, sizeof buf, src);
    if (got > 0 && fwrite(buf, 1, got, dst) != got) {
      ok = 0;
      break;
    }
    if (got < sizeof buf) {
      if (ferror(src)) ok = 0;
      break;
    }
  }
  fclose(src);

  if (ok && !on_disk(dst)) ok = 0;
  if (fclose(dst) != 0) ok = 0;
  if (ok && !atomic_replace_file(tmp, profile->copies_path)) ok = 0;
  if (!ok) {
    remove(tmp);
    set_err(err, err_size, "Failed migrating copies into profile.");
    return 0;
  }
  return 1;
}

/* --- TSV Settings Persistence --------------------------------------------------------------- */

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

static const char *read_escaped(const char *p, char *out, size_t out_sz) {
  size_t pos = 0;
  while (*p && *p != '\t' && *p != '\n' && *p != '\r') {
    char ch = *p++;
    if (ch == '\\' && *p) {
      char esc = *p++;
      if (esc == 't') ch = '\t';
      else if (esc == 'n') ch = '\n';
      else if (esc == 'r') ch = '\r';
      else ch = esc;
    }
    if (pos + 1u < out_sz) out[pos++] = ch;
  }
  out[pos] = '\0';
  if (*p == '\t') p++;
  return p;
}

int dp_profile_get_extra(const dp_profile_settings *s, const char *game_id, const char *extra_id, int *out_enabled) {
  if (!s || !game_id || !extra_id) return 0;
  for (uint32_t i = 0; i < s->extra_count; i++) {
    if (strcmp(s->extras[i].game_id, game_id) == 0 && strcmp(s->extras[i].extra_id, extra_id) == 0) {
      if (out_enabled) *out_enabled = s->extras[i].enabled ? 1 : 0;
      return 1;
    }
  }
  return 0;
}

int dp_profile_set_extra(dp_profile_settings *s, const char *game_id, const char *extra_id, int enabled) {
  if (!s || !game_id || !game_id[0] || !extra_id || !extra_id[0]) return 0;
  for (uint32_t i = 0; i < s->extra_count; i++) {
    if (strcmp(s->extras[i].game_id, game_id) == 0 && strcmp(s->extras[i].extra_id, extra_id) == 0) {
      s->extras[i].enabled = enabled ? 1 : 0;
      return 1;
    }
  }
  if (s->extra_count >= DP_PROFILE_MAX_EXTRAS) return 0;
  dp_profile_extra_pref *dst = &s->extras[s->extra_count++];
  snprintf(dst->game_id, sizeof dst->game_id, "%s", game_id);
  snprintf(dst->extra_id, sizeof dst->extra_id, "%s", extra_id);
  dst->enabled = enabled ? 1 : 0;
  return 1;
}

static void record_unknown(dp_profile_settings *s, const char *key, const char *val) {
  for (uint32_t i = 0; i < s->unknown_count; i++) {
    if (strcmp(s->unknown[i].key, key) == 0) {
      snprintf(s->unknown[i].value, sizeof s->unknown[i].value, "%s", val);
      return;
    }
  }
  if (s->unknown_count >= DP_PROFILE_MAX_UNKNOWN) return;
  dp_profile_kv *dst = &s->unknown[s->unknown_count++];
  snprintf(dst->key, sizeof dst->key, "%s", key);
  snprintf(dst->value, sizeof dst->value, "%s", val);
}

static int eq_nocase_n(const char *a, const char *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
  }
  return 1;
}

static int normalize_authority(
  const char *rest,
  size_t auth_len,
  int force_https,
  int require_loopback_http,
  char *out_host_port,
  size_t host_port_sz,
  int *out_is_https
) {
  if (!rest || auth_len == 0u || auth_len >= 240u) return 0;
  const char *colon = (const char *)memchr(rest, ':', auth_len);
  size_t host_len = colon ? (size_t)(colon - rest) : auth_len;
  if (host_len == 0u || host_len >= 200u) return 0;

  char host[200];
  for (size_t i = 0; i < host_len; i++) {
    unsigned char ch = (unsigned char)rest[i];
    if (!isalnum(ch) && ch != '.' && ch != '-') return 0;
    host[i] = (char)tolower(ch);
  }
  host[host_len] = '\0';
  if (host[0] == '.' || host[0] == '-' || host[host_len - 1u] == '.' || host[host_len - 1u] == '-') return 0;
  if (strstr(host, "..") != NULL) return 0;

  int is_loopback = (strcmp(host, "127.0.0.1") == 0 || strcmp(host, "localhost") == 0);
  int is_https = force_https >= 0 ? (force_https ? 1 : 0) : (is_loopback ? 0 : 1);
  if (require_loopback_http && !is_https && !is_loopback) return 0;

  int port = is_https ? 443 : 80;
  if (colon) {
    size_t plen = auth_len - host_len - 1u;
    if (plen == 0u || plen > 5u) return 0;
    if (plen > 1u && colon[1] == '0') return 0;
    int p = 0;
    for (size_t i = 0; i < plen; i++) {
      unsigned char ch = (unsigned char)colon[1u + i];
      if (!isdigit(ch)) return 0;
      p = p * 10 + (int)(ch - '0');
    }
    if (p < 1 || p > 65535) return 0;
    port = p;
  }

  int n;
  if ((is_https && port == 443) || (!is_https && port == 80)) {
    n = snprintf(out_host_port, host_port_sz, "%s", host);
  } else {
    n = snprintf(out_host_port, host_port_sz, "%s:%d", host, port);
  }
  if (n <= 0 || (size_t)n >= host_port_sz) return 0;
  if (out_is_https) *out_is_https = is_https;
  return 1;
}

static int normalize_url_common(const char *raw, int allow_path, char *out, size_t out_size) {
  if (!raw || !out || out_size < 16u) return 0;
  out[0] = '\0';

  while (*raw && (*raw == ' ' || *raw == '\t' || *raw == '\r' || *raw == '\n')) raw++;
  size_t raw_len = strlen(raw);
  while (raw_len > 0u && (raw[raw_len - 1u] == ' ' || raw[raw_len - 1u] == '\t' ||
                          raw[raw_len - 1u] == '\r' || raw[raw_len - 1u] == '\n')) {
    raw_len--;
  }
  if (raw_len == 0u || raw_len >= 256u) return 0;

  for (size_t i = 0; i < raw_len; i++) {
    unsigned char ch = (unsigned char)raw[i];
    if (ch <= 0x20u || ch == 0x7Fu || ch == '?' || ch == '#' || ch == '@') return 0;
  }

  int is_https = 0;
  const char *rest = NULL;
  if (raw_len > 8u && eq_nocase_n(raw, "https://", 8u)) {
    is_https = 1;
    rest = raw + 8u;
  } else if (raw_len > 7u && eq_nocase_n(raw, "http://", 7u)) {
    is_https = 0;
    rest = raw + 7u;
  } else {
    return 0;
  }

  size_t rest_len = (size_t)((raw + raw_len) - rest);
  const char *slash = (const char *)memchr(rest, '/', rest_len);
  size_t auth_len = slash ? (size_t)(slash - rest) : rest_len;
  char clean_path[224];
  clean_path[0] = '\0';
  if (slash) {
    size_t tail_len = (size_t)((rest + rest_len) - slash);
    if (!allow_path) {
      if (tail_len > 1u) return 0;
    } else {
      while (tail_len > 0u && slash[tail_len - 1u] == '/') tail_len--;
      if (tail_len >= sizeof clean_path) return 0;
      for (size_t i = 0; i < tail_len; i++) {
        unsigned char ch = (unsigned char)slash[i];
        if (!isalnum(ch) && ch != '/' && ch != '-' && ch != '_' && ch != '.' && ch != ':') return 0;
      }
      if (tail_len > 0u) {
        memcpy(clean_path, slash, tail_len);
        clean_path[tail_len] = '\0';
        if (strstr(clean_path, "..") != NULL || strstr(clean_path, "//") != NULL) return 0;
      }
    }
  }

  char host_port[224];
  if (!normalize_authority(rest, auth_len, is_https, 1, host_port, sizeof host_port, NULL)) return 0;

  int n = snprintf(out, out_size, "%s://%s%s", is_https ? "https" : "http", host_port, clean_path);
  if (n <= 0 || (size_t)n >= out_size || (size_t)n >= 256u) {
    out[0] = '\0';
    return 0;
  }
  return 1;
}

int dp_profile_normalize_server_url(const char *raw, char *out, size_t out_size) {
  return normalize_url_common(raw, 0, out, out_size);
}

int dp_profile_normalize_releases_url(const char *raw, char *out, size_t out_size) {
  return normalize_url_common(raw, 1, out, out_size);
}

int dp_profile_source_is_web(const char *source) {
  if (!source) return 0;
  static const char *const SCHEMES[2] = { "https://", "http://" };
  for (int k = 0; k < 2; k++) {
    const char *p = SCHEMES[k];
    const char *q = source;
    while (*p && tolower((unsigned char)*q) == *p) { p++; q++; }
    if (!*p) return 1;
  }
  return 0;
}

static int is_base58_char(char c) {
  if (c >= '1' && c <= '9') return 1;
  if (c >= 'A' && c <= 'H') return 1;
  if (c >= 'J' && c <= 'N') return 1;
  if (c >= 'P' && c <= 'Z') return 1;
  if (c >= 'a' && c <= 'k') return 1;
  if (c >= 'm' && c <= 'z') return 1;
  return 0;
}

static int valid_radicle_z_id(const char *s, size_t len) {
  if (!s || s[0] != 'z' || len < 21u || len > 65u) return 0;
  for (size_t i = 1u; i < len; i++) {
    if (!is_base58_char(s[i])) return 0;
  }
  return 1;
}

static int valid_rad_segments(const char *s, size_t len, size_t max_len) {
  if (!s || len == 0u || len >= max_len) return 0;
  if (s[0] == '/' || s[len - 1u] == '/') return 0;
  size_t seg_start = 0u;
  for (size_t i = 0u; i <= len; i++) {
    if (i == len || s[i] == '/') {
      size_t seg_len = i - seg_start;
      if (seg_len == 0u) return 0;
      if ((seg_len == 1u && s[seg_start] == '.') ||
          (seg_len == 2u && s[seg_start] == '.' && s[seg_start + 1u] == '.')) return 0;
      seg_start = i + 1u;
    } else {
      unsigned char ch = (unsigned char)s[i];
      if (!isalnum(ch) && ch != '-' && ch != '_' && ch != '.') return 0;
    }
  }
  return 1;
}

int dp_profile_source_is_radicle(const char *source) {
  if (!source) return 0;
  while (*source == ' ' || *source == '\t') source++;
  return eq_nocase_n(source, "rad:", 4u);
}

int dp_profile_parse_radicle_source(
  const char *source,
  char *out_seed_origin,
  size_t seed_sz,
  char *out_rid,
  size_t rid_sz,
  char *out_ref,
  size_t ref_sz,
  char *out_subpath,
  size_t subpath_sz
) {
  if (out_seed_origin && seed_sz > 0u) out_seed_origin[0] = '\0';
  if (out_rid && rid_sz > 0u) out_rid[0] = '\0';
  if (out_ref && ref_sz > 0u) out_ref[0] = '\0';
  if (out_subpath && subpath_sz > 0u) out_subpath[0] = '\0';
  if (!source) return 0;

  while (*source == ' ' || *source == '\t') source++;
  size_t raw_len = strlen(source);
  while (raw_len > 0u && (source[raw_len - 1u] == ' ' || source[raw_len - 1u] == '\t')) raw_len--;
  if (raw_len < 5u || raw_len >= DP_PROFILE_SOURCE_MAX) return 0;

  for (size_t i = 0u; i < raw_len; i++) {
    unsigned char ch = (unsigned char)source[i];
    if (ch <= 0x20u || ch == 0x7Fu || ch == '?' || ch == '@' || ch == '\\') return 0;
  }
  if (!eq_nocase_n(source, "rad:", 4u)) return 0;

  const char *end = source + raw_len;
  const char *hash = (const char *)memchr(source, '#', raw_len);
  const char *body_end = hash ? hash : end;

  char ref_buf[80];
  ref_buf[0] = '\0';
  if (hash) {
    const char *rp = hash + 1;
    size_t rlen = (size_t)(end - rp);
    if (!valid_rad_segments(rp, rlen, sizeof ref_buf)) return 0;
    memcpy(ref_buf, rp, rlen);
    ref_buf[rlen] = '\0';
  }

  char seed_buf[256];
  seed_buf[0] = '\0';
  const char *rid_start = NULL;
  if (raw_len >= 6u && eq_nocase_n(source, "rad://", 6u)) {
    const char *host_start = source + 6;
    if (host_start >= body_end) return 0;
    const char *slash = (const char *)memchr(host_start, '/', (size_t)(body_end - host_start));
    if (!slash) return 0;
    char host_port[224];
    int is_https = 1;
    if (!normalize_authority(host_start, (size_t)(slash - host_start), -1, 0,
                             host_port, sizeof host_port, &is_https)) return 0;
    if (snprintf(seed_buf, sizeof seed_buf, "%s://%s", is_https ? "https" : "http", host_port) >= (int)sizeof seed_buf) {
      return 0;
    }
    rid_start = slash + 1;
    if ((size_t)(body_end - rid_start) > 4u && eq_nocase_n(rid_start, "rad:", 4u)) {
      rid_start += 4;
    }
  } else {
    rid_start = source + 4;
  }

  if (rid_start >= body_end) return 0;
  const char *sub_slash = (const char *)memchr(rid_start, '/', (size_t)(body_end - rid_start));
  size_t zid_len = sub_slash ? (size_t)(sub_slash - rid_start) : (size_t)(body_end - rid_start);
  if (!valid_radicle_z_id(rid_start, zid_len)) return 0;

  char rid_buf[80];
  if (snprintf(rid_buf, sizeof rid_buf, "rad:%.*s", (int)zid_len, rid_start) >= (int)sizeof rid_buf) return 0;

  char sub_buf[256];
  sub_buf[0] = '\0';
  if (sub_slash) {
    const char *sp = sub_slash + 1;
    size_t slen = (size_t)(body_end - sp);
    while (slen > 0u && sp[slen - 1u] == '/') slen--;
    if (slen > 0u) {
      if (!valid_rad_segments(sp, slen, sizeof sub_buf)) return 0;
      memcpy(sub_buf, sp, slen);
      sub_buf[slen] = '\0';
    }
  }

  if (out_seed_origin && seed_sz > 0u) {
    if (strlen(seed_buf) >= seed_sz) return 0;
    snprintf(out_seed_origin, seed_sz, "%s", seed_buf);
  }
  if (out_rid && rid_sz > 0u) {
    if (strlen(rid_buf) >= rid_sz) return 0;
    snprintf(out_rid, rid_sz, "%s", rid_buf);
  }
  if (out_ref && ref_sz > 0u) {
    if (strlen(ref_buf) >= ref_sz) return 0;
    snprintf(out_ref, ref_sz, "%s", ref_buf);
  }
  if (out_subpath && subpath_sz > 0u) {
    if (strlen(sub_buf) >= subpath_sz) return 0;
    snprintf(out_subpath, subpath_sz, "%s", sub_buf);
  }
  return 1;
}

int dp_profile_normalize_source(const char *raw, char *out, size_t out_size) {
  if (!raw || !out || out_size == 0u) return 0;
  out[0] = '\0';
  while (*raw == ' ' || *raw == '\t') raw++;
  if (dp_profile_source_is_web(raw)) return dp_profile_normalize_releases_url(raw, out, out_size);
  if (dp_profile_source_is_radicle(raw)) {
    char seed[256], rid[80], ref[80], sub[256];
    if (!dp_profile_parse_radicle_source(raw, seed, sizeof seed, rid, sizeof rid, ref, sizeof ref, sub, sizeof sub)) {
      return 0;
    }
    const char *host_part = seed;
    if (eq_nocase_n(host_part, "https://", 8u)) host_part += 8;
    else if (eq_nocase_n(host_part, "http://", 7u)) host_part += 7;
    int n;
    if (seed[0]) {
      n = snprintf(out, out_size, "rad://%s/%s%s%s%s%s",
                   host_part, rid,
                   sub[0] ? "/" : "", sub,
                   ref[0] ? "#" : "", ref);
    } else {
      n = snprintf(out, out_size, "%s%s%s%s%s",
                   rid,
                   sub[0] ? "/" : "", sub,
                   ref[0] ? "#" : "", ref);
    }
    if (n <= 0 || (size_t)n >= out_size || (size_t)n >= DP_PROFILE_SOURCE_MAX) {
      out[0] = '\0';
      return 0;
    }
    return 1;
  }

  const char *p = raw;
  if ((p[0] == 'f' || p[0] == 'F') && (p[1] == 'i' || p[1] == 'I') && (p[2] == 'l' || p[2] == 'L') &&
      (p[3] == 'e' || p[3] == 'E') && p[4] == ':' && p[5] == '/' && p[6] == '/') {
    p += 7;
    /* file:///C:/folder names a drive after its third slash */
    if (p[0] == '/' && isalpha((unsigned char)p[1]) && p[2] == ':') p++;
  }
  int drive = isalpha((unsigned char)p[0]) && p[1] == ':' && (p[2] == '/' || p[2] == '\\');
  int share = p[0] == '\\' && p[1] == '\\';
  if (p[0] != '/' && !drive && !share) return 0;

  size_t len = strlen(p);
  while (len > 0u && (p[len - 1u] == ' ' || p[len - 1u] == '\t')) len--;
  size_t root = drive ? 3u : 1u;
  while (len > root && (p[len - 1u] == '/' || p[len - 1u] == '\\')) len--;
  if (len == 0u || len >= out_size || len >= DP_PROFILE_SOURCE_MAX) return 0;
  for (size_t i = 0u; i < len; i++) {
    if ((unsigned char)p[i] < 0x20u || p[i] == 0x7f) return 0;
  }
  memcpy(out, p, len);
  out[len] = '\0';
  return 1;
}

static int parse_settings_line(dp_profile_settings *s, char *line) {
  size_t len = strlen(line);
  while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) line[--len] = '\0';
  if (len == 0u || line[0] == '#' || strcmp(line, "dp-settings-v1") == 0) return 1;

  char *tab = strchr(line, '\t');
  if (!tab) return 0;

  char key[256];
  char val[1024];
  const char *p = read_escaped(line, key, sizeof key);
  read_escaped(p, val, sizeof val);
  if (!key[0]) return 0;

  if (strcmp(key, "name") == 0) {
    if (val[0]) snprintf(s->name, sizeof s->name, "%.127s", val);
  } else if (strcmp(key, "volume") == 0) {
    char *end = NULL;
    float v = strtof(val, &end);
    if (end && *end == '\0' && isfinite(v) && v >= 0.0f && v <= 2.0f) s->volume = v;
  } else if (strcmp(key, "muted") == 0) {
    s->muted = atoi(val) ? 1 : 0;
  } else if (strcmp(key, "window_scale") == 0) {
    int sc = atoi(val);
    if (sc >= 0 && sc <= 16) s->window_scale = sc;
  } else if (strcmp(key, "integer_scale") == 0) {
    s->integer_scale = atoi(val) ? 1 : 0;
  } else if (strcmp(key, "display_scale") == 0) {
    int ok = 0;
    int parsed = parse_display_scale_str(val, &ok);
    if (ok) s->display_scale = parsed;
  } else if (strcmp(key, "theme") == 0) {
    if (strcmp(val, "system") == 0 || strcmp(val, "light") == 0 || strcmp(val, "dark") == 0) {
      snprintf(s->theme, sizeof s->theme, "%.15s", val);
    }
  } else if (strcmp(key, "menu_sounds") == 0) {
    s->menu_sounds = atoi(val) ? 1 : 0;
  } else if (strcmp(key, "motion") == 0) {
    if (strcmp(val, "full") == 0 || strcmp(val, "calm") == 0) {
      snprintf(s->motion, sizeof s->motion, "%.15s", val);
    }
  } else if (strcmp(key, "early_dreamports") == 0) {
    s->early_dreamports = atoi(val) ? 1 : 0;
  } else if (strcmp(key, "transition") == 0) {
    if (strcmp(val, "pixels") == 0 || strcmp(val, "power") == 0 || strcmp(val, "dive") == 0) {
      snprintf(s->transition, sizeof s->transition, "%.15s", val);
    }
  } else if (strcmp(key, "logo_pose") == 0) {
    if (strcmp(val, "leap") == 0 || strcmp(val, "jump") == 0 || strcmp(val, "sleep") == 0) {
      snprintf(s->logo_pose, sizeof s->logo_pose, "%.15s", val);
    }
  } else if (strcmp(key, "logo_colour") == 0) {
    if (strcmp(val, "deep") == 0 || strcmp(val, "soft") == 0 || strcmp(val, "lagoon") == 0) {
      snprintf(s->logo_colour, sizeof s->logo_colour, "%.15s", val);
    }
  } else if (strcmp(key, "touch_opacity") == 0) {
    s->touch_opacity = clamp_touch_opacity(atoi(val));
  } else if (strcmp(key, "sync_enabled") == 0) {
    s->sync_enabled = atoi(val) ? 1 : 0;
  } else if (strcmp(key, "server_url") == 0) {
    char norm[256];
    if (dp_profile_normalize_server_url(val, norm, sizeof norm)) {
      snprintf(s->server_url, sizeof s->server_url, "%s", norm);
    }
  } else if (strcmp(key, "releases_url") == 0) {
    char norm[256];
    if (dp_profile_normalize_releases_url(val, norm, sizeof norm)) {
      snprintf(s->releases_url, sizeof s->releases_url, "%s", norm);
    }
  } else if (strncmp(key, "extra.", 6) == 0) {
    const char *rest = key + 6;
    const char *dot = strchr(rest, '.');
    if (dot && dot > rest && dot[1]) {
      char gid[128];
      size_t glen = (size_t)(dot - rest);
      if (glen < sizeof gid) {
        memcpy(gid, rest, glen);
        gid[glen] = '\0';
        dp_profile_set_extra(s, gid, dot + 1, atoi(val) ? 1 : 0);
      }
    }
  } else {
    record_unknown(s, key, val);
  }
  return 1;
}

int dp_profile_parse_settings_text(dp_profile_settings *out, const char *text, size_t len) {
  if (!out || (!text && len > 0u)) return 0;
  defaults_of(out);
  if (len == 0u) return 1;
  if (memchr(text, '\0', len) != NULL) return 0;
  for (size_t i = 0u; i < len; i++) {
    unsigned char ch = (unsigned char)text[i];
    if (ch < 0x20u && ch != '\t' && ch != '\n' && ch != '\r') return 0;
  }

  out->display_scale = DP_DISPLAY_SCALE_LEGACY;
  size_t pos = 0u;
  while (pos < len) {
    const char *nl = (const char *)memchr(text + pos, '\n', len - pos);
    size_t line_len = nl ? (size_t)(nl - (text + pos)) : (len - pos);
    if (line_len >= 2048u) return 0;
    char line[2048];
    memcpy(line, text + pos, line_len);
    line[line_len] = '\0';
    if (!parse_settings_line(out, line)) return 0;
    pos = nl ? (pos + line_len + 1u) : len;
  }
  if (out->display_scale == DP_DISPLAY_SCALE_LEGACY) {
    out->display_scale = out->integer_scale ? DP_DISPLAY_SCALE_AUTO : DP_DISPLAY_SCALE_1X;
  }
  return 1;
}

/*
 * What only holds on this computer is kept beside the settings, not in them, so it stays out of a profile's export,
 * which carries settings.tsv: the player's sources in sources.tsv, as a folder's path names places here just as
 * copies.tsv does, and how the window stands in window.tsv.
 */
static int beside_settings(const dp_profile *profile, const char *name, char *out, size_t out_size) {
  static const char FROM[] = "settings.tsv";
  size_t len = strlen(profile->settings_path);
  size_t tail = sizeof FROM - 1u;
  if (len < tail || strcmp(profile->settings_path + len - tail, FROM) != 0) return 0;
  int n = snprintf(out, out_size, "%.*s%s", (int)(len - tail), profile->settings_path, name);
  return n > 0 && (size_t)n < out_size;
}

static void load_sources(dp_profile *profile) {
  dp_profile_settings *s = &profile->settings;
  s->source_count = 0u;
  char path[DP_PROFILE_PATH_MAX + 8u];
  if (!beside_settings(profile, "sources.tsv", path, sizeof path)) return;
  FILE *f = fopen(path, "r");
  if (!f) return;
  char line[DP_PROFILE_SOURCE_MAX + 64u];
  while (fgets(line, sizeof line, f)) {
    size_t len = strlen(line);
    while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) line[--len] = '\0';
    if (len == 0u || line[0] == '#' || strcmp(line, "dp-sources-v1") == 0) continue;
    char norm[DP_PROFILE_SOURCE_MAX];
    if (s->source_count < DP_PROFILE_MAX_SOURCES && dp_profile_normalize_source(line, norm, sizeof norm)) {
      snprintf(s->sources[s->source_count++], DP_PROFILE_SOURCE_MAX, "%s", norm);
    }
  }
  fclose(f);
}

static int save_sources(const dp_profile *profile) {
  const dp_profile_settings *s = &profile->settings;
  char path[DP_PROFILE_PATH_MAX + 8u];
  char tmp[DP_PROFILE_PATH_MAX + 16u];
  if (!beside_settings(profile, "sources.tsv", path, sizeof path)) return 0;
  if (s->source_count == 0u) {
    return remove(path) == 0 || errno == ENOENT;
  }
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *f = fopen(tmp, "wb");
  if (!f) return 0;
  fputs("dp-sources-v1\n", f);
  for (uint32_t i = 0; i < s->source_count && i < DP_PROFILE_MAX_SOURCES; i++) {
    if (s->sources[i][0]) fprintf(f, "%s\n", s->sources[i]);
  }
  int ok = on_disk(f);
  if (fclose(f) != 0) ok = 0;
  if (ok && !atomic_replace_file(tmp, path)) ok = 0;
  if (!ok) remove(tmp);
  return ok;
}

int dp_profile_load_settings(dp_profile *profile, char *err, size_t err_size) {
  if (!profile || !profile->settings_path[0]) return 0;
  defaults_of(&profile->settings);
  load_sources(profile);

  FILE *f = fopen(profile->settings_path, "r");
  if (!f) {
    if (errno == ENOENT) return 1;
    set_err(err, err_size, "Can't read profile settings.tsv.");
    return 0;
  }

  profile->settings.display_scale = DP_DISPLAY_SCALE_LEGACY;
  char line[2048];
  while (fgets(line, sizeof line, f)) {
    (void)parse_settings_line(&profile->settings, line);
  }
  if (profile->settings.display_scale == DP_DISPLAY_SCALE_LEGACY) {
    profile->settings.display_scale = profile->settings.integer_scale ? DP_DISPLAY_SCALE_AUTO : DP_DISPLAY_SCALE_1X;
  }

  fclose(f);
  return 1;
}

int dp_profile_save_settings(const dp_profile *profile, char *err, size_t err_size) {
  if (!profile || !profile->settings_path[0]) return 0;
  if (!dp_profile_ensure_dirs(profile->dir, err, err_size)) return 0;

  char tmp[DP_PROFILE_PATH_MAX + 8u];
  if (snprintf(tmp, sizeof tmp, "%s.tmp", profile->settings_path) >= (int)sizeof tmp) {
    set_err(err, err_size, "Profile settings path too long.");
    return 0;
  }

  FILE *f = fopen(tmp, "wb");
  if (!f) {
    set_err(err, err_size, "Can't write temporary settings file.");
    return 0;
  }

  const dp_profile_settings *s = &profile->settings;
  fputs("dp-settings-v1\n", f);
  fputs("name\t", f);
  write_escaped(f, s->name);
  fputc('\n', f);
  fprintf(f, "volume\t%.6f\n", (double)s->volume);
  fprintf(f, "muted\t%d\n", s->muted ? 1 : 0);
  fprintf(f, "window_scale\t%d\n", s->window_scale);
  fprintf(f, "integer_scale\t%d\n", s->integer_scale ? 1 : 0);
  fprintf(f, "display_scale\t%s\n", display_scale_str(s->display_scale));
  fputs("theme\t", f);
  write_escaped(f, s->theme[0] ? s->theme : "system");
  fputc('\n', f);
  fprintf(f, "menu_sounds\t%d\n", s->menu_sounds ? 1 : 0);
  fputs("motion\t", f);
  write_escaped(f, s->motion[0] ? s->motion : "full");
  fputc('\n', f);
  fprintf(f, "early_dreamports\t%d\n", s->early_dreamports ? 1 : 0);
  fputs("transition\t", f);
  write_escaped(f, s->transition[0] ? s->transition : "pixels");
  fputc('\n', f);
  fputs("logo_pose\t", f);
  write_escaped(f, s->logo_pose[0] ? s->logo_pose : "leap");
  fputc('\n', f);
  fputs("logo_colour\t", f);
  write_escaped(f, s->logo_colour[0] ? s->logo_colour : "deep");
  fputc('\n', f);
  fprintf(f, "touch_opacity\t%d\n", clamp_touch_opacity(s->touch_opacity ? s->touch_opacity : 60));
  fprintf(f, "sync_enabled\t%d\n", s->sync_enabled ? 1 : 0);
  fputs("server_url\t", f);
  write_escaped(f, s->server_url[0] ? s->server_url : DP_PROFILE_DEFAULT_SERVER);
  fputc('\n', f);
  fputs("releases_url\t", f);
  write_escaped(f, s->releases_url[0] ? s->releases_url : DP_PROFILE_DEFAULT_RELEASES);
  fputc('\n', f);

  for (uint32_t i = 0; i < s->extra_count; i++) {
    fputs("extra.", f);
    write_escaped(f, s->extras[i].game_id);
    fputc('.', f);
    write_escaped(f, s->extras[i].extra_id);
    fprintf(f, "\t%d\n", s->extras[i].enabled ? 1 : 0);
  }
  for (uint32_t i = 0; i < s->unknown_count; i++) {
    write_escaped(f, s->unknown[i].key);
    fputc('\t', f);
    write_escaped(f, s->unknown[i].value);
    fputc('\n', f);
  }

  int ok = on_disk(f);
  if (fclose(f) != 0) ok = 0;
  if (ok && !atomic_replace_file(tmp, profile->settings_path)) ok = 0;
  if (!ok) {
    remove(tmp);
    set_err(err, err_size, "Failed saving profile settings.");
    return 0;
  }
  return 1;
}

int dp_profile_save_sources(const dp_profile *profile, char *err, size_t err_size) {
  if (!profile || !profile->settings_path[0]) return 0;
  if (!dp_profile_ensure_dirs(profile->dir, err, err_size)) return 0;
  if (!save_sources(profile)) {
    set_err(err, err_size, "Failed saving the profile's sources.");
    return 0;
  }
  return 1;
}

/* Sides and places a screen can have, so a file spoiled by hand asks for nothing out of the ordinary. */
#define WINDOW_SIDE_MAX 32768
#define WINDOW_PLACE_MAX 262144

int dp_profile_load_window(const dp_profile *profile, dp_window_place *out) {
  if (out) memset(out, 0, sizeof *out);
  char path[DP_PROFILE_PATH_MAX + 8u];
  if (!profile || !out || !beside_settings(profile, "window.tsv", path, sizeof path)) return 0;
  FILE *f = fopen(path, "r");
  if (!f) return 0;
  char line[128];
  int known = 0;
  if (fgets(line, sizeof line, f) && strncmp(line, "dp-window-v1", 12u) == 0) {
    while (fgets(line, sizeof line, f)) {
      int a = 0, b = 0;
      if (sscanf(line, "size\t%d\t%d", &a, &b) == 2 && a > 0 && b > 0 && a <= WINDOW_SIDE_MAX && b <= WINDOW_SIDE_MAX) {
        out->width = a;
        out->height = b;
        known = 1;
      } else if (sscanf(line, "place\t%d\t%d", &a, &b) == 2 && a >= -WINDOW_PLACE_MAX && b >= -WINDOW_PLACE_MAX &&
                 a <= WINDOW_PLACE_MAX && b <= WINDOW_PLACE_MAX) {
        out->has_place = 1;
        out->x = a;
        out->y = b;
      } else if (strncmp(line, "maximized", 9u) == 0) {
        out->maximized = 1;
      } else if (strncmp(line, "full_screen", 11u) == 0) {
        out->fullscreen = 1;
      }
    }
  }
  fclose(f);
  if (!known) memset(out, 0, sizeof *out);
  return known;
}

int dp_profile_save_window(const dp_profile *profile, const dp_window_place *place) {
  char path[DP_PROFILE_PATH_MAX + 8u];
  char tmp[DP_PROFILE_PATH_MAX + 16u];
  if (!profile || !place || place->width <= 0 || place->height <= 0) return 0;
  if (!beside_settings(profile, "window.tsv", path, sizeof path)) return 0;
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *f = fopen(tmp, "wb");
  if (!f) return 0;
  fprintf(f, "dp-window-v1\nsize\t%d\t%d\n", place->width, place->height);
  if (place->has_place) fprintf(f, "place\t%d\t%d\n", place->x, place->y);
  if (place->maximized) fputs("maximized\n", f);
  if (place->fullscreen) fputs("full_screen\n", f);
  /* a game may be running, so it isn't waited for to be on the disk: a spoiled file only gives the first size again */
  int ok = !ferror(f);
  if (fclose(f) != 0) ok = 0;
  if (ok && !atomic_replace_file(tmp, path)) ok = 0;
  if (!ok) remove(tmp);
  return ok;
}

void dp_profile_apply_extras(const dp_profile *profile, dp_copies_state *copies) {
  if (!profile || !copies || !copies->info || !copies->info->extras) return;
  const char *gid = (copies->info->game_id && copies->info->game_id[0]) ? copies->info->game_id : "game";
  for (uint32_t i = 0; i < copies->extra_count; i++) {
    const dp_extra_desc *ex = &copies->info->extras[i];
    if (!ex->id || !ex->id[0]) continue;
    int saved_val = 0;
    if (dp_profile_get_extra(&profile->settings, gid, ex->id, &saved_val)) {
      if (saved_val && dp_copies_extra_available(copies, i)) {
        copies->extra_enabled[i] = 1u;
      } else if (!saved_val) {
        copies->extra_enabled[i] = 0u;
      }
    }
  }
}

void dp_profile_capture_extras(dp_profile *profile, const dp_copies_state *copies) {
  if (!profile || !copies || !copies->info || !copies->info->extras) return;
  const char *gid = (copies->info->game_id && copies->info->game_id[0]) ? copies->info->game_id : "game";
  for (uint32_t i = 0; i < copies->extra_count; i++) {
    const dp_extra_desc *ex = &copies->info->extras[i];
    if (!ex->id || !ex->id[0]) continue;
    if (!dp_copies_extra_available(copies, i)) continue;
    dp_profile_set_extra(&profile->settings, gid, ex->id, copies->extra_enabled[i] ? 1 : 0);
  }
}

/* --- External-Modification .sav.bak Guard --------------------------------------------------- */

static int stat_save_meta(const char *path, uint64_t *sz, int64_t *ms, int64_t *mns, int64_t *cs, int64_t *cns, uint64_t *dev, uint64_t *ino) {
#ifdef _WIN32
  HANDLE h = CreateFileA(
    path,
    FILE_READ_ATTRIBUTES,
    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
    NULL,
    OPEN_EXISTING,
    FILE_ATTRIBUTE_NORMAL,
    NULL
  );
  if (h == INVALID_HANDLE_VALUE) return 0;
  BY_HANDLE_FILE_INFORMATION info;
  BOOL ok = GetFileInformationByHandle(h, &info);
  CloseHandle(h);
  if (!ok || (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return 0;
  uint64_t m100 = ((uint64_t)info.ftLastWriteTime.dwHighDateTime << 32) | (uint64_t)info.ftLastWriteTime.dwLowDateTime;
  uint64_t c100 = ((uint64_t)info.ftCreationTime.dwHighDateTime << 32) | (uint64_t)info.ftCreationTime.dwLowDateTime;
  *sz = ((uint64_t)info.nFileSizeHigh << 32) | (uint64_t)info.nFileSizeLow;
  *ms = (int64_t)(m100 / 10000000ULL);
  *mns = (int64_t)((m100 % 10000000ULL) * 100ULL);
  *cs = (int64_t)(c100 / 10000000ULL);
  *cns = (int64_t)((c100 % 10000000ULL) * 100ULL);
  *dev = (uint64_t)info.dwVolumeSerialNumber;
  *ino = ((uint64_t)info.nFileIndexHigh << 32) | (uint64_t)info.nFileIndexLow;
  return 1;
#else
  struct stat st;
  if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return 0;
  *sz = st.st_size >= 0 ? (uint64_t)st.st_size : 0u;
#ifdef __APPLE__
  *ms = (int64_t)st.st_mtimespec.tv_sec;
  *mns = (int64_t)st.st_mtimespec.tv_nsec;
  *cs = (int64_t)st.st_ctimespec.tv_sec;
  *cns = (int64_t)st.st_ctimespec.tv_nsec;
#else
  *ms = (int64_t)st.st_mtim.tv_sec;
  *mns = (int64_t)st.st_mtim.tv_nsec;
  *cs = (int64_t)st.st_ctim.tv_sec;
  *cns = (int64_t)st.st_ctim.tv_nsec;
#endif
  *dev = (uint64_t)st.st_dev;
  *ino = (uint64_t)st.st_ino;
  return 1;
#endif
}

static int sha1_of_existing_file(const char *path, char out_hex[41]) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  dp_sha1_ctx ctx;
  dp_sha1_init(&ctx);
  uint8_t buf[16384];
  for (;;) {
    size_t got = fread(buf, 1, sizeof buf, f);
    if (got > 0) dp_sha1_update(&ctx, buf, got);
    if (got < sizeof buf) {
      int fail = ferror(f);
      fclose(f);
      if (fail) return 0;
      break;
    }
  }
  dp_sha1_final_hex(&ctx, out_hex);
  return 1;
}

static int atomic_copy_file(const char *src_path, const char *dst_path) {
  FILE *src = fopen(src_path, "rb");
  if (!src) return 0;
  char tmp[DP_PROFILE_PATH_MAX + 16u];
  if (snprintf(tmp, sizeof tmp, "%s.tmp", dst_path) >= (int)sizeof tmp) {
    fclose(src);
    return 0;
  }
  FILE *dst = fopen(tmp, "wb");
  if (!dst) {
    fclose(src);
    return 0;
  }
  uint8_t buf[16384];
  int ok = 1;
  for (;;) {
    size_t got = fread(buf, 1, sizeof buf, src);
    if (got > 0 && fwrite(buf, 1, got, dst) != got) {
      ok = 0;
      break;
    }
    if (got < sizeof buf) {
      if (ferror(src)) ok = 0;
      break;
    }
  }
  fclose(src);
  if (ok && !on_disk(dst)) ok = 0;
  if (fclose(dst) != 0) ok = 0;
  if (ok && !atomic_replace_file(tmp, dst_path)) ok = 0;
  if (!ok) {
    remove(tmp);
    return 0;
  }
  return 1;
}

void dp_save_guard_init(dp_save_guard *guard, const char *save_path) {
  if (!guard) return;
  memset(guard, 0, sizeof *guard);
  if (!save_path || !save_path[0]) return;
  if (snprintf(guard->path, sizeof guard->path, "%s", save_path) >= (int)sizeof guard->path) return;
  if (snprintf(guard->bak_path, sizeof guard->bak_path, "%s.bak", save_path) >= (int)sizeof guard->bak_path) return;
  guard->active = 1;

  if (stat_save_meta(guard->path, &guard->size_bytes, &guard->mtime_sec, &guard->mtime_nsec,
                     &guard->ctime_sec, &guard->ctime_nsec, &guard->dev, &guard->ino)) {
    if (sha1_of_existing_file(guard->path, guard->sha1)) {
      guard->have_snapshot = 1;
    }
  }
}

void dp_save_guard_on_write(const uint8_t *bytes, uint32_t size, void *userdata) {
  dp_save_guard *guard = (dp_save_guard *)userdata;
  if (!guard || !guard->active) return;

  dp_sha1_ctx ctx;
  dp_sha1_init(&ctx);
  if (bytes && size > 0u) dp_sha1_update(&ctx, bytes, size);
  dp_sha1_final_hex(&ctx, guard->sha1);
  guard->have_snapshot = 1;

  (void)stat_save_meta(guard->path, &guard->size_bytes, &guard->mtime_sec, &guard->mtime_nsec,
                       &guard->ctime_sec, &guard->ctime_nsec, &guard->dev, &guard->ino);
}

int dp_save_guard_check_external(dp_save_guard *guard, char *err, size_t err_size) {
  if (!guard || !guard->active) return 1;

  uint64_t sz = 0, dev = 0, ino = 0;
  int64_t ms = 0, mns = 0, cs = 0, cns = 0;
  if (!stat_save_meta(guard->path, &sz, &ms, &mns, &cs, &cns, &dev, &ino)) return 1;

  if (guard->have_snapshot &&
      sz == guard->size_bytes &&
      ms == guard->mtime_sec && mns == guard->mtime_nsec &&
      cs == guard->ctime_sec && cns == guard->ctime_nsec &&
      dev == guard->dev && ino == guard->ino) {
    return 1;
  }

  char cur_sha1[41];
  if (!sha1_of_existing_file(guard->path, cur_sha1)) {
    set_err(err, err_size, "Can't inspect save file.");
    return 0;
  }

  if (guard->have_snapshot && strcmp(cur_sha1, guard->sha1) == 0) {
    guard->size_bytes = sz;
    guard->mtime_sec = ms;
    guard->mtime_nsec = mns;
    guard->ctime_sec = cs;
    guard->ctime_nsec = cns;
    guard->dev = dev;
    guard->ino = ino;
    return 1;
  }

  if (!atomic_copy_file(guard->path, guard->bak_path)) {
    set_err(err, err_size, "Can't preserve displaced external save.");
    return 0;
  }
  snprintf(guard->sha1, sizeof guard->sha1, "%s", cur_sha1);
  guard->size_bytes = sz;
  guard->mtime_sec = ms;
  guard->mtime_nsec = mns;
  guard->ctime_sec = cs;
  guard->ctime_nsec = cns;
  guard->dev = dev;
  guard->ino = ino;
  guard->have_snapshot = 1;
  guard->backup_created++;
  return 1;
}

/* --- Origin-Bound App Authentication (auth.tsv, mode 0600) -------------------------------- */

static int valid_app_token_text(const char *tok) {
  if (!tok || strncmp(tok, "dpa_", 4) != 0) return 0;
  size_t len = strlen(tok);
  if (len < 16u || len >= 120u) return 0;
  for (size_t i = 4u; i < len; i++) {
    unsigned char ch = (unsigned char)tok[i];
    if (!isalnum(ch) && ch != '_' && ch != '-') return 0;
  }
  return 1;
}

int dp_profile_load_auth(const dp_profile *profile, dp_profile_auth *out, char *err, size_t err_size) {
  if (!profile || !out || !profile->auth_path[0]) return 0;
  memset(out, 0, sizeof *out);

  FILE *f = fopen(profile->auth_path, "r");
  if (!f) {
    if (errno == ENOENT) return 1;
    set_err(err, err_size, "Can't read profile auth.tsv.");
    return 0;
  }

  dp_profile_auth parsed;
  memset(&parsed, 0, sizeof parsed);
  char line[1024];
  while (fgets(line, sizeof line, f)) {
    size_t len = strlen(line);
    while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) line[--len] = '\0';
    if (len == 0u || line[0] == '#' || strcmp(line, "dp-auth-v1") == 0) continue;
    if (!strchr(line, '\t')) continue;

    char key[128];
    char val[512];
    const char *p = read_escaped(line, key, sizeof key);
    read_escaped(p, val, sizeof val);
    if (strcmp(key, "server_url") == 0) {
      char norm[256];
      if (dp_profile_normalize_server_url(val, norm, sizeof norm)) {
        snprintf(parsed.server_url, sizeof parsed.server_url, "%s", norm);
      }
    } else if (strcmp(key, "player_name") == 0) {
      if (val[0]) snprintf(parsed.player_name, sizeof parsed.player_name, "%.127s", val);
    } else if (strcmp(key, "token") == 0) {
      if (valid_app_token_text(val)) snprintf(parsed.token, sizeof parsed.token, "%.127s", val);
    } else if (strcmp(key, "expires_ms") == 0) {
      char *end = NULL;
      long long v = strtoll(val, &end, 10);
      if (end && *end == '\0' && v > 0) parsed.expires_ms = (int64_t)v;
    }
    memset(val, 0, sizeof val);
  }
  memset(line, 0, sizeof line);
  fclose(f);

  if (parsed.server_url[0] && parsed.player_name[0] && valid_app_token_text(parsed.token)) {
    *out = parsed;
  }
  memset(&parsed, 0, sizeof parsed);
  return 1;
}

int dp_profile_save_auth(const dp_profile *profile, const dp_profile_auth *auth, char *err, size_t err_size) {
  if (!profile || !auth || !profile->auth_path[0]) return 0;
  char norm[256];
  if (!dp_profile_normalize_server_url(auth->server_url, norm, sizeof norm) ||
      !auth->player_name[0] || !valid_app_token_text(auth->token)) {
    set_err(err, err_size, "Invalid auth credential fields.");
    return 0;
  }
  if (!dp_profile_ensure_dirs(profile->dir, err, err_size)) return 0;

  char tmp[DP_PROFILE_PATH_MAX + 8u];
  if (snprintf(tmp, sizeof tmp, "%s.tmp", profile->auth_path) >= (int)sizeof tmp) {
    set_err(err, err_size, "Profile auth path too long.");
    return 0;
  }

  FILE *f = NULL;
#ifdef _WIN32
  f = fopen(tmp, "wb");
#else
  int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd >= 0) {
    (void)chmod(tmp, 0600);
    f = fdopen(fd, "wb");
    if (!f) close(fd);
  }
#endif
  if (!f) {
    set_err(err, err_size, "Can't write temporary auth file.");
    return 0;
  }

  fputs("dp-auth-v1\n", f);
  fputs("server_url\t", f);
  write_escaped(f, norm);
  fputc('\n', f);
  fputs("player_name\t", f);
  write_escaped(f, auth->player_name);
  fputc('\n', f);
  fputs("token\t", f);
  write_escaped(f, auth->token);
  fputc('\n', f);
  fprintf(f, "expires_ms\t%lld\n", (long long)auth->expires_ms);

  int ok = on_disk(f);
  if (fclose(f) != 0) ok = 0;
  if (ok && !atomic_replace_file(tmp, profile->auth_path)) ok = 0;
#ifndef _WIN32
  if (ok) (void)chmod(profile->auth_path, 0600);
#endif
  if (!ok) {
    remove(tmp);
    set_err(err, err_size, "Failed saving profile auth.tsv.");
    return 0;
  }
  return 1;
}

int dp_profile_clear_auth(const dp_profile *profile, char *err, size_t err_size) {
  if (!profile || !profile->auth_path[0]) return 0;
  if (remove(profile->auth_path) == 0 || errno == ENOENT) return 1;
  set_err(err, err_size, "Failed removing profile auth.tsv.");
  return 0;
}
