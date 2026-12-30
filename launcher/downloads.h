/*
 * Account-free, forge-independent signed module downloader for Dreamports.
 * Verifies manifest and module Ed25519 signatures BEFORE installing into
 * <profile>/modules/. Pure C11, MIT licensed, zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_DOWNLOADS_H
#define DREAMPORTS_LAUNCHER_DOWNLOADS_H

#include <stddef.h>
#include <stdint.h>
#include "verify.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_DOWNLOADS_MAX 128u
#define DP_VERIFY_MAX_ENTRY_BYTES (256u * 1024u)
#define DP_VERIFY_MAX_PREVIEW_BYTES (4u * 1024u * 1024u)
#define DP_VERIFY_MAX_PROOF_BYTES (256u * 1024u)

typedef enum dp_dl_state {
  DP_DL_STATE_AVAILABLE = 0,
  DP_DL_STATE_INSTALLED = 1,
  DP_DL_STATE_UPDATE = 2
} dp_dl_state;

typedef struct dp_download_asset {
  int present;
  char filename[128];
  char url[512];
  char alt_url[512];
  uint64_t size_bytes;
  char sha256[65];
} dp_download_asset;

typedef struct dp_download_item {
  char game_id[80];
  char title[256];
  char platform[128];
  char year[32];
  char developer[256];
  char summary[512];
  char glow[32];
  char target[32];
  uint32_t abi_version;
  char filename[128];
  /* where the file and its signature are, at the source that served the list: an address, or a path in a folder */
  char url[512];
  char sig_url[512];
  /* where the signed list itself says they are, tried when a web source does not have them */
  char alt_url[512];
  char alt_sig_url[512];
  uint64_t size_bytes;
  char sha256[65];
  dp_download_asset entry_asset;
  dp_download_asset preview_asset;
  dp_download_asset proof_asset;
  dp_dl_state state;
} dp_download_item;

typedef struct dp_launcher_release {
  int present;
  char version[32];
  char target[32];
  char filename[128];
  /* where the file and its signature are, at the source that served the list */
  char url[512];
  char sig_url[512];
  /* where the signed list itself says they are, tried when a web source does not have them */
  char alt_url[512];
  char alt_sig_url[512];
  uint64_t size_bytes;
  char sha256[65];
  dp_dl_state state;
} dp_launcher_release;

typedef struct dp_download_list {
  dp_download_item items[DP_DOWNLOADS_MAX];
  uint32_t count;
  dp_launcher_release launcher;
  uint64_t manifest_serial;
  char generated_at[40];
  uint32_t skipped_older_sources;
  /* the source that served the list: a web address or a folder */
  char source_url[512];
  /* a source passed over on the way, and why; empty when none was */
  char warning[1024];
  /* the original configured source string (e.g. rad:<rid> or URL/folder) that produced this list */
  char configured_source[512];
} dp_download_list;

/** Optional progress callback for manifest fetch, module install, and launcher update operations. */
typedef void (*dp_downloads_progress_fn)(
  uint64_t done_bytes,
  uint64_t total_bytes,
  const char *phase,
  void *userdata
);

/* How many sources one search tries, and the built-in ones tried when the player has given none. */
#define DP_DOWNLOADS_MAX_SOURCES 8
#define DP_DOWNLOADS_DEFAULT_RADICLE_SEEDS \
  "https://iris.radicle.xyz\n" \
  "https://seed.radicle.garden"
#define DP_DOWNLOADS_DEFAULT_SOURCES \
  "https://github.com/motherbyte/dreamports/releases/latest/download\n" \
  "https://codeberg.org/dreamports/dreamports/releases/latest/download\n" \
  "rad:z4RM3Dzp3YbfKwRXg2Y98cVrXn13P\n" \
  "https://dreamports.net/releases"

/**
 * Resolves a Radicle repository + optional ref + optional subpath against a `radicle-httpd` v1 seed
 * (`https://...` or loopback `http://...`) to a `<seed>/raw/<rid>/<sha-or-head>[/<subpath>]` release base URL.
 * When `ref_opt` is NULL/empty, looks for the `releases` branch and falls back to repository HEAD.
 * Returns 1 on success, or 0 with `err` populated.
 */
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
);

