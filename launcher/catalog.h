/*
 * Game catalog discovery and entry.md frontmatter parser for the Dreamports
 * native launcher. Exposes ONLY extras declared by each C game module ABI.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_CATALOG_H
#define DREAMPORTS_LAUNCHER_CATALOG_H

#include <stddef.h>
#include <stdint.h>
#include "achievements.h"
#include "copies.h"
#include "media.h"
#include "profile.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_CATALOG_MAX_EXTRAS 64u
#define DP_ENTRY_MAX_EXTRAS 32u
#define DP_ENTRY_MAX_FACTS 12u
#define DP_ENTRY_MAX_SOURCES 16u
#define DP_PROOF_MAX_VERSIONS 4u
#define DP_CATALOG_PATH_MAX 4096u

typedef struct dp_entry_extra {
  char name[128];
  char text[512];
  char needs[128];
  char icon[32]; /* the site's pixel icon for it (src/lib/icons.ts) */
  char clip[128];  /* its own recording, `screen.clip`, as the entry writes it (/media/<name>) */
  char still[160]; /* and the still it shows under it, `screen.still` */
} dp_entry_extra;

typedef struct dp_entry_fact {
  char label[64];
  char value[160];
  char href[256];
  char note[160];
} dp_entry_fact;

typedef struct dp_entry_source {
  char name[160];
  char href[256];
  char license[48];
  char use[16];
} dp_entry_source;

typedef struct dp_proof_part {
  char name[128];
  char recording[96];
  char note[256];
  int proven;
  int from_frame;
  int to_frame;
} dp_proof_part;

typedef struct dp_proof_version {
  char language[16]; /* "c" or "js" */
  char label[32];    /* "C" or "JavaScript" */
  int ported;        /* hundredths of a percent (0..10000), or -1 if unmeasured */
  int gameplay;      /* hundredths of a percent (0..10000), or -1 if unmeasured */
  int has_port_map;
  int has_recordings;
  uint32_t proven_parts;
  uint32_t total_parts;
  dp_proof_part *parts;
  uint32_t part_count;
} dp_proof_version;

/* the ways a game plays, as its entry's `controls` lists them */
#define DP_CONTROLS_KEYBOARD 1u
#define DP_CONTROLS_CONTROLLER 2u
#define DP_CONTROLS_TOUCH 4u

typedef struct dp_entry_meta {
  int has_frontmatter;
  char title[256];
  char platform[128];
  char year[32];
  char developer[256];
  char publisher[256];
  char summary[512];
  char needs[256];
  char own_copy_confirm[256];
  char lead[64];
  char kit[32];
  char preview[256];
  int issue;
  uint32_t controls; /* DP_CONTROLS_* */
  uint32_t glow_rgba;
  int has_glow;
  int is_early;
  int has_screen; /* its entry names a real capture for its card */
  char clip[128];  /* that capture's recording, `screen.clip` (/media/<name>), played in its .h264.mp4 form */
  char still[160]; /* and its still, `screen.still` */
  dp_entry_extra extras[DP_ENTRY_MAX_EXTRAS];
  uint32_t extra_count;
  dp_entry_fact facts[DP_ENTRY_MAX_FACTS];
  uint32_t fact_count;
  dp_entry_source sources[DP_ENTRY_MAX_SOURCES];
  uint32_t source_count;
  char body[4096];
} dp_entry_meta;

typedef struct dp_catalog_extra {
  char id[128];
  char name[128];
  char description[512];
  char needs_copy[128];
  char needs_copy_label[256];
  char needs[128]; /* what its entry says it needs, as the site's game page shows it */
  char icon[32];   /* its entry's pixel icon */
  char clip[96];   /* its recording's name in the media folder, without .h264.mp4, or the game's own when it has none */
  char still[128]; /* and its still's file name there */
  int default_on;
  int enabled;
  int available;
} dp_catalog_extra;

typedef struct dp_catalog_achievement {
  char id[DP_ACHIEVEMENT_ID_MAX + 1u];
  char title[128];
  char description[256];
  int beaten;
  int earned;
  int64_t timestamp_ms;
} dp_catalog_achievement;

typedef struct dp_session_copy {
  char slot_id[128];
  char path[DP_COPIES_PATH_MAX];
} dp_session_copy;

