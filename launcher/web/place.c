/*
 * The page's address follows the player through the launcher (place.h), and a sign-in goes through the site this page is
 * of: the launcher shows a code, as it does where it can open no browser, and opens the page that takes it.
 *
 * SPDX-License-Identifier: MIT
 */

#include "place.h"
#include "sync.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

__attribute__((import_module("page"), import_name("place"))) extern void web_place(const char *place);
__attribute__((constructor)) static void start(void) { dp_place_on(web_place); }

/** In the place of dp_sync_begin_loopback for the screens (build.mjs): a page can't wait for another program's call. */
int web_sync_begin(dp_sync_flow *flow, const char *server_url, char *err, size_t err_size) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  if (!dp_sync_begin_device(flow, server_url, (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000, err, err_size)) return 0;
  size_t used = strlen(flow->open_url);
  snprintf(flow->open_url + used, sizeof flow->open_url - used, "#%s", flow->user_code);
  return 1;
}
