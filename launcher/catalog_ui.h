/*
 * Native-resolution Game Catalog screen matching dreamports.net
 * (drifting pixel-art labels background, 3-column 56px carousel top bar,
 * two-level Systems -> Games stage row, radial game glow, 2px notched frames,
 * Monocraft typography, WebP stills, corner cursor brackets, auto-width
 * nameplate, and quiet bottom corner buttons). Zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_CATALOG_UI_H
#define DREAMPORTS_LAUNCHER_CATALOG_UI_H

#include "catalog.h"
#include "labels_bg.h"
#include "mark.h"
#include "osk_ui.h"
#include "setup_ui.h"
#include "theme.h"
#include "ui_draw.h"
#include "video.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DP_CATALOG_WIDTH DP_SETUP_WIDTH
#define DP_CATALOG_HEIGHT DP_SETUP_HEIGHT
#define DP_CATALOG_THUMB_SLOTS 8
#define DP_CATALOG_THUMB_MAX_W 528
#define DP_CATALOG_THUMB_MAX_H 330
#define DP_CATALOG_GLOW_SLOTS 2
/* as big as the light round a game's picture on its page, 1.64 by 1.96 of a picture up to 540 wide */
#define DP_CATALOG_GLOW_MAX_W 900
#define DP_CATALOG_GLOW_MAX_H 700

typedef struct dp_catalog_thumb_slot {
  const uint32_t *src_pixels;
  int src_w;
  int src_h;
  int dst_w;
  int dst_h;
  int corner_radius;
  uint32_t last_used;
  uint64_t canvas_key; /* the graphics card's name for it, and how often it was filled (canvas.h) */
  uint32_t canvas_gen;
  uint32_t pixels[DP_CATALOG_THUMB_MAX_W * DP_CATALOG_THUMB_MAX_H];
} dp_catalog_thumb_slot;

typedef struct dp_catalog_glow_slot {
  int rx;
  int ry;
  int max_alpha;
  uint8_t alpha[DP_CATALOG_GLOW_MAX_W * DP_CATALOG_GLOW_MAX_H];
} dp_catalog_glow_slot;

typedef enum dp_catalog_action {
  DP_CATALOG_ACT_NONE = 0,
  DP_CATALOG_ACT_PLAY = 1,
  DP_CATALOG_ACT_COPIES = 2,
  DP_CATALOG_ACT_SETUP_TO_PLAY = 3,
  DP_CATALOG_ACT_QUIT = 4,
  DP_CATALOG_ACT_CONTROLS = 5,
  DP_CATALOG_ACT_THEME = 6,
  DP_CATALOG_ACT_ACHIEVEMENTS = 7,
  DP_CATALOG_ACT_SETTINGS = 8,
  DP_CATALOG_ACT_REPORT = 9,
  DP_CATALOG_ACT_VIEWER = 10,
  DP_CATALOG_ACT_GET_GAMES = 11,
  DP_CATALOG_ACT_TOGGLE_SOUND = 12,
  DP_CATALOG_ACT_OPEN_URL = 13,
  DP_CATALOG_ACT_ABOUT = 14,
  DP_CATALOG_ACT_PROFILE = 15,
  DP_CATALOG_ACT_COPY_TEXT = 16,
  DP_CATALOG_ACT_TOGGLE_FAVORITE = 17,
  DP_CATALOG_ACT_QUICK_PLAY = 18
} dp_catalog_action;

#define DP_CATALOG_UI_FAVORITE_BIT (1u << 28)

typedef enum dp_catalog_shelf {
  DP_CATALOG_SHELF_SYSTEMS = 0,
  DP_CATALOG_SHELF_CONTINUE = 1,
  DP_CATALOG_SHELF_ALL = 2,
  DP_CATALOG_SHELF_FAVORITES = 3
} dp_catalog_shelf;

typedef enum dp_catalog_sort {
  DP_CATALOG_SORT_ALPHA = 0,
  DP_CATALOG_SORT_RECENT = 1,
  DP_CATALOG_SORT_PLAYTIME = 2,
  DP_CATALOG_SORT_READY = 3
} dp_catalog_sort;

