/*
 * Player achievement sync, loopback browser sign-in, and device-code sign-in.
 * Pure C11 with zero SDL3 headers; performs zero network calls when sync is off.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_SYNC_H
#define DREAMPORTS_LAUNCHER_SYNC_H

#include <stddef.h>
#include <stdint.h>
#include "achievements.h"
#include "net.h"
#include "profile.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum dp_sync_flow_kind {
  DP_SYNC_FLOW_NONE = 0,
  DP_SYNC_FLOW_LOOPBACK = 1,
  DP_SYNC_FLOW_DEVICE = 2
} dp_sync_flow_kind;

typedef struct dp_sync_result {
  int synced;
  int pulled_count;
  int signed_out_401;
  char player_name[128];
  char message[256];
} dp_sync_result;

typedef struct dp_sync_flow {
  dp_sync_flow_kind kind;
  char server_url[256];
  char open_url[768];
  char user_code[32];
  char device_code[96];
  char pkce_verifier[96];
  char pkce_state[64];
  int poll_interval_s;
  int64_t next_poll_ms;
  int64_t expires_ms;
  dp_loopback_server *loopback;
} dp_sync_flow;

/** Returns the default platform label shown in `/profile/` for this app. */
const char *dp_sync_default_label(void);

/** Returns 1 if `auth` carries a valid token bound to normalized `server_url`. */
int dp_sync_is_signed_in_for_server(const dp_profile_auth *auth, const char *server_url);

/** Starts browser loopback PKCE sign-in, binding `127.0.0.1` and populating `flow->open_url`. */
int dp_sync_begin_loopback(dp_sync_flow *flow, const char *server_url, char *err, size_t err_size);

/**
 * Polls loopback sign-in. Returns 0 while waiting, 1 once signed in & synced,
 * or -1 on error/cancel/expiry (cleaning up `flow`).
 */
int dp_sync_poll_loopback(
  dp_sync_flow *flow,
  dp_profile *profile,
  dp_profile_auth *auth,
  dp_achievements_store *store,
  dp_sync_result *out_res,
  char *err,
  size_t err_size
);

/**
 * Non-blocking first half of loopback sign-in: checks timeout and polls `127.0.0.1`
 * for the OAuth callback without performing any network token exchange.
 * Returns 0 while waiting, 1 with verified `out_code` ready for
 * `dp_sync_finish_loopback_code()` (loopback listener closed), or -1 on error/expiry.
 */
int dp_sync_poll_loopback_code(
  dp_sync_flow *flow,
  char *out_code,
  size_t code_sz,
  char *err,
  size_t err_size
);

/**
 * Second half of loopback sign-in: exchanges `code` + PKCE verifier at `/api/app/token`
 * and runs initial achievement sync. Safe to run on a worker thread when `store->path[0] == '\0'`
 * (in-memory mode avoids touching `achievements.jsonl`, `auth.tsv`, or `settings.tsv` on disk).
 * Cleans up and zeroes `flow` before returning. Returns 1 on success, -1 on error.
 */
int dp_sync_finish_loopback_code(
  dp_sync_flow *flow,
  const char *code,
  dp_profile *profile,
  dp_profile_auth *auth,
  dp_achievements_store *store,
  dp_sync_result *out_res,
  char *err,
  size_t err_size
);

/** Starts device-code sign-in via POST /api/app/device/start, populating `user_code` and `open_url`. */
int dp_sync_begin_device(dp_sync_flow *flow, const char *server_url, int64_t now_ms, char *err, size_t err_size);

/**
 * Polls device-code sign-in non-blockingly at `now_ms`.
 * Returns 0 while waiting, 1 once approved & synced, or -1 on cancel/expiry/error.
 */
int dp_sync_poll_device(
  dp_sync_flow *flow,
  int64_t now_ms,
  dp_profile *profile,
  dp_profile_auth *auth,
  dp_achievements_store *store,
  dp_sync_result *out_res,
  char *err,
  size_t err_size
);

/** Cancels any active sign-in flow and zeroes transient secrets in RAM. */
void dp_sync_flow_cancel(dp_sync_flow *flow);

/**
 * Union-syncs local and remote achievements (`earliest timestamp wins`).
 * Performs ZERO network I/O and returns 1 when `profile->settings.sync_enabled == 0`.
 */
int dp_sync_achievements(
  dp_profile *profile,
  dp_profile_auth *auth,
  dp_achievements_store *store,
  dp_sync_result *out_res,
  char *err,
  size_t err_size
);

/*
 * Sending behind the game and the menu, which never wait for a server. A thread of its own sends, and knows only
 * the address, the sign-in and the words of each request; the calls below are all made by the launcher's thread.
 * What doesn't arrive is lost only to the server: it's in the list on this device, and goes with the next whole one.
 */

/**
 * Starts sending one unlock, which `store` already holds, and returns at once. Returns 1 when it's on its way, and 0
 * with nothing sent when syncing is off, nobody is signed in or it isn't an unlock.
 */
int dp_sync_send_unlock(
  const dp_profile *profile,
  const dp_profile_auth *auth,
  const dp_achievements_store *store,
  const char *game_id,
  const char *ach_id,
  int64_t timestamp_ms
);

/** Starts a whole sync, both ways, and returns at once; `dp_sync_take_answer` joins what comes back. Returns as above. */
int dp_sync_send_achievements(const dp_profile *profile, const dp_profile_auth *auth, const dp_achievements_store *store);

/**
 * Takes in what has been answered since the last call: joins the player's list to `store`, or forgets a sign-in the
 * site no longer takes. With syncing off, or nobody signed in, what still waited to be sent is dropped instead.
 * Never waits. Returns 1 when `store` gained something.
 */
int dp_sync_take_answer(const dp_profile *profile, dp_profile_auth *auth, dp_achievements_store *store);

/**
 * Like `dp_sync_take_answer`, and sets `*out_revoked = 1` (when non-NULL) if the server
 * rejected the session with HTTP 401 so callers can alert the player rather than clearing silently.
 */
int dp_sync_take_answer_ex(
  const dp_profile *profile,
  dp_profile_auth *auth,
  dp_achievements_store *store,
  int *out_revoked
);

/** Waits up to `wait_ms` for what is being sent. Returns 1 when nothing is, with its thread gone. */
int dp_sync_wait_sent(int wait_ms);

/** Signs out on the server (best-effort) and clears local `auth.tsv`. */
int dp_sync_sign_out(const dp_profile *profile, dp_profile_auth *auth, char *err, size_t err_size);

/**
 * Test helper: merges a raw JSON response (`{"achievements":{...}}`) into `store`.
 * Exposed cleanly for unit/fuzz testing.
 */
int dp_sync_merge_json_response(
  dp_achievements_store *store,
  const char *json,
  size_t len,
  int *out_pulled,
  char *err,
  size_t err_size
);

#ifdef __cplusplus
}
#endif

#endif
