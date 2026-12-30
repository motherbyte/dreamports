/*
 * Remappable per-console keyboard and controller bindings for the Dreamports
 * native launcher. Zero SDL3 dependencies; MIT licensed.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_CONTROLS_H
#define DREAMPORTS_LAUNCHER_CONTROLS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DP_CONTROLS_MAX_BUTTONS 32u
#define DP_CONTROLS_MAX_OVERRIDES 512u
#define DP_CONTROLS_MAX_PORTS 4

/** Portable symbolic keyboard codes (mapped to host scancodes only inside launcher/host/). */
typedef enum dp_key_code {
  DP_KEY_NONE = 0,
  DP_KEY_A, DP_KEY_B, DP_KEY_C, DP_KEY_D, DP_KEY_E, DP_KEY_F, DP_KEY_G,
  DP_KEY_H, DP_KEY_I, DP_KEY_J, DP_KEY_K, DP_KEY_L, DP_KEY_M, DP_KEY_N,
  DP_KEY_O, DP_KEY_P, DP_KEY_Q, DP_KEY_R, DP_KEY_S, DP_KEY_T, DP_KEY_U,
  DP_KEY_V, DP_KEY_W, DP_KEY_X, DP_KEY_Y, DP_KEY_Z,
  DP_KEY_0, DP_KEY_1, DP_KEY_2, DP_KEY_3, DP_KEY_4,
  DP_KEY_5, DP_KEY_6, DP_KEY_7, DP_KEY_8, DP_KEY_9,
  DP_KEY_UP, DP_KEY_DOWN, DP_KEY_LEFT, DP_KEY_RIGHT,
  DP_KEY_ENTER, DP_KEY_BACKSPACE, DP_KEY_SPACE, DP_KEY_TAB, DP_KEY_ESCAPE,
  DP_KEY_LSHIFT, DP_KEY_RSHIFT, DP_KEY_LCTRL, DP_KEY_RCTRL, DP_KEY_LALT, DP_KEY_RALT,
  DP_KEY_MINUS, DP_KEY_EQUALS, DP_KEY_LBRACKET, DP_KEY_RBRACKET,
  DP_KEY_SEMICOLON, DP_KEY_APOSTROPHE, DP_KEY_COMMA, DP_KEY_PERIOD,
  DP_KEY_SLASH, DP_KEY_BACKSLASH, DP_KEY_GRAVE,
  DP_KEY_F1, DP_KEY_F2, DP_KEY_F3, DP_KEY_F4, DP_KEY_F5, DP_KEY_F6,
  DP_KEY_F7, DP_KEY_F8, DP_KEY_F9, DP_KEY_F10, DP_KEY_F11, DP_KEY_F12,
  DP_KEY_KP_0, DP_KEY_KP_1, DP_KEY_KP_2, DP_KEY_KP_3, DP_KEY_KP_4,
  DP_KEY_KP_5, DP_KEY_KP_6, DP_KEY_KP_7, DP_KEY_KP_8, DP_KEY_KP_9,
  DP_KEY_KP_ENTER,
  DP_KEY_COUNT
} dp_key_code;

/** Portable symbolic Xbox-layout controller inputs (mapped only inside launcher/host/). */
typedef enum dp_pad_code {
  DP_PAD_NONE = 0,
  DP_PAD_A, DP_PAD_B, DP_PAD_X, DP_PAD_Y,
  DP_PAD_LB, DP_PAD_RB, DP_PAD_LT, DP_PAD_RT,
  DP_PAD_BACK, DP_PAD_START, DP_PAD_LS, DP_PAD_RS,
  DP_PAD_DPAD_UP, DP_PAD_DPAD_DOWN, DP_PAD_DPAD_LEFT, DP_PAD_DPAD_RIGHT,
  DP_PAD_LSTICK_UP, DP_PAD_LSTICK_DOWN, DP_PAD_LSTICK_LEFT, DP_PAD_LSTICK_RIGHT,
  DP_PAD_RSTICK_UP, DP_PAD_RSTICK_DOWN, DP_PAD_RSTICK_LEFT, DP_PAD_RSTICK_RIGHT,
  DP_PAD_COUNT
} dp_pad_code;

