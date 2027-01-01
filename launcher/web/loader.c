/*
 * The loader in a browser (loader.h): a module is a game of the site's, named by its file as on a computer. There's no
 * signature to check, as the game comes from where this launcher did.
 *
 * SPDX-License-Identifier: MIT
 */

#include "loader.h"
#include "game.h"

#include <stdio.h>
#include <string.h>

int dp_loader_open_with_policy(const char *path, const dp_verify_policy *policy, dp_loaded_module *out, char *error_buf, size_t error_size) {
  (void)policy;
  if (out) memset(out, 0, sizeof *out);
  const char *name = path ? strrchr(path, '/') : NULL;
  name = name ? name + 1 : path;
  const char *dot = name ? strchr(name, '.') : NULL;
  size_t len = dot ? (size_t)(dot - name) : name ? strlen(name) : 0u;
  for (const web_game *g = web_games; out && g->id; g++) {
    if (strlen(g->id) != len || strncmp(g->id, name, len) != 0) continue;
    if (!g->describe(DP_MODULE_ABI_VERSION, &out->module_abi_version, &out->api)) break;
    out->handle = (void *)g;
    out->draw_list_fn = g->draw_list;
    out->set_view_fn = g->set_view;
    out->extras_supported_fn = g->extras_supported;
    out->rumble_fn = g->rumble;
    out->state_fn = g->state;
    out->state_restored_fn = g->state_restored;
    web_game_choose(g->id);
    return 1;
  }
  if (error_buf && error_size) snprintf(error_buf, error_size, "This game isn't on the site.");
  return 0;
}

int dp_loader_open(const char *path, dp_loaded_module *out, char *error_buf, size_t error_size) {
  return dp_loader_open_with_policy(path, NULL, out, error_buf, error_size);
}

void dp_loader_close(dp_loaded_module *mod) {
  if (!mod) return;
  if (mod->api && mod->api->shutdown) mod->api->shutdown();
  memset(mod, 0, sizeof *mod);
}