typedef struct dp_catalog_game_meta {
  char game_id[64];
  uint64_t last_played_ms;
  uint64_t play_time_sec;
  uint32_t launches;
  int favorite;
  int has_save;
  int update_available;
} dp_catalog_game_meta;

typedef enum dp_catalog_view_mode {
  DP_CATALOG_VIEW_ROW = 0,
  DP_CATALOG_VIEW_INSPECT = 1
} dp_catalog_view_mode;

/** What decides which row shows and where it stands: kept so a row that has given way can still be drawn as it leaves. */
typedef struct {
  int tab_idx, in_system_view, search_active, selected, sys_sel;
  float cam_x;
  char filter_console[24];
  char search_query[64];
} dp_catalog_row_state;

/* A recording playing on a game's screen, over its still (play() in the site's first launcher). */
typedef struct dp_ui_clip {
  dp_video *video;     /* NULL when the slot is free (sync mode) */
  dp_video_async *async_video; /* non-NULL when async background H.264 decoding is active */
  int async_ready;     /* 1 once async_video has delivered frame >= 0 */
  int async_w;
  int async_h;
  int game;            /* the game's index in the catalog */
  int page;            /* on the game's page rather than its card in the row */
  char name[96];       /* the recording, as dp_catalog_game.clip */
  uint32_t *rgba;      /* the frame on show, as pixels */
  int rgba_frame;      /* which frame those pixels are, -1 none yet */
  uint32_t rgba_gen;   /* a number for those pixels no other frame of any recording has */
  uint64_t t_ms;       /* how long it has played */
  float level;         /* how much of it shows over the still, 0 to 1 */
  uint32_t fade_ms;    /* how long a fade takes, in or out */
  int awake;           /* fading in or shown (.is-awake), or fading out */
  int frozen;          /* stopped on the frame it shows */
  uint32_t scan_ms;    /* the light passing down it, 0 when there is none */
  uint32_t asleep_ms;  /* since it began to fade out */
} dp_ui_clip;

/* something moving between two ends as a CSS transition does, such as a fold's arrow turning as it opens or shuts: from
   where it was when pressed to where it rests, a press halfway turning it back over the part of the way it had come */
typedef struct {
  float from;   /* where this turn started, 0 pointing right (shut) to 1 pointing down (open) */
  uint32_t ms;  /* how far into it, plus one; 0 at rest */
  uint32_t dur; /* how long this turn takes */
  int aim;      /* for one that follows a state rather than a press: the end it is heading to */
  int ready;    /* it has been aimed once, so its first state shows at once */
} dp_catalog_turn;

