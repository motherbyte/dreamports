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
  int menu_sound_volume;   /* 0..100, default 100 */
  int display_filter;      /* 0=Sharp, 1=LCD, 2=CRT, default 0 */
  int perf_hud;            /* 0=Off, 1=FPS, 2=Detailed, default 0 */
  int stick_deadzone;      /* 5..40, default 22 */
  int rumble_level;        /* 0=Off, 1=Low, 2=High, default 2 */
  int pad_style_override;  /* 0=Auto, 1=Xbox, 2=PlayStation, 3=Nintendo, default 0 */
  int touch_mode;          /* 0=Auto, 1=On, 2=Off, default 0 */
  int touch_haptics;       /* 0=Off, 1=Light, 2=Strong, default 1 */
  int auto_check_updates;  /* 0/1, default 1 */
  int game_speed_default;  /* 50..300 (100 = 1x), default 100 */
  int refresh_hz;          /* 60, 75, or 120, default 60 */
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
  char history_path[DP_PROFILE_PATH_MAX];
} dp_profile;

/* --- Play History & Favorites (<profile>/history.tsv) ------------------------------------- */

typedef struct dp_history_entry {
  char game_id[128];
  uint64_t last_played_ms;
  uint64_t play_time_sec;
  uint32_t launches;
  int favorite;
} dp_history_entry;

typedef struct dp_history_store {
  dp_history_entry *entries;
  uint32_t count;
  uint32_t capacity;
} dp_history_store;

/* --- Per-Game Configuration (<profile>/games/<game_id>.tsv) ------------------------------- */

#define DP_GAME_CFG_INHERIT (-1)

typedef struct dp_game_extra_pref {
  char extra_id[128];
  int enabled;
} dp_game_extra_pref;

typedef struct dp_game_config {
  char game_id[128];
  int display_scale;  /* DP_GAME_CFG_INHERIT (-1), or DP_DISPLAY_SCALE_1X..DP_DISPLAY_SCALE_FIT */
  int display_filter; /* DP_GAME_CFG_INHERIT (-1), or 0=Sharp, 1=LCD, 2=CRT */
  int volume;         /* DP_GAME_CFG_INHERIT (-1), or 0..100 */
  int touch_opacity;  /* DP_GAME_CFG_INHERIT (-1), or 20..100 */
  int touch_mode;     /* DP_GAME_CFG_INHERIT (-1), or 0=Auto, 1=On, 2=Off */
  int refresh_hz;     /* DP_GAME_CFG_INHERIT (-1), or 60, 75, 120 */
  dp_game_extra_pref *extras;
  uint32_t extra_count;
  uint32_t extra_capacity;
} dp_game_config;

/* --- Per-Console / Per-Game Touch Layout (<profile>/touch/<console_id>.tsv) --------------- */

#ifndef DP_TOUCH_GROUP_ID_DEFINED
#define DP_TOUCH_GROUP_ID_DEFINED
typedef enum dp_touch_group_id {
  DP_TOUCH_GRP_DPAD = 0,
  DP_TOUCH_GRP_FACE = 1,
  DP_TOUCH_GRP_SHOULDERS = 2,
  DP_TOUCH_GRP_SELECT_START = 3,
  DP_TOUCH_GRP_SYS = 3,
  DP_TOUCH_GRP_MENU = 4,
  DP_TOUCH_GRP_COUNT = 5
} dp_touch_group_id;
#endif

#ifndef DP_TOUCH_SCALE_MIN
#define DP_TOUCH_SCALE_MIN 75
#endif
#ifndef DP_TOUCH_SCALE_MAX
#define DP_TOUCH_SCALE_MAX 150
#endif
#ifndef DP_TOUCH_SCALE_DEFAULT
#define DP_TOUCH_SCALE_DEFAULT 100
#endif

typedef struct dp_touch_group_pref {
  int dx;    /* offset in logical pixels from default group anchor */
  int dy;    /* offset in logical pixels from default group anchor */
  int scale; /* 75..150 percent (default 100) */
} dp_touch_group_pref;

typedef struct dp_touch_layout_prefs {
  dp_touch_group_pref portrait[DP_TOUCH_GRP_COUNT];
  dp_touch_group_pref landscape[DP_TOUCH_GRP_COUNT];
} dp_touch_layout_prefs;

/* --- Save-State Slots (<profile>/states/<game_id>/slot_<0..3>.{state,png,meta}) ----------- */

#define DP_STATE_SLOT_COUNT 4u
#define DP_STATE_MAX_BYTES (64u * 1024u * 1024u)

typedef struct dp_state_slot_info {
  int exists;
  uint64_t timestamp_ms;
  uint64_t bytes;
  char thumb_path[DP_PROFILE_PATH_MAX];
} dp_state_slot_info;

