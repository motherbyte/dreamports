/*
 * Platform host interface between the Dreamports launcher core and system
 * backends (window, video presentation, audio output, and player input).
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_HOST_H
#define DREAMPORTS_LAUNCHER_HOST_H

#include <stddef.h>
#include <stdint.h>
#include "audio.h"
#include "controls.h"
#include "gpu.h"
#include "module.h"
#include "setup_ui.h"
#include "theme.h"
#include "touch_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dp_host dp_host;

/** Startup configuration handed to dp_host_open(). */
/** Who draws the menus: the graphics card in a window that has one, and the processor otherwise; or either, asked for
 *  by hand (`--draw-menus`), with SDL's own renderer standing in for the card in a test. */
typedef enum dp_menu_drawing {
  DP_MENU_DRAWING_AUTO = 0,
  DP_MENU_DRAWING_PROCESSOR = 1,
  DP_MENU_DRAWING_CARD = 2
} dp_menu_drawing;

typedef struct dp_host_config {
  const char *title;
  int screen_width;
  int screen_height;
  int window_scale;
  int integer_scale;
  int display_scale;
  double sound_rate;
  int headless;
  int has_touch;
  int touch_x;
  int touch_y;
  int touch_w;
  int touch_h;
  const char *const *buttons;
  uint32_t button_count;
  const dp_console_controls *controls;
  uint32_t clear_rgba;
  dp_gpu_mode gpu_mode;
  dp_menu_drawing menu_drawing;
  dp_touch_mode touch_mode;
  int touch_opacity;
  int touch_controls_active;
  int headless_win_w; /* the window's size, when one was asked for by hand: with no window it's always taken */
  int headless_win_h;
  int native_ui;
  float ui_scale;        /* what the system asks for on its screen (dp_screen_scale_step), told by hand; 0 asks it */
  dp_window_place place; /* how the window stood the last time; all zeros when that isn't known */
} dp_host_config;

/** A finger on a menu (`dp_touch_pull`), its places in a menu's pixels. Never set while a game has the window. */
typedef struct dp_host_finger {
  int down;
  int landed; /* just now */
  int from_x; /* where it landed */
  int from_y;
  int x;
  int y;
  int scroll_x; /* how much further the rows under it go, by the finger or gliding on after it */
  int scroll_y;
} dp_host_finger;

/** Input and window state produced once per frame by dp_host_poll(). */
typedef struct dp_host_events {
  int quit;
  int escape_pressed;
  int menu_pressed;
  int sheet_toggle;
  int background_requested;
  int unfocused; /* 1 from when another window takes the keyboard, or this one is minimized, until it comes back */
  int report_pressed;
  int viewer_pressed;
  dp_input input;
  int extra_boost_held;
  uint32_t ui_keys;
  dp_key_code captured_key;
  dp_pad_code captured_pad;
  int mouse_x; /* the mouse, or a finger on a menu: that one's click is told as it lifts, and only when it was a tap */
  int mouse_y;
  int mouse_down;
  int mouse_clicked;
  int pointer_away; /* suppress pointer hover (touch pull, gamepad/keyboard nav, or hidden cursor) until real mouse motion/click */
  dp_host_finger finger;
  int menu_mouse_x; /* where the mouse is in a menu's pixels, whatever the window shows */
  int menu_mouse_y;
  int mouse_wheel_y;
  int pad_scroll_y;
  int drag_hover;
  int drop_ready;
  int dialog_done;
  int dialog_tag;
  int dialog_canceled;
  int system_theme_changed;
  dp_system_theme system_theme;
  char text_input[16];
  int text_backspace;
  int touch_controls_visible;
  dp_touch_layout touch_layout;
  float wheel_x_px; /* accumulated horizontal wheel scroll in menu pixels (ev.wheel.x * 48.0f) */
  float wheel_y_px; /* accumulated vertical wheel scroll in menu pixels (ev.wheel.y * 48.0f) */
  int pad_style;    /* active controller glyph style: 0 = Xbox, 1 = PlayStation, 2 = Nintendo */
  int dialog_error; /* 1 when the completed file/folder/save dialog failed with an OS error */
} dp_host_events;