/** Validates `game_id` (`^[a-z0-9][a-z0-9-]{0,63}$`). */
int dp_downloads_valid_game_id(const char *s);

/** Validates `filename` (`^[a-z0-9][a-z0-9-]{0,63}\.(so|dylib|dll)$`, zero traversal). */
int dp_downloads_valid_filename(const char *s);

/** Validates a semantic version string such as `0.1.0` or `0.2.0-rc1` (1..31 chars). */
int dp_downloads_valid_version(const char *s);

/** Compares two validated version strings like `0.1.0` and `0.2.0`. Returns -1, 0, or 1. */
int dp_downloads_compare_versions(const char *a, const char *b);

/**
 * Compares freshness of two verified manifest lists (`serial` first, then UTC `generated_at`).
 * Returns > 0 when `a` is newer than `b`, < 0 when `a` is older than `b`, or 0 on tie.
 */
int dp_downloads_compare_manifests(const dp_download_list *a, const dp_download_list *b);

/** Validates a launcher binary/package filename (`[A-Za-z0-9._-]`, no path traversal, no shared lib suffix). */
int dp_downloads_valid_launcher_filename(const char *s);

/** Resolves the running launcher executable path (`APPIMAGE` on Linux if set, OS self-path, or `argv0`). */
int dp_downloads_current_exe_path(const char *argv0, char *out_path, size_t out_size);

/**
 * Reads `modules-manifest.json` + `.sig` without any account/cookies/tokens from the first source that has
 * a list signed by the release key, verifies the Ed25519 signature BEFORE parsing JSON, validates every entry,
 * and populates `out` with games matching `policy->target_triple` and `DP_MODULE_ABI_VERSION`.
 *
 * `sources_opt` is the player's sources, one to a line, in the order to try them: each a release base URL or
 * a folder holding the same files (`dp_profile_normalize_source`). NULL, empty or the old default address
 * tries `DP_DOWNLOADS_DEFAULT_SOURCES`. No source counts for more than another: a source that can't be
 * reached, has no list, or has one that is not signed by the release key is passed over for the next, and the
 * last kind is named in `out->warning`. Each game's `url` and `sig_url` are set to the source that served the
 * list, with the addresses inside the list kept as `alt_url` and `alt_sig_url`.
 */
int dp_downloads_fetch_manifest(
  const char *sources_opt,
  const dp_verify_policy *policy,
  dp_download_list *out,
  char *err,
  size_t err_size
);

/** Like `dp_downloads_fetch_manifest`, with cooperative cancellation and progress reporting. */
int dp_downloads_fetch_manifest_ex(
  const char *sources_opt,
  const dp_verify_policy *policy,
  dp_download_list *out,
  volatile int *cancel_flag,
  dp_downloads_progress_fn on_progress,
  void *progress_userdata,
  char *err,
  size_t err_size
);

/**
 * Compares downloaded manifest entries against `<modules_dir>/<filename>` SHA-256
 * to classify each item as `AVAILABLE`, `INSTALLED`, or `UPDATE`.
 */
void dp_downloads_compare_installed(dp_download_list *list, const char *modules_dir);

/**
 * Reads `<item->url>` + `<item->sig_url>`, from a folder or over the web, and from `alt_url` and
 * `alt_sig_url` when `url` is a web address that does not have the file as the signed list describes it,
 * into `<modules_dir>/.staging/`,
 * verifies exact byte length, SHA-256, and Ed25519 signature against `policy->pubkey`,
 * cleans `.staging/` on any mismatch, and atomically moves `.sig`, optional `.entry.md`,
 * and module binary into `<modules_dir>/`. Returns 1 on success.
 */
int dp_downloads_install_game(
  const dp_download_item *item,
  const char *modules_dir,
  const dp_verify_policy *policy,
  char *err,
  size_t err_size
);

/** Like `dp_downloads_install_game`, with cooperative cancellation and progress reporting. */
int dp_downloads_install_game_ex(
  const dp_download_item *item,
  const char *modules_dir,
  const dp_verify_policy *policy,
  volatile int *cancel_flag,
  dp_downloads_progress_fn on_progress,
  void *progress_userdata,
  char *err,
  size_t err_size
);

