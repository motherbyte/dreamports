/*
 * A game in a browser, as host-module.c is one on a computer: each of the few functions the host calls a game by
 * (kit/c/host.h) goes to the game's own WebAssembly, which the page holds (games.js). The game keeps its own memory, so
 * what it gives is copied here, and what it's given is put there before it's next called.
 *
 * SPDX-License-Identifier: MIT
 */

#include "host-module.h"
#include "kit/c/host.h"
#include "page.h"
#include "game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GAME(name) __attribute__((import_module("game"), import_name(#name)))
/** Gets the game's module and makes it ready, waiting for it: 1, or 0 with why in the page's words. */
GAME(load) extern int web_game_load(const char *id);
GAME(free) extern void web_game_free(void);
/** Whether the game has a function of this name. */
GAME(has) extern int web_game_has(const char *name);
/** Calls it, with as many of the four numbers as it takes. `*stopped` is 1 when the game stopped in it. */
GAME(call) extern int web_game_call(const char *name, int a, int b, int c, int d, int *stopped);
GAME(why) extern void web_game_why(char *out, int cap);
GAME(size) extern uint32_t web_game_size(void);
/** Copies between the game's memory and this one: 0 when the game's doesn't reach that far. */
GAME(get) extern int web_game_get(uint32_t at, void *to, uint32_t size);
GAME(put) extern int web_game_put(uint32_t at, const void *from, uint32_t size);
/** Compact writable snapshot of the game's memory (skips sparse console gaps and read-only ROM copies). */
GAME(state_size) extern uint32_t web_game_state_size(void);
GAME(state_get) extern uint32_t web_game_state_get(void *to, uint32_t cap);
GAME(state_put) extern int web_game_state_put(const void *from, uint32_t size);

static char wanted[64];
static enum { WAITING, RUNNING, STOPPED } state;

/* what the game is to be given, kept here until it's next called */
static uint8_t *given;
static uint32_t given_at, given_size;

static void stop(const char *what) {
  char why[512];
  state = STOPPED;
  why[0] = '\0';
  web_game_why(why, (int)sizeof why);
  kit_host_said(what ? what : why[0] ? why : "The game stopped", "", 0);
}

void web_game_choose(const char *id) { snprintf(wanted, sizeof wanted, "%s", id); }

static int ready(void) {
  if (state != WAITING) return state == RUNNING;
  if (!web_game_load(wanted)) {
    stop(NULL);
    return 0;
  }
  state = RUNNING;
  return 1;
}

static void hand_over(void) {
  if (!given) return;
  if (state == RUNNING && !web_game_put(given_at, given, given_size)) stop("The game gave no room for what it asked for");
  free(given);
  given = NULL;
}
static uint8_t *room(uint32_t at, uint32_t size) {
  given = (uint8_t *)malloc(size ? size : 1u);
  given_at = at;
  given_size = size;
  return given;
}

static int call(const char *name, int a, int b, int c, int d) {
  if (!ready()) return 0;
  hand_over();
  if (state != RUNNING) return 0;
  int stopped = 0;
  int said = web_game_call(name, a, b, c, d, &stopped);
  if (stopped) {
    stop(NULL);
    return 0;
  }
  return said;
}
static int has(const char *name) { return ready() && web_game_has(name); }
static int call_if(const char *name, int a, int b, int c, int d) { return has(name) ? call(name, a, b, c, d) : 0; }

/* a copy of `size` of the game's bytes, which stays until the same is asked for again */
typedef struct { uint8_t *bytes; uint32_t cap; } copy;
static uint8_t *take(copy *into, uint32_t at, uint32_t size) {
  if (size > into->cap) {
    uint8_t *grown = (uint8_t *)realloc(into->bytes, size);
    if (!grown) return NULL;
    into->bytes = grown;
    into->cap = size;
  }
  if (!web_game_get(at, into->bytes, size)) {
    stop("The game stopped: out of bounds memory access");
    return NULL;
  }
  return into->bytes;
}

int kit_module_stopped(void) { return state == STOPPED; }

static copy picture, sound, list, kept;
static uint32_t kept_size;
static void let_go(copy *c) {
  free(c->bytes);
  c->bytes = NULL;
  c->cap = 0u;
}
void kit_module_shutdown(void) {
  free(given);
  given = NULL;
  let_go(&picture);
  let_go(&sound);
  let_go(&list);
  let_go(&kept);
  kept_size = 0u;
  if (state != WAITING) web_game_free();
  state = WAITING;
}

/* between two frames all a game is lies in its writable memory: compact slices skip sparse gaps and ROM copies */
int kit_module_state(kit_module_part *parts, int most) {
  if (state == WAITING || most < 1) return 0;
  uint32_t size = web_game_state_size();
  hand_over();
  if (size > kept.cap) {
    uint8_t *grown = (uint8_t *)realloc(kept.bytes, size);
    if (!grown) return 0;
    kept.bytes = grown;
    kept.cap = size;
  }
  kept_size = web_game_state_get(kept.bytes, size);
  if (!kept_size) return 0;
  parts[0].bytes = kept.bytes;
  parts[0].size = kept_size;
  return 1;
}
void kit_module_state_back(void) {
  if (state == WAITING || !kept.bytes || !kept_size) return;
  (void)web_game_state_put(kept.bytes, kept_size);
  state = RUNNING;
}