/**
 * Opens the window, pixel-art renderer, audio stream, and input devices.
 * Returns NULL on failure and writes a human-readable message to error_buf.
 */
dp_host *dp_host_open(const dp_host_config *config, char *error_buf, size_t error_size);

/**
 * Updates window title, resolution, scaling, touch bounds, button map, and
 * sound input rate on an already-open host cleanly. Returns 1 on success.
 */
int dp_host_reconfigure(dp_host *host, const dp_host_config *config, char *error_buf, size_t error_size);

/** Updates the window title without reconfiguring presentation, input, or audio. */
void dp_host_set_title(dp_host *host, const char *title);

/** Silences and drains buffered audio cleanly when returning to a menu. */
void dp_host_clear_audio(dp_host *host);

/** Drains window/input events and samples current keyboard, gamepad, and mouse state. */
void dp_host_poll(dp_host *host, dp_host_events *out);

/** The finger on the menu is on something it moves itself, such as a slider: it scrolls nothing. */
void dp_host_hold_finger(dp_host *host);

/** Nothing in this menu goes sideways, so a finger that goes that way moves nothing. For after each dp_host_poll(). */
void dp_host_finger_upright(dp_host *host);

/** The rows have come to their end: they glide no further, so that the next tap is a tap and not what stops them. */
void dp_host_stop_glide(dp_host *host);

/** Injects a synthetic key press/release state (for `--headless` testing). */
void dp_host_inject_key(dp_host *host, dp_key_code key, int down);

/** Injects a synthetic controller input press/release state (for `--headless` testing). */
void dp_host_inject_pad(dp_host *host, dp_pad_code pad, int down);

/** Uploads and presents one RGBA framebuffer (pixel-art nearest scaling). */
int dp_host_present(dp_host *host, const dp_frame *frame);

/** Presents the last framebuffer again, as when only what lies over it has changed. */
int dp_host_present_again(dp_host *host);

/**
 * Sets or clears a cover: an RGBA picture with alpha, as large as a menu (`dp_host_menu_size`) or stretched over the
 * whole window when it's any other size, and drawn over the game and its bars from the next present on, as a launch
 * transition's night is (never mutating `frame->pixels`).
 */
int dp_host_set_cover(dp_host *host, const dp_frame *cover);

/**
 * Reads the menu the graphics card drew last (canvas.h) into `out`, `w` by `h`, for tests. Returns 0 when the last one
 * wasn't drawn by it, or isn't that size: then the frame's own pixels are the menu.
 */
int dp_host_menu_pixels(dp_host *host, uint32_t *out, int w, int h);

/**
 * Draws the last framebuffer again with all that lies over it and hands back what the window then shows, as
 * RGBA the caller frees, for tests: a hidden window is read as well as a shown one. Returns 1 on success.
 */
int dp_host_snapshot(dp_host *host, uint32_t **out_pixels, int *out_w, int *out_h);

/** Renders one 3D `dp_gpu_frame` using the configured GPU backend (SDL3 GPU, GLES2, or software). */
int dp_host_render_3d(
  dp_host *host,
  const dp_gpu_frame *frame,
  uint32_t *out_rgba,
  int width,
  int height,
  char *err,
  size_t err_size
);

/**
 * Renders one 3D `dp_gpu_frame` with optional CPU readback control.
 * When `need_readback == 0` and the active backend supports direct GPU presentation,
 * avoids blocking GPU-to-CPU downloads and leaves the color target on the GPU
 * (`out_frame->pixels == NULL`; pass `out_frame` directly to `dp_host_present()`).
 * When `need_readback != 0` (headless tests, `--dump`, pause capture, screenshots),
 * populates exact RGBA8 pixels in a host-managed buffer exposed via `out_frame->pixels`.
 */
