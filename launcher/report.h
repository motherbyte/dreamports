/*
 * Problem report recorder, RFC 1951 deflate-raw save packer, replayable local
 * report writer, and explicit player-initiated report sender. Pure C11 with zero
 * SDL3 dependencies.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_REPORT_H
#define DREAMPORTS_LAUNCHER_REPORT_H

#include <stddef.h>
#include <stdint.h>
#include "module.h"
#include "profile.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_REPORT_FEWEST_FRAMES 300u
#define DP_REPORT_MOST_FRAMES (60u * 60u * 60u * 12u)
#define DP_REPORT_MOST_PACKED 60000u
#define DP_REPORT_MOST_SAVE_BYTES 0x20000u
#define DP_REPORT_MOST_SAVES_PACKED 24000u
#define DP_REPORT_MOST_BUTTONS 24u

#define DP_REPORT_PROMISE \
  "Sends the buttons you pressed and your save in this game, with the name you typed in it. Nothing else about you."
#define DP_REPORT_TOO_SHORT_MSG \
  "Play for a few seconds first, then report it."

typedef enum dp_report_reason {
  DP_REPORT_REASON_LOOKED = 0,
  DP_REPORT_REASON_SOUNDED = 1,
  DP_REPORT_REASON_STOPPED = 2,
  DP_REPORT_REASON_OTHER = 3,
  DP_REPORT_REASON_COUNT = 4
} dp_report_reason;

typedef enum dp_report_send_status {
  DP_REPORT_SEND_OK = 0,
  DP_REPORT_SEND_TOO_SHORT = 1,
  DP_REPORT_SEND_CLOSED = 2,
  DP_REPORT_SEND_NEEDS_BROWSER = 3,
  DP_REPORT_SEND_RATE_LIMITED = 4,
  DP_REPORT_SEND_ERROR = 5,
  /* the player's browser was opened to send it (dp_report_hand_over) */
  DP_REPORT_SEND_IN_BROWSER = 6
} dp_report_send_status;

typedef struct dp_report_change {
  uint32_t frame;
  uint32_t mask;
} dp_report_change;

typedef struct dp_report_session {
  char game_version[96];
  char game_title[256];
  char save_key[48];
  char start_point[208];

  char button_names[DP_REPORT_MOST_BUTTONS][24];
  uint8_t button_orig_bit[DP_REPORT_MOST_BUTTONS];
  uint32_t button_count;

  uint8_t *initial_save;
  uint32_t initial_save_size;
  int kept_save;

  dp_report_change *changes;
  uint32_t change_count;
  uint32_t change_cap;
  uint32_t prev_mask;
  int has_prev_mask;
  uint64_t frames;

  /* 1 only when initial_save bytes exist and fit within both the 128 KiB and 24000-char packed limits. */
  int save_attached;
  /* Original byte size when a pre-existing save was too large to attach (> 128 KiB or > 24000 packed chars). */
  uint64_t omitted_save_bytes;
} dp_report_session;

typedef struct dp_report_send_result {
  dp_report_send_status status;
  int http_status;
  char saved_json_path[DP_PROFILE_PATH_MAX];
  char sitekey[128];
  char message[256];
} dp_report_send_result;

/** Returns canonical API key for `reason` ("looked", "sounded", "stopped", "other"). */
const char *dp_report_reason_id(dp_report_reason reason);

/** Returns player-facing label for `reason`. */
const char *dp_report_reason_label(dp_report_reason reason);

/** Parses `text` ("looked".."other") into `*out`. Returns 1 on match, 0 otherwise. */
int dp_report_reason_parse(const char *text, dp_report_reason *out);

/** Normalizes a module `game_id` into a validated `<game>/c` report version slug. */
int dp_report_version_of(const char *game_id, char *out, size_t out_size);

/** Builds the validated save key `<game>.save` for a module `game_id`. */
int dp_report_save_key_of(const char *game_id, char *out, size_t out_size);

/** Initializes `session` from loaded module metadata and optional start-point words. */
int dp_report_session_init(
  dp_report_session *session,
  const dp_module_info *info,
  const char *start_point
);

/**
 * Snapshots pre-session save bytes from `save_path` into `session`. Must be called
 * before `api->start()` so the report captures the exact state the visit started from.
 */
