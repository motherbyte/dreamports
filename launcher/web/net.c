/*
 * Requests in a browser: the page makes them, and the launcher waits for the answer (net.h). It goes in where Android's
 * own requests do, so net.c's checks of addresses, sizes and redirects stand as they are.
 *
 * SPDX-License-Identifier: MIT
 */

#include "net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** Makes a request and waits for its end: the answer's number, or 0 when there was none, with its size in `*size`. */
__attribute__((import_module("page"), import_name("fetch")))
extern int web_fetch(const char *method, const char *url, const char *token, const char *accept, const void *body, int body_size,
                     int timeout_ms, int most, int *size);
/** And the answer itself. */
__attribute__((import_module("page"), import_name("fetched")))
extern void web_fetched(void *out, int size);

static int web_http(const dp_http_req *req, const char *full_url, size_t most, dp_http_res *res, char *location,
                    size_t location_size, char *err, size_t err_size) {
  (void)location;
  (void)location_size;
  int size = 0;
  int status = web_fetch(req->method, full_url, req->bearer_token ? req->bearer_token : "", req->accept ? req->accept : "application/json",
                         req->json_body, (int)req->body_len, req->timeout_ms > 0 ? req->timeout_ms : DP_NET_DEFAULT_TIMEOUT_MS,
                         (int)most, &size);
  if (!status) {
    snprintf(err, err_size, "%s", size < 0 ? "The answer was too large." : "Could not reach the server.");
    return 0;
  }
  res->body = (char *)malloc((size_t)size + 1u);
  if (!res->body) {
    snprintf(err, err_size, "Out of memory reading the answer.");
    return 0;
  }
  web_fetched(res->body, size);
  res->body[size] = '\0';
  res->body_len = (size_t)size;
  res->status_code = status;
  return 1;
}

__attribute__((constructor)) static void start(void) { dp_net_set_android_http_fn(web_http); }