int dp_host_render_3d_ex(
  dp_host *host,
  const dp_gpu_frame *frame,
  int need_readback,
  dp_frame *out_frame,
  char *err,
  size_t err_size
);

/**
 * Reads back the most recently rendered 3D frame into a host-managed RGBA8 buffer
 * exposed via `out_frame` (used on demand for pause capture or F12 screenshots after
 * a zero-readback `dp_host_render_3d_ex()` frame). Returns 1 on success.
 */
int dp_host_readback_3d(
  dp_host *host,
  dp_frame *out_frame,
  char *err,
  size_t err_size
);

/** Returns 1 if the latest 3D frame is using direct zero-readback GPU presentation. */
int dp_host_gpu_direct_active(const dp_host *host);

/** Returns the active 3D GPU backend name (or `"none"` before first 3D frame). */
const char *dp_host_gpu_backend_name(const dp_host *host);

/** Display post-processing filter applied strictly in display space during gameplay. */
typedef enum dp_display_filter {
  DP_FILTER_SHARP = 0,
  DP_FILTER_LCD = 1,
  DP_FILTER_CRT = 2
} dp_display_filter;

/** Sets the display post-processing filter (`DP_FILTER_SHARP`, `DP_FILTER_LCD`, `DP_FILTER_CRT`). */
void dp_host_set_display_filter(dp_host *host, dp_display_filter filter);

/** Returns the active display post-processing filter. */
dp_display_filter dp_host_get_display_filter(const dp_host *host);

/** Independent in-game HUD overlay slots composited in display space without mutating game frames. */
typedef enum dp_hud_slot {
  DP_HUD_SLOT_TOAST = 0,
  DP_HUD_SLOT_STATUS = 1,
  DP_HUD_SLOT_PERF = 2,
  DP_HUD_SLOT_EXTRA = 3,
  DP_HUD_SLOT_COUNT = 4
} dp_hud_slot;

/** Anchor position for an in-game HUD overlay slot. */
typedef enum dp_hud_anchor {
  DP_HUD_TOP_RIGHT = 0,
  DP_HUD_BOTTOM_CENTER = 1,
  DP_HUD_TOP_LEFT = 2,
  DP_HUD_TOP_CENTER = 3
} dp_hud_anchor;

/**
 * Sets or clears one of the 4 independent HUD overlay slots (`DP_HUD_SLOT_*`) with anchor
 * (`DP_HUD_*`), margins in menu pixels, and alpha (`0..255`). Passing `frame == NULL` clears it.
 */
void dp_host_set_hud_slot(
  dp_host *host,
  int slot,
  const dp_frame *frame,
  int anchor,
  int margin_x,
  int margin_y,
  uint8_t alpha
);

/** Updates animated menu-pixel offsets and alpha (`0..255`) for a HUD overlay slot. */
void dp_host_set_hud_slot_anim(dp_host *host, int slot, int offset_x_px, int offset_y_px, uint8_t alpha);

/** Clears a HUD overlay slot cleanly. */
void dp_host_clear_hud_slot(dp_host *host, int slot);

/** Sets or clears a transient top-right RGBA overlay drawn on the window only (never mutating `frame->pixels`), its
    size and margins in a menu's pixels. Mapped to `DP_HUD_SLOT_TOAST`. */
int dp_host_set_overlay(dp_host *host, const dp_frame *overlay, int margin_x, int margin_y);

/** Sets vertical slide offset (in menu pixels) and alpha modulation (0..255) for `DP_HUD_SLOT_TOAST`. */
void dp_host_set_overlay_anim(dp_host *host, int offset_y_px, uint8_t alpha);

/** Returns the latest OS system theme reported by the host backend. */
dp_system_theme dp_host_system_theme(const dp_host *host);

/** Maximum multiplayer controller ports (P1..P4). */
#define DP_MAX_GAMEPAD_PORTS 4

