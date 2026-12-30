/*
 * Pure-C11 Dreamports Profile and Player screens matching
 * src/components/ProfileCard.astro, src/components/PlayerCard.astro, and
 * src/scripts/profile.ts: sign-in (browser loopback and device code),
 * achievement cloud sync controls, per-game earned achievements with stars
 * and dates, local profile export/import, Get games shortcut, and public
 * player profile view. Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_PROFILE_UI_H
#define DREAMPORTS_LAUNCHER_PROFILE_UI_H

#include <stdint.h>
#include "catalog.h"
#include "mark.h"
#include "setup_ui.h"
#include "theme.h"
#include "ui_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_PROFILE_UI_WIDTH DP_SETUP_WIDTH
#define DP_PROFILE_UI_HEIGHT DP_SETUP_HEIGHT

#define DP_PLAYER_MAX_GAMES 16
#define DP_PLAYER_MAX_ACHS 64

typedef enum dp_profile_subview {
  DP_PROFILE_VIEW_OWN = 0,
  DP_PROFILE_VIEW_PLAYER = 1,
  DP_PROFILE_VIEW_SAVES = 2
} dp_profile_subview;

typedef enum dp_profile_action {
  DP_PROFILE_ACT_NONE = 0,
  DP_PROFILE_ACT_BACK = 1,
  DP_PROFILE_ACT_TOGGLE_SOUND = 2,
  DP_PROFILE_ACT_SIGN_IN_BROWSER = 3,
  DP_PROFILE_ACT_SIGN_IN_CODE = 4,
  DP_PROFILE_ACT_SYNC_TOGGLE = 5,
  DP_PROFILE_ACT_SYNC_NOW = 6,
  DP_PROFILE_ACT_SERVER_RESET = 7,
  DP_PROFILE_ACT_SIGN_OUT = 8,
  DP_PROFILE_ACT_FLOW_CANCEL = 9,
  DP_PROFILE_ACT_EXPORT = 10,
  DP_PROFILE_ACT_IMPORT = 11,
  DP_PROFILE_ACT_GET_GAMES = 12,
  DP_PROFILE_ACT_GAME_TROPHIES = 13,
  DP_PROFILE_ACT_PRIVACY = 14,
  DP_PROFILE_ACT_VIEW_PLAYER = 15,
  DP_PROFILE_ACT_OPEN_URL = 16,
  DP_PROFILE_ACT_THEME = 17,
  DP_PROFILE_ACT_SAVE_BACKUP = 18,
  DP_PROFILE_ACT_SAVE_RESTORE = 19,
  DP_PROFILE_ACT_SAVE_EXPORT = 20
} dp_profile_action;

typedef struct dp_profile_save_item {
  char game_id[128];
  char title[256];
  uint64_t sav_bytes;
  int64_t sav_mtime_ms;
  uint32_t bak_count;
  int64_t latest_bak_mtime_ms;
  uint64_t latest_bak_bytes;
} dp_profile_save_item;

typedef struct dp_profile_playtime_item {
  char game_id[128];
  uint64_t play_time_sec;
} dp_profile_playtime_item;

typedef struct dp_player_ach_item {
  char title[96];
  char description[160];
  int64_t earned_ms;
} dp_player_ach_item;

typedef struct dp_player_game_block {
  char game_id[64];
  char title[128];
  uint32_t total_count;
  uint32_t earned_count;
  dp_player_ach_item items[DP_PLAYER_MAX_ACHS];
} dp_player_game_block;

typedef struct dp_player_view {
  char name[64];
  char since[48];
  char status[256];
  int status_is_error;
  char web_url[256];
  uint32_t game_count;
  dp_player_game_block games[DP_PLAYER_MAX_GAMES];
} dp_player_view;

typedef struct dp_profile_view {
  int signed_in;
  int sync_enabled;
  const char *player_name;
  const char *server_url;
  int flow_kind; /* 0 none, 1 browser loopback, 2 device code */
  const char *flow_code;
  const char *flow_url;
  uint32_t save_count;
  uint32_t achievement_count;
  int drag_hover;
  int menu_sounds;
  int pad_connected;
  dp_ui_input_mode input_mode;
  dp_logo_pose logo_pose;
  dp_logo_colour logo_colour;
  const dp_catalog *catalog;
} dp_profile_view;