typedef struct dp_catalog_ui {
  uint32_t pixels[DP_CATALOG_WIDTH * DP_CATALOG_HEIGHT];
  int selected;
  int list_scroll;
  int pane;
  int detail_item;  /* on a game's page: which of what a key or a controller's button can land on has focus */
  int extra_sel;    /* on a game's page: the extra whose words show under the squares */
  int ins_scroll;   /* on a game's page: how far its words (a phone's whole page) have moved up, in pixels */
  double ins_scroll_vis; /* smoothly eased vertical scroll offset drawn on Inspect/Make pages */
  uint32_t ins_scroll_thumb_ms; /* countdown in ms for subtle right-edge Inspect scroll thumb */
  int ins_reveal_scroll; /* deferred target scroll while mk_others expands smoothly, or -1 */
  int ins_parts_open; /* on a game's page: whether Gameplay proven's parts list is expanded */
  int ins_built_open; /* on a game's page: whether Built with is expanded */
  int ins_lang_idx;   /* on a game's page: active language version index in g->versions[] */
  int ins_is_make;    /* 1 when the open page is a Make page (MakeCard.astro), 0 for Play page */
  int ins_others_open;/* on a Make page: whether Other languages is expanded */
  uint32_t ins_other_parts_mask; /* bitmask of expanded Gameplay proven lists inside Other languages */
  uint32_t ins_copied_ms;        /* countdown showing the copied checkmark icon on .mk-copy */
  uint32_t ex_anim_ms;           /* extras panel switch rise/fade animation (220 ms) */
  uint32_t nudge_ms;             /* unticked own-copy checkbox horizontal nudge (360 ms) */
  uint32_t shake_ms;             /* empty/unopenable card horizontal shake (300 ms) */
  uint32_t mk_others_ms;         /* Make page Other languages smooth glide clock */
  int mk_others_dir;             /* 0 settled, 1 opening (520 ms), -1 closing (320 ms) */
  dp_catalog_turn turn_parts;    /* Gameplay proven's arrow (game page and Make page) */
  dp_catalog_turn turn_built;    /* Built with's arrow */
  dp_catalog_turn turn_others;   /* Other languages' arrow on a Make page */
  dp_catalog_turn turn_other_parts[DP_PROOF_MAX_VERSIONS]; /* each other language's Gameplay proven arrow */
  dp_catalog_turn copy_icon;     /* the Make page's copy icon showing on hover, focus or a copy (0.15 s linear) */
  uint32_t lang_glide_ms;        /* Progress gliding to the picked language's numbers (700 ms, the second bar 90 ms
                                    after the first); 0 at rest, 1 as it starts */
  int lang_from[2];              /* what it glides from: Code ported and Gameplay proven, in hundredths, -1 unmeasured */
  int mouse_down;                /* 1 while primary mouse button is held down (:active press) */
  char open_url[512]; /* external URL requested by DP_CATALOG_ACT_OPEN_URL */
  char copy_text[320];/* prompt text requested by DP_CATALOG_ACT_COPY_TEXT */
  int keyed;        /* a key or a controller's button has been pressed, so focus shows (the site's .keyed) */
  int filter_idx;
  char filter_console[24];
  int search_active;
  int search_in_results;
  char search_query[64];
  int early_dreamports;
  char open_id[128]; /* the game dp_catalog_ui_open_page opened, in the row even when early */
  dp_motion_pref motion;
  dp_logo_pose logo_pose;
  dp_logo_colour logo_colour;
  float cam_x;
  uint64_t anim_ms;
  int last_sound;
  int card_rect_x;
  int card_rect_y;
  int card_rect_w;
  int card_rect_h;
  int show_x, show_y, show_w, show_h; /* a game's picture on its page, inside its frame; no width when no page shows */
  int prev_mouse_x;
  int prev_mouse_y;
  int drag_active;
  int drag_moved;
  int drag_start_x;
  int drag_start_y;
  int drag_last_x;
  int drag_start_sel;
  float drag_start_cam_x;
  double drag_start_frac;
  double drag_frac;
  double drag_v;
  uint64_t drag_last_ms;
  uint64_t wheel_last_ms;
  int wheel_has_last;
  float wheel_x_accum;
  uint64_t wheel_x_last_ms;
  uint32_t cache_tick;
  dp_catalog_thumb_slot thumb_cache[DP_CATALOG_THUMB_SLOTS];
  dp_catalog_glow_slot glow_cache[DP_CATALOG_GLOW_SLOTS];
  char note[256];
  int note_is_error;
  dp_theme_pref theme_pref;
  dp_theme_mode theme_mode;

  /* Native-resolution & web layout fields */
  uint32_t *dyn_pixels;
  int dyn_cap_px;
  int canvas_w;
  int canvas_h;
  int managed_allocs;
  int tab_idx;          /* 0 = Dreamports, 1 = Make */
  int tab_sys_sel[2];   /* saved systems selection per tab */
  int tab_sel[2];       /* saved game selection per tab */
  char tab_level[2][24];/* saved filter_console level per tab */
  float tab_anim_offset;
  int in_system_view;   /* 1 when drilled into a specific console */
  int sys_sel;          /* selected console index on Systems row */
  int sound_on;
  int pad_connected;
  dp_ui_input_mode input_mode;
  int hover_x;
  int hover_y;
  uint32_t note_ms;
  /* a game's page opening and closing (openView() and closeView()): its picture flies from its card and back, its
     parts come in one after another and sink away, and the menu fades under them */
  int page_phase;                /* 0 at rest, 1 opening, 2 closing */
  int page_was;                  /* whether the page was open when last looked at */
  uint32_t page_ms;              /* since it began to open or close */
  uint32_t page_open_ms;         /* closing: how far its opening had come, so it leaves from there */
  float menu_level;              /* how much of the menu shows, 0 to 1 */
  int menu_ready;                /* the menu's level has been set once */
  int page_game, page_item, page_extra, page_scroll, page_is_make; /* the page as it last stood, to draw while it goes */
  uint32_t *page_a, *page_s;     /* two pictures the size of the window, to put the layers together */
  int page_cap_px;
  /* how the main screen moves, each told by the clock as the site's are (the site's first launcher) */
  float cam_from, cam_to, cam_last; /* the row's glide from one place to the next, 420 ms */
  uint32_t cam_ms;
  uint32_t cam_dur;                 /* duration of the current row glide (420 ms, or 160..260 ms on drag snap-back) */
  int move_key, move_row;           /* what was chosen and in which row when last looked at */
  uint32_t grab_ms;                 /* the cursor's corners pinching in, 380 ms; 0 when at rest */
  uint32_t glow_ms;                 /* how long the chosen card has had its light: 80 ms dark, then 450 ms fading in */
  uint32_t lift_ms;                 /* since another card was chosen in the row: it brightens and the one left dims to
                                       0.55 over 300 ms (.lift), Calm motion too; 0 at rest */
  int lift_old;                     /* the card left, as its place in the row, or -1 */
  int lift_from[2];                 /* where the chosen card's and the left card's strength started, of 255 */
  dp_catalog_turn tab_ink[2];       /* each tab's colour, dim to ink as it is chosen or pointed at (0.2 s) */
  int tab_from;                     /* the tab the ring turned from, to tell a turn that wraps round */
  uint32_t shoulder_ms[2];          /* L and R held down for 130 ms after they turn the ring (press()), plus one */
  dp_catalog_turn shoulder[2];      /* L and R going down 2 px and back up in 0.1 s (.shoulder.is-pressed) */
  /* Back and a system's name fading in as a system is entered, or out as it is left, while Settings and About glide
     over for Back (showInside()) */
  uint32_t inside_ms;      /* since they began, plus one; 0 at rest */
  int inside_aim;          /* whether they show, or are on their way to; -1 before the first frame, which shows at once */
  float inside_from;       /* how strong they showed when the fade began */
  float inside_dx_from;    /* how far from their place Settings and About stood when they began to glide */
  int inside_back_w;       /* how wide Back was, so it fades where it stood */
  char inside_cid[24];     /* the system whose name fades */
  char inside_name[64];
  int glow_old;                     /* the card whose light is fading out, or -1 */
  uint32_t glow_old_ms;
  int glow_old_from;                /* that light's strength when it was left, of 256 */
  uint32_t bump_ms;                 /* the row bumping at its end, 360 ms; 0 when at rest */
  int bump_dir;
  uint32_t tab_ms;                  /* the tabs' ring gliding to the next tab, 400 ms */
  float tab_dir;
  /* a row giving way to another (swapRow()): the old one leaves in 170 ms, then the new one comes in over 450 */
  dp_catalog_row_state row_now, row_old;
  int swap_level;                   /* which row was showing when last looked at, plus one */
  int swap_phase;                   /* 0 at rest, 1 the old row leaving, 2 the new one coming in */
  int swap_dir;                     /* 1 when the old row leaves to the left */
  uint32_t swap_ms;
  uint32_t np_key;                  /* the nameplate's words, to tell when they change */
  uint32_t np_ms;                   /* the nameplate gliding to its new size, 300 ms; 0 when at rest */
  int np_from_w, np_from_h, np_shown_w, np_shown_h;
  dp_ui_bg_cache bg_cache;
  dp_labels_bg *labels_bg;
  /* the labels coming back as a full-screen view goes, over 0.6 s once the menu returns (.labels); off at rest */
  int labels_back_on;
  uint32_t labels_back_ms;
  double labels_back_from;
  dp_motion_pref labels_back_motion;
  int labels_hidden;                /* drawing the menu with no labels, for a view to fade them on their own */
  /* recordings: the one on the chosen screen, the one fading out, and the row's carried onto a game's page as its
     picture flies there, until the page's own has woken over it */
  dp_ui_clip clip_now, clip_old, clip_held;
  int clip_want_game, clip_want_page; /* the screen waiting to wake, -1 when none */
  char clip_want_name[96];
  uint32_t clip_wait_ms;              /* until it wakes */
  int clip_want_scan;                 /* whether its light passes down it as it wakes */
  int clip_ready;                     /* the menu has been ready once (the site's first wakeRow(400)) */
  int clip_page_was;                  /* the page's phase when last looked at, to tell when it opens and closes */
  dp_media_frame clip_still;          /* a picked extra's still, on its page */
  char clip_still_name[128];
  int clip_still_game;                /* the game whose page that still is for */
  char clip_page_name[96];            /* the recording the open page's picture is set to (its data-clip) */
  int clip_page_extra;                /* the extra that set it, -1 the game itself */
  const dp_catalog *cat;              /* last bound catalog pointer for horizontal wheel and reclamp */
  char selected_game_id[128];         /* selected game_id preserved across catalog rescans */
  int interactive_quit_confirm;       /* when non-zero, top-level Back opens Exit Dreamports? card */
  int quit_confirm_open;              /* 1 while the top-level exit confirmation card is shown */
  int quit_confirm_focus;             /* 0 = Keep browsing (default), 1 = Exit */
  /* Persistent scratch fade buffers (eliminates per-frame malloc/free in Inspect & nameplate glide) */
  dp_ui_fade_buf ins_fade_buf;
  dp_ui_fade_buf np_fade_buf;
  /* 2D spatial Inspect/Make column memory */
  int ins_last_left_stop;
  int ins_last_right_stop;
  /* Pre-search catalog row state restored when closing an empty/unmatched search */
  int pre_search_in_sys;
  int pre_search_sys_sel;
  int pre_search_selected;
  char pre_search_filter[24];
  int swap_was_search;
  /* Smooth labels fade-out level tracked when opening Inspect/Make */
  double ins_labels_from;
  /* Short countdown after hover/pointer-press changes so corner/switch fades finish before idle sleep */
  uint32_t hover_anim_ms;
  /* Shelf/View strip, responsive grid, per-game play-time/favorite metadata, Get badge, and docked OSK */
  dp_catalog_shelf shelf;
  int shelf_user_picked;
  int shelf_focused;
  int shelf_focus_idx;
  dp_catalog_sort sort_mode;
  int sort_user_picked;
  int grid_mode;          /* 0 = carousel row, 1 = responsive grid */
  int grid_scroll;
  double grid_scroll_vis;
  int grid_cols;
  uint32_t grid_scroll_thumb_ms;
  int grid_drag_start_scroll;
  int updates_available;  /* badge count for Get corner button */
  uint64_t now_ms;        /* wall-clock ms for "Today"/"Yesterday" formatting */
  int async_loading;      /* 1 while background startup catalog scan is still loading */
  int async_loaded_count;
  dp_catalog_game_meta *game_meta;
  int game_meta_count;
  int game_meta_cap;
  dp_osk_ui osk;
  int osk_manual_toggle;
  int osk_had_input;
  int async_video_enabled; /* 1 enables off-thread H.264 clip decoding via dp_video_async_* */
} dp_catalog_ui;