/** Controller hotplug event popped by dp_host_hotplug_event(). */
typedef struct dp_host_hotplug {
  int connected;  /* 1 = connected, 0 = disconnected */
  int port;       /* 0..3 for P1..P4, or -1 if beyond 4 ports */
  int pad_style;  /* 0 = Xbox, 1 = PlayStation, 2 = Nintendo */
  char name[128]; /* human-readable controller name */
} dp_host_hotplug;

/** Returns 1 if a controller is currently connected to the host, 0 otherwise. */
int dp_host_gamepad_connected(const dp_host *host);

/** Returns the number of currently connected gamepads. */
int dp_host_gamepad_count(const dp_host *host);

/** Copies the friendly controller name on port `0..3` (P1..P4) into `out`. Returns 1 if connected. */
int dp_host_gamepad_name(const dp_host *host, int port, char *out, size_t out_sz);

/** Returns 1 if a controller is assigned to port `0..3` (P1..P4), 0 otherwise. */
int dp_host_gamepad_port_connected(const dp_host *host, int port);

/** Returns the glyph style (`0=Xbox`, `1=PlayStation`, `2=Nintendo`) for port `0..3`. */
int dp_host_gamepad_port_style(const dp_host *host, int port);

/**
 * Sets how many local players the running game reads (`1` for menus and single-player games).
 * With more than one player, player 1 stays on port 0's controller and the keyboard while
 * every controller still works as the active one in menus (`player_count` 1).
 */
void dp_host_set_player_count(dp_host *host, int count);

/**
 * Samples gameplay input from controller port `0..3` (P1..P4), and from the keys `controls` gives that player
 * (or the host's configured controls when `controls == NULL`). Returns 1 if a controller is in the port: the keys
 * play either way.
 */
int dp_host_poll_port(dp_host *host, int port, const dp_console_controls *controls, dp_input *out_input);

/** Pops the oldest queued controller connect/disconnect event into `out`. Returns 1 if an event was popped. */
int dp_host_hotplug_event(dp_host *host, dp_host_hotplug *out);

/** Sets circular radial analog stick deadzone percentage (clamped 5..40, default 22). */
void dp_host_set_stick_deadzone(dp_host *host, int percent);

/** Returns the active circular radial analog stick deadzone percentage (5..40). */
int dp_host_get_stick_deadzone(const dp_host *host);

/** Sets controller rumble intensity level (0=off, 1=low 40%, 2=high 100%, default 2). */
void dp_host_set_rumble_level(dp_host *host, int level);

/** Returns the active controller rumble intensity level (0..2). */
int dp_host_get_rumble_level(const dp_host *host);

/** Returns the active controller glyph style: 0 = Xbox, 1 = PlayStation, 2 = Nintendo. */
int dp_host_pad_style(const dp_host *host);

/** Returns the active input hint mode (keys, controller, or touch), matching the site's data-input. */
dp_ui_input_mode dp_host_input_mode(const dp_host *host);

/** Overrides the host's active input hint mode (used by `--input-mode` for headless testing). */
void dp_host_set_input_mode(dp_host *host, dp_ui_input_mode mode);

/** Returns the current host window pixel dimensions (`out_w`, `out_h`): the screen's own pixels, on a dense one too. */
void dp_host_window_size(const dp_host *host, int *out_w, int *out_h);

/**
 * Returns the size a menu is drawn at to fill the window, in a menu's pixels: the window's own on an ordinary screen,
 * and fewer and larger ones where everything is to be larger (`dp_menu_scale_for`).
 */
void dp_host_menu_size(const dp_host *host, int *out_w, int *out_h);

/** Returns how many of the window's pixels one of a menu's takes now. */
float dp_host_menu_scale(const dp_host *host);

/** Returns the step a game's picked size counts in on the window's screen (`dp_screen_scale_step`). */
float dp_host_screen_step(const dp_host *host);

/**
 * Works out how much a game with a wider view can show in the window now, from its original screen up to `max_w` by
 * `max_h` of its pixels: at its picked size (`dp_display_wideview_size`), or under touch buttons at the size its original
 * screen has in the room they leave (`dp_touch_ui_view_size`). Returns 1 when the game is to be told: that isn't what the
 * last call said, or it's the first one since the host was opened or reconfigured. From then on a frame larger than the
 * original screen is more of the game around it, where any other game's is the same screen drawn finer.
 */