/**
 * Classifies `list->launcher.state` as `DP_DL_STATE_UPDATE` (`version > current_version`)
 * or `DP_DL_STATE_INSTALLED` (`version <= current_version`). No downgrade is ever offered.
 */
void dp_downloads_compare_launcher(
  dp_download_list *list,
  const char *current_version,
  const char *current_exe_path
);

/**
 * Downloads `<rel->url>` + `<rel->sig_url>` (with web fallback to `alt_url`/`alt_sig_url`),
 * rejects any version older than `current_version`, checks exact byte length, SHA-256, and
 * `dreamports-launcher-v1` Ed25519 signature into staging beside `target_exe_path`, and
 * atomically replaces `target_exe_path` (preserving `.old` backup on Windows until next run).
 */
int dp_downloads_update_launcher(
  const dp_launcher_release *rel,
  const char *target_exe_path,
  const char *current_version,
  const dp_verify_policy *policy,
  char *err,
  size_t err_size
);

/** Like `dp_downloads_update_launcher`, with cooperative cancellation and progress reporting. */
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
);

/** Best-effort removal of `<exe_path>.old` left behind by a prior Windows self-update. */
void dp_downloads_cleanup_old_launcher(const char *exe_path);

/* --- Cached Auto-Update Check & Self-Relaunch --------------------------------------------- */

#define DP_UPDATES_TTL_MS (12ULL * 60ULL * 60ULL * 1000ULL)
#define DP_UPDATES_MAX_OUTDATED DP_DOWNLOADS_MAX

typedef struct dp_update_check_result {
  int from_cache;                /* 1 when answered from TTL cache or HTTP 304 Not Modified */
  int not_modified;              /* 1 when server returned HTTP 304 Not Modified */
  int launcher_update_available; /* 1 when a newer signed launcher version is available */
  char launcher_version[32];     /* latest signed launcher version reported by manifest */
  char outdated_game_ids[DP_UPDATES_MAX_OUTDATED][80];
  uint32_t outdated_count;
  uint64_t checked_at_ms;        /* UTC epoch ms when check/revalidation succeeded */
  uint64_t manifest_serial;
  char generated_at[40];
  char source_url[512];
  char sources_hash[65];
  char etag[128];
  char last_modified[64];
} dp_update_check_result;

/** Loads `<profile_dir>/update-cache.tsv` into `out`. Returns 1 if a valid cache entry loaded. */
int dp_downloads_load_update_cache(
  const char *profile_dir,
  dp_update_check_result *out
);

/** Atomically writes `cache` to `<profile_dir>/update-cache.tsv` with fsync. Returns 1 on success. */
int dp_downloads_save_update_cache(
  const char *profile_dir,
  const dp_update_check_result *cache,
  char *err,
  size_t err_size
);

/**
 * Checks for launcher and installed module updates using a 12-hour TTL cache in
 * `<profile_dir>/update-cache.tsv` and conditional `ETag` / `If-Modified-Since`
 * revalidation on HTTP/HTTPS sources.
 *
 * When `force_refresh == 0` and `(now_ms - cache.checked_at_ms) < DP_UPDATES_TTL_MS`
 * for the same `sources_opt` (and `out_list == NULL`), returns cached status without
 * hitting the network (`out->from_cache = 1`). Pass `now_ms == 0` for current UTC time.
 * On HTTP 304 Not Modified (when `out_list == NULL`), updates `checked_at_ms` and reuses
 * cached status (`out->from_cache = 1`, `out->not_modified = 1`). Otherwise fetches and
 * verifies the signed manifest, compares installed modules in `modules_dir` and
 * `current_version`, saves `update-cache.tsv`, and fills `out` (and optional `out_list`).
 */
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
);

/**
 * Relaunches the current launcher executable with `argv[0..argc-1]` after a self-update:
 * calls `execv()` on POSIX (replacing the process; returns 0 only on failure) and
 * `CreateProcessW()` on Windows (spawning the updated process and returning 1 so the caller
 * can exit cleanly). Returns 0 on failure.
 */
int dp_downloads_relaunch_self(int argc, char **argv);

#ifdef __cplusplus
}
#endif

#endif