typedef enum dp_control_kind {
  DP_CTRL_KEY = 0,
  DP_CTRL_PAD = 1
} dp_control_kind;

typedef struct dp_control_override {
  char console_id[64];
  char button_name[64];
  int kind;
  char value_id[64];
  char game_id[80]; /* empty for console-wide default */
  int port;         /* 0..3 (0 = P1 default) */
} dp_control_override;

typedef struct dp_controls_store {
  dp_control_override entries[DP_CONTROLS_MAX_OVERRIDES];
  uint32_t count;
} dp_controls_store;

typedef struct dp_button_binding {
  char name[64];
  dp_key_code key;
  dp_key_code default_key;
  dp_pad_code pad;
  dp_pad_code default_pad;
} dp_button_binding;

typedef struct dp_console_controls {
  char console_id[64];
  char console_name[128];
  dp_button_binding buttons[DP_CONTROLS_MAX_BUTTONS];
  uint32_t button_count;
} dp_console_controls;

/** Canonical identifier stored in `<profile>/controls.tsv` for `key`. */
const char *dp_key_id(dp_key_code key);

/** Normal-capitalized display label for `key` (e.g. `Enter`, `Space`, `Left Shift`, `Arrow Up`, `Z`). */
const char *dp_key_label(dp_key_code key);

/** Parses `id` (or common short aliases) into `dp_key_code`, returning DP_KEY_NONE if unknown. */
dp_key_code dp_key_from_id(const char *id);

/** Canonical identifier stored in `<profile>/controls.tsv` for `pad`. */
const char *dp_pad_id(dp_pad_code pad);

/** Normal-capitalized display label for `pad` in Xbox style (e.g. `A`, `B`, `LB`, `LT`, `D-Pad Up`). */
const char *dp_pad_label(dp_pad_code pad);

/**
 * Controller-style-aware display label for `pad`.
 * `pad_style`: 0 = Xbox, 1 = PlayStation (Cross/Circle/Square/Triangle/L1/R1/L2/R2/Create/Options),
 * 2 = Nintendo (B/A/Y/X/L/R/ZL/ZR/-/+).
 */
const char *dp_pad_label_for(dp_pad_code pad, int pad_style);

/** Alias of dp_pad_label_for() for style-aware controller button labels. */
const char *dp_controls_pad_label_for(dp_pad_code pad, int pad_style);

/** Parses `id` into `dp_pad_code`, returning DP_PAD_NONE if unknown. */
dp_pad_code dp_pad_from_id(const char *id);

/** Formats a readable normal-capitalized label for a console button name (e.g. `START` -> `Start`). */
void dp_button_label(const char *button_name, char *out, size_t out_size);

/** Looks up built-in button list for `console_id` (matching `kit/consoles.js`). Returns NULL if unknown. */
const char *const *dp_controls_console_buttons(const char *console_id, uint32_t *out_count);

/** Looks up display name for built-in `console_id`, or returns `console_id` if unknown. */
const char *dp_controls_console_name(const char *console_id);

/** Returns the number of built-in consoles in the controls table. */
uint32_t dp_controls_console_count(void);

/** Returns the built-in console id at `index`, or NULL if out of range. */
const char *dp_controls_console_id_at(uint32_t index);

/**
 * Returns the bit index in `dp_input.buttons` for `button_name` on `console_id`.
 * Most consoles pack bits in `info->buttons` order (`fallback_index`); GBA modules
 * take hardware KEYINPUT bits (`kit/gba/c/gba.h`), which differ from UI button order.
 */
uint32_t dp_controls_button_bit(const char *console_id, const char *button_name, uint32_t fallback_index);

/** How many players `console_id`'s kit reads: 2 for the NES, 1 for every other console and when unknown. */
int dp_controls_console_players(const char *console_id);

/**
 * Combines both players' button masks for one frame: on the NES player 2's eight bits go into
 * bits 8 to 15 and player 1 keeps bits 0 to 7; every other console gets `player1_buttons` unchanged.
 */
uint32_t dp_controls_merge_player_buttons(const char *console_id, uint32_t player1_buttons, uint32_t player2_buttons);

/** Initializes an empty controls store. */
void dp_controls_store_init(dp_controls_store *store);

