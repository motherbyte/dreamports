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
#include <time.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <direct.h>
#include <io.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <dirent.h>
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

static int clamp_int(int v, int lo, int hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

int dp_profile_normalize_refresh_hz(int hz) {
  if (hz == 75) return 75;
  if (hz == 120) return 120;
  return 60;
}

int dp_profile_refresh_hz_index(int hz) {
  if (hz == 75) return 1;
  if (hz == 120) return 2;
  return 0;
}

int dp_profile_refresh_hz_from_index(int idx) {
  if (idx == 1) return 75;
  if (idx == 2) return 120;
  return 60;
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
  s->menu_sound_volume = 100;
  s->display_filter = 0;
  s->perf_hud = 0;
  s->stick_deadzone = 22;
  s->rumble_level = 2;
  s->pad_style_override = 0;
  s->touch_mode = 0;
  s->touch_haptics = 1;
  s->auto_check_updates = 1;
  s->game_speed_default = 100;
  s->refresh_hz = 60;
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
      !join_two(profile->auth_path, sizeof profile->auth_path, profile->dir, sep, "auth.tsv") ||
      !join_two(profile->history_path, sizeof profile->history_path, profile->dir, sep, "history.tsv")) {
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
  } else if (strcmp(key, "menu_sound_volume") == 0) {
    s->menu_sound_volume = clamp_int(atoi(val), 0, 100);
  } else if (strcmp(key, "display_filter") == 0) {
    if (strcmp(val, "sharp") == 0) s->display_filter = 0;
    else if (strcmp(val, "lcd") == 0) s->display_filter = 1;
    else if (strcmp(val, "crt") == 0) s->display_filter = 2;
    else s->display_filter = clamp_int(atoi(val), 0, 2);
  } else if (strcmp(key, "perf_hud") == 0) {
    if (strcmp(val, "off") == 0) s->perf_hud = 0;
    else if (strcmp(val, "fps") == 0) s->perf_hud = 1;
    else if (strcmp(val, "detailed") == 0) s->perf_hud = 2;
    else s->perf_hud = clamp_int(atoi(val), 0, 2);
  } else if (strcmp(key, "stick_deadzone") == 0) {
    s->stick_deadzone = clamp_int(atoi(val), 5, 40);
  } else if (strcmp(key, "rumble_level") == 0) {
    if (strcmp(val, "off") == 0) s->rumble_level = 0;
    else if (strcmp(val, "low") == 0) s->rumble_level = 1;
    else if (strcmp(val, "high") == 0) s->rumble_level = 2;
    else s->rumble_level = clamp_int(atoi(val), 0, 2);
  } else if (strcmp(key, "pad_style_override") == 0) {
    if (strcmp(val, "auto") == 0) s->pad_style_override = 0;
    else if (strcmp(val, "xbox") == 0) s->pad_style_override = 1;
    else if (strcmp(val, "playstation") == 0 || strcmp(val, "ps") == 0) s->pad_style_override = 2;
    else if (strcmp(val, "nintendo") == 0) s->pad_style_override = 3;
    else s->pad_style_override = clamp_int(atoi(val), 0, 3);
  } else if (strcmp(key, "touch_mode") == 0) {
    if (strcmp(val, "auto") == 0) s->touch_mode = 0;
    else if (strcmp(val, "on") == 0) s->touch_mode = 1;
    else if (strcmp(val, "off") == 0) s->touch_mode = 2;
    else s->touch_mode = clamp_int(atoi(val), 0, 2);
  } else if (strcmp(key, "touch_haptics") == 0) {
    if (strcmp(val, "off") == 0) s->touch_haptics = 0;
    else if (strcmp(val, "light") == 0) s->touch_haptics = 1;
    else if (strcmp(val, "strong") == 0) s->touch_haptics = 2;
    else s->touch_haptics = clamp_int(atoi(val), 0, 2);
  } else if (strcmp(key, "auto_check_updates") == 0) {
    s->auto_check_updates = atoi(val) ? 1 : 0;
  } else if (strcmp(key, "game_speed_default") == 0) {
    s->game_speed_default = clamp_int(atoi(val), 50, 300);
  } else if (strcmp(key, "refresh_hz") == 0) {
    s->refresh_hz = dp_profile_normalize_refresh_hz(atoi(val));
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
  fprintf(f, "menu_sound_volume\t%d\n", clamp_int(s->menu_sound_volume, 0, 100));
  fprintf(f, "display_filter\t%d\n", clamp_int(s->display_filter, 0, 2));
  fprintf(f, "perf_hud\t%d\n", clamp_int(s->perf_hud, 0, 2));
  fprintf(f, "stick_deadzone\t%d\n", clamp_int(s->stick_deadzone ? s->stick_deadzone : 22, 5, 40));
  fprintf(f, "rumble_level\t%d\n", clamp_int(s->rumble_level, 0, 2));
  fprintf(f, "pad_style_override\t%d\n", clamp_int(s->pad_style_override, 0, 3));
  fprintf(f, "touch_mode\t%d\n", clamp_int(s->touch_mode, 0, 2));
  fprintf(f, "touch_haptics\t%d\n", clamp_int(s->touch_haptics, 0, 2));
  fprintf(f, "auto_check_updates\t%d\n", s->auto_check_updates ? 1 : 0);
  fprintf(f, "game_speed_default\t%d\n", clamp_int(s->game_speed_default ? s->game_speed_default : 100, 50, 300));
  fprintf(f, "refresh_hz\t%d\n", dp_profile_normalize_refresh_hz(s->refresh_hz));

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
  dp_game_config gcfg;
  dp_game_config_init(&gcfg, gid);
  int have_gcfg = dp_profile_load_game_config(profile, gid, &gcfg, NULL, 0u);
  for (uint32_t i = 0; i < copies->extra_count; i++) {
    const dp_extra_desc *ex = &copies->info->extras[i];
    if (!ex->id || !ex->id[0]) continue;
    int saved_val = 0;
    if (dp_profile_resolve_game_extra(profile, have_gcfg ? &gcfg : NULL, gid, ex->id, &saved_val)) {
      if (saved_val && dp_copies_extra_available(copies, i)) {
        copies->extra_enabled[i] = 1u;
      } else if (!saved_val) {
        copies->extra_enabled[i] = 0u;
      }
    }
  }
  dp_game_config_free(&gcfg);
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

/* --- Common Leaf Sanitization, Time, Stat, and Atomic Helpers ----------------------------- */

static char host_sep(void) {
#ifdef _WIN32
  return '\\';
#else
  return '/';
#endif
}

static void sanitize_leaf_id(const char *raw, char *out, size_t out_size) {
  if (!out || out_size < 8u) return;
  size_t pos = 0u;
  if (raw && raw[0]) {
    for (const char *p = raw; *p && pos + 1u < out_size; p++) {
      unsigned char c = (unsigned char)*p;
      if (c == '.' && (p[1] == '.' || pos == 0u || out[pos - 1u] == '_')) out[pos++] = '_';
      else if (isalnum(c) || c == '-' || c == '_' || c == '.') out[pos++] = (char)c;
      else out[pos++] = '_';
    }
  }
  out[pos] = '\0';
  if (out[0] == '\0' || strcmp(out, ".") == 0 || strcmp(out, "..") == 0) {
    snprintf(out, out_size, "game");
  }
}

static int valid_history_game_id(const char *s) {
  if (!s || !s[0]) return 0;
  size_t len = strlen(s);
  if (len == 0u || len >= 128u) return 0;
  if (strcmp(s, ".") == 0 || strcmp(s, "..") == 0 || strstr(s, "..") != NULL) return 0;
  for (size_t i = 0u; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c <= 0x20u || c == 0x7Fu || c == '/' || c == '\\') return 0;
  }
  return 1;
}

static uint64_t now_utc_ms(void) {
#ifdef _WIN32
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  uint64_t v = ((uint64_t)ft.dwHighDateTime << 32) | (uint64_t)ft.dwLowDateTime;
  const uint64_t epoch_diff = 116444736000000000ULL;
  if (v < epoch_diff) return 0ULL;
  return (v - epoch_diff) / 10000ULL;
#else
  struct timespec ts;
  if (clock_gettime(CLOCK_REALTIME, &ts) != 0) return (uint64_t)time(NULL) * 1000ULL;
  if (ts.tv_sec < 0) return 0ULL;
  return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
#endif
}

static int path_is_symlink_p(const char *path) {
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

static int path_exists_any_p(const char *path) {
  if (!path || !path[0]) return 0;
#ifdef _WIN32
  return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
#else
  struct stat st;
  return lstat(path, &st) == 0;
#endif
}

static int stat_regular_unix(const char *path, uint64_t *out_bytes, int64_t *out_mtime_sec) {
  if (out_bytes) *out_bytes = 0u;
  if (out_mtime_sec) *out_mtime_sec = 0;
  if (!path || !path[0]) return 0;
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  if (attr == INVALID_FILE_ATTRIBUTES ||
      (attr & FILE_ATTRIBUTE_DIRECTORY) ||
      (attr & FILE_ATTRIBUTE_REPARSE_POINT)) {
    return 0;
  }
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
  uint64_t sec = m100 / 10000000ULL;
  const uint64_t epoch_sec = 11644473600ULL;
  if (out_bytes) *out_bytes = ((uint64_t)info.nFileSizeHigh << 32) | (uint64_t)info.nFileSizeLow;
  if (out_mtime_sec) *out_mtime_sec = sec >= epoch_sec ? (int64_t)(sec - epoch_sec) : 0;
  return 1;
#else
  struct stat st;
  if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode)) return 0;
  if (out_bytes) *out_bytes = st.st_size >= 0 ? (uint64_t)st.st_size : 0u;
#ifdef __APPLE__
  if (out_mtime_sec) *out_mtime_sec = (int64_t)st.st_mtimespec.tv_sec;
#else
  if (out_mtime_sec) *out_mtime_sec = (int64_t)st.st_mtim.tv_sec;
#endif
  return 1;
#endif
}

