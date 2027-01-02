/*
 * SDL3 host backend for the Dreamports native launcher (Linux first).
 * Only this file includes <SDL3/SDL.h>; all SDL3 types and calls stay here.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef SDL_MAIN_HANDLED
#define SDL_MAIN_HANDLED
#endif
#include "host.h"
#include "gles2.h"
#include "net.h"
#include "sdl3_canvas.h"
#include "sdl3_gpu.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__ANDROID__)
#include <jni.h>
#include <sys/stat.h>
#endif

#define MAX_MAPPED_BUTTONS 32u
#define DP_MAX_GAMEPADS 8
#define DP_UI_SFX_VOICES 8
#define DP_PAD_COMBO_WINDOW_MS 45u
#define DP_DEFAULT_STICK_DEADZONE_PCT 22
#define DP_HOTPLUG_QUEUE_CAP 16
#define DP_TRIGGER_ENGAGE 8192
#define DP_TRIGGER_RELEASE 5120
#define MAX_PICKED_FILES 64
#define DP_TOUCH_HAPTIC_LIGHT_STRENGTH 0.35f
#define DP_TOUCH_HAPTIC_LIGHT_MS 12u
#define DP_TOUCH_HAPTIC_STRONG_STRENGTH 0.8f
#define DP_TOUCH_HAPTIC_STRONG_MS 20u

typedef struct dp_hud_slot_state {
  SDL_Texture *texture;
  int width;
  int height;
  int anchor;
  int margin_x;
  int margin_y;
  int offset_x;
  int offset_y;
  uint8_t alpha;
  int active;
} dp_hud_slot_state;

typedef struct dp_ui_sfx_voice {
  _Atomic int state; /* 0 = free, 1 = active */
  float *pcm;        /* interleaved stereo floats [cap_frames * 2] */
  int cap_frames;
  int frames;
  int pos;
  int bypass_mute;
} dp_ui_sfx_voice;

static char *dp_strdup(const char *s) {
  if (!s) return NULL;
  size_t len = strlen(s);
  char *copy = (char *)malloc(len + 1u);
  if (copy) memcpy(copy, s, len + 1u);
  return copy;
}

typedef struct dp_dialog_handoff {
  SDL_Mutex *mu;
  int closed;
  int pending;
  int ready;
  int canceled;
  int failed;
  int tag;
  char error[256];
  char *paths[MAX_PICKED_FILES];
  int count;
  char pattern[256];
  char filter_name[128];
  char default_location[256];
  SDL_DialogFileFilter filters[2];
} dp_dialog_handoff;

typedef struct button_map {
  dp_key_code dp_key;
  dp_pad_code dp_pad;
  SDL_Scancode key;
  int is_dpad;
  uint32_t bit;
} button_map;

struct dp_host {
  SDL_Window *window;
  SDL_Renderer *renderer;
  SDL_Texture *texture;
  SDL_AudioStream *audio;
  SDL_Gamepad *gamepad;
  SDL_JoystickID gamepad_id;
  SDL_Gamepad *gamepads[DP_MAX_GAMEPADS];
  SDL_JoystickID gamepad_ids[DP_MAX_GAMEPADS];
  int gamepad_count;
  SDL_JoystickID port_ids[DP_MAX_GAMEPAD_PORTS];
  uint8_t port_lstick_dir[DP_MAX_GAMEPAD_PORTS];
  uint8_t port_rstick_dir[DP_MAX_GAMEPAD_PORTS];
  uint8_t port_lt_active[DP_MAX_GAMEPAD_PORTS];
  uint8_t port_rt_active[DP_MAX_GAMEPAD_PORTS];
  int player_count;
  int stick_deadzone_pct;
  int rumble_level;
  dp_host_hotplug hotplug_queue[DP_HOTPLUG_QUEUE_CAP];
  int hotplug_head;
  int hotplug_count;
  int pad_style;

  int tex_width;
  int tex_height;
  int tex_cap_w;
  int tex_cap_h;
  int tex_scale_mode;
  uint32_t *edge_col_buf;
  int edge_col_cap;
  int has_presented;
  int in_present;
  int logical_w;
  int logical_h;
  SDL_RendererLogicalPresentation logical_mode;
  int logical_valid;

  int integer_scale;
  int display_scale;
  int native_ui;
  int headless;
  dp_gpu_mode gpu_mode;
  dp_gpu_backend *gpu;
  dp_sdl_canvas *canvas;    /* draws a menu's list (canvas.h) on the graphics card */
  SDL_Texture *canvas_tex;  /* and the menu it drew last, while that's what the window shows */
  SDL_Texture *gpu_direct_tex;
  void *gpu_direct_handle;
  int gpu_direct_w;
  int gpu_direct_h;
  int gpu_direct_active;
  int gpu_direct_flip_v;
  uint32_t *gpu_readback_buf;
  size_t gpu_readback_cap;
  int gpu_last_w;
  int gpu_last_h;
  int gpu_last_has_cpu;
  dp_display_filter display_filter;
  SDL_Texture *filter_row_tex;
  SDL_Texture *filter_col_tex;
  dp_display_filter filter_cache_mode;
  int filter_cache_src_w;
  int filter_cache_src_h;
  int filter_cache_dst_w;
  int filter_cache_dst_h;
  double sound_rate;
  double output_rate;
  dp_ui_sfx_voice *ui_voices;

  int has_touch;
  int touch_x;
  int touch_y;
  int touch_w;
  int touch_h;

  uint32_t button_count;
  int has_stick_buttons;
  button_map buttons[MAX_MAPPED_BUTTONS];

  uint8_t inj_keys[DP_KEY_COUNT];
  uint8_t prev_inj_keys[DP_KEY_COUNT];
  uint32_t inj_pad_mask;
  uint32_t prev_pad_mask;
  uint32_t inj_ui_keys;
  int inj_ui_key_set;
  uint32_t inj_ui_pad_keys;
  int inj_ui_pad_set;
  int inj_pad_connected;
  int inj_text_backspace;
  char inj_text_input[16];
  int inj_mouse_clicked;
  int inj_mouse_x;
  int inj_mouse_y;

  dp_audio audio_ring;
  int audio_ready;

  dp_system_theme system_theme;
  uint32_t clear_rgba;

  uint32_t prev_ui_keys;
  uint32_t prev_pad_ui_keys;
  int prev_mouse_down;
  int suppress_mouse_until_up;
  int mouse_has_pos;
  float last_mouse_wx;
  float last_mouse_wy;
  int prev_guide_down;
  int vsync_enabled;
  int screensaver_allowed;
  int text_input_active;
  int drag_hover;
  int drop_batch_active;
  int drop_ready;
  char *drop_paths[MAX_PICKED_FILES];
  int drop_count;

  dp_dialog_handoff *dialog_handoff;
  char *dialog_paths[MAX_PICKED_FILES];
  int dialog_count;
  char dialog_error[256];

  dp_hud_slot_state hud[DP_HUD_SLOT_COUNT];
  SDL_Texture *cover_texture;
  int cover_width;
  int cover_height;
  int cover_active;

  dp_touch_mode touch_mode;
  int touch_controls_active;
  int touch_seen;
  dp_ui_input_mode input_mode;
  int stick_ui_dir;
  uint8_t lstick_dir_mask;
  uint8_t rstick_dir_mask;
  uint8_t lt_active;
  uint8_t rt_active;
  uint32_t pad_rep_dir;
  uint64_t pad_rep_next_ms;
  uint32_t key_rep_dir;
  uint64_t key_rep_next_ms;
  int prev_touch_controls_visible;
  int touch_controls_visible;
  dp_touch_ui touch_ui;
  dp_touch_layout touch_layout;
  char touch_console_id[32];
  int has_custom_touch;
  dp_touch_custom_layout custom_touch;
  SDL_HapticID touch_haptic_id;
  SDL_Haptic *touch_haptic;
  int view_w; /* how much of the game its frames were last asked to show; 0 by 0 for a game never asked */
  int view_h;
  const dp_console_controls *controls_ref;
  dp_console_controls controls_copy;
  int has_controls_copy;

  int headless_win_w;
  int headless_win_h;

  dp_touch_pull menu_pull; /* the finger on a menu */
  float menu_finger_wx;    /* where it is, in the window's units */
  float menu_finger_wy;
  float menu_from_wx; /* where it landed */
  float menu_from_wy;
  float menu_tap_wx; /* where the last one that tapped had landed */
  float menu_tap_wy;
  int pointer_away;
  int touch_mouse_held; /* the mouse button is down only because a finger is: the system makes a mouse of the first one */
  uint64_t polls;

  SDL_Texture *touch_texture;
  int touch_tex_w;
  int touch_tex_h;
  uint64_t touch_tex_sig;
  uint32_t *touch_rgba_buf;
  size_t touch_rgba_cap;
  int touch_present_mode;

  int background_requested;
  int focus_lost; /* told so by the system: a computer with no keyboard never says a window has it */
  dp_host_lifecycle_fn lifecycle_fn;
  void *lifecycle_userdata;
  SDL_EventFilter watch_fn;

  uint64_t pad_sel_down_ms;
  uint64_t pad_start_down_ms;
  int pad_sel_held;
  int pad_start_held;
  int pad_sel_emitted;
  int pad_start_emitted;
  int pad_sel_spent;
  int pad_start_spent;
  int pad_sel_defer;
  int pad_start_defer;
  int pad_combo_before;
  int inj_pad_combo_before;
  int rebind_mode;
  SDL_Texture *settings_btn_tex;
  int settings_btn_hover;

  float ui_scale; /* what the system asks for, when it was told by hand; 0 asks the system */
  int fullscreen;
  uint64_t fullscreen_asked_ms;
  SDL_Scancode spent_key; /* a key the launcher took for itself, which the game doesn't see until it's let go */
  int picking_key; /* the next key is the one a player gives to a game's button, whatever it does otherwise */
  int pointer_hidden;
  uint64_t pointer_moved_ms;
  dp_window_place place; /* how the window stands, as last told to window_fn */
  uint64_t window_changed_ms; /* when it last moved or changed its size, or 0 once that has been told */
  dp_host_window_fn window_fn;
  void *window_userdata;
  uint64_t ui_dt_rem_ns;
  int display_index;
  char display_name[128];
  int refresh_hz;
  int vsync_interval;
  int is_browser;
};

static void SDLCALL sdl3_audio_callback(void *userdata, SDL_AudioStream *stream, int additional_amount, int total_amount) {
  (void)total_amount;
  dp_host *host = (dp_host *)userdata;
  if (!host || !host->audio_ready || additional_amount <= 0) return;

  const int frame_bytes = 2 * (int)sizeof(float);
  int remaining = (additional_amount + frame_bytes - 1) / frame_bytes;
  dp_audio_stats st;
  dp_audio_get_stats(&host->audio_ring, &st);
  float chunk[512 * 2];
  while (remaining > 0) {
    int want = remaining > 512 ? 512 : remaining;
    dp_audio_pull(&host->audio_ring, chunk, want);
    if (host->ui_voices) {
      for (int vi = 0; vi < DP_UI_SFX_VOICES; vi++) {
        dp_ui_sfx_voice *v = &host->ui_voices[vi];
        if (atomic_load_explicit(&v->state, memory_order_acquire) != 1) continue;
        int rem = v->frames - v->pos;
        int take = want < rem ? want : rem;
        float vg = (st.muted && !v->bypass_mute) ? 0.0f : st.volume;
        if (vg > 0.0f && take > 0) {
          const float *src = v->pcm + (size_t)v->pos * 2u;
          for (int k = 0; k < take * 2; k++) {
            float s = chunk[k] + src[k] * vg;
            if (s > 1.0f) s = 1.0f;
            else if (s < -1.0f) s = -1.0f;
            chunk[k] = s;
          }
        }
        v->pos += take;
        if (v->pos >= v->frames) {
          atomic_store_explicit(&v->state, 0, memory_order_release);
        }
      }
    }
    SDL_PutAudioStreamData(stream, chunk, want * frame_bytes);
    remaining -= want;
  }
}

typedef struct key_sdl_pair {
  dp_key_code dp;
  SDL_Scancode sdl;
} key_sdl_pair;

static const key_sdl_pair KEY_SDL_MAP[] = {
  { DP_KEY_A, SDL_SCANCODE_A }, { DP_KEY_B, SDL_SCANCODE_B }, { DP_KEY_C, SDL_SCANCODE_C },
  { DP_KEY_D, SDL_SCANCODE_D }, { DP_KEY_E, SDL_SCANCODE_E }, { DP_KEY_F, SDL_SCANCODE_F },
  { DP_KEY_G, SDL_SCANCODE_G }, { DP_KEY_H, SDL_SCANCODE_H }, { DP_KEY_I, SDL_SCANCODE_I },
  { DP_KEY_J, SDL_SCANCODE_J }, { DP_KEY_K, SDL_SCANCODE_K }, { DP_KEY_L, SDL_SCANCODE_L },
  { DP_KEY_M, SDL_SCANCODE_M }, { DP_KEY_N, SDL_SCANCODE_N }, { DP_KEY_O, SDL_SCANCODE_O },
  { DP_KEY_P, SDL_SCANCODE_P }, { DP_KEY_Q, SDL_SCANCODE_Q }, { DP_KEY_R, SDL_SCANCODE_R },
  { DP_KEY_S, SDL_SCANCODE_S }, { DP_KEY_T, SDL_SCANCODE_T }, { DP_KEY_U, SDL_SCANCODE_U },
  { DP_KEY_V, SDL_SCANCODE_V }, { DP_KEY_W, SDL_SCANCODE_W }, { DP_KEY_X, SDL_SCANCODE_X },
  { DP_KEY_Y, SDL_SCANCODE_Y }, { DP_KEY_Z, SDL_SCANCODE_Z },
  { DP_KEY_0, SDL_SCANCODE_0 }, { DP_KEY_1, SDL_SCANCODE_1 }, { DP_KEY_2, SDL_SCANCODE_2 },
  { DP_KEY_3, SDL_SCANCODE_3 }, { DP_KEY_4, SDL_SCANCODE_4 }, { DP_KEY_5, SDL_SCANCODE_5 },
  { DP_KEY_6, SDL_SCANCODE_6 }, { DP_KEY_7, SDL_SCANCODE_7 }, { DP_KEY_8, SDL_SCANCODE_8 },
  { DP_KEY_9, SDL_SCANCODE_9 },
  { DP_KEY_UP, SDL_SCANCODE_UP }, { DP_KEY_DOWN, SDL_SCANCODE_DOWN },
  { DP_KEY_LEFT, SDL_SCANCODE_LEFT }, { DP_KEY_RIGHT, SDL_SCANCODE_RIGHT },
  { DP_KEY_ENTER, SDL_SCANCODE_RETURN }, { DP_KEY_BACKSPACE, SDL_SCANCODE_BACKSPACE },
  { DP_KEY_SPACE, SDL_SCANCODE_SPACE }, { DP_KEY_TAB, SDL_SCANCODE_TAB },
  { DP_KEY_ESCAPE, SDL_SCANCODE_ESCAPE },
  { DP_KEY_LSHIFT, SDL_SCANCODE_LSHIFT }, { DP_KEY_RSHIFT, SDL_SCANCODE_RSHIFT },
  { DP_KEY_LCTRL, SDL_SCANCODE_LCTRL }, { DP_KEY_RCTRL, SDL_SCANCODE_RCTRL },
  { DP_KEY_LALT, SDL_SCANCODE_LALT }, { DP_KEY_RALT, SDL_SCANCODE_RALT },
  { DP_KEY_MINUS, SDL_SCANCODE_MINUS }, { DP_KEY_EQUALS, SDL_SCANCODE_EQUALS },
  { DP_KEY_LBRACKET, SDL_SCANCODE_LEFTBRACKET }, { DP_KEY_RBRACKET, SDL_SCANCODE_RIGHTBRACKET },
  { DP_KEY_SEMICOLON, SDL_SCANCODE_SEMICOLON }, { DP_KEY_APOSTROPHE, SDL_SCANCODE_APOSTROPHE },
  { DP_KEY_COMMA, SDL_SCANCODE_COMMA }, { DP_KEY_PERIOD, SDL_SCANCODE_PERIOD },
  { DP_KEY_SLASH, SDL_SCANCODE_SLASH }, { DP_KEY_BACKSLASH, SDL_SCANCODE_BACKSLASH },
  { DP_KEY_GRAVE, SDL_SCANCODE_GRAVE },
  { DP_KEY_F1, SDL_SCANCODE_F1 }, { DP_KEY_F2, SDL_SCANCODE_F2 }, { DP_KEY_F3, SDL_SCANCODE_F3 },
  { DP_KEY_F4, SDL_SCANCODE_F4 }, { DP_KEY_F5, SDL_SCANCODE_F5 }, { DP_KEY_F6, SDL_SCANCODE_F6 },
  { DP_KEY_F7, SDL_SCANCODE_F7 }, { DP_KEY_F8, SDL_SCANCODE_F8 }, { DP_KEY_F9, SDL_SCANCODE_F9 },
  { DP_KEY_F10, SDL_SCANCODE_F10 }, { DP_KEY_F11, SDL_SCANCODE_F11 }, { DP_KEY_F12, SDL_SCANCODE_F12 },
  { DP_KEY_KP_0, SDL_SCANCODE_KP_0 }, { DP_KEY_KP_1, SDL_SCANCODE_KP_1 }, { DP_KEY_KP_2, SDL_SCANCODE_KP_2 },
  { DP_KEY_KP_3, SDL_SCANCODE_KP_3 }, { DP_KEY_KP_4, SDL_SCANCODE_KP_4 }, { DP_KEY_KP_5, SDL_SCANCODE_KP_5 },
  { DP_KEY_KP_6, SDL_SCANCODE_KP_6 }, { DP_KEY_KP_7, SDL_SCANCODE_KP_7 }, { DP_KEY_KP_8, SDL_SCANCODE_KP_8 },
  { DP_KEY_KP_9, SDL_SCANCODE_KP_9 }, { DP_KEY_KP_ENTER, SDL_SCANCODE_KP_ENTER }
};

static SDL_Scancode sdl_scancode_from_dp(dp_key_code k) {
  for (size_t i = 0u; i < sizeof KEY_SDL_MAP / sizeof KEY_SDL_MAP[0]; i++) {
    if (KEY_SDL_MAP[i].dp == k) return KEY_SDL_MAP[i].sdl;
  }
  return SDL_SCANCODE_UNKNOWN;
}

static dp_key_code dp_key_from_sdl(SDL_Scancode sc) {
  for (size_t i = 0u; i < sizeof KEY_SDL_MAP / sizeof KEY_SDL_MAP[0]; i++) {
    if (KEY_SDL_MAP[i].sdl == sc) return KEY_SDL_MAP[i].dp;
  }
  return DP_KEY_NONE;
}

/* Circular radial deadzone with configurable percentage (5..40) and smooth outer rescaling. */
static void apply_radial_deadzone_i16(int16_t ix, int16_t iy, int deadzone_pct, int16_t *ox, int16_t *oy) {
  int pct = deadzone_pct < 5 ? 5 : (deadzone_pct > 40 ? 40 : deadzone_pct);
  double nx = (double)ix / 32767.0;
  double ny = (double)iy / 32767.0;
  if (nx < -1.0) nx = -1.0;
  else if (nx > 1.0) nx = 1.0;
  if (ny < -1.0) ny = -1.0;
  else if (ny > 1.0) ny = 1.0;
  double dz = (double)pct / 100.0;
  double mag = SDL_sqrt(nx * nx + ny * ny);
  if (mag <= dz || dz >= 0.99) {
    if (ox) *ox = 0;
    if (oy) *oy = 0;
    return;
  }
  double scaled = (mag - dz) / (1.0 - dz);
  if (scaled > 1.0) scaled = 1.0;
  double k = (scaled / mag) * 32767.0;
  long rx = (long)llround(nx * k);
  long ry = (long)llround(ny * k);
  if (rx < -32767) rx = -32767;
  else if (rx > 32767) rx = 32767;
  if (ry < -32767) ry = -32767;
  else if (ry > 32767) ry = 32767;
  if (ox) *ox = (int16_t)rx;
  if (oy) *oy = (int16_t)ry;
}

/* Circular radial deadzone with configurable threshold and 8-way sector hysteresis. */
static uint8_t sample_radial_stick_dirs(int16_t x, int16_t y, uint8_t prev_mask, int deadzone_pct) {
  int pct = deadzone_pct < 5 ? 5 : (deadzone_pct > 40 ? 40 : deadzone_pct);
  double nx = (double)x / 32767.0;
  double ny = (double)y / 32767.0;
  if (nx < -1.0) nx = -1.0;
  if (nx > 1.0) nx = 1.0;
  if (ny < -1.0) ny = -1.0;
  if (ny > 1.0) ny = 1.0;
  double mag = SDL_sqrt(nx * nx + ny * ny);
  double engage = (double)pct / 100.0;
  double release = engage * 0.72;
  if (release < 0.03) release = 0.03;
  double mag_thresh = prev_mask ? release : engage;
  if (mag < mag_thresh) return 0u;
  double ax = SDL_fabs(nx) / mag;
  double ay = SDL_fabs(ny) / mag;
  double hx = (prev_mask & 0x03u) ? 0.34 : 0.40;
  double hy = (prev_mask & 0x0Cu) ? 0.34 : 0.40;
  uint8_t m = 0u;
  if (ax >= hx) m |= (nx < 0.0) ? 0x01u : 0x02u;
  if (ay >= hy) m |= (ny < 0.0) ? 0x04u : 0x08u;
  if (m == 0u) {
    if (ax >= ay) m |= (nx < 0.0) ? 0x01u : 0x02u;
    else m |= (ny < 0.0) ? 0x04u : 0x08u;
  }
  return m;
}

static uint8_t step_trigger_hyst(int16_t val, uint8_t prev) {
  return prev ? (val >= DP_TRIGGER_RELEASE ? 1u : 0u) : (val > DP_TRIGGER_ENGAGE ? 1u : 0u);
}

static uint32_t sample_sdl_pad_mask_state(
  SDL_Gamepad *pad,
  int16_t lx, int16_t ly, int16_t rx, int16_t ry, int16_t lt, int16_t rt,
  int deadzone_pct,
  uint8_t *lstick_dir, uint8_t *rstick_dir, uint8_t *lt_act, uint8_t *rt_act
) {
  if (!pad) return 0u;
  uint32_t m = 0u;
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH)) m |= (1u << DP_PAD_A);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST)) m |= (1u << DP_PAD_B);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST)) m |= (1u << DP_PAD_X);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_NORTH)) m |= (1u << DP_PAD_Y);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) m |= (1u << DP_PAD_LB);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) m |= (1u << DP_PAD_RB);
  *lt_act = step_trigger_hyst(lt, *lt_act);
  *rt_act = step_trigger_hyst(rt, *rt_act);
  if (*lt_act) m |= (1u << DP_PAD_LT);
  if (*rt_act) m |= (1u << DP_PAD_RT);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK)) m |= (1u << DP_PAD_BACK);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_START)) m |= (1u << DP_PAD_START);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_STICK)) m |= (1u << DP_PAD_LS);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK)) m |= (1u << DP_PAD_RS);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP)) m |= (1u << DP_PAD_DPAD_UP);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN)) m |= (1u << DP_PAD_DPAD_DOWN);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT)) m |= (1u << DP_PAD_DPAD_LEFT);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) m |= (1u << DP_PAD_DPAD_RIGHT);
  *lstick_dir = sample_radial_stick_dirs(lx, ly, *lstick_dir, deadzone_pct);
  *rstick_dir = sample_radial_stick_dirs(rx, ry, *rstick_dir, deadzone_pct);
  if (*lstick_dir & 0x04u) m |= (1u << DP_PAD_LSTICK_UP);
  if (*lstick_dir & 0x08u) m |= (1u << DP_PAD_LSTICK_DOWN);
  if (*lstick_dir & 0x01u) m |= (1u << DP_PAD_LSTICK_LEFT);
  if (*lstick_dir & 0x02u) m |= (1u << DP_PAD_LSTICK_RIGHT);
  if (*rstick_dir & 0x04u) m |= (1u << DP_PAD_RSTICK_UP);
  if (*rstick_dir & 0x08u) m |= (1u << DP_PAD_RSTICK_DOWN);
  if (*rstick_dir & 0x01u) m |= (1u << DP_PAD_RSTICK_LEFT);
  if (*rstick_dir & 0x02u) m |= (1u << DP_PAD_RSTICK_RIGHT);
  return m;
}

static uint32_t sample_sdl_pad_mask(dp_host *host, SDL_Gamepad *pad, int16_t lx, int16_t ly, int16_t rx, int16_t ry, int16_t lt, int16_t rt) {
  if (!pad || !host) return 0u;
  return sample_sdl_pad_mask_state(
    pad, lx, ly, rx, ry, lt, rt, host->stick_deadzone_pct,
    &host->lstick_dir_mask, &host->rstick_dir_mask, &host->lt_active, &host->rt_active
  );
}

static void set_err(char *buf, size_t size, const char *prefix, const char *detail) {
  if (!buf || !size) return;
  if (detail && detail[0]) snprintf(buf, size, "%s: %s", prefix, detail);
  else snprintf(buf, size, "%s", prefix);
}

static void init_button_map(dp_host *host, const dp_host_config *config) {
  dp_console_controls resolved;
  const dp_console_controls *cc = config->controls;
  if (!cc) {
    dp_controls_resolve(NULL, NULL, NULL, config->buttons, config->button_count, &resolved);
    cc = &resolved;
  }
  host->controls_copy = *cc;
  host->has_controls_copy = 1;
  host->controls_ref = &host->controls_copy;

  uint32_t n = cc->button_count > MAX_MAPPED_BUTTONS ? MAX_MAPPED_BUTTONS : cc->button_count;
  host->button_count = n;
  host->has_stick_buttons = 0;

  for (uint32_t i = 0u; i < n; i++) {
    const dp_button_binding *b = &cc->buttons[i];
    button_map *m = &host->buttons[i];
    m->dp_key = b->key;
    m->dp_pad = b->pad;
    m->key = sdl_scancode_from_dp(b->key);
    m->bit = dp_controls_button_bit(cc->console_id, b->name, i);
    m->is_dpad = 0;
    if (strncmp(b->name, "STICK_", 6) == 0) host->has_stick_buttons = 1;
    if (strcmp(b->name, "LEFT") == 0) m->is_dpad = 1;
    else if (strcmp(b->name, "RIGHT") == 0) m->is_dpad = 2;
    else if (strcmp(b->name, "UP") == 0) m->is_dpad = 3;
    else if (strcmp(b->name, "DOWN") == 0) m->is_dpad = 4;
  }
}

static dp_system_theme dp_sys_theme_from_sdl(SDL_SystemTheme theme) {
  switch (theme) {
    case SDL_SYSTEM_THEME_LIGHT: return DP_SYSTEM_THEME_LIGHT;
    case SDL_SYSTEM_THEME_DARK: return DP_SYSTEM_THEME_DARK;
    case SDL_SYSTEM_THEME_UNKNOWN:
    default: return DP_SYSTEM_THEME_UNKNOWN;
  }
}

static int pad_style_from_sdl(SDL_Gamepad *pad) {
  if (!pad) return 0;
  switch (SDL_GetGamepadType(pad)) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
      return 1;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
      return 2;
    default:
      return 0;
  }
}

static void reset_pad_transient_state(dp_host *host) {
  if (!host) return;
  host->stick_ui_dir = 0;
  host->lstick_dir_mask = 0u;
  host->rstick_dir_mask = 0u;
  host->lt_active = 0u;
  host->rt_active = 0u;
  host->pad_rep_dir = 0u;
  host->pad_rep_next_ms = 0u;
  host->prev_pad_ui_keys = 0u;
  host->prev_guide_down = 0;
  host->pad_sel_down_ms = 0u;
  host->pad_start_down_ms = 0u;
  host->pad_sel_held = 0;
  host->pad_start_held = 0;
  host->pad_sel_emitted = 0;
  host->pad_start_emitted = 0;
  host->pad_sel_spent = 0;
  host->pad_start_spent = 0;
  host->pad_sel_defer = 0;
  host->pad_start_defer = 0;
  host->pad_combo_before = 0;
  host->prev_pad_mask = host->inj_pad_mask;
}