typedef struct dp_profile_ui {
  uint32_t pixels[DP_PROFILE_UI_WIDTH * DP_PROFILE_UI_HEIGHT];
  int vp_w;
  int vp_h;
  uint32_t *dyn_pixels;
  int dyn_cap;
  dp_ui_bg_cache bg_cache;
  int is_player; /* 0 = own Profile, 1 = public PlayerCard view */
  int focus;
  int focus_back;
  int scroll_px;
  int max_scroll;
  double scroll_vis;
  int last_scroll_target;
  int scroll_ticked;
  int last_content_h;
  int return_focus;
  int return_scroll;
  int return_focus_back;
  int confirm_sign_out;
  int confirm_choice;
  int keyed;
  int hover_x;
  int hover_y;
  int mouse_down;
  int last_sound;
  int selected_game_idx; /* catalog index set on DP_PROFILE_ACT_GAME_TROPHIES */
  int lookup_editing;    /* 1 while typing a player handle to inspect */
  char player_query[64];
  char open_url[512];
  char note[256];
  int note_is_error;
  int sync_session_expired;
  uint32_t sync_pending_unlocks;
  char sync_status[256];
  dp_theme_pref theme_pref;
  dp_theme_mode theme_mode;
  dp_motion_pref motion;
  dp_ui_fade_buf fade_buf;
  /* site-matching view open/close transition (0 settled, 1 opening, 2 closing, 3 closed) */
  int view_phase;
  uint32_t view_ms;
  uint32_t open_ms;
  dp_motion_pref anim_motion;
  uint32_t *underlay_pixels;
  int underlay_w;
  int underlay_h;
  /* the menu as it was drawn, with no labels behind it, so the labels fade on their own clock (.labels) */
  uint32_t *bare_pixels;
  /* how strongly the labels showed as the view began to go, for the menu to bring them back from */
  double labels_from;
  uint32_t *layer_pixels;
  int layer_cap;
  dp_ui_underlay_pics under_pics; /* the menu under the screen, for the graphics card */
  /* the screen before any of its parts is laid, so each part comes in by itself */
  uint32_t *base_pixels;
  int base_cap;
  int replacing;           /* it took another view's place (Profile and a player's page): Back stays, no menu fades */
  int title_top, title_bot; /* the title's rows among the words, to bring it in as a part of its own (.card-title) */
  /* the way in giving way to a sign-in's waiting words, or back, comes in softly over 0.2 s (pf-soft) */
  int soft_flow;           /* the sign-in state last drawn, -1 before the first frame */
  uint32_t soft_ms;        /* since it changed, plus one; 0 at rest */
  int soft_top, soft_bot;  /* the rows it stands in among the words */
  /* cached hit-boxes from latest layout (dynamically grown so large catalogs never clip) */
  int stop_count;
  int stop_cap;
  int *stop_act;
  int *stop_arg;
  int *stop_x;
  int *stop_y;
  int *stop_w;
  int *stop_h;
  int last_band_y, last_band_h;
  int last_back_x, last_back_y, last_back_w, last_back_h;
  dp_ui_status_box last_status;
  dp_profile_subview subview;
  dp_profile_save_item *save_items;
  uint32_t save_item_count;
  uint32_t save_item_cap;
  int selected_save_idx;
  char selected_save_game_id[128];
  int confirm_restore_idx;
  int confirm_restore_choice;
  dp_profile_playtime_item *playtime_items;
  uint32_t playtime_count;
  uint32_t playtime_cap;
} dp_profile_ui;

/** Initializes the Profile/Player screen cleanly. */
void dp_profile_ui_init(dp_profile_ui *ui);

/** Frees any dynamic native-resolution framebuffer and cached background on `ui`. */
void dp_profile_ui_free(dp_profile_ui *ui);

/** Sets the native viewport size (in pixels) used for rendering and hit-testing. */
void dp_profile_ui_set_viewport(dp_profile_ui *ui, int w, int h);

/** Updates the active theme preference and resolved mode. */
void dp_profile_ui_set_theme(dp_profile_ui *ui, dp_theme_pref pref, dp_theme_mode mode);

/** Sets whether keyboard/gamepad focus outlines should be shown on entry. */
void dp_profile_ui_set_keyed(dp_profile_ui *ui, int keyed);

/** Updates the active motion preference (Full vs Calm) for smooth scrolling. */
void dp_profile_ui_set_motion(dp_profile_ui *ui, dp_motion_pref motion);