static unsigned s_prof_tmp_seq = 0u;

static int make_unique_tmp_path(const char *target_path, char *out, size_t out_sz) {
#ifdef _WIN32
  unsigned long pid = (unsigned long)GetCurrentProcessId();
#else
  unsigned long pid = (unsigned long)getpid();
#endif
  unsigned seq = ++s_prof_tmp_seq;
  int n = snprintf(out, out_sz, "%s.tmp.%lu.%u", target_path, pid, seq);
  return n > 0 && (size_t)n < out_sz;
}

static int write_bytes_atomic(
  const char *target_path,
  const uint8_t *data,
  size_t len,
  char *err,
  size_t err_size
) {
  if (!target_path || !target_path[0]) {
    set_err(err, err_size, "Missing destination file path.");
    return 0;
  }
  if (path_is_symlink_p(target_path)) {
    set_err(err, err_size, "Refusing to overwrite symlink.");
    return 0;
  }
  size_t tlen = strlen(target_path);
  char *tmp = (char *)malloc(tlen + 48u);
  if (!tmp) {
    set_err(err, err_size, "Out of memory preparing file write.");
    return 0;
  }
  if (!make_unique_tmp_path(target_path, tmp, tlen + 48u)) {
    free(tmp);
    set_err(err, err_size, "Destination path too long.");
    return 0;
  }
  FILE *f = fopen(tmp, "wb");
  if (!f) {
    free(tmp);
    set_err(err, err_size, "Can't create temporary file.");
    return 0;
  }
  int ok = 1;
  size_t off = 0u;
  while (off < len) {
    size_t chunk = len - off;
    if (chunk > 65536u) chunk = 65536u;
    if (fwrite(data + off, 1u, chunk, f) != chunk) {
      ok = 0;
      break;
    }
    off += chunk;
  }
  if (ok && !on_disk(f)) ok = 0;
  if (fclose(f) != 0) ok = 0;
  if (ok && !atomic_replace_file(tmp, target_path)) ok = 0;
  if (!ok) {
    remove(tmp);
    free(tmp);
    set_err(err, err_size, "Failed saving file atomically.");
    return 0;
  }
  free(tmp);
  return 1;
}

static int ensure_profile_subdir(const dp_profile *profile, const char *sub1, const char *sub2,
                                 char *out_dir, size_t out_dir_sz, char *err, size_t err_size) {
  if (!profile || !profile->dir[0]) {
    set_err(err, err_size, "Missing profile folder.");
    return 0;
  }
  if (!dp_profile_ensure_dirs(profile->dir, err, err_size)) return 0;
  char sep = host_sep();
  char *d1 = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!d1) {
    set_err(err, err_size, "Out of memory creating profile subfolder.");
    return 0;
  }
  if (!join_two(d1, DP_PROFILE_PATH_MAX, profile->dir, sep, sub1) || !mkdir_one_mode(d1, 1)) {
    free(d1);
    set_err(err, err_size, "Can't create profile subfolder.");
    return 0;
  }
  if (sub2 && sub2[0]) {
    if (!join_two(out_dir, out_dir_sz, d1, sep, sub2) || !mkdir_one_mode(out_dir, 1)) {
      free(d1);
      set_err(err, err_size, "Can't create game profile subfolder.");
      return 0;
    }
  } else {
    if (snprintf(out_dir, out_dir_sz, "%s", d1) >= (int)out_dir_sz) {
      free(d1);
      set_err(err, err_size, "Profile subfolder path too long.");
      return 0;
    }
  }
  free(d1);
  return 1;
}

/* --- Standalone Pure-C11 Stored-Deflate PNG Writer (zero link dep on media.c) ------------- */

static uint32_t prof_crc32_update(uint32_t crc, const uint8_t *buf, size_t len) {
  static const uint32_t TBL[16] = {
    0x00000000u, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu,
    0x76dc4190u, 0x6b6b51f4u, 0x4db26158u, 0x5005713cu,
    0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu,
    0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu
  };
  uint32_t c = crc ^ 0xFFFFFFFFu;
  for (size_t i = 0u; i < len; i++) {
    c ^= buf[i];
    c = (c >> 4) ^ TBL[c & 0x0Fu];
    c = (c >> 4) ^ TBL[c & 0x0Fu];
  }
  return c ^ 0xFFFFFFFFu;
}

static void prof_wr32be(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)((v >> 24) & 0xFFu);
  p[1] = (uint8_t)((v >> 16) & 0xFFu);
  p[2] = (uint8_t)((v >> 8) & 0xFFu);
  p[3] = (uint8_t)(v & 0xFFu);
}

static int prof_png_flush_block(FILE *f, const uint8_t *blk, size_t len, int is_final, uint32_t *io_crc) {
  uint8_t hdr[5];
  uint16_t l16 = (uint16_t)len;
  uint16_t nl16 = (uint16_t)(~l16);
  hdr[0] = is_final ? 0x01u : 0x00u;
  hdr[1] = (uint8_t)(l16 & 0xFFu);
  hdr[2] = (uint8_t)((l16 >> 8) & 0xFFu);
  hdr[3] = (uint8_t)(nl16 & 0xFFu);
  hdr[4] = (uint8_t)((nl16 >> 8) & 0xFFu);
  if (fwrite(hdr, 1u, sizeof hdr, f) != sizeof hdr) return 0;
  if (len > 0u && fwrite(blk, 1u, len, f) != len) return 0;
  *io_crc = prof_crc32_update(*io_crc, hdr, sizeof hdr);
  if (len > 0u) *io_crc = prof_crc32_update(*io_crc, blk, len);
  return 1;
}

static int profile_write_png_atomic(
  const char *path,
  const uint32_t *rgba,
  int width,
  int height,
  int stride_px,
  char *err,
  size_t err_size
) {
  if (!path || !path[0] || !rgba || width <= 0 || height <= 0 || width > 4096 || height > 4096) {
    set_err(err, err_size, "Invalid PNG image arguments.");
    return 0;
  }
  if (stride_px <= 0) stride_px = width;
  if (stride_px < width) {
    set_err(err, err_size, "Invalid PNG row stride.");
    return 0;
  }
  uint64_t row_bytes = 1ULL + (uint64_t)width * 4ULL;
  uint64_t raw_len = row_bytes * (uint64_t)height;
  uint64_t num_blocks = (raw_len + 65534ULL) / 65535ULL;
  uint64_t idat_len = 2ULL + num_blocks * 5ULL + raw_len + 4ULL;
  if (idat_len > 0x7FFFFFFFULL) {
    set_err(err, err_size, "PNG image is too large.");
    return 0;
  }

  size_t plen = strlen(path);
  char *tmp = (char *)malloc(plen + 48u);
  uint8_t *blk = (uint8_t *)malloc(65535u);
  if (!tmp || !blk) {
    free(blk);
    free(tmp);
    set_err(err, err_size, "Out of memory writing PNG.");
    return 0;
  }
  if (!make_unique_tmp_path(path, tmp, plen + 48u)) {
    free(blk);
    free(tmp);
    set_err(err, err_size, "PNG destination path too long.");
    return 0;
  }
  FILE *f = fopen(tmp, "wb");
  if (!f) {
    free(blk);
    free(tmp);
    set_err(err, err_size, "Can't create temporary PNG file.");
    return 0;
  }

  static const uint8_t SIG[8] = { 0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au };
  uint8_t ihdr[25];
  prof_wr32be(ihdr, 13u);
  memcpy(ihdr + 4, "IHDR", 4u);
  prof_wr32be(ihdr + 8, (uint32_t)width);
  prof_wr32be(ihdr + 12, (uint32_t)height);
  ihdr[16] = 8u;
  ihdr[17] = 6u;
  ihdr[18] = 0u;
  ihdr[19] = 0u;
  ihdr[20] = 0u;
  prof_wr32be(ihdr + 21, prof_crc32_update(0u, ihdr + 4, 17u));

  uint8_t idat_hdr[10];
  prof_wr32be(idat_hdr, (uint32_t)idat_len);
  memcpy(idat_hdr + 4, "IDAT", 4u);
  idat_hdr[8] = 0x78u;
  idat_hdr[9] = 0x01u;

  int ok = fwrite(SIG, 1u, sizeof SIG, f) == sizeof SIG &&
           fwrite(ihdr, 1u, sizeof ihdr, f) == sizeof ihdr &&
           fwrite(idat_hdr, 1u, sizeof idat_hdr, f) == sizeof idat_hdr;
  uint32_t idat_crc = prof_crc32_update(0u, idat_hdr + 4, 6u);
  uint32_t s1 = 1u, s2 = 0u;
  uint64_t remaining = raw_len;
  size_t blk_fill = 0u;

  for (int y = 0; ok && y < height; y++) {
    const uint32_t *row = rgba + (size_t)y * (size_t)stride_px;
    blk[blk_fill++] = 0u;
    s2 += s1;
    if (s2 >= 65521u) s2 -= 65521u;
    remaining--;
    if (blk_fill == 65535u || remaining == 0ULL) {
      if (!prof_png_flush_block(f, blk, blk_fill, remaining == 0ULL, &idat_crc)) { ok = 0; break; }
      blk_fill = 0u;
    }
    for (int x = 0; x < width; x++) {
      uint32_t px = row[x];
      uint8_t ch[4] = {
        (uint8_t)(px & 0xFFu),
        (uint8_t)((px >> 8) & 0xFFu),
        (uint8_t)((px >> 16) & 0xFFu),
        (uint8_t)((px >> 24) & 0xFFu)
      };
      for (int c = 0; c < 4; c++) {
        blk[blk_fill++] = ch[c];
        s1 += ch[c];
        if (s1 >= 65521u) s1 -= 65521u;
        s2 += s1;
        if (s2 >= 65521u) s2 -= 65521u;
        remaining--;
        if (blk_fill == 65535u || remaining == 0ULL) {
          if (!prof_png_flush_block(f, blk, blk_fill, remaining == 0ULL, &idat_crc)) { ok = 0; break; }
          blk_fill = 0u;
        }
      }
      if (!ok) break;
    }
  }

  if (ok) {
    uint8_t trailer[20];
    prof_wr32be(trailer, (s2 << 16) | s1);
    idat_crc = prof_crc32_update(idat_crc, trailer, 4u);
    prof_wr32be(trailer + 4, idat_crc);
    static const uint8_t IEND[12] = {
      0x00u, 0x00u, 0x00u, 0x00u, 0x49u, 0x45u, 0x4Eu, 0x44u, 0xAEu, 0x42u, 0x60u, 0x82u
    };
    memcpy(trailer + 8, IEND, sizeof IEND);
    if (fwrite(trailer, 1u, sizeof trailer, f) != sizeof trailer) ok = 0;
  }
  free(blk);
  if (ok && !on_disk(f)) ok = 0;
  if (fclose(f) != 0) ok = 0;
  if (ok && !atomic_replace_file(tmp, path)) ok = 0;
  if (!ok) {
    remove(tmp);
    free(tmp);
    set_err(err, err_size, "Failed writing PNG file.");
    return 0;
  }
  free(tmp);
  return 1;
}