static int find_gamepad_slot(const dp_host *host, SDL_JoystickID id) {
  if (!host) return -1;
  for (int i = 0; i < host->gamepad_count; i++) {
    if (host->gamepad_ids[i] == id) return i;
  }
  return -1;
}

static int find_gamepad_port(const dp_host *host, SDL_JoystickID id) {
  if (!host || id == 0) return -1;
  for (int p = 0; p < DP_MAX_GAMEPAD_PORTS; p++) {
    if (host->port_ids[p] == id) return p;
  }
  return -1;
}

static SDL_Gamepad *gamepad_for_port(const dp_host *host, int port) {
  if (!host || port < 0 || port >= DP_MAX_GAMEPAD_PORTS) return NULL;
  SDL_JoystickID id = host->port_ids[port];
  if (id == 0) return NULL;
  int idx = find_gamepad_slot(host, id);
  return idx >= 0 ? host->gamepads[idx] : NULL;
}

static void push_hotplug_event(dp_host *host, int connected, int port, int style, const char *name) {
  if (!host) return;
  int tail = (host->hotplug_head + host->hotplug_count) % DP_HOTPLUG_QUEUE_CAP;
  if (host->hotplug_count == DP_HOTPLUG_QUEUE_CAP) {
    host->hotplug_head = (host->hotplug_head + 1) % DP_HOTPLUG_QUEUE_CAP;
  } else {
    host->hotplug_count++;
  }
  dp_host_hotplug *e = &host->hotplug_queue[tail];
  memset(e, 0, sizeof *e);
  e->connected = connected ? 1 : 0;
  e->port = port;
  e->pad_style = style;
  snprintf(e->name, sizeof e->name, "%s", (name && name[0]) ? name : "Controller");
}

static void focus_gamepad_slot(dp_host *host, int idx) {
  if (!host || idx < 0 || idx >= host->gamepad_count) return;
  if (host->gamepad == host->gamepads[idx] && host->gamepad_id == host->gamepad_ids[idx]) return;
  host->gamepad = host->gamepads[idx];
  host->gamepad_id = host->gamepad_ids[idx];
  host->pad_style = pad_style_from_sdl(host->gamepad);
  reset_pad_transient_state(host);
}

static void clear_active_gamepad(dp_host *host) {
  if (!host) return;
  host->gamepad = NULL;
  host->gamepad_id = 0;
  host->pad_style = 0;
  reset_pad_transient_state(host);
}

static void sync_active_gamepad_to_players(dp_host *host) {
  if (!host) return;
  if (host->player_count > 1) {
    int slot = host->port_ids[0] != 0 ? find_gamepad_slot(host, host->port_ids[0]) : -1;
    if (slot >= 0) focus_gamepad_slot(host, slot);
    else if (host->gamepad) clear_active_gamepad(host);
    return;
  }
  if (host->gamepad) return;
  int fallback = -1;
  for (int p = 0; p < DP_MAX_GAMEPAD_PORTS; p++) {
    if (host->port_ids[p] != 0) {
      fallback = find_gamepad_slot(host, host->port_ids[p]);
      if (fallback >= 0) break;
    }
  }
  if (fallback < 0 && host->gamepad_count > 0) fallback = 0;
  if (fallback >= 0) focus_gamepad_slot(host, fallback);
}

/* A controller keeps its port when the one before it is unplugged. A game that begins, or goes on after a menu, with
 * nothing in port 0 would then leave player 1 with no controller, so the first one there is moves to it. */
static void give_player_one_a_gamepad(dp_host *host) {
  if (host->port_ids[0] != 0) return;
  for (int p = 1; p < DP_MAX_GAMEPAD_PORTS; p++) {
    int slot = find_gamepad_slot(host, host->port_ids[p]);
    if (host->port_ids[p] == 0 || slot < 0) continue;
    host->port_ids[0] = host->port_ids[p];
    host->port_ids[p] = 0;
    host->port_lstick_dir[0] = host->port_rstick_dir[0] = 0u;
    host->port_lt_active[0] = host->port_rt_active[0] = 0u;
    host->port_lstick_dir[p] = host->port_rstick_dir[p] = 0u;
    host->port_lt_active[p] = host->port_rt_active[p] = 0u;
    (void)SDL_SetGamepadPlayerIndex(host->gamepads[slot], 0);
    return;
  }
}

static void add_gamepad_id(dp_host *host, SDL_JoystickID id, int emit_event) {
  if (!host || host->gamepad_count >= DP_MAX_GAMEPADS) return;
  if (find_gamepad_slot(host, id) >= 0) return;
  SDL_Gamepad *pad = SDL_OpenGamepad(id);
  if (!pad) return;
  int slot = host->gamepad_count++;
  host->gamepads[slot] = pad;
  host->gamepad_ids[slot] = id;

  int assigned_port = -1;
  for (int p = 0; p < DP_MAX_GAMEPAD_PORTS; p++) {
    if (host->port_ids[p] == 0) {
      host->port_ids[p] = id;
      host->port_lstick_dir[p] = 0u;
      host->port_rstick_dir[p] = 0u;
      host->port_lt_active[p] = 0u;
      host->port_rt_active[p] = 0u;
      assigned_port = p;
      (void)SDL_SetGamepadPlayerIndex(pad, p);
      break;
    }
  }
  if (emit_event) {
    push_hotplug_event(host, 1, assigned_port, pad_style_from_sdl(pad), SDL_GetGamepadName(pad));
  }
  if (host->player_count > 1) {
    if (assigned_port == 0) sync_active_gamepad_to_players(host);
  } else if (!host->gamepad) {
    focus_gamepad_slot(host, slot);
  }
}

static void remove_gamepad_id(dp_host *host, SDL_JoystickID id, int emit_event) {
  if (!host) return;
  int idx = find_gamepad_slot(host, id);
  if (idx < 0) return;
  int port = find_gamepad_port(host, id);
  int style = pad_style_from_sdl(host->gamepads[idx]);
  char name_buf[128];
  const char *raw_name = SDL_GetGamepadName(host->gamepads[idx]);
  snprintf(name_buf, sizeof name_buf, "%s", (raw_name && raw_name[0]) ? raw_name : "Controller");

  int was_active = (host->gamepad_id == id);
  SDL_CloseGamepad(host->gamepads[idx]);
  for (int i = idx; i + 1 < host->gamepad_count; i++) {
    host->gamepads[i] = host->gamepads[i + 1];
    host->gamepad_ids[i] = host->gamepad_ids[i + 1];
  }
  host->gamepad_count--;
  host->gamepads[host->gamepad_count] = NULL;
  host->gamepad_ids[host->gamepad_count] = 0;

  if (port >= 0 && port < DP_MAX_GAMEPAD_PORTS) {
    host->port_ids[port] = 0;
    host->port_lstick_dir[port] = 0u;
    host->port_rstick_dir[port] = 0u;
    host->port_lt_active[port] = 0u;
    host->port_rt_active[port] = 0u;
  }
  if (emit_event) {
    push_hotplug_event(host, 0, port, style, name_buf);
  }
  if (was_active) {
    clear_active_gamepad(host);
    int fallback = -1;
    if (host->player_count > 1) {
      if (host->port_ids[0] != 0) fallback = find_gamepad_slot(host, host->port_ids[0]);
    } else {
      for (int p = 0; p < DP_MAX_GAMEPAD_PORTS; p++) {
        if (host->port_ids[p] != 0) {
          fallback = find_gamepad_slot(host, host->port_ids[p]);
          if (fallback >= 0) break;
        }
      }
      if (fallback < 0 && host->gamepad_count > 0) fallback = 0;
    }
    if (fallback >= 0) focus_gamepad_slot(host, fallback);
  }
}

static void open_all_gamepads(dp_host *host) {
  if (!host) return;
  int count = 0;
  SDL_JoystickID *ids = SDL_GetGamepads(&count);
  if (!ids) return;
  for (int i = 0; i < count && host->gamepad_count < DP_MAX_GAMEPADS; i++) {
    add_gamepad_id(host, ids[i], 0);
  }
  SDL_free(ids);
}

static int set_logical_presentation_cached(dp_host *host, int w, int h, SDL_RendererLogicalPresentation mode) {
  if (!host || !host->renderer) return 0;
  if (host->logical_valid && host->logical_w == w && host->logical_h == h && host->logical_mode == mode) {
    return 1;
  }
  if (!SDL_SetRenderLogicalPresentation(host->renderer, w, h, mode)) return 0;
  host->logical_w = w;
  host->logical_h = h;
  host->logical_mode = mode;
  host->logical_valid = 1;
  return 1;
}

static void set_tex_scale_mode_cached(dp_host *host, SDL_ScaleMode mode) {
  if (!host || !host->texture) return;
  if (host->tex_scale_mode == (int)mode) return;
  SDL_SetTextureScaleMode(host->texture, mode);
  host->tex_scale_mode = (int)mode;
}

static int update_logical_presentation(dp_host *host) {
  if (!host || !host->renderer) return 0;
  if (host->native_ui) {
    return set_logical_presentation_cached(host, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
  }
  SDL_RendererLogicalPresentation mode = host->integer_scale
    ? SDL_LOGICAL_PRESENTATION_INTEGER_SCALE
    : SDL_LOGICAL_PRESENTATION_LETTERBOX;
  return set_logical_presentation_cached(host, host->tex_width, host->tex_height, mode);
}

static int apply_presentation(dp_host *host, int w, int h) {
  if (w <= 0 || h <= 0) return 0;
  if (!host->texture || w > host->tex_cap_w || h > host->tex_cap_h) {
    int cap_w = w > host->tex_cap_w ? w : host->tex_cap_w;
    int cap_h = h > host->tex_cap_h ? h : host->tex_cap_h;
    if (host->native_ui && host->texture) {
      /* Grow in 64 px steps during live window resize drags to avoid per-pixel texture reallocation. */
      cap_w = (cap_w + 63) & ~63;
      cap_h = (cap_h + 63) & ~63;
    }
    if (host->texture) {
      SDL_DestroyTexture(host->texture);
      host->texture = NULL;
    }
    host->texture = SDL_CreateTexture(host->renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, cap_w, cap_h);
    if (!host->texture) {
      host->tex_cap_w = 0;
      host->tex_cap_h = 0;
      host->tex_scale_mode = -1;
      return 0;
    }
    host->tex_cap_w = cap_w;
    host->tex_cap_h = cap_h;
    host->tex_scale_mode = -1;
    set_tex_scale_mode_cached(host, SDL_SCALEMODE_NEAREST);
  }
  host->tex_width = w;
  host->tex_height = h;
  return update_logical_presentation(host);
}

static int choose_scale(int w, int h, int requested) {
  if (requested > 0) return requested;
  int scale = 1;
  while (scale < 4 && w * (scale + 1) <= 1280 && h * (scale + 1) <= 800) scale++;
  return scale;
}

static int is_android_platform(void) {
#if defined(__ANDROID__)
  return 1;
#else
  return 0;
#endif
}

/* On Android SDL lists the phone's own vibrator as a haptic device named this. A computer also lists controllers and
   wheels, which must never be used for touch, so only Android takes a device at all. */
static void probe_touch_haptic(dp_host *host) {
  if (!host || host->headless || !is_android_platform()) return;
  if (!SDL_InitSubSystem(SDL_INIT_HAPTIC)) return;
  int count = 0;
  SDL_HapticID *ids = SDL_GetHaptics(&count);
  if (!ids) return;
  for (int i = 0; i < count; i++) {
    const char *name = SDL_GetHapticNameForID(ids[i]);
    if (name && strcmp(name, "VIBRATOR_SERVICE") == 0) {
      host->touch_haptic_id = ids[i];
      break;
    }
  }
  SDL_free(ids);
}

/* Whether a size for the window was asked for by hand, which goes before the one it had the last time. */
static int window_size_asked(const dp_host_config *config) {
  return config->window_scale > 0 || (config->headless_win_w > 0 && config->headless_win_h > 0);
}

static void choose_initial_window_size(const dp_host_config *config, int *out_w, int *out_h) {
  if (config->headless) {
    int scale = choose_scale(config->screen_width, config->screen_height, config->window_scale);
    *out_w = config->headless_win_w > 0 ? config->headless_win_w : config->screen_width * scale;
    *out_h = config->headless_win_h > 0 ? config->headless_win_h : config->screen_height * scale;
    return;
  }
  if (config->headless_win_w > 0 && config->headless_win_h > 0) {
    *out_w = config->headless_win_w;
    *out_h = config->headless_win_h;
    return;
  }
  if (config->window_scale > 0) {
    int scale = choose_scale(config->screen_width, config->screen_height, config->window_scale);
    *out_w = config->screen_width * scale;
    *out_h = config->screen_height * scale;
    return;
  }
  SDL_Rect usable;
  SDL_DisplayID primary = SDL_GetPrimaryDisplay();
  /* larger where the system counts windows in pixels and asks for larger ones; in points it asks for nothing here */
  float step = dp_screen_scale_step(config->ui_scale > 0.0f ? config->ui_scale : primary ? SDL_GetDisplayContentScale(primary) : 1.0f);
  int w = (int)(1280.0f * step);
  int h = (int)(760.0f * step);
  if (primary && SDL_GetDisplayUsableBounds(primary, &usable)) {
    int max_w = (usable.w * 85) / 100;
    int max_h = (usable.h * 85) / 100;
    if (max_w >= 640 && w > max_w) w = max_w;
    if (max_h >= 400 && h > max_h) h = max_h;
  }
  if (w < 640) w = 640;
  if (h < 400) h = 400;
  *out_w = w;
  *out_h = h;
}

static void free_ui_voices(dp_host *host) {
  if (!host || !host->ui_voices) return;
  for (int i = 0; i < DP_UI_SFX_VOICES; i++) {
    free(host->ui_voices[i].pcm);
  }
  free(host->ui_voices);
  host->ui_voices = NULL;
}

static int ensure_ui_voices(dp_host *host) {
  if (!host) return 0;
  if (host->ui_voices) return 1;
  int cap = (int)SDL_ceil(host->output_rate * 0.5);
  if (cap < 16384) cap = 16384;
  if (cap > 65536) cap = 65536;
  dp_ui_sfx_voice *pool = (dp_ui_sfx_voice *)calloc(DP_UI_SFX_VOICES, sizeof(*pool));
  if (!pool) return 0;
  for (int i = 0; i < DP_UI_SFX_VOICES; i++) {
    atomic_init(&pool[i].state, 0);
    pool[i].cap_frames = cap;
    pool[i].pcm = (float *)calloc((size_t)cap * 2u, sizeof(float));
    if (!pool[i].pcm) {
      host->ui_voices = pool;
      free_ui_voices(host);
      return 0;
    }
  }
  host->ui_voices = pool;
  return 1;
}

static int open_audio_stream(dp_host *host, double sound_rate, float volume, int muted, char *error_buf, size_t error_size) {
  SDL_AudioSpec hw_spec;
  SDL_zero(hw_spec);
  int dev_rate = 48000;
  if (SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &hw_spec, NULL) && hw_spec.freq > 0) {
    dev_rate = hw_spec.freq;
  }
  host->sound_rate = sound_rate > 0.0 ? sound_rate : 48000.0;
  host->output_rate = (double)dev_rate;
  if (!dp_audio_init(&host->audio_ring, host->sound_rate, host->output_rate)) {
    set_err(error_buf, error_size, "dp_audio_init failed", NULL);
    return 0;
  }
  dp_audio_set_start_hold(&host->audio_ring, 1);
  (void)ensure_ui_voices(host);
  host->audio_ready = 1;
  dp_audio_set_volume(&host->audio_ring, volume);
  dp_audio_set_muted(&host->audio_ring, muted);

  SDL_AudioSpec spec;
  spec.format = SDL_AUDIO_F32;
  spec.channels = 2;
  spec.freq = dev_rate;
  host->audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, sdl3_audio_callback, host);
  if (!host->audio) {
    set_err(error_buf, error_size, "SDL_OpenAudioDeviceStream failed", SDL_GetError());
    dp_audio_free(&host->audio_ring);
    host->audio_ready = 0;
    return 0;
  }
  SDL_ResumeAudioStreamDevice(host->audio);
  return 1;
}

static void get_host_window_size(const dp_host *host, int *out_w, int *out_h) {
  int w = 0, h = 0;
  if (host && host->window) SDL_GetWindowSize(host->window, &w, &h);
  if (w <= 0) w = (host && host->headless && host->headless_win_w > 0) ? host->headless_win_w : (host ? host->tex_width : 640);
  if (h <= 0) h = (host && host->headless && host->headless_win_h > 0) ? host->headless_win_h : (host ? host->tex_height : 400);
  if (w <= 0) w = 640;
  if (h <= 0) h = 400;
  *out_w = w;
  *out_h = h;
}

/* The window's size in its own pixels: a system that counts windows in points (macOS, Wayland) has more of them than
   points on a dense screen, and one that counts in pixels has as many. */
static void get_real_size(const dp_host *host, int *out_w, int *out_h) {
  int w = 0, h = 0;
  if (host && host->window && SDL_GetWindowSizeInPixels(host->window, &w, &h) && w > 0 && h > 0) {
    *out_w = w;
    *out_h = h;
    return;
  }
  get_host_window_size(host, out_w, out_h);
}

/* What the system asks for on the window's screen: 2 where everything is to be twice as large, 1 for nothing. */
static float get_system_scale(const dp_host *host) {
  if (!host) return 1.0f;
  if (host->ui_scale > 0.0f) return host->ui_scale;
  if (host->headless || !host->window) return 1.0f;
  float asked = SDL_GetWindowDisplayScale(host->window);
  return asked > 0.0f ? asked : 1.0f;
}

void dp_host_window_size(const dp_host *host, int *out_w, int *out_h) {
  int w = 0, h = 0;
  get_real_size(host, &w, &h);
  if (out_w) *out_w = w;
  if (out_h) *out_h = h;
}

float dp_host_menu_scale(const dp_host *host) {
  int w = 0, h = 0;
  get_real_size(host, &w, &h);
  return dp_menu_scale_for(w, h, get_system_scale(host));
}

void dp_host_menu_size(const dp_host *host, int *out_w, int *out_h) {
  int w = 0, h = 0;
  get_real_size(host, &w, &h);
  float k = dp_menu_scale_for(w, h, get_system_scale(host));
  if (out_w) *out_w = dp_menu_side(w, k);
  if (out_h) *out_h = dp_menu_side(h, k);
}

/* A place in the window as the system tells it, in the window's own pixels. */
static void real_from_window(const dp_host *host, float wx, float wy, float *out_x, float *out_y) {
  int ww = 0, wh = 0, rw = 0, rh = 0;
  get_host_window_size(host, &ww, &wh);
  get_real_size(host, &rw, &rh);
  *out_x = wx * (float)rw / (float)ww;
  *out_y = wy * (float)rh / (float)wh;
}

/* How a picture made of a menu's pixels is enlarged: a whole number of times it stays as it is, and otherwise only the
   edges of its pixels are blended. */
static SDL_ScaleMode menu_scale_mode(float k) {
  if (k == (float)(int)k) return SDL_SCALEMODE_NEAREST;
#if SDL_VERSION_ATLEAST(3, 4, 0)
  return SDL_SCALEMODE_PIXELART;
#else
  return SDL_SCALEMODE_LINEAR;
#endif
}

/* Where a picture of a menu's size lies in a window drawn as `area_w` by `area_h`: from its top left corner at the
   menus' scale, or stretched over all of it when the window has changed since the picture was drawn. */
static void menu_picture_rect(const dp_host *host, int pic_w, int pic_h, int area_w, int area_h, SDL_FRect *out) {
  int rw = 0, rh = 0;
  get_real_size(host, &rw, &rh);
  float k = dp_menu_scale_for(rw, rh, get_system_scale(host));
  out->x = 0.0f;
  out->y = 0.0f;
  out->w = (float)area_w;
  out->h = (float)area_h;
  if (pic_w == dp_menu_side(rw, k) && pic_h == dp_menu_side(rh, k)) {
    out->w = (float)pic_w * k * (float)area_w / (float)rw;
    out->h = (float)pic_h * k * (float)area_h / (float)rh;
  }
}

void dp_host_set_native_ui(dp_host *host, int enabled) {
  if (!host) return;
  int next = enabled ? 1 : 0;
  if (host->native_ui == next) return;
  host->native_ui = next;
  (void)update_logical_presentation(host);
}

/* Whether a game played in `mode` shows the touch buttons now. */
static int touch_buttons_shown(const dp_host *host, dp_touch_mode mode) {
  return dp_touch_ui_should_show(mode, is_android_platform(), host->touch_seen, host->gamepad != NULL);
}

/* Whether a game played in `mode` stands in the room of the touch buttons, whatever its picked size: always on a touch
   screen, also while they're put away for a controller. */
static int touch_room_used(const dp_host *host, dp_touch_mode mode) {
  return mode == DP_TOUCH_MODE_ON || (mode != DP_TOUCH_MODE_OFF && (is_android_platform() || host->touch_seen));
}

static int touch_overlay_active(const dp_host *host) {
  return host && host->touch_controls_active && touch_room_used(host, host->touch_mode);
}

float dp_host_screen_step(const dp_host *host) {
  return dp_screen_scale_step(get_system_scale(host));
}

/* A side to keep clear, from the window's units, which are fewer than its pixels on some dense screens, to its pixels:
   never less than all of it. */
static int real_inset(int inset, int real_side, int win_side) {
  return inset > 0 && win_side > 0 ? (int)SDL_ceil((double)inset * (double)real_side / (double)win_side) : 0;
}

/* Lays the touch buttons, when they're `shown`, and a game of `game_w` by `game_h` out in the window as it is now, in its
   own pixels, the buttons as large as the screen asks for. */
static void lay_touch_out(dp_host *host, int game_w, int game_h, int shown, dp_touch_layout *out) {
  int win_w = 0, win_h = 0;
  get_real_size(host, &win_w, &win_h);

  dp_touch_safe_area sa;
  memset(&sa, 0, sizeof sa);
  SDL_Rect srect;
  if (host->window && SDL_GetWindowSafeArea(host->window, &srect)) {
    int units_w = 0, units_h = 0;
    get_host_window_size(host, &units_w, &units_h);
    sa.left = real_inset(srect.x, win_w, units_w);
    sa.top = real_inset(srect.y, win_h, units_h);
    sa.right = real_inset(units_w - (srect.x + srect.w), win_w, units_w);
    sa.bottom = real_inset(units_h - (srect.y + srect.h), win_h, units_h);
  }

  if (host->has_custom_touch) {
    dp_touch_ui_compute_layout_custom(
      win_w, win_h, dp_screen_scale_step(get_system_scale(host)), &sa,
      game_w, game_h, shown,
      host->touch_console_id[0] ? host->touch_console_id : NULL,
      &host->custom_touch, out
    );
  } else {
    dp_touch_ui_compute_layout(win_w, win_h, dp_screen_scale_step(get_system_scale(host)), &sa, game_w, game_h, shown, out);
  }
}

/* Lays the touch buttons and the game's picture out. The room is measured for the game's original screen, and a frame
   that shows more of the game reaches around it. */
static void refresh_touch_layout(dp_host *host) {
  if (!host) return;
  int vis = host->touch_controls_active && touch_buttons_shown(host, host->touch_mode);
  if (!vis && host->prev_touch_controls_visible) {
    dp_touch_ui_release_all(&host->touch_ui);
  }
  host->prev_touch_controls_visible = vis;
  host->touch_controls_visible = vis;

  int gw = host->touch_ui.game_w > 0 ? host->touch_ui.game_w : (host->tex_width > 0 ? host->tex_width : 240);
  int gh = host->touch_ui.game_h > 0 ? host->touch_ui.game_h : (host->tex_height > 0 ? host->tex_height : 160);
  lay_touch_out(host, gw, gh, vis, &host->touch_layout);
  if (host->view_w > 0) dp_touch_ui_place_view(&host->touch_layout, host->tex_width, host->tex_height);
}

int dp_host_game_behind(dp_host *host, dp_touch_mode mode, int game_w, int game_h, int view_w, int view_h, dp_touch_rect *out) {
  if (!host || !out || game_w <= 0 || game_h <= 0 || !touch_room_used(host, mode)) return 0;
  dp_touch_layout layout;
  lay_touch_out(host, game_w, game_h, touch_buttons_shown(host, mode), &layout);
  dp_touch_ui_place_view(&layout, view_w, view_h);
  *out = layout.game_rect;
  return 1;
}

int dp_host_fit_view(dp_host *host, int max_w, int max_h, int *out_w, int *out_h) {
  if (!host || !out_w || !out_h) return 0;
  const int game_w = host->touch_ui.game_w, game_h = host->touch_ui.game_h;
  if (touch_overlay_active(host)) {
    /* touch buttons give the game the room they leave, whatever its picked size */
    refresh_touch_layout(host);
    dp_touch_ui_view_size(&host->touch_layout, game_w, game_h, max_w, max_h, out_w, out_h);
  } else {
    int win_w = 0, win_h = 0;
    get_real_size(host, &win_w, &win_h);
    dp_display_wideview_size(win_w, win_h, game_w, game_h, max_w, max_h, host->display_scale, host->integer_scale,
                             dp_host_screen_step(host), out_w, out_h);
  }
  int changed = *out_w != host->view_w || *out_h != host->view_h;
  host->view_w = *out_w;
  host->view_h = *out_h;
  return changed;
}

/* A place in the window, in the pixels of the menu it shows. */
static int menu_from_window(const dp_host *host, float wx, float wy, float *out_x, float *out_y) {
  if (!host->native_ui) return host->renderer && SDL_RenderCoordinatesFromWindow(host->renderer, wx, wy, out_x, out_y);
  const float k = dp_host_menu_scale(host);
  real_from_window(host, wx, wy, out_x, out_y);
  *out_x /= k;
  *out_y /= k;
  return 1;
}

/* The time a finger on a menu and the rows' glide go by: with no window every poll is a sixtieth of a second, so that a
   run comes out the same every time. */
static uint64_t menu_clock_ms(const dp_host *host) {
  return host->headless ? host->polls * 16u : SDL_GetTicks();
}

/* When a touch event happened, by that clock. */
static uint64_t touch_event_ms(const dp_host *host, const SDL_Event *ev) {
  const uint64_t now = menu_clock_ms(host), at = ev->tfinger.timestamp / 1000000u;
  return host->headless || at > now || at + 1000u < now ? now : at;
}

void dp_host_hold_finger(dp_host *host) {
  if (host) dp_touch_pull_hold(&host->menu_pull);
}

void dp_host_finger_upright(dp_host *host) {
  if (host) dp_touch_pull_upright(&host->menu_pull);
}

void dp_host_stop_glide(dp_host *host) {
  if (host) dp_touch_pull_stop(&host->menu_pull);
}

static void handle_touch_pointer(dp_host *host, uint64_t fid, dp_touch_event_kind kind, float norm_x, float norm_y, uint64_t ms) {
  if (!host) return;

  if (!host->touch_controls_active) {
    /* in a menu a finger is where the pointer would be, in the window's units */
    dp_touch_pull *pull = &host->menu_pull;
    const int was_down = pull->down;
    int win_w = 0, win_h = 0;
    get_host_window_size(host, &win_w, &win_h);
    const float wx = norm_x * (float)win_w, wy = norm_y * (float)win_h;
    float x = 0.0f, y = 0.0f;
    if (!menu_from_window(host, wx, wy, &x, &y)) return;
    dp_touch_pull_pointer(pull, fid, x, y, kind, ms);
    if (pull->finger_id != fid || (!was_down && !pull->down)) return;
    host->menu_finger_wx = wx;
    host->menu_finger_wy = wy;
    if (!was_down) {
      host->menu_from_wx = wx;
      host->menu_from_wy = wy;
      host->pointer_away = pull->no_tap;
    } else if (pull->pulled && !pull->held) {
      host->pointer_away = 1;
    }
    if (!pull->down && pull->tapped) {
      host->menu_tap_wx = host->menu_from_wx;
      host->menu_tap_wy = host->menu_from_wy;
    }
    return;
  }

  if (kind == DP_TOUCH_DOWN) host->touch_seen = 1;
  refresh_touch_layout(host);
  if (touch_overlay_active(host)) {
    dp_touch_ui_handle_pointer(&host->touch_ui, &host->touch_layout, fid, norm_x * (float)host->touch_layout.win_w,
                               norm_y * (float)host->touch_layout.win_h, kind);
  }
}