/** Initializes catalog UI selection, row camera, and default look state cleanly. */
void dp_catalog_ui_init(dp_catalog_ui *ui, const dp_catalog *cat);

/** Releases dynamic native-resolution framebuffer and background caches owned by `ui`. */
void dp_catalog_ui_free(dp_catalog_ui *ui);

/** Configures native-resolution canvas dimensions (`320x240 .. 3840x2160`) and enables cached labels. */
void dp_catalog_ui_set_size(dp_catalog_ui *ui, int width, int height);

/** Updates top-bar status indicators (`sound_on` and controller icon visibility). */
void dp_catalog_ui_set_status(dp_catalog_ui *ui, int sound_on, int pad_connected);

/** Updates the active input hint mode (keys, controller, or touch). */
void dp_catalog_ui_set_input_mode(dp_catalog_ui *ui, dp_ui_input_mode mode);

/** Updates the active theme preference and resolved mode rendered on screen. */
void dp_catalog_ui_set_theme(dp_catalog_ui *ui, dp_theme_pref pref, dp_theme_mode mode);

/** Applies look settings (`motion`, `early_dreamports`, `logo_pose`, `logo_colour`) onto `ui`. */
void dp_catalog_ui_set_look(
  dp_catalog_ui *ui,
  dp_motion_pref motion,
  int early_dreamports,
  dp_logo_pose pose,
  dp_logo_colour colour
);