/* ---- what the game asks of its host, called by the page while the game runs ---- */
__attribute__((export_name("web_save_read"))) void web_save_read(uint32_t at, uint32_t size) {
  uint8_t *bytes = (uint8_t *)malloc(size ? size : 1u);
  if (!bytes || !web_game_get(at, bytes, size)) { free(bytes); return; }
  host_save_read(bytes, size);
  (void)web_game_put(at, bytes, size);
  free(bytes);
}
__attribute__((export_name("web_save_write"))) void web_save_write(uint32_t at, uint32_t size) {
  uint8_t *bytes = (uint8_t *)malloc(size ? size : 1u);
  if (bytes && web_game_get(at, bytes, size)) host_save_write(bytes, size);
  free(bytes);
}
__attribute__((export_name("web_unlock"))) void web_unlock(uint32_t at, uint32_t size) {
  char id[64];
  if (size <= sizeof id && web_game_get(at, id, size)) host_unlock(id, size);
}
__attribute__((export_name("web_optional_size"))) uint32_t web_optional_size(uint32_t slot) { return host_optional_size(slot); }
__attribute__((export_name("web_optional_read"))) uint32_t web_optional_read(uint32_t slot, uint32_t offset, uint32_t at, uint32_t size) {
  uint8_t *bytes = (uint8_t *)malloc(size ? size : 1u);
  uint32_t got = bytes ? host_optional_read(slot, offset, bytes, size) : 0u;
  if (got && !web_game_put(at, bytes, got)) got = 0u;
  free(bytes);
  return got;
}

/* ---- what the host calls a game by ---- */
uint8_t *dp_rom(uint32_t size) {
  uint32_t at = (uint32_t)call("dp_rom", (int)size, 0, 0, 0);
  return state == RUNNING ? room(at, size) : NULL;
}
char *dp_start_point(uint32_t size) {
  uint32_t at = (uint32_t)call("dp_start_point", (int)size, 0, 0, 0);
  return state == RUNNING ? (char *)room(at, size) : NULL;
}
void dp_start(void) { (void)call("dp_start", 0, 0, 0, 0); }
void dp_step(uint32_t buttons) { (void)call("dp_step", (int)buttons, 0, 0, 0); }
int dp_width(void) { return call("dp_width", 0, 0, 0, 0); }
int dp_height(void) { return call("dp_height", 0, 0, 0, 0); }
uint32_t *dp_draw(void) {
  uint32_t at = (uint32_t)call("dp_draw", 0, 0, 0, 0);
  uint32_t size = (uint32_t)dp_width() * (uint32_t)dp_height() * 4u;
  return state == RUNNING ? (uint32_t *)(void *)take(&picture, at, size) : NULL;
}
int dp_sound_render_max(void) { return call("dp_sound_render_max", 0, 0, 0, 0); }
float *dp_sound_render(int count) {
  uint32_t at = (uint32_t)call("dp_sound_render", count, 0, 0, 0);
  uint32_t size = (uint32_t)dp_sound_render_max() * 2u * (uint32_t)sizeof(float);
  return state == RUNNING ? (float *)(void *)take(&sound, at, size) : NULL;
}
void dp_touch(int x, int y, int down) { (void)call_if("dp_touch", x, y, down, 0); }
void dp_vblank_keys(uint32_t keys) { (void)call("dp_vblank_keys", (int)keys, 0, 0, 0); }
void dp_sound_output(int rate, int raw) { (void)call("dp_sound_output", rate, raw, 0, 0); }
void dp_extra_set(uint32_t index, int32_t enabled) { (void)call_if("dp_extra_set", (int)index, enabled, 0, 0); }
int dp_has_extra_set(void) { return has("dp_extra_set"); }
int dp_view_set(int width, int height) { return call_if("dp_view_set", width, height, 0, 0) != 0; }
int kit_frame_paused(void) { return call_if("dp_paused", 0, 0, 0, 0) != 0; }
uint32_t dp_rumble(void) { return (uint32_t)call_if("dp_rumble", 0, 0, 0, 0); }
int kit_module_has_rumble(void) { return has("dp_rumble"); }

int kit_module_has_draw_list(void) { return has("dp_draw_list"); }
uint32_t dp_draw_list(void) { return (uint32_t)call_if("dp_draw_list", 0, 0, 0, 0); }
uint32_t dp_draw_list_count(void) { return (uint32_t)call_if("dp_draw_list_count", 0, 0, 0, 0); }
uint32_t dp_draw_list_size(void) { return has("dp_draw_list_size") ? (uint32_t)call("dp_draw_list_size", 0, 0, 0, 0) : 0xFFFFFFFFu; }
const uint8_t *dp_draw_list_bytes(void) {
  uint32_t size = dp_draw_list_size();
  if (size == 0xFFFFFFFFu) return NULL;
  uint32_t at = (uint32_t)call("dp_draw_list_bytes", 0, 0, 0, 0);
  return state == RUNNING ? take(&list, at, size) : NULL;
}

static uint32_t sector = 2352u;
void dp_disc(int kind, uint32_t count, uint32_t second_layer) {
  sector = kind == 1 ? 2352u : 2048u;
  (void)call("dp_disc", kind, (int)count, (int)second_layer, 0);
}
/* five numbers where the page's call takes four: the first two are small, and games.js parts them again */
void dp_disc_track(int number, int type, uint32_t first, uint32_t pregap, uint32_t count) {
  (void)call("dp_disc_track", number << 8 | type, (int)first, (int)pregap, (int)count);
}
uint32_t dp_disc_wanted(void) { return (uint32_t)call("dp_disc_wanted", 0, 0, 0, 0); }
uint32_t dp_disc_wanted_lba(void) { return (uint32_t)call("dp_disc_wanted_lba", 0, 0, 0, 0); }
uint8_t *dp_disc_buffer(void) {
  uint32_t size = dp_disc_wanted() * sector;
  uint32_t at = (uint32_t)call("dp_disc_buffer", 0, 0, 0, 0);
  return state == RUNNING ? room(at, size) : NULL;
}
void dp_disc_have(void) { (void)call("dp_disc_have", 0, 0, 0, 0); }