int dp_host_fit_view(dp_host *host, int max_w, int max_h, int *out_w, int *out_h);

/** Returns 1 where the launcher's window can go into full screen, and 0 where it always fills the screen (Android). */
int dp_host_can_fullscreen(void);

/** Returns 1 while the window is in full screen, or on its way there. */
int dp_host_fullscreen(const dp_host *host);

/** Puts the window in full screen or takes it out, as `F11` and Alt+Enter do. */
void dp_host_set_fullscreen(dp_host *host, int on);

/** With `on`, the next key is the one a player gives to a game's button: `F11` and Alt+Enter are only told, as any is. */
void dp_host_set_key_pick(dp_host *host, int on);

/**
 * Enables (`1`) or disables (`0`) controller rebind mode. While enabled, Select+Start
 * chord detection and hold windows are bypassed so Start/Select bind immediately.
 */
void dp_host_set_rebind_mode(dp_host *host, int enabled);

/** Triggers controller rumble on the active gamepad respecting rumble level (returns 1 if started, 0 otherwise). */
int dp_host_rumble(dp_host *host, uint16_t low_frequency, uint16_t high_frequency, uint32_t duration_ms);

/** Triggers controller rumble on port `0..3` (P1..P4) respecting rumble level (returns 1 if started, 0 otherwise). */
int dp_host_rumble_port(dp_host *host, int port, uint16_t low_frequency, uint16_t high_frequency, uint32_t duration_ms);

/** Stops controller rumble on the active gamepad at once, even when rumble is off. */
void dp_host_rumble_stop(dp_host *host);

typedef void (*dp_host_window_fn)(const dp_window_place *place, void *userdata);

/**
 * Registers an optional callback told how the window stands once it has moved, changed its size or gone into full
 * screen and stayed so for a moment, and as it closes. Never called in headless mode.
 */
void dp_host_set_window_hook(dp_host *host, dp_host_window_fn fn, void *userdata);

/** Enables (`1`) or disables (`0`) native 1:1 window-resolution UI presentation. */
void dp_host_set_native_ui(dp_host *host, int enabled);

/** Updates the active pixel display scale mode (`dp_display_scale`) on the host cleanly. */
void dp_host_set_display_scale(dp_host *host, int display_scale);

/** Returns the active pixel display scale mode (`dp_display_scale`) on the host. */
int dp_host_display_scale(const dp_host *host);

/** Updates the background/letterbox clear color used by dp_host_present(). */
void dp_host_set_clear_color(dp_host *host, uint32_t rgba);

/** Queues `count` frames of planar float PCM stereo audio for the pull-based audio thread. */
int dp_host_push_audio(dp_host *host, const float *left, const float *right, int count);

/**
 * Mixes a short planar stereo UI sound directly in the audio callback at `dp_host_output_rate()`
 * via a lock-free polyphonic voice pool, bypassing the game DRC ring buffer. When `bypass_mute`
 * is nonzero, the sound still plays at the current volume even when game audio is muted.
 */
int dp_host_play_ui_sound(dp_host *host, const float *l, const float *r, int frames, int bypass_mute);

/** Returns the active hardware audio output sample rate in Hz (e.g. 48000.0). */
double dp_host_output_rate(const dp_host *host);

/** Sets output playback volume cleanly in [0.0, 2.0]. */
void dp_host_set_volume(dp_host *host, float volume);

/** Enables or disables muted playback cleanly. */
void dp_host_set_muted(dp_host *host, int muted);

/** Reads a lock-free snapshot of audio buffer fill, dynamic rate adjustment, and counters. */
void dp_host_audio_stats(const dp_host *host, dp_audio_stats *out);

/** Returns the number of dropped files queued in the latest OS drag-and-drop batch. */
int dp_host_dropped_count(const dp_host *host);