/** Stops every recording at once, as the menu goes under a game being played; the chosen card wakes again after. */
void dp_catalog_ui_clips_off(dp_catalog_ui *ui);

/**
 * Draws the screen as dp_catalog_ui_render() last did, with no labels behind it, into `dst` (`w x h`, the size of the
 * menu's own picture), for a full-screen view to fade the labels on their own clock. Returns 0, drawing nothing,
 * when the sizes differ or a game's page is on its way.
 */
int dp_catalog_ui_render_bare(dp_catalog_ui *ui, const dp_catalog *cat, uint32_t *dst, int w, int h);

/**
 * Brings the labels back as a full-screen view goes, as the site's `.labels` return once the view has: `ms` after it
 * began to go, from `from` of their strength (dp_ui_labels_close_level()).
 */
void dp_catalog_ui_labels_back(dp_catalog_ui *ui, dp_motion_pref motion, double from, uint32_t ms);

/** Returns 1 when any animation, glide, clip, fade, or timer is active (0 allows idle-sleep). */
int dp_catalog_ui_is_animating(const dp_catalog_ui *ui);

/** Advances silent clip playback timing, wake scanline, and smooth camera glide by `dt_ms`. */
void dp_catalog_ui_tick(dp_catalog_ui *ui, const dp_catalog *cat, uint32_t dt_ms);

