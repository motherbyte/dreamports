/*
 * Player profile folder, atomic settings persistence, legacy copy-store
 * migration, and external-modification save backup guard.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_PROFILE_H
#define DREAMPORTS_LAUNCHER_PROFILE_H

#include <stddef.h>
#include <stdint.h>
#include "copies.h"
#include "module.h"
#include "theme.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_PROFILE_PATH_MAX 4096u
#define DP_PROFILE_MAX_EXTRAS 256u
#define DP_PROFILE_MAX_UNKNOWN 256u
#define DP_PROFILE_MAX_SOURCES 8u
#define DP_PROFILE_SOURCE_MAX 512u
#define DP_PROFILE_DEFAULT_SERVER "https://dreamports.net"
#define DP_PROFILE_DEFAULT_RELEASES "https://dreamports.net/releases"

typedef enum dp_profile_os {
  DP_PROFILE_OS_LINUX = 0,
  DP_PROFILE_OS_MACOS = 1,
  DP_PROFILE_OS_WINDOWS = 2
} dp_profile_os;

typedef struct dp_profile_env {
  const char *dreamports_profile;
  const char *xdg_data_home;
  const char *home;
  const char *appdata;
  const char *localappdata;
} dp_profile_env;

typedef struct dp_profile_extra_pref {
  char game_id[128];
  char extra_id[128];
  int enabled;
} dp_profile_extra_pref;

typedef struct dp_profile_kv {
  char key[256];
  char value[1024];
} dp_profile_kv;

typedef struct dp_profile_settings {
  char name[128];
  float volume;
  int muted;
  int window_scale;
  int integer_scale;
  int display_scale;
  char theme[16];
  int menu_sounds;
  char motion[16];
  int early_dreamports;
  char transition[16];
  char logo_pose[16];
  char logo_colour[16];
  int touch_opacity;
  int sync_enabled;
  char server_url[256];
  char releases_url[256];
  /*
   * Where signed releases are looked for, in the player's order: web addresses and plain folders. With none,
   * `releases_url` is the only one when it is not the default, and the built-in ones are tried otherwise.
   */
  char sources[DP_PROFILE_MAX_SOURCES][DP_PROFILE_SOURCE_MAX];
  uint32_t source_count;
  dp_profile_extra_pref extras[DP_PROFILE_MAX_EXTRAS];
  uint32_t extra_count;
  dp_profile_kv unknown[DP_PROFILE_MAX_UNKNOWN];
  uint32_t unknown_count;
} dp_profile_settings;

typedef struct dp_profile_auth {
  char server_url[256];
  char player_name[128];
  char token[128];
  int64_t expires_ms;
} dp_profile_auth;

typedef struct dp_profile {
  char dir[DP_PROFILE_PATH_MAX];
  char saves_dir[DP_PROFILE_PATH_MAX];
  char reports_dir[DP_PROFILE_PATH_MAX];
  char copies_path[DP_PROFILE_PATH_MAX];
  char settings_path[DP_PROFILE_PATH_MAX];
  char controls_path[DP_PROFILE_PATH_MAX];
  char achievements_path[DP_PROFILE_PATH_MAX];
  char auth_path[DP_PROFILE_PATH_MAX];
  dp_profile_settings settings;
} dp_profile;

typedef struct dp_save_guard {
  char path[DP_PROFILE_PATH_MAX];
  char bak_path[DP_PROFILE_PATH_MAX + 8u];
  int active;
  int have_snapshot;
  uint64_t size_bytes;
  int64_t mtime_sec;
  int64_t mtime_nsec;
  int64_t ctime_sec;
  int64_t ctime_nsec;
  uint64_t dev;
  uint64_t ino;
  char sha1[41];
  uint32_t backup_created;
} dp_save_guard;

/** Resolves profile directory from explicit override + OS environment rules. */
int dp_profile_resolve_dir_env(
  const char *cli_dir,
  dp_profile_os os_kind,
  const dp_profile_env *env,
  char *out,
  size_t out_size
);

/** Resolves profile directory for the current host OS and environment. */
int dp_profile_resolve_dir(const char *cli_dir, char *out, size_t out_size);

/** Creates `profile_dir` and `<profile_dir>/saves` cleanly (mode 0700 on POSIX). */
int dp_profile_ensure_dirs(const char *profile_dir, char *err, size_t err_size);

/** Initializes `profile`, resolves subpaths, and optionally ensures directories on disk. */
int dp_profile_init(dp_profile *profile, const char *profile_dir, int create_dirs, char *err, size_t err_size);

/** Computes `<profile>/saves/<sanitized_game_id>.sav` into `out`. */
int dp_profile_save_path(const dp_profile *profile, const char *game_id, char *out, size_t out_size);

/** Migrates an older `legacy_copies_path` to `<profile>/copies.tsv` when destination is absent. */
int dp_profile_migrate_legacy_copies(const dp_profile *profile, const char *legacy_copies_path, char *err, size_t err_size);