/* --- Play History & Favorites (<profile>/history.tsv) ------------------------------------- */

void dp_history_store_init(dp_history_store *store) {
  if (!store) return;
  memset(store, 0, sizeof *store);
}

void dp_history_store_free(dp_history_store *store) {
  if (!store) return;
  free(store->entries);
  memset(store, 0, sizeof *store);
}

static dp_history_entry *history_find_mut(dp_history_store *store, const char *game_id) {
  if (!store || !game_id || !game_id[0]) return NULL;
  for (uint32_t i = 0u; i < store->count; i++) {
    if (strcmp(store->entries[i].game_id, game_id) == 0) return &store->entries[i];
  }
  return NULL;
}

static dp_history_entry *history_upsert(dp_history_store *store, const char *game_id) {
  if (!store || !valid_history_game_id(game_id)) return NULL;
  dp_history_entry *existing = history_find_mut(store, game_id);
  if (existing) return existing;
  if (store->count == store->capacity) {
    uint32_t ncap = store->capacity ? store->capacity * 2u : 16u;
    dp_history_entry *grown = (dp_history_entry *)realloc(store->entries, (size_t)ncap * sizeof *grown);
    if (!grown) return NULL;
    store->entries = grown;
    store->capacity = ncap;
  }
  dp_history_entry *e = &store->entries[store->count++];
  memset(e, 0, sizeof *e);
  snprintf(e->game_id, sizeof e->game_id, "%s", game_id);
  return e;
}

const dp_history_entry *dp_profile_get_history(const dp_history_store *store, const char *game_id) {
  if (!store || !game_id || !game_id[0]) return NULL;
  for (uint32_t i = 0u; i < store->count; i++) {
    if (strcmp(store->entries[i].game_id, game_id) == 0) return &store->entries[i];
  }
  return NULL;
}

static int parse_u64_strict(const char *s, uint64_t *out) {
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

static int parse_history_line(dp_history_store *out, char *line) {
  size_t len = strlen(line);
  while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) line[--len] = '\0';
  if (len == 0u || line[0] == '#' || strcmp(line, "dp-history-v1") == 0) return 1;

  char *t1 = strchr(line, '\t');
  if (!t1) return 0;
  *t1 = '\0';
  char *t2 = strchr(t1 + 1, '\t');
  if (!t2) return 0;
  *t2 = '\0';
  char *t3 = strchr(t2 + 1, '\t');
  if (!t3) return 0;
  *t3 = '\0';
  char *t4 = strchr(t3 + 1, '\t');
  if (!t4) return 0;
  *t4 = '\0';
  if (strchr(t4 + 1, '\t') != NULL) return 0;

  if (!valid_history_game_id(line)) return 0;
  uint64_t lp = 0u, pt = 0u, ln = 0u, fv = 0u;
  if (!parse_u64_strict(t1 + 1, &lp) ||
      !parse_u64_strict(t2 + 1, &pt) ||
      !parse_u64_strict(t3 + 1, &ln) ||
      !parse_u64_strict(t4 + 1, &fv) ||
      ln > UINT32_MAX || fv > 1u) {
    return 0;
  }
  dp_history_entry *e = history_upsert(out, line);
  if (!e) return 0;
  e->last_played_ms = lp;
  e->play_time_sec = pt;
  e->launches = (uint32_t)ln;
  e->favorite = fv ? 1 : 0;
  return 1;
}

int dp_profile_parse_history_text(dp_history_store *out, const char *text, size_t len) {
  if (!out || (!text && len > 0u)) return 0;
  out->count = 0u;
  if (len == 0u) return 1;
  if (memchr(text, '\0', len) != NULL) return 0;
  for (size_t i = 0u; i < len; i++) {
    unsigned char ch = (unsigned char)text[i];
    if (ch < 0x20u && ch != '\t' && ch != '\n' && ch != '\r') return 0;
  }
  size_t pos = 0u;
  while (pos < len) {
    const char *nl = (const char *)memchr(text + pos, '\n', len - pos);
    size_t llen = nl ? (size_t)(nl - (text + pos)) : (len - pos);
    if (llen >= 1024u) return 0;
    char line[1024];
    memcpy(line, text + pos, llen);
    line[llen] = '\0';
    if (!parse_history_line(out, line)) return 0;
    pos = nl ? (pos + llen + 1u) : len;
  }
  return 1;
}

static int resolve_history_path(const dp_profile *profile, char *out, size_t out_sz) {
  if (!profile) return 0;
  if (profile->history_path[0]) {
    int n = snprintf(out, out_sz, "%s", profile->history_path);
    return n > 0 && (size_t)n < out_sz;
  }
  if (!profile->dir[0]) return 0;
  return join_two(out, out_sz, profile->dir, host_sep(), "history.tsv");
}

int dp_profile_load_history(const dp_profile *profile, dp_history_store *out, char *err, size_t err_size) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!profile || !out) return 0;
  out->count = 0u;

  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!path) {
    set_err(err, err_size, "Out of memory reading history.");
    return 0;
  }
  if (!resolve_history_path(profile, path, DP_PROFILE_PATH_MAX)) {
    free(path);
    set_err(err, err_size, "Missing profile history path.");
    return 0;
  }
  FILE *f = fopen(path, "r");
  free(path);
  if (!f) {
    if (errno == ENOENT) return 1;
    set_err(err, err_size, "Can't read profile history.tsv.");
    return 0;
  }
  char line[1024];
  while (fgets(line, sizeof line, f)) {
    (void)parse_history_line(out, line);
  }
  fclose(f);
  return 1;
}

static int cmp_history_ptr(const void *a, const void *b) {
  const dp_history_entry *ea = *(const dp_history_entry *const *)a;
  const dp_history_entry *eb = *(const dp_history_entry *const *)b;
  return strcmp(ea->game_id, eb->game_id);
}

int dp_profile_save_history(const dp_profile *profile, const dp_history_store *store, char *err, size_t err_size) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!profile || !store) return 0;
  if (!dp_profile_ensure_dirs(profile->dir, err, err_size)) return 0;

  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *tmp = (char *)malloc(DP_PROFILE_PATH_MAX + 48u);
  if (!path || !tmp) {
    free(tmp);
    free(path);
    set_err(err, err_size, "Out of memory saving history.");
    return 0;
  }
  if (!resolve_history_path(profile, path, DP_PROFILE_PATH_MAX) ||
      !make_unique_tmp_path(path, tmp, DP_PROFILE_PATH_MAX + 48u)) {
    free(tmp);
    free(path);
    set_err(err, err_size, "History path too long.");
    return 0;
  }

  const dp_history_entry **order = NULL;
  if (store->count > 0u) {
    order = (const dp_history_entry **)malloc((size_t)store->count * sizeof *order);
    if (!order) {
      free(tmp);
      free(path);
      set_err(err, err_size, "Out of memory sorting history.");
      return 0;
    }
    for (uint32_t i = 0u; i < store->count; i++) order[i] = &store->entries[i];
    if (store->count > 1u) qsort(order, store->count, sizeof *order, cmp_history_ptr);
  }

  FILE *f = fopen(tmp, "wb");
  if (!f) {
    free(order);
    free(tmp);
    free(path);
    set_err(err, err_size, "Can't write temporary history file.");
    return 0;
  }
  fputs("dp-history-v1\n", f);
  for (uint32_t i = 0u; i < store->count; i++) {
    const dp_history_entry *e = order[i];
    if (!valid_history_game_id(e->game_id)) continue;
    fprintf(f, "%s\t%llu\t%llu\t%u\t%d\n",
            e->game_id,
            (unsigned long long)e->last_played_ms,
            (unsigned long long)e->play_time_sec,
            (unsigned)e->launches,
            e->favorite ? 1 : 0);
  }
  free(order);

  int ok = !ferror(f) && on_disk(f);
  if (fclose(f) != 0) ok = 0;
  if (ok && !atomic_replace_file(tmp, path)) ok = 0;
  if (!ok) {
    remove(tmp);
    free(tmp);
    free(path);
    set_err(err, err_size, "Failed saving profile history.tsv.");
    return 0;
  }
  free(tmp);
  free(path);
  return 1;
}