/** Scrolls the horizontal card row (paced to 130 ms) or inspect page using wheel deltas. Returns 1 when changed. */
int dp_catalog_ui_scroll_wheel(dp_catalog_ui *ui, const dp_catalog *cat, int wheel_y);

/** Accumulates horizontal trackpad/wheel pixel deltas for smooth catalog row navigation. */
void dp_catalog_ui_scroll_wheel_x(dp_catalog_ui *ui, float wheel_x_px);

/** Scrolls the open game page vertically by `dy` pixels (for controller right stick). Returns 1 when changed. */
int dp_catalog_ui_scroll_pixels(dp_catalog_ui *ui, const dp_catalog *cat, int dy);

/** Updates hover coordinates and horizontal mouse-drag scrolling; sets `*out_suppress_click` after drag release. */
int dp_catalog_ui_drag(
  dp_catalog_ui *ui,
  const dp_catalog *cat,
  int mouse_x,
  int mouse_y,
  int mouse_down,
  int *out_suppress_click
);

/** Sets a status notification pill shown cleanly on the catalog screen. */
void dp_catalog_ui_set_note(dp_catalog_ui *ui, const char *note, int is_error);

/** Processes live text input and backspace when search is open and the search input has focus. */
void dp_catalog_ui_handle_text(
  dp_catalog_ui *ui,
  const dp_catalog *cat,
  const char *text_utf8,
  int backspace
);

/** Returns 1 when the search input box owns keyboard text entry (`dp_host_set_text_input` gate). */
int dp_catalog_ui_wants_text_input(const dp_catalog_ui *ui);