/* --- Profile Save Manager (<profile>/saves/ .sav & .sav.bak files) ------------------------ */

typedef struct dp_save_entry {
  char game_id[128];
  char sav_path[DP_PROFILE_PATH_MAX];
  uint64_t sav_bytes;
  int64_t sav_mtime;
  uint32_t bak_count;
  char latest_bak_path[DP_PROFILE_PATH_MAX];
  int64_t latest_bak_mtime;
  uint64_t latest_bak_bytes;
} dp_save_entry;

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

/** Normalizes refresh rate to one of 60, 75, or 120 Hz (defaults to 60). */
int dp_profile_normalize_refresh_hz(int hz);

/** Converts a refresh rate (60, 75, 120) to its UI segment index (0, 1, 2). */
int dp_profile_refresh_hz_index(int hz);

/** Converts a UI segment index (0, 1, 2) to its refresh rate (60, 75, 120). */
int dp_profile_refresh_hz_from_index(int idx);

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

/* --- Play History & Favorites API --------------------------------------------------------- */

/** Initializes an empty history store. */
void dp_history_store_init(dp_history_store *store);

/** Releases heap memory owned by `store`. */
void dp_history_store_free(dp_history_store *store);

/** Strictly parses raw `history.tsv` bytes into initialized `out`. Returns 1 on valid input. */
int dp_profile_parse_history_text(dp_history_store *out, const char *text, size_t len);

/** Loads `<profile>/history.tsv` into initialized `out` (returning 1 and empty store if absent). */
int dp_profile_load_history(const dp_profile *profile, dp_history_store *out, char *err, size_t err_size);

/** Atomically saves `store` to `<profile>/history.tsv` with fsync (sorted by `game_id`). */
int dp_profile_save_history(const dp_profile *profile, const dp_history_store *store, char *err, size_t err_size);

/** Idempotently merges `src` into `dst` (max timestamps/time/launches, logical OR favorite). */
int dp_history_store_merge(dp_history_store *dst, const dp_history_store *src);

/**
 * Records a completed play session for `game_id`: adds `elapsed_sec` to `play_time_sec`,
 * increments `launches`, updates `last_played_ms` when `now_ms` is newer, and atomically
 * saves `<profile>/history.tsv`. Returns 1 on success.
 */
int dp_profile_record_play(const dp_profile *profile, const char *game_id, uint64_t elapsed_sec, uint64_t now_ms);

/** Sets or clears the favorite flag for `game_id` and atomically saves `<profile>/history.tsv`. */
int dp_profile_set_favorite(const dp_profile *profile, const char *game_id, int fav);

/** Looks up history record for `game_id` in `store`. Returns NULL if absent. */
const dp_history_entry *dp_profile_get_history(const dp_history_store *store, const char *game_id);

/* --- Per-Game Configuration API ----------------------------------------------------------- */

/** Initializes `cfg` for `game_id` with all override fields set to `DP_GAME_CFG_INHERIT` (-1). */
void dp_game_config_init(dp_game_config *cfg, const char *game_id);

/** Frees dynamic extra list owned by `cfg`. */
void dp_game_config_free(dp_game_config *cfg);

/** Computes sanitized `<profile>/games/<game_id>.tsv` path into `out`. */
int dp_profile_game_config_path(const dp_profile *profile, const char *game_id, char *out, size_t out_size);

/** Loads `<profile>/games/<game_id>.tsv` cleanly (returning inherit defaults if absent). */
int dp_profile_load_game_config(
  const dp_profile *profile,
  const char *game_id,
  dp_game_config *out,
  char *err,
  size_t err_size
);

/** Atomically saves `cfg` to `<profile>/games/<game_id>.tsv` with fsync. */
int dp_profile_save_game_config(
  const dp_profile *profile,
  const dp_game_config *cfg,
  char *err,
  size_t err_size
);

/** Removes `<profile>/games/<game_id>.tsv` cleanly (succeeds if already absent). */
int dp_profile_delete_game_config(
  const dp_profile *profile,
  const char *game_id,
  char *err,
  size_t err_size
);

/** Reads stored toggle for `extra_id` from `cfg`. Returns 1 if present, 0 otherwise. */
int dp_game_config_get_extra(const dp_game_config *cfg, const char *extra_id, int *out_enabled);

/** Inserts or updates unlimited per-game extra toggle in `cfg`. Returns 1 on success. */
int dp_game_config_set_extra(dp_game_config *cfg, const char *extra_id, int enabled);

/** Returns 1 if every override in `cfg` is `DP_GAME_CFG_INHERIT` and no extras are stored. */
int dp_profile_game_config_is_default(const dp_game_config *cfg);

