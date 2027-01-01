/*
 * Where in the launcher the player is, for a window that has an address to show it in: a browser's. A place is
 * "" for the row of games, "make" for the Make row, "game/<id>" and "make/<id>" for a game's pages, "achievements/<id>",
 * "settings", "about", "profile", or "playing/<id>". The launcher opens at one with --open.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_PLACE_H
#define DREAMPORTS_LAUNCHER_PLACE_H

typedef void (*dp_place_fn)(const char *place);
/** Has `fn` told of each place as the player comes to it. */
void dp_place_on(dp_place_fn fn);
#endif
