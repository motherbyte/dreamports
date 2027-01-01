/*
 * What the launcher's Get screen finds on the site, in the place of downloads.c's searches for the screens (build.mjs):
 * every game the site has is already here, as new as the page, and so is the launcher, so nothing is ever searched for,
 * downloaded or out of date.
 *
 * SPDX-License-Identifier: MIT
 */

#include "catalog.h"
#include "downloads.h"
#include "game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int web_fetch_manifest_ex(const char *sources, const dp_verify_policy *policy, dp_download_list *out, volatile int *cancel,
                          dp_downloads_progress_fn on_progress, void *userdata, char *err, size_t err_size) {
  (void)sources; (void)policy; (void)cancel; (void)on_progress; (void)userdata; (void)err; (void)err_size;
  memset(out, 0, sizeof *out);
  for (const web_game *g = web_games; g->id && out->count < DP_DOWNLOADS_MAX; g++) {
    uint32_t version = 0u;
    const dp_module_api *api = NULL;
    if (!g->describe(DP_MODULE_ABI_VERSION, &version, &api) || !api) continue;
    const dp_module_info *info = api->info();
    dp_download_item *item = &out->items[out->count++];
    snprintf(item->game_id, sizeof item->game_id, "%s", g->id);
    snprintf(item->title, sizeof item->title, "%s", info->title);
    snprintf(item->platform, sizeof item->platform, "%s", info->console_name);
    snprintf(item->filename, sizeof item->filename, "%s.so", g->id);
    item->abi_version = version;
    item->state = DP_DL_STATE_INSTALLED;
  }
  out->launcher.present = 1;
  snprintf(out->launcher.version, sizeof out->launcher.version, "%s", DP_LAUNCHER_VERSION);
  out->launcher.state = DP_DL_STATE_INSTALLED;
  snprintf(out->source_url, sizeof out->source_url, "https://dreamports.net");
  return 1;
}

int web_fetch_manifest(const char *sources, const dp_verify_policy *policy, dp_download_list *out, char *err, size_t err_size) {
  return web_fetch_manifest_ex(sources, policy, out, NULL, NULL, NULL, err, err_size);
}

void web_compare_installed(dp_download_list *list, const char *modules_dir) { (void)list; (void)modules_dir; }

int web_check_updates(const char *profile_dir, const char *sources, const char *modules_dir, const char *current, const dp_verify_policy *policy,
                      uint64_t now_ms, int force, volatile int *cancel, dp_update_check_result *out, dp_download_list *out_list, char *err, size_t err_size) {
  (void)profile_dir; (void)modules_dir; (void)current; (void)force;
  if (out) {
    memset(out, 0, sizeof *out);
    out->checked_at_ms = now_ms;
  }
  return out_list ? web_fetch_manifest_ex(sources, policy, out_list, cancel, NULL, NULL, err, err_size) : 1;
}

int web_install_game_ex(const dp_download_item *item, const char *modules_dir, const dp_verify_policy *policy, volatile int *cancel,
                        dp_downloads_progress_fn on_progress, void *userdata, char *err, size_t err_size) {
  (void)item; (void)modules_dir; (void)policy; (void)cancel; (void)on_progress; (void)userdata; (void)err; (void)err_size;
  return 1;
}
int web_install_game(const dp_download_item *item, const char *modules_dir, const dp_verify_policy *policy, char *err, size_t err_size) {
  return web_install_game_ex(item, modules_dir, policy, NULL, NULL, NULL, err, err_size);
}