int dp_history_store_merge(dp_history_store *dst, const dp_history_store *src) {
  if (!dst || !src) return 0;
  for (uint32_t i = 0u; i < src->count; i++) {
    const dp_history_entry *se = &src->entries[i];
    if (!valid_history_game_id(se->game_id)) continue;
    dp_history_entry *de = history_upsert(dst, se->game_id);
    if (!de) return 0;
    if (se->last_played_ms > de->last_played_ms) de->last_played_ms = se->last_played_ms;
    if (se->play_time_sec > de->play_time_sec) de->play_time_sec = se->play_time_sec;
    if (se->launches > de->launches) de->launches = se->launches;
    if (se->favorite) de->favorite = 1;
  }
  return 1;
}

int dp_profile_record_play(const dp_profile *profile, const char *game_id, uint64_t elapsed_sec, uint64_t now_ms) {
  if (!profile || !valid_history_game_id(game_id)) return 0;
  dp_history_store st;
  dp_history_store_init(&st);
  char err[128];
  if (!dp_profile_load_history(profile, &st, err, sizeof err)) {
    dp_history_store_free(&st);
    return 0;
  }
  dp_history_entry *e = history_upsert(&st, game_id);
  if (!e) {
    dp_history_store_free(&st);
    return 0;
  }
  if (UINT64_MAX - e->play_time_sec < elapsed_sec) e->play_time_sec = UINT64_MAX;
  else e->play_time_sec += elapsed_sec;
  if (e->launches < UINT32_MAX) e->launches++;
  uint64_t ts = now_ms ? now_ms : now_utc_ms();
  if (ts > e->last_played_ms) e->last_played_ms = ts;
  int ok = dp_profile_save_history(profile, &st, err, sizeof err);
  dp_history_store_free(&st);
  return ok;
}

int dp_profile_set_favorite(const dp_profile *profile, const char *game_id, int fav) {
  if (!profile || !valid_history_game_id(game_id)) return 0;
  dp_history_store st;
  dp_history_store_init(&st);
  char err[128];
  if (!dp_profile_load_history(profile, &st, err, sizeof err)) {
    dp_history_store_free(&st);
    return 0;
  }
  dp_history_entry *e = history_upsert(&st, game_id);
  if (!e) {
    dp_history_store_free(&st);
    return 0;
  }
  e->favorite = fav ? 1 : 0;
  int ok = dp_profile_save_history(profile, &st, err, sizeof err);
  dp_history_store_free(&st);
  return ok;
}

/* --- Per-Game Configuration (<profile>/games/<game_id>.tsv) ------------------------------- */

void dp_game_config_init(dp_game_config *cfg, const char *game_id) {
  if (!cfg) return;
  memset(cfg, 0, sizeof *cfg);
  if (game_id && game_id[0]) snprintf(cfg->game_id, sizeof cfg->game_id, "%s", game_id);
  cfg->display_scale = DP_GAME_CFG_INHERIT;
  cfg->display_filter = DP_GAME_CFG_INHERIT;
  cfg->volume = DP_GAME_CFG_INHERIT;
  cfg->touch_opacity = DP_GAME_CFG_INHERIT;
  cfg->touch_mode = DP_GAME_CFG_INHERIT;
  cfg->refresh_hz = DP_GAME_CFG_INHERIT;
}

void dp_game_config_free(dp_game_config *cfg) {
  if (!cfg) return;
  free(cfg->extras);
  cfg->extras = NULL;
  cfg->extra_count = 0u;
  cfg->extra_capacity = 0u;
}

int dp_profile_game_config_path(const dp_profile *profile, const char *game_id, char *out, size_t out_size) {
  if (!profile || !profile->dir[0] || !game_id || !game_id[0] || !out || out_size < 16u) return 0;
  char clean[128];
  sanitize_leaf_id(game_id, clean, sizeof clean);
  char fname[136];
  snprintf(fname, sizeof fname, "%s.tsv", clean);
  char sep = host_sep();
  char *gdir = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!gdir) return 0;
  int ok = join_two(gdir, DP_PROFILE_PATH_MAX, profile->dir, sep, "games") &&
           join_two(out, out_size, gdir, sep, fname);
  free(gdir);
  return ok;
}

int dp_game_config_get_extra(const dp_game_config *cfg, const char *extra_id, int *out_enabled) {
  if (!cfg || !extra_id || !extra_id[0]) return 0;
  for (uint32_t i = 0u; i < cfg->extra_count; i++) {
    if (strcmp(cfg->extras[i].extra_id, extra_id) == 0) {
      if (out_enabled) *out_enabled = cfg->extras[i].enabled ? 1 : 0;
      return 1;
    }
  }
  return 0;
}

int dp_game_config_set_extra(dp_game_config *cfg, const char *extra_id, int enabled) {
  if (!cfg || !extra_id || !extra_id[0]) return 0;
  for (uint32_t i = 0u; i < cfg->extra_count; i++) {
    if (strcmp(cfg->extras[i].extra_id, extra_id) == 0) {
      cfg->extras[i].enabled = enabled ? 1 : 0;
      return 1;
    }
  }
  if (cfg->extra_count == cfg->extra_capacity) {
    uint32_t ncap = cfg->extra_capacity ? cfg->extra_capacity * 2u : 16u;
    dp_game_extra_pref *grown = (dp_game_extra_pref *)realloc(cfg->extras, (size_t)ncap * sizeof *grown);
    if (!grown) return 0;
    cfg->extras = grown;
    cfg->extra_capacity = ncap;
  }
  dp_game_extra_pref *dst = &cfg->extras[cfg->extra_count++];
  memset(dst, 0, sizeof *dst);
  snprintf(dst->extra_id, sizeof dst->extra_id, "%s", extra_id);
  dst->enabled = enabled ? 1 : 0;
  return 1;
}

int dp_profile_game_config_is_default(const dp_game_config *cfg) {
  if (!cfg) return 1;
  return cfg->display_scale == DP_GAME_CFG_INHERIT &&
         cfg->display_filter == DP_GAME_CFG_INHERIT &&
         cfg->volume == DP_GAME_CFG_INHERIT &&
         cfg->touch_opacity == DP_GAME_CFG_INHERIT &&
         cfg->touch_mode == DP_GAME_CFG_INHERIT &&
         cfg->refresh_hz == DP_GAME_CFG_INHERIT &&
         cfg->extra_count == 0u;
}

static int is_inherit_token(const char *val) {
  return !val || !val[0] || strcmp(val, "inherit") == 0 || strcmp(val, "-1") == 0;
}

int dp_profile_load_game_config(
  const dp_profile *profile,
  const char *game_id,
  dp_game_config *out,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!profile || !game_id || !game_id[0] || !out) return 0;
  dp_game_config_free(out);
  dp_game_config_init(out, game_id);

  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!path) {
    set_err(err, err_size, "Out of memory loading per-game config.");
    return 0;
  }
  if (!dp_profile_game_config_path(profile, game_id, path, DP_PROFILE_PATH_MAX)) {
    free(path);
    set_err(err, err_size, "Per-game config path too long.");
    return 0;
  }
  FILE *f = fopen(path, "r");
  free(path);
  if (!f) {
    if (errno == ENOENT) return 1;
    set_err(err, err_size, "Can't read per-game config file.");
    return 0;
  }
  char line[1024];
  while (fgets(line, sizeof line, f)) {
    size_t len = strlen(line);
    while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) line[--len] = '\0';
    if (len == 0u || line[0] == '#' || strcmp(line, "dp-game-config-v1") == 0) continue;
    if (!strchr(line, '\t')) continue;

    char key[256];
    char val[512];
    const char *p = read_escaped(line, key, sizeof key);
    read_escaped(p, val, sizeof val);
    if (!key[0]) continue;

    if (strcmp(key, "display_scale") == 0) {
      if (is_inherit_token(val)) {
        out->display_scale = DP_GAME_CFG_INHERIT;
      } else {
        int ok = 0;
        int sc = parse_display_scale_str(val, &ok);
        if (ok) out->display_scale = sc;
      }
    } else if (strcmp(key, "display_filter") == 0) {
      if (is_inherit_token(val)) out->display_filter = DP_GAME_CFG_INHERIT;
      else if (strcmp(val, "sharp") == 0) out->display_filter = 0;
      else if (strcmp(val, "lcd") == 0) out->display_filter = 1;
      else if (strcmp(val, "crt") == 0) out->display_filter = 2;
      else out->display_filter = clamp_int(atoi(val), 0, 2);
    } else if (strcmp(key, "volume") == 0) {
      if (is_inherit_token(val)) out->volume = DP_GAME_CFG_INHERIT;
      else out->volume = clamp_int(atoi(val), 0, 100);
    } else if (strcmp(key, "touch_opacity") == 0) {
      if (is_inherit_token(val)) out->touch_opacity = DP_GAME_CFG_INHERIT;
      else out->touch_opacity = clamp_touch_opacity(atoi(val));
    } else if (strcmp(key, "touch_mode") == 0) {
      if (is_inherit_token(val)) out->touch_mode = DP_GAME_CFG_INHERIT;
      else if (strcmp(val, "auto") == 0) out->touch_mode = 0;
      else if (strcmp(val, "on") == 0) out->touch_mode = 1;
      else if (strcmp(val, "off") == 0) out->touch_mode = 2;
      else out->touch_mode = clamp_int(atoi(val), 0, 2);
    } else if (strcmp(key, "refresh_hz") == 0) {
      if (is_inherit_token(val)) out->refresh_hz = DP_GAME_CFG_INHERIT;
      else out->refresh_hz = dp_profile_normalize_refresh_hz(atoi(val));
    } else if (strncmp(key, "extra.", 6) == 0 && key[6]) {
      (void)dp_game_config_set_extra(out, key + 6, atoi(val) ? 1 : 0);
    }
  }
  fclose(f);
  return 1;
}

