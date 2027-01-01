/* Which game the page is to open next (game.c, loader.c). SPDX-License-Identifier: MIT */
#ifndef DREAMPORTS_LAUNCHER_WEB_GAME_H
#define DREAMPORTS_LAUNCHER_WEB_GAME_H
void web_game_choose(const char *id);

#include "module.h"
/** A game the site has: its module's entrypoints, each built from kit/c/host-launcher.c with the game's own facts. */
typedef struct web_game {
  const char *id;
  dp_module_describe_fn describe;
  int (*draw_list)(dp_draw_list_view *out_view);
  int (*set_view)(int width, int height);
  int (*extras_supported)(void);
  int (*rumble)(uint8_t *out_small, uint8_t *out_large);
  int (*state)(dp_state_part *out_parts, int max_parts);
  void (*state_restored)(void);
} web_game;
/** They're made by the build (build.mjs), and end with one that has no id. */
extern const web_game web_games[];
#endif