static int present_texture(dp_host *host, int show);

static bool SDLCALL sdl_lifecycle_watch(void *userdata, SDL_Event *event) {
  dp_host *host = (dp_host *)userdata;
  if (!host || !event) return true;
  if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
    host->background_requested = 1;
    if (host->audio) SDL_PauseAudioStreamDevice(host->audio);
    if (host->lifecycle_fn) host->lifecycle_fn(host->lifecycle_userdata);
  } else if (event->type == SDL_EVENT_TERMINATING) {
    host->background_requested = 1;
    if (host->lifecycle_fn) host->lifecycle_fn(host->lifecycle_userdata);
  } else if (event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
    if (host->audio) SDL_ResumeAudioStreamDevice(host->audio);
  } else if (event->type == SDL_EVENT_WINDOW_EXPOSED) {
    if (!host->headless && !host->in_present && host->has_presented &&
        host->window && host->renderer && host->texture &&
        host->tex_width > 0 && host->tex_height > 0 &&
        event->window.windowID == SDL_GetWindowID(host->window)) {
      (void)present_texture(host, 1);
    }
  }
  return true;
}

#if defined(__ANDROID__)
static char g_android_profile_dir[1024];

static int read_be_i32(const uint8_t *p) {
  uint32_t u = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
  return (int32_t)u;
}

static int dp_android_https_request(
  const dp_http_req *req,
  const char *full_url,
  size_t max_resp,
  dp_http_res *res,
  char *out_location,
  size_t loc_size,
  char *err,
  size_t err_size
) {
  if (!req || !full_url || !res) {
    set_err(err, err_size, "Invalid Android HTTP request", NULL);
    return 0;
  }
  JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
  jobject activity = (jobject)SDL_GetAndroidActivity();
  if (!env || !activity) {
    if (activity && env) (*env)->DeleteLocalRef(env, activity);
    set_err(err, err_size, "Android JNI environment unavailable", NULL);
    return 0;
  }
  if ((*env)->PushLocalFrame(env, 16) != 0) {
    (*env)->DeleteLocalRef(env, activity);
    set_err(err, err_size, "JNI local frame allocation failed", NULL);
    return 0;
  }

  int result = 0;
  jclass cls = (*env)->GetObjectClass(env, activity);
  jmethodID mid = cls
    ? (*env)->GetMethodID(env, cls, "httpRequest",
                          "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;[BII)[B")
    : NULL;
  if (!mid) {
    set_err(err, err_size, "DreamportsActivity.httpRequest method not found", NULL);
    goto done;
  }

  jstring jmethod = (*env)->NewStringUTF(env, req->method ? req->method : "GET");
  jstring jurl = (*env)->NewStringUTF(env, full_url);
  jstring jbearer = (req->bearer_token && req->bearer_token[0]) ? (*env)->NewStringUTF(env, req->bearer_token) : NULL;
  jstring jaccept = (*env)->NewStringUTF(env, (req->accept && req->accept[0]) ? req->accept : "application/json");
  jbyteArray jbody = NULL;
  if (req->json_body && req->body_len > 0u) {
    jbody = (*env)->NewByteArray(env, (jsize)req->body_len);
    if (jbody) (*env)->SetByteArrayRegion(env, jbody, 0, (jsize)req->body_len, (const jbyte *)req->json_body);
  }
  int tout = req->timeout_ms > 0 ? req->timeout_ms : DP_NET_DEFAULT_TIMEOUT_MS;
  jint max_i = max_resp > 0x7fffffffu ? (jint)0x7fffffff : (jint)max_resp;
  jbyteArray jout = (jbyteArray)(*env)->CallObjectMethod(
    env, activity, mid, jmethod, jurl, jbearer, jaccept, jbody, (jint)tout, max_i
  );
  if ((*env)->ExceptionCheck(env)) {
    (*env)->ExceptionClear(env);
    set_err(err, err_size, "Android HTTPS request raised a Java exception", NULL);
    goto done;
  }
  if (!jout) {
    set_err(err, err_size, "Android HTTPS request returned null", NULL);
    goto done;
  }

  jsize total = (*env)->GetArrayLength(env, jout);
  if (total < 12) {
    set_err(err, err_size, "Truncated Android HTTPS response", NULL);
    goto done;
  }
  jbyte *bytes = (*env)->GetByteArrayElements(env, jout, NULL);
  if (!bytes) {
    set_err(err, err_size, "Out of memory reading Android HTTPS response", NULL);
    goto done;
  }
  const uint8_t *u = (const uint8_t *)bytes;
  int status = read_be_i32(u + 0);
  int loc_len = read_be_i32(u + 4);
  if (loc_len < 0 || 8 + loc_len + 4 > (int)total) {
    (*env)->ReleaseByteArrayElements(env, jout, bytes, JNI_ABORT);
    set_err(err, err_size, "Malformed Android HTTPS response location", NULL);
    goto done;
  }
  if (out_location && loc_size > 0u) {
    size_t cp = (size_t)loc_len < loc_size - 1u ? (size_t)loc_len : loc_size - 1u;
    if (cp > 0u) memcpy(out_location, u + 8, cp);
    out_location[cp] = '\0';
  }
  int body_len = read_be_i32(u + 8 + loc_len);
  if (body_len < 0 || 12 + loc_len + body_len > (int)total) {
    (*env)->ReleaseByteArrayElements(env, jout, bytes, JNI_ABORT);
    set_err(err, err_size, "Malformed Android HTTPS response body", NULL);
    goto done;
  }
  if (status <= 0) {
    if (err && err_size > 0u) {
      size_t cp = (size_t)body_len < err_size - 1u ? (size_t)body_len : err_size - 1u;
      if (cp > 0u) memcpy(err, u + 12 + loc_len, cp);
      else snprintf(err, err_size, "Android HTTPS request failed.");
      if (cp > 0u) err[cp] = '\0';
    }
    (*env)->ReleaseByteArrayElements(env, jout, bytes, JNI_ABORT);
    goto done;
  }
  if ((size_t)body_len > max_resp) {
    (*env)->ReleaseByteArrayElements(env, jout, bytes, JNI_ABORT);
    set_err(err, err_size, "HTTP response exceeded maximum size.", NULL);
    goto done;
  }

  res->body = (char *)malloc((size_t)body_len + 1u);
  if (!res->body) {
    (*env)->ReleaseByteArrayElements(env, jout, bytes, JNI_ABORT);
    set_err(err, err_size, "Out of memory allocating response body.", NULL);
    goto done;
  }
  if (body_len > 0) memcpy(res->body, u + 12 + loc_len, (size_t)body_len);
  res->body[body_len] = '\0';
  res->body_len = (size_t)body_len;
  res->status_code = status;
  (*env)->ReleaseByteArrayElements(env, jout, bytes, JNI_ABORT);
  result = 1;

done:
  (*env)->PopLocalFrame(env, NULL);
  (*env)->DeleteLocalRef(env, activity);
  return result;
}
#endif

void dp_host_init_platform(void) {
#if defined(__ANDROID__)
  dp_net_set_android_http_fn(dp_android_https_request);
#endif
}

const char *dp_host_default_profile_dir(void) {
#if defined(__ANDROID__)
  if (g_android_profile_dir[0]) return g_android_profile_dir;
  const char *base = SDL_GetAndroidInternalStoragePath();
  if (!base || !base[0]) base = SDL_GetAndroidExternalStoragePath();
  if (!base || !base[0]) return NULL;
  snprintf(g_android_profile_dir, sizeof g_android_profile_dir, "%s/profile", base);
  mkdir(g_android_profile_dir, 0700);
  return g_android_profile_dir;
#else
  return NULL;
#endif
}

const char *dp_host_android_native_lib_dir(void) {
#if defined(__ANDROID__)
  static char g_native_lib_dir[1024];
  if (g_native_lib_dir[0]) return g_native_lib_dir;
  JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
  jobject activity = (jobject)SDL_GetAndroidActivity();
  if (!env || !activity) {
    if (activity && env) (*env)->DeleteLocalRef(env, activity);
    return NULL;
  }
  if ((*env)->PushLocalFrame(env, 8) != 0) {
    (*env)->DeleteLocalRef(env, activity);
    return NULL;
  }
  jclass cls = (*env)->GetObjectClass(env, activity);
  jmethodID mid = cls ? (*env)->GetMethodID(env, cls, "getNativeLibDir", "()Ljava/lang/String;") : NULL;
  if (mid) {
    jstring jdir = (jstring)(*env)->CallObjectMethod(env, activity, mid);
    if ((*env)->ExceptionCheck(env)) {
      (*env)->ExceptionClear(env);
    } else if (jdir) {
      const char *utf = (*env)->GetStringUTFChars(env, jdir, NULL);
      if (utf) {
        snprintf(g_native_lib_dir, sizeof g_native_lib_dir, "%s", utf);
        (*env)->ReleaseStringUTFChars(env, jdir, utf);
      }
    }
  }
  (*env)->PopLocalFrame(env, NULL);
  (*env)->DeleteLocalRef(env, activity);
  return g_native_lib_dir[0] ? g_native_lib_dir : NULL;
#else
  return NULL;
#endif
}

/* Non-directional controller menu buttons matching the site's first launcher (X=Profile, Y=About/Trophies, Start=Settings, Select=Search). */
static uint32_t sample_gamepad_ui_keys(dp_host *host, SDL_Gamepad *pad) {
  if (!pad || !host) return 0u;
  uint32_t held = 0u;
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH)) held |= DP_UI_ACTIVATE;
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST)) held |= (DP_UI_PROFILE | DP_UI_SECONDARY);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_START)) held |= DP_UI_SETTINGS;
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST)) held |= DP_UI_BACK;
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK)) held |= DP_UI_SEARCH;
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_NORTH)) held |= (DP_UI_ABOUT | DP_UI_TROPHIES);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_STICK)) held |= DP_UI_ZOOM;
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK)) held |= DP_UI_SOUND;
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) held |= (DP_UI_TAB_PREV | DP_UI_PREV_PART);
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) held |= (DP_UI_TAB_NEXT | DP_UI_NEXT_PART);
  int16_t lt = (int16_t)SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
  int16_t rt = (int16_t)SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
  host->lt_active = step_trigger_hyst(lt, host->lt_active);
  host->rt_active = step_trigger_hyst(rt, host->rt_active);
  if (host->lt_active) held |= DP_UI_PAGE_PREV;
  if (host->rt_active) held |= DP_UI_PAGE_NEXT;
  return held;
}

/* Dominant controller menu direction for held-direction repeat with radial hysteresis (0.55 engage, 0.38 release). */
static uint32_t sample_gamepad_ui_dir(dp_host *host) {
  if (!host || !host->gamepad) {
    if (host) host->stick_ui_dir = 0;
    return 0u;
  }
  SDL_Gamepad *pad = host->gamepad;
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) { host->stick_ui_dir = 0; return DP_UI_RIGHT; }
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT))  { host->stick_ui_dir = 0; return DP_UI_LEFT; }
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN))  { host->stick_ui_dir = 0; return DP_UI_DOWN; }
  if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP))    { host->stick_ui_dir = 0; return DP_UI_UP; }

  int16_t lx = (int16_t)SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
  int16_t ly = (int16_t)SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
  double nx = (double)lx / 32767.0;
  double ny = (double)ly / 32767.0;
  if (nx < -1.0) nx = -1.0;
  if (nx > 1.0) nx = 1.0;
  if (ny < -1.0) ny = -1.0;
  if (ny > 1.0) ny = 1.0;

  double mag = SDL_sqrt(nx * nx + ny * ny);
  double threshold = host->stick_ui_dir ? 0.38 : 0.55;
  if (mag < threshold) {
    host->stick_ui_dir = 0;
    return 0u;
  }
  double ax = SDL_fabs(nx);
  double ay = SDL_fabs(ny);
  uint32_t dir = (ax >= ay)
    ? (nx >= 0.0 ? DP_UI_RIGHT : DP_UI_LEFT)
    : (ny >= 0.0 ? DP_UI_DOWN : DP_UI_UP);
  host->stick_ui_dir = (int)dir;
  return dir;
}

static void refresh_display_info(dp_host *host) {
  if (!host || host->headless || !host->window) return;
  SDL_DisplayID did = SDL_GetDisplayForWindow(host->window);
  if (!did) did = SDL_GetPrimaryDisplay();
  host->display_index = -1;
  host->display_name[0] = '\0';
  if (!did) return;
  const char *dname = SDL_GetDisplayName(did);
  if (dname && dname[0]) snprintf(host->display_name, sizeof host->display_name, "%s", dname);
  int count = 0;
  SDL_DisplayID *ids = SDL_GetDisplays(&count);
  for (int i = 0; ids && i < count; i++) {
    if (ids[i] == did) {
      host->display_index = i;
      break;
    }
  }
  SDL_free(ids);
}

/* Takes in what the system says of the window itself. Returns 1 when `ev` was such news. */
static int take_window_event(dp_host *host, const SDL_Event *ev) {
  switch (ev->type) {
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
      host->fullscreen = ev->type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN;
      host->pointer_moved_ms = SDL_GetTicks();
      host->logical_valid = 0;
      refresh_display_info(host);
      break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
      host->touch_tex_sig = 0u;
      host->logical_valid = 0;
      refresh_display_info(host);
      if (host->renderer && !host->touch_present_mode) {
        (void)update_logical_presentation(host);
      }
      if (host->touch_controls_active) refresh_touch_layout(host);
      return 1;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
      host->focus_lost = ev->type == SDL_EVENT_WINDOW_FOCUS_LOST;
      return 1;
    case SDL_EVENT_WINDOW_MOVED:
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
      refresh_display_info(host);
      break;
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_MAXIMIZED:
    case SDL_EVENT_WINDOW_RESTORED:
      host->logical_valid = 0;
      break;
    default:
      return 0;
  }
  host->window_changed_ms = SDL_GetTicks();
  return 1;
}

static uint32_t sample_held_keyboard_dir(const bool *keys, int numkeys, uint32_t prefer_dir) {
  if (!keys || numkeys <= 0) return 0u;
  if (prefer_dir == DP_UI_RIGHT && SDL_SCANCODE_RIGHT < numkeys && keys[SDL_SCANCODE_RIGHT]) return DP_UI_RIGHT;
  if (prefer_dir == DP_UI_LEFT && SDL_SCANCODE_LEFT < numkeys && keys[SDL_SCANCODE_LEFT]) return DP_UI_LEFT;
  if (prefer_dir == DP_UI_DOWN && SDL_SCANCODE_DOWN < numkeys && keys[SDL_SCANCODE_DOWN]) return DP_UI_DOWN;
  if (prefer_dir == DP_UI_UP && SDL_SCANCODE_UP < numkeys && keys[SDL_SCANCODE_UP]) return DP_UI_UP;
  if (SDL_SCANCODE_RIGHT < numkeys && keys[SDL_SCANCODE_RIGHT]) return DP_UI_RIGHT;
  if (SDL_SCANCODE_LEFT < numkeys && keys[SDL_SCANCODE_LEFT]) return DP_UI_LEFT;
  if (SDL_SCANCODE_DOWN < numkeys && keys[SDL_SCANCODE_DOWN]) return DP_UI_DOWN;
  if (SDL_SCANCODE_UP < numkeys && keys[SDL_SCANCODE_UP]) return DP_UI_UP;
  return 0u;
}

static void take_render_event(dp_host *host, const SDL_Event *ev);

static void sync_held_input_state(dp_host *host) {
  if (!host) return;
  SDL_Event kept[48];
  int kept_count = 0;
  SDL_Event ev;
  while (SDL_PollEvent(&ev)) {
    take_render_event(host, &ev);
    if (take_window_event(host, &ev)) continue;
    int keep = (ev.type == SDL_EVENT_QUIT ||
                ev.type == SDL_EVENT_SYSTEM_THEME_CHANGED ||
                ev.type == SDL_EVENT_GAMEPAD_ADDED ||
                ev.type == SDL_EVENT_GAMEPAD_REMOVED ||
                ev.type == SDL_EVENT_DROP_BEGIN ||
                ev.type == SDL_EVENT_DROP_FILE ||
                ev.type == SDL_EVENT_DROP_COMPLETE ||
                ev.type == SDL_EVENT_TEXT_INPUT ||
                ev.type == SDL_EVENT_KEY_UP ||
                ev.type == SDL_EVENT_MOUSE_BUTTON_UP ||
                ev.type == SDL_EVENT_FINGER_UP ||
                ev.type == SDL_EVENT_FINGER_CANCELED ||
                (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat));
    if (keep && kept_count < 48) kept[kept_count++] = ev;
  }
  for (int i = 0; i < kept_count; i++) SDL_PushEvent(&kept[i]);

  for (int k = 1; k < DP_KEY_COUNT; k++) {
    host->prev_inj_keys[k] = host->inj_keys[k];
  }
  {
    int numkeys = 0;
    const bool *keys = SDL_GetKeyboardState(&numkeys);
    uint32_t kdir = host->headless ? 0u : sample_held_keyboard_dir(keys, numkeys, host->key_rep_dir);
    host->key_rep_dir = kdir;
    host->key_rep_next_ms = kdir ? (SDL_GetTicks() + (uint64_t)DP_PAD_REPEAT_DELAY_MS) : 0u;
  }
  uint32_t phys_now = 0u;
  if (host->gamepad) {
    int16_t lx = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_LEFTX);
    int16_t ly = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_LEFTY);
    int16_t rx = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_RIGHTX);
    int16_t ry = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_RIGHTY);
    int16_t lt = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    int16_t rt = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    phys_now = sample_sdl_pad_mask(host, host->gamepad, lx, ly, rx, ry, lt, rt);
    host->prev_pad_mask = host->inj_pad_mask | phys_now;
    host->prev_pad_ui_keys = sample_gamepad_ui_keys(host, host->gamepad);
    host->pad_rep_dir = sample_gamepad_ui_dir(host);
    host->pad_rep_next_ms = SDL_GetTicks() + (uint64_t)DP_PAD_REPEAT_DELAY_MS;
    host->prev_guide_down = SDL_GetGamepadButton(host->gamepad, SDL_GAMEPAD_BUTTON_GUIDE) ? 1 : 0;
  } else {
    host->prev_pad_mask = host->inj_pad_mask;
    host->prev_pad_ui_keys = 0u;
    host->stick_ui_dir = 0;
    host->lstick_dir_mask = 0u;
    host->rstick_dir_mask = 0u;
    host->lt_active = 0u;
    host->rt_active = 0u;
    host->prev_guide_down = 0;
  }
  host->prev_ui_keys = host->prev_pad_ui_keys;
  {
    const uint32_t back_bit = 1u << (uint32_t)DP_PAD_BACK;
    const uint32_t start_bit = 1u << (uint32_t)DP_PAD_START;
    const uint32_t ab_mask = (1u << (uint32_t)DP_PAD_A) | (1u << (uint32_t)DP_PAD_B);
    host->pad_sel_down_ms = 0u;
    host->pad_start_down_ms = 0u;
    host->pad_sel_held = (phys_now & back_bit) ? 1 : 0;
    host->pad_start_held = (phys_now & start_bit) ? 1 : 0;
    host->pad_sel_emitted = 0;
    host->pad_start_emitted = 0;
    host->pad_sel_defer = 0;
    host->pad_start_defer = 0;
    host->pad_sel_spent = (phys_now & back_bit) ? 1 : 0;
    host->pad_start_spent = (phys_now & start_bit) ? 1 : 0;
    host->pad_combo_before =
      ((phys_now & back_bit) != 0u && (phys_now & start_bit) != 0u && (phys_now & ab_mask) != ab_mask) ? 1 : 0;
    host->inj_pad_combo_before =
      ((host->inj_pad_mask & back_bit) != 0u && (host->inj_pad_mask & start_bit) != 0u &&
       (host->inj_pad_mask & ab_mask) != ab_mask) ? 1 : 0;
  }
  SDL_MouseButtonFlags mb = SDL_GetMouseState(NULL, NULL);
  int mouse_down = (mb & SDL_BUTTON_LMASK) ? 1 : 0;
  host->prev_mouse_down = mouse_down;
  host->suppress_mouse_until_up = mouse_down;
}

/* Whether the system lets a program place its own windows: Wayland does it by itself, and never says where. */
static int windows_have_places(void) {
  const char *driver = SDL_GetCurrentVideoDriver();
  return driver && strcmp(driver, "wayland") != 0;
}

/* The rooms windows have on the screens there are, the main one first. */
static int screen_rooms(dp_screen_room *out, int most) {
  int found = 0, count = 0;
  SDL_DisplayID primary = SDL_GetPrimaryDisplay();
  SDL_DisplayID *ids = SDL_GetDisplays(&count);
  for (int first = 1; first >= 0; first--) {
    for (int i = 0; ids && i < count && found < most; i++) {
      SDL_Rect r;
      if ((ids[i] == primary) != first || !SDL_GetDisplayUsableBounds(ids[i], &r)) continue;
      out[found++] = (dp_screen_room){ r.x, r.y, r.w, r.h };
    }
  }
  SDL_free(ids);
  return found;
}

/* The window is made hidden and shown once it can be drawn in, so it appears where and as it's to stay. */
static int open_window(dp_host *host, const dp_host_config *config) {
  int win_w = 0, win_h = 0;
  choose_initial_window_size(config, &win_w, &win_h);
  dp_window_place at = config->place;
  if (host->headless || window_size_asked(config)) memset(&at, 0, sizeof at);
  if (at.width > 0 && at.height > 0) {
    dp_screen_room rooms[16];
    dp_window_place_fit(&at, rooms, screen_rooms(rooms, 16));
  }
  if (at.width > 0 && at.height > 0) {
    win_w = at.width;
    win_h = at.height;
  }

  SDL_WindowFlags flags = SDL_WINDOW_HIDDEN;
  if (!host->headless) {
    flags |= SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (at.maximized) flags |= SDL_WINDOW_MAXIMIZED;
    if (at.fullscreen) flags |= SDL_WINDOW_FULLSCREEN;
  }
  const int placed = at.has_place && windows_have_places();
  Sint64 create_x = placed ? at.x : (Sint64)SDL_WINDOWPOS_UNDEFINED;
  Sint64 create_y = placed ? at.y : (Sint64)SDL_WINDOWPOS_UNDEFINED;
  if (!host->headless && at.fullscreen && placed) {
    /* Place fullscreen window on the remembered monitor when restoring across multiple displays. */
    SDL_Point center = { at.x + win_w / 2, at.y + win_h / 2 };
    SDL_DisplayID target_disp = SDL_GetDisplayForPoint(&center);
    if (target_disp) {
      create_x = (Sint64)SDL_WINDOWPOS_CENTERED_DISPLAY(target_disp);
      create_y = (Sint64)SDL_WINDOWPOS_CENTERED_DISPLAY(target_disp);
    }
  }
  SDL_PropertiesID props = SDL_CreateProperties();
  if (!props) return 0;
  SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, config->title && config->title[0] ? config->title : "Dreamports");
  SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, win_w);
  SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, win_h);
  SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, create_x);
  SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, create_y);
  SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, (Sint64)flags);
  host->window = SDL_CreateWindowWithProperties(props);
  SDL_DestroyProperties(props);
  if (!host->window) return 0;
  host->renderer = NULL;
#if SDL_VERSION_ATLEAST(3, 4, 0)
  if (!getenv("SDL_RENDER_DRIVER") && config->gpu_mode != DP_GPU_MODE_GLES2) {
    const char *vdrv = SDL_GetCurrentVideoDriver();
    int allow_gpu_ren = (!host->headless && (!vdrv || strcmp(vdrv, "dummy") != 0)) ||
                        (vdrv && strcmp(vdrv, "offscreen") == 0 &&
                         (config->gpu_mode == DP_GPU_MODE_AUTO || config->gpu_mode == DP_GPU_MODE_SDL3));
    if (allow_gpu_ren) {
      SDL_PropertiesID rprops = SDL_CreateProperties();
      if (rprops) {
        SDL_SetStringProperty(rprops, SDL_PROP_RENDERER_CREATE_NAME_STRING, "gpu");
        SDL_SetPointerProperty(rprops, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER, host->window);
        SDL_SetBooleanProperty(rprops, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_SPIRV_BOOLEAN, true);
        SDL_SetBooleanProperty(rprops, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_MSL_BOOLEAN, true);
        host->renderer = SDL_CreateRendererWithProperties(rprops);
        SDL_DestroyProperties(rprops);
      }
    }
  }
#endif
  if (!host->renderer) host->renderer = SDL_CreateRenderer(host->window, NULL);
  if (!host->renderer) return 0;
  if (!host->headless) SDL_ShowWindow(host->window);

  host->fullscreen = at.fullscreen;
  host->fullscreen_asked_ms = SDL_GetTicks();
  host->pointer_moved_ms = SDL_GetTicks();
  host->place = at;
  host->place.width = win_w;
  host->place.height = win_h;
  host->display_index = -1;
  {
    const char *vdrv_open = SDL_GetCurrentVideoDriver();
    host->is_browser = (!host->headless && vdrv_open && strcmp(vdrv_open, "browser") == 0) ? 1 : 0;
  }
  host->refresh_hz = 60;
  host->vsync_interval = 0;
  if (host->is_browser) SDL_SetHint("DP_REFRESH_HZ", "60");
  refresh_display_info(host);
  return 1;
}

/* How the window stands now. The size and the place it goes back to stay as they were while it's maximized or in full
   screen, or put away. */
static void read_window_place(dp_host *host) {
  if (!host->window || host->headless) return;
  SDL_WindowFlags flags = SDL_GetWindowFlags(host->window);
  if (flags & SDL_WINDOW_MINIMIZED) return;
  refresh_display_info(host);
  host->place.fullscreen = (flags & SDL_WINDOW_FULLSCREEN) ? 1 : 0;
  if (host->place.fullscreen) {
    /* If the fullscreen window moved to a different monitor, anchor place onto that display
       while preserving the remembered windowed dimensions. */
    SDL_DisplayID cur_disp = SDL_GetDisplayForWindow(host->window);
    if (cur_disp && windows_have_places()) {
      SDL_Rect dr;
      if (SDL_GetDisplayUsableBounds(cur_disp, &dr)) {
        int on_same = 0;
        if (host->place.has_place) {
          SDL_Point pt = { host->place.x + host->place.width / 2, host->place.y + host->place.height / 2 };
          on_same = (SDL_GetDisplayForPoint(&pt) == cur_disp);
        }
        if (!on_same) {
          host->place.x = dr.x + (dr.w > host->place.width ? (dr.w - host->place.width) / 2 : 0);
          host->place.y = dr.y + (dr.h > host->place.height ? (dr.h - host->place.height) / 2 : 0);
          host->place.has_place = 1;
        }
      }
    }
    return;
  }
  host->place.maximized = (flags & SDL_WINDOW_MAXIMIZED) ? 1 : 0;
  if (host->place.maximized) return;
  (void)SDL_GetWindowSize(host->window, &host->place.width, &host->place.height);
  host->place.has_place = windows_have_places() && SDL_GetWindowPosition(host->window, &host->place.x, &host->place.y);
}

/* Tells how the window stands once it has stayed so for a moment, or at once with `now`: while a hand moves it, and
   while a system is still making it larger or smaller, there's nothing worth keeping yet. */
static void tell_window_place(dp_host *host, int now) {
  if (!host->window_changed_ms || (!now && SDL_GetTicks() - host->window_changed_ms < 700u)) return;
  host->window_changed_ms = 0u;
  read_window_place(host);
  if (host->window_fn) host->window_fn(&host->place, host->window_userdata);
}

void dp_host_set_window_hook(dp_host *host, dp_host_window_fn fn, void *userdata) {
  if (!host) return;
  host->window_fn = host->headless ? NULL : fn;
  host->window_userdata = userdata;
}