int dp_profile_save_game_config(
  const dp_profile *profile,
  const dp_game_config *cfg,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!profile || !cfg || !cfg->game_id[0]) {
    set_err(err, err_size, "Missing profile or game config.");
    return 0;
  }
  char *gdir = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *tmp = (char *)malloc(DP_PROFILE_PATH_MAX + 48u);
  if (!gdir || !path || !tmp) {
    free(tmp); free(path); free(gdir);
    set_err(err, err_size, "Out of memory saving per-game config.");
    return 0;
  }
  if (!ensure_profile_subdir(profile, "games", NULL, gdir, DP_PROFILE_PATH_MAX, err, err_size) ||
      !dp_profile_game_config_path(profile, cfg->game_id, path, DP_PROFILE_PATH_MAX) ||
      !make_unique_tmp_path(path, tmp, DP_PROFILE_PATH_MAX + 48u)) {
    free(tmp); free(path); free(gdir);
    if (err && !err[0]) set_err(err, err_size, "Per-game config path too long.");
    return 0;
  }
  free(gdir);

  FILE *f = fopen(tmp, "wb");
  if (!f) {
    free(tmp); free(path);
    set_err(err, err_size, "Can't write temporary per-game config.");
    return 0;
  }
  fputs("dp-game-config-v1\n", f);
  if (cfg->display_scale == DP_GAME_CFG_INHERIT) fputs("display_scale\tinherit\n", f);
  else fprintf(f, "display_scale\t%s\n", display_scale_str(cfg->display_scale));

  if (cfg->display_filter == DP_GAME_CFG_INHERIT) fputs("display_filter\tinherit\n", f);
  else fprintf(f, "display_filter\t%d\n", clamp_int(cfg->display_filter, 0, 2));

  if (cfg->volume == DP_GAME_CFG_INHERIT) fputs("volume\tinherit\n", f);
  else fprintf(f, "volume\t%d\n", clamp_int(cfg->volume, 0, 100));

  if (cfg->touch_opacity == DP_GAME_CFG_INHERIT) fputs("touch_opacity\tinherit\n", f);
  else fprintf(f, "touch_opacity\t%d\n", clamp_touch_opacity(cfg->touch_opacity));

  if (cfg->touch_mode == DP_GAME_CFG_INHERIT) fputs("touch_mode\tinherit\n", f);
  else fprintf(f, "touch_mode\t%d\n", clamp_int(cfg->touch_mode, 0, 2));

  if (cfg->refresh_hz == DP_GAME_CFG_INHERIT) fputs("refresh_hz\tinherit\n", f);
  else fprintf(f, "refresh_hz\t%d\n", dp_profile_normalize_refresh_hz(cfg->refresh_hz));

  for (uint32_t i = 0u; i < cfg->extra_count; i++) {
    fputs("extra.", f);
    write_escaped(f, cfg->extras[i].extra_id);
    fprintf(f, "\t%d\n", cfg->extras[i].enabled ? 1 : 0);
  }

  int ok = !ferror(f) && on_disk(f);
  if (fclose(f) != 0) ok = 0;
  if (ok && !atomic_replace_file(tmp, path)) ok = 0;
  if (!ok) {
    remove(tmp);
    free(tmp); free(path);
    set_err(err, err_size, "Failed saving per-game config.");
    return 0;
  }
  free(tmp);
  free(path);
  return 1;
}

int dp_profile_delete_game_config(
  const dp_profile *profile,
  const char *game_id,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!path) return 0;
  if (!dp_profile_game_config_path(profile, game_id, path, DP_PROFILE_PATH_MAX)) {
    free(path);
    set_err(err, err_size, "Invalid per-game config path.");
    return 0;
  }
  int ok = (remove(path) == 0 || errno == ENOENT);
  free(path);
  if (!ok) set_err(err, err_size, "Failed removing per-game config.");
  return ok;
}

int dp_profile_resolve_game_extra(
  const dp_profile *profile,
  const dp_game_config *cfg_opt,
  const char *game_id,
  const char *extra_id,
  int *out_enabled
) {
  if (!game_id || !extra_id) return 0;
  if (cfg_opt && dp_game_config_get_extra(cfg_opt, extra_id, out_enabled)) return 1;
  if (!cfg_opt && profile && profile->dir[0]) {
    dp_game_config tmp;
    dp_game_config_init(&tmp, game_id);
    if (dp_profile_load_game_config(profile, game_id, &tmp, NULL, 0u)) {
      int found = dp_game_config_get_extra(&tmp, extra_id, out_enabled);
      dp_game_config_free(&tmp);
      if (found) return 1;
    } else {
      dp_game_config_free(&tmp);
    }
  }
  if (profile) return dp_profile_get_extra(&profile->settings, game_id, extra_id, out_enabled);
  return 0;
}

/* --- Per-Console / Per-Game Touch Layout (<profile>/touch/<console_id>.tsv) --------------- */

static const char *const TOUCH_GRP_NAMES[DP_TOUCH_GRP_COUNT] = {
  "dpad", "face", "shoulders", "select_start", "menu"
};

void dp_touch_layout_prefs_default(dp_touch_layout_prefs *out) {
  if (!out) return;
  memset(out, 0, sizeof *out);
  for (int i = 0; i < DP_TOUCH_GRP_COUNT; i++) {
    out->portrait[i].scale = DP_TOUCH_SCALE_DEFAULT;
    out->landscape[i].scale = DP_TOUCH_SCALE_DEFAULT;
  }
}

int dp_profile_touch_layout_path(const dp_profile *profile, const char *console_id, char *out, size_t out_size) {
  if (!profile || !profile->dir[0] || !console_id || !console_id[0] || !out || out_size < 16u) return 0;
  char clean[128];
  sanitize_leaf_id(console_id, clean, sizeof clean);
  char fname[136];
  snprintf(fname, sizeof fname, "%s.tsv", clean);
  char sep = host_sep();
  char *tdir = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!tdir) return 0;
  int ok = join_two(tdir, DP_PROFILE_PATH_MAX, profile->dir, sep, "touch") &&
           join_two(out, out_size, tdir, sep, fname);
  free(tdir);
  return ok;
}

int dp_profile_load_touch_layout(
  const dp_profile *profile,
  const char *console_id,
  dp_touch_layout_prefs *out,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!profile || !console_id || !console_id[0] || !out) return 0;
  dp_touch_layout_prefs_default(out);

  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!path) {
    set_err(err, err_size, "Out of memory loading touch layout.");
    return 0;
  }
  if (!dp_profile_touch_layout_path(profile, console_id, path, DP_PROFILE_PATH_MAX)) {
    free(path);
    set_err(err, err_size, "Touch layout path too long.");
    return 0;
  }
  FILE *f = fopen(path, "r");
  free(path);
  if (!f) {
    if (errno == ENOENT) return 1;
    set_err(err, err_size, "Can't read touch layout file.");
    return 0;
  }
  char line[256];
  while (fgets(line, sizeof line, f)) {
    size_t len = strlen(line);
    while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) line[--len] = '\0';
    if (len == 0u || line[0] == '#' || strcmp(line, "dp-touch-layout-v1") == 0) continue;
    char orient[32], grp[32];
    int dx = 0, dy = 0, sc = DP_TOUCH_SCALE_DEFAULT;
    if (sscanf(line, "%31[^\t]\t%31[^\t]\t%d\t%d\t%d", orient, grp, &dx, &dy, &sc) != 5) continue;
    dp_touch_group_pref *arr = NULL;
    if (strcmp(orient, "portrait") == 0) arr = out->portrait;
    else if (strcmp(orient, "landscape") == 0) arr = out->landscape;
    else continue;
    for (int g = 0; g < DP_TOUCH_GRP_COUNT; g++) {
      if (strcmp(grp, TOUCH_GRP_NAMES[g]) == 0) {
        arr[g].dx = clamp_int(dx, -2000, 2000);
        arr[g].dy = clamp_int(dy, -2000, 2000);
        arr[g].scale = clamp_int(sc, DP_TOUCH_SCALE_MIN, DP_TOUCH_SCALE_MAX);
        break;
      }
    }
  }
  fclose(f);
  return 1;
}