/** Enables or disables the interactive top-level "Exit Dreamports?" confirmation card (default 0). */
void dp_catalog_ui_set_quit_confirm(dp_catalog_ui *ui, int enabled);

/** Supplies per-game play history, favorites, save, and update metadata decoupled from `dp_catalog`. */
void dp_catalog_ui_set_game_meta(dp_catalog_ui *ui, const dp_catalog_game_meta *items, int count);

/** Sets the count of available Dreamport updates shown as a warning badge dot on the Get corner button. */
void dp_catalog_ui_set_updates_badge(dp_catalog_ui *ui, int count);

/** Alias for `dp_catalog_ui_set_updates_badge` matching the Frontier UI contract. */
void dp_catalog_ui_set_updates_available(dp_catalog_ui *ui, int count);

/** Updates async startup catalog scan status (`loading != 0` shows a calm loading prompt when empty). */
void dp_catalog_ui_set_async_loading(dp_catalog_ui *ui, int loading, int loaded_count);

/** Sets current wall-clock UTC milliseconds for relative "Today"/"Yesterday"/"3d ago" formatting. */
void dp_catalog_ui_set_wall_time_ms(dp_catalog_ui *ui, uint64_t now_ms);

/** Enables (`1`) or disables (`0`) the responsive multi-column Grid View on game shelves. */
void dp_catalog_ui_set_grid_mode(dp_catalog_ui *ui, int enabled);

/** Explicitly selects a Dreamports shelf (`Systems`, `Continue`, `All`, or `Favorites`). */
void dp_catalog_ui_set_shelf(dp_catalog_ui *ui, dp_catalog_shelf shelf);

/** Enables (`1`) or disables (`0`) background asynchronous H.264 clip decoding (default 0 for deterministic tests). */
void dp_catalog_ui_set_async_video(dp_catalog_ui *ui, int enabled);

/** Ensures `ui->labels_bg` is created before startup community labels loading. */
void dp_catalog_ui_ensure_labels_bg(dp_catalog_ui *ui);

/** Renders the native-resolution catalog row, systems row, nameplate, or Game Inspect Card. */
void dp_catalog_ui_render(dp_catalog_ui *ui, const dp_catalog *cat, dp_frame *out_frame);

/**
 * Handles one frame of keyboard, controller, and mouse input on the catalog screen.
 * May update `ui`, toggle C extras via `dp_catalog_toggle_extra` (persisting into
 * `profile` when non-NULL), set `ui->last_sound`, and return one of `DP_CATALOG_ACT_*`.
 */
int dp_catalog_ui_step_input(
  dp_catalog_ui *ui,
  dp_catalog *cat,
  dp_profile *profile,
  uint32_t ui_keys,
  int mouse_x,
  int mouse_y,
  int mouse_clicked,
  int *out_game_index
);

/**
 * Updates `ui->cat` and clamps selection, system level, and inspect stops cleanly after catalog
 * rescans or look/early settings changes, preserving allocated caches, animation clock, theme,
 * active tab, and matching `game_id`.
 */
void dp_catalog_ui_reclamp(dp_catalog_ui *ui, const dp_catalog *cat);

/** Opens the page of a game by its number in `cat`, in the Make row when `make`; only that row when `game` is -1. */
void dp_catalog_ui_open_page(dp_catalog_ui *ui, const dp_catalog *cat, int game, int make);

/**
 * Describes the active catalog row for canonical parity tracing:
 * `out_system` (active system ID or `""`), `out_sel_kind` (`"empty"|"system"|"game"|"start"`),
 * `out_sel_id` (game ID, system ID, or `"start"`/`""`), and `out_slot_count`.
 */
void dp_catalog_ui_describe_row(
  const dp_catalog_ui *ui,
  const dp_catalog *cat,
  char *out_system,
  size_t out_system_sz,
  char *out_sel_kind,
  size_t out_sel_kind_sz,
  char *out_sel_id,
  size_t out_sel_id_sz,
  int *out_slot_count
);

#ifdef __cplusplus
}
#endif

#endif
