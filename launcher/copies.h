/*
 * Player copy verification, slot auto-matching, disabled-extras reporting,
 * and atomic remembered-path persistence for the Dreamports native launcher.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_COPIES_H
#define DREAMPORTS_LAUNCHER_COPIES_H

#include <stddef.h>
#include <stdint.h>
#include "disc_hash.h"
#include "module.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_COPIES_MAX_SLOTS 16u
#define DP_COPIES_MAX_EXTRAS 64u
#define DP_COPIES_PATH_MAX 4096u

/** Runtime status of one declared copy slot for a loaded game module. */
typedef struct dp_copy_slot_state {
  char id[128];
  char label[256];
  dp_copy_kind kind;
  int required;
  int ready;
  int saved;
  int missing_saved;
  char path[DP_COPIES_PATH_MAX];
  char sha1[41];
  uint64_t size_bytes;
  char mark[DP_IMAGE_MARK_SIZE];
  char version_name[256];
  char status[256];
  int status_is_error;
  char disabled_extras[256];
} dp_copy_slot_state;

/** Full copy setup state, remembered store location, and extra toggle states. */
typedef struct dp_copies_state {
  const dp_module_info *info;
  char store_path[DP_COPIES_PATH_MAX];
  int remember;
  dp_copy_slot_state slots[DP_COPIES_MAX_SLOTS];
  uint32_t slot_count;
  uint8_t extra_enabled[DP_COPIES_MAX_EXTRAS];
  uint32_t extra_count;
} dp_copies_state;

/**
 * Resolves the default user-level copy store file path
 * ($XDG_CONFIG_HOME/dreamports/copies.tsv, ~/.config/dreamports/copies.tsv,
 * or %APPDATA%\dreamports\copies.tsv on Windows).
 * Returns 1 on success, 0 if no config home can be resolved or buffer is too small.
 */
int dp_copies_store_default_path(char *out, size_t out_size);

/** Initializes `st` from `info` and optional `store_path` (may be NULL/empty for non-persistent mode). */
void dp_copies_init(dp_copies_state *st, const dp_module_info *info, const char *store_path);

/**
 * Verifies `path` against `slot` (readability, size <= max_bytes, disc image
 * decoding when DP_COPY_DISC, and version SHA-1 matching when version_count > 0).
 * Returns 1 if valid, 0 otherwise with human-readable `err`.
 */
int dp_copies_verify_slot(
  const dp_copy_slot *slot,
  const char *path,
  dp_hash_result *out_hash,
  char *out_version,
  size_t ver_size,
  char *err,
  size_t err_size
);

/**
 * Verifies `path` against `slot` reusing an already-computed `precomputed_hash`
 * when non-NULL to avoid re-reading large disc images.
 */
int dp_copies_verify_slot_with_hash(
  const dp_copy_slot *slot,
  const char *path,
  const dp_hash_result *precomputed_hash,
  dp_hash_result *out_hash,
  char *out_version,
  size_t ver_size,
  char *err,
  size_t err_size
);

/**
 * Loads and checks the remembered paths for `st->info->game_id` from `st->store_path`. A copy is read whole only when its
 * size or date isn't what the store last kept (dp_image_mark()), and what was read is kept for next time.
 * Returns 1 if file opened or absent, 0 on read/parse error.
 */
int dp_copies_load_remembered(dp_copies_state *st, char *err, size_t err_size);

/** Saves all ready slots (when st->remember is set) atomically into `st->store_path`, preserving other games' entries. */
int dp_copies_save(const dp_copies_state *st, char *err, size_t err_size);

/**
 * Verifies and adds one or more chosen/dropped files, auto-matching exact SHA-1
 * slots (including routing a single file dropped onto the wrong slot), falling
 * back to `preferred_slot_id` or open empty slots, and persisting if requested.
 * Returns count of newly accepted/attached files (>= 0).
 */
int dp_copies_add_files(
  dp_copies_state *st,
  const char *const *paths,
  int count,
  const char *preferred_slot_id,
  int persist,
  char *note_buf,
  size_t note_size
);

/**
 * Like `dp_copies_add_files`, with cooperative cancellation and streaming byte progress
 * reporting so hashing large disc images can run on a background worker thread.
 */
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
);

/** Clears one slot, turns off any extras requiring it, and updates the store when `persist` is non-zero. */
int dp_copies_remove_slot(
  dp_copies_state *st,
  const char *slot_id,
  int persist,
  char *note_buf,
  size_t note_size
);

/** Clears saved paths for the current game from memory and `st->store_path`. */
int dp_copies_forget_all(dp_copies_state *st, char *err, size_t err_size);

/** Returns 1 if all required copy slots in `st` are ready. */
int dp_copies_ready(const dp_copies_state *st);

/** Returns 1 if any slot currently has a remembered entry stored on disk. */
int dp_copies_any_saved(const dp_copies_state *st);

/** Returns slot index for `slot_id`, or -1 if not found. */
int dp_copies_find_slot(const dp_copies_state *st, const char *slot_id);

/** Returns 1 if extra `extra_index` is unlocked (no missing required optional copy). */
int dp_copies_extra_available(const dp_copies_state *st, uint32_t extra_index);

/** Sets one extra toggle by `extra_id`, refusing if its optional copy is missing. Returns 1 on success, 0 on error. */
int dp_copies_set_extra(dp_copies_state *st, const char *extra_id, int enabled, char *err, size_t err_size);

/**
 * Formats a comma-separated list of extras currently left off because `slot_id`
 * is empty (or across all missing optional slots when `slot_id` is NULL).
 */
void dp_copies_disabled_extras_summary(const dp_copies_state *st, const char *slot_id, char *out, size_t out_size);

/** Attaches every ready copy slot and applies extra states onto `api`. Returns 1 on success. */
int dp_copies_apply_to_module(const dp_copies_state *st, const dp_module_api *api, char *err, size_t err_size);

#ifdef __cplusplus
}
#endif

#endif