int dp_profile_save_touch_layout(
  const dp_profile *profile,
  const char *console_id,
  const dp_touch_layout_prefs *prefs,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!profile || !console_id || !console_id[0] || !prefs) {
    set_err(err, err_size, "Missing touch layout arguments.");
    return 0;
  }
  char *tdir = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *tmp = (char *)malloc(DP_PROFILE_PATH_MAX + 48u);
  if (!tdir || !path || !tmp) {
    free(tmp); free(path); free(tdir);
    set_err(err, err_size, "Out of memory saving touch layout.");
    return 0;
  }
  if (!ensure_profile_subdir(profile, "touch", NULL, tdir, DP_PROFILE_PATH_MAX, err, err_size) ||
      !dp_profile_touch_layout_path(profile, console_id, path, DP_PROFILE_PATH_MAX) ||
      !make_unique_tmp_path(path, tmp, DP_PROFILE_PATH_MAX + 48u)) {
    free(tmp); free(path); free(tdir);
    if (err && !err[0]) set_err(err, err_size, "Touch layout path too long.");
    return 0;
  }
  free(tdir);

  FILE *f = fopen(tmp, "wb");
  if (!f) {
    free(tmp); free(path);
    set_err(err, err_size, "Can't write temporary touch layout file.");
    return 0;
  }
  fputs("dp-touch-layout-v1\n", f);
  for (int g = 0; g < DP_TOUCH_GRP_COUNT; g++) {
    fprintf(f, "portrait\t%s\t%d\t%d\t%d\n",
            TOUCH_GRP_NAMES[g],
            clamp_int(prefs->portrait[g].dx, -2000, 2000),
            clamp_int(prefs->portrait[g].dy, -2000, 2000),
            clamp_int(prefs->portrait[g].scale ? prefs->portrait[g].scale : DP_TOUCH_SCALE_DEFAULT,
                      DP_TOUCH_SCALE_MIN, DP_TOUCH_SCALE_MAX));
  }
  for (int g = 0; g < DP_TOUCH_GRP_COUNT; g++) {
    fprintf(f, "landscape\t%s\t%d\t%d\t%d\n",
            TOUCH_GRP_NAMES[g],
            clamp_int(prefs->landscape[g].dx, -2000, 2000),
            clamp_int(prefs->landscape[g].dy, -2000, 2000),
            clamp_int(prefs->landscape[g].scale ? prefs->landscape[g].scale : DP_TOUCH_SCALE_DEFAULT,
                      DP_TOUCH_SCALE_MIN, DP_TOUCH_SCALE_MAX));
  }

  int ok = !ferror(f) && on_disk(f);
  if (fclose(f) != 0) ok = 0;
  if (ok && !atomic_replace_file(tmp, path)) ok = 0;
  if (!ok) {
    remove(tmp);
    free(tmp); free(path);
    set_err(err, err_size, "Failed saving touch layout.");
    return 0;
  }
  free(tmp);
  free(path);
  return 1;
}

int dp_profile_reset_touch_layout(
  const dp_profile *profile,
  const char *console_id,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!path) return 0;
  if (!dp_profile_touch_layout_path(profile, console_id, path, DP_PROFILE_PATH_MAX)) {
    free(path);
    set_err(err, err_size, "Invalid touch layout path.");
    return 0;
  }
  int ok = (remove(path) == 0 || errno == ENOENT);
  free(path);
  if (!ok) set_err(err, err_size, "Failed removing touch layout.");
  return ok;
}

/* --- Save-State Slots (<profile>/states/<game_id>/slot_<0..3>.{state,png,meta}) ----------- */

static int state_slot_path(
  const dp_profile *profile,
  const char *game_id,
  int slot,
  const char *ext,
  char *out,
  size_t out_sz
) {
  if (!profile || !profile->dir[0] || !game_id || !game_id[0] ||
      slot < 0 || slot >= (int)DP_STATE_SLOT_COUNT || !out || out_sz < 16u) {
    return 0;
  }
  char clean[128];
  sanitize_leaf_id(game_id, clean, sizeof clean);
  char fname[48];
  snprintf(fname, sizeof fname, "slot_%d.%s", slot, ext);
  char sep = host_sep();
  char *d1 = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *d2 = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!d1 || !d2) {
    free(d2); free(d1);
    return 0;
  }
  int ok = join_two(d1, DP_PROFILE_PATH_MAX, profile->dir, sep, "states") &&
           join_two(d2, DP_PROFILE_PATH_MAX, d1, sep, clean) &&
           join_two(out, out_sz, d2, sep, fname);
  free(d2);
  free(d1);
  return ok;
}

int dp_profile_list_states(
  const dp_profile *profile,
  const char *game_id,
  dp_state_slot_info out_slots[DP_STATE_SLOT_COUNT]
) {
  if (!out_slots) return 0;
  memset(out_slots, 0, sizeof(dp_state_slot_info) * DP_STATE_SLOT_COUNT);
  if (!profile || !profile->dir[0] || !game_id || !game_id[0]) return 0;

  char *spath = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *mpath = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *ppath = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!spath || !mpath || !ppath) {
    free(ppath); free(mpath); free(spath);
    return 0;
  }

  for (int slot = 0; slot < (int)DP_STATE_SLOT_COUNT; slot++) {
    dp_state_slot_info *info = &out_slots[slot];
    if (!state_slot_path(profile, game_id, slot, "state", spath, DP_PROFILE_PATH_MAX)) continue;
    uint64_t fbytes = 0u;
    int64_t fmtime = 0;
    if (!stat_regular_unix(spath, &fbytes, &fmtime)) continue;

    info->exists = 1;
    info->bytes = fbytes;
    info->timestamp_ms = fmtime > 0 ? (uint64_t)fmtime * 1000ULL : 0ULL;

    if (state_slot_path(profile, game_id, slot, "meta", mpath, DP_PROFILE_PATH_MAX)) {
      FILE *mf = fopen(mpath, "r");
      if (mf) {
        char line[256];
        while (fgets(line, sizeof line, mf)) {
          size_t len = strlen(line);
          while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) line[--len] = '\0';
          if (strncmp(line, "timestamp_ms\t", 13) == 0) {
            uint64_t ts = 0u;
            if (parse_u64_strict(line + 13, &ts) && ts > 0u) info->timestamp_ms = ts;
          }
        }
        fclose(mf);
      }
    }

    if (state_slot_path(profile, game_id, slot, "png", ppath, DP_PROFILE_PATH_MAX)) {
      uint64_t pbytes = 0u;
      int64_t pmtime = 0;
      if (stat_regular_unix(ppath, &pbytes, &pmtime) && pbytes > 0u) {
        snprintf(info->thumb_path, sizeof info->thumb_path, "%s", ppath);
      }
    }
  }

  free(ppath);
  free(mpath);
  free(spath);
  return 1;
}

int dp_profile_save_state(
  const dp_profile *profile,
  const char *game_id,
  int slot,
  const uint8_t *state_data,
  size_t state_size,
  const uint32_t *thumb_rgba,
  int thumb_w,
  int thumb_h,
  int thumb_stride_px,
  uint64_t timestamp_ms,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!profile || !game_id || !game_id[0] || slot < 0 || slot >= (int)DP_STATE_SLOT_COUNT) {
    set_err(err, err_size, "Invalid save-state slot.");
    return 0;
  }
  if (!state_data || state_size == 0u || state_size > DP_STATE_MAX_BYTES) {
    set_err(err, err_size, "Invalid save-state data size.");
    return 0;
  }

  char clean[128];
  sanitize_leaf_id(game_id, clean, sizeof clean);
  char *sdir = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *spath = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *ppath = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *mpath = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!sdir || !spath || !ppath || !mpath) {
    free(mpath); free(ppath); free(spath); free(sdir);
    set_err(err, err_size, "Out of memory saving state.");
    return 0;
  }
  if (!ensure_profile_subdir(profile, "states", clean, sdir, DP_PROFILE_PATH_MAX, err, err_size) ||
      !state_slot_path(profile, game_id, slot, "state", spath, DP_PROFILE_PATH_MAX) ||
      !state_slot_path(profile, game_id, slot, "png", ppath, DP_PROFILE_PATH_MAX) ||
      !state_slot_path(profile, game_id, slot, "meta", mpath, DP_PROFILE_PATH_MAX)) {
    free(mpath); free(ppath); free(spath); free(sdir);
    if (err && !err[0]) set_err(err, err_size, "Save-state path too long.");
    return 0;
  }
  free(sdir);

  if (!write_bytes_atomic(spath, state_data, state_size, err, err_size)) {
    free(mpath); free(ppath); free(spath);
    return 0;
  }

  if (thumb_rgba && thumb_w > 0 && thumb_h > 0) {
    if (!profile_write_png_atomic(ppath, thumb_rgba, thumb_w, thumb_h, thumb_stride_px, err, err_size)) {
      free(mpath); free(ppath); free(spath);
      return 0;
    }
  } else {
    (void)remove(ppath);
  }

  uint64_t ts = timestamp_ms ? timestamp_ms : now_utc_ms();
  char meta[160];
  int mlen = snprintf(meta, sizeof meta, "dp-state-meta-v1\ntimestamp_ms\t%llu\nbytes\t%llu\n",
                      (unsigned long long)ts, (unsigned long long)state_size);
  int ok = (mlen > 0 && (size_t)mlen < sizeof meta) &&
           write_bytes_atomic(mpath, (const uint8_t *)meta, (size_t)mlen, err, err_size);

  free(mpath);
  free(ppath);
  free(spath);
  return ok;
}