int dp_host_can_fullscreen(void) {
  return !is_android_platform();
}

int dp_host_fullscreen(const dp_host *host) {
  return host ? host->fullscreen : 0;
}

void dp_host_set_fullscreen(dp_host *host, int on) {
  if (!host || !dp_host_can_fullscreen() || host->fullscreen == (on ? 1 : 0)) return;
  if (!host->headless && host->window) {
    /* what it goes back to, before it's gone */
    if (on) read_window_place(host);
    if (!SDL_SetWindowFullscreen(host->window, on != 0)) return;
  }
  host->fullscreen = on ? 1 : 0;
  host->fullscreen_asked_ms = SDL_GetTicks();
}

static void clear_gpu_direct_tex(dp_host *host) {
  if (!host) return;
  if (host->gpu_direct_tex) {
    SDL_DestroyTexture(host->gpu_direct_tex);
    host->gpu_direct_tex = NULL;
  }
  host->gpu_direct_handle = NULL;
  host->gpu_direct_w = 0;
  host->gpu_direct_h = 0;
  host->gpu_direct_active = 0;
  host->gpu_direct_flip_v = 0;
}

/* the graphics card has lost what it kept, as when a phone puts the launcher away: the next menu is made again */
static void take_render_event(dp_host *host, const SDL_Event *ev) {
  if (ev->type != SDL_EVENT_RENDER_TARGETS_RESET && ev->type != SDL_EVENT_RENDER_DEVICE_RESET) return;
  host->canvas_tex = NULL;
  dp_sdl_canvas_lost(host->canvas);
}

static void clear_filter_textures(dp_host *host) {
  if (!host) return;
  if (host->filter_row_tex) {
    SDL_DestroyTexture(host->filter_row_tex);
    host->filter_row_tex = NULL;
  }
  if (host->filter_col_tex) {
    SDL_DestroyTexture(host->filter_col_tex);
    host->filter_col_tex = NULL;
  }
  host->filter_cache_src_w = 0;
  host->filter_cache_src_h = 0;
  host->filter_cache_dst_w = 0;
  host->filter_cache_dst_h = 0;
}

dp_host *dp_host_open(const dp_host_config *config, char *error_buf, size_t error_size) {
  if (!config || config->screen_width <= 0 || config->screen_height <= 0) {
    set_err(error_buf, error_size, "invalid screen dimensions", NULL);
    return NULL;
  }
  /* Allow screensaver by default in menus; caller disables only during active gameplay. */
  SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
    set_err(error_buf, error_size, "SDL_Init failed", SDL_GetError());
    return NULL;
  }
  dp_host_init_platform();

  dp_host *host = (dp_host *)calloc(1, sizeof *host);
  if (!host) {
    set_err(error_buf, error_size, "out of memory", NULL);
    SDL_Quit();
    return NULL;
  }

  host->tex_scale_mode = -1;
  host->display_index = -1;
  host->screensaver_allowed = 1;
  host->player_count = 1;
  host->stick_deadzone_pct = DP_DEFAULT_STICK_DEADZONE_PCT;
  host->rumble_level = 2;
  host->display_filter = DP_FILTER_SHARP;
  host->integer_scale = config->integer_scale ? 1 : 0;
  host->display_scale = config->display_scale;
  host->native_ui = config->native_ui ? 1 : 0;
  host->headless = config->headless ? 1 : 0;
  probe_touch_haptic(host);
  host->gpu_mode = config->gpu_mode;
  host->has_touch = config->has_touch ? 1 : 0;
  host->touch_x = config->touch_x;
  host->touch_y = config->touch_y;
  host->touch_w = config->touch_w > 0 ? config->touch_w : config->screen_width;
  host->touch_h = config->touch_h > 0 ? config->touch_h : config->screen_height;
  host->touch_mode = config->touch_mode;
  host->touch_controls_active = config->touch_controls_active ? 1 : 0;
  host->headless_win_w = config->headless_win_w;
  host->headless_win_h = config->headless_win_h;
  dp_touch_ui_init(&host->touch_ui, config->touch_opacity);
  dp_touch_ui_set_game(&host->touch_ui, config->screen_width, config->screen_height,
                       host->has_touch, host->touch_x, host->touch_y, host->touch_w, host->touch_h);
  host->system_theme = dp_sys_theme_from_sdl(SDL_GetSystemTheme());
  host->clear_rgba = config->clear_rgba ? config->clear_rgba : 0xFF000000u;
  for (int i = 0; i < DP_HUD_SLOT_COUNT; i++) host->hud[i].alpha = 255u;
  init_button_map(host, config);

  host->ui_scale = config->ui_scale;
  if (!open_window(host, config)) {
    set_err(error_buf, error_size, "The window could not be opened", SDL_GetError());
    dp_host_close(host);
    return NULL;
  }
  if (!host->headless) (void)SDL_EnableScreenSaver();
  {
    const char *drawn_by = SDL_GetRendererName(host->renderer);
    int card = !host->headless && drawn_by && strcmp(drawn_by, SDL_SOFTWARE_RENDERER) != 0;
    dp_canvas_allow(config->menu_drawing == DP_MENU_DRAWING_AUTO ? card : config->menu_drawing == DP_MENU_DRAWING_CARD);
  }

  host->watch_fn = sdl_lifecycle_watch;
  SDL_AddEventWatch(host->watch_fn, host);

  host->vsync_enabled = (!host->headless && SDL_SetRenderVSync(host->renderer, 1)) ? 1 : 0;

  int init_w = config->screen_width;
  int init_h = config->screen_height;
  if (host->native_ui) {
    int mw = 0, mh = 0;
    dp_host_menu_size(host, &mw, &mh);
    if (mw > init_w) init_w = mw;
    if (mh > init_h) init_h = mh;
  }
  if (!apply_presentation(host, init_w, init_h)) {
    set_err(error_buf, error_size, "failed to create SDL3 framebuffer texture", SDL_GetError());
    dp_host_close(host);
    return NULL;
  }

  if (!open_audio_stream(host, config->sound_rate, 1.0f, 0, error_buf, error_size)) {
    dp_host_close(host);
    return NULL;
  }

  open_all_gamepads(host);

  dp_dialog_handoff *dh = (dp_dialog_handoff *)calloc(1, sizeof *dh);
  if (dh) {
    dh->mu = SDL_CreateMutex();
    if (!dh->mu) {
      free(dh);
      dh = NULL;
    }
  }
  host->dialog_handoff = dh;
  sync_held_input_state(host);
  return host;
}

void dp_host_clear_audio(dp_host *host) {
  if (!host || !host->audio_ready) return;
  /* Lock-free 5 ms fade-clear keeps active UI sound voices playing smoothly without stream pops. */
  dp_audio_fade_clear(&host->audio_ring);
}

void dp_host_set_title(dp_host *host, const char *title) {
  if (!host || !host->window) return;
  const char *t = (title && title[0]) ? title : "Dreamports";
  (void)SDL_SetWindowTitle(host->window, t);
}

int dp_host_reconfigure(dp_host *host, const dp_host_config *config, char *error_buf, size_t error_size) {
  if (!host || !config || config->screen_width <= 0 || config->screen_height <= 0) {
    set_err(error_buf, error_size, "invalid host reconfigure arguments", NULL);
    return 0;
  }
  const int was_native_ui = host->native_ui;
  const int next_native_ui = config->native_ui ? 1 : 0;
  const char *title = config->title && config->title[0] ? config->title : "Dreamports";
  if (host->window) SDL_SetWindowTitle(host->window, title);

  host->integer_scale = config->integer_scale ? 1 : 0;
  host->display_scale = config->display_scale;
  host->native_ui = next_native_ui;
  if (was_native_ui != next_native_ui) {
    host->cover_active = 0;
  }
  host->gpu_direct_active = 0;
  if (host->gpu_mode != config->gpu_mode) {
    clear_gpu_direct_tex(host);
    dp_gpu_backend_destroy(host->gpu);
    host->gpu = NULL;
    host->gpu_mode = config->gpu_mode;
  }
  host->has_touch = config->has_touch ? 1 : 0;
  host->touch_x = config->touch_x;
  host->touch_y = config->touch_y;
  host->touch_w = config->touch_w > 0 ? config->touch_w : config->screen_width;
  host->touch_h = config->touch_h > 0 ? config->touch_h : config->screen_height;
  host->touch_mode = config->touch_mode;
  host->touch_controls_active = config->touch_controls_active ? 1 : 0;
  host->touch_ui.opacity = dp_touch_clamp_opacity(config->touch_opacity);
  dp_touch_ui_set_game(&host->touch_ui, config->screen_width, config->screen_height,
                       host->has_touch, host->touch_x, host->touch_y, host->touch_w, host->touch_h);
  if (!host->touch_controls_active) dp_touch_ui_release_all(&host->touch_ui);
  host->view_w = 0;
  host->view_h = 0;
  memset(&host->menu_pull, 0, sizeof host->menu_pull);
  if (host->input_mode == DP_UI_INPUT_TOUCH) host->pointer_away = 0;
  host->touch_tex_sig = 0u;
  if (config->headless_win_w > 0) host->headless_win_w = config->headless_win_w;
  if (config->headless_win_h > 0) host->headless_win_h = config->headless_win_h;
  host->system_theme = dp_sys_theme_from_sdl(SDL_GetSystemTheme());
  host->clear_rgba = config->clear_rgba ? config->clear_rgba : 0xFF000000u;
  init_button_map(host, config);
  sync_held_input_state(host);

  if (host->headless && host->headless_win_w > 0 && host->headless_win_h > 0 && host->window) {
    SDL_SetWindowSize(host->window, host->headless_win_w, host->headless_win_h);
  }

  /* When native_ui == 1, keep the native-sized high-water texture intact instead of
     shrinking it down to 640x400 between menu screens. */
  if (next_native_ui && host->texture) {
    (void)update_logical_presentation(host);
  } else {
    int dims_changed = (config->screen_width != host->tex_width || config->screen_height != host->tex_height);
    if (dims_changed) {
      if (!apply_presentation(host, config->screen_width, config->screen_height)) {
        set_err(error_buf, error_size, "failed to resize SDL3 presentation", SDL_GetError());
        return 0;
      }
    } else {
      (void)update_logical_presentation(host);
    }
  }
  refresh_touch_layout(host);

  double target_rate = config->sound_rate > 0.0 ? config->sound_rate : 48000.0;
  if (target_rate != host->sound_rate) {
    dp_audio_stats st;
    dp_host_audio_stats(host, &st);
    if (host->audio) {
      SDL_DestroyAudioStream(host->audio);
      host->audio = NULL;
    }
    if (host->audio_ready) {
      dp_audio_free(&host->audio_ring);
      host->audio_ready = 0;
    }
    if (!open_audio_stream(host, target_rate, st.volume, st.muted, error_buf, error_size)) {
      return 0;
    }
  } else if (was_native_ui != next_native_ui) {
    dp_host_clear_audio(host);
  }
  return 1;
}

static void free_string_list(char **arr, int *cnt) {
  for (int i = 0; i < *cnt; i++) {
    free(arr[i]);
    arr[i] = NULL;
  }
  *cnt = 0;
}

static void SDLCALL sdl3_dialog_callback(void *userdata, const char *const *filelist, int filter) {
  (void)filter;
  dp_dialog_handoff *dh = (dp_dialog_handoff *)userdata;
  if (!dh) return;
  SDL_LockMutex(dh->mu);
  if (dh->closed) {
    free_string_list(dh->paths, &dh->count);
    SDL_Mutex *mu = dh->mu;
    SDL_UnlockMutex(mu);
    SDL_DestroyMutex(mu);
    free(dh);
    return;
  }
  free_string_list(dh->paths, &dh->count);
  dh->pending = 0;
  dh->ready = 1;
  dh->failed = 0;
  dh->canceled = 0;
  dh->error[0] = '\0';
  if (!filelist) {
    /* SDL3 passes NULL filelist only when an OS/portal error occurred. */
    dh->failed = 1;
    const char *sdl_err = SDL_GetError();
    snprintf(dh->error, sizeof dh->error, "%s",
             (sdl_err && sdl_err[0]) ? sdl_err : "Could not open system file dialog.");
  } else if (!filelist[0]) {
    /* Non-NULL filelist with NULL first entry means the user canceled cleanly. */
    dh->canceled = 1;
  } else {
    for (int i = 0; filelist[i] && dh->count < MAX_PICKED_FILES; i++) {
      char *cp = dp_strdup(filelist[i]);
      if (cp) dh->paths[dh->count++] = cp;
    }
  }
  SDL_UnlockMutex(dh->mu);
}

static void append_utf8_text(char *dst, size_t dst_cap, const char *src) {
  if (!dst || dst_cap == 0u || !src) return;
  size_t cur = strlen(dst);
  const unsigned char *p = (const unsigned char *)src;
  while (*p) {
    unsigned char c = *p;
    if (c < 0x80u) {
      if (c >= 32u && c != 127u && cur + 1u < dst_cap) dst[cur++] = (char)c;
      p++;
    } else {
      size_t seq = (c >= 0xF0u && c <= 0xF4u) ? 4u : (c >= 0xE0u) ? 3u : (c >= 0xC2u) ? 2u : 0u;
      if (seq == 0u) { p++; continue; }
      int valid = 1;
      for (size_t k = 1u; k < seq; k++) {
        if ((p[k] & 0xC0u) != 0x80u) { valid = 0; break; }
      }
      if (!valid) { p++; continue; }
      if (cur + seq < dst_cap) {
        memcpy(dst + cur, p, seq);
        cur += seq;
      }
      p += seq;
    }
  }
  dst[cur] = '\0';
}

static uint32_t ui_key_from_scancode(SDL_Scancode sc) {
  switch (sc) {
    case SDL_SCANCODE_UP: return DP_UI_UP;
    case SDL_SCANCODE_DOWN: return DP_UI_DOWN;
    case SDL_SCANCODE_LEFT: return DP_UI_LEFT;
    case SDL_SCANCODE_RIGHT: return DP_UI_RIGHT;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
    case SDL_SCANCODE_SPACE: return DP_UI_ACTIVATE;
    case SDL_SCANCODE_BACKSPACE:
    case SDL_SCANCODE_DELETE: return DP_UI_SECONDARY;
    case SDL_SCANCODE_A: return DP_UI_ABOUT;
    case SDL_SCANCODE_P: return DP_UI_PROFILE | DP_UI_PLAY;
    case SDL_SCANCODE_ESCAPE: return DP_UI_BACK;
    case SDL_SCANCODE_TAB: return DP_UI_NEXT_PANE;
    case SDL_SCANCODE_M: return DP_UI_THEME;
    case SDL_SCANCODE_T: return DP_UI_TROPHIES;
    case SDL_SCANCODE_S: return DP_UI_SETTINGS;
    case SDL_SCANCODE_HOME: return DP_UI_HOME;
    case SDL_SCANCODE_END: return DP_UI_END;
    case SDL_SCANCODE_L: return DP_UI_TAB_PREV;
    case SDL_SCANCODE_R: return DP_UI_TAB_NEXT;
    case SDL_SCANCODE_PAGEUP: return DP_UI_TAB_PREV;
    case SDL_SCANCODE_PAGEDOWN: return DP_UI_TAB_NEXT;
    case SDL_SCANCODE_V: return DP_UI_VIEWER;
    case SDL_SCANCODE_Q: return DP_UI_PREV_PART | DP_UI_TAB_PREV;
    case SDL_SCANCODE_E: return DP_UI_NEXT_PART | DP_UI_TAB_NEXT;
    case SDL_SCANCODE_Z: return DP_UI_ZOOM;
    case SDL_SCANCODE_LEFTBRACKET: return DP_UI_PAGE_PREV | DP_UI_TAB_PREV;
    case SDL_SCANCODE_RIGHTBRACKET: return DP_UI_PAGE_NEXT | DP_UI_TAB_NEXT;
    case SDL_SCANCODE_SLASH: return DP_UI_SEARCH;
    case SDL_SCANCODE_G: return DP_UI_GET_GAMES;
    case SDL_SCANCODE_F5: return DP_UI_PLAY;
    default: return 0u;
  }
}

void dp_host_inject_key(dp_host *host, dp_key_code key, int down) {
  if (!host || key <= DP_KEY_NONE || key >= DP_KEY_COUNT) return;
  host->inj_keys[key] = down ? 1u : 0u;
}

void dp_host_inject_pad(dp_host *host, dp_pad_code pad, int down) {
  if (!host || pad <= DP_PAD_NONE || pad >= DP_PAD_COUNT) return;
  uint32_t bit = 1u << (uint32_t)pad;
  if (down) host->inj_pad_mask |= bit;
  else host->inj_pad_mask &= ~bit;
}

void dp_host_inject_ui_key_name(dp_host *host, const char *key_name) {
  if (!host || !key_name || !key_name[0]) return;
  uint32_t k = 0u;
  if (strcmp(key_name, "ArrowUp") == 0) k = ui_key_from_scancode(SDL_SCANCODE_UP);
  else if (strcmp(key_name, "ArrowDown") == 0) k = ui_key_from_scancode(SDL_SCANCODE_DOWN);
  else if (strcmp(key_name, "ArrowLeft") == 0) k = ui_key_from_scancode(SDL_SCANCODE_LEFT);
  else if (strcmp(key_name, "ArrowRight") == 0) k = ui_key_from_scancode(SDL_SCANCODE_RIGHT);
  else if (strcmp(key_name, "Enter") == 0) k = ui_key_from_scancode(SDL_SCANCODE_RETURN);
  else if (strcmp(key_name, "Space") == 0 || strcmp(key_name, " ") == 0) k = ui_key_from_scancode(SDL_SCANCODE_SPACE);
  else if (strcmp(key_name, "Escape") == 0) k = ui_key_from_scancode(SDL_SCANCODE_ESCAPE);
  else if (strcmp(key_name, "Home") == 0) k = ui_key_from_scancode(SDL_SCANCODE_HOME);
  else if (strcmp(key_name, "End") == 0) k = ui_key_from_scancode(SDL_SCANCODE_END);
  else if (strcmp(key_name, "Tab") == 0) k = ui_key_from_scancode(SDL_SCANCODE_TAB);
  else if (strcmp(key_name, "Backspace") == 0) {
    host->inj_text_backspace = 1;
    k = ui_key_from_scancode(SDL_SCANCODE_BACKSPACE);
  } else if (strcmp(key_name, "PageUp") == 0) k = ui_key_from_scancode(SDL_SCANCODE_PAGEUP);
  else if (strcmp(key_name, "PageDown") == 0) k = ui_key_from_scancode(SDL_SCANCODE_PAGEDOWN);
  else if (strcmp(key_name, "r") == 0 || strcmp(key_name, "R") == 0) k = ui_key_from_scancode(SDL_SCANCODE_R);
  else if (strcmp(key_name, "l") == 0 || strcmp(key_name, "L") == 0) k = ui_key_from_scancode(SDL_SCANCODE_L);
  else if (strcmp(key_name, "q") == 0 || strcmp(key_name, "Q") == 0) k = ui_key_from_scancode(SDL_SCANCODE_Q);
  else if (strcmp(key_name, "e") == 0 || strcmp(key_name, "E") == 0) k = ui_key_from_scancode(SDL_SCANCODE_E);
  else if (strcmp(key_name, "[") == 0) k = ui_key_from_scancode(SDL_SCANCODE_LEFTBRACKET);
  else if (strcmp(key_name, "]") == 0) k = ui_key_from_scancode(SDL_SCANCODE_RIGHTBRACKET);
  else if (strcmp(key_name, "s") == 0 || strcmp(key_name, "S") == 0) k = ui_key_from_scancode(SDL_SCANCODE_S);
  else if (strcmp(key_name, "a") == 0 || strcmp(key_name, "A") == 0) k = ui_key_from_scancode(SDL_SCANCODE_A);
  else if (strcmp(key_name, "p") == 0 || strcmp(key_name, "P") == 0) k = ui_key_from_scancode(SDL_SCANCODE_P);
  else if (strcmp(key_name, "m") == 0 || strcmp(key_name, "M") == 0) k = DP_UI_SOUND;
  else if (strcmp(key_name, "/") == 0) k = ui_key_from_scancode(SDL_SCANCODE_SLASH);
  else if (strcmp(key_name, "g") == 0 || strcmp(key_name, "G") == 0) k = ui_key_from_scancode(SDL_SCANCODE_G);
  else if (strcmp(key_name, "t") == 0 || strcmp(key_name, "T") == 0) k = ui_key_from_scancode(SDL_SCANCODE_T);
  else if (strcmp(key_name, "v") == 0 || strcmp(key_name, "V") == 0) k = ui_key_from_scancode(SDL_SCANCODE_V);
  host->inj_ui_keys |= k;
  host->inj_ui_key_set = 1;
}

void dp_host_inject_ui_pad(dp_host *host, dp_pad_code pad) {
  if (!host || pad <= DP_PAD_NONE || pad >= DP_PAD_COUNT) return;
  uint32_t k = 0u;
  switch (pad) {
    case DP_PAD_A: k = DP_UI_ACTIVATE; break;
    case DP_PAD_B: k = DP_UI_BACK; break;
    case DP_PAD_X: k = DP_UI_PROFILE | DP_UI_SECONDARY; break;
    case DP_PAD_Y: k = DP_UI_ABOUT | DP_UI_TROPHIES; break;
    case DP_PAD_LB: k = DP_UI_TAB_PREV | DP_UI_PREV_PART; break;
    case DP_PAD_RB: k = DP_UI_TAB_NEXT | DP_UI_NEXT_PART; break;
    case DP_PAD_LT: k = DP_UI_PAGE_PREV; break;
    case DP_PAD_RT: k = DP_UI_PAGE_NEXT; break;
    case DP_PAD_BACK: k = DP_UI_SEARCH; break;
    case DP_PAD_START: k = DP_UI_SETTINGS; break;
    case DP_PAD_LS: k = DP_UI_ZOOM; break;
    case DP_PAD_RS: k = DP_UI_SOUND; break;
    case DP_PAD_DPAD_UP: k = DP_UI_UP; break;
    case DP_PAD_DPAD_DOWN: k = DP_UI_DOWN; break;
    case DP_PAD_DPAD_LEFT: k = DP_UI_LEFT; break;
    case DP_PAD_DPAD_RIGHT: k = DP_UI_RIGHT; break;
    default: break;
  }
  host->inj_ui_pad_keys |= k;
  host->inj_ui_pad_set = 1;
  host->inj_pad_connected = 1;
}

void dp_host_inject_mouse_click(dp_host *host, int x, int y) {
  if (!host) return;
  host->inj_mouse_clicked = 1;
  host->pointer_away = 0;
  dp_touch_pull_stop(&host->menu_pull);
  host->inj_mouse_x = x;
  host->inj_mouse_y = y;
  /* and there it stays afterwards, in the middle of that pixel, as the system would tell it */
  host->last_mouse_wx = (float)x;
  host->last_mouse_wy = (float)y;
  if (host->native_ui) {
    float k = dp_host_menu_scale(host), per_x = 1.0f, per_y = 1.0f;
    real_from_window(host, 1.0f, 1.0f, &per_x, &per_y);
    host->last_mouse_wx = ((float)x + 0.5f) * k / per_x;
    host->last_mouse_wy = ((float)y + 0.5f) * k / per_y;
  }
  host->mouse_has_pos = 1;
  host->input_mode = DP_UI_INPUT_KEYS;
}

void dp_host_inject_text(dp_host *host, const char *utf8) {
  if (!host || !utf8 || !utf8[0]) return;
  append_utf8_text(host->inj_text_input, sizeof host->inj_text_input, utf8);
}

static int is_key_bound(const dp_host *host, dp_key_code key) {
  if (!host || key == DP_KEY_NONE) return 0;
  for (uint32_t i = 0u; i < host->button_count; i++) {
    if (host->buttons[i].dp_key == key) return 1;
  }
  return 0;
}

/* Whether a place in the window is on a game's corner button, 44 of a menu's pixels wide and 12 from the corner. */
static int point_in_settings_btn(const dp_host *host, float wx, float wy) {
  float k = dp_host_menu_scale(host), x = 0.0f, y = 0.0f;
  real_from_window(host, wx, wy, &x, &y);
  return x >= 12.0f * k && x < 56.0f * k && y >= 12.0f * k && y < 56.0f * k;
}

/* F11 and Alt+Enter: into full screen and out of it, wherever the launcher is. A game's button on F11 or on that Alt
   goes first, and so does a player who is picking a key for one. */
static int is_fullscreen_key(const dp_host *host, const SDL_KeyboardEvent *key) {
  if (!dp_host_can_fullscreen() || host->picking_key) return 0;
  if (key->scancode == SDL_SCANCODE_F11) return !is_key_bound(host, DP_KEY_F11);
  if (key->scancode != SDL_SCANCODE_RETURN && key->scancode != SDL_SCANCODE_KP_ENTER) return 0;
  return ((key->mod & SDL_KMOD_LALT) != 0 && !is_key_bound(host, DP_KEY_LALT)) ||
         ((key->mod & SDL_KMOD_RALT) != 0 && !is_key_bound(host, DP_KEY_RALT));
}

void dp_host_set_key_pick(dp_host *host, int on) {
  if (host) host->picking_key = on ? 1 : 0;
}

void dp_host_set_rebind_mode(dp_host *host, int enabled) {
  if (!host) return;
  int next = enabled ? 1 : 0;
  if (host->rebind_mode == next) return;
  host->rebind_mode = next;
  host->pad_sel_down_ms = 0u;
  host->pad_start_down_ms = 0u;
  host->pad_sel_emitted = 0;
  host->pad_start_emitted = 0;
  host->pad_sel_spent = 0;
  host->pad_start_spent = 0;
  host->pad_sel_defer = 0;
  host->pad_start_defer = 0;
  host->pad_combo_before = 0;
}

static int rumble_pad_gated(const dp_host *host, SDL_Gamepad *pad, uint16_t low_frequency, uint16_t high_frequency, uint32_t duration_ms) {
  if (!host || host->headless || !pad) return 0;
  if (host->rumble_level <= 0) {
    if (low_frequency == 0u && high_frequency == 0u) (void)SDL_RumbleGamepad(pad, 0u, 0u, 0u);
    return 0;
  }
  uint16_t lo = low_frequency;
  uint16_t hi = high_frequency;
  if (host->rumble_level == 1) {
    lo = (uint16_t)(((uint32_t)lo * 40u + 50u) / 100u);
    hi = (uint16_t)(((uint32_t)hi * 40u + 50u) / 100u);
  }
  return SDL_RumbleGamepad(pad, lo, hi, duration_ms) ? 1 : 0;
}

int dp_host_rumble(dp_host *host, uint16_t low_frequency, uint16_t high_frequency, uint32_t duration_ms) {
  if (!host) return 0;
  return rumble_pad_gated(host, host->gamepad, low_frequency, high_frequency, duration_ms);
}

int dp_host_rumble_port(dp_host *host, int port, uint16_t low_frequency, uint16_t high_frequency, uint32_t duration_ms) {
  if (!host) return 0;
  return rumble_pad_gated(host, gamepad_for_port(host, port), low_frequency, high_frequency, duration_ms);
}

void dp_host_rumble_stop(dp_host *host) {
  (void)dp_host_rumble(host, 0u, 0u, 0u);
}

void dp_host_set_stick_deadzone(dp_host *host, int percent) {
  if (!host) return;
  if (percent < 5) percent = 5;
  else if (percent > 40) percent = 40;
  host->stick_deadzone_pct = percent;
}

int dp_host_get_stick_deadzone(const dp_host *host) {
  return host ? host->stick_deadzone_pct : DP_DEFAULT_STICK_DEADZONE_PCT;
}

void dp_host_set_rumble_level(dp_host *host, int level) {
  if (!host) return;
  if (level < 0) level = 0;
  else if (level > 2) level = 2;
  host->rumble_level = level;
  if (level == 0 && !host->headless) {
    for (int i = 0; i < host->gamepad_count; i++) {
      if (host->gamepads[i]) (void)SDL_RumbleGamepad(host->gamepads[i], 0u, 0u, 0u);
    }
  }
}