/** Returns dropped file path `index`, or NULL if out of range. */
const char *dp_host_dropped_path(const dp_host *host, int index);

/** Clears all queued dropped file paths after handling them. */
void dp_host_clear_drops(dp_host *host);

/**
 * Opens an asynchronous native file-open dialog (suppressed cleanly in headless mode,
 * returning 0 immediately without opening an OS dialog). Returns 1 if launched.
 */
int dp_host_open_file_dialog(
  dp_host *host,
  const char *title,
  const char *extensions,
  int allow_many,
  int tag
);

/**
 * Opens an asynchronous native folder-picker dialog (suppressed cleanly in headless mode,
 * returning 0 immediately without opening an OS dialog). Returns 1 if launched.
 */
int dp_host_open_folder_dialog(dp_host *host, int tag);

/**
 * Opens an asynchronous native file-save dialog (suppressed cleanly in headless mode,
 * returning 0 immediately without opening an OS dialog). Returns 1 if launched.
 */
int dp_host_save_file_dialog(
  dp_host *host,
  const char *title,
  const char *default_name,
  const char *extensions,
  int tag
);

/** Returns how many files the latest completed file dialog returned. */
int dp_host_dialog_count(const dp_host *host);

/** Returns file dialog path `index`, or NULL if out of range. */
const char *dp_host_dialog_path(const dp_host *host, int index);

/** Returns the error message if the last completed dialog failed, or NULL on success/cancel. */
const char *dp_host_last_dialog_error(const dp_host *host);

/** Clears completed file dialog results and any stored dialog error after handling them. */
void dp_host_clear_dialog(dp_host *host);

/** Opens `url` in the user's default browser (suppressed cleanly in headless mode,
 *  returning 0 immediately without opening a browser). Returns 1 if launched. */
int dp_host_open_url(dp_host *host, const char *url);

/** Copies UTF-8 `text` to the OS clipboard (no-op returning 1 in headless mode). Returns 1 on success. */
int dp_host_set_clipboard_text(dp_host *host, const char *text);

/** Enables or disables OS text-input events (used while typing into catalog search). */
void dp_host_set_text_input(dp_host *host, int enabled);

/** Enables or disables renderer VSync on non-headless windows. */
void dp_host_set_vsync(dp_host *host, int enabled);

/** Sets target launcher/game refresh rate (60, 75, or 120 Hz; defaults to 60). */
void dp_host_set_refresh_hz(dp_host *host, int hz);

/** Returns the configured target refresh rate (60, 75, or 120 Hz). */
int dp_host_get_refresh_hz(const dp_host *host);

/** Returns the active display refresh rate in Hz (e.g. 60.0, 120.0, 144.0), or 0.0 when headless/unknown. */
double dp_host_display_refresh_hz(const dp_host *host);

/**
 * Enables renderer VSync for gameplay when the active display refresh rate is within +-0.5%
 * of an integer multiple (1..8) of `target_fps`, returning that integer multiple (>= 1);
 * otherwise disables VSync and returns 0. Always disables VSync in headless mode.
 */
int dp_host_set_smart_vsync(dp_host *host, double target_fps);

/** Allows (`1`) or inhibits (`0`) the OS screensaver/display sleep. Enabled by default in menus. */
void dp_host_set_screensaver(dp_host *host, int allow);

/**
 * Waits up to `timeout_ms` milliseconds for an OS window or input event without consuming it,
 * allowing static menus to idle without burning CPU/GPU. Returns 1 if an event is ready, 0 on timeout/headless.
 */
int dp_host_wait_event_timeout(dp_host *host, int timeout_ms);

/** Returns the 0-based index of the display currently hosting the window, or -1 if headless/unknown. */
int dp_host_display_index(const dp_host *host);

/** Returns the OS name of the display currently hosting the window, or NULL if headless/unknown. */
const char *dp_host_display_name(const dp_host *host);

/** Monotonic clock in nanoseconds. */
uint64_t dp_host_now_ns(void);