typedef struct dp_catalog_game {
  char game_id[128];
  char title[256];
  char console_id[24];
  char platform[128];
  char year[32];
  char developer[256];
  char publisher[256];
  char summary[512];
  char needs[256];
  char own_copy_confirm[256];
  char lead[64];
  char kit[32];
  char kit_name[64];
  char preview_url[256];
  int issue;
  uint32_t controls; /* DP_CONTROLS_* */
  uint32_t glow_rgba;
  int has_glow;
  int has_entry;
  int has_proof;
  int is_early;
  int is_making; /* still being made, so it has a place in Make */
  int ported;    /* code ported in the version a player plays first, in hundredths of a percent, or -1 with no proof to read */
  int gameplay;  /* gameplay proven in the version a player plays first, in hundredths of a percent, or -1 if unmeasured */
  uint32_t proven_parts;
  uint32_t total_parts;
  char module_path[DP_CATALOG_PATH_MAX];
  char entry_path[DP_CATALOG_PATH_MAX];
  dp_media_clip preview;
  char clip[96];   /* its card's recording's name in the media folder, without .h264.mp4; empty with none */
  char still[128]; /* and its still's file name there */
  int screen_width;
  int screen_height;
  uint32_t copy_count;
  int copies_ready;
  dp_session_copy *session_copies;
  uint32_t session_copy_count;
  char missing_copies[256];
  char disabled_extras[256];
  dp_catalog_extra extras[DP_CATALOG_MAX_EXTRAS];
  uint32_t extra_count;
  dp_entry_fact facts[DP_ENTRY_MAX_FACTS];
  uint32_t fact_count;
  dp_entry_source sources[DP_ENTRY_MAX_SOURCES];
  uint32_t source_count;
  dp_proof_version versions[DP_PROOF_MAX_VERSIONS];
  uint32_t version_count;
  char *body;
  dp_achievement_desc *module_achievements;
  dp_catalog_achievement *achievements;
  uint32_t achievement_count;
  uint32_t achievements_earned;
  dp_game_status achievement_status;
  uint64_t last_played_ms;
  uint64_t play_time_sec;
  uint32_t launches;
  int favorite;
  int has_save;
} dp_catalog_game;

typedef struct dp_catalog {
  dp_catalog_game *games;
  uint32_t count;
  uint32_t capacity;
  char **warnings;
  uint32_t warning_count;
  uint32_t warning_capacity;
  char media_dir[DP_CATALOG_PATH_MAX];
} dp_catalog;

/** What a game's proof folder says of it, across its versions (playOrder: C first when present). */
typedef struct dp_proof {
  int found;    /* it names the copy it is measured on (proof/original.json) */
  int ported;   /* code ported in the version a player plays first, its C one where it has one, in hundredths of a percent */
  int gameplay; /* gameplay proven in the version a player plays first, in hundredths of a percent, or -1 if unmeasured */
  uint32_t proven_parts;
  uint32_t total_parts;
  int done;     /* nothing is left to do in its main version */
  dp_proof_version versions[DP_PROOF_MAX_VERSIONS];
  uint32_t version_count;
} dp_proof;

/**
 * Reads a game's proof from its own folder, `game_dir`, such as games/sonic-battle: proof/ and, for its C version,
 * c/proof/. Returns 1 with a proof found, 0 without one. Free allocated parts with `dp_proof_free`.
 */
int dp_proof_read(const char *game_dir, dp_proof *out);

/** Frees any heap-allocated part lists owned by `out`. */
void dp_proof_free(dp_proof *out);

/** Formats a proof share in hundredths of a percent (`shortPercent` in src/lib/entries.mjs). */
void dp_proof_format_percent(int hundredths, int lowercase_unmeasured, char *out, size_t out_size);

/** Returns the human-readable kit name for a kit id such as "gba" -> "Game Boy Advance kit". */
const char *dp_kit_display_name(const char *kit_id);

/** Parses YAML frontmatter metadata from an `entry.md` buffer cleanly into `out`. Returns 1 when frontmatter parsed. */
int dp_entry_parse_text(const char *text, size_t len, dp_entry_meta *out);

/** Loads and parses YAML frontmatter from `path` cleanly. Returns 1 on valid frontmatter, 0 otherwise. */
int dp_entry_load_file(const char *path, dp_entry_meta *out);