/** Parses raw `controls.tsv` bytes strictly into `store`, rejecting embedded NULs and invalid rows. */
int dp_controls_parse_text(dp_controls_store *store, const char *text, size_t len);

/** Loads `<profile>/controls.tsv`, ignoring missing files and leftover `.tmp` files cleanly. */
int dp_controls_load(dp_controls_store *store, const char *path, char *err, size_t err_size);

/** Atomically saves custom bindings into `<profile>/controls.tsv`, preserving unknown consoles/buttons. */
int dp_controls_save(const dp_controls_store *store, const char *path, char *err, size_t err_size);

/** Resolves defaults (plus any stored overrides in `store`) for one console/module into `out`. */
void dp_controls_resolve(
  const dp_controls_store *store,
  const char *console_id,
  const char *console_name,
  const char *const *buttons,
  uint32_t button_count,
  dp_console_controls *out
);

/**
 * Rebinds `button_index`'s keyboard key cleanly, refusing `Esc` and swapping with
 * any other button on the same console that previously used `new_key`. Updates `store`.
 */
int dp_controls_rebind_key(
  dp_controls_store *store,
  dp_console_controls *cc,
  uint32_t button_index,
  dp_key_code new_key,
  char *note,
  size_t note_size
);

/**
 * Rebinds `button_index`'s controller input cleanly, swapping with any other button
 * on the same console that previously used `new_pad`. Updates `store`.
 */
int dp_controls_rebind_pad(
  dp_controls_store *store,
  dp_console_controls *cc,
  uint32_t button_index,
  dp_pad_code new_pad,
  char *note,
  size_t note_size
);

/**
 * Style-aware variant of dp_controls_rebind_pad() formatting confirmation notes with
 * dp_pad_label_for(new_pad, pad_style) (`0` = Xbox, `1` = PlayStation, `2` = Nintendo).
 */
int dp_controls_rebind_pad_styled(
  dp_controls_store *store,
  dp_console_controls *cc,
  uint32_t button_index,
  dp_pad_code new_pad,
  int pad_style,
  char *note,
  size_t note_size
);

/** Unbinds `button_index`'s keyboard binding (sets to DP_KEY_NONE) and updates `store`. */
int dp_controls_unbind_key(
  dp_controls_store *store,
  dp_console_controls *cc,
  uint32_t button_index,
  char *note,
  size_t note_size
);

/** Unbinds `button_index`'s controller binding (sets to DP_PAD_NONE) and updates `store`. */
int dp_controls_unbind_pad(
  dp_controls_store *store,
  dp_console_controls *cc,
  uint32_t button_index,
  char *note,
  size_t note_size
);

/** Restores only `button_index`'s keyboard binding to its console default and updates `store`. */
void dp_controls_reset_key(dp_controls_store *store, dp_console_controls *cc, uint32_t button_index);

/** Restores only `button_index`'s controller binding to its console default and updates `store`. */
void dp_controls_reset_pad(dp_controls_store *store, dp_console_controls *cc, uint32_t button_index);

/** Restores one button's keyboard and controller bindings to console defaults and updates `store`. */
void dp_controls_reset_button(dp_controls_store *store, dp_console_controls *cc, uint32_t button_index);

/** Restores all buttons of `cc->console_id` back to defaults and clears its overrides from `store`. */
void dp_controls_reset_console(dp_controls_store *store, dp_console_controls *cc);

/** Clears all stored control overrides across every console. */
void dp_controls_reset_all(dp_controls_store *store);

/**
 * Resolves bindings for `(console_id, game_id, port)` (`port` 0..3), checking per-game
 * overrides first and falling back cleanly to console defaults for that port and then
 * built-in defaults. Uses built-in console buttons for `console_id`.
 */
void dp_controls_resolve_for_game(
  const dp_controls_store *store,
  const char *console_id,
  const char *game_id,
  int port,
  dp_console_controls *out
);

/**
 * Full variant of `dp_controls_resolve_for_game` accepting explicit `console_name` and
 * module button list (`buttons[0..button_count-1]`).
 */
void dp_controls_resolve_ex(
  const dp_controls_store *store,
  const char *console_id,
  const char *console_name,
  const char *const *buttons,
  uint32_t button_count,
  const char *game_id,
  int port,
  dp_console_controls *out
);