int dp_host_get_rumble_level(const dp_host *host) {
  return host ? host->rumble_level : 2;
}

/* Hides the OS cursor immediately during gamepad use (windowed or fullscreen) and after 3 s idle in fullscreen. */
static void pace_pointer(dp_host *host) {
  if (!host || host->headless) return;
  int hide = (host->input_mode == DP_UI_INPUT_PAD) ||
             (host->fullscreen && SDL_GetTicks() - host->pointer_moved_ms > 3000u);
  if (hide == host->pointer_hidden) return;
  host->pointer_hidden = hide;
  if (hide) (void)SDL_HideCursor();
  else (void)SDL_ShowCursor();
}

static void draw_desktop_settings_button(dp_host *host) {
  if (!host || !host->renderer || !host->touch_controls_active || host->headless || touch_overlay_active(host)) return;
  if (!host->settings_btn_tex) {
    SDL_Texture *tex = SDL_CreateTexture(host->renderer, SDL_PIXELFORMAT_RGBA32,
                                         SDL_TEXTUREACCESS_STREAMING, 44, 44);
    if (!tex) return;
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    uint32_t px[44 * 44];
    for (int y = 0; y < 44; y++) {
      for (int x = 0; x < 44; x++) {
        int in_x = x >= 2 && x < 42;
        int in_y = y >= 2 && y < 42;
        int on_border = (y < 2 && in_x) || (y >= 42 && in_x) || (x < 2 && in_y) || (x >= 42 && in_y);
        if (on_border) px[y * 44 + x] = DP_TOUCH_COL_FRAME;
        else if (in_x && in_y) px[y * 44 + x] = DP_TOUCH_COL_FILL;
        else px[y * 44 + x] = 0u;
      }
    }
    /* 9x9 sliders icon at 2x scale centered at (13, 13). */
    static const uint8_t SLIDERS_9[9][9] = {
      { 0,0,0,0,0,1,1,0,0 },
      { 1,1,1,1,1,1,1,1,1 },
      { 0,0,0,0,0,1,1,0,0 },
      { 0,1,1,0,0,0,0,0,0 },
      { 1,1,1,1,1,1,1,1,1 },
      { 0,1,1,0,0,0,0,0,0 },
      { 0,0,0,0,1,1,0,0,0 },
      { 1,1,1,1,1,1,1,1,1 },
      { 0,0,0,0,1,1,0,0,0 }
    };
    for (int sy = 0; sy < 9; sy++) {
      for (int sx = 0; sx < 9; sx++) {
        if (!SLIDERS_9[sy][sx]) continue;
        int bx = 13 + sx * 2;
        int by = 13 + sy * 2;
        for (int dy = 0; dy < 2; dy++) {
          for (int dx = 0; dx < 2; dx++) {
            px[(by + dy) * 44 + (bx + dx)] = DP_TOUCH_COL_INK;
          }
        }
      }
    }
    if (!SDL_UpdateTexture(tex, NULL, px, 44 * (int)sizeof(uint32_t))) {
      SDL_DestroyTexture(tex);
      return;
    }
    host->settings_btn_tex = tex;
  }

  uint8_t alpha = host->settings_btn_hover ? 255u : (uint8_t)((host->touch_ui.opacity * 179) / 100);
  int restore_logical = !host->touch_present_mode;
  if (restore_logical) {
    (void)set_logical_presentation_cached(host, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
  }
  float k = dp_host_menu_scale(host);
  SDL_SetTextureScaleMode(host->settings_btn_tex, menu_scale_mode(k));
  SDL_SetTextureAlphaMod(host->settings_btn_tex, alpha);
  SDL_FRect dst = { 12.0f * k, 12.0f * k, 44.0f * k, 44.0f * k };
  SDL_RenderTexture(host->renderer, host->settings_btn_tex, NULL, &dst);
  if (restore_logical) {
    (void)update_logical_presentation(host);
  }
}

/* Where the game stands in a window of `win_w` by `win_h` pixels: at its picked scale or integer/fit fallback, centered. */
static void game_rect_in_window(const dp_host *host, int win_w, int win_h, SDL_FRect *out) {
  dp_display_scale_rect(
    win_w, win_h, host->tex_width, host->tex_height,
    host->display_scale, host->integer_scale, dp_host_screen_step(host),
    &out->x, &out->y, &out->w, &out->h
  );
}

void dp_host_poll(dp_host *host, dp_host_events *out) {
  if (!out) return;
  memset(out, 0, sizeof *out);
  if (!host) return;

  uint32_t event_edges = 0u;
  uint32_t fresh_key_dir = 0u;
  int click_this_frame = 0;
  float click_wx = 0.0f;
  float click_wy = 0.0f;
  /* in a menu a finger is a finger and the mouse a mouse, though the system may tell each of them as the other too */
  const int in_menu = !host->touch_controls_active;
  host->polls++;
  SDL_Event ev;
  while (SDL_PollEvent(&ev)) {
    take_render_event(host, &ev);
    if (ev.type == SDL_EVENT_QUIT) {
      out->quit = 1;
    } else if (take_window_event(host, &ev)) {
      /* the window's own news */
    } else if (ev.type == SDL_EVENT_KEY_DOWN && is_fullscreen_key(host, &ev.key)) {
      if (!ev.key.repeat) dp_host_set_fullscreen(host, !host->fullscreen);
      host->spent_key = ev.key.scancode;
    } else if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.scancode == host->spent_key && ev.key.repeat) {
      /* still held since it did something else */
    } else if (ev.type == SDL_EVENT_KEY_DOWN) {
      if (ev.key.scancode == host->spent_key) host->spent_key = SDL_SCANCODE_UNKNOWN;
      host->input_mode = DP_UI_INPUT_KEYS;
      if (!ev.key.repeat) {
        if (ev.key.scancode == SDL_SCANCODE_M) {
          event_edges |= (ev.key.mod & SDL_KMOD_SHIFT) ? DP_UI_THEME : DP_UI_SOUND;
        } else if (host->text_input_active && ev.key.scancode == SDL_SCANCODE_SPACE) {
          /* Suppress Space->Activate while typing into search/text fields so multi-word typing works. */
        } else if ((ev.key.scancode == SDL_SCANCODE_RETURN || ev.key.scancode == SDL_SCANCODE_KP_ENTER) &&
                   (ev.key.mod & SDL_KMOD_SHIFT) && !host->text_input_active) {
          event_edges |= DP_UI_PLAY;
        } else {
          uint32_t kb = ui_key_from_scancode(ev.key.scancode);
          event_edges |= kb;
          if (kb & (DP_UI_UP | DP_UI_DOWN | DP_UI_LEFT | DP_UI_RIGHT)) {
            fresh_key_dir = kb & (DP_UI_UP | DP_UI_DOWN | DP_UI_LEFT | DP_UI_RIGHT);
          }
        }
        if (ev.key.scancode == SDL_SCANCODE_F && (ev.key.mod & SDL_KMOD_CTRL) && !(ev.key.mod & SDL_KMOD_GUI)) {
          event_edges |= DP_UI_SEARCH;
        }
        if (ev.key.scancode == SDL_SCANCODE_BACKSPACE) {
          out->text_backspace = 1;
        }
        dp_key_code cap = dp_key_from_sdl(ev.key.scancode);
        if (cap != DP_KEY_NONE && out->captured_key == DP_KEY_NONE) out->captured_key = cap;
        if (ev.key.key == SDLK_ESCAPE) {
          out->escape_pressed = 1;
        } else if (ev.key.scancode == SDL_SCANCODE_H &&
                   (ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) == 0 &&
                   !is_key_bound(host, DP_KEY_H)) {
          out->sheet_toggle = 1;
        } else if (ev.key.key == SDLK_F9) {
          out->report_pressed = 1;
        } else if (ev.key.key == SDLK_F10) {
          out->viewer_pressed = 1;
        } else if (ev.key.key == SDLK_F8 && !host->native_ui && !is_key_bound(host, DP_KEY_F8)) {
          if (host->display_scale != DP_DISPLAY_SCALE_LEGACY) {
            host->display_scale = dp_display_scale_next(host->display_scale);
            host->integer_scale = (host->display_scale != DP_DISPLAY_SCALE_FIT) ? 1 : 0;
          } else {
            host->integer_scale = !host->integer_scale;
            (void)update_logical_presentation(host);
          }
        }
      } else {
        if (ev.key.scancode == SDL_SCANCODE_BACKSPACE) {
          out->text_backspace = 1;
        }
      }
    } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      const int by_touch = ev.button.which == SDL_TOUCH_MOUSEID;
      if (!by_touch) {
        host->pointer_moved_ms = SDL_GetTicks();
        host->input_mode = DP_UI_INPUT_KEYS;
        host->pointer_away = 0;
      }
      if (ev.button.button == SDL_BUTTON_LEFT) {
        host->last_mouse_wx = ev.button.x;
        host->last_mouse_wy = ev.button.y;
        host->mouse_has_pos = 1;
        host->touch_mouse_held = by_touch;
        if (!(by_touch && in_menu) && !host->suppress_mouse_until_up && !click_this_frame) {
          click_this_frame = 1;
          click_wx = ev.button.x;
          click_wy = ev.button.y;
        }
      }
    } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
      if (ev.button.button == SDL_BUTTON_LEFT) {
        host->suppress_mouse_until_up = 0;
        host->last_mouse_wx = ev.button.x;
        host->last_mouse_wy = ev.button.y;
        host->mouse_has_pos = 1;
      }
    } else if (ev.type == SDL_EVENT_MOUSE_MOTION) {
      const int real_mouse = (ev.motion.which != SDL_TOUCH_MOUSEID);
      if (real_mouse) {
        float rel2 = ev.motion.xrel * ev.motion.xrel + ev.motion.yrel * ev.motion.yrel;
        int moved_enough = 0;
        if (!host->mouse_has_pos) {
          if (!host->pointer_away && host->input_mode != DP_UI_INPUT_PAD) {
            moved_enough = 1;
          } else if (rel2 > 4.0f) {
            moved_enough = 1;
          } else {
            host->last_mouse_wx = ev.motion.x;
            host->last_mouse_wy = ev.motion.y;
            host->mouse_has_pos = 1;
          }
        } else {
          float dx = ev.motion.x - host->last_mouse_wx;
          float dy = ev.motion.y - host->last_mouse_wy;
          float dist2 = dx * dx + dy * dy;
          moved_enough = (dist2 > 4.0f || rel2 > 4.0f);
        }
        if (moved_enough) {
          host->pointer_moved_ms = SDL_GetTicks();
          host->pointer_away = 0;
          if (host->input_mode == DP_UI_INPUT_PAD) host->input_mode = DP_UI_INPUT_KEYS;
          host->last_mouse_wx = ev.motion.x;
          host->last_mouse_wy = ev.motion.y;
          host->mouse_has_pos = 1;
        } else if (!host->pointer_away && host->input_mode != DP_UI_INPUT_PAD) {
          host->last_mouse_wx = ev.motion.x;
          host->last_mouse_wy = ev.motion.y;
          host->mouse_has_pos = 1;
        }
      } else {
        host->last_mouse_wx = ev.motion.x;
        host->last_mouse_wy = ev.motion.y;
        host->mouse_has_pos = 1;
      }
    } else if (ev.type == SDL_EVENT_TEXT_INPUT) {
      if (ev.text.text) {
        append_utf8_text(out->text_input, sizeof out->text_input, ev.text.text);
      }
    } else if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
      if (ev.wheel.y > 0.0f) out->mouse_wheel_y += 1;
      else if (ev.wheel.y < 0.0f) out->mouse_wheel_y -= 1;
      out->wheel_x_px += ev.wheel.x * 48.0f;
      out->wheel_y_px += ev.wheel.y * 48.0f;
    } else if (ev.type == SDL_EVENT_DROP_BEGIN) {
      free_string_list(host->drop_paths, &host->drop_count);
      host->drag_hover = 1;
      host->drop_batch_active = 1;
      host->drop_ready = 0;
    } else if (ev.type == SDL_EVENT_DROP_FILE) {
      if (ev.drop.data && host->drop_count < MAX_PICKED_FILES) {
        char *cp = dp_strdup(ev.drop.data);
        if (cp) host->drop_paths[host->drop_count++] = cp;
        if (!host->drop_batch_active) host->drop_ready = 1;
      }
    } else if (ev.type == SDL_EVENT_DROP_COMPLETE) {
      host->drag_hover = 0;
      host->drop_batch_active = 0;
      if (host->drop_count > 0) host->drop_ready = 1;
    } else if (ev.type == SDL_EVENT_SYSTEM_THEME_CHANGED) {
      host->system_theme = dp_sys_theme_from_sdl(SDL_GetSystemTheme());
      out->system_theme_changed = 1;
    } else if (ev.type == SDL_EVENT_GAMEPAD_ADDED) {
      add_gamepad_id(host, ev.gdevice.which, 1);
    } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
      int idx = find_gamepad_slot(host, ev.gbutton.which);
      if (idx >= 0 && ev.gbutton.which != host->gamepad_id &&
          (host->player_count <= 1 || find_gamepad_port(host, ev.gbutton.which) == 0)) {
        focus_gamepad_slot(host, idx);
      }
    } else if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
      int v = (int)ev.gaxis.value;
      if (v > 16384 || v < -16384) {
        int idx = find_gamepad_slot(host, ev.gaxis.which);
        if (idx >= 0 && ev.gaxis.which != host->gamepad_id &&
            (host->player_count <= 1 || find_gamepad_port(host, ev.gaxis.which) == 0)) {
          focus_gamepad_slot(host, idx);
        }
      }
    } else if (in_menu && ev.type >= SDL_EVENT_FINGER_DOWN && ev.type <= SDL_EVENT_FINGER_CANCELED &&
               ev.tfinger.touchID == SDL_MOUSE_TOUCHID) {
      /* the mouse, which has told its own */
    } else if (ev.type == SDL_EVENT_FINGER_DOWN) {
      host->input_mode = DP_UI_INPUT_TOUCH;
      handle_touch_pointer(host, (uint64_t)ev.tfinger.fingerID, DP_TOUCH_DOWN, ev.tfinger.x, ev.tfinger.y, touch_event_ms(host, &ev));
    } else if (ev.type == SDL_EVENT_FINGER_MOTION) {
      handle_touch_pointer(host, (uint64_t)ev.tfinger.fingerID, DP_TOUCH_MOVE, ev.tfinger.x, ev.tfinger.y, touch_event_ms(host, &ev));
    } else if (ev.type == SDL_EVENT_FINGER_UP) {
      handle_touch_pointer(host, (uint64_t)ev.tfinger.fingerID, DP_TOUCH_UP, ev.tfinger.x, ev.tfinger.y, touch_event_ms(host, &ev));
    } else if (ev.type == SDL_EVENT_FINGER_CANCELED) {
      handle_touch_pointer(host, (uint64_t)ev.tfinger.fingerID, DP_TOUCH_CANCEL, ev.tfinger.x, ev.tfinger.y, touch_event_ms(host, &ev));
    } else if (ev.type == SDL_EVENT_GAMEPAD_REMOVED) {
      remove_gamepad_id(host, ev.gdevice.which, 1);
    }
  }

  /* a system that never went into full screen, or left it by itself, is believed after a moment */
  if (!host->headless && host->window && SDL_GetTicks() - host->fullscreen_asked_ms > 1500u) {
    host->fullscreen = (SDL_GetWindowFlags(host->window) & SDL_WINDOW_FULLSCREEN) ? 1 : 0;
  }
  tell_window_place(host, 0);

  int numkeys = 0;
  const bool *keys = SDL_GetKeyboardState(&numkeys);
  if (keys && (int)host->spent_key < numkeys && !keys[host->spent_key]) host->spent_key = SDL_SCANCODE_UNKNOWN;
  if (!host->headless && keys) {
    uint64_t now_ms = (uint64_t)SDL_GetTicks();
    if (fresh_key_dir) {
      host->key_rep_dir = fresh_key_dir;
      host->key_rep_next_ms = now_ms + (uint64_t)DP_PAD_REPEAT_DELAY_MS;
    } else {
      uint32_t held_dir = sample_held_keyboard_dir(keys, numkeys, host->key_rep_dir);
      if (held_dir && held_dir == host->key_rep_dir) {
        event_edges |= dp_pad_repeat_step(held_dir, now_ms, &host->key_rep_dir, &host->key_rep_next_ms);
      } else if (!held_dir) {
        host->key_rep_dir = 0u;
        host->key_rep_next_ms = 0u;
      } else {
        host->key_rep_dir = held_dir;
        host->key_rep_next_ms = now_ms + (uint64_t)DP_PAD_REPEAT_DELAY_MS;
      }
    }
  }

  int16_t lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0;
  uint32_t pad_ui = 0u;
  uint32_t pad_dir = 0u;

  if (host->gamepad) {
    lx = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_LEFTX);
    ly = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_LEFTY);
    rx = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_RIGHTX);
    ry = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_RIGHTY);
    lt = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    rt = (int16_t)SDL_GetGamepadAxis(host->gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    apply_radial_deadzone_i16(lx, ly, host->stick_deadzone_pct, &out->input.left_x, &out->input.left_y);
    apply_radial_deadzone_i16(rx, ry, host->stick_deadzone_pct, &out->input.right_x, &out->input.right_y);
    out->input.trigger_l = lt > 0 ? (uint8_t)(lt >> 7) : 0u;
    out->input.trigger_r = rt > 0 ? (uint8_t)(rt >> 7) : 0u;

    pad_ui = sample_gamepad_ui_keys(host, host->gamepad);
    pad_dir = sample_gamepad_ui_dir(host);
    /* Right stick vertical scrolls open views (the site's first launcher: |ry| > 0.2 -> ry * 16 px). */
    if (ry > 6553 || ry < -6553) {
      int dy = (int)((double)ry / 32767.0 * 16.0);
      if (dy == 0) dy = ry > 0 ? 1 : -1;
      out->pad_scroll_y = dy;
      host->input_mode = DP_UI_INPUT_PAD;
    }
    int guide_down = SDL_GetGamepadButton(host->gamepad, SDL_GAMEPAD_BUTTON_GUIDE) ? 1 : 0;
    if (guide_down && !host->prev_guide_down) out->sheet_toggle = 1;
    host->prev_guide_down = guide_down;
  } else {
    host->prev_guide_down = 0;
  }
  for (int k = 1; k < DP_KEY_COUNT; k++) {
    if (host->inj_keys[k] && !host->prev_inj_keys[k]) {
      if (out->captured_key == DP_KEY_NONE) out->captured_key = (dp_key_code)k;
      event_edges |= ui_key_from_scancode(sdl_scancode_from_dp((dp_key_code)k));
      if (k == DP_KEY_H && !is_key_bound(host, DP_KEY_H)) out->sheet_toggle = 1;
    }
    host->prev_inj_keys[k] = host->inj_keys[k];
  }
  if (host->inj_ui_key_set) {
    host->input_mode = DP_UI_INPUT_KEYS;
    event_edges |= host->inj_ui_keys;
    if (host->inj_text_backspace) out->text_backspace = 1;
    host->inj_ui_keys = 0u;
    host->inj_ui_key_set = 0;
    host->inj_text_backspace = 0;
  }
  if (host->inj_text_input[0]) {
    host->input_mode = DP_UI_INPUT_KEYS;
    snprintf(out->text_input, sizeof out->text_input, "%s", host->inj_text_input);
    host->inj_text_input[0] = '\0';
  }

  uint32_t phys_pad = sample_sdl_pad_mask(host, host->gamepad, lx, ly, rx, ry, lt, rt);
  uint32_t eff_phys = phys_pad;
  if (!host->rebind_mode) {
    const uint32_t back_bit = 1u << (uint32_t)DP_PAD_BACK;
    const uint32_t start_bit = 1u << (uint32_t)DP_PAD_START;
    const uint32_t ab_mask = (1u << (uint32_t)DP_PAD_A) | (1u << (uint32_t)DP_PAD_B);
    uint64_t now_ms = menu_clock_ms(host);
    int sel_raw = (phys_pad & back_bit) != 0u;
    int st_raw = (phys_pad & start_bit) != 0u;
    int combo = sel_raw && st_raw && (phys_pad & ab_mask) != ab_mask;
    if (combo) {
      if (!host->pad_combo_before) out->sheet_toggle = 1;
      host->pad_sel_spent = 1;
      host->pad_start_spent = 1;
      host->pad_sel_down_ms = 0u;
      host->pad_start_down_ms = 0u;
      host->pad_sel_emitted = 0;
      host->pad_start_emitted = 0;
      host->pad_sel_defer = 0;
      host->pad_start_defer = 0;
    }
    host->pad_combo_before = combo;

    int sel_emit = 0;
    if (sel_raw) {
      if (!host->pad_sel_spent) {
        if (!host->pad_sel_held) {
          host->pad_sel_down_ms = now_ms;
          host->pad_sel_emitted = 0;
        }
        if (!host->pad_sel_emitted && now_ms - host->pad_sel_down_ms >= DP_PAD_COMBO_WINDOW_MS) {
          host->pad_sel_emitted = 1;
        }
        sel_emit = host->pad_sel_emitted;
      }
    } else {
      if (host->pad_sel_held && !host->pad_sel_spent && !host->pad_sel_emitted) {
        /* Quick tap released before 45 ms window: emit guaranteed 1-frame deferred press. */
        host->pad_sel_defer = 1;
      }
      host->pad_sel_spent = 0;
      host->pad_sel_emitted = 0;
      host->pad_sel_down_ms = 0u;
    }
    if (host->pad_sel_defer) {
      sel_emit = 1;
      host->pad_sel_defer = 0;
    }
    host->pad_sel_held = sel_raw;

    int st_emit = 0;
    if (st_raw) {
      if (!host->pad_start_spent) {
        if (!host->pad_start_held) {
          host->pad_start_down_ms = now_ms;
          host->pad_start_emitted = 0;
        }
        if (!host->pad_start_emitted && now_ms - host->pad_start_down_ms >= DP_PAD_COMBO_WINDOW_MS) {
          host->pad_start_emitted = 1;
        }
        st_emit = host->pad_start_emitted;
      }
    } else {
      if (host->pad_start_held && !host->pad_start_spent && !host->pad_start_emitted) {
        host->pad_start_defer = 1;
      }
      host->pad_start_spent = 0;
      host->pad_start_emitted = 0;
      host->pad_start_down_ms = 0u;
    }
    if (host->pad_start_defer) {
      st_emit = 1;
      host->pad_start_defer = 0;
    }
    host->pad_start_held = st_raw;

    eff_phys &= ~(back_bit | start_bit);
    if (sel_emit) eff_phys |= back_bit;
    if (st_emit) eff_phys |= start_bit;
  }

  uint32_t eff_inj = host->inj_pad_mask;
  if (!host->rebind_mode) {
    const uint32_t back_bit = 1u << (uint32_t)DP_PAD_BACK;
    const uint32_t start_bit = 1u << (uint32_t)DP_PAD_START;
    const uint32_t ab_mask = (1u << (uint32_t)DP_PAD_A) | (1u << (uint32_t)DP_PAD_B);
    int inj_combo = (eff_inj & back_bit) != 0u && (eff_inj & start_bit) != 0u && (eff_inj & ab_mask) != ab_mask;
    if (inj_combo) {
      if (!host->inj_pad_combo_before) out->sheet_toggle = 1;
      eff_inj &= ~(back_bit | start_bit);
    }
    host->inj_pad_combo_before = inj_combo;
  }

  uint32_t cur_pad_mask = eff_inj | eff_phys;
  uint32_t pad_edges = cur_pad_mask & ~host->prev_pad_mask;
  host->prev_pad_mask = cur_pad_mask;
  if (pad_edges != 0u) {
    for (int p = 1; p < DP_PAD_COUNT; p++) {
      if (pad_edges & (1u << (uint32_t)p)) {
        out->captured_pad = (dp_pad_code)p;
        break;
      }
    }
  }

  uint32_t pad_dir_step = dp_pad_repeat_step(pad_dir, (uint64_t)SDL_GetTicks(),
                                             &host->pad_rep_dir, &host->pad_rep_next_ms);
  uint32_t pad_ui_edges = (pad_ui & ~host->prev_pad_ui_keys) | pad_dir_step;
  if (host->inj_ui_pad_set) {
    pad_ui_edges |= host->inj_ui_pad_keys;
    host->inj_ui_pad_keys = 0u;
    host->inj_ui_pad_set = 0;
    host->input_mode = DP_UI_INPUT_PAD;
  }
  if (pad_edges != 0u || pad_ui_edges != 0u) host->input_mode = DP_UI_INPUT_PAD;
  pace_pointer(host);
  if (!click_this_frame &&
      (host->input_mode == DP_UI_INPUT_PAD || event_edges != 0u || pad_ui_edges != 0u || host->pointer_hidden)) {
    host->pointer_away = 1;
  }
  host->prev_pad_ui_keys = pad_ui;
  host->prev_ui_keys = pad_ui | pad_dir;
  out->ui_keys = event_edges | pad_ui_edges;

  uint32_t mask = 0;
  for (uint32_t i = 0; i < host->button_count; i++) {
    const button_map *m = &host->buttons[i];
    int down = 0;
    if (keys && m->key != SDL_SCANCODE_UNKNOWN && m->key != host->spent_key && (int)m->key < numkeys && keys[m->key]) down = 1;
    if (!down && m->dp_key > DP_KEY_NONE && m->dp_key < DP_KEY_COUNT && host->inj_keys[m->dp_key]) down = 1;
    if (!down && m->dp_pad > DP_PAD_NONE && m->dp_pad < DP_PAD_COUNT && (cur_pad_mask & (1u << (uint32_t)m->dp_pad))) down = 1;
    if (!down && host->gamepad && !host->has_stick_buttons && m->is_dpad != 0) {
      if (m->is_dpad == 1 && (host->lstick_dir_mask & 0x01u)) down = 1;
      else if (m->is_dpad == 2 && (host->lstick_dir_mask & 0x02u)) down = 1;
      else if (m->is_dpad == 3 && (host->lstick_dir_mask & 0x04u)) down = 1;
      else if (m->is_dpad == 4 && (host->lstick_dir_mask & 0x08u)) down = 1;
    }
    if (down && m->bit < 32u) mask |= (1u << m->bit);
  }
  out->input.buttons = mask;
  {
    int boost = 0;
    if (keys && ((SDL_SCANCODE_LSHIFT < numkeys && keys[SDL_SCANCODE_LSHIFT]) ||
                 (SDL_SCANCODE_RSHIFT < numkeys && keys[SDL_SCANCODE_RSHIFT]))) {
      boost = 1;
    }
    if (host->inj_keys[DP_KEY_LSHIFT] || host->inj_keys[DP_KEY_RSHIFT]) boost = 1;
    if (cur_pad_mask & (1u << (uint32_t)DP_PAD_X)) boost = 1;
    out->extra_boost_held = boost;
  }

  refresh_touch_layout(host);
  out->touch_controls_visible = host->touch_controls_visible;
  out->touch_layout = host->touch_layout;
  if (host->touch_controls_active && touch_overlay_active(host)) {
    if (dp_touch_ui_step_input(&host->touch_ui, host->controls_ref, &out->input)) {
      out->menu_pressed = 1;
    }
  }
  if (host->background_requested) {
    out->background_requested = 1;
    host->background_requested = 0;
  }
  if (!host->headless && host->window) {
    out->unfocused = host->focus_lost || (SDL_GetWindowFlags(host->window) & SDL_WINDOW_MINIMIZED) != 0;
  }

  if (host->renderer) {
    float wx = 0.0f, wy = 0.0f;
    SDL_MouseButtonFlags mb = SDL_GetMouseState(&wx, &wy);
    int down = (mb & SDL_BUTTON_LMASK) ? 1 : 0;
    if (!down) host->touch_mouse_held = 0;
    if (!down && !click_this_frame) host->suppress_mouse_until_up = 0;
    if (in_menu && host->touch_mouse_held) down = 0;
    if (!click_this_frame && down && !host->prev_mouse_down && !host->suppress_mouse_until_up) {
      click_this_frame = 1;
      click_wx = wx;
      click_wy = wy;
    }
    if (host->mouse_has_pos && host->headless) {
      wx = host->last_mouse_wx;
      wy = host->last_mouse_wy;
    }
    float use_wx = click_this_frame ? click_wx : wx;
    float use_wy = click_this_frame ? click_wy : wy;
    host->settings_btn_hover = (!host->pointer_away && host->touch_controls_active && !host->headless &&
                                !touch_overlay_active(host) && point_in_settings_btn(host, use_wx, use_wy)) ? 1 : 0;
    if (click_this_frame && host->touch_controls_active && !host->headless && !touch_overlay_active(host) &&
        point_in_settings_btn(host, click_wx, click_wy)) {
      out->sheet_toggle = 1;
      click_this_frame = 0;
      host->suppress_mouse_until_up = 1;
    }
    out->mouse_down = (down && !host->suppress_mouse_until_up) ? 1 : 0;

    dp_touch_pull_news news = { 0, 0, 0, 0 };
    if (in_menu) {
      /* anything else that moves in the menu ends a glide */
      if (out->ui_keys != 0u || out->mouse_wheel_y != 0 || out->wheel_x_px != 0.0f || out->wheel_y_px != 0.0f ||
          out->pad_scroll_y != 0 || click_this_frame) {
        dp_touch_pull_stop(&host->menu_pull);
      }
      dp_touch_pull_step(&host->menu_pull, menu_clock_ms(host), &news);
      out->finger.down = host->menu_pull.down;
      out->finger.landed = news.landed;
      out->finger.from_x = (int)host->menu_pull.from_x;
      out->finger.from_y = (int)host->menu_pull.from_y;
      out->finger.x = (int)host->menu_pull.x;
      out->finger.y = (int)host->menu_pull.y;
      out->finger.scroll_x = news.scroll_x;
      out->finger.scroll_y = news.scroll_y;
      if (host->menu_pull.down) out->mouse_down = 1;
    }
    int by_finger = news.tapped || out->finger.down;
    float at_wx = news.tapped ? host->menu_tap_wx : by_finger ? host->menu_finger_wx : use_wx;
    float at_wy = news.tapped ? host->menu_tap_wy : by_finger ? host->menu_finger_wy : use_wy;
    {
      float k = dp_host_menu_scale(host), px = 0.0f, py = 0.0f;
      real_from_window(host, at_wx, at_wy, &px, &py);
      out->menu_mouse_x = (int)(px / k);
      out->menu_mouse_y = (int)(py / k);
    }
    if (!host->touch_controls_active) {
      float gx = (float)out->menu_mouse_x, gy = (float)out->menu_mouse_y;
      if (host->native_ui || SDL_RenderCoordinatesFromWindow(host->renderer, at_wx, at_wy, &gx, &gy)) {
        out->mouse_x = (int)gx;
        out->mouse_y = (int)gy;
        out->mouse_clicked = (news.tapped || click_this_frame) ? 1 : 0;
      }
    } else if (touch_overlay_active(host)) {
      const dp_touch_rect *gr = &host->touch_layout.game_rect;
      if (gr->w > 0 && gr->h > 0 && host->tex_width > 0 && host->tex_height > 0) {
        float px = 0.0f, py = 0.0f;
        real_from_window(host, use_wx, use_wy, &px, &py);
        int ix = (int)(((px - (float)gr->x) * (float)host->tex_width) / (float)gr->w);
        int iy = (int)(((py - (float)gr->y) * (float)host->tex_height) / (float)gr->h);
        out->mouse_x = ix;
        out->mouse_y = iy;
        out->mouse_clicked = click_this_frame ? 1 : 0;
        if (down && !host->suppress_mouse_until_up && !out->input.touch_down && host->has_touch) {
          /* the screen to touch is part of the original one, which a wider view has more of the game around */
          const dp_touch_rect *sr = &host->touch_layout.screen_rect;
          int sx = (int)(((px - (float)sr->x) * (float)host->touch_ui.game_w) / (float)sr->w);
          int sy = (int)(((py - (float)sr->y) * (float)host->touch_ui.game_h) / (float)sr->h);
          if (sx >= host->touch_x && sx < host->touch_x + host->touch_w &&
              sy >= host->touch_y && sy < host->touch_y + host->touch_h) {
            out->input.touch_x = sx - host->touch_x;
            out->input.touch_y = sy - host->touch_y;
            out->input.touch_down = 1;
          }
        }
      }
    } else {
      int mapped_ok = 0;
      int ix = 0, iy = 0;
      if (host->touch_present_mode && host->tex_width > 0 && host->tex_height > 0) {
        int win_w = 0, win_h = 0;
        get_real_size(host, &win_w, &win_h);
        SDL_FRect gd;
        game_rect_in_window(host, win_w, win_h, &gd);
        if (gd.w > 0.0f && gd.h > 0.0f) {
          float px = 0.0f, py = 0.0f;
          real_from_window(host, use_wx, use_wy, &px, &py);
          ix = (int)(((px - gd.x) * (float)host->tex_width) / gd.w);
          iy = (int)(((py - gd.y) * (float)host->tex_height) / gd.h);
          mapped_ok = 1;
        }
      } else {
        float gx = 0.0f, gy = 0.0f;
        if (SDL_RenderCoordinatesFromWindow(host->renderer, use_wx, use_wy, &gx, &gy)) {
          ix = (int)gx;
          iy = (int)gy;
          mapped_ok = 1;
        }
      }
      if (mapped_ok) {
        out->mouse_x = ix;
        out->mouse_y = iy;
        out->mouse_clicked = click_this_frame ? 1 : 0;
        if (down && !host->suppress_mouse_until_up && !out->input.touch_down && host->has_touch) {
          if (ix >= host->touch_x && ix < host->touch_x + host->touch_w &&
              iy >= host->touch_y && iy < host->touch_y + host->touch_h) {
            out->input.touch_x = ix - host->touch_x;
            out->input.touch_y = iy - host->touch_y;
            out->input.touch_down = 1;
          }
        }
      }
    }
    host->prev_mouse_down = down;
  }

  if (host->inj_mouse_clicked) {
    host->input_mode = DP_UI_INPUT_KEYS;
    host->pointer_away = 0;
    out->mouse_x = host->inj_mouse_x;
    out->mouse_y = host->inj_mouse_y;
    out->menu_mouse_x = host->inj_mouse_x;
    out->menu_mouse_y = host->inj_mouse_y;
    out->mouse_clicked = 1;
    host->inj_mouse_clicked = 0;
  }

  out->pointer_away = host->pointer_away;
  out->pad_style = host->pad_style;
  out->drag_hover = host->drag_hover;
  out->drop_ready = host->drop_ready;
  out->system_theme = host->system_theme;

  if (host->dialog_handoff) {
    SDL_LockMutex(host->dialog_handoff->mu);
    if (host->dialog_handoff->ready) {
      free_string_list(host->dialog_paths, &host->dialog_count);
      for (int i = 0; i < host->dialog_handoff->count; i++) {
        host->dialog_paths[i] = host->dialog_handoff->paths[i];
        host->dialog_handoff->paths[i] = NULL;
      }
      host->dialog_count = host->dialog_handoff->count;
      host->dialog_handoff->count = 0;
      host->dialog_handoff->ready = 0;
      snprintf(host->dialog_error, sizeof host->dialog_error, "%s", host->dialog_handoff->error);
      host->dialog_handoff->error[0] = '\0';
      out->dialog_done = 1;
      out->dialog_tag = host->dialog_handoff->tag;
      out->dialog_canceled = host->dialog_handoff->canceled;
      out->dialog_error = host->dialog_handoff->failed;
      host->dialog_handoff->failed = 0;
    }
    SDL_UnlockMutex(host->dialog_handoff->mu);
  }
}