/**
 * Resolves the best matching `entry.md` or `<game_id>.entry.md` path cleanly,
 * blocking `..` or path-separator traversal in `game_id`. Returns 1 if found.
 */
int dp_catalog_find_entry(
  const char *game_id,
  const char *module_path,
  const char *entries_dir,
  char *out_path,
  size_t out_size
);

/**
 * The order two games' titles come in, as the site's row has them: without the word Dreamport at their end, so that a
 * game comes before its sequels, with capitals counting for nothing and digits read as one number. Under 0, 0 or over 0.
 */
int dp_catalog_compare_titles(const char *a, const char *b);

/** Initializes an empty catalog handle. */
void dp_catalog_init(dp_catalog *cat);

/** Frees all game entries and warnings owned by `cat`. */
void dp_catalog_free(dp_catalog *cat);

/** Sets optional capture media directory used by subsequent scans on `cat`. */
void dp_catalog_set_media_dir(dp_catalog *cat, const char *media_dir);

/** The path of `name` + `suffix` (a capture named by an entry, as dp_catalog_game.clip) in the catalog's media folder. */
int dp_catalog_media_path(const dp_catalog *cat, const char *name, const char *suffix, char *out, size_t n);

/**
 * Progressive callback invoked during `dp_catalog_scan_dirs_ex()`.
 * `scanned` is the number of module files inspected so far (0 at start, then 1..total).
 * `game_opt` points to the newly added game (valid during the callback) or NULL if skipped/start.
 */
typedef void (*dp_catalog_scan_progress_fn)(
  uint32_t scanned,
  uint32_t total,
  const dp_catalog_game *game_opt,
  void *userdata
);

/**
 * Scans `module_dirs[0..dir_count-1]` for game modules, checks DP_MODULE_ABI_VERSION,
 * skips broken/incompatible modules cleanly with warnings, merges optional `entry.md`
 * metadata, filters extras strictly to module-declared C extras, applies remembered
 * copies and profile extra toggles, populates play history/favorites/has_save when `profile`
 * is provided, reads each game's proof where its folder has one, and sorts by title as the site's row does.
 */
int dp_catalog_scan_dirs(
  dp_catalog *cat,
  const char *const *module_dirs,
  int dir_count,
  const char *entries_dir,
  const dp_profile *profile,
  const char *copies_store_path
);

/**
 * Progressive, cancellable variant of `dp_catalog_scan_dirs()`.
 * Checks `cancel_flag` (non-zero cancels cleanly, returning 0 with partial sorted catalog)
 * and invokes `on_progress` after each candidate module so the UI can open immediately
 * and populate games asynchronously. Returns 1 when the full scan completed.
 */
int dp_catalog_scan_dirs_ex(
  dp_catalog *cat,
  const char *const *module_dirs,
  int dir_count,
  const char *entries_dir,
  const dp_profile *profile,
  const char *copies_store_path,
  volatile int *cancel_flag,
  dp_catalog_scan_progress_fn on_progress,
  void *progress_userdata
);

/** Convenience wrapper scanning a single module directory into `cat`. */
int dp_catalog_scan(
  dp_catalog *cat,
  const char *modules_dir,
  const char *entries_dir,
  const dp_profile *profile,
  const char *copies_store_path
);

/** Refreshes `last_played_ms`, `play_time_sec`, `launches`, `favorite`, and `has_save` across `cat`. */
void dp_catalog_sync_history(
  dp_catalog *cat,
  const dp_profile *profile,
  const dp_history_store *history
);

/** Updates `game`'s copy readiness, locked extras, and extra states from `copies`. */
void dp_catalog_sync_game_from_copies(
  dp_catalog_game *game,
  const dp_copies_state *copies,
  const dp_profile *profile
);

/** Synchronizes earned trophy counts and Beaten/Mastered badges from `store` across `cat`. */
void dp_catalog_sync_achievements(dp_catalog *cat, const dp_achievements_store *store);

/**
 * Toggles extra `extra_index` on `game`, refusing locked extras (explaining the missing
 * optional copy) and persisting the updated preference into `profile->settings` when provided.
 */
int dp_catalog_toggle_extra(
  dp_catalog_game *game,
  uint32_t extra_index,
  dp_profile *profile,
  char *err,
  size_t err_size
);

#ifdef __cplusplus
}
#endif

#endif