/** Per-game / per-port variant of `dp_controls_rebind_key`. */
int dp_controls_rebind_key_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index,
  dp_key_code new_key,
  char *note,
  size_t note_size
);

/** Per-game / per-port variant of `dp_controls_rebind_pad`. */
int dp_controls_rebind_pad_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index,
  dp_pad_code new_pad,
  char *note,
  size_t note_size
);

/** Per-game / per-port variant of `dp_controls_rebind_pad_styled`. */
int dp_controls_rebind_pad_styled_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index,
  dp_pad_code new_pad,
  int pad_style,
  char *note,
  size_t note_size
);

/** Per-game / per-port variant of `dp_controls_unbind_key`. */
int dp_controls_unbind_key_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index,
  char *note,
  size_t note_size
);

/** Per-game / per-port variant of `dp_controls_unbind_pad`. */
int dp_controls_unbind_pad_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index,
  char *note,
  size_t note_size
);

/** Restores `button_index`'s keyboard binding for `(game_id, port)` back to inherited default. */
void dp_controls_reset_key_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index
);

/** Restores `button_index`'s controller binding for `(game_id, port)` back to inherited default. */
void dp_controls_reset_pad_for_game(
  dp_controls_store *store,
  dp_console_controls *cc,
  const char *game_id,
  int port,
  uint32_t button_index
);

/** Clears all stored overrides for `(console_id, game_id, port)` and re-resolves `cc` if non-NULL. */
void dp_controls_reset_game(
  dp_controls_store *store,
  const char *console_id,
  const char *game_id,
  int port,
  dp_console_controls *cc
);

/** Returns 1 if `store` holds any explicit overrides for `(console_id, game_id, port)`. */
int dp_controls_has_game_overrides(
  const dp_controls_store *store,
  const char *console_id,
  const char *game_id,
  int port
);

/**
 * Controller held-direction repeat timing: 380 ms initial delay, 110 ms initial repeat step,
 * accelerating to 60 ms (~16.6 steps/s) after 6 consecutive repeats.
 */
#define DP_PAD_REPEAT_DELAY_MS 380u
#define DP_PAD_REPEAT_STEP_MS 110u
#define DP_PAD_REPEAT_FAST_MS 60u
#define DP_PAD_REPEAT_ACCEL_COUNT 6u

/**
 * Advances held controller direction repeat: fires immediately when `cur_dir` changes, then after
 * DP_PAD_REPEAT_DELAY_MS, repeating every DP_PAD_REPEAT_STEP_MS and accelerating to DP_PAD_REPEAT_FAST_MS
 * after DP_PAD_REPEAT_ACCEL_COUNT consecutive repeats. Returns the direction bit to emit or 0.
 * Note: the upper 8 bits of `*next_ms` store internal repeat state; initialize `*next_ms` to 0 or a timestamp.
 */
uint32_t dp_pad_repeat_step(uint32_t cur_dir, uint64_t now_ms, uint32_t *held_dir, uint64_t *next_ms);

/** How often the launcher repeats a rumble request while a motor is on, in milliseconds. */
#define DP_RUMBLE_REFRESH_MS 100u
/** How long each rumble request lasts, in milliseconds, so a missed stop ends by itself. */
#define DP_RUMBLE_DURATION_MS 250u

/**
 * Decides whether the launcher sends the game's motors to the controller now. `was_small` (0 or 1) and `was_large`
 * (0 to 255) are what the game asked for last, `small` and `large` what it asks for now, and `since_ms` how long ago
 * the last request was sent. Sends at once when either changes, again every DP_RUMBLE_REFRESH_MS while a motor is on,
 * and a stop once when both go to 0. Returns 1 and fills the SDL3 frequencies and duration to send, or 0 to send
 * nothing. SDL3's low frequency is the large motor and its high frequency the small one.
 */
int dp_rumble_decide(
  uint8_t was_small,
  uint8_t was_large,
  uint8_t small,
  uint8_t large,
  uint64_t since_ms,
  uint16_t *out_low_frequency,
  uint16_t *out_high_frequency,
  uint32_t *out_duration_ms
);

#ifdef __cplusplus
}
#endif

#endif
