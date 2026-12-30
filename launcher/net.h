/*
 * Portable pure-C11 HTTPS client, non-blocking 127.0.0.1 loopback HTTP
 * callback listener, and PKCE crypto helpers. Zero SDL3 headers.
 *
 * Backends:
 *   Linux   - OpenSSL + POSIX sockets
 *   Android - Java HttpURLConnection/HttpsURLConnection bridge + POSIX sockets
 *   Windows - WinHTTP + Winsock2 + BCrypt
 *   macOS   - Apple SDK libcurl + POSIX sockets
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_NET_H
#define DREAMPORTS_LAUNCHER_NET_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DP_NET_MAX_RESPONSE_BYTES (2u * 1024u * 1024u)
#define DP_NET_MAX_DOWNLOAD_BYTES (64u * 1024u * 1024u)
#define DP_NET_MAX_REDIRECTS 5
#define DP_NET_DEFAULT_TIMEOUT_MS 10000

/** Optional byte-progress callback for HTTP responses (`total` is 0 when Content-Length is unknown). */
typedef void (*dp_http_progress_fn)(uint64_t done, uint64_t total, void *userdata);

typedef struct dp_http_req {
  const char *method;        /* "GET" or "POST" */
  const char *server_url;    /* Normalized/validated origin ("https://..." or loopback "http://...") */
  const char *path_query;    /* Path + optional query starting with '/' */
  const char *bearer_token;  /* Optional bearer token sent only via Authorization header */
  const char *json_body;     /* Optional request payload bytes */
  size_t body_len;           /* Payload byte length (0 if empty or GET) */
  int timeout_ms;            /* <= 0 selects DP_NET_DEFAULT_TIMEOUT_MS */
  int max_redirects;         /* 0 = never follow redirects; >0 allowed ONLY for unauthenticated GET */
  size_t max_response_bytes; /* 0 = DP_NET_MAX_RESPONSE_BYTES; max DP_NET_MAX_DOWNLOAD_BYTES */
  const char *accept;        /* Optional Accept header (defaults to "application/json") */
  volatile int *cancel_flag; /* Optional cooperative cancel pointer (non-zero cancels transfer) */
  dp_http_progress_fn on_progress; /* Optional transfer progress callback */
  void *progress_userdata;   /* Optional opaque pointer passed to on_progress */
  int idle_timeout_ms;       /* > 0 enables per-stall timeout for large downloads alongside timeout_ms cap */
} dp_http_req;

typedef struct dp_http_res {
  int status_code;
  char *body;               /* Heap-allocated NUL-terminated response body; free with dp_http_res_free */
  size_t body_len;
} dp_http_res;

typedef struct dp_loopback_server dp_loopback_server;

/** Fills `out[0..len-1]` with OS CSPRNG bytes. Returns 1 on success. */
int dp_net_random_bytes(uint8_t *out, size_t len);

/** Computes SHA-256 digest of `data[0..len-1]` into `out_digest[32]`. */
void dp_net_sha256(const void *data, size_t len, uint8_t out_digest[32]);

/** Encodes `in[0..len-1]` as unpadded base64url into `out`. Returns encoded length (excluding NUL), or 0 on overflow. */
size_t dp_net_base64url_encode(const uint8_t *in, size_t len, char *out, size_t out_size);

/** Percent-encodes `in` using RFC 3986 unreserved characters. Returns 1 on success. */
int dp_net_url_encode(const char *in, char *out, size_t out_size);

/** Constant-time NUL-terminated string comparison. Returns 1 if equal, 0 otherwise. */
int dp_net_consttime_eq(const char *a, const char *b);

/**
 * Resolves and validates a `Location` redirect target cleanly against `prev_origin` and `prev_path`.
 * Strictly refuses HTTPS -> HTTP downgrades, non-loopback HTTP, and non-HTTP schemes.
 * Returns 1 and writes normalized `out_origin` + `out_path`, or 0 with `err` populated.
 */
int dp_net_resolve_redirect(
  const char *prev_origin,
  const char *prev_path,
  const char *location,
  char *out_origin,
  size_t origin_sz,
  char *out_path,
  size_t path_sz,
  char *err,
  size_t err_size
);

/**
 * Performs an HTTPS (or loopback HTTP) request.
 * Follows up to `min(req->max_redirects, DP_NET_MAX_REDIRECTS)` safe redirects ONLY
 * when `method == "GET"` and `bearer_token == NULL`.
 * Returns 1 when an HTTP response status & body were received (even 4xx/5xx),
 * or 0 on validation, TLS, redirect downgrade, timeout, or transport failure.
 */
int dp_http_request(const dp_http_req *req, dp_http_res *res, char *err, size_t err_size);

/** Releases heap memory owned by `res`. */
void dp_http_res_free(dp_http_res *res);

/**
 * Starts a non-blocking TCP listener bound to 127.0.0.1:0 (ephemeral port).
 * Returns listener handle and writes `*out_port`, or NULL on failure.
 */
dp_loopback_server *dp_loopback_start(uint16_t *out_port, char *err, size_t err_size);

/**
 * Polls for the browser callback request `GET /callback?...`.
 * Returns:
 *   0  still waiting (no /callback yet)
 *   1  received `code` and `state` (listener closed automatically)
 *  -1  received `error` or invalid /callback (listener closed automatically; `out_error` set)
 */
int dp_loopback_poll(
  dp_loopback_server *srv,
  char *out_code,
  size_t code_sz,
  char *out_state,
  size_t state_sz,
  char *out_error,
  size_t err_sz
);

/** Closes and frees `srv` cleanly (safe with NULL). */
void dp_loopback_close(dp_loopback_server *srv);

/**
 * Serves `page`, `len` bytes of HTML copied here, to the browser that's about to be opened at `out_url`: an address of
 * 127.0.0.1 with a word in it nobody can guess. A thread of its own answers for two minutes at most, as a browser
 * takes seconds to start and a phone stops the rest of the app once the browser is in front. One page at a time:
 * another takes its place. Returns 1 on success.
 */
int dp_net_serve_page(const char *page, size_t len, char *out_url, size_t out_url_size, char *err, size_t err_size);

/**
 * Stops serving the page, once a browser has it or `wait_ms` have passed. Returns 1 when a browser has it, or when
 * there was none to serve. Call it before the program ends.
 */
int dp_net_serve_end(int wait_ms);

/** Milliseconds on a clock that only goes forward, for measuring a wait: a nap can last much longer than was asked. */
uint64_t dp_net_clock_ms(void);

/** Rests for `ms` milliseconds, or for as long as the system makes of them. */
void dp_net_rest_ms(int ms);

/**
 * Platform HTTPS transport callback (used on Android via JNI HttpsURLConnection
 * so `net.c` keeps zero SDL3/JNI header dependencies and remains unit-testable).
 * Receives the full target URL (for example `"https://host:port/path"`), request
 * details, response limits, and buffers for redirect `Location` and errors.
 * Returns 1 on HTTP response received (`res->status_code` + heap-allocated `res->body`),
 * or 0 on transport/TLS/size error.
 */
typedef int (*dp_net_android_http_fn)(
  const dp_http_req *req,
  const char *full_url,
  size_t max_resp,
  dp_http_res *res,
  char *out_location,
  size_t loc_size,
  char *err,
  size_t err_size
);

/** Registers (or clears with NULL) the Android HTTPS transport callback cleanly. */
void dp_net_set_android_http_fn(dp_net_android_http_fn fn);

#ifdef __cplusplus
}
#endif

#endif