static int set_hud_slot_internal(
  dp_host *host,
  int slot,
  const dp_frame *frame,
  int anchor,
  int margin_x,
  int margin_y,
  uint8_t alpha
) {
  if (!host || slot < 0 || slot >= DP_HUD_SLOT_COUNT) return 0;
  dp_hud_slot_state *hs = &host->hud[slot];
  if (!frame || !frame->pixels || frame->width <= 0 || frame->height <= 0) {
    hs->active = 0;
    hs->offset_x = 0;
    hs->offset_y = 0;
    hs->alpha = 255u;
    return 1;
  }
  if (anchor < DP_HUD_TOP_RIGHT || anchor > DP_HUD_TOP_CENTER) anchor = DP_HUD_TOP_RIGHT;
  hs->anchor = anchor;
  hs->margin_x = margin_x >= 0 ? margin_x : 8;
  hs->margin_y = margin_y >= 0 ? margin_y : 8;
  hs->offset_x = 0;
  hs->offset_y = 0;
  hs->alpha = alpha;
  hs->active = 1;
  if (!host->renderer) {
    hs->width = frame->width;
    hs->height = frame->height;
    return 1;
  }
  if (!hs->texture || hs->width != frame->width || hs->height != frame->height) {
    if (hs->texture) {
      SDL_DestroyTexture(hs->texture);
      hs->texture = NULL;
    }
    hs->texture = SDL_CreateTexture(
      host->renderer,
      SDL_PIXELFORMAT_RGBA32,
      SDL_TEXTUREACCESS_STREAMING,
      frame->width,
      frame->height
    );
    if (!hs->texture) {
      hs->active = 0;
      return 0;
    }
    SDL_SetTextureScaleMode(hs->texture, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureBlendMode(hs->texture, SDL_BLENDMODE_BLEND);
    hs->width = frame->width;
    hs->height = frame->height;
  }
  int stride = frame->stride_pixels > 0 ? frame->stride_pixels : frame->width;
  if (!SDL_UpdateTexture(hs->texture, NULL, frame->pixels, stride * (int)sizeof(uint32_t))) {
    hs->active = 0;
    return 0;
  }
  return 1;
}

void dp_host_set_hud_slot(
  dp_host *host,
  int slot,
  const dp_frame *frame,
  int anchor,
  int margin_x,
  int margin_y,
  uint8_t alpha
) {
  (void)set_hud_slot_internal(host, slot, frame, anchor, margin_x, margin_y, alpha);
}

void dp_host_set_hud_slot_anim(dp_host *host, int slot, int offset_x_px, int offset_y_px, uint8_t alpha) {
  if (!host || slot < 0 || slot >= DP_HUD_SLOT_COUNT) return;
  host->hud[slot].offset_x = offset_x_px;
  host->hud[slot].offset_y = offset_y_px;
  host->hud[slot].alpha = alpha;
}

void dp_host_clear_hud_slot(dp_host *host, int slot) {
  if (!host || slot < 0 || slot >= DP_HUD_SLOT_COUNT) return;
  host->hud[slot].active = 0;
  host->hud[slot].offset_x = 0;
  host->hud[slot].offset_y = 0;
  host->hud[slot].alpha = 255u;
}

int dp_host_set_overlay(dp_host *host, const dp_frame *overlay, int margin_x, int margin_y) {
  return set_hud_slot_internal(host, DP_HUD_SLOT_TOAST, overlay, DP_HUD_TOP_RIGHT, margin_x, margin_y, 255u);
}

void dp_host_set_overlay_anim(dp_host *host, int offset_y_px, uint8_t alpha) {
  if (!host) return;
  host->hud[DP_HUD_SLOT_TOAST].offset_y = offset_y_px;
  host->hud[DP_HUD_SLOT_TOAST].alpha = alpha;
}

void dp_host_set_display_filter(dp_host *host, dp_display_filter filter) {
  if (!host) return;
  if (filter != DP_FILTER_LCD && filter != DP_FILTER_CRT) filter = DP_FILTER_SHARP;
  if (host->display_filter == filter) return;
  host->display_filter = filter;
  if (filter == DP_FILTER_SHARP) {
    clear_filter_textures(host);
  }
}

dp_display_filter dp_host_get_display_filter(const dp_host *host) {
  return host ? host->display_filter : DP_FILTER_SHARP;
}

static uint64_t touch_sig_mix(uint64_t h, uint64_t v) {
  h ^= v;
  h *= 1099511628211ull;
  return h;
}

/* What the picture of the touch buttons is drawn from: a button pressed, or any of them somewhere else, draws it anew. */
static uint64_t compute_touch_sig(const dp_host *host) {
  uint64_t h = 14695981039346656037ull;
  const unsigned char *layout = (const unsigned char *)&host->touch_layout;
  for (size_t i = 0u; i < sizeof host->touch_layout; i++) h = touch_sig_mix(h, (uint64_t)layout[i]);
  h = touch_sig_mix(h, (uint64_t)host->touch_ui.opacity);
  h = touch_sig_mix(h, (uint64_t)host->touch_ui.held_pad_mask);
  h = touch_sig_mix(h, (uint64_t)host->touch_ui.menu_held);
  return h;
}

static SDL_ScaleMode game_scale_mode(int src_w, int src_h, float dst_w, float dst_h) {
  if (src_w > 0 && src_h > 0 && dst_w >= (float)src_w && dst_h >= (float)src_h) {
    float rx = dst_w / (float)src_w;
    float ry = dst_h / (float)src_h;
    float irx = SDL_floorf(rx + 0.5f);
    float iry = SDL_floorf(ry + 0.5f);
    if (SDL_fabsf(rx - irx) < 0.005f && SDL_fabsf(ry - iry) < 0.005f) {
      return SDL_SCALEMODE_NEAREST;
    }
  }
#if SDL_VERSION_ATLEAST(3, 4, 0)
  return SDL_SCALEMODE_PIXELART;
#else
  return SDL_SCALEMODE_LINEAR;
#endif
}

int dp_host_present(dp_host *host, const dp_frame *frame) {
  if (!host || !frame || frame->width <= 0 || frame->height <= 0) return 0;
  if (!frame->pixels) {
    if (!host->gpu_direct_active || !host->gpu_direct_tex ||
        frame->width != host->gpu_direct_w || frame->height != host->gpu_direct_h) {
      return 0;
    }
    host->tex_width = frame->width;
    host->tex_height = frame->height;
    (void)update_logical_presentation(host);
    host->has_presented = 1;
    return present_texture(host, 1);
  }
  host->gpu_direct_active = 0;
  host->canvas_tex = NULL;
  if (dp_canvas_on(frame->pixels)) {
    host->canvas_tex = dp_sdl_canvas_draw(&host->canvas, host->renderer);
    if (host->canvas_tex) {
      host->tex_width = frame->width;
      host->tex_height = frame->height;
      (void)update_logical_presentation(host);
      host->has_presented = 1;
      return present_texture(host, 1);
    }
    /* what one card can't draw it won't draw the next time either: the processor does, from here on */
    dp_canvas_settle(frame->pixels);
    dp_canvas_allow(0);
  }
  if (frame->width != host->tex_width || frame->height != host->tex_height || !host->texture ||
      frame->width > host->tex_cap_w || frame->height > host->tex_cap_h) {
    if (!apply_presentation(host, frame->width, frame->height)) return 0;
  }
  int stride = frame->stride_pixels > 0 ? frame->stride_pixels : frame->width;
  SDL_Rect upd = { 0, 0, frame->width, frame->height };
  if (!SDL_UpdateTexture(host->texture, &upd, frame->pixels, stride * (int)sizeof(uint32_t))) return 0;

  /* When reusing a larger high-water backing texture, duplicate the 1px right/bottom border
     so fractional PIXELART/LINEAR filtering never samples stale texels outside src_rect. */
  if (frame->height < host->tex_cap_h) {
    SDL_Rect bot = { 0, frame->height, frame->width, 1 };
    const uint32_t *last_row = frame->pixels + (size_t)(frame->height - 1) * (size_t)stride;
    (void)SDL_UpdateTexture(host->texture, &bot, last_row, stride * (int)sizeof(uint32_t));
  }
  if (frame->width < host->tex_cap_w) {
    int col_h = frame->height < host->tex_cap_h ? frame->height + 1 : frame->height;
    if (col_h > host->edge_col_cap) {
      uint32_t *nb = (uint32_t *)realloc(host->edge_col_buf, (size_t)col_h * sizeof(uint32_t));
      if (nb) {
        host->edge_col_buf = nb;
        host->edge_col_cap = col_h;
      }
    }
    if (host->edge_col_buf && host->edge_col_cap >= col_h) {
      for (int y = 0; y < frame->height; y++) {
        host->edge_col_buf[y] = frame->pixels[(size_t)y * (size_t)stride + (size_t)(frame->width - 1)];
      }
      if (col_h > frame->height) host->edge_col_buf[frame->height] = host->edge_col_buf[frame->height - 1];
      SDL_Rect right = { frame->width, 0, 1, col_h };
      (void)SDL_UpdateTexture(host->texture, &right, host->edge_col_buf, (int)sizeof(uint32_t));
    }
  }
  host->has_presented = 1;
  return present_texture(host, 1);
}

int dp_host_present_again(dp_host *host) {
  if (!host || (!host->texture && !(host->gpu_direct_active && host->gpu_direct_tex)) ||
      host->tex_width <= 0 || host->tex_height <= 0) {
    return 0;
  }
  return present_texture(host, 1);
}

int dp_host_set_cover(dp_host *host, const dp_frame *cover) {
  if (!host) return 0;
  if (!cover || !cover->pixels || cover->width <= 0 || cover->height <= 0) {
    host->cover_active = 0;
    return 1;
  }
  if (!host->renderer) return 0;
  if (!host->cover_texture || host->cover_width != cover->width || host->cover_height != cover->height) {
    if (host->cover_texture) {
      SDL_DestroyTexture(host->cover_texture);
      host->cover_texture = NULL;
    }
    host->cover_texture = SDL_CreateTexture(host->renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                            cover->width, cover->height);
    if (!host->cover_texture) {
      host->cover_active = 0;
      return 0;
    }
    SDL_SetTextureScaleMode(host->cover_texture, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureBlendMode(host->cover_texture, SDL_BLENDMODE_BLEND);
    host->cover_width = cover->width;
    host->cover_height = cover->height;
  }
  int stride = cover->stride_pixels > 0 ? cover->stride_pixels : cover->width;
  host->cover_active = SDL_UpdateTexture(host->cover_texture, NULL, cover->pixels, stride * (int)sizeof(uint32_t)) ? 1 : 0;
  return host->cover_active;
}

/* The cover over a window drawn as `area_w` by `area_h`: it's drawn at a menu's size, as the screen it leads to is. */
static void draw_cover(dp_host *host, int area_w, int area_h) {
  SDL_FRect dst;
  menu_picture_rect(host, host->cover_width, host->cover_height, area_w, area_h, &dst);
  SDL_SetTextureScaleMode(host->cover_texture, menu_scale_mode(dp_host_menu_scale(host)));
  SDL_RenderTexture(host->renderer, host->cover_texture, NULL, &dst);
}

/* Draws one active HUD slot anchored inside `(area_x, area_y, area_w, area_h)` in real window pixels. */
static void draw_hud_slot_in_area(
  dp_host *host,
  const dp_hud_slot_state *hs,
  float area_x,
  float area_y,
  float area_w,
  float area_h,
  float min_edge_px
) {
  if (!hs || !hs->active || !hs->texture || hs->width <= 0 || hs->height <= 0 || hs->alpha == 0u ||
      area_w <= 0.0f || area_h <= 0.0f) {
    return;
  }
  float k = dp_host_menu_scale(host);
  float max_w = area_w > 24.0f * k ? area_w - 16.0f * k : area_w;
  float draw_w = (float)hs->width * k;
  float draw_h = (float)hs->height * k;
  if (draw_w > max_w && max_w > 0.0f) {
    draw_h *= max_w / draw_w;
    draw_w = max_w;
  }
  float mx = (float)hs->margin_x * k;
  float my = (float)hs->margin_y * k;
  float ox = 0.0f;
  float oy = 0.0f;
  switch (hs->anchor) {
    case DP_HUD_TOP_LEFT:
      ox = area_x + mx + (float)hs->offset_x * k;
      oy = area_y + my + (float)hs->offset_y * k;
      break;
    case DP_HUD_TOP_CENTER:
      ox = area_x + (area_w - draw_w) * 0.5f + (float)hs->offset_x * k;
      oy = area_y + my + (float)hs->offset_y * k;
      break;
    case DP_HUD_BOTTOM_CENTER:
      ox = area_x + (area_w - draw_w) * 0.5f + (float)hs->offset_x * k;
      oy = area_y + area_h - draw_h - my + (float)hs->offset_y * k;
      break;
    case DP_HUD_TOP_RIGHT:
    default: {
      float edge = min_edge_px >= 0.0f ? min_edge_px : mx;
      ox = area_x + area_w - draw_w - mx + (float)hs->offset_x * k;
      if (ox < area_x + edge) ox = area_x + edge;
      oy = area_y + my + (float)hs->offset_y * k;
      break;
    }
  }
  SDL_FRect dst = { ox, oy, draw_w, draw_h };
  SDL_SetTextureScaleMode(hs->texture, menu_scale_mode(k));
  SDL_SetTextureAlphaMod(hs->texture, hs->alpha);
  SDL_RenderTexture(host->renderer, hs->texture, NULL, &dst);
}

static int has_any_active_hud_slot(const dp_host *host) {
  if (!host) return 0;
  for (int i = 0; i < DP_HUD_SLOT_COUNT; i++) {
    const dp_hud_slot_state *hs = &host->hud[i];
    if (hs->active && hs->texture && hs->width > 0 && hs->height > 0 && hs->alpha > 0u) return 1;
  }
  return 0;
}

/* Draws all active HUD slots in z-order (Perf, Status, Extra, then Toast on top) inside touch game area. */
static void draw_touch_notice(dp_host *host) {
  static const int ORDER[DP_HUD_SLOT_COUNT] = {
    DP_HUD_SLOT_PERF, DP_HUD_SLOT_STATUS, DP_HUD_SLOT_EXTRA, DP_HUD_SLOT_TOAST
  };
  const dp_touch_rect *gr = &host->touch_layout.game_rect;
  if (!host || !host->renderer || gr->w <= 0 || gr->h <= 0 || !has_any_active_hud_slot(host)) return;
  float k = dp_host_menu_scale(host);
  for (int i = 0; i < DP_HUD_SLOT_COUNT; i++) {
    draw_hud_slot_in_area(host, &host->hud[ORDER[i]], (float)gr->x, (float)gr->y, (float)gr->w, (float)gr->h, 4.0f * k);
  }
}

/* Draws all active HUD slots in crisp window/menu pixel coordinates with per-slot anchor, offset, and alpha. */
static void draw_window_overlay(dp_host *host, int restore_logical) {
  static const int ORDER[DP_HUD_SLOT_COUNT] = {
    DP_HUD_SLOT_PERF, DP_HUD_SLOT_STATUS, DP_HUD_SLOT_EXTRA, DP_HUD_SLOT_TOAST
  };
  if (!host || !host->renderer || !has_any_active_hud_slot(host)) return;
  int win_w = 0, win_h = 0;
  get_real_size(host, &win_w, &win_h);
  if (restore_logical) {
    (void)set_logical_presentation_cached(host, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
  }
  for (int i = 0; i < DP_HUD_SLOT_COUNT; i++) {
    draw_hud_slot_in_area(host, &host->hud[ORDER[i]], 0.0f, 0.0f, (float)win_w, (float)win_h, -1.0f);
  }
  if (restore_logical) {
    (void)update_logical_presentation(host);
  }
}

static void render_source_texture(dp_host *host, SDL_Texture *src_tex, const SDL_FRect *src_rect,
                                  const SDL_FRect *dst_rect, SDL_ScaleMode mode) {
  if (!host || !host->renderer || !src_tex) return;
  if (src_tex == host->texture) {
    set_tex_scale_mode_cached(host, mode);
  } else {
    SDL_SetTextureScaleMode(src_tex, mode); /* a game's own or the menu's list's, either of them new at any time */
  }
  if (host->gpu_direct_active && src_tex == host->gpu_direct_tex && host->gpu_direct_flip_v) {
    SDL_RenderTextureRotated(host->renderer, src_tex, src_rect, dst_rect, 0.0, NULL, SDL_FLIP_VERTICAL);
  } else {
    SDL_RenderTexture(host->renderer, src_tex, src_rect, dst_rect);
  }
}

static int ensure_filter_textures(dp_host *host, dp_display_filter mode, int src_w, int src_h, int dst_w, int dst_h) {
  if (host->filter_row_tex && host->filter_cache_mode == mode &&
      host->filter_cache_src_w == src_w && host->filter_cache_src_h == src_h &&
      host->filter_cache_dst_w == dst_w && host->filter_cache_dst_h == dst_h) {
    return 1;
  }
  clear_filter_textures(host);
  if (dst_w <= 0 || dst_h <= 0 || src_w <= 0 || src_h <= 0) return 0;

  uint32_t *row_px = (uint32_t *)calloc((size_t)dst_h, sizeof(uint32_t));
  if (!row_px) return 0;
  float sx = (float)dst_w / (float)src_w;
  float sy = (float)dst_h / (float)src_h;
  int want_col = 0;

  if (mode == DP_FILTER_LCD) {
    uint32_t row_alpha = sy >= 3.0f ? 56u : 44u;
    for (int y = 0; y < dst_h; y++) {
      int cur = (int)(((int64_t)y * (int64_t)src_h) / (int64_t)dst_h);
      int nxt = (int)(((int64_t)(y + 1) * (int64_t)src_h) / (int64_t)dst_h);
      if (nxt != cur) row_px[y] = row_alpha << 24;
    }
    want_col = 1;
  } else if (mode == DP_FILTER_CRT) {
    for (int y = 0; y < dst_h; y++) {
      float pos = ((float)y + 0.5f) * (float)src_h / (float)dst_h;
      float frac = pos - SDL_floorf(pos);
      uint32_t a = 0u;
      if (sy < 2.5f) {
        if (frac >= 0.5f) a = 68u;
      } else {
        if (frac >= 0.72f) {
          float t = (frac - 0.72f) / 0.28f;
          if (t > 1.0f) t = 1.0f;
          a = (uint32_t)(52.0f + t * 32.0f + 0.5f);
        } else if (frac >= 0.60f) {
          a = 24u;
        }
      }
      row_px[y] = a << 24;
    }
    want_col = (sx >= 3.0f);
  }

  host->filter_row_tex = SDL_CreateTexture(host->renderer, SDL_PIXELFORMAT_RGBA32,
                                           SDL_TEXTUREACCESS_STATIC, 1, dst_h);
  if (!host->filter_row_tex ||
      !SDL_UpdateTexture(host->filter_row_tex, NULL, row_px, (int)sizeof(uint32_t))) {
    free(row_px);
    clear_filter_textures(host);
    return 0;
  }
  free(row_px);
  SDL_SetTextureBlendMode(host->filter_row_tex, SDL_BLENDMODE_BLEND);
  SDL_SetTextureScaleMode(host->filter_row_tex, SDL_SCALEMODE_NEAREST);

  if (want_col) {
    uint32_t *col_px = (uint32_t *)calloc((size_t)dst_w, sizeof(uint32_t));
    if (!col_px) {
      clear_filter_textures(host);
      return 0;
    }
    if (mode == DP_FILTER_LCD) {
      uint32_t col_alpha = sx >= 3.0f ? 52u : 40u;
      for (int x = 0; x < dst_w; x++) {
        int cur = (int)(((int64_t)x * (int64_t)src_w) / (int64_t)dst_w);
        int nxt = (int)(((int64_t)(x + 1) * (int64_t)src_w) / (int64_t)dst_w);
        if (nxt != cur) {
          col_px[x] = col_alpha << 24;
        } else if (sx >= 3.0f) {
          int start_x = (int)(((int64_t)cur * (int64_t)dst_w + (int64_t)src_w - 1) / (int64_t)src_w);
          int sub = (x - start_x) % 3;
          if (sub < 0) sub += 3;
          col_px[x] = (sub == 0) ? 0x0C0000FFu : (sub == 1) ? 0x0C00FF00u : 0x0CFF0000u;
        }
      }
    } else {
      for (int x = 0; x < dst_w; x++) {
        if ((x % 3) == 2) col_px[x] = 0x0E000000u;
      }
    }
    host->filter_col_tex = SDL_CreateTexture(host->renderer, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, dst_w, 1);
    if (!host->filter_col_tex ||
        !SDL_UpdateTexture(host->filter_col_tex, NULL, col_px, dst_w * (int)sizeof(uint32_t))) {
      free(col_px);
      clear_filter_textures(host);
      return 0;
    }
    free(col_px);
    SDL_SetTextureBlendMode(host->filter_col_tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(host->filter_col_tex, SDL_SCALEMODE_NEAREST);
  }

  host->filter_cache_mode = mode;
  host->filter_cache_src_w = src_w;
  host->filter_cache_src_h = src_h;
  host->filter_cache_dst_w = dst_w;
  host->filter_cache_dst_h = dst_h;
  return 1;
}

/* Display-space LCD subpixel grid and CRT scanline + phosphor boost pass (>= 2x scale only). */
static void draw_display_filter(dp_host *host, SDL_Texture *src_tex, const SDL_FRect *tex_src, const SDL_FRect *game_dst) {
  if (!host || !host->renderer || host->native_ui || host->display_filter == DP_FILTER_SHARP || !game_dst) return;
  int dst_w = (int)SDL_floorf(game_dst->w + 0.5f);
  int dst_h = (int)SDL_floorf(game_dst->h + 0.5f);
  int src_w = host->tex_width;
  int src_h = host->tex_height;
  if (src_w <= 0 || src_h <= 0 || dst_w < src_w * 2 || dst_h < src_h * 2) return;

  if (host->display_filter == DP_FILTER_CRT && src_tex) {
    /* Gentle multiplicative phosphor contrast boost keeping pure blacks at 0. */
    SDL_BlendMode old_bm = SDL_BLENDMODE_NONE;
    uint8_t old_a = 255u;
    (void)SDL_GetTextureBlendMode(src_tex, &old_bm);
    (void)SDL_GetTextureAlphaMod(src_tex, &old_a);
    SDL_SetTextureBlendMode(src_tex, SDL_BLENDMODE_ADD);
    SDL_SetTextureAlphaMod(src_tex, 24u);
    if (host->gpu_direct_active && src_tex == host->gpu_direct_tex && host->gpu_direct_flip_v) {
      SDL_RenderTextureRotated(host->renderer, src_tex, tex_src, game_dst, 0.0, NULL, SDL_FLIP_VERTICAL);
    } else {
      SDL_RenderTexture(host->renderer, src_tex, tex_src, game_dst);
    }
    SDL_SetTextureAlphaMod(src_tex, old_a);
    SDL_SetTextureBlendMode(src_tex, old_bm);
  }

  if (!ensure_filter_textures(host, host->display_filter, src_w, src_h, dst_w, dst_h)) return;
  if (host->filter_row_tex) SDL_RenderTexture(host->renderer, host->filter_row_tex, NULL, game_dst);
  if (host->filter_col_tex) SDL_RenderTexture(host->renderer, host->filter_col_tex, NULL, game_dst);
}

static int present_texture(dp_host *host, int show) {
  if (host->in_present) return 1;
  SDL_Texture *src_tex = (host->gpu_direct_active && host->gpu_direct_tex) ? host->gpu_direct_tex
                         : host->canvas_tex ? host->canvas_tex : host->texture;
  if (!src_tex) return 0;
  host->in_present = 1;
  int covered = host->cover_active && host->cover_texture;
  SDL_FRect tex_src = { 0.0f, 0.0f, (float)host->tex_width, (float)host->tex_height };

  if (touch_overlay_active(host)) {
    refresh_touch_layout(host);
    const int win_w = host->touch_layout.win_w, win_h = host->touch_layout.win_h;
    (void)set_logical_presentation_cached(host, win_w, win_h, SDL_LOGICAL_PRESENTATION_STRETCH);
    host->touch_present_mode = 1;

    uint8_t cr = 0, cg = 0, cb = 0;
    dp_theme_rgba_to_rgb(host->clear_rgba, &cr, &cg, &cb);
    SDL_SetRenderDrawColor(host->renderer, cr, cg, cb, 255);
    SDL_RenderClear(host->renderer);

    const dp_touch_rect *gr = &host->touch_layout.game_rect, *sr = &host->touch_layout.screen_rect;
    SDL_FRect game_dst = { (float)gr->x, (float)gr->y, (float)gr->w, (float)gr->h };
    render_source_texture(host, src_tex, &tex_src, &game_dst,
                          game_scale_mode(host->tex_width, host->tex_height, game_dst.w, game_dst.h));
    draw_display_filter(host, src_tex, &tex_src, &game_dst);
    /* a wider view reaches under the buttons, and a notice in its corner lies over them, as on the site */
    const int wider = gr->w > sr->w || gr->h > sr->h;
    if (!wider) draw_touch_notice(host);

    /* the buttons are drawn in their own pixels, and the picture of them enlarged */
    const int area_w = host->touch_layout.area_w, area_h = host->touch_layout.area_h;
    uint64_t sig = compute_touch_sig(host);
    if (!host->touch_texture || host->touch_tex_w != area_w || host->touch_tex_h != area_h || host->touch_tex_sig != sig) {
      size_t npx = (size_t)area_w * (size_t)area_h;
      if (npx > host->touch_rgba_cap) {
        uint32_t *nbuf = (uint32_t *)realloc(host->touch_rgba_buf, npx * sizeof(uint32_t));
        if (nbuf) {
          host->touch_rgba_buf = nbuf;
          host->touch_rgba_cap = npx;
        }
      }
      if (!host->touch_texture || host->touch_tex_w != area_w || host->touch_tex_h != area_h) {
        if (host->touch_texture) {
          SDL_DestroyTexture(host->touch_texture);
          host->touch_texture = NULL;
        }
        host->touch_texture = SDL_CreateTexture(host->renderer, SDL_PIXELFORMAT_RGBA32,
                                                SDL_TEXTUREACCESS_STREAMING, area_w, area_h);
        if (host->touch_texture) {
          SDL_SetTextureBlendMode(host->touch_texture, SDL_BLENDMODE_BLEND);
          host->touch_tex_w = area_w;
          host->touch_tex_h = area_h;
        }
      }
      if (host->touch_texture && host->touch_rgba_buf && host->touch_rgba_cap >= npx) {
        /* clear, in the colour of the buttons' edges, so an enlarged edge blends into nothing darker */
        for (size_t i = 0u; i < npx; i++) host->touch_rgba_buf[i] = DP_TOUCH_COL_FRAME & 0x00FFFFFFu;
        dp_touch_ui_render_rgba(&host->touch_ui, &host->touch_layout, host->touch_rgba_buf, area_w, area_h);
        SDL_UpdateTexture(host->touch_texture, NULL, host->touch_rgba_buf, area_w * (int)sizeof(uint32_t));
        host->touch_tex_sig = sig;
      }
    }
    if (host->touch_texture) {
      const float k = host->touch_layout.scale;
      SDL_FRect at = { 0.0f, 0.0f, (float)area_w * k, (float)area_h * k };
      SDL_SetTextureScaleMode(host->touch_texture, menu_scale_mode(k));
      SDL_RenderTexture(host->renderer, host->touch_texture, NULL, &at);
    }
    if (wider) draw_touch_notice(host);
    if (covered) draw_cover(host, win_w, win_h);

    if (show) SDL_RenderPresent(host->renderer);
    host->in_present = 0;
    return 1;
  }

  if (covered && !host->native_ui) {
    /* the cover lies over the bars beside the game too, so the whole window is drawn in its own measures, as it
       is under the touch controls, and the game put where the usual presentation would have it */
    int win_w = 0, win_h = 0;
    get_real_size(host, &win_w, &win_h);
    (void)set_logical_presentation_cached(host, win_w, win_h, SDL_LOGICAL_PRESENTATION_STRETCH);
    host->touch_present_mode = 1;
    uint8_t cr = 0, cg = 0, cb = 0;
    dp_theme_rgba_to_rgb(host->clear_rgba, &cr, &cg, &cb);
    SDL_SetRenderDrawColor(host->renderer, cr, cg, cb, 255);
    SDL_RenderClear(host->renderer);
    SDL_FRect game_dst;
    game_rect_in_window(host, win_w, win_h, &game_dst);
    render_source_texture(host, src_tex, &tex_src, &game_dst,
                          game_scale_mode(host->tex_width, host->tex_height, game_dst.w, game_dst.h));
    draw_display_filter(host, src_tex, &tex_src, &game_dst);
    draw_cover(host, win_w, win_h);
    if (show) SDL_RenderPresent(host->renderer);
    host->in_present = 0;
    return 1;
  }

  if (!host->native_ui && !covered && host->display_scale != DP_DISPLAY_SCALE_LEGACY) {
    int win_w = 0, win_h = 0;
    get_real_size(host, &win_w, &win_h);
    (void)set_logical_presentation_cached(host, win_w, win_h, SDL_LOGICAL_PRESENTATION_STRETCH);
    host->touch_present_mode = 1;

    uint8_t cr = 0, cg = 0, cb = 0;
    dp_theme_rgba_to_rgb(host->clear_rgba, &cr, &cg, &cb);
    SDL_SetRenderDrawColor(host->renderer, cr, cg, cb, 255);
    SDL_RenderClear(host->renderer);

    SDL_FRect game_dst;
    game_rect_in_window(host, win_w, win_h, &game_dst);
    render_source_texture(host, src_tex, &tex_src, &game_dst,
                          game_scale_mode(host->tex_width, host->tex_height, game_dst.w, game_dst.h));
    draw_display_filter(host, src_tex, &tex_src, &game_dst);

    draw_window_overlay(host, 0);
    draw_desktop_settings_button(host);
    if (show) SDL_RenderPresent(host->renderer);
    host->in_present = 0;
    return 1;
  }

  if (host->touch_present_mode) {
    (void)update_logical_presentation(host);
    host->touch_present_mode = 0;
  }

  uint8_t cr = 0, cg = 0, cb = 0;
  dp_theme_rgba_to_rgb(host->clear_rgba, &cr, &cg, &cb);
  SDL_SetRenderDrawColor(host->renderer, cr, cg, cb, 255);
  SDL_RenderClear(host->renderer);
  if (host->native_ui) {
    int win_w = 0, win_h = 0;
    get_real_size(host, &win_w, &win_h);
    SDL_FRect menu_dst;
    menu_picture_rect(host, host->tex_width, host->tex_height, win_w, win_h, &menu_dst);
    render_source_texture(host, src_tex, &tex_src, &menu_dst, menu_scale_mode(dp_host_menu_scale(host)));
    draw_window_overlay(host, 0);
    if (covered) draw_cover(host, win_w, win_h);
    if (show) SDL_RenderPresent(host->renderer);
    host->in_present = 0;
    return 1;
  }
  {
    int win_w = 0, win_h = 0;
    get_real_size(host, &win_w, &win_h);
    SDL_FRect gd;
    game_rect_in_window(host, win_w, win_h, &gd);
    SDL_ScaleMode sm = host->integer_scale
      ? SDL_SCALEMODE_NEAREST
      : game_scale_mode(host->tex_width, host->tex_height, gd.w, gd.h);
    render_source_texture(host, src_tex, &tex_src, NULL, sm);
    if (host->display_filter != DP_FILTER_SHARP) {
      SDL_FRect lrect;
      if (SDL_GetRenderLogicalPresentationRect(host->renderer, &lrect) && lrect.w > 0.0f && lrect.h > 0.0f) {
        gd = lrect;
      }
      (void)set_logical_presentation_cached(host, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
      draw_display_filter(host, src_tex, &tex_src, &gd);
      (void)update_logical_presentation(host);
    }
  }
  draw_window_overlay(host, 1);
  draw_desktop_settings_button(host);
  if (show) SDL_RenderPresent(host->renderer);
  host->in_present = 0;
  return 1;
}

int dp_host_menu_pixels(dp_host *host, uint32_t *out, int w, int h) {
  if (!host || !out || !host->canvas_tex || w != host->tex_width || h != host->tex_height) return 0;
  if (!SDL_SetRenderTarget(host->renderer, host->canvas_tex)) return 0;
  SDL_Surface *read = SDL_RenderReadPixels(host->renderer, NULL);
  (void)SDL_SetRenderTarget(host->renderer, NULL);
  SDL_Surface *rgba = read ? SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGBA32) : NULL;
  if (read) SDL_DestroySurface(read);
  int ok = rgba && rgba->w == w && rgba->h == h;
  for (int y = 0; ok && y < h; y++) {
    memcpy(out + (size_t)y * (size_t)w, (const uint8_t *)rgba->pixels + (size_t)y * (size_t)rgba->pitch,
           (size_t)w * sizeof(uint32_t));
  }
  if (rgba) SDL_DestroySurface(rgba);
  return ok;
}

int dp_host_snapshot(dp_host *host, uint32_t **out_pixels, int *out_w, int *out_h) {
  if (!host || !out_pixels || !out_w || !out_h || !host->renderer ||
      (!host->texture && !(host->gpu_direct_active && host->gpu_direct_tex))) {
    return 0;
  }
  *out_pixels = NULL;
  if (!present_texture(host, 0)) return 0;
  SDL_Surface *read = SDL_RenderReadPixels(host->renderer, NULL);
  SDL_Surface *rgba = read ? SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGBA32) : NULL;
  if (read) SDL_DestroySurface(read);
  int ok = 0;
  if (rgba && rgba->w > 0 && rgba->h > 0) {
    uint32_t *px = (uint32_t *)malloc((size_t)rgba->w * (size_t)rgba->h * sizeof(uint32_t));
    if (px) {
      for (int y = 0; y < rgba->h; y++) {
        memcpy(px + (size_t)y * (size_t)rgba->w, (const uint8_t *)rgba->pixels + (size_t)y * (size_t)rgba->pitch,
               (size_t)rgba->w * sizeof(uint32_t));
      }
      *out_pixels = px;
      *out_w = rgba->w;
      *out_h = rgba->h;
      ok = 1;
    }
  }
  if (rgba) SDL_DestroySurface(rgba);
  SDL_RenderPresent(host->renderer);
  return ok;
}

static void *sdl_gl_get_proc(const char *name) {
  SDL_FunctionPointer fn = SDL_GL_GetProcAddress(name);
  void *out = NULL;
  memcpy(&out, &fn, sizeof out);
  return out;
}

static int ensure_gpu_readback_buf(dp_host *host, int w, int h, char *err, size_t err_size) {
  size_t need = (size_t)w * (size_t)h;
  if (need <= host->gpu_readback_cap && host->gpu_readback_buf) return 1;
  uint32_t *nb = (uint32_t *)realloc(host->gpu_readback_buf, need * sizeof(uint32_t));
  if (!nb) {
    set_err(err, err_size, "out of memory for 3D readback buffer", NULL);
    return 0;
  }
  host->gpu_readback_buf = nb;
  host->gpu_readback_cap = need;
  return 1;
}

static int ensure_gpu_backend(dp_host *host, char *err, size_t err_size) {
  if (host->gpu) return 1;
  if (host->gpu_mode == DP_GPU_MODE_SOFTWARE) {
    host->gpu = dp_gpu_software_create(err, err_size);
  } else if (host->gpu_mode == DP_GPU_MODE_SDL3) {
#if SDL_VERSION_ATLEAST(3, 4, 0)
    SDL_GPUDevice *shared_dev = host->renderer ? SDL_GetGPURendererDevice(host->renderer) : NULL;
    if (shared_dev) {
      host->gpu = dp_gpu_sdl3_create_with_device(shared_dev, err, err_size);
    }
#endif
    if (!host->gpu) {
      host->gpu = dp_gpu_sdl3_create(host->window, err, err_size);
    }
  } else if (host->gpu_mode == DP_GPU_MODE_GLES2) {
    if (!SDL_GL_GetCurrentContext()) {
      set_err(err, err_size, "no OpenGL ES 2 context is active", NULL);
      return 0;
    }
    dp_gles2_procs procs;
    if (!dp_gles2_load_procs(&procs, sdl_gl_get_proc)) {
      set_err(err, err_size, "incomplete OpenGL ES 2 entrypoints", NULL);
      return 0;
    }
    host->gpu = dp_gpu_gles2_create(&procs, err, err_size);
  } else {
    char gpu_err[256];
    gpu_err[0] = '\0';
#if SDL_VERSION_ATLEAST(3, 4, 0)
    SDL_GPUDevice *shared_dev = host->renderer ? SDL_GetGPURendererDevice(host->renderer) : NULL;
    if (shared_dev) {
      host->gpu = dp_gpu_sdl3_create_with_device(shared_dev, gpu_err, sizeof gpu_err);
    }
#endif
    if (!host->gpu) {
      host->gpu = dp_gpu_sdl3_create(host->window, gpu_err, sizeof gpu_err);
    }
    if (!host->gpu) {
      host->gpu = dp_gpu_software_create(err, err_size);
    }
  }
  return host->gpu != NULL;
}

int dp_host_render_3d(
  dp_host *host,
  const dp_gpu_frame *frame,
  uint32_t *out_rgba,
  int width,
  int height,
  char *err,
  size_t err_size
) {
  if (!host || !frame || !out_rgba || width <= 0 || height <= 0) {
    set_err(err, err_size, "invalid 3D render arguments", NULL);
    return 0;
  }
  if (!ensure_gpu_backend(host, err, err_size)) return 0;
  if (host->gpu_direct_tex && (width != host->gpu_direct_w || height != host->gpu_direct_h)) {
    clear_gpu_direct_tex(host);
  }
  host->gpu_direct_active = 0;
  int ok = host->gpu->render(host->gpu, frame, out_rgba, width, height, err, err_size);
  if (ok) {
    host->gpu_last_w = width;
    host->gpu_last_h = height;
    host->gpu_last_has_cpu = 0;
  }
  return ok;
}

int dp_host_render_3d_ex(
  dp_host *host,
  const dp_gpu_frame *frame,
  int need_readback,
  dp_frame *out_frame,
  char *err,
  size_t err_size
) {
  if (!host || !frame || !out_frame || frame->width <= 0 || frame->height <= 0) {
    set_err(err, err_size, "invalid 3D render arguments", NULL);
    return 0;
  }
  memset(out_frame, 0, sizeof *out_frame);
  if (!ensure_gpu_backend(host, err, err_size)) return 0;
  int w = frame->width;
  int h = frame->height;
  if (host->gpu_direct_tex && (w != host->gpu_direct_w || h != host->gpu_direct_h)) {
    clear_gpu_direct_tex(host);
  }

  if (host->gpu->kind == DP_GPU_MODE_SDL3) {
#if SDL_VERSION_ATLEAST(3, 4, 0)
    SDL_GPUDevice *shared_dev = host->renderer ? SDL_GetGPURendererDevice(host->renderer) : NULL;
    if (!need_readback && shared_dev) {
      if (!dp_gpu_sdl3_render_ex(host->gpu, frame, 0, NULL, w, h, err, err_size)) return 0;
      int cw = 0, ch = 0;
      void *gt = dp_gpu_sdl3_color_texture(host->gpu, &cw, &ch);
      if (gt && cw == w && ch == h) {
        if (!host->gpu_direct_tex || host->gpu_direct_handle != gt ||
            host->gpu_direct_w != cw || host->gpu_direct_h != ch) {
          clear_gpu_direct_tex(host);
          SDL_PropertiesID tp = SDL_CreateProperties();
          if (tp) {
            SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, (Sint64)SDL_PIXELFORMAT_RGBA32);
            SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, (Sint64)SDL_TEXTUREACCESS_STATIC);
            SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, (Sint64)cw);
            SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, (Sint64)ch);
            SDL_SetPointerProperty(tp, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, gt);
            host->gpu_direct_tex = SDL_CreateTextureWithProperties(host->renderer, tp);
            SDL_DestroyProperties(tp);
          }
          if (host->gpu_direct_tex) {
            host->gpu_direct_handle = gt;
            host->gpu_direct_w = cw;
            host->gpu_direct_h = ch;
            host->gpu_direct_flip_v = 0;
          }
        }
        if (host->gpu_direct_tex) {
          host->gpu_direct_active = 1;
          host->gpu_last_w = cw;
          host->gpu_last_h = ch;
          host->gpu_last_has_cpu = 0;
          out_frame->pixels = NULL;
          out_frame->width = cw;
          out_frame->height = ch;
          out_frame->stride_pixels = cw;
          return 1;
        }
      }
      /* If texture wrap failed unexpectedly, read back once cleanly rather than dropping the frame. */
      if (!ensure_gpu_readback_buf(host, w, h, err, err_size)) return 0;
      if (!dp_gpu_sdl3_readback(host->gpu, host->gpu_readback_buf, w, h, err, err_size)) return 0;
      host->gpu_direct_active = 0;
      host->gpu_last_w = w;
      host->gpu_last_h = h;
      host->gpu_last_has_cpu = 1;
      out_frame->pixels = host->gpu_readback_buf;
      out_frame->width = w;
      out_frame->height = h;
      out_frame->stride_pixels = w;
      return 1;
    }
#endif
    if (!ensure_gpu_readback_buf(host, w, h, err, err_size)) return 0;
    if (!dp_gpu_sdl3_render_ex(host->gpu, frame, need_readback ? 1 : 0, host->gpu_readback_buf, w, h, err, err_size)) {
      return 0;
    }
    host->gpu_direct_active = 0;
    host->gpu_last_w = w;
    host->gpu_last_h = h;
    host->gpu_last_has_cpu = 1;
    out_frame->pixels = host->gpu_readback_buf;
    out_frame->width = w;
    out_frame->height = h;
    out_frame->stride_pixels = w;
    return 1;
  }

  if (host->gpu->kind == DP_GPU_MODE_GLES2) {
    const char *rname = host->renderer ? SDL_GetRendererName(host->renderer) : NULL;
    if (!need_readback && rname && strcmp(rname, "opengles2") == 0) {
      if (!dp_gpu_gles2_render_ex(host->gpu, frame, 0, NULL, w, h, err, err_size)) return 0;
      int cw = 0, ch = 0;
      dp_gl_uint tex_id = dp_gpu_gles2_color_texture(host->gpu, &cw, &ch);
      if (tex_id != 0u && cw == w && ch == h) {
        void *handle = (void *)(uintptr_t)tex_id;
        if (!host->gpu_direct_tex || host->gpu_direct_handle != handle ||
            host->gpu_direct_w != cw || host->gpu_direct_h != ch) {
          clear_gpu_direct_tex(host);
          SDL_PropertiesID tp = SDL_CreateProperties();
          if (tp) {
            SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, (Sint64)SDL_PIXELFORMAT_RGBA32);
            SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, (Sint64)SDL_TEXTUREACCESS_STATIC);
            SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, (Sint64)cw);
            SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, (Sint64)ch);
            SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_OPENGLES2_TEXTURE_NUMBER, (Sint64)tex_id);
            host->gpu_direct_tex = SDL_CreateTextureWithProperties(host->renderer, tp);
            SDL_DestroyProperties(tp);
          }
          if (host->gpu_direct_tex) {
            host->gpu_direct_handle = handle;
            host->gpu_direct_w = cw;
            host->gpu_direct_h = ch;
            host->gpu_direct_flip_v = 1;
          }
        }
        if (host->gpu_direct_tex) {
          host->gpu_direct_active = 1;
          host->gpu_last_w = cw;
          host->gpu_last_h = ch;
          host->gpu_last_has_cpu = 0;
          out_frame->pixels = NULL;
          out_frame->width = cw;
          out_frame->height = ch;
          out_frame->stride_pixels = cw;
          return 1;
        }
      }
      if (!ensure_gpu_readback_buf(host, w, h, err, err_size)) return 0;
      if (!dp_gpu_gles2_readback(host->gpu, host->gpu_readback_buf, w, h, err, err_size)) return 0;
      host->gpu_direct_active = 0;
      host->gpu_last_w = w;
      host->gpu_last_h = h;
      host->gpu_last_has_cpu = 1;
      out_frame->pixels = host->gpu_readback_buf;
      out_frame->width = w;
      out_frame->height = h;
      out_frame->stride_pixels = w;
      return 1;
    }
    if (!ensure_gpu_readback_buf(host, w, h, err, err_size)) return 0;
    if (!dp_gpu_gles2_render_ex(host->gpu, frame, 1, host->gpu_readback_buf, w, h, err, err_size)) return 0;
    host->gpu_direct_active = 0;
    host->gpu_last_w = w;
    host->gpu_last_h = h;
    host->gpu_last_has_cpu = 1;
    out_frame->pixels = host->gpu_readback_buf;
    out_frame->width = w;
    out_frame->height = h;
    out_frame->stride_pixels = w;
    return 1;
  }

  if (!ensure_gpu_readback_buf(host, w, h, err, err_size)) return 0;
  if (!host->gpu->render(host->gpu, frame, host->gpu_readback_buf, w, h, err, err_size)) return 0;
  host->gpu_direct_active = 0;
  host->gpu_last_w = w;
  host->gpu_last_h = h;
  host->gpu_last_has_cpu = 1;
  out_frame->pixels = host->gpu_readback_buf;
  out_frame->width = w;
  out_frame->height = h;
  out_frame->stride_pixels = w;
  return 1;
}