int dp_report_session_snapshot_save(dp_report_session *session, const char *save_path);

/** Records one simulated frame's raw module button mask (`input.buttons`). */
int dp_report_session_record_frame(dp_report_session *session, uint32_t raw_buttons);

/**
 * Forgets every frame recorded from frame `frames` on, for a visit that went back to that frame (rewind.h): what is
 * recorded from then on follows the frames before it, as if those after had never been played.
 */
void dp_report_session_truncate(dp_report_session *session, uint64_t frames);

/** Deep-copies `src` into `dst`. Returns 1 on success. */
int dp_report_session_clone(dp_report_session *dst, const dp_report_session *src);

/** Releases heap memory owned by `session`. */
void dp_report_session_free(dp_report_session *session);

/**
 * Compresses `in[0..in_len-1]` as raw RFC 1951 DEFLATE (`deflate-raw`, no zlib/gzip wrapper).
 * Caller frees `*out_data`. Returns 1 on success.
 */
int dp_deflate_raw(const uint8_t *in, size_t in_len, uint8_t **out_data, size_t *out_len);

/** Encodes `in[0..in_len-1]` as standard Base64 (`+`, `/`, `=`). Caller frees `*out_str`. */
int dp_base64_encode(const uint8_t *in, size_t in_len, char **out_str, size_t *out_len);

/**
 * Packs `session`'s recorded button transitions into canonical report `buttons[]` and
 * comma-separated base-36 `gap.mask` `held` string (`out_held` heap-allocated by caller's free).
 */
int dp_report_pack_held(
  const dp_report_session *session,
  char out_buttons[DP_REPORT_MOST_BUTTONS][24],
  uint32_t *out_button_count,
  char **out_held,
  char *err,
  size_t err_size
);

/**
 * Serializes a complete report JSON object matching `kit/gba/report.js` `readReport()`.
 * When `require_min_frames` is non-zero, rejects sessions shorter than 300 frames with
 * `DP_REPORT_TOO_SHORT_MSG`. Caller frees `*out_json`.
 */
int dp_report_build_json(
  const dp_report_session *session,
  dp_report_reason reason,
  int require_min_frames,
  char **out_json,
  size_t *out_json_len,
  char *err,
  size_t err_size
);

/**
 * Atomically writes a replayable recording JSON (`out_json_path`) compatible with
 * `tools/lib/recording.mjs` / `npm run dp -- prove` and writes `<stem>.<key>.sav` beside it
 * whenever `session` captured an initial save.
 */
int dp_report_save_files(
  const dp_report_session *session,
  dp_report_reason reason,
  const char *out_json_path,
  char *err,
  size_t err_size
);

/**
 * Generates a unique timestamped filename inside `reports_dir` (creating it with mode 0700 on
 * POSIX) and writes replayable local report files via `dp_report_save_files`.
 */
int dp_report_save_to_profile(
  const dp_report_session *session,
  dp_report_reason reason,
  const char *reports_dir,
  char *out_json_path,
  size_t out_json_size,
  char *err,
  size_t err_size
);

/**
 * Explicitly sends a report to `<server_url>/api/reports` ONLY when called by player action.
 * Saves a local copy into `reports_dir` (when non-NULL) before making any network call.
 *
 * The site first checks that a person sends it. `app_token`, the player's sign-in to that same server, or NULL, stands
 * in for the check. Without one, or when the site no longer takes it, the status is DP_REPORT_SEND_NEEDS_BROWSER where
 * the check is on, and dp_report_hand_over() has the player's browser send it.
 */
int dp_report_send(
  const dp_report_session *session,
  dp_report_reason reason,
  const char *server_url,
  const char *app_token,
  const char *reports_dir,
  dp_report_send_result *out_res
);

/**
 * Makes the page that hands the report over to `<server_url>/report/`, which has it checked and sends it, and serves
 * it (dp_net_serve_page) at `out_url`, for the player's browser to be opened there. Returns 1 on success.
 */
int dp_report_hand_over(
  const dp_report_session *session,
  dp_report_reason reason,
  const char *server_url,
  char *out_url,
  size_t out_url_size,
  char *err,
  size_t err_size
);

#ifdef __cplusplus
}
#endif

#endif