/** Returns the last UI sound cue emitted by the screen (`dp_ui_sound_kind`), or -1 if none. */
int dp_profile_ui_last_sound(const dp_profile_ui *ui);

/** Sets the footer/banner status or error note shown on the Profile screen. */
void dp_profile_ui_set_note(dp_profile_ui *ui, const char *note, int is_error);

/**
 * Updates the visible sync status banner shown on Profile (e.g. expired 401 session
 * or offline pending unlocks waiting to upload). Pass zeros and NULL to clear.
 */
void dp_profile_ui_set_sync_status(
  dp_profile_ui *ui,
  int session_expired,
  uint32_t pending_unlocks,
  const char *status_text
);

/** Returns 1 while a view transition, soft crossfade, or smooth scroll is actively animating. */
int dp_profile_ui_is_animating(const dp_profile_ui *ui);

/** Switches between own Profile (`is_player == 0`) and public Player view (`is_player == 1`). */
void dp_profile_ui_set_player_mode(dp_profile_ui *ui, int is_player);

/** Sets the list of local game saves displayed in the Save Manager sub-view (`DP_PROFILE_VIEW_SAVES`). */
void dp_profile_ui_set_saves(dp_profile_ui *ui, const dp_profile_save_item *items, uint32_t count);

/** Switches between own Profile, public Player view, and the in-place Save Manager sub-view. */
void dp_profile_ui_set_subview(dp_profile_ui *ui, dp_profile_subview subview);

/** Sets per-game play time metadata (seconds) displayed on Profile game trophy cards when > 0. */
void dp_profile_ui_set_playtimes(dp_profile_ui *ui, const dp_profile_playtime_item *items, uint32_t count);

/** Sets whether the primary mouse button is currently held down (for 2px :active press feel). */
void dp_profile_ui_set_mouse_down(dp_profile_ui *ui, int mouse_down);

/** Starts the site-matching open transition from an optional `w x h` menu underlay snapshot. */
void dp_profile_ui_begin_open(
  dp_profile_ui *ui,
  const uint32_t *underlay,
  int w,
  int h,
  dp_motion_pref motion
);

/** Starts the site-matching close transition. */
void dp_profile_ui_begin_close(dp_profile_ui *ui, dp_motion_pref motion);

/** Gives the view the menu it opened over with no labels behind it (`w x h`, as the menu given to it to open over),
    so the labels fade on their own clock as the site's `.labels` do; without it they fade with the menu. */
void dp_profile_ui_set_bare_underlay(dp_profile_ui *ui, const uint32_t *bare, int w, int h);

/** Brings the view in as it takes another's place, as between Profile and a player's page: Back stays where it is,
    and the title and the rest come in at once (the site's viewIn() replacing). */
void dp_profile_ui_begin_replace(dp_profile_ui *ui, dp_motion_pref motion);

/** Advances the open/close transition by `dt_ms` milliseconds. */
void dp_profile_ui_tick(dp_profile_ui *ui, uint32_t dt_ms);

/** Returns 1 once a closing animation started by `dp_profile_ui_begin_close` has completed. */
int dp_profile_ui_close_done(const dp_profile_ui *ui);

/** Handles typed characters when the player-lookup input is active. */
void dp_profile_ui_text_input(dp_profile_ui *ui, const char *utf8_text, int backspace);

/** Scrolls the Profile/Player column by mouse wheel notches (`wheel_y > 0` scrolls up). */
int dp_profile_ui_scroll_wheel(dp_profile_ui *ui, int wheel_y);

/** Scrolls the Profile/Player column vertically by `dy` pixels. Returns 1 when changed. */
int dp_profile_ui_scroll_pixels(dp_profile_ui *ui, int dy);

/** Renders either Profile (`is_player == 0`) or Player (`is_player == 1`, using `player`) and fills `out_frame`. */
void dp_profile_ui_render(
  dp_profile_ui *ui,
  const dp_profile_view *view,
  const dp_player_view *player,
  dp_frame *out_frame
);

/** Handles one frame of keyboard, controller, and mouse input. Returns `DP_PROFILE_ACT_*`. */
int dp_profile_ui_step_input(
  dp_profile_ui *ui,
  const dp_profile_view *view,
  const dp_player_view *player,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked
);

#ifdef __cplusplus
}
#endif

#endif