int dp_host_readback_3d(dp_host *host, dp_frame *out_frame, char *err, size_t err_size) {
  if (!host || !out_frame || !host->gpu || host->gpu_last_w <= 0 || host->gpu_last_h <= 0) {
    set_err(err, err_size, "no 3D frame available for readback", NULL);
    return 0;
  }
  memset(out_frame, 0, sizeof *out_frame);
  int w = host->gpu_last_w;
  int h = host->gpu_last_h;
  if (host->gpu_last_has_cpu && host->gpu_readback_buf) {
    out_frame->pixels = host->gpu_readback_buf;
    out_frame->width = w;
    out_frame->height = h;
    out_frame->stride_pixels = w;
    return 1;
  }
  if (!ensure_gpu_readback_buf(host, w, h, err, err_size)) return 0;
  int ok = 0;
  if (host->gpu->kind == DP_GPU_MODE_SDL3) {
    ok = dp_gpu_sdl3_readback(host->gpu, host->gpu_readback_buf, w, h, err, err_size);
  } else if (host->gpu->kind == DP_GPU_MODE_GLES2) {
    ok = dp_gpu_gles2_readback(host->gpu, host->gpu_readback_buf, w, h, err, err_size);
  } else {
    set_err(err, err_size, "software 3D frame not cached in host buffer", NULL);
    return 0;
  }
  if (!ok) return 0;
  host->gpu_last_has_cpu = 1;
  out_frame->pixels = host->gpu_readback_buf;
  out_frame->width = w;
  out_frame->height = h;
  out_frame->stride_pixels = w;
  return 1;
}

int dp_host_gpu_direct_active(const dp_host *host) {
  return (host && host->gpu_direct_active && host->gpu_direct_tex) ? 1 : 0;
}

const char *dp_host_gpu_backend_name(const dp_host *host) {
  if (!host || !host->gpu || !host->gpu->name) return "none";
  return host->gpu->name;
}

dp_system_theme dp_host_system_theme(const dp_host *host) {
  return host ? host->system_theme : DP_SYSTEM_THEME_UNKNOWN;
}

int dp_host_gamepad_connected(const dp_host *host) {
  return (host && (host->gamepad != NULL || host->inj_pad_connected)) ? 1 : 0;
}

int dp_host_gamepad_count(const dp_host *host) {
  if (!host) return 0;
  if (host->gamepad_count > 0) return host->gamepad_count;
  return host->inj_pad_connected ? 1 : 0;
}

int dp_host_gamepad_port_connected(const dp_host *host, int port) {
  if (!host || port < 0 || port >= DP_MAX_GAMEPAD_PORTS) return 0;
  if (gamepad_for_port(host, port) != NULL) return 1;
  return (port == 0 && host->gamepad_count == 0 && host->inj_pad_connected) ? 1 : 0;
}

int dp_host_gamepad_port_style(const dp_host *host, int port) {
  SDL_Gamepad *pad = gamepad_for_port(host, port);
  return pad ? pad_style_from_sdl(pad) : 0;
}