int dp_profile_load_state(
  const dp_profile *profile,
  const char *game_id,
  int slot,
  uint8_t **out_data,
  size_t *out_size,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (out_data) *out_data = NULL;
  if (out_size) *out_size = 0u;
  if (!profile || !game_id || !game_id[0] || slot < 0 || slot >= (int)DP_STATE_SLOT_COUNT ||
      !out_data || !out_size) {
    set_err(err, err_size, "Invalid save-state load arguments.");
    return 0;
  }

  char *spath = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!spath) {
    set_err(err, err_size, "Out of memory loading state.");
    return 0;
  }
  if (!state_slot_path(profile, game_id, slot, "state", spath, DP_PROFILE_PATH_MAX)) {
    free(spath);
    set_err(err, err_size, "Save-state path too long.");
    return 0;
  }
  uint64_t fbytes = 0u;
  int64_t fmtime = 0;
  if (!stat_regular_unix(spath, &fbytes, &fmtime)) {
    free(spath);
    set_err(err, err_size, "Save-state slot is empty.");
    return 0;
  }
  if (fbytes == 0u || fbytes > DP_STATE_MAX_BYTES) {
    free(spath);
    set_err(err, err_size, "Save-state file size is invalid.");
    return 0;
  }
  FILE *f = fopen(spath, "rb");
  free(spath);
  if (!f) {
    set_err(err, err_size, "Can't open save-state file.");
    return 0;
  }
  size_t len = (size_t)fbytes;
  uint8_t *buf = (uint8_t *)malloc(len);
  if (!buf) {
    fclose(f);
    set_err(err, err_size, "Out of memory reading save-state.");
    return 0;
  }
  size_t done = 0u;
  while (done < len) {
    size_t got = fread(buf + done, 1u, len - done, f);
    if (got == 0u) break;
    done += got;
  }
  int bad = ferror(f) || done != len;
  fclose(f);
  if (bad) {
    free(buf);
    set_err(err, err_size, "Failed reading save-state file.");
    return 0;
  }
  *out_data = buf;
  *out_size = len;
  return 1;
}

int dp_profile_delete_state(
  const dp_profile *profile,
  const char *game_id,
  int slot,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!profile || !game_id || !game_id[0] || slot < 0 || slot >= (int)DP_STATE_SLOT_COUNT) {
    set_err(err, err_size, "Invalid save-state slot.");
    return 0;
  }
  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!path) return 0;
  static const char *const EXTS[3] = { "state", "png", "meta" };
  int ok = 1;
  for (int i = 0; i < 3; i++) {
    if (state_slot_path(profile, game_id, slot, EXTS[i], path, DP_PROFILE_PATH_MAX)) {
      if (remove(path) != 0 && errno != ENOENT) ok = 0;
    }
  }
  free(path);
  if (!ok) set_err(err, err_size, "Failed deleting save-state slot.");
  return ok;
}

/* --- Screenshot Capture (<profile>/screenshots/<game_id>/YYYYMMDD-HHMMSS.png) ------------- */

int dp_profile_save_screenshot(
  const dp_profile *profile,
  const char *game_id,
  const uint32_t *rgba,
  int width,
  int height,
  int stride_px,
  char *out_path,
  size_t out_path_size,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (out_path && out_path_size > 0u) out_path[0] = '\0';
  if (!profile || !game_id || !game_id[0] || !rgba || width <= 0 || height <= 0) {
    set_err(err, err_size, "Invalid screenshot arguments.");
    return 0;
  }

  char clean[128];
  sanitize_leaf_id(game_id, clean, sizeof clean);
  char *dir = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *path = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!dir || !path) {
    free(path); free(dir);
    set_err(err, err_size, "Out of memory saving screenshot.");
    return 0;
  }
  if (!ensure_profile_subdir(profile, "screenshots", clean, dir, DP_PROFILE_PATH_MAX, err, err_size)) {
    free(path); free(dir);
    return 0;
  }

  time_t now = time(NULL);
  struct tm tmv;
  memset(&tmv, 0, sizeof tmv);
#ifdef _WIN32
  (void)localtime_s(&tmv, &now);
#else
  (void)localtime_r(&now, &tmv);
#endif
  char stamp[32];
  snprintf(stamp, sizeof stamp, "%04d%02d%02d-%02d%02d%02d",
           tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
           tmv.tm_hour, tmv.tm_min, tmv.tm_sec);

  char sep = host_sep();
  int picked = 0;
  for (int suffix = 0; suffix < 100; suffix++) {
    char fname[64];
    if (suffix == 0) snprintf(fname, sizeof fname, "%s.png", stamp);
    else snprintf(fname, sizeof fname, "%s-%d.png", stamp, suffix);
    if (!join_two(path, DP_PROFILE_PATH_MAX, dir, sep, fname)) break;
    if (!path_exists_any_p(path)) {
      picked = 1;
      break;
    }
  }
  free(dir);
  if (!picked) {
    free(path);
    set_err(err, err_size, "Can't pick unique screenshot filename.");
    return 0;
  }

  int ok = profile_write_png_atomic(path, rgba, width, height, stride_px, err, err_size);
  if (ok && out_path && out_path_size > 0u) {
    if (snprintf(out_path, out_path_size, "%s", path) >= (int)out_path_size) {
      out_path[0] = '\0';
    }
  }
  free(path);
  return ok;
}

/* --- Profile Save Manager (<profile>/saves/ .sav & .sav.bak files) ------------------------ */

static int parse_backup_filename(const char *fname, const char *sav_name, int *out_seq) {
  size_t slen = strlen(sav_name);
  if (strncmp(fname, sav_name, slen) != 0) return 0;
  const char *tail = fname + slen;
  if (strcmp(tail, ".bak") == 0) {
    if (out_seq) *out_seq = 0;
    return 1;
  }
  if (strncmp(tail, ".bak.", 5) == 0 && isdigit((unsigned char)tail[5])) {
    const char *p = tail + 5;
    int seq = 0;
    while (*p) {
      if (!isdigit((unsigned char)*p)) return 0;
      seq = seq * 10 + (*p - '0');
      if (seq > 99999) return 0;
      p++;
    }
    if (out_seq) *out_seq = seq;
    return 1;
  }
  return 0;
}

static void scan_backups_for_sav(
  const char *saves_dir,
  const char *sav_fname,
  uint32_t *out_count,
  char *out_latest_path,
  size_t out_latest_sz,
  int64_t *out_latest_mtime,
  uint64_t *out_latest_bytes
) {
  if (out_count) *out_count = 0u;
  if (out_latest_path && out_latest_sz > 0u) out_latest_path[0] = '\0';
  if (out_latest_mtime) *out_latest_mtime = 0;
  if (out_latest_bytes) *out_latest_bytes = 0u;
  if (!saves_dir || !saves_dir[0] || !sav_fname || !sav_fname[0]) return;

  char *full = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!full) return;
  char sep = host_sep();
  int have_best = 0;
  int64_t best_mtime = 0;
  int best_seq = -1;

#ifdef _WIN32
  char *pat = (char *)malloc(DP_PROFILE_PATH_MAX + 8u);
  if (!pat) { free(full); return; }
  if (snprintf(pat, DP_PROFILE_PATH_MAX + 8u, "%s\\*", saves_dir) < (int)(DP_PROFILE_PATH_MAX + 8u)) {
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
      do {
        if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        int seq = 0;
        if (!parse_backup_filename(fd.cFileName, sav_fname, &seq)) continue;
        if (!join_two(full, DP_PROFILE_PATH_MAX, saves_dir, sep, fd.cFileName)) continue;
        uint64_t bytes = 0u;
        int64_t mt = 0;
        if (!stat_regular_unix(full, &bytes, &mt)) continue;
        if (out_count) (*out_count)++;
        if (!have_best || mt > best_mtime || (mt == best_mtime && seq > best_seq)) {
          have_best = 1;
          best_mtime = mt;
          best_seq = seq;
          if (out_latest_path && out_latest_sz > 0u) snprintf(out_latest_path, out_latest_sz, "%s", full);
          if (out_latest_mtime) *out_latest_mtime = mt;
          if (out_latest_bytes) *out_latest_bytes = bytes;
        }
      } while (FindNextFileA(h, &fd));
      FindClose(h);
    }
  }
  free(pat);
#else
  DIR *d = opendir(saves_dir);
  if (d) {
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
      if (de->d_name[0] == '.') continue;
      int seq = 0;
      if (!parse_backup_filename(de->d_name, sav_fname, &seq)) continue;
      if (!join_two(full, DP_PROFILE_PATH_MAX, saves_dir, sep, de->d_name)) continue;
      uint64_t bytes = 0u;
      int64_t mt = 0;
      if (!stat_regular_unix(full, &bytes, &mt)) continue;
      if (out_count) (*out_count)++;
      if (!have_best || mt > best_mtime || (mt == best_mtime && seq > best_seq)) {
        have_best = 1;
        best_mtime = mt;
        best_seq = seq;
        if (out_latest_path && out_latest_sz > 0u) snprintf(out_latest_path, out_latest_sz, "%s", full);
        if (out_latest_mtime) *out_latest_mtime = mt;
        if (out_latest_bytes) *out_latest_bytes = bytes;
      }
    }
    closedir(d);
  }