/**
 * Resolves effective extra toggle for `(game_id, extra_id)`: checks `cfg_opt` (or on-disk
 * per-game config when `cfg_opt` is NULL) first, falling back to `profile->settings`.
 * Returns 1 and writes `*out_enabled` if explicitly stored, 0 otherwise.
 */
int dp_profile_resolve_game_extra(
  const dp_profile *profile,
  const dp_game_config *cfg_opt,
  const char *game_id,
  const char *extra_id,
  int *out_enabled
);

/* --- Per-Console / Per-Game Touch Layout API ---------------------------------------------- */

/** Resets `out` to zero offsets and 100% scale across both orientations. */
void dp_touch_layout_prefs_default(dp_touch_layout_prefs *out);

/** Computes sanitized `<profile>/touch/<console_id>.tsv` path into `out`. */
int dp_profile_touch_layout_path(const dp_profile *profile, const char *console_id, char *out, size_t out_size);

/** Loads `<profile>/touch/<console_id>.tsv` cleanly (returning defaults if absent). */
int dp_profile_load_touch_layout(
  const dp_profile *profile,
  const char *console_id,
  dp_touch_layout_prefs *out,
  char *err,
  size_t err_size
);

/** Atomically saves `prefs` into `<profile>/touch/<console_id>.tsv` with fsync. */
int dp_profile_save_touch_layout(
  const dp_profile *profile,
  const char *console_id,
  const dp_touch_layout_prefs *prefs,
  char *err,
  size_t err_size
);

/** Removes `<profile>/touch/<console_id>.tsv` cleanly (succeeds if already absent). */
int dp_profile_reset_touch_layout(
  const dp_profile *profile,
  const char *console_id,
  char *err,
  size_t err_size
);

/* --- Save-State Slots & Screenshot Capture API -------------------------------------------- */

/** Lists metadata for save-state slots 0..DP_STATE_SLOT_COUNT-1 under `<profile>/states/<game_id>/`. */
int dp_profile_list_states(
  const dp_profile *profile,
  const char *game_id,
  dp_state_slot_info out_slots[DP_STATE_SLOT_COUNT]
);

/**
 * Atomically writes save-state bytes (and optional RGBA thumbnail PNG + metadata) to
 * `<profile>/states/<game_id>/slot_<slot>.{state,png,meta}` with fsync, completely separate
 * from `<profile>/saves/<game_id>.sav`. When `timestamp_ms == 0`, records current UTC epoch milliseconds.
 */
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
);

/**
 * Loads `<profile>/states/<game_id>/slot_<slot>.state` into a newly malloc'd buffer.
 * Caller frees `*out_data` with `free()`. Returns 1 on success.
 */
int dp_profile_load_state(
  const dp_profile *profile,
  const char *game_id,
  int slot,
  uint8_t **out_data,
  size_t *out_size,
  char *err,
  size_t err_size
);

/** Deletes `.state`, `.png`, and `.meta` for `slot` (0..3). Succeeds if already absent. */
int dp_profile_delete_state(
  const dp_profile *profile,
  const char *game_id,
  int slot,
  char *err,
  size_t err_size
);

/**
 * Saves an RGBA gameplay frame as `<profile>/screenshots/<game_id>/YYYYMMDD-HHMMSS.png`
 * (avoiding same-second collisions with `-1..-99` suffix), writing the saved file path into
 * `out_path` when non-NULL. Returns 1 on success.
 */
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
);

/* --- Profile Save Manager API ------------------------------------------------------------- */

/**
 * Scans `<profile>/saves/` for regular `.sav` files and their `.sav.bak` / `.sav.bak.N`
 * backups, allocating `*out_entries` sorted by `game_id`. Caller frees `*out_entries`.
 */
int dp_profile_list_saves(
  const dp_profile *profile,
  dp_save_entry **out_entries,
  uint32_t *out_count,
  char *err,
  size_t err_size
);

/**
 * Atomically copies `<profile>/saves/<game_id>.sav` to the next available `.sav.bak` /
 * `.sav.bak.N` path with fsync. Optionally returns the created path in `out_bak_path`.
 */
int dp_profile_backup_save_now(
  const dp_profile *profile,
  const char *game_id,
  char *out_bak_path,
  size_t out_bak_size,
  char *err,
  size_t err_size
);

/** Atomically restores the newest `.sav.bak` / `.sav.bak.N` over `<profile>/saves/<game_id>.sav`. */
int dp_profile_restore_latest_backup(
  const dp_profile *profile,
  const char *game_id,
  char *err,
  size_t err_size
);

/** Atomically copies `<profile>/saves/<game_id>.sav` to `dest_path` (refusing symlinks). */
int dp_profile_export_save(
  const dp_profile *profile,
  const char *game_id,
  const char *dest_path,
  char *err,
  size_t err_size
);

#ifdef __cplusplus
}
#endif

#endif