int dp_host_gamepad_name(const dp_host *host, int port, char *out, size_t out_sz) {
  if (out && out_sz > 0u) out[0] = '\0';
  if (!host || port < 0 || port >= DP_MAX_GAMEPAD_PORTS) return 0;
  SDL_Gamepad *pad = gamepad_for_port(host, port);
  if (pad) {
    const char *name = SDL_GetGamepadName(pad);
    if (out && out_sz > 0u) snprintf(out, out_sz, "%s", (name && name[0]) ? name : "Controller");
    return 1;
  }
  if (port == 0 && host->gamepad_count == 0 && host->inj_pad_connected) {
    if (out && out_sz > 0u) snprintf(out, out_sz, "Controller");
    return 1;
  }
  return 0;
}

void dp_host_set_player_count(dp_host *host, int count) {
  if (!host) return;
  if (count < 1) count = 1;
  if (count > DP_MAX_GAMEPAD_PORTS) count = DP_MAX_GAMEPAD_PORTS;
  if (host->player_count == count) return;
  host->player_count = count;
  if (count > 1) give_player_one_a_gamepad(host);
  sync_active_gamepad_to_players(host);
}

int dp_host_poll_port(dp_host *host, int port, const dp_console_controls *controls, dp_input *out_input) {
  if (out_input) memset(out_input, 0, sizeof *out_input);
  if (!host || !out_input || port < 0 || port >= DP_MAX_GAMEPAD_PORTS) return 0;
  SDL_Gamepad *pad = gamepad_for_port(host, port);
  uint32_t pad_mask = 0u;
  uint8_t lstick_dir = 0u;
  if (pad) {
    int16_t lx = (int16_t)SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
    int16_t ly = (int16_t)SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
    int16_t rx = (int16_t)SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX);
    int16_t ry = (int16_t)SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY);
    int16_t lt = (int16_t)SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    int16_t rt = (int16_t)SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    apply_radial_deadzone_i16(lx, ly, host->stick_deadzone_pct, &out_input->left_x, &out_input->left_y);
    apply_radial_deadzone_i16(rx, ry, host->stick_deadzone_pct, &out_input->right_x, &out_input->right_y);
    out_input->trigger_l = lt > 0 ? (uint8_t)(lt >> 7) : 0u;
    out_input->trigger_r = rt > 0 ? (uint8_t)(rt >> 7) : 0u;
    pad_mask = sample_sdl_pad_mask_state(
      pad, lx, ly, rx, ry, lt, rt, host->stick_deadzone_pct,
      &host->port_lstick_dir[port], &host->port_rstick_dir[port],
      &host->port_lt_active[port], &host->port_rt_active[port]
    );
    lstick_dir = host->port_lstick_dir[port];
  } else if (port == 0 && host->gamepad_count == 0 && host->inj_pad_connected) {
    pad_mask = host->inj_pad_mask;
  }
  const int connected = dp_host_gamepad_port_connected(host, port);
  int numkeys = 0;
  const bool *keys = SDL_GetKeyboardState(&numkeys);

  const dp_console_controls *cc = controls ? controls : host->controls_ref;
  if (!cc) return connected;
  int has_stick_btns = 0;
  uint32_t n = cc->button_count > MAX_MAPPED_BUTTONS ? MAX_MAPPED_BUTTONS : cc->button_count;
  for (uint32_t i = 0u; i < n; i++) {
    if (strncmp(cc->buttons[i].name, "STICK_", 6) == 0) {
      has_stick_btns = 1;
      break;
    }
  }
  uint32_t mask = 0u;
  for (uint32_t i = 0u; i < n; i++) {
    const dp_button_binding *b = &cc->buttons[i];
    uint32_t bit = dp_controls_button_bit(cc->console_id, b->name, i);
    int down = 0;
    if (b->pad > DP_PAD_NONE && b->pad < DP_PAD_COUNT && (pad_mask & (1u << (uint32_t)b->pad))) down = 1;
    if (!down && b->key > DP_KEY_NONE && b->key < DP_KEY_COUNT) {
      const SDL_Scancode key = sdl_scancode_from_dp(b->key);
      if (keys && key != SDL_SCANCODE_UNKNOWN && key != host->spent_key && (int)key < numkeys && keys[key]) down = 1;
      if (host->inj_keys[b->key]) down = 1;
    }
    if (!down && pad && !has_stick_btns) {
      if (strcmp(b->name, "LEFT") == 0 && (lstick_dir & 0x01u)) down = 1;
      else if (strcmp(b->name, "RIGHT") == 0 && (lstick_dir & 0x02u)) down = 1;
      else if (strcmp(b->name, "UP") == 0 && (lstick_dir & 0x04u)) down = 1;
      else if (strcmp(b->name, "DOWN") == 0 && (lstick_dir & 0x08u)) down = 1;
    }
    if (down && bit < 32u) mask |= (1u << bit);
  }
  out_input->buttons = mask;
  return connected;
}

int dp_host_hotplug_event(dp_host *host, dp_host_hotplug *out) {
  if (!host || !out || host->hotplug_count <= 0) return 0;
  *out = host->hotplug_queue[host->hotplug_head];
  host->hotplug_head = (host->hotplug_head + 1) % DP_HOTPLUG_QUEUE_CAP;
  host->hotplug_count--;
  return 1;
}

int dp_host_pad_style(const dp_host *host) {
  return host ? host->pad_style : 0;
}

dp_ui_input_mode dp_host_input_mode(const dp_host *host) {
  return host ? host->input_mode : DP_UI_INPUT_KEYS;
}

void dp_host_set_input_mode(dp_host *host, dp_ui_input_mode mode) {
  if (!host) return;
  host->input_mode = mode;
  /* told from the start that it's a touch screen: a game has its buttons before the first touch */
  if (mode == DP_UI_INPUT_TOUCH) host->touch_seen = 1;
  if (mode == DP_UI_INPUT_PAD) host->pointer_away = 1;
  pace_pointer(host);
}

void dp_host_set_display_scale(dp_host *host, int display_scale) {
  if (!host) return;
  host->display_scale = display_scale;
  if (display_scale != DP_DISPLAY_SCALE_LEGACY) {
    host->integer_scale = (display_scale != DP_DISPLAY_SCALE_FIT) ? 1 : 0;
  } else {
    (void)update_logical_presentation(host);
  }
}

int dp_host_display_scale(const dp_host *host) {
  return host ? host->display_scale : DP_DISPLAY_SCALE_LEGACY;
}

void dp_host_set_clear_color(dp_host *host, uint32_t rgba) {
  if (!host) return;
  host->clear_rgba = rgba ? rgba : 0xFF000000u;
}

int dp_host_push_audio(dp_host *host, const float *left, const float *right, int count) {
  if (!host || !host->audio_ready || count < 0) return 0;
  if (count == 0) return 1;
  if (!left || !right) return 0;
  /* Non-blocking SPSC push counts overflow in telemetry rather than failing unthrottled runs. */
  (void)dp_audio_push(&host->audio_ring, left, right, count);
  return 1;
}

int dp_host_play_ui_sound(dp_host *host, const float *l, const float *r, int frames, int bypass_mute) {
  if (!host || !l || !r || frames <= 0) return 0;
  if (!host->audio_ready || !host->ui_voices) return 0;
  for (int i = 0; i < DP_UI_SFX_VOICES; i++) {
    dp_ui_sfx_voice *v = &host->ui_voices[i];
    if (atomic_load_explicit(&v->state, memory_order_acquire) != 0) continue;
    int n = frames > v->cap_frames ? v->cap_frames : frames;
    for (int k = 0; k < n; k++) {
      v->pcm[k * 2] = l[k];
      v->pcm[k * 2 + 1] = r[k];
    }
    v->frames = n;
    v->pos = 0;
    v->bypass_mute = bypass_mute ? 1 : 0;
    atomic_store_explicit(&v->state, 1, memory_order_release);
    return 1;
  }
  return 0;
}

double dp_host_output_rate(const dp_host *host) {
  if (!host || !(host->output_rate > 0.0)) return 48000.0;
  return host->output_rate;
}

void dp_host_set_volume(dp_host *host, float volume) {
  if (!host || !host->audio_ready) return;
  dp_audio_set_volume(&host->audio_ring, volume);
}

void dp_host_set_muted(dp_host *host, int muted) {
  if (!host || !host->audio_ready) return;
  dp_audio_set_muted(&host->audio_ring, muted);
}

void dp_host_audio_stats(const dp_host *host, dp_audio_stats *out) {
  if (!out) return;
  if (!host || !host->audio_ready) {
    memset(out, 0, sizeof(*out));
    return;
  }
  dp_audio_get_stats(&host->audio_ring, out);
}

int dp_host_dropped_count(const dp_host *host) {
  return host ? host->drop_count : 0;
}

const char *dp_host_dropped_path(const dp_host *host, int index) {
  if (!host || index < 0 || index >= host->drop_count) return NULL;
  return host->drop_paths[index];
}

void dp_host_clear_drops(dp_host *host) {
  if (!host) return;
  free_string_list(host->drop_paths, &host->drop_count);
  host->drop_ready = 0;
}

static void build_filter_pattern(const char *extensions, char *out, size_t out_sz) {
  if (!out || !out_sz) return;
  out[0] = '\0';
  if (!extensions || !extensions[0]) return;
  size_t pos = 0;
  const char *p = extensions;
  while (*p) {
    while (*p == ',' || *p == ';' || *p == ' ' || *p == '.') p++;
    if (!*p) break;
    const char *start = p;
    while (*p && *p != ',' && *p != ';' && *p != ' ') p++;
    size_t len = (size_t)(p - start);
    if (len > 0 && pos + len + 2u < out_sz) {
      if (pos > 0) out[pos++] = ';';
      memcpy(out + pos, start, len);
      pos += len;
      out[pos] = '\0';
    }
  }
}

int dp_host_open_file_dialog(dp_host *host, const char *title, const char *extensions, int allow_many, int tag) {
  if (!host || host->headless || !host->dialog_handoff) return 0;

  dp_dialog_handoff *dh = host->dialog_handoff;
  SDL_LockMutex(dh->mu);
  if (dh->pending) {
    SDL_UnlockMutex(dh->mu);
    return 0;
  }
  dh->pending = 1;
  dh->ready = 0;
  dh->canceled = 0;
  dh->failed = 0;
  dh->error[0] = '\0';
  dh->tag = tag;
  host->dialog_error[0] = '\0';
  snprintf(dh->filter_name, sizeof dh->filter_name, "%s",
           (title && title[0]) ? title : "Supported game copies");
  build_filter_pattern(extensions, dh->pattern, sizeof dh->pattern);
  int nfilters = 0;
  if (dh->pattern[0]) {
    dh->filters[0].name = dh->filter_name;
    dh->filters[0].pattern = dh->pattern;
    dh->filters[1].name = "All files";
    dh->filters[1].pattern = "*";
    nfilters = 2;
  }
  SDL_UnlockMutex(dh->mu);

  SDL_ShowOpenFileDialog(
    sdl3_dialog_callback,
    dh,
    host->window,
    nfilters ? dh->filters : NULL,
    nfilters,
    NULL,
    allow_many ? true : false
  );
  return 1;
}

int dp_host_open_folder_dialog(dp_host *host, int tag) {
  if (!host || host->headless || !host->dialog_handoff) return 0;

  dp_dialog_handoff *dh = host->dialog_handoff;
  SDL_LockMutex(dh->mu);
  if (dh->pending) {
    SDL_UnlockMutex(dh->mu);
    return 0;
  }
  dh->pending = 1;
  dh->ready = 0;
  dh->canceled = 0;
  dh->failed = 0;
  dh->error[0] = '\0';
  dh->tag = tag;
  host->dialog_error[0] = '\0';
  SDL_UnlockMutex(dh->mu);

  SDL_ShowOpenFolderDialog(sdl3_dialog_callback, dh, host->window, NULL, false);
  return 1;
}

int dp_host_save_file_dialog(dp_host *host, const char *title, const char *default_name, const char *extensions, int tag) {
  if (!host || host->headless || !host->dialog_handoff) return 0;

  dp_dialog_handoff *dh = host->dialog_handoff;
  SDL_LockMutex(dh->mu);
  if (dh->pending) {
    SDL_UnlockMutex(dh->mu);
    return 0;
  }
  dh->pending = 1;
  dh->ready = 0;
  dh->canceled = 0;
  dh->failed = 0;
  dh->error[0] = '\0';
  dh->tag = tag;
  host->dialog_error[0] = '\0';
  snprintf(dh->filter_name, sizeof dh->filter_name, "%s",
           (title && title[0]) ? title : "Dreamports profile");
  snprintf(dh->default_location, sizeof dh->default_location, "%s",
           (default_name && default_name[0]) ? default_name : "");
  build_filter_pattern(extensions, dh->pattern, sizeof dh->pattern);
  int nfilters = 0;
  if (dh->pattern[0]) {
    dh->filters[0].name = dh->filter_name;
    dh->filters[0].pattern = dh->pattern;
    dh->filters[1].name = "All files";
    dh->filters[1].pattern = "*";
    nfilters = 2;
  }
  SDL_UnlockMutex(dh->mu);

  SDL_ShowSaveFileDialog(
    sdl3_dialog_callback,
    dh,
    host->window,
    nfilters ? dh->filters : NULL,
    nfilters,
    dh->default_location[0] ? dh->default_location : NULL
  );
  return 1;
}

int dp_host_dialog_count(const dp_host *host) {
  return host ? host->dialog_count : 0;
}

const char *dp_host_dialog_path(const dp_host *host, int index) {
  if (!host || index < 0 || index >= host->dialog_count) return NULL;
  return host->dialog_paths[index];
}

const char *dp_host_last_dialog_error(const dp_host *host) {
  if (!host || !host->dialog_error[0]) return NULL;
  return host->dialog_error;
}

void dp_host_clear_dialog(dp_host *host) {
  if (!host) return;
  free_string_list(host->dialog_paths, &host->dialog_count);
  host->dialog_error[0] = '\0';
}

int dp_host_open_url(dp_host *host, const char *url) {
  if (!host || host->headless || !url || !url[0]) return 0;
  return SDL_OpenURL(url) ? 1 : 0;
}

int dp_host_set_clipboard_text(dp_host *host, const char *text) {
  if (!host || !text) return 0;
  if (host->headless) return 1;
  return SDL_SetClipboardText(text) ? 1 : 0;
}

void dp_host_set_text_input(dp_host *host, int enabled) {
  if (!host) return;
  host->text_input_active = enabled ? 1 : 0;
  if (!host->window || host->headless) return;
  if (enabled) (void)SDL_StartTextInput(host->window);
  else (void)SDL_StopTextInput(host->window);
}

static void apply_vsync_interval(dp_host *host, int interval) {
  if (!host || host->headless || !host->renderer) return;
  if (interval < 0) interval = 0;
  if (interval == host->vsync_interval && (interval != 0) == (host->vsync_enabled != 0)) return;
  if (SDL_SetRenderVSync(host->renderer, interval)) {
    host->vsync_interval = interval;
    host->vsync_enabled = interval != 0 ? 1 : 0;
  } else if (interval > 1 && SDL_SetRenderVSync(host->renderer, 1)) {
    host->vsync_interval = 1;
    host->vsync_enabled = 1;
  } else {
    host->vsync_interval = 0;
    host->vsync_enabled = 0;
  }
}

void dp_host_set_vsync(dp_host *host, int enabled) {
  if (!host || host->headless || !host->renderer) return;
  apply_vsync_interval(host, enabled ? 1 : 0);
}

void dp_host_set_refresh_hz(dp_host *host, int hz) {
  if (!host) return;
  int norm = (hz == 120) ? 120 : (hz == 75) ? 75 : 60;
  host->refresh_hz = norm;
  if (host->is_browser) {
    SDL_SetHint("DP_REFRESH_HZ", norm == 120 ? "120" : norm == 75 ? "75" : "60");
  }
}

int dp_host_get_refresh_hz(const dp_host *host) {
  return (host && (host->refresh_hz == 75 || host->refresh_hz == 120)) ? host->refresh_hz : 60;
}

double dp_host_display_refresh_hz(const dp_host *host) {
  if (!host || host->headless || !host->window) return 0.0;
  SDL_DisplayID did = SDL_GetDisplayForWindow(host->window);
  if (!did) did = SDL_GetPrimaryDisplay();
  if (!did) return 0.0;
  const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(did);
  if (mode && mode->refresh_rate > 0.0f) return (double)mode->refresh_rate;
  return 0.0;
}

int dp_host_set_smart_vsync(dp_host *host, double target_fps) {
  if (!host || host->headless || !host->renderer || !(target_fps > 1.0)) {
    if (host) dp_host_set_vsync(host, 0);
    return 0;
  }
  double hz = dp_host_display_refresh_hz(host);
  if (!(hz > 1.0)) {
    if (host->is_browser) dp_host_set_vsync(host, 1);
    else dp_host_set_vsync(host, 0);
    return 0;
  }
  int mult = (int)llround(hz / target_fps);
  if (mult >= 1 && mult <= 8) {
    double expected = target_fps * (double)mult;
    double rel = fabs(hz - expected) / expected;
    if (rel <= 0.012) {
      dp_host_set_vsync(host, 1);
      return host->vsync_enabled ? mult : 0;
    }
  }
  if (host->is_browser) {
    dp_host_set_vsync(host, 1);
    return 0;
  }
  dp_host_set_vsync(host, 0);
  return 0;
}

void dp_host_set_screensaver(dp_host *host, int allow) {
  if (!host || host->headless) return;
  int next = allow ? 1 : 0;
  if (host->screensaver_allowed == next) return;
  host->screensaver_allowed = next;
  if (next) (void)SDL_EnableScreenSaver();
  else (void)SDL_DisableScreenSaver();
}

int dp_host_wait_event_timeout(dp_host *host, int timeout_ms) {
  if (!host || host->headless) return 0;
  if (host->drop_ready || host->background_requested || host->pad_rep_dir != 0u || host->key_rep_dir != 0u) {
    return 1;
  }
  if (host->dialog_handoff) {
    SDL_LockMutex(host->dialog_handoff->mu);
    int rdy = host->dialog_handoff->ready;
    SDL_UnlockMutex(host->dialog_handoff->mu);
    if (rdy) return 1;
  }
  int wait_ms = timeout_ms;
  if (host->window_changed_ms != 0u || (host->fullscreen && !host->pointer_hidden)) {
    if (wait_ms < 0 || wait_ms > 250) wait_ms = 250;
  }
  host->ui_dt_rem_ns = 0ULL;
  return SDL_WaitEventTimeout(NULL, wait_ms) ? 1 : 0;
}

int dp_host_display_index(const dp_host *host) {
  if (!host || host->headless) return -1;
  return host->display_index;
}

const char *dp_host_display_name(const dp_host *host) {
  if (!host || host->headless || !host->display_name[0]) return NULL;
  return host->display_name;
}

uint64_t dp_host_now_ns(void) { return SDL_GetTicksNS(); }
void dp_host_delay_ns(uint64_t ns) { SDL_DelayPrecise(ns); }

void dp_host_pace_ui_frame(dp_host *host, uint64_t *io_last_frame_ns, uint32_t *out_dt_ms) {
  if (host && host->headless) {
    if (out_dt_ms) *out_dt_ms = 16u;
    return;
  }
  int target_hz = host ? dp_host_get_refresh_hz(host) : 60;
  uint64_t target_period_ns = 1000000000ULL / (uint64_t)target_hz;
  uint64_t now = SDL_GetTicksNS();
  uint64_t prev = io_last_frame_ns ? *io_last_frame_ns : 0ULL;
  if (host && host->is_browser && host->vsync_enabled) {
    /* On the browser, requestAnimationFrame in page.js paces the frame rate; never sleep with setTimeout. */
  } else if (prev > 0ULL && now >= prev) {
    uint64_t elapsed = now - prev;
    double hz = host ? dp_host_display_refresh_hz(host) : 0.0;
    int vsync_paced = 0;
    if (host && host->vsync_enabled && hz > 1.0) {
      int mult = (int)llround(hz / (double)target_hz);
      if (mult >= 1 && mult <= 4) {
        double expected = (double)target_hz * (double)mult;
        if (fabs(hz - expected) / expected <= 0.015) {
          apply_vsync_interval(host, mult);
          vsync_paced = (host->vsync_interval == mult);
        }
      }
      if (!vsync_paced && host->vsync_interval != 1) {
        apply_vsync_interval(host, 1);
      }
    }
    int need_sleep = (!vsync_paced && (!host || !host->vsync_enabled || elapsed < 2000000ULL || hz > (double)target_hz + 2.0));
    if (need_sleep) {
      uint64_t target_ns = target_period_ns;
      if (host && host->vsync_enabled && hz > (double)target_hz + 2.0 && elapsed >= 2000000ULL) {
        /* On high-Hz VSync displays with non-integer ratios, leave half a refresh period headroom. */
        uint64_t half_period = (uint64_t)(500000000.0 / hz);
        if (half_period < target_period_ns - 2000000ULL) target_ns = target_period_ns - half_period;
      }
      if (elapsed < target_ns) {
        SDL_DelayPrecise(target_ns - elapsed);
        now = SDL_GetTicksNS();
      }
    }
  }
  uint32_t dt_ms = 16u;
  if (prev > 0ULL && now > prev) {
    uint64_t elapsed = now - prev;
    if (elapsed > 100000000ULL) {
      elapsed = 100000000ULL;
      if (host) host->ui_dt_rem_ns = 0ULL;
    }
    uint64_t total_ns = elapsed + (host ? host->ui_dt_rem_ns : 0ULL);
    uint64_t ms = total_ns / 1000000ULL;
    uint64_t rem = total_ns % 1000000ULL;
    if (ms < 1ULL) {
      ms = 1ULL;
      rem = 0ULL;
    } else if (ms > 100ULL) {
      ms = 100ULL;
      rem = 0ULL;
    }
    if (host) host->ui_dt_rem_ns = rem;
    dt_ms = (uint32_t)ms;
  } else if (host) {
    host->ui_dt_rem_ns = 0ULL;
  }
  if (io_last_frame_ns) *io_last_frame_ns = now;
  if (out_dt_ms) *out_dt_ms = dt_ms;
}

void dp_host_set_touch_opacity(dp_host *host, int opacity_pct) {
  if (!host) return;
  host->touch_ui.opacity = dp_touch_clamp_opacity(opacity_pct);
  host->touch_tex_sig = 0u;
}

void dp_host_set_touch_layout_custom(
  dp_host *host,
  const char *console_id,
  const dp_touch_custom_layout *custom
) {
  if (!host) return;
  if (console_id && console_id[0]) {
    snprintf(host->touch_console_id, sizeof host->touch_console_id, "%.31s", console_id);
  } else {
    host->touch_console_id[0] = '\0';
  }
  if (custom) {
    host->custom_touch = *custom;
    host->has_custom_touch = 1;
    dp_touch_ui_set_console(&host->touch_ui, host->touch_console_id[0] ? host->touch_console_id : NULL);
  } else {
    dp_touch_custom_layout_reset(&host->custom_touch);
    host->has_custom_touch = 0;
    dp_touch_ui_set_console(&host->touch_ui, NULL);
  }
  host->touch_tex_sig = 0u;
  refresh_touch_layout(host);
}

int dp_host_touch_layout(const dp_host *host, dp_touch_layout *out) {
  if (!host || !out) return 0;
  *out = host->touch_layout;
  return host->touch_layout.win_w > 0 && host->touch_layout.win_h > 0;
}

int dp_host_take_touch_press(dp_host *host) {
  return host ? dp_touch_ui_take_press(&host->touch_ui) : 0;
}

int dp_host_can_touch_haptic(const dp_host *host) {
  if (!host || host->headless || !is_android_platform()) return 0;
  return host->touch_haptic_id != 0 ? 1 : 0;
}

int dp_host_touch_haptic(dp_host *host, int level) {
  if (!host || host->headless || !is_android_platform()) return 0;
  if (level != 1 && level != 2) return 0;
  if (!host->touch_haptic) {
    if (!host->touch_haptic_id) return 0;
    host->touch_haptic = SDL_OpenHaptic(host->touch_haptic_id);
    if (!host->touch_haptic) return 0;
    if (!SDL_InitHapticRumble(host->touch_haptic)) {
      SDL_CloseHaptic(host->touch_haptic);
      host->touch_haptic = NULL;
      return 0;
    }
  }
  const float strength = level == 2 ? DP_TOUCH_HAPTIC_STRONG_STRENGTH : DP_TOUCH_HAPTIC_LIGHT_STRENGTH;
  const Uint32 ms = level == 2 ? DP_TOUCH_HAPTIC_STRONG_MS : DP_TOUCH_HAPTIC_LIGHT_MS;
  return SDL_PlayHapticRumble(host->touch_haptic, strength, ms) ? 1 : 0;
}

void dp_host_inject_touch(
  dp_host *host,
  int64_t finger_id,
  dp_touch_event_kind kind,
  float norm_x,
  float norm_y
) {
  if (!host) return;
  if (kind == DP_TOUCH_DOWN) host->input_mode = DP_UI_INPUT_TOUCH;
  handle_touch_pointer(host, (uint64_t)finger_id, kind, norm_x, norm_y, menu_clock_ms(host));
}

void dp_host_set_lifecycle_hook(dp_host *host, dp_host_lifecycle_fn fn, void *userdata) {
  if (!host) return;
  host->lifecycle_fn = fn;
  host->lifecycle_userdata = userdata;
}

void dp_host_close(dp_host *host) {
  if (host) {
    if (!host->headless && !host->screensaver_allowed) {
      (void)SDL_EnableScreenSaver();
      host->screensaver_allowed = 1;
    }
    if (host->pointer_hidden && !host->headless) {
      (void)SDL_ShowCursor();
      host->pointer_hidden = 0;
    }
    tell_window_place(host, 1);
    if (host->watch_fn) {
      SDL_RemoveEventWatch(host->watch_fn, host);
      host->watch_fn = NULL;
    }
    free_string_list(host->drop_paths, &host->drop_count);
    free_string_list(host->dialog_paths, &host->dialog_count);
    if (host->dialog_handoff) {
      dp_dialog_handoff *dh = host->dialog_handoff;
      SDL_LockMutex(dh->mu);
      int still_pending = dh->pending;
      if (still_pending) {
        dh->closed = 1;
        SDL_UnlockMutex(dh->mu);
      } else {
        free_string_list(dh->paths, &dh->count);
        SDL_Mutex *mu = dh->mu;
        SDL_UnlockMutex(mu);
        SDL_DestroyMutex(mu);
        free(dh);
      }
      host->dialog_handoff = NULL;
    }
    for (int i = 0; i < host->gamepad_count; i++) {
      if (host->gamepads[i]) SDL_CloseGamepad(host->gamepads[i]);
    }
    host->gamepad = NULL;
    host->gamepad_count = 0;
    /* Destroy wrapped GPU texture BEFORE releasing the GPU backend and its color target. */
    clear_gpu_direct_tex(host);
    host->canvas_tex = NULL;
    dp_canvas_allow(0);
    dp_sdl_canvas_free(&host->canvas);
    dp_canvas_free();
    dp_gpu_backend_destroy(host->gpu);
    host->gpu = NULL;
    free(host->gpu_readback_buf);
    host->gpu_readback_buf = NULL;
    if (host->audio) SDL_DestroyAudioStream(host->audio);
    free_ui_voices(host);
    if (host->audio_ready) dp_audio_free(&host->audio_ring);
    if (host->touch_texture) SDL_DestroyTexture(host->touch_texture);
    free(host->touch_rgba_buf);
    free(host->edge_col_buf);
    clear_filter_textures(host);
    for (int i = 0; i < DP_HUD_SLOT_COUNT; i++) {
      if (host->hud[i].texture) SDL_DestroyTexture(host->hud[i].texture);
    }
    if (host->cover_texture) SDL_DestroyTexture(host->cover_texture);
    if (host->settings_btn_tex) SDL_DestroyTexture(host->settings_btn_tex);
    if (host->touch_haptic) {
      SDL_CloseHaptic(host->touch_haptic);
      host->touch_haptic = NULL;
    }
    if (host->texture) SDL_DestroyTexture(host->texture);
    if (host->renderer) SDL_DestroyRenderer(host->renderer);
    if (host->window) SDL_DestroyWindow(host->window);
    free(host);
  }
  SDL_Quit();
}