#endif
  free(full);
}

static int cmp_save_entry(const void *a, const void *b) {
  const dp_save_entry *sa = (const dp_save_entry *)a;
  const dp_save_entry *sb = (const dp_save_entry *)b;
  return strcmp(sa->game_id, sb->game_id);
}

static int append_save_entry_from_name(
  const char *saves_dir,
  const char *fname,
  dp_save_entry **io_list,
  uint32_t *io_count,
  uint32_t *io_cap
) {
  size_t nlen = strlen(fname);
  if (nlen <= 4u || nlen >= 132u || fname[0] == '.') return 1;
  if (strcmp(fname + nlen - 4u, ".sav") != 0) return 1;

  char *full = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!full) return 0;
  if (!join_two(full, DP_PROFILE_PATH_MAX, saves_dir, host_sep(), fname)) {
    free(full);
    return 1;
  }
  uint64_t bytes = 0u;
  int64_t mtime = 0;
  if (!stat_regular_unix(full, &bytes, &mtime)) {
    free(full);
    return 1;
  }

  if (*io_count == *io_cap) {
    uint32_t ncap = *io_cap ? *io_cap * 2u : 16u;
    dp_save_entry *grown = (dp_save_entry *)realloc(*io_list, (size_t)ncap * sizeof *grown);
    if (!grown) {
      free(full);
      return 0;
    }
    *io_list = grown;
    *io_cap = ncap;
  }
  dp_save_entry *e = &(*io_list)[(*io_count)++];
  memset(e, 0, sizeof *e);
  size_t glen = nlen - 4u;
  if (glen >= sizeof e->game_id) glen = sizeof e->game_id - 1u;
  memcpy(e->game_id, fname, glen);
  e->game_id[glen] = '\0';
  snprintf(e->sav_path, sizeof e->sav_path, "%s", full);
  e->sav_bytes = bytes;
  e->sav_mtime = mtime;
  free(full);

  scan_backups_for_sav(saves_dir, fname, &e->bak_count,
                       e->latest_bak_path, sizeof e->latest_bak_path,
                       &e->latest_bak_mtime, &e->latest_bak_bytes);
  return 1;
}

int dp_profile_list_saves(
  const dp_profile *profile,
  dp_save_entry **out_entries,
  uint32_t *out_count,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (out_entries) *out_entries = NULL;
  if (out_count) *out_count = 0u;
  if (!profile || !out_entries || !out_count) return 0;
  if (!profile->saves_dir[0] || path_is_symlink_p(profile->saves_dir)) return 1;

  dp_save_entry *list = NULL;
  uint32_t count = 0u, cap = 0u;
  int ok = 1;

#ifdef _WIN32
  char *pat = (char *)malloc(DP_PROFILE_PATH_MAX + 8u);
  if (!pat) {
    set_err(err, err_size, "Out of memory scanning saves.");
    return 0;
  }
  if (snprintf(pat, DP_PROFILE_PATH_MAX + 8u, "%s\\*.sav", profile->saves_dir) < (int)(DP_PROFILE_PATH_MAX + 8u)) {
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
      do {
        if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (!append_save_entry_from_name(profile->saves_dir, fd.cFileName, &list, &count, &cap)) {
          ok = 0;
          break;
        }
      } while (FindNextFileA(h, &fd));
      FindClose(h);
    }
  }
  free(pat);
#else
  DIR *d = opendir(profile->saves_dir);
  if (d) {
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
      if (!append_save_entry_from_name(profile->saves_dir, de->d_name, &list, &count, &cap)) {
        ok = 0;
        break;
      }
    }
    closedir(d);
  }
#endif

  if (!ok) {
    free(list);
    set_err(err, err_size, "Out of memory listing saves.");
    return 0;
  }
  if (count > 1u) qsort(list, count, sizeof *list, cmp_save_entry);
  *out_entries = list;
  *out_count = count;
  return 1;
}

int dp_profile_backup_save_now(
  const dp_profile *profile,
  const char *game_id,
  char *out_bak_path,
  size_t out_bak_size,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (out_bak_path && out_bak_size > 0u) out_bak_path[0] = '\0';
  if (!profile || !game_id || !game_id[0]) {
    set_err(err, err_size, "Missing profile or game ID.");
    return 0;
  }
  char *sav_path = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *bak_path = (char *)malloc(DP_PROFILE_PATH_MAX + 24u);
  if (!sav_path || !bak_path) {
    free(bak_path); free(sav_path);
    set_err(err, err_size, "Out of memory preparing save backup.");
    return 0;
  }
  if (!dp_profile_save_path(profile, game_id, sav_path, DP_PROFILE_PATH_MAX)) {
    free(bak_path); free(sav_path);
    set_err(err, err_size, "Save path too long.");
    return 0;
  }
  uint64_t bytes = 0u;
  int64_t mt = 0;
  if (!stat_regular_unix(sav_path, &bytes, &mt)) {
    free(bak_path); free(sav_path);
    set_err(err, err_size, "No save file exists for this game.");
    return 0;
  }

  int chosen = 0;
  if (snprintf(bak_path, DP_PROFILE_PATH_MAX + 24u, "%s.bak", sav_path) < (int)(DP_PROFILE_PATH_MAX + 24u) &&
      !path_exists_any_p(bak_path)) {
    chosen = 1;
  } else {
    for (unsigned n = 1u; n <= 999u; n++) {
      if (snprintf(bak_path, DP_PROFILE_PATH_MAX + 24u, "%s.bak.%u", sav_path, n) < (int)(DP_PROFILE_PATH_MAX + 24u) &&
          !path_exists_any_p(bak_path)) {
        chosen = 1;
        break;
      }
    }
  }
  if (!chosen || path_is_symlink_p(bak_path)) {
    free(bak_path); free(sav_path);
    set_err(err, err_size, "Could not choose a backup filename.");
    return 0;
  }
  int ok = atomic_copy_file(sav_path, bak_path);
  if (!ok) {
    set_err(err, err_size, "Failed creating save backup.");
  } else if (out_bak_path && out_bak_size > 0u) {
    snprintf(out_bak_path, out_bak_size, "%s", bak_path);
  }
  free(bak_path);
  free(sav_path);
  return ok;
}

int dp_profile_restore_latest_backup(
  const dp_profile *profile,
  const char *game_id,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!profile || !game_id || !game_id[0]) {
    set_err(err, err_size, "Missing profile or game ID.");
    return 0;
  }
  char *sav_path = (char *)malloc(DP_PROFILE_PATH_MAX);
  char *bak_path = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!sav_path || !bak_path) {
    free(bak_path); free(sav_path);
    set_err(err, err_size, "Out of memory restoring backup.");
    return 0;
  }
  if (!dp_profile_save_path(profile, game_id, sav_path, DP_PROFILE_PATH_MAX)) {
    free(bak_path); free(sav_path);
    set_err(err, err_size, "Save path too long.");
    return 0;
  }
  const char *s1 = strrchr(sav_path, '/');
  const char *s2 = strrchr(sav_path, '\\');
  const char *sep = (!s1 || (s2 && s2 > s1)) ? s2 : s1;
  const char *sav_fname = sep ? (sep + 1) : sav_path;

  uint32_t cnt = 0u;
  int64_t mt = 0;
  uint64_t bytes = 0u;
  scan_backups_for_sav(profile->saves_dir, sav_fname, &cnt, bak_path, DP_PROFILE_PATH_MAX, &mt, &bytes);
  if (cnt == 0u || !bak_path[0]) {
    free(bak_path); free(sav_path);
    set_err(err, err_size, "No backup found for this game.");
    return 0;
  }
  if (path_is_symlink_p(sav_path)) {
    free(bak_path); free(sav_path);
    set_err(err, err_size, "Refusing to overwrite symlinked save file.");
    return 0;
  }
  int ok = atomic_copy_file(bak_path, sav_path);
  if (!ok) set_err(err, err_size, "Failed restoring save backup.");
  free(bak_path);
  free(sav_path);
  return ok;
}

int dp_profile_export_save(
  const dp_profile *profile,
  const char *game_id,
  const char *dest_path,
  char *err,
  size_t err_size
) {
  if (err && err_size > 0u) err[0] = '\0';
  if (!profile || !game_id || !game_id[0] || !dest_path || !dest_path[0]) {
    set_err(err, err_size, "Missing game ID or export destination.");
    return 0;
  }
  if (path_is_symlink_p(dest_path)) {
    set_err(err, err_size, "Refusing to overwrite symlink destination.");
    return 0;
  }
  char *sav_path = (char *)malloc(DP_PROFILE_PATH_MAX);
  if (!sav_path) {
    set_err(err, err_size, "Out of memory exporting save.");
    return 0;
  }
  if (!dp_profile_save_path(profile, game_id, sav_path, DP_PROFILE_PATH_MAX)) {
    free(sav_path);
    set_err(err, err_size, "Save path too long.");
    return 0;
  }
  uint64_t bytes = 0u;
  int64_t mt = 0;
  if (!stat_regular_unix(sav_path, &bytes, &mt)) {
    free(sav_path);
    set_err(err, err_size, "No save file exists for this game.");
    return 0;
  }
  int ok = atomic_copy_file(sav_path, dest_path);
  if (!ok) set_err(err, err_size, "Failed exporting save file.");
  free(sav_path);
  return ok;
}