/** Sleeps `ns` nanoseconds for interactive frame pacing. */
void dp_host_delay_ns(uint64_t ns);

/**
 * Computes elapsed menu frame time in milliseconds (clamped to `[1, 100]` ms,
 * or fixed `16` ms when headless) and sleeps only if VSync did not already pace
 * the frame toward 60 FPS.
 */
void dp_host_pace_ui_frame(dp_host *host, uint64_t *io_last_frame_ns, uint32_t *out_dt_ms);

/** Releases audio, renderer, window, gamepad, and backend resources cleanly. */
void dp_host_close(dp_host *host);

/** Initializes platform-specific bridges (such as Android JNI HTTPS) before opening a window. */
void dp_host_init_platform(void);

/** Updates live on-screen touch button opacity cleanly (clamped 20..100). */
void dp_host_set_touch_opacity(dp_host *host, int opacity_pct);

/** Applies or clears a custom per-orientation touch layout and console mask for gameplay. */
void dp_host_set_touch_layout_custom(
  dp_host *host,
  const char *console_id,
  const dp_touch_custom_layout *custom
);

/** Copies the current computed touch overlay layout into `out`, for the window's own pixels. Returns 1 when valid. */
int dp_host_touch_layout(const dp_host *host, dp_touch_layout *out);

/**
 * Where a game played in `mode` stands in the window as it is now, in the window's own pixels, for a menu that shows it
 * behind itself: a game of `game_w` by `game_h`, whose picture is a view of `view_w` by `view_h` when it's asked how much
 * to show (`dp_host_fit_view`), and 0 by 0 when it isn't. Returns 0 where the touch buttons don't say, and the game's
 * picked size does.
 */
int dp_host_game_behind(dp_host *host, dp_touch_mode mode, int game_w, int game_h, int view_w, int view_h, dp_touch_rect *out);

/** Takes a pending touch button press once, so one press gives one tick. */
int dp_host_take_touch_press(dp_host *host);

/** Returns 1 where touch buttons can vibrate this device (Android, not headless, with a vibrator). */
int dp_host_can_touch_haptic(const dp_host *host);

/** Gives a short touch tick at `level` (1 light, 2 strong), or does nothing and returns 0 when unavailable. */
int dp_host_touch_haptic(dp_host *host, int level);

/** Injects a synthetic touch pointer event (`0.0f..1.0f` window coordinates) for `--headless` testing. */
void dp_host_inject_touch(
  dp_host *host,
  int64_t finger_id,
  dp_touch_event_kind kind,
  float norm_x,
  float norm_y
);

/** Queues a one-frame menu key press named as a DOM key (`"Enter"`, `"ArrowRight"`, `"r"`, ...) for scripted testing. */
void dp_host_inject_ui_key_name(dp_host *host, const char *key_name);

/** Queues a one-frame menu controller button press (`DP_PAD_*`) for scripted testing. */
void dp_host_inject_ui_pad(dp_host *host, dp_pad_code pad);

/** Queues a one-frame primary mouse click at viewport coordinates `(x, y)`, in a menu's pixels, for scripted testing. */
void dp_host_inject_mouse_click(dp_host *host, int x, int y);

/** Queues UTF-8 text characters for search or text fields on the next poll frame. */
void dp_host_inject_text(dp_host *host, const char *utf8);

/** Returns the platform default profile directory (`<app-files>/profile` on Android, NULL elsewhere). */
const char *dp_host_default_profile_dir(void);

/** Returns Android's extracted `nativeLibraryDir` when running on Android, or NULL elsewhere. */
const char *dp_host_android_native_lib_dir(void);

typedef void (*dp_host_lifecycle_fn)(void *userdata);

/** Registers an optional callback invoked when the OS requests backgrounding or termination cleanly. */
void dp_host_set_lifecycle_hook(dp_host *host, dp_host_lifecycle_fn fn, void *userdata);

#ifdef __cplusplus
}
#endif

#endif