/** Parses raw `settings.tsv` bytes strictly into `out`, rejecting embedded NULs and control bytes. */
int dp_profile_parse_settings_text(dp_profile_settings *out, const char *text, size_t len);

/** Loads `<profile>/settings.tsv` cleanly (returning defaults if absent), ignoring leftover `.tmp` files. */
int dp_profile_load_settings(dp_profile *profile, char *err, size_t err_size);

/** Atomically saves `<profile>/settings.tsv` while preserving other games' extras and unknown keys. */
int dp_profile_save_settings(const dp_profile *profile, char *err, size_t err_size);

/** Resets site visual/UI choices (`theme`, `menu_sounds`, `motion`, `early_dreamports`,
 *  `transition`, `logo_pose`, `logo_colour`) back to defaults without touching saves, copies,
 *  achievements, controls, or sync settings. */
void dp_profile_forget_choices(dp_profile_settings *s);

/** Validates and normalizes `raw` server origin (`https://...`, or `http://127.0.0.1|localhost`). */
int dp_profile_normalize_server_url(const char *raw, char *out, size_t out_size);

/** Validates and normalizes `raw` release base URL (`https://host[/path]` or loopback `http://...`). */
int dp_profile_normalize_releases_url(const char *raw, char *out, size_t out_size);

/**
 * Validates and normalizes one source of signed releases: a release base URL as above, or a folder given as
 * an absolute path or a `file://` address, with no line breaks in it and no slash at its end.
 */
int dp_profile_normalize_source(const char *raw, char *out, size_t out_size);

/** Whether a normalized source is a web address, not a folder. */
int dp_profile_source_is_web(const char *source);

/** Whether a source names a Radicle repository (`rad:<rid>` or `rad://<seed>/<rid>`). */
int dp_profile_source_is_radicle(const char *source);

/**
 * Parses and validates a Radicle source (`rad:<rid>[/<subpath>][#<ref>]` or
 * `rad://<host[:port]>/<rid>[/<subpath>][#<ref>]`, where `<rid>` after `/` may omit `rad:`).
 * Writes normalized seed origin (`https://...` or loopback `http://...`, or empty),
 * `out_rid` (`rad:z...`), `out_ref` (or empty), and `out_subpath` (or empty).
 */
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
);

/**
 * Writes `profile->settings.sources` to `<profile>/sources.tsv`, or removes that file when there are none.
 * They are loaded with the settings but kept out of settings.tsv, so a profile's export never carries a
 * folder's path, and saving or importing settings leaves them alone.
 */
int dp_profile_save_sources(const dp_profile *profile, char *err, size_t err_size);

/**
 * Reads how the window stood the last time from `<profile>/window.tsv`. Returns 0, with `out` all zeros, when that isn't
 * known. Like the sources, it's kept out of settings.tsv: another computer has other screens.
 */
int dp_profile_load_window(const dp_profile *profile, dp_window_place *out);

/** Writes how the window stands to `<profile>/window.tsv`. */
int dp_profile_save_window(const dp_profile *profile, const dp_window_place *place);

/** Loads `<profile>/auth.tsv` cleanly; clears `out` and returns 1 when absent/invalid. */
int dp_profile_load_auth(const dp_profile *profile, dp_profile_auth *out, char *err, size_t err_size);

/** Atomically saves `<profile>/auth.tsv` with mode 0600 on POSIX. */
int dp_profile_save_auth(const dp_profile *profile, const dp_profile_auth *auth, char *err, size_t err_size);

/** Removes `<profile>/auth.tsv` cleanly if present. */
int dp_profile_clear_auth(const dp_profile *profile, char *err, size_t err_size);

/** Reads stored toggle for `(game_id, extra_id)`. Returns 1 and writes `*out_enabled` if stored, 0 otherwise. */
int dp_profile_get_extra(const dp_profile_settings *s, const char *game_id, const char *extra_id, int *out_enabled);

/** Inserts or updates stored toggle for `(game_id, extra_id)`. Returns 1 on success. */
int dp_profile_set_extra(dp_profile_settings *s, const char *game_id, const char *extra_id, int enabled);

/** Applies saved per-game extra toggles onto `copies` where optional copy dependencies allow. */
void dp_profile_apply_extras(const dp_profile *profile, dp_copies_state *copies);

/** Records `copies`'s current per-game extra states into `profile->settings`. */
void dp_profile_capture_extras(dp_profile *profile, const dp_copies_state *copies);

/** Initializes `guard` and snapshots any pre-existing save at `save_path`. */
void dp_save_guard_init(dp_save_guard *guard, const char *save_path);

/** Refreshes `guard`'s snapshot immediately after our own save commit (`api->set_save_notify`). */
void dp_save_guard_on_write(const uint8_t *bytes, uint32_t size, void *userdata);

/**
 * Checks if `guard->path` was modified externally since our last snapshot and,
 * when different, atomically copies the displaced save to `<save>.bak` before
 * overwriting. Returns 1 on success or 0 on I/O failure.
 */
int dp_save_guard_check_external(dp_save_guard *guard, char *err, size_t err_size);

#ifdef __cplusplus
}
#endif

#endif
