/*
 * Draws a menu's list (canvas.h) with SDL3's renderer, on the graphics card. For host/sdl3.c alone.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_HOST_SDL3_CANVAS_H
#define DREAMPORTS_LAUNCHER_HOST_SDL3_CANVAS_H

#include <SDL3/SDL.h>

#include "../canvas.h"

typedef struct dp_sdl_canvas dp_sdl_canvas;

/** Draws the open list into a texture of its own size and returns it, or NULL when there is no list or it can't be
 *  drawn whole. `*canvas` is made as it's first needed. The texture is the canvas's, and lasts until the next one. */
SDL_Texture *dp_sdl_canvas_draw(dp_sdl_canvas **canvas, SDL_Renderer *renderer);

/** The graphics card has lost what was in its memory: everything is made again as it's next drawn. */
void dp_sdl_canvas_lost(dp_sdl_canvas *canvas);

/** Frees it all, before the renderer goes. */
void dp_sdl_canvas_free(dp_sdl_canvas **canvas);

#endif
