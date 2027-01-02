/*
 * CLI and interactive Game Catalog launcher running Dreamports game shared
 * libraries through launcher/host/. Keeps zero SDL3 headers here.
 *
 * SPDX-License-Identifier: MIT
 */

#include "about_ui.h"
#include "achievements.h"
#include "achievements_ui.h"
#include "apart.h"
#include "canvas.h"
#include "catalog.h"
#include "catalog_ui.h"
#include "controls.h"
#include "controls_ui.h"
#include "copies.h"
#include "downloads.h"
#include "downloads_ui.h"
#include "gpu.h"
#include "host/host.h"
#include "loader.h"
#include "mark.h"
#include "media.h"
#include "net.h"
#include "pause_ui.h"
#include "place.h"
#include "rewind.h"
#include "profile.h"
#include "profile_archive.h"
#include "profile_ui.h"
#include "report.h"
#include "report_ui.h"
#include "settings_ui.h"
#include "setup_ui.h"
#include "sync.h"
#include "theme.h"
#include "touch_ui.h"
#include "ui_draw.h"
#include "verify.h"
#include "viewer.h"
#include "viewer_ui.h"

#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#endif

#define MAX_OPTIONALS 32
#define MAX_EXTRAS 64
#define MAX_POS_COPIES 16
#define MAX_DROPS 32
#define MAX_MODULE_DIRS 16
#define MAX_HOLDS 16
#define MAX_CAPTURES 32
#define SYNC_LAST_WAIT_MS 3000 /* for what is still on its way to the player's profile once the window is gone */

typedef struct kv_arg {
  char key[128];
  char val[4096];
} kv_arg;

typedef struct button_line {
  uint32_t buttons;
  int32_t touch_x;
  int32_t touch_y;
  int touch_down;
} button_line;

typedef struct capture_step {
  dp_key_code key;
  dp_pad_code pad;
} capture_step;

typedef struct launcher_opts {
  const char *module_path;
  const char *pos_copies[MAX_POS_COPIES];
  int pos_copy_count;
  const char *modules_dirs[MAX_MODULE_DIRS];
  int modules_dir_count;
  const char *entries_dir;
  const char *media_dir;
  const char *open_place; /* where it opens, place.h */
  const char *dump_catalog_path;
  const char *profile_arg;
  const char *console_arg;
  const char *save_path;
  const char *start_point;
  const char *copies_store_arg;
  const char *ui_keys_script;
  const char *ui_script_path;
  const char *trace_ui_path;
  const char *capture_keys_script;
  const char *dump_setup_path;
  const char *dump_controls_path;
  const char *dump_achievements_path;
  const char *dump_settings_path;
  const char *dump_pause_path;
  const char *dump_stopped_path;
  long long stop_at; /* for tests: the game is taken to have stopped before this frame, once; -1 for never */
  const char *dump_about_path;
  const char *dump_profile_path;
  const char *dump_report_path;
  const char *save_report_path;
  dp_report_reason save_report_reason;
  int save_report_set;
  dp_report_reason send_report_reason;
  int send_report_set;
  const char *achievements_store_arg;
  const char *export_profile_path;
  const char *import_profile_path;
  char server_url_arg[256];
  int server_url_set;
  int sync_now;
  int sign_out_cmd;
  int sync_enable_cmd;
  int sync_disable_cmd;
  const char *buttons_path;
  const char *dump_path;
  const char *dump_sound_path;
  int show_setup;
  int show_controls;
  int show_achievements;
  int show_settings;
  int show_about;
  int show_profile;
  const char *player_arg;
  int show_viewer;
  int viewer_info;
  const char *dump_viewer_path;
  int allow_unsigned;
  char trust_pubkey_hex[65];
  int trust_pubkey_set;
  char releases_url_arg[256];
  int releases_url_set;
  /* --source, once for each: the sources to look for games in, one to a line, in the order given */
  char sources_arg[DP_PROFILE_MAX_SOURCES * DP_PROFILE_SOURCE_MAX];
  int sources_count;
  int sources_reset; /* --source default: forget the player's list and try the built-in sources again */
  int show_get_games;
  int show_version;
  int update_launcher;
  const char *self_path_arg;
  int same_process;
  char self_exe_path[4096];
  const char *install_game_id;
  const char *dump_downloads_path;
  int remember_opt;
  int forget_copies;
  int window_scale;
  int integer_scale;
  int display_scale;
  float volume;
  int muted;
  int scale_set;
  int int_scale_set;
  int display_scale_set;
  int volume_set;
  int mute_set;
  dp_theme_pref theme_pref;
  int theme_set;
  dp_system_theme sys_theme;
  int sys_theme_set;
  int headless;
  int view_motion; /* --view-motion: full-screen views move in a scripted or headless run too */
  dp_gpu_mode gpu_mode;
  dp_menu_drawing menu_drawing;
  dp_touch_mode touch_mode;
  int touch_mode_set;
  int touch_opacity;
  int touch_opacity_set;
  int headless_win_w; /* --window-size or --ui-size: the window's size */
  int headless_win_h;
  float ui_scale; /* --ui-scale: what the system would ask for on its screen, 0 to ask it */
  int ui_native;
  dp_ui_input_mode input_mode;
  int input_mode_set;
  long long max_frames;
  kv_arg optionals[MAX_OPTIONALS];
  int optional_count;
  kv_arg extras[MAX_EXTRAS];
  int extra_count;
  const char *drop_paths[MAX_DROPS];
  int drop_count;
  dp_key_code hold_keys[MAX_HOLDS];
  int hold_key_count;
  dp_pad_code hold_pads[MAX_HOLDS];
  int hold_pad_count;
} launcher_opts;

static int s_menu_sounds;
static dp_logo_pose s_logo_pose = DP_LOGO_POSE_LEAP;
static dp_logo_colour s_logo_colour = DP_LOGO_COLOUR_DEEP;
static dp_profile *s_ui_profile;
static int s_ui_use_profile;
static const launcher_opts *s_ui_opts;
static volatile sig_atomic_t s_term_requested;
static int s_sync_session_expired;
static int s_settings_save_dirty;
static uint64_t s_settings_dirty_since_ns;
static dp_profile *s_settings_dirty_profile;
static int s_saved_argc;
static char **s_saved_argv;

static uint64_t wall_time_ms(void) {
  time_t now = time(NULL);
  if (now <= 0) return 0ULL;
  return (uint64_t)now * 1000ULL;
}

static int effective_pad_style(int host_style) {
  if (s_ui_use_profile && s_ui_profile) {
    int ov = s_ui_profile->settings.pad_style_override;
    if (ov >= 1 && ov <= 3) return ov - 1;
  }
  return host_style;
}

static int effective_menu_sound_volume(void) {
  if (s_ui_use_profile && s_ui_profile) {
    int v = s_ui_profile->settings.menu_sound_volume;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    return v;
  }
  return 100;
}

static void apply_host_global_prefs(dp_host *host, const dp_profile *profile, int use_profile) {
  if (!host) return;
  if (use_profile && profile) {
    int filt = profile->settings.display_filter;
    if (filt < 0 || filt > 2) filt = 0;
    dp_host_set_display_filter(host, (dp_display_filter)filt);
    dp_host_set_refresh_hz(host, profile->settings.refresh_hz);
    dp_host_set_stick_deadzone(host, profile->settings.stick_deadzone);
    dp_host_set_rumble_level(host, profile->settings.rumble_level);
  } else {
    dp_host_set_refresh_hz(host, 60);
  }
  dp_ui_set_pad_style(effective_pad_style(dp_host_pad_style(host)));
}

static uint32_t connected_gamepad_ports_mask(const dp_host *host) {
  uint32_t mask = 0u;
  if (!host) return 0u;
  for (int p = 0; p < DP_MAX_GAMEPAD_PORTS; p++) {
    if (dp_host_gamepad_port_connected(host, p)) mask |= (1u << (unsigned)p);
  }
  return mask;
}

static void touch_prefs_to_custom(const dp_touch_layout_prefs *prefs, dp_touch_custom_layout *out) {
  if (!out) return;
  dp_touch_custom_layout_reset(out);
  if (!prefs) return;
  for (int i = 0; i < DP_TOUCH_GRP_COUNT; i++) {
    out->portrait[i].dx = prefs->portrait[i].dx;
    out->portrait[i].dy = prefs->portrait[i].dy;
    out->portrait[i].scale_pct = prefs->portrait[i].scale > 0 ? prefs->portrait[i].scale : 100;
    out->landscape[i].dx = prefs->landscape[i].dx;
    out->landscape[i].dy = prefs->landscape[i].dy;
    out->landscape[i].scale_pct = prefs->landscape[i].scale > 0 ? prefs->landscape[i].scale : 100;
  }
}

static void touch_custom_to_prefs(const dp_touch_custom_layout *custom, dp_touch_layout_prefs *out) {
  if (!out) return;
  dp_touch_layout_prefs_default(out);
  if (!custom) return;
  for (int i = 0; i < DP_TOUCH_GRP_COUNT; i++) {
    out->portrait[i].dx = custom->portrait[i].dx;
    out->portrait[i].dy = custom->portrait[i].dy;
    out->portrait[i].scale = custom->portrait[i].scale_pct > 0 ? custom->portrait[i].scale_pct : 100;
    out->landscape[i].dx = custom->landscape[i].dx;
    out->landscape[i].dy = custom->landscape[i].dy;
    out->landscape[i].scale = custom->landscape[i].scale_pct > 0 ? custom->landscape[i].scale_pct : 100;
  }
}

static int touch_custom_is_default(const dp_touch_custom_layout *custom) {
  if (!custom) return 1;
  for (int i = 0; i < DP_TOUCH_GRP_COUNT; i++) {
    int ps = custom->portrait[i].scale_pct > 0 ? custom->portrait[i].scale_pct : 100;
    int ls = custom->landscape[i].scale_pct > 0 ? custom->landscape[i].scale_pct : 100;
    if (custom->portrait[i].dx != 0 || custom->portrait[i].dy != 0 || ps != 100) return 0;
    if (custom->landscape[i].dx != 0 || custom->landscape[i].dy != 0 || ls != 100) return 0;
  }
  return 1;
}

static void format_file_url(const char *path, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  out[0] = '\0';
  if (!path || !path[0]) return;
  if (strncmp(path, "file://", 7) == 0) {
    snprintf(out, out_sz, "%s", path);
    return;
  }
  const char *prefix = (path[0] == '/') ? "file://" : "file:///";
  size_t pos = (size_t)snprintf(out, out_sz, "%s", prefix);
  for (const unsigned char *p = (const unsigned char *)path; *p && pos + 4u < out_sz; p++) {
    unsigned char ch = *p;
    if (ch == '\\') {
      out[pos++] = '/';
    } else if (ch == ' ' || ch == '#' || ch == '?' || ch == '%') {
      int n = snprintf(out + pos, out_sz - pos, "%%%02X", (unsigned)ch);
      if (n > 0) pos += (size_t)n;
    } else {
      out[pos++] = (char)ch;
    }
  }
  out[pos] = '\0';
}

static void on_term_signal(int sig) {
  (void)sig;
  s_term_requested = 1;
}

static void schedule_settings_save(dp_profile *profile, int immediate) {
  if (!profile || !s_ui_use_profile) return;
  if (immediate || !s_ui_opts || s_ui_opts->headless ||
      s_ui_opts->ui_keys_script || s_ui_opts->ui_script_path) {
    char serr[256];
    (void)dp_profile_save_settings(profile, serr, sizeof serr);
    s_settings_save_dirty = 0;
    s_settings_dirty_since_ns = 0ULL;
    s_settings_dirty_profile = NULL;
    return;
  }
  s_settings_save_dirty = 1;
  s_settings_dirty_profile = profile;
  if (!s_settings_dirty_since_ns) s_settings_dirty_since_ns = dp_host_now_ns();
}

static void flush_settings_save(int force) {
  if (!s_settings_save_dirty || !s_settings_dirty_profile) return;
  if (!force) {
    uint64_t now = dp_host_now_ns();
    if (now < s_settings_dirty_since_ns || (now - s_settings_dirty_since_ns) < 500000000ULL) return;
  }
  char serr[256];
  (void)dp_profile_save_settings(s_settings_dirty_profile, serr, sizeof serr);
  s_settings_save_dirty = 0;
  s_settings_dirty_since_ns = 0ULL;
  s_settings_dirty_profile = NULL;
}

typedef struct archive_stats_cache {
  int valid;
  uint32_t save_count;
  uint32_t achievement_count;
} archive_stats_cache;

static void cached_profile_archive_stats(
  const dp_profile *profile,
  archive_stats_cache *cache,
  uint32_t *out_saves,
  uint32_t *out_achs
) {
  if (!profile) {
    if (out_saves) *out_saves = 0u;
    if (out_achs) *out_achs = 0u;
    return;
  }
  if (!cache) {
    dp_profile_archive_stats(profile, out_saves, out_achs);
    return;
  }
  if (!cache->valid) {
    dp_profile_archive_stats(profile, &cache->save_count, &cache->achievement_count);
    cache->valid = 1;
  }
  if (out_saves) *out_saves = cache->save_count;
  if (out_achs) *out_achs = cache->achievement_count;
}

static const char *extract_basename(const char *path) {
  if (!path) return "";
  const char *s1 = strrchr(path, '/');
  const char *s2 = strrchr(path, '\\');
  const char *sep = (!s1 || (s2 && s2 > s1)) ? s2 : s1;
  return sep ? (sep + 1) : path;
}

static int host_events_active(const dp_host_events *ev, int *io_prev_mx, int *io_prev_my) {
  if (!ev) return 0;
  int moved = 0;
  if (io_prev_mx && io_prev_my) {
    if (ev->mouse_x != *io_prev_mx || ev->mouse_y != *io_prev_my) {
      *io_prev_mx = ev->mouse_x;
      *io_prev_my = ev->mouse_y;
      moved = 1;
    }
  }
  return (moved || ev->quit || ev->escape_pressed || ev->menu_pressed || ev->sheet_toggle ||
          ev->background_requested || ev->report_pressed || ev->viewer_pressed ||
          ev->ui_keys != 0u || ev->captured_key != DP_KEY_NONE || ev->captured_pad != DP_PAD_NONE ||
          ev->mouse_down || ev->mouse_clicked || ev->mouse_wheel_y != 0 ||
          ev->wheel_x_px != 0.0f || ev->wheel_y_px != 0.0f || ev->pad_scroll_y != 0 ||
          ev->finger.down || ev->finger.landed || ev->finger.scroll_x != 0 || ev->finger.scroll_y != 0 ||
          ev->drag_hover || ev->drop_ready || ev->dialog_done || ev->system_theme_changed ||
          ev->text_input[0] != '\0' || ev->text_backspace) ? 1 : 0;
}

/* Whether a full-screen view moves as it opens, closes and hands over. A scripted or headless run checks where things
   end up, so they don't, unless --view-motion asks for it, to look at the motion frame by frame. */
static int views_move(const launcher_opts *opts, int scripted) {
  if (opts && opts->view_motion) return 1;
  return !scripted && !(opts && opts->headless);
}
/* the menu with no labels behind it, for About, Profile or Settings opening over it to fade the labels on their own
   clock (.labels), and how far the labels had come back as that view went, for the menu to finish bringing them */
static uint32_t *s_bare_pixels;
static size_t s_bare_cap;
static int s_labels_back;
static double s_labels_back_from;
static uint32_t s_labels_back_ms;
static dp_motion_pref s_labels_back_motion;

static const uint32_t *take_bare_menu(dp_catalog_ui *ui, const dp_catalog *cat, const dp_frame *frame) {
  if (!ui || !frame || frame->width <= 0 || frame->height <= 0) return NULL;
  dp_canvas_settle(frame->pixels);
  size_t n = (size_t)frame->width * (size_t)frame->height;
  if (s_bare_cap < n) {
    uint32_t *p = (uint32_t *)realloc(s_bare_pixels, n * sizeof(uint32_t));
    if (!p) return NULL;
    s_bare_pixels = p;
    s_bare_cap = n;
  }
  return dp_catalog_ui_render_bare(ui, cat, s_bare_pixels, frame->width, frame->height) ? s_bare_pixels : NULL;
}

static void labels_going_back(double from, uint32_t ms, dp_motion_pref motion) {
  s_labels_back = 1;
  s_labels_back_from = from;
  s_labels_back_ms = ms;
  s_labels_back_motion = motion;
}
static dp_catalog_ui *s_trace_cat_ui;
static const dp_catalog *s_trace_cat;
typedef struct launcher_theme_state {
  dp_theme_pref pref;
  dp_system_theme sys_theme;
  int sys_override;
  dp_theme_mode mode;
  dp_profile *profile;
  int use_profile;
} launcher_theme_state;
static dp_motion_pref current_ui_motion(void) {
  if (s_ui_use_profile && s_ui_profile) {
    return dp_motion_parse(s_ui_profile->settings.motion, NULL);
  }
  return DP_MOTION_FULL;
}
static void play_ui_sound(dp_host *host, int menu_sounds, const launcher_opts *opts, int kind);
static void sync_catalog_ui_look(dp_catalog_ui *ui, const dp_profile *profile, int use_profile);

typedef struct dp_bg_mutex {
#ifdef _WIN32
  CRITICAL_SECTION cs;
#else
  pthread_mutex_t mu;
#endif
} dp_bg_mutex;

static int dp_bg_mutex_init(dp_bg_mutex *m) {
  if (!m) return 0;
#ifdef _WIN32
  InitializeCriticalSection(&m->cs);
  return 1;
#else
  return pthread_mutex_init(&m->mu, NULL) == 0 ? 1 : 0;
#endif
}

static void dp_bg_mutex_destroy(dp_bg_mutex *m) {
  if (!m) return;
#ifdef _WIN32
  DeleteCriticalSection(&m->cs);
#else
  pthread_mutex_destroy(&m->mu);
#endif
}

static void dp_bg_mutex_lock(dp_bg_mutex *m) {
  if (!m) return;
#ifdef _WIN32
  EnterCriticalSection(&m->cs);
#else
  pthread_mutex_lock(&m->mu);
#endif
}

static void dp_bg_mutex_unlock(dp_bg_mutex *m) {
  if (!m) return;
#ifdef _WIN32
  LeaveCriticalSection(&m->cs);
#else
  pthread_mutex_unlock(&m->mu);
#endif
}

typedef void (*dp_bg_fn)(void *arg);

typedef struct dp_bg_thunk {
  dp_bg_fn fn;
  void *arg;
} dp_bg_thunk;

#ifdef _WIN32
static unsigned __stdcall dp_bg_entry(void *p) {
  dp_bg_thunk *th = (dp_bg_thunk *)p;
  dp_bg_fn fn = th->fn;
  void *arg = th->arg;
  free(th);
  fn(arg);
  return 0u;
}
#else
static void *dp_bg_entry(void *p) {
  dp_bg_thunk *th = (dp_bg_thunk *)p;
  dp_bg_fn fn = th->fn;
  void *arg = th->arg;
  free(th);
  fn(arg);
  return NULL;
}
#endif

static int dp_bg_spawn(dp_bg_fn fn, void *arg) {
  if (!fn) return 0;
  dp_bg_thunk *th = (dp_bg_thunk *)malloc(sizeof *th);
  if (!th) return 0;
  th->fn = fn;
  th->arg = arg;
#ifdef _WIN32
  uintptr_t h = _beginthreadex(NULL, 0u, dp_bg_entry, th, 0u, NULL);
  if (h == 0u) {
    free(th);
    return 0;
  }
  CloseHandle((HANDLE)h);
  return 1;
#else
  pthread_t thr;
  if (pthread_create(&thr, NULL, dp_bg_entry, th) != 0) {
    free(th);
    return 0;
  }
  pthread_detach(thr);
  return 1;
#endif
}

static int scale_pad_scroll_px(int pad_scroll_y, uint32_t dt_ms) {
  if (pad_scroll_y == 0) return 0;
  uint32_t eff_dt = dt_ms > 0u ? (dt_ms > 100u ? 100u : dt_ms) : 16u;
  double scaled = (double)pad_scroll_y * ((double)eff_dt / 16.0);
  int dy = (int)(scaled >= 0.0 ? (scaled + 0.5) : (scaled - 0.5));
  if (dy == 0) dy = pad_scroll_y > 0 ? 1 : -1;
  return dy;
}

static void consume_wheel_y_px(
  const dp_host_events *ev,
  float *io_rem,
  int *out_notches,
  int *out_px
) {
  *out_notches = 0;
  *out_px = 0;
  if (!ev) return;
  if (ev->wheel_y_px != 0.0f) {
    float abs_px = fabsf(ev->wheel_y_px);
    float mod_px = fmodf(abs_px, 48.0f);
    if (ev->mouse_wheel_y != 0 && abs_px >= 47.0f && (mod_px < 1.0f || mod_px > 47.0f)) {
      if (io_rem) *io_rem = 0.0f;
      *out_notches = ev->mouse_wheel_y;
      return;
    }
    if (io_rem) {
      *io_rem -= ev->wheel_y_px;
      int dy = (int)(*io_rem);
      *io_rem -= (float)dy;
      *out_px = dy;
    } else {
      *out_px = (int)(-ev->wheel_y_px);
    }
  } else if (ev->mouse_wheel_y != 0) {
    if (io_rem) *io_rem = 0.0f;
    *out_notches = ev->mouse_wheel_y;
  }
}

static int snapshot_frame_copy(
  const dp_frame *src,
  uint32_t **out_pixels,
  dp_frame *out_frame
) {
  if (out_pixels) *out_pixels = NULL;
  if (out_frame) memset(out_frame, 0, sizeof *out_frame);
  if (!src || !src->pixels || src->width <= 0 || src->height <= 0 || !out_pixels || !out_frame) return 0;
  dp_canvas_settle(src->pixels);
  size_t n = (size_t)src->width * (size_t)src->height;
  uint32_t *buf = (uint32_t *)malloc(n * sizeof(uint32_t));
  if (!buf) return 0;
  int stride = src->stride_pixels > 0 ? src->stride_pixels : src->width;
  for (int y = 0; y < src->height; y++) {
    memcpy(buf + (size_t)y * (size_t)src->width,
           src->pixels + (size_t)y * (size_t)stride,
           (size_t)src->width * sizeof(uint32_t));
  }
  *out_pixels = buf;
  out_frame->pixels = buf;
  out_frame->width = src->width;
  out_frame->height = src->height;
  out_frame->stride_pixels = src->width;
  return 1;
}

static int make_game_underlay(
  const dp_frame *game_frame,
  int menu_w,
  int menu_h,
  dp_frame *out_frame,
  uint32_t **out_pixels
) {
  if (out_pixels) *out_pixels = NULL;
  if (out_frame) memset(out_frame, 0, sizeof *out_frame);
  if (!game_frame || !game_frame->pixels || game_frame->width <= 0 || game_frame->height <= 0 ||
      menu_w <= 0 || menu_h <= 0 || !out_frame || !out_pixels) {
    return 0;
  }
  size_t n = (size_t)menu_w * (size_t)menu_h;
  uint32_t *buf = (uint32_t *)malloc(n * sizeof(uint32_t));
  if (!buf) return 0;
  for (size_t i = 0u; i < n; i++) buf[i] = 0xFF000000u;

  double sx = (double)menu_w / (double)game_frame->width;
  double sy = (double)menu_h / (double)game_frame->height;
  double s = sx < sy ? sx : sy;
  int dw = (int)((double)game_frame->width * s + 0.5);
  int dh = (int)((double)game_frame->height * s + 0.5);
  if (dw < 1) dw = 1;
  if (dh < 1) dh = 1;
  if (dw > menu_w) dw = menu_w;
  if (dh > menu_h) dh = menu_h;
  int ox = (menu_w - dw) / 2;
  int oy = (menu_h - dh) / 2;
  int src_stride = game_frame->stride_pixels > 0 ? game_frame->stride_pixels : game_frame->width;
  for (int y = 0; y < dh; y++) {
    int sy_i = (y * game_frame->height) / dh;
    if (sy_i >= game_frame->height) sy_i = game_frame->height - 1;
    const uint32_t *srow = game_frame->pixels + (size_t)sy_i * (size_t)src_stride;
    uint32_t *drow = buf + (size_t)(oy + y) * (size_t)menu_w + (size_t)ox;
    for (int x = 0; x < dw; x++) {
      int sx_i = (x * game_frame->width) / dw;
      if (sx_i >= game_frame->width) sx_i = game_frame->width - 1;
      drow[x] = srow[sx_i];
    }
  }
  *out_pixels = buf;
  out_frame->pixels = buf;
  out_frame->width = menu_w;
  out_frame->height = menu_h;
  out_frame->stride_pixels = menu_w;
  return 1;
}

static int interactive_keyed_open(const launcher_opts *opts, int by_key);

#define MAX_UI_SCRIPT_STEPS 512

typedef enum ui_script_kind {
  UI_SCRIPT_KEY = 0,
  UI_SCRIPT_TEXT = 1,
  UI_SCRIPT_PAD = 2,
  UI_SCRIPT_MOUSE = 3,
  UI_SCRIPT_WAIT = 4,
  UI_SCRIPT_TOUCH = 5
} ui_script_kind;

typedef struct ui_script_action {
  ui_script_kind kind;
  char arg[64];
  dp_pad_code pad;
  dp_touch_event_kind touch;
  int x;
  int y;
  int frames;
} ui_script_action;

typedef struct ui_script_state {
  ui_script_action *actions;
  int count;
  int pos;
  int wait_rem;
  int last_step;
  int pending_trace;
  int done;
  FILE *trace_file;
} ui_script_state;

static ui_script_state *s_ui_script;

static int opts_script_active(const launcher_opts *opts) {
  return (opts && (opts->ui_keys_script || opts->ui_script_path)) ? 1 : 0;
}

static int interactive_keyed_open(const launcher_opts *opts, int by_key) {
  if (!by_key) return 0;
  if (opts && (opts->headless || opts_script_active(opts))) return 0;
  return 1;
}

/* Every picture the launcher shows goes through here, so what moves by itself wherever it is drawn (a corner button's
   colour, a switch's knob) moves on with the unified frame pacing clock (or fixed 16 ms in scripted/headless runs). */
static int ui_present(dp_host *host, const dp_frame *frame, uint32_t dt_ms) {
  uint32_t dt = 16u;
  if (!(s_ui_opts && (s_ui_opts->headless || opts_script_active(s_ui_opts)))) {
    dt = dt_ms < 1u ? 1u : (dt_ms > 100u ? 100u : dt_ms);
  }
  dp_ui_motion_tick(dt, current_ui_motion() == DP_MOTION_CALM);
  return dp_host_present(host, frame);
}

/* dp_host_poll() for a panel, whose rows go up and down, and `sideways` too where it holds a picture. After a finger
   pulled them or keyboard/controller nav moved focus, nothing is pointed at, so no row keeps a ghost highlight. */
static void poll_panel(dp_host *host, dp_host_events *ev, int sideways) {
  enum { NOWHERE = 32000 };
  dp_host_poll(host, ev);
  dp_ui_set_pad_style(effective_pad_style(ev->pad_style));
  if (!sideways) dp_host_finger_upright(host);
  if (!ev->pointer_away || ev->mouse_clicked || (ev->mouse_down && !ev->finger.down)) return;
  ev->mouse_x = ev->mouse_y = NOWHERE;
  ev->mouse_down = 0;
}

/* After a panel's rows were to go where a finger sent them: rows that didn't move are at their end, or all in view. */
static void finger_moved(dp_host *host, const dp_host_events *ev, int moved) {
  if (!moved && !ev->finger.down) dp_host_stop_glide(host);
}

static dp_pad_code parse_script_pad_name(const char *name) {
  if (!name || !name[0]) return DP_PAD_NONE;
  if (strcmp(name, "a") == 0) return DP_PAD_A;
  if (strcmp(name, "b") == 0) return DP_PAD_B;
  if (strcmp(name, "x") == 0) return DP_PAD_X;
  if (strcmp(name, "y") == 0) return DP_PAD_Y;
  if (strcmp(name, "start") == 0) return DP_PAD_START;
  if (strcmp(name, "select") == 0 || strcmp(name, "back") == 0) return DP_PAD_BACK;
  if (strcmp(name, "l") == 0 || strcmp(name, "lb") == 0) return DP_PAD_LB;
  if (strcmp(name, "r") == 0 || strcmp(name, "rb") == 0) return DP_PAD_RB;
  if (strcmp(name, "r3") == 0 || strcmp(name, "rs") == 0) return DP_PAD_RS;
  if (strcmp(name, "up") == 0) return DP_PAD_DPAD_UP;
  if (strcmp(name, "down") == 0) return DP_PAD_DPAD_DOWN;
  if (strcmp(name, "left") == 0) return DP_PAD_DPAD_LEFT;
  if (strcmp(name, "right") == 0) return DP_PAD_DPAD_RIGHT;
  return dp_pad_from_id(name);
}

static void trim_trailing_ws(char *s) {
  if (!s) return;
  size_t n = strlen(s);
  while (n > 0u && (s[n - 1u] == '\n' || s[n - 1u] == '\r' || s[n - 1u] == ' ' || s[n - 1u] == '\t')) {
    s[--n] = '\0';
  }
}

static int ui_script_load(const char *script_path, const char *trace_path, ui_script_state *out) {
  memset(out, 0, sizeof *out);
  if (script_path && script_path[0]) {
    FILE *f = fopen(script_path, "rb");
    if (!f) {
      fprintf(stderr, "can't open --ui-script file: %s\n", script_path);
      return 0;
    }
    out->actions = (ui_script_action *)calloc((size_t)MAX_UI_SCRIPT_STEPS, sizeof(ui_script_action));
    if (!out->actions) {
      fclose(f);
      return 0;
    }
    char line[256];
    while (fgets(line, sizeof line, f)) {
      char *p = line;
      while (*p == ' ' || *p == '\t') p++;
      if (*p == '#' || *p == '\n' || *p == '\r' || *p == '\0') continue;
      if (out->count >= MAX_UI_SCRIPT_STEPS) {
        fprintf(stderr, "too many steps in --ui-script (max %d)\n", MAX_UI_SCRIPT_STEPS);
        free(out->actions);
        out->actions = NULL;
        fclose(f);
        return 0;
      }
      ui_script_action a;
      memset(&a, 0, sizeof a);
      if (strncmp(p, "key ", 4) == 0) {
        p += 4;
        while (*p == ' ' || *p == '\t') p++;
        trim_trailing_ws(p);
        a.kind = UI_SCRIPT_KEY;
        snprintf(a.arg, sizeof a.arg, "%.63s", p);
      } else if (strncmp(p, "text ", 5) == 0) {
        p += 5;
        size_t n = strlen(p);
        while (n > 0u && (p[n - 1u] == '\n' || p[n - 1u] == '\r')) p[--n] = '\0';
        a.kind = UI_SCRIPT_TEXT;
        snprintf(a.arg, sizeof a.arg, "%.63s", p);
      } else if (strncmp(p, "pad ", 4) == 0) {
        p += 4;
        while (*p == ' ' || *p == '\t') p++;
        trim_trailing_ws(p);
        a.kind = UI_SCRIPT_PAD;
        a.pad = parse_script_pad_name(p);
        if (a.pad == DP_PAD_NONE) {
          fprintf(stderr, "unknown pad button in --ui-script: %s\n", p);
          free(out->actions);
          out->actions = NULL;
          fclose(f);
          return 0;
        }
      } else if (strncmp(p, "mouse ", 6) == 0) {
        int mx = 0, my = 0;
        if (sscanf(p + 6, "%d %d", &mx, &my) != 2) {
          fprintf(stderr, "invalid mouse line in --ui-script: %s\n", p);
          free(out->actions);
          out->actions = NULL;
          fclose(f);
          return 0;
        }
        a.kind = UI_SCRIPT_MOUSE;
        a.x = mx;
        a.y = my;
      } else if (strncmp(p, "touch ", 6) == 0) {
        /* touch down|move|up <x> <y>, in a menu's pixels as mouse is */
        char kind[8] = "";
        const int read = sscanf(p + 6, "%7s %d %d", kind, &a.x, &a.y);
        a.kind = UI_SCRIPT_TOUCH;
        a.touch = strcmp(kind, "down") == 0 ? DP_TOUCH_DOWN : strcmp(kind, "move") == 0 ? DP_TOUCH_MOVE : DP_TOUCH_UP;
        if (read != 3 || (a.touch == DP_TOUCH_UP && strcmp(kind, "up") != 0)) {
          fprintf(stderr, "invalid touch line in --ui-script: %s\n", p);
          free(out->actions);
          out->actions = NULL;
          fclose(f);
          return 0;
        }
      } else if (strncmp(p, "wait ", 5) == 0) {
        int frames = atoi(p + 5);
        a.kind = UI_SCRIPT_WAIT;
        a.frames = frames > 0 ? frames : 1;
      } else {
        fprintf(stderr, "unknown command in --ui-script: %s\n", p);
        free(out->actions);
        out->actions = NULL;
        fclose(f);
        return 0;
      }
      out->actions[out->count++] = a;
    }
    fclose(f);
  }
  if (trace_path && trace_path[0]) {
    out->trace_file = fopen(trace_path, "wb");
    if (!out->trace_file) {
      fprintf(stderr, "can't open --trace-ui file: %s\n", trace_path);
      free(out->actions);
      out->actions = NULL;
      return 0;
    }
  }
  out->last_step = 0;
  out->pending_trace = out->trace_file ? 1 : 0;
  return 1;
}

static void ui_script_free(ui_script_state *st) {
  if (!st) return;
  if (st->trace_file) fclose(st->trace_file);
  st->trace_file = NULL;
  free(st->actions);
  st->actions = NULL;
}

static int ui_script_before_poll(dp_host *host) {
  if (!s_ui_script) return 0;
  if (s_ui_script->done) return 1;
  if (s_ui_script->pending_trace) return 0;
  if (s_ui_script->wait_rem > 0) {
    s_ui_script->wait_rem--;
    if (s_ui_script->wait_rem == 0 && s_ui_script->trace_file) s_ui_script->pending_trace = 1;
    return 0;
  }
  if (!s_ui_script->actions || s_ui_script->pos >= s_ui_script->count) {
    s_ui_script->done = 1;
    return 1;
  }
  const ui_script_action *a = &s_ui_script->actions[s_ui_script->pos++];
  s_ui_script->last_step++;
  if (a->kind == UI_SCRIPT_WAIT) {
    int frames = a->frames > 0 ? a->frames : 1;
    s_ui_script->wait_rem = frames - 1;
    if (s_ui_script->wait_rem == 0 && s_ui_script->trace_file) s_ui_script->pending_trace = 1;
    return 0;
  }
  if (a->kind == UI_SCRIPT_KEY) dp_host_inject_ui_key_name(host, a->arg);
  else if (a->kind == UI_SCRIPT_TEXT) dp_host_inject_text(host, a->arg);
  else if (a->kind == UI_SCRIPT_PAD) dp_host_inject_ui_pad(host, a->pad);
  else if (a->kind == UI_SCRIPT_MOUSE) dp_host_inject_mouse_click(host, a->x, a->y);
  else if (a->kind == UI_SCRIPT_TOUCH) {
    int ww = 0, wh = 0;
    dp_host_window_size(host, &ww, &wh);
    const float k = dp_host_menu_scale(host);
    dp_host_inject_touch(host, 1, a->touch, ((float)a->x + 0.5f) * k / (float)ww, ((float)a->y + 0.5f) * k / (float)wh);
  }
  if (s_ui_script->trace_file) s_ui_script->pending_trace = 1;
  return 0;
}

static void write_json_str(FILE *f, const char *s) {
  if (!s) {
    fputs("null", f);
    return;
  }
  fputc('"', f);
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    unsigned char ch = *p;
    if (ch == '"' || ch == '\\') {
      fputc('\\', f);
      fputc((int)ch, f);
    } else if (ch == '\n') {
      fputs("\\n", f);
    } else if (ch == '\r') {
      fputs("\\r", f);
    } else if (ch == '\t') {
      fputs("\\t", f);
    } else if (ch < 32u) {
      fprintf(f, "\\u%04x", ch);
    } else {
      fputc((int)ch, f);
    }
  }
  fputc('"', f);
}

static const char *about_section_slug(int sec) {
  switch (sec) {
    case DP_ABOUT_SEC_DREAMPORT: return "dreamport";
    case DP_ABOUT_SEC_OWN_GAME: return "own-game";
    case DP_ABOUT_SEC_LEGAL: return "legal";
    case DP_ABOUT_SEC_RIGHTS: return "rights";
    case DP_ABOUT_SEC_PUBLISHERS: return "publishers";
    case DP_ABOUT_SEC_LABELS: return "labels";
    case DP_ABOUT_SEC_PRIVACY: return "privacy";
    case DP_ABOUT_SEC_CREDITS: return "credits";
    case DP_ABOUT_SEC_CONTACT: return "contact";
    default: return "dreamport";
  }
}

static void emit_ui_trace(
  dp_host *host,
  const launcher_theme_state *theme,
  const char *screen,
  const dp_catalog_game *ach_game,
  const dp_settings_ui *settings_ui,
  const dp_about_ui *about_ui
) {
  if (!s_ui_script || !s_ui_script->trace_file || !s_ui_script->pending_trace) return;
  FILE *f = s_ui_script->trace_file;
  if (s_trace_cat_ui && s_ui_use_profile && s_ui_profile) {
    sync_catalog_ui_look(s_trace_cat_ui, s_ui_profile, s_ui_use_profile);
    dp_catalog_ui_reclamp(s_trace_cat_ui, s_trace_cat);
  }
  dp_ui_input_mode im = dp_host_input_mode(host);
  const char *input_str = im == DP_UI_INPUT_PAD ? "pad" : (im == DP_UI_INPUT_TOUCH ? "touch" : "keys");
  const char *theme_str = (theme && theme->mode == DP_THEME_MODE_DARK) ? "dark" : "light";
  const char *motion_str = current_ui_motion() == DP_MOTION_CALM ? "calm" : "full";
  int early = (s_ui_use_profile && s_ui_profile && s_ui_profile->settings.early_dreamports) ? 1 : 0;
  dp_transition_kind tr = (s_ui_use_profile && s_ui_profile)
    ? dp_transition_parse(s_ui_profile->settings.transition, NULL)
    : DP_TRANSITION_PIXELS;

  const char *tab_str = "dreamports";
  char sys_buf[24] = "";
  char sel_kind[16] = "empty";
  char sel_id[96] = "";
  int slot_count = 1;
  int search_open = 0;
  const char *search_query = "";
  if (s_trace_cat_ui) {
    tab_str = s_trace_cat_ui->tab_idx == 1 ? "make" : "dreamports";
    search_open = s_trace_cat_ui->search_active ? 1 : 0;
    search_query = s_trace_cat_ui->search_query;
    dp_catalog_ui_describe_row(
      s_trace_cat_ui, s_trace_cat,
      sys_buf, sizeof sys_buf,
      sel_kind, sizeof sel_kind,
      sel_id, sizeof sel_id,
      &slot_count
    );
  }

  const char *game_id = NULL;
  int has_extra_idx = 0;
  int extra_idx = 0;
  int has_others_open = 0;
  int others_open = 0;
  if (strcmp(screen, "achievements") == 0 && ach_game) {
    game_id = ach_game->game_id;
  } else if ((strcmp(screen, "inspect") == 0 || strcmp(screen, "make") == 0) && s_trace_cat_ui && s_trace_cat &&
             s_trace_cat_ui->selected >= 0 && (uint32_t)s_trace_cat_ui->selected < s_trace_cat->count) {
    const dp_catalog_game *cg = &s_trace_cat->games[s_trace_cat_ui->selected];
    game_id = cg->game_id;
    if (strcmp(screen, "inspect") == 0 && cg->extra_count > 0u) {
      has_extra_idx = 1;
      extra_idx = s_trace_cat_ui->extra_sel;
    }
    if (strcmp(screen, "make") == 0 && cg->version_count > 1u) {
      has_others_open = 1;
      others_open = s_trace_cat_ui->ins_others_open ? 1 : 0;
    }
  }

  const char *about_sec = NULL;
  if (strcmp(screen, "about") == 0 && about_ui) {
    about_sec = about_section_slug(about_ui->active_sec);
  }

  fprintf(f, "{\"step\":%d", s_ui_script->last_step);
  fputs(",\"screen\":", f); write_json_str(f, screen);
  fputs(",\"input\":", f); write_json_str(f, input_str);
  fprintf(f, ",\"sound\":%s", s_menu_sounds ? "true" : "false");
  fputs(",\"theme\":", f); write_json_str(f, theme_str);
  fputs(",\"motion\":", f); write_json_str(f, motion_str);
  fprintf(f, ",\"early\":%s", early ? "true" : "false");
  fputs(",\"transition\":", f); write_json_str(f, dp_transition_id(tr));
  fputs(",\"logoPose\":", f); write_json_str(f, dp_logo_pose_id(s_logo_pose));
  fputs(",\"logoColour\":", f); write_json_str(f, dp_logo_colour_id(s_logo_colour));
  fputs(",\"tab\":", f); write_json_str(f, tab_str);
  fputs(",\"system\":", f); write_json_str(f, sys_buf[0] ? sys_buf : NULL);
  fprintf(f, ",\"searchOpen\":%s", search_open ? "true" : "false");
  fputs(",\"searchQuery\":", f); write_json_str(f, search_query);
  fputs(",\"selectedKind\":", f); write_json_str(f, sel_kind);
  fputs(",\"selectedId\":", f); write_json_str(f, sel_id[0] ? sel_id : NULL);
  fprintf(f, ",\"slotCount\":%d", slot_count);
  fputs(",\"game\":", f); write_json_str(f, game_id);
  if (has_extra_idx) fprintf(f, ",\"extraIndex\":%d", extra_idx);
  else fputs(",\"extraIndex\":null", f);
  if (has_others_open) fprintf(f, ",\"othersOpen\":%s", others_open ? "true" : "false");
  else fputs(",\"othersOpen\":null", f);
  fputs(",\"aboutSection\":", f); write_json_str(f, about_sec);
  if (strcmp(screen, "settings") == 0 && settings_ui) {
    fprintf(f, ",\"hasChoices\":%s", settings_ui->has_choices ? "true" : "false");
  } else {
    fputs(",\"hasChoices\":null", f);
  }
  fputs("}\n", f);
  fflush(f);
  s_ui_script->pending_trace = 0;
}

static void toggle_ui_menu_sounds(dp_host *host, const launcher_opts *opts) {
  if (s_menu_sounds) {
    /* Play 'off' before turning menu sounds off, matching the site's first launcher toggleSound(). */
    play_ui_sound(host, 1, opts, DP_UI_SND_OFF);
    s_menu_sounds = 0;
  } else {
    s_menu_sounds = 1;
    play_ui_sound(host, 1, opts, DP_UI_SND_ON);
  }
  if (s_ui_use_profile && s_ui_profile) {
    s_ui_profile->settings.menu_sounds = s_menu_sounds;
    char serr[256];
    (void)dp_profile_save_settings(s_ui_profile, serr, sizeof serr);
  }
}

static int parse_kv(const char *arg, kv_arg *out) {
  const char *eq = strchr(arg, '=');
  if (!eq || eq == arg) return 0;
  size_t klen = (size_t)(eq - arg);
  size_t vlen = strlen(eq + 1);
  if (klen >= sizeof out->key || vlen >= sizeof out->val) return 0;
  memcpy(out->key, arg, klen);
  out->key[klen] = '\0';
  memcpy(out->val, eq + 1, vlen + 1);
  return 1;
}

static void put32(FILE *out, uint32_t v) {
  uint8_t b[4] = {
    (uint8_t)(v & 0xFFu),
    (uint8_t)((v >> 8) & 0xFFu),
    (uint8_t)((v >> 16) & 0xFFu),
    (uint8_t)(v >> 24),
  };
  fwrite(b, 1, 4, out);
}

/* what a picture just shown looks like: as the graphics card drew it, when it did */
static void write_frame_pixels(FILE *out, dp_host *host, const dp_frame *frame) {
  put32(out, (uint32_t)frame->width);
  put32(out, (uint32_t)frame->height);
  int stride = frame->stride_pixels > 0 ? frame->stride_pixels : frame->width;
  const uint32_t *pixels = frame->pixels;
  uint32_t *drawn = NULL;
  if (dp_canvas_on(pixels)) {
    drawn = (uint32_t *)malloc((size_t)frame->width * (size_t)frame->height * sizeof(uint32_t));
    if (drawn && dp_host_menu_pixels(host, drawn, frame->width, frame->height)) {
      pixels = drawn;
      stride = frame->width;
    } else {
      dp_canvas_settle(pixels);
    }
  }
  /* a row at a time: a scripted run writes hundreds of megabytes of these */
  uint8_t *bytes = (uint8_t *)malloc((size_t)frame->width * 4u);
  for (int y = 0; y < frame->height; y++) {
    const uint32_t *row = pixels + (size_t)y * (size_t)stride;
    if (!bytes) {
      for (int x = 0; x < frame->width; x++) put32(out, row[x]);
      continue;
    }
    for (int x = 0; x < frame->width; x++) {
      for (int k = 0; k < 4; k++) bytes[x * 4 + k] = (uint8_t)(row[x] >> (8 * k));
    }
    fwrite(bytes, 4u, (size_t)frame->width, out);
  }
  free(bytes);
  free(drawn);
}

static long long floor_of(double v) {
  long long n = (long long)v;
  return (double)n > v ? n - 1 : n;
}

static void write_sound_samples(FILE *out, const float *left, const float *right, int count) {
  for (int i = 0; i < count; i++) {
    int l = (int)floor_of((double)left[i] * 512.0 + 0.5);
    int r = (int)floor_of((double)right[i] * 512.0 + 0.5);
    uint8_t b[4] = {
      (uint8_t)(l & 0xFF), (uint8_t)((l >> 8) & 0xFF),
      (uint8_t)(r & 0xFF), (uint8_t)((r >> 8) & 0xFF),
    };
    fwrite(b, 1, 4, out);
  }
}

static int read_button_line(FILE *f, button_line *out) {
  char line[256];
  while (fgets(line, sizeof line, f)) {
    unsigned long held = 0;
    int x = 0, y = 0;
    int n = sscanf(line, "%lu %d %d", &held, &x, &y);
    if (n < 1) continue;
    out->buttons = (uint32_t)held;
    out->touch_x = (int32_t)x;
    out->touch_y = (int32_t)y;
    out->touch_down = n == 3 ? 1 : 0;
    return 1;
  }
  return 0;
}

static void usage(const char *prog) {
  fprintf(
    stderr,
    "Usage: %s [<module.so> [<copy>...]] [--modules-dir <dir>] [--entries-dir <dir>]\n"
    "          [--open <place>] [--media-dir <dir>] [--profile <dir>] [--console <id>]\n"
    "          [--save <path>] [--start-point <words>] [--optional <slot>=<path>]\n"
    "          [--extra <id>=0|1] [--copies-store <path>] [--setup] [--controls]\n"
    "          [--achievements] [--settings] [--viewer] [--viewer-info]\n"
    "          [--remember | --no-remember] [--forget-copies] [--achievements-store <path>]\n"
    "          [--export-profile <file>] [--import-profile <file>]\n"
    "          [--server-url <url>] [--sync] [--sign-out] [--sync-enable | --sync-disable]\n"
    "          [--get-games] [--install-game <id>] [--update-launcher] [--version]\n"
    "          [--source <url-or-folder>]... [--releases-url <url>] [--dump-downloads <path>]\n"
    "          [--allow-unsigned] [--trust-pubkey <64-hex>] [--same-process]\n"
    "          [--save-report <reason> <path>] [--send-report <reason>]\n"
    "          [--drop <path>] [--ui-keys <seq>] [--ui-script <path>] [--trace-ui <path>] [--view-motion]\n"
    "          [--capture-keys <list>]\n"
    "          [--dump-catalog <path>] [--dump-setup <path>] [--dump-controls <path>]\n"
    "          [--dump-achievements <path>] [--dump-settings <path>] [--dump-pause <path>]\n"
    "          [--dump-stopped <path>] [--stop-at <frame>]\n"
    "          [--dump-report <path>] [--dump-viewer <path>]\n"
    "          [--hold-key <id>] [--hold-pad <id>] [--scale <n>] [--integer-scale]\n"
    "          [--display-scale 1x|2x|3x|4x|auto|fit]\n"
    "          [--theme system|light|dark] [--system-theme light|dark]\n"
    "          [--gpu auto|sdl3|gles2|software] [--draw-menus auto|processor|card]\n"
    "          [--touch-controls auto|on|off]\n"
    "          [--touch-opacity <20..100>] [--window-size <WxH>] [--ui-size <WxH>]\n"
    "          [--ui-scale <1..8>] [--input-mode keys|pad|touch]\n"
    "          [--volume <0..2>] [--mute] [--headless] [--frames <n>]\n"
    "          [--buttons <path>] [--dump <path>] [--dump-sound <path>]\n",
    prog ? prog : "dreamports-launcher"
  );
}

static uint32_t parse_script_key(char c) {
  switch (c) {
    case 'U': case 'u': return DP_UI_UP;
    case 'D': case 'd': return DP_UI_DOWN;
    case 'L': case 'l': return DP_UI_LEFT;
    case 'R': case 'r': return DP_UI_RIGHT;
    case 'A': case 'a': return DP_UI_ACTIVATE;
    case 'S': case 's': return DP_UI_SECONDARY;
    case 'P': case 'p': return DP_UI_PLAY;
    case 'B': case 'b': return DP_UI_BACK;
    case 'T': case 't': return DP_UI_NEXT_PANE;
    case 'M': case 'm': return DP_UI_THEME;
    case 'Y': case 'y': return DP_UI_TROPHIES;
    case 'G': case 'g': return DP_UI_SETTINGS;
    case 'F': case 'f': return DP_UI_REPORT;
    case 'V': case 'v': return DP_UI_VIEWER;
    case 'Q': case 'q': return DP_UI_PREV_PART;
    case 'E': case 'e': return DP_UI_NEXT_PART;
    case 'Z': case 'z': return DP_UI_ZOOM;
    case '[': return DP_UI_PAGE_PREV;
    case ']': return DP_UI_PAGE_NEXT;
    case '/': return DP_UI_SEARCH;
    case 'I': case 'i': return DP_UI_GET_GAMES;
    case 'O': case 'o': return DP_UI_ABOUT;
    case 'K': case 'k': return DP_UI_PROFILE;
    default: return 0u;
  }
}

static void theme_state_refresh(launcher_theme_state *t) {
  if (!t) return;
  t->mode = dp_theme_resolve(t->pref, t->sys_theme);
}

static void theme_state_sync_from_host(
  launcher_theme_state *t,
  dp_host *host,
  const dp_host_events *ev
) {
  if (!t) return;
  if (!t->sys_override && host) {
    dp_system_theme next_sys = ev ? ev->system_theme : dp_host_system_theme(host);
    if (next_sys != t->sys_theme || (ev && ev->system_theme_changed)) {
      t->sys_theme = next_sys;
      theme_state_refresh(t);
      dp_host_set_clear_color(host, dp_theme_palette_for(t->mode)->page);
    }
  } else {
    theme_state_refresh(t);
    if (host) dp_host_set_clear_color(host, dp_theme_palette_for(t->mode)->page);
  }
}

static void theme_state_set_pref(
  launcher_theme_state *t,
  dp_host *host,
  dp_theme_pref pref
) {
  if (!t) return;
  t->pref = pref;
  theme_state_refresh(t);
  if (host) dp_host_set_clear_color(host, dp_theme_palette_for(t->mode)->page);
  if (t->use_profile && t->profile) {
    snprintf(t->profile->settings.theme, sizeof t->profile->settings.theme, "%.15s", dp_theme_pref_id(t->pref));
    char perr[256];
    (void)dp_profile_save_settings(t->profile, perr, sizeof perr);
  }
}

static void theme_state_cycle(
  launcher_theme_state *t,
  dp_host *host,
  char *out_note,
  size_t out_note_sz
) {
  if (!t) return;
  theme_state_set_pref(t, host, dp_theme_pref_next(t->pref));
  if (out_note && out_note_sz > 0u) {
    if (t->pref == DP_THEME_SYSTEM) {
      snprintf(out_note, out_note_sz, "Theme: System (%s)",
               t->mode == DP_THEME_MODE_DARK ? "Dark" : "Light");
    } else {
      snprintf(out_note, out_note_sz, "Theme: %s", dp_theme_pref_label(t->pref));
    }
  }
}

typedef struct copies_add_job {
  dp_bg_mutex mu;
  volatile int cancel_flag;
  dp_copies_state work_copies;
  char **paths;
  int path_count;
  char preferred_slot[128];
  int has_preferred;
  int persist;
  uint64_t done_bytes;
  uint64_t total_bytes;
  char label[128];
  char note[256];
  int added;
  int done;
  int canceled;
} copies_add_job;

static void copies_add_job_destroy(copies_add_job *job) {
  if (!job) return;
  if (job->paths) {
    for (int i = 0; i < job->path_count; i++) free(job->paths[i]);
    free(job->paths);
  }
  dp_bg_mutex_destroy(&job->mu);
  free(job);
}

static void copies_add_progress_cb(uint64_t done_bytes, uint64_t total_bytes, void *userdata) {
  copies_add_job *job = (copies_add_job *)userdata;
  if (!job) return;
  dp_bg_mutex_lock(&job->mu);
  job->done_bytes = done_bytes;
  job->total_bytes = total_bytes;
  dp_bg_mutex_unlock(&job->mu);
}

static void copies_add_job_run(void *arg) {
  copies_add_job *job = (copies_add_job *)arg;
  int added = dp_copies_add_files_ex(
    &job->work_copies,
    (const char *const *)job->paths,
    job->path_count,
    job->has_preferred ? job->preferred_slot : NULL,
    job->persist,
    &job->cancel_flag,
    copies_add_progress_cb,
    job,
    job->note,
    sizeof job->note
  );
  dp_bg_mutex_lock(&job->mu);
  job->added = added;
  job->done = 1;
  int free_here = job->canceled;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) copies_add_job_destroy(job);
}

static copies_add_job *copies_add_job_start(
  const dp_copies_state *copies,
  const char *const *paths,
  int path_count,
  const char *preferred_slot,
  int persist
) {
  if (!copies || !paths || path_count <= 0) return NULL;
  copies_add_job *job = (copies_add_job *)calloc(1u, sizeof *job);
  if (!job) return NULL;
  if (!dp_bg_mutex_init(&job->mu)) {
    free(job);
    return NULL;
  }
  job->work_copies = *copies;
  job->persist = persist;
  if (preferred_slot && preferred_slot[0]) {
    snprintf(job->preferred_slot, sizeof job->preferred_slot, "%s", preferred_slot);
    job->has_preferred = 1;
  }
  job->paths = (char **)calloc((size_t)path_count, sizeof(char *));
  if (!job->paths) {
    copies_add_job_destroy(job);
    return NULL;
  }
  for (int i = 0; i < path_count; i++) {
    const char *p = paths[i] ? paths[i] : "";
    size_t len = strlen(p);
    job->paths[i] = (char *)malloc(len + 1u);
    if (!job->paths[i]) {
      job->path_count = i;
      copies_add_job_destroy(job);
      return NULL;
    }
    memcpy(job->paths[i], p, len + 1u);
    job->path_count = i + 1;
  }
  snprintf(job->label, sizeof job->label, "Verifying %.96s", extract_basename(paths[0]));
  if (!dp_bg_spawn(copies_add_job_run, job)) {
    copies_add_job_destroy(job);
    return NULL;
  }
  return job;
}

static void copies_add_job_cancel(copies_add_job *job) {
  if (!job) return;
  job->cancel_flag = 1;
  dp_bg_mutex_lock(&job->mu);
  int free_here = job->done;
  if (!free_here) job->canceled = 1;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) copies_add_job_destroy(job);
}

typedef struct profile_archive_job {
  dp_bg_mutex mu;
  int is_import;
  dp_profile profile;
  char path[4096];
  dp_profile_archive_summary sum;
  char note[256];
  int ok;
  int done;
  int canceled;
} profile_archive_job;

static void profile_archive_job_destroy(profile_archive_job *job) {
  if (!job) return;
  dp_bg_mutex_destroy(&job->mu);
  free(job);
}

static void profile_archive_job_run(void *arg) {
  profile_archive_job *job = (profile_archive_job *)arg;
  int ok = 0;
  if (job->is_import) {
    ok = dp_profile_import(&job->profile, job->path, &job->sum, job->note, sizeof job->note);
  } else {
    ok = dp_profile_export(&job->profile, job->path, &job->sum, job->note, sizeof job->note);
  }
  dp_bg_mutex_lock(&job->mu);
  job->ok = ok;
  job->done = 1;
  int free_here = job->canceled;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) profile_archive_job_destroy(job);
}

static profile_archive_job *profile_archive_job_start(
  int is_import,
  const dp_profile *profile,
  const char *path
) {
  if (!profile || !path || !path[0]) return NULL;
  profile_archive_job *job = (profile_archive_job *)calloc(1u, sizeof *job);
  if (!job) return NULL;
  if (!dp_bg_mutex_init(&job->mu)) {
    free(job);
    return NULL;
  }
  job->is_import = is_import ? 1 : 0;
  job->profile = *profile;
  snprintf(job->path, sizeof job->path, "%s", path);
  if (!dp_bg_spawn(profile_archive_job_run, job)) {
    profile_archive_job_destroy(job);
    return NULL;
  }
  return job;
}

static void profile_archive_job_cancel(profile_archive_job *job) {
  if (!job) return;
  dp_bg_mutex_lock(&job->mu);
  int free_here = job->done;
  if (!free_here) job->canceled = 1;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) profile_archive_job_destroy(job);
}

static int run_setup_screen(
  dp_host *host,
  dp_copies_state *copies,
  launcher_theme_state *theme,
  const char *const *drop_paths,
  int drop_count,
  const char *ui_keys_script,
  size_t *io_script_pos,
  FILE *dump_setup_file,
  int native_ui,
  const dp_frame *underlay,
  int replace,
  int opened_by_key,
  int *io_focus,
  int *io_scroll,
  dp_frame *out_last_frame,
  uint32_t **out_last_pixels,
  int *out_extras_dirty,
  int *out_window_closed
) {
  if (out_window_closed) *out_window_closed = 0;
  if (out_last_frame) memset(out_last_frame, 0, sizeof *out_last_frame);
  if (out_last_pixels) *out_last_pixels = NULL;
  dp_setup_ui *ui = (dp_setup_ui *)malloc(sizeof *ui);
  if (!ui) return -1;
  dp_setup_ui_init(ui, copies);
  theme_state_sync_from_host(theme, host, NULL);
  if (theme) dp_setup_ui_set_theme(ui, theme->pref, theme->mode);
  if (interactive_keyed_open(s_ui_opts, opened_by_key)) dp_setup_ui_set_keyed(ui, 1);

  int animate_view = (underlay && underlay->pixels && views_move(s_ui_opts, ui_keys_script != NULL)) ? 1 : 0;
  if (animate_view) {
    dp_setup_ui_begin_open(ui, underlay->pixels, underlay->width, underlay->height, current_ui_motion());
  }
  if (!animate_view && replace && views_move(s_ui_opts, ui_keys_script != NULL)) {
    dp_setup_ui_begin_replace(ui, current_ui_motion());
  }

  char missing_note[256];
  dp_copies_disabled_extras_summary(copies, NULL, missing_note, sizeof missing_note);
  if (missing_note[0]) {
    char msg[256];
    snprintf(msg, sizeof msg, "Off without optional copy: %.220s", missing_note);
    dp_setup_ui_set_note(ui, msg, 0);
  }

  if (drop_paths && drop_count > 0) {
    char dnote[256];
    int added = dp_copies_add_files(copies, drop_paths, drop_count, NULL, copies->remember, dnote, sizeof dnote);
    dp_setup_ui_init(ui, copies);
    if (theme) dp_setup_ui_set_theme(ui, theme->pref, theme->mode);
    if (interactive_keyed_open(s_ui_opts, opened_by_key)) dp_setup_ui_set_keyed(ui, 1);
    if (dnote[0]) dp_setup_ui_set_note(ui, dnote, added == 0);
  }

  if (io_focus && *io_focus >= 0) {
    ui->focus = *io_focus;
  }
  if (io_scroll && *io_scroll > 0) {
    ui->scroll_top = *io_scroll;
    ui->scroll_vis = (double)ui->scroll_top;
    ui->scroll_last_top = ui->scroll_top;
  }

  size_t script_len = ui_keys_script ? strlen(ui_keys_script) : 0u;
  int async_io = (!s_ui_opts || (!s_ui_opts->headless && !opts_script_active(s_ui_opts))) && !ui_keys_script ? 1 : 0;
  copies_add_job *copy_job = NULL;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  float wheel_rem = 0.0f;
  int prev_mx = -32000, prev_my = -32000;
  int prev_w = 0, prev_h = 0, prev_pad = -1, prev_imode = -1;
  uint32_t settle_ms = 260u;
  int need_first_draw = 1;
  int result = 0;

  for (;;) {
    int state_changed = need_first_draw;
    need_first_draw = 0;

    if (copy_job) {
      dp_bg_mutex_lock(&copy_job->mu);
      int done = copy_job->done;
      uint64_t jdone = copy_job->done_bytes;
      uint64_t jtot = copy_job->total_bytes;
      dp_bg_mutex_unlock(&copy_job->mu);
      if (done) {
        dp_setup_ui_set_progress(ui, 0, 0, 0u, 0u, NULL);
        if (copy_job->cancel_flag) {
          dp_setup_ui_set_note(ui, "Copy verification cancelled.", 0);
          play_ui_sound(host, s_menu_sounds, s_ui_opts, DP_UI_SND_CLOSE);
        } else {
          *copies = copy_job->work_copies;
          if (copy_job->note[0]) dp_setup_ui_set_note(ui, copy_job->note, copy_job->added == 0);
          play_ui_sound(host, s_menu_sounds, s_ui_opts, copy_job->added > 0 ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
        }
        copies_add_job_destroy(copy_job);
        copy_job = NULL;
        state_changed = 1;
      } else {
        int pct = (jtot > 0u) ? (int)((jdone * 100u) / jtot) : -1;
        if (pct > 100) pct = 100;
        dp_setup_ui_set_progress(ui, 1, pct, jdone, jtot, copy_job->label);
        state_changed = 1;
      }
    }

    if (ui_script_before_poll(host)) {
      result = 0;
      break;
    }
    dp_host_events ev;
    poll_panel(host, &ev, 0);
    if (host_events_active(&ev, &prev_mx, &prev_my)) state_changed = 1;
    theme_state_sync_from_host(theme, host, &ev);
    if (theme) dp_setup_ui_set_theme(ui, theme->pref, theme->mode);
    dp_ui_input_mode cur_imode = dp_host_input_mode(host);
    int cur_pad = dp_host_gamepad_connected(host);
    if ((int)cur_imode != prev_imode || cur_pad != prev_pad) {
      prev_imode = (int)cur_imode;
      prev_pad = cur_pad;
      state_changed = 1;
    }
    dp_setup_ui_set_input_mode(ui, cur_imode);
    dp_setup_ui_set_mouse_down(ui, ev.mouse_down);
    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      result = 0;
      break;
    }

    if (ev.drop_ready) {
      state_changed = 1;
      int dc = dp_host_dropped_count(host);
      if (dc > 0) {
        const char **arr = (const char **)calloc((size_t)dc, sizeof(const char *));
        if (arr) {
          for (int i = 0; i < dc; i++) arr[i] = dp_host_dropped_path(host, i);
          if (async_io && !copy_job) {
            copy_job = copies_add_job_start(copies, arr, dc, NULL, copies->remember);
            if (copy_job) {
              dp_setup_ui_set_progress(ui, 1, -1, 0u, 0u, copy_job->label);
              dp_setup_ui_set_note(ui, "Verifying copy file...", 0);
              play_ui_sound(host, s_menu_sounds, s_ui_opts, DP_UI_SND_TICK);
            }
          }
          if (!copy_job) {
            if (async_io) {
              dp_setup_ui_set_note(ui, "Verification is already in progress.", 0);
            } else {
              char dnote[256];
              int added = dp_copies_add_files(copies, arr, dc, NULL, copies->remember, dnote, sizeof dnote);
              if (dnote[0]) dp_setup_ui_set_note(ui, dnote, added == 0);
              play_ui_sound(host, s_menu_sounds, s_ui_opts, added > 0 ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
            }
          }
          free(arr);
        }
      }
      dp_host_clear_drops(host);
    }

    if (ev.dialog_done) {
      state_changed = 1;
      if (ev.dialog_error) {
        const char *derr = dp_host_last_dialog_error(host);
        dp_setup_ui_set_note(ui, (derr && derr[0]) ? derr : "Could not open file picker.", 1);
        play_ui_sound(host, s_menu_sounds, s_ui_opts, DP_UI_SND_EMPTY);
      } else if (!ev.dialog_canceled) {
        int dc = dp_host_dialog_count(host);
        if (dc > 0) {
          const char **arr = (const char **)calloc((size_t)dc, sizeof(const char *));
          if (arr) {
            for (int i = 0; i < dc; i++) arr[i] = dp_host_dialog_path(host, i);
            const char *pref = (ev.dialog_tag >= 0 && (uint32_t)ev.dialog_tag < copies->slot_count)
              ? copies->slots[ev.dialog_tag].id
              : NULL;
            if (async_io && !copy_job) {
              copy_job = copies_add_job_start(copies, arr, dc, pref, copies->remember);
              if (copy_job) {
                dp_setup_ui_set_progress(ui, 1, -1, 0u, 0u, copy_job->label);
                dp_setup_ui_set_note(ui, "Verifying copy file...", 0);
                play_ui_sound(host, s_menu_sounds, s_ui_opts, DP_UI_SND_TICK);
              }
            }
            if (!copy_job) {
              if (async_io) {
                dp_setup_ui_set_note(ui, "Verification is already in progress.", 0);
              } else {
                char dnote[256];
                int added = dp_copies_add_files(copies, arr, dc, pref, copies->remember, dnote, sizeof dnote);
                if (dnote[0]) dp_setup_ui_set_note(ui, dnote, added == 0);
                play_ui_sound(host, s_menu_sounds, s_ui_opts, added > 0 ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
              }
            }
            free(arr);
          }
        }
      }
      dp_host_clear_dialog(host);
    }

    uint32_t keys = ev.ui_keys;
    if (script_len > 0u && io_script_pos) {
      if (*io_script_pos < script_len) {
        keys |= parse_script_key(ui_keys_script[(*io_script_pos)++]);
      } else {
        result = 0;
        break;
      }
    }

    if (native_ui) {
      int ww = DP_SETUP_WIDTH, wh = DP_SETUP_HEIGHT;
      dp_host_menu_size(host, &ww, &wh);
      if (ww != prev_w || wh != prev_h) {
        prev_w = ww;
        prev_h = wh;
        state_changed = 1;
      }
      dp_setup_ui_set_viewport(ui, ww, wh);
    }
    {
      int wnotches = 0, wpx = 0;
      consume_wheel_y_px(&ev, &wheel_rem, &wnotches, &wpx);
      if (wnotches != 0) (void)dp_setup_ui_scroll_wheel(ui, wnotches);
      if (wpx != 0) (void)dp_setup_ui_scroll_pixels(ui, wpx);
    }
    if (ev.pad_scroll_y != 0) (void)dp_setup_ui_scroll_pixels(ui, scale_pad_scroll_px(ev.pad_scroll_y, dt_ms));
    if (ev.finger.scroll_y != 0) finger_moved(host, &ev, dp_setup_ui_scroll_pixels(ui, ev.finger.scroll_y));

    int pick_slot = -1;
    int act = dp_setup_ui_step_input(ui, copies, keys, ev.mouse_x, ev.mouse_y, ev.mouse_clicked, &pick_slot);
    if (act != DP_SETUP_ACT_NONE) state_changed = 1;
    int ui_snd = dp_setup_ui_take_sound(ui);
    if (act == DP_SETUP_ACT_CANCEL) {
      if (copy_job) {
        copy_job->cancel_flag = 1;
        dp_setup_ui_set_note(ui, "Cancelling verification...", 0);
        play_ui_sound(host, s_menu_sounds, s_ui_opts, DP_UI_SND_CLOSE);
      }
    } else if (act == DP_SETUP_ACT_THEME && theme) {
      char tnote[128];
      theme_state_cycle(theme, host, tnote, sizeof tnote);
      dp_setup_ui_set_theme(ui, theme->pref, theme->mode);
      dp_setup_ui_set_note(ui, tnote, 0);
      play_ui_sound(host, s_menu_sounds, s_ui_opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_TICK);
    } else if (act == DP_SETUP_ACT_SOUND) {
      toggle_ui_menu_sounds(host, s_ui_opts);
      dp_setup_ui_set_note(ui, s_menu_sounds ? "Menu sounds: On" : "Menu sounds: Off", 0);
    } else if (act == DP_SETUP_ACT_PLAY || act == DP_SETUP_ACT_CONTROLS || act == DP_SETUP_ACT_VIEWER ||
               act == DP_SETUP_ACT_PICK_FILE) {
      play_ui_sound(host, s_menu_sounds, s_ui_opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_OPEN);
    } else if (act == DP_SETUP_ACT_QUIT) {
      play_ui_sound(host, s_menu_sounds, s_ui_opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_CLOSE);
      if (animate_view) dp_setup_ui_begin_close(ui, current_ui_motion());
    } else if (ui_snd >= 0) {
      play_ui_sound(host, s_menu_sounds, s_ui_opts, ui_snd);
    }

    if (state_changed) settle_ms = 260u;
    int can_idle = (async_io && !dump_setup_file && !copy_job && settle_ms == 0u &&
                    !dp_setup_ui_is_animating(ui) && !ev.mouse_down && !ev.finger.down &&
                    act == DP_SETUP_ACT_NONE) ? 1 : 0;
    if (can_idle) {
      (void)dp_host_wait_event_timeout(host, 250);
      last_frame_ns = dp_host_now_ns();
      dt_ms = 16u;
      continue;
    }

    uint32_t tick_dt = ui_keys_script ? 16u : dt_ms;
    dp_setup_ui_tick(ui, tick_dt);
    dp_setup_ui_set_bar(ui, s_logo_pose, s_logo_colour, s_menu_sounds, cur_pad);
    dp_frame frame;
    dp_setup_ui_render(ui, copies, ev.drag_hover, &frame);
    if (!ui_present(host, &frame, tick_dt)) {
      result = -1;
      break;
    }
    if (dump_setup_file) write_frame_pixels(dump_setup_file, host, &frame);
    if (settle_ms > tick_dt) settle_ms -= tick_dt;
    else settle_ms = 0u;

    if (act == DP_SETUP_ACT_PLAY) {
      if (out_last_frame && out_last_pixels) (void)snapshot_frame_copy(&frame, out_last_pixels, out_last_frame);
      result = 1;
      break;
    }
    if (act == DP_SETUP_ACT_CONTROLS) {
      result = 2;
      break;
    }
    if (act == DP_SETUP_ACT_VIEWER) {
      result = 3;
      break;
    }
    if ((!animate_view && act == DP_SETUP_ACT_QUIT) || dp_setup_ui_close_done(ui)) {
      result = 0;
      break;
    }
    if (act == DP_SETUP_ACT_PICK_FILE && !copy_job && pick_slot >= 0 && (uint32_t)pick_slot < copies->slot_count) {
      const char *ext = copies->info ? copies->info->copies[pick_slot].extensions : NULL;
      int allow_many = copies->slot_count > 1u || copies->slots[pick_slot].kind == DP_COPY_DISC;
      dp_host_open_file_dialog(host, copies->slots[pick_slot].label, ext, allow_many, pick_slot);
    }

    if (!ui_keys_script) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  copies_add_job_cancel(copy_job);
  if (io_focus) *io_focus = ui->focus;
  if (io_scroll) *io_scroll = ui->scroll_top;
  if (out_extras_dirty) *out_extras_dirty = ui->extras_dirty;
  dp_setup_ui_free(ui);
  free(ui);
  return result;
}

static int parse_capture_list(const char *spec, capture_step *steps, int max_steps) {
  if (!spec || !spec[0] || !steps || max_steps <= 0) return 0;
  int count = 0;
  const char *p = spec;
  while (*p && count < max_steps) {
    const char *comma = strchr(p, ',');
    size_t len = comma ? (size_t)(comma - p) : strlen(p);
    char tok[128];
    if (len >= sizeof tok) len = sizeof tok - 1u;
    memcpy(tok, p, len);
    tok[len] = '\0';

    capture_step st;
    st.key = DP_KEY_NONE;
    st.pad = DP_PAD_NONE;
    if (strncmp(tok, "key:", 4) == 0) {
      st.key = dp_key_from_id(tok + 4);
    } else if (strncmp(tok, "pad:", 4) == 0) {
      st.pad = dp_pad_from_id(tok + 4);
    } else if (tok[0]) {
      st.key = dp_key_from_id(tok);
      if (st.key == DP_KEY_NONE) st.pad = dp_pad_from_id(tok);
    }
    if (st.key != DP_KEY_NONE || st.pad != DP_PAD_NONE) {
      steps[count++] = st;
    }
    if (!comma) break;
    p = comma + 1;
  }
  return count;
}

static int opts_has_ui_dump(const launcher_opts *opts) {
  if (!opts) return 0;
  return (opts->dump_catalog_path || opts->dump_setup_path || opts->dump_controls_path ||
          opts->dump_achievements_path || opts->dump_settings_path || opts->dump_pause_path ||
          opts->dump_stopped_path ||
          opts->dump_report_path || opts->dump_viewer_path || opts->dump_downloads_path) ? 1 : 0;
}

/*
 * Whether the launcher's own screens draw at the window's full size. A window does; a headless run or
 * a dump keeps the 640x400 fallback the older tests read, unless --ui-size asks for the full-size
 * drawing of a window of that size with no window opened.
 */
static int opts_native_ui(const launcher_opts *opts, int has_dump) {
  if (!opts) return 0;
  if (opts->ui_native) return 1;
  return (!opts->headless && !has_dump) ? 1 : 0;
}

/* Keeps how the window stands, for the next start. */
static void keep_window_place(const dp_window_place *place, void *userdata) {
  (void)dp_profile_save_window((const dp_profile *)userdata, place);
}

/*
 * Opens the launcher's window, for whatever it shows first, as `cfg` says and where it was left the last time. A run
 * with no window, or without a profile's folder, neither knows nor keeps that.
 */
static dp_host *open_window(dp_host_config *cfg, const launcher_opts *opts, char *err, size_t err_size) {
  int kept = s_ui_use_profile && s_ui_profile && !opts->headless && dp_host_can_fullscreen();
  cfg->ui_scale = opts->ui_scale;
  if (kept) (void)dp_profile_load_window(s_ui_profile, &cfg->place);
  if (opts) cfg->menu_drawing = opts->menu_drawing;
  dp_host *host = dp_host_open(cfg, err, err_size);
  if (host) {
    apply_host_global_prefs(host, s_ui_profile, s_ui_use_profile);
    if (kept) dp_host_set_window_hook(host, keep_window_place, s_ui_profile);
  }
  return host;
}

static void menu_host_config_for(
  dp_host *host,
  const launcher_opts *opts,
  const launcher_theme_state *theme,
  const char *title,
  dp_host_config *out
) {
  memset(out, 0, sizeof *out);
  out->title = (title && title[0]) ? title : "Dreamports";
  out->screen_width = DP_CONTROLS_WIDTH;
  out->screen_height = DP_CONTROLS_HEIGHT;
  out->window_scale = opts->window_scale;
  out->integer_scale = opts->integer_scale;
  out->sound_rate = 48000.0;
  out->headless = opts->headless;
  out->headless_win_w = opts->headless_win_w;
  out->headless_win_h = opts->headless_win_h;
  out->native_ui = opts_native_ui(opts, opts_has_ui_dump(opts));
  if (out->native_ui && host) {
    int mw = 0, mh = 0;
    dp_host_menu_size(host, &mw, &mh);
    if (mw > 0 && mh > 0) {
      out->screen_width = mw;
      out->screen_height = mh;
    }
  }
  out->clear_rgba = theme ? dp_theme_palette_for(theme->mode)->page : dp_theme_palette_for(DP_THEME_MODE_LIGHT)->page;
}

static void menu_host_config(
  const launcher_opts *opts,
  const launcher_theme_state *theme,
  const char *title,
  dp_host_config *out
) {
  menu_host_config_for(NULL, opts, theme, title, out);
}

static int run_touch_layout_editor(
  dp_host *host,
  const char *console_id,
  const dp_frame *bg_game_frame,
  int game_w,
  int game_h,
  dp_profile *profile,
  int use_profile,
  launcher_theme_state *theme,
  const launcher_opts *opts,
  dp_touch_custom_layout *io_custom,
  int *out_saved,
  int *out_window_closed
) {
  if (out_saved) *out_saved = 0;
  if (out_window_closed) *out_window_closed = 0;
  if (!host) return -1;

  const char *cid = (console_id && console_id[0]) ? console_id : "gba";
  dp_touch_custom_layout initial;
  dp_touch_custom_layout_reset(&initial);
  if (io_custom) {
    initial = *io_custom;
  } else if (use_profile && profile) {
    dp_touch_layout_prefs prefs;
    char lerr[256];
    if (dp_profile_load_touch_layout(profile, cid, &prefs, lerr, sizeof lerr)) {
      touch_prefs_to_custom(&prefs, &initial);
    }
  }

  dp_host_config mcfg;
  menu_host_config_for(host, opts, theme, "Touch layout - Dreamports", &mcfg);
  mcfg.native_ui = 1;
  char err[512];
  if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }

  dp_touch_editor *ed = (dp_touch_editor *)calloc(1u, sizeof *ed);
  dp_touch_ui *tui = (dp_touch_ui *)calloc(1u, sizeof *tui);
  if (!ed || !tui) {
    free(ed);
    free(tui);
    return -1;
  }
  dp_touch_editor_init(ed, &initial);
  dp_touch_ui_init(tui, opts ? opts->touch_opacity : DP_TOUCH_OPACITY_DEFAULT);
  dp_touch_ui_set_console(tui, cid);

  uint32_t *rgba = NULL;
  size_t rgba_cap = 0u;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  int prev_mouse_down = 0;
  int prev_finger_down = 0;
  int gw = game_w > 0 ? game_w : 240;
  int gh = game_h > 0 ? game_h : 160;
  int result = 0;

  for (;;) {
    if (ui_script_before_poll(host)) {
      result = 0;
      break;
    }
    dp_host_events ev;
    dp_host_poll(host, &ev);
    dp_ui_set_pad_style(effective_pad_style(ev.pad_style));
    dp_host_hold_finger(host);
    theme_state_sync_from_host(theme, host, &ev);
    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      result = 0;
      break;
    }

    int win_w = 0, win_h = 0;
    dp_host_window_size(host, &win_w, &win_h);
    if (win_w < 160) win_w = 640;
    if (win_h < 120) win_h = 400;
    float sstep = dp_host_screen_step(host);
    dp_touch_safe_area safe;
    memset(&safe, 0, sizeof safe);
    dp_touch_layout layout;
    dp_touch_ui_compute_layout_custom(win_w, win_h, sstep, &safe, gw, gh, 1, cid, &ed->draft, &layout);
    dp_touch_editor_set_safe(ed, &safe);

    float mscale = dp_host_menu_scale(host);
    if (!(mscale > 0.0f)) mscale = 1.0f;
    dp_touch_ed_action act = DP_TOUCH_ED_ACT_NONE;
    if (ev.finger.down || prev_finger_down) {
      float fx = (float)ev.finger.x * mscale;
      float fy = (float)ev.finger.y * mscale;
      dp_touch_event_kind fk = ev.finger.down ? (ev.finger.landed ? DP_TOUCH_DOWN : DP_TOUCH_MOVE) : DP_TOUCH_UP;
      act = dp_touch_editor_pointer(ed, &layout, &safe, 1u, fx, fy, fk);
      prev_finger_down = ev.finger.down ? 1 : 0;
    } else if (ev.mouse_down || prev_mouse_down || ev.mouse_clicked) {
      float mx = (float)ev.mouse_x * mscale;
      float my = (float)ev.mouse_y * mscale;
      if (!prev_mouse_down && (ev.mouse_down || ev.mouse_clicked)) {
        act = dp_touch_editor_pointer(ed, &layout, &safe, 2u, mx, my, DP_TOUCH_DOWN);
        if (ev.mouse_clicked && !ev.mouse_down && act == DP_TOUCH_ED_ACT_NONE) {
          act = dp_touch_editor_pointer(ed, &layout, &safe, 2u, mx, my, DP_TOUCH_UP);
        }
      } else if (ev.mouse_down) {
        act = dp_touch_editor_pointer(ed, &layout, &safe, 2u, mx, my, DP_TOUCH_MOVE);
      } else {
        act = dp_touch_editor_pointer(ed, &layout, &safe, 2u, mx, my, DP_TOUCH_UP);
      }
      prev_mouse_down = ev.mouse_down ? 1 : 0;
    }

    uint32_t keys = ev.ui_keys;
    if (ev.escape_pressed) keys |= DP_UI_BACK;
    if (act == DP_TOUCH_ED_ACT_NONE && keys != 0u) {
      act = dp_touch_editor_step_keys(ed, &layout, keys);
    }
    if (ed->last_sound >= 0) {
      play_ui_sound(host, s_menu_sounds, opts, ed->last_sound);
      ed->last_sound = -1;
    }

    if (act == DP_TOUCH_ED_ACT_RESET) {
      dp_touch_custom_layout_reset(&ed->draft);
    } else if (act == DP_TOUCH_ED_ACT_DONE) {
      if (io_custom) *io_custom = ed->draft;
      if (use_profile && profile) {
        char terr[256];
        if (touch_custom_is_default(&ed->draft)) {
          (void)dp_profile_reset_touch_layout(profile, cid, terr, sizeof terr);
        } else {
          dp_touch_layout_prefs prefs;
          touch_custom_to_prefs(&ed->draft, &prefs);
          (void)dp_profile_save_touch_layout(profile, cid, &prefs, terr, sizeof terr);
        }
      }
      dp_host_set_touch_layout_custom(host, cid, touch_custom_is_default(&ed->draft) ? NULL : &ed->draft);
      if (out_saved) *out_saved = 1;
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_ON);
      result = 1;
      break;
    } else if (act == DP_TOUCH_ED_ACT_CANCEL) {
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_CLOSE);
      result = 0;
      break;
    }

    dp_touch_ui_compute_layout_custom(win_w, win_h, sstep, &safe, gw, gh, 1, cid, &ed->draft, &layout);
    int aw = layout.area_w > 0 ? layout.area_w : 640;
    int ah = layout.area_h > 0 ? layout.area_h : 400;
    size_t need = (size_t)aw * (size_t)ah;
    if (need > rgba_cap) {
      uint32_t *np = (uint32_t *)realloc(rgba, need * sizeof(uint32_t));
      if (!np) {
        result = -1;
        break;
      }
      rgba = np;
      rgba_cap = need;
    }
    const dp_theme_palette *pal = dp_theme_palette_for(theme ? theme->mode : DP_THEME_MODE_DARK);
    if (bg_game_frame && bg_game_frame->pixels && bg_game_frame->width > 0 && bg_game_frame->height > 0) {
      for (size_t i = 0u; i < need; i++) rgba[i] = 0xFF000000u;
      int dst_x = (int)((float)layout.game_rect.x / (layout.scale > 0.0f ? layout.scale : 1.0f));
      int dst_y = (int)((float)layout.game_rect.y / (layout.scale > 0.0f ? layout.scale : 1.0f));
      int dst_w = (int)((float)layout.game_rect.w / (layout.scale > 0.0f ? layout.scale : 1.0f));
      int dst_h = (int)((float)layout.game_rect.h / (layout.scale > 0.0f ? layout.scale : 1.0f));
      if (dst_w > 0 && dst_h > 0) {
        int sstride = bg_game_frame->stride_pixels > 0 ? bg_game_frame->stride_pixels : bg_game_frame->width;
        for (int y = 0; y < dst_h; y++) {
          int dy = dst_y + y;
          if (dy < 0 || dy >= ah) continue;
          int sy = (y * bg_game_frame->height) / dst_h;
          const uint32_t *srow = bg_game_frame->pixels + (size_t)sy * (size_t)sstride;
          uint32_t *drow = rgba + (size_t)dy * (size_t)aw;
          for (int x = 0; x < dst_w; x++) {
            int dx = dst_x + x;
            if (dx < 0 || dx >= aw) continue;
            int sx = (x * bg_game_frame->width) / dst_w;
            drow[dx] = srow[sx];
          }
        }
      }
    } else {
      for (size_t i = 0u; i < need; i++) rgba[i] = pal->page;
    }

    dp_touch_editor_render_rgba(ed, tui, &layout, pal, rgba, aw, ah);
    dp_frame frame;
    frame.pixels = rgba;
    frame.width = aw;
    frame.height = ah;
    frame.stride_pixels = aw;
    if (!ui_present(host, &frame, dt_ms)) {
      result = -1;
      break;
    }
    if (!opts || !opts_script_active(opts)) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  free(rgba);
  free(tui);
  free(ed);
  return result;
}

static int run_controls_screen(
  dp_host *host,
  dp_controls_store *store,
  launcher_theme_state *theme,
  const char *console_id,
  const char *console_name,
  const char *const *buttons,
  uint32_t button_count,
  const char *game_id,
  const char *game_title,
  const char *controls_path,
  const launcher_opts *opts,
  size_t *io_script_pos,
  capture_step *caps,
  int cap_count,
  int *io_cap_pos,
  FILE *dump_controls_file,
  const dp_frame *underlay,
  int replace,
  int opened_by_key,
  int allow_console_switch,
  int *out_window_closed
) {
  if (out_window_closed) *out_window_closed = 0;

  const char *sw_ids[DP_CONTROLS_MAX_CONSOLES];
  const char *sw_names[DP_CONTROLS_MAX_CONSOLES];
  int sw_count = 0;
  int sw_idx = 0;
  if (allow_console_switch) {
    uint32_t total = dp_controls_console_count();
    for (uint32_t i = 0u; i < total && sw_count < DP_CONTROLS_MAX_CONSOLES; i++) {
      const char *cid = dp_controls_console_id_at(i);
      if (!cid || !cid[0]) continue;
      sw_ids[sw_count] = cid;
      sw_names[sw_count] = dp_controls_console_name(cid);
      if (console_id && strcmp(cid, console_id) == 0) sw_idx = sw_count;
      sw_count++;
    }
  }

  dp_host_config mcfg;
  char title[160];
  const char *cname = (console_name && console_name[0]) ? console_name : dp_controls_console_name(console_id);
  snprintf(title, sizeof title, "Controls - %s", cname);
  menu_host_config_for(host, opts, theme, title, &mcfg);
  char err[512];
  if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }

  int has_game_scope = (game_id && game_id[0]) ? 1 : 0;
  int using_game_scope = (has_game_scope && dp_controls_has_game_overrides(store, console_id, game_id, 0)) ? 1 : 0;
  int active_port = 0;
  int ports_allowed = (has_game_scope || dp_host_gamepad_count(host) > 0 || (!opts->headless && !opts_script_active(opts))) ? 1 : 0;
  int show_ports = ports_allowed && dp_controls_console_players(console_id) > 1;

  dp_console_controls cc;
  dp_controls_resolve_ex(
    store, console_id, console_name, buttons, button_count,
    using_game_scope ? game_id : "", active_port, &cc
  );

  dp_controls_ui *ui = (dp_controls_ui *)malloc(sizeof *ui);
  if (!ui) return -1;
  dp_controls_ui_init(ui, &cc);
  if (allow_console_switch && sw_count > 1) {
    dp_controls_ui_set_console_list(ui, sw_ids, sw_names, sw_count, sw_idx);
  }
  if (has_game_scope) {
    dp_controls_ui_set_scope(ui, game_id, game_title, using_game_scope);
    dp_controls_ui_set_game_overrides(ui, dp_controls_has_game_overrides(store, console_id, game_id, active_port));
  }
  if (show_ports) {
    dp_controls_ui_set_ports(ui, active_port, connected_gamepad_ports_mask(host),
                             dp_controls_console_players(console_id));
  }
  theme_state_sync_from_host(theme, host, NULL);
  if (theme) dp_controls_ui_set_theme(ui, theme->pref, theme->mode);
  dp_controls_ui_set_motion(ui, current_ui_motion());
  if (interactive_keyed_open(opts, opened_by_key)) dp_controls_ui_set_keyed(ui, 1);

  int animate_view = (underlay && underlay->pixels && views_move(opts, opts->ui_keys_script != NULL)) ? 1 : 0;
  if (animate_view) {
    dp_controls_ui_begin_open(ui, underlay->pixels, underlay->width, underlay->height, current_ui_motion());
  }
  if (!animate_view && replace && views_move(opts, opts->ui_keys_script != NULL)) {
    dp_controls_ui_begin_replace(ui, current_ui_motion());
  }

  size_t script_len = opts->ui_keys_script ? strlen(opts->ui_keys_script) : 0u;
  int interactive = (!opts->headless && !opts_script_active(opts)) ? 1 : 0;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  float wheel_rem = 0.0f;
  int prev_mx = -32000, prev_my = -32000;
  int prev_w = 0, prev_h = 0, prev_pad = -1, prev_imode = -1;
  uint32_t settle_ms = 260u;
  int need_first_draw = 1;
  int result = 0;

  for (;;) {
    int state_changed = need_first_draw;
    need_first_draw = 0;

    if (ui_script_before_poll(host)) {
      result = 0;
      break;
    }
    int injected_now = 0;
    capture_step injected = { DP_KEY_NONE, DP_PAD_NONE };
    if (ui->listening && caps && io_cap_pos && *io_cap_pos < cap_count) {
      injected = caps[(*io_cap_pos)++];
      if (injected.key != DP_KEY_NONE) dp_host_inject_key(host, injected.key, 1);
      if (injected.pad != DP_PAD_NONE) dp_host_inject_pad(host, injected.pad, 1);
      injected_now = 1;
      state_changed = 1;
    }

    dp_host_events ev;
    dp_host_set_key_pick(host, ui->listening && ui->focus_col == 0);
    dp_host_set_rebind_mode(host, ui->listening ? 1 : 0);
    poll_panel(host, &ev, 0);
    if (host_events_active(&ev, &prev_mx, &prev_my)) state_changed = 1;
    theme_state_sync_from_host(theme, host, &ev);
    if (theme) dp_controls_ui_set_theme(ui, theme->pref, theme->mode);
    dp_ui_input_mode cur_imode = dp_host_input_mode(host);
    int cur_pad = dp_host_gamepad_connected(host);
    if ((int)cur_imode != prev_imode || cur_pad != prev_pad) {
      prev_imode = (int)cur_imode;
      prev_pad = cur_pad;
      state_changed = 1;
    }
    dp_controls_ui_set_input_mode(ui, cur_imode);
    dp_controls_ui_set_mouse_down(ui, ev.mouse_down);

    if (injected_now) {
      if (injected.key != DP_KEY_NONE) dp_host_inject_key(host, injected.key, 0);
      if (injected.pad != DP_PAD_NONE) dp_host_inject_pad(host, injected.pad, 0);
    }

    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      result = 0;
      break;
    }

    uint32_t keys = ev.ui_keys;
    if (!injected_now && script_len > 0u && io_script_pos) {
      if (*io_script_pos < script_len) {
        keys |= parse_script_key(opts->ui_keys_script[(*io_script_pos)++]);
      } else {
        result = 0;
        break;
      }
    }

    if (mcfg.native_ui) {
      int ww = DP_CONTROLS_WIDTH, wh = DP_CONTROLS_HEIGHT;
      dp_host_menu_size(host, &ww, &wh);
      if (ww != prev_w || wh != prev_h) {
        prev_w = ww;
        prev_h = wh;
        state_changed = 1;
      }
      dp_controls_ui_set_viewport(ui, ww, wh);
    }
    {
      int wnotches = 0, wpx = 0;
      consume_wheel_y_px(&ev, &wheel_rem, &wnotches, &wpx);
      if (wnotches != 0) (void)dp_controls_ui_scroll_wheel(ui, &cc, wnotches);
      if (wpx != 0) (void)dp_controls_ui_scroll_pixels(ui, &cc, wpx);
    }
    if (ev.pad_scroll_y != 0) (void)dp_controls_ui_scroll_pixels(ui, &cc, scale_pad_scroll_px(ev.pad_scroll_y, dt_ms));
    if (ev.finger.scroll_y != 0) finger_moved(host, &ev, dp_controls_ui_scroll_pixels(ui, &cc, ev.finger.scroll_y));

    int act = dp_controls_ui_step_input(
      ui, store, &cc, controls_path, keys,
      ev.captured_key, ev.captured_pad,
      ev.mouse_x, ev.mouse_y, ev.mouse_clicked
    );
    if (act != DP_CONTROLS_ACT_NONE) state_changed = 1;
    int ui_snd = dp_controls_ui_last_sound(ui);
    if ((act == DP_CONTROLS_ACT_PREV_CONSOLE || act == DP_CONTROLS_ACT_NEXT_CONSOLE) &&
        allow_console_switch && sw_count > 1) {
      sw_idx = (act == DP_CONTROLS_ACT_NEXT_CONSOLE)
        ? ((sw_idx + 1) % sw_count)
        : ((sw_idx + sw_count - 1) % sw_count);
      const char *next_cid = sw_ids[sw_idx];
      int next_players = dp_controls_console_players(next_cid);
      if (active_port >= next_players) active_port = 0;
      show_ports = ports_allowed && next_players > 1;
      uint32_t next_bcnt = 0u;
      const char *const *next_btns = dp_controls_console_buttons(next_cid, &next_bcnt);
      dp_controls_resolve_ex(store, next_cid, sw_names[sw_idx], next_btns, next_bcnt, "", active_port, &cc);
      int was_keyed = ui->keyed;
      dp_controls_ui_set_console_list(ui, sw_ids, sw_names, sw_count, sw_idx);
      ui->focus_row = 0;
      ui->scroll_top = 0;
      ui->scroll_vis = 0.0;
      ui->last_scroll_target = 0;
      ui->listening = 0;
      ui->confirm_reset = 0;
      ui->keyed = was_keyed;
      snprintf(title, sizeof title, "Controls - %s", sw_names[sw_idx]);
      dp_host_set_title(host, title);
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_TICK);
    } else if (act == DP_CONTROLS_ACT_SCOPE_TOGGLE || act == DP_CONTROLS_ACT_PORT_SELECT) {
      using_game_scope = (has_game_scope && ui->using_game_scope) ? 1 : 0;
      active_port = ui->ports_enabled ? ui->active_port : 0;
      const char *cur_cid = (allow_console_switch && sw_count > 0) ? sw_ids[sw_idx] : console_id;
      const char *cur_cname = (allow_console_switch && sw_count > 0) ? sw_names[sw_idx] : console_name;
      uint32_t cur_bcnt = button_count;
      const char *const *cur_btns = buttons;
      if (allow_console_switch && sw_count > 0) cur_btns = dp_controls_console_buttons(cur_cid, &cur_bcnt);
      dp_controls_resolve_ex(
        store, cur_cid, cur_cname, cur_btns, cur_bcnt,
        using_game_scope ? game_id : "", active_port, &cc
      );
      if (has_game_scope) {
        dp_controls_ui_set_game_overrides(ui, dp_controls_has_game_overrides(store, cur_cid, game_id, active_port));
      }
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_TICK);
    } else if (act == DP_CONTROLS_ACT_THEME && theme) {
      char tnote[128];
      theme_state_cycle(theme, host, tnote, sizeof tnote);
      dp_controls_ui_set_theme(ui, theme->pref, theme->mode);
      dp_controls_ui_set_note(ui, tnote, 0);
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_TICK);
    } else if (act == DP_CONTROLS_ACT_SOUND) {
      toggle_ui_menu_sounds(host, opts);
      dp_controls_ui_set_note(ui, s_menu_sounds ? "Menu sounds: On" : "Menu sounds: Off", 0);
    } else if (act == DP_CONTROLS_ACT_BACK) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_CLOSE);
      if (animate_view) dp_controls_ui_begin_close(ui, current_ui_motion());
    } else if (ui_snd >= 0) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd);
    }

    if (state_changed) settle_ms = 260u;
    int can_idle = (interactive && !dump_controls_file && !ui->listening && settle_ms == 0u &&
                    !dp_controls_ui_is_animating(ui) && !ev.mouse_down && !ev.finger.down &&
                    act == DP_CONTROLS_ACT_NONE) ? 1 : 0;
    if (can_idle) {
      (void)dp_host_wait_event_timeout(host, 250);
      last_frame_ns = dp_host_now_ns();
      dt_ms = 16u;
      continue;
    }

    const char *port_cid = (allow_console_switch && sw_count > 0) ? sw_ids[sw_idx] : console_id;
    if (show_ports) {
      dp_controls_ui_set_ports(ui, active_port, connected_gamepad_ports_mask(host),
                               dp_controls_console_players(port_cid));
    } else {
      dp_controls_ui_set_ports(ui, -1, 0u, 0);
      active_port = 0;
    }
    uint32_t tick_dt = (opts->headless || opts->ui_keys_script) ? 16u : dt_ms;
    dp_controls_ui_tick(ui, tick_dt);
    dp_controls_ui_set_bar(ui, s_logo_pose, s_logo_colour, s_menu_sounds, cur_pad);
    dp_frame frame;
    dp_controls_ui_render(ui, &cc, &frame);
    if (!ui_present(host, &frame, tick_dt)) {
      result = -1;
      break;
    }
    if (dump_controls_file) write_frame_pixels(dump_controls_file, host, &frame);
    if (settle_ms > tick_dt) settle_ms -= tick_dt;
    else settle_ms = 0u;

    if ((!animate_view && act == DP_CONTROLS_ACT_BACK) || dp_controls_ui_close_done(ui)) {
      result = 0;
      break;
    }

    if (!opts_script_active(opts)) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  dp_host_set_rebind_mode(host, 0);
  dp_host_set_key_pick(host, 0);
  dp_controls_ui_free(ui);
  free(ui);
  return result;
}

static void fill_game_host_config(
  const dp_module_info *info,
  const launcher_opts *opts,
  const launcher_theme_state *theme,
  const dp_console_controls *controls,
  double effective_sound_rate,
  int setup_mode,
  dp_host_config *out
) {
  memset(out, 0, sizeof *out);
  out->title = info->title && info->title[0] ? info->title : "Dreamports";
  out->screen_width = setup_mode ? DP_SETUP_WIDTH : (info->screen_width > 0 ? info->screen_width : 240);
  out->screen_height = setup_mode ? DP_SETUP_HEIGHT : (info->screen_height > 0 ? info->screen_height : 160);
  out->window_scale = opts->window_scale;
  out->integer_scale = opts->integer_scale;
  out->display_scale = setup_mode ? DP_DISPLAY_SCALE_LEGACY : opts->display_scale;
  out->sound_rate = effective_sound_rate > 0.0 ? effective_sound_rate : 48000.0;
  out->headless = opts->headless;
  out->touch_mode = opts->touch_mode;
  out->touch_opacity = opts->touch_opacity;
  out->touch_controls_active = setup_mode ? 0 : 1;
  out->headless_win_w = opts->headless_win_w;
  out->headless_win_h = opts->headless_win_h;
  out->native_ui = setup_mode ? opts_native_ui(opts, opts_has_ui_dump(opts)) : 0;
  out->has_touch = info->has_touch;
  if (info->console_id && strcmp(info->console_id, "nds") == 0) {
    out->touch_x = 0;
    out->touch_y = 192;
    out->touch_w = 256;
    out->touch_h = 192;
  }
  out->buttons = info->buttons;
  out->button_count = info->button_count;
  out->controls = controls;
  out->clear_rgba = setup_mode && theme ? dp_theme_palette_for(theme->mode)->page : 0xFF000000u;
  out->gpu_mode = opts->gpu_mode;
}

static int run_achievements_screen(
  dp_host *host,
  const dp_catalog_game *game,
  const dp_achievements_store *achievements,
  launcher_theme_state *theme,
  const launcher_opts *opts,
  size_t *io_script_pos,
  FILE *dump_ach_file,
  const dp_frame *underlay,
  dp_catalog_ui *labels_ui,
  int opened_by_key,
  int *out_window_closed
) {
  if (out_window_closed) *out_window_closed = 0;

  dp_host_config mcfg;
  char title[300];
  snprintf(title, sizeof title, "Trophies - %s", (game && game->title[0]) ? game->title : "Dreamports");
  menu_host_config_for(host, opts, theme, title, &mcfg);
  char err[512];
  if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }

  dp_achievements_ui *ui = (dp_achievements_ui *)malloc(sizeof *ui);
  if (!ui) return -1;
  dp_achievements_ui_init(ui);
  if (theme) dp_achievements_ui_set_theme(ui, theme->pref, theme->mode);
  if (interactive_keyed_open(opts, opened_by_key)) dp_achievements_ui_set_keyed(ui, 1);
  if (labels_ui && labels_ui->labels_bg) {
    dp_achievements_ui_set_labels(
      ui, dp_labels_bg_draw, labels_ui->labels_bg, current_ui_motion(), labels_ui->anim_ms,
      labels_ui->card_rect_w, labels_ui->card_rect_y + labels_ui->card_rect_h / 2
    );
  }
  int animate_view = (underlay && underlay->pixels && views_move(opts, opts_script_active(opts))) ? 1 : 0;
  if (animate_view) {
    dp_achievements_ui_begin_open(ui, underlay->pixels, underlay->width, underlay->height, current_ui_motion());
  }

  size_t script_len = opts->ui_keys_script ? strlen(opts->ui_keys_script) : 0u;
  int interactive = (!opts->headless && !opts_script_active(opts)) ? 1 : 0;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  float wheel_rem = 0.0f;
  int prev_mx = -32000, prev_my = -32000;
  int prev_w = 0, prev_h = 0, prev_pad = -1, prev_imode = -1;
  uint32_t settle_ms = 260u;
  int need_first_draw = 1;
  int result = 0;

  for (;;) {
    int state_changed = need_first_draw;
    need_first_draw = 0;

    if (ui_script_before_poll(host)) {
      result = 0;
      break;
    }
    dp_host_events ev;
    poll_panel(host, &ev, 0);
    if (host_events_active(&ev, &prev_mx, &prev_my)) state_changed = 1;
    theme_state_sync_from_host(theme, host, &ev);
    if (theme) dp_achievements_ui_set_theme(ui, theme->pref, theme->mode);
    dp_ui_input_mode cur_imode = dp_host_input_mode(host);
    int cur_pad = dp_host_gamepad_connected(host);
    if ((int)cur_imode != prev_imode || cur_pad != prev_pad) {
      prev_imode = (int)cur_imode;
      prev_pad = cur_pad;
      state_changed = 1;
    }
    dp_achievements_ui_set_input_mode(ui, cur_imode);
    dp_achievements_ui_set_mouse_down(ui, ev.mouse_down);
    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      result = 0;
      break;
    }

    uint32_t keys = ev.ui_keys;
    if (script_len > 0u) {
      if (*io_script_pos < script_len) {
        keys |= parse_script_key(opts->ui_keys_script[(*io_script_pos)++]);
      } else {
        result = 0;
        break;
      }
    }

    if (mcfg.native_ui) {
      int ww = DP_ACHIEVEMENTS_UI_WIDTH, wh = DP_ACHIEVEMENTS_UI_HEIGHT;
      dp_host_menu_size(host, &ww, &wh);
      if (ww != prev_w || wh != prev_h) {
        prev_w = ww;
        prev_h = wh;
        state_changed = 1;
      }
      dp_achievements_ui_set_viewport(ui, ww, wh);
    }
    {
      int wnotches = 0, wpx = 0;
      consume_wheel_y_px(&ev, &wheel_rem, &wnotches, &wpx);
      if (wnotches != 0) (void)dp_achievements_ui_scroll_wheel(ui, game, wnotches);
      if (wpx != 0) (void)dp_achievements_ui_scroll_pixels(ui, game, wpx);
    }
    if (ev.pad_scroll_y != 0) (void)dp_achievements_ui_scroll_pixels(ui, game, scale_pad_scroll_px(ev.pad_scroll_y, dt_ms));
    if (ev.finger.scroll_y != 0) finger_moved(host, &ev, dp_achievements_ui_scroll_pixels(ui, game, ev.finger.scroll_y));

    int act = dp_achievements_ui_step_input(ui, game, keys, ev.mouse_x, ev.mouse_y, ev.mouse_clicked);
    if (act != DP_ACHIEVEMENTS_ACT_NONE) state_changed = 1;
    int ui_snd = dp_achievements_ui_last_sound(ui);
    if (act == DP_ACHIEVEMENTS_ACT_THEME && theme) {
      theme_state_cycle(theme, host, NULL, 0u);
      dp_achievements_ui_set_theme(ui, theme->pref, theme->mode);
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_TICK);
    } else if (act == DP_ACHIEVEMENTS_ACT_SOUND) {
      toggle_ui_menu_sounds(host, opts);
    } else if (act == DP_ACHIEVEMENTS_ACT_BACK) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_CLOSE);
      if (animate_view) dp_achievements_ui_begin_close(ui, current_ui_motion());
    } else if (ui_snd >= 0) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd);
    }

    if (state_changed) settle_ms = 260u;
    int can_idle = (interactive && !dump_ach_file && settle_ms == 0u &&
                    !dp_achievements_ui_is_animating(ui) && !ev.mouse_down && !ev.finger.down &&
                    act == DP_ACHIEVEMENTS_ACT_NONE) ? 1 : 0;
    if (can_idle) {
      (void)dp_host_wait_event_timeout(host, 250);
      last_frame_ns = dp_host_now_ns();
      dt_ms = 16u;
      continue;
    }

    uint32_t tick_dt = (opts->headless || opts_script_active(opts)) ? 16u : dt_ms;
    dp_achievements_ui_tick(ui, tick_dt);
    dp_achievements_ui_set_bar(ui, s_logo_pose, s_logo_colour, s_menu_sounds, cur_pad);
    dp_frame frame;
    dp_achievements_ui_render(ui, game, achievements, &frame);
    if (!ui_present(host, &frame, tick_dt)) {
      result = -1;
      break;
    }
    if (dump_ach_file) write_frame_pixels(dump_ach_file, host, &frame);
    if (act != DP_ACHIEVEMENTS_ACT_BACK) emit_ui_trace(host, theme, "achievements", game, NULL, NULL);
    if (settle_ms > tick_dt) settle_ms -= tick_dt;
    else settle_ms = 0u;

    if ((!animate_view && act == DP_ACHIEVEMENTS_ACT_BACK) || dp_achievements_ui_close_done(ui)) {
      result = 0;
      break;
    }
    if (!opts_script_active(opts)) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  if (labels_ui) labels_ui->anim_ms = ui->anim_ms;
  dp_achievements_ui_free(ui);
  free(ui);
  return result;
}

static const dp_copy_slot_state *pick_viewer_slot(const dp_copies_state *copies) {
  if (!copies || copies->slot_count == 0u) return NULL;
  for (uint32_t i = 0u; i < copies->slot_count; i++) {
    if (copies->slots[i].required && copies->slots[i].ready) return &copies->slots[i];
  }
  for (uint32_t i = 0u; i < copies->slot_count; i++) {
    if (copies->slots[i].ready) return &copies->slots[i];
  }
  return &copies->slots[0];
}

static int print_viewer_info(
  const dp_module_info *info,
  const dp_copies_state *copies,
  dp_module_assets_fn assets_fn
) {
  dp_viewer_doc *doc = (dp_viewer_doc *)calloc(1u, sizeof *doc);
  if (!doc) return 0;
  char err[256];
  const dp_copy_slot_state *slot = pick_viewer_slot(copies);
  int ok = dp_viewer_load(doc, info, slot, assets_fn, err, sizeof err);
  printf("Game: %s\n", doc->game_title[0] ? doc->game_title : "(unknown)");
  printf("Console: %s\n", doc->console_id[0] ? doc->console_id : "(unknown)");
  printf("Copy ready: %s\n", doc->has_copy ? "yes" : "no");
  if (doc->format[0]) printf("Format: %s\n", doc->format);
  printf("Facts: %u\n", doc->fact_count);
  for (uint32_t i = 0u; i < doc->fact_count; i++) {
    printf("  %s: %s\n", doc->facts[i].label, doc->facts[i].value);
  }
  printf("Pictures: %u\n", doc->picture_count);
  for (uint32_t i = 0u; i < doc->picture_count; i++) {
    printf("  %s (%dx%d)\n", doc->pictures[i].title, doc->pictures[i].width, doc->pictures[i].height);
  }
  printf("Sounds: %u\n", doc->sound_count);
  for (uint32_t i = 0u; i < doc->sound_count; i++) {
    printf("  %s (%u Hz, %u samples)\n",
           doc->sounds[i].title, doc->sounds[i].sample_rate, doc->sounds[i].sample_count);
  }
  if (!ok && err[0]) fprintf(stderr, "%s\n", err);
  dp_viewer_free(doc);
  free(doc);
  return ok;
}

typedef struct viewer_load_job {
  dp_bg_mutex mu;
  volatile int cancel_flag;
  const dp_module_info *info;
  dp_module_assets_fn assets_fn;
  int has_copies;
  dp_copies_state work_copies;
  char **paths;
  int path_count;
  char preferred_slot[128];
  int has_preferred;
  int persist;
  int added;
  char copy_note[256];
  dp_viewer_doc doc;
  char err[256];
  int ok;
  int done;
  int canceled;
} viewer_load_job;

static void viewer_load_job_destroy(viewer_load_job *job) {
  if (!job) return;
  if (job->paths) {
    for (int i = 0; i < job->path_count; i++) free(job->paths[i]);
    free(job->paths);
  }
  dp_viewer_free(&job->doc);
  dp_bg_mutex_destroy(&job->mu);
  free(job);
}

static void viewer_load_job_run(void *arg) {
  viewer_load_job *job = (viewer_load_job *)arg;
  if (job->has_copies && job->paths && job->path_count > 0) {
    job->added = dp_copies_add_files_ex(
      &job->work_copies,
      (const char *const *)job->paths,
      job->path_count,
      job->has_preferred ? job->preferred_slot : NULL,
      job->persist,
      &job->cancel_flag,
      NULL,
      NULL,
      job->copy_note,
      sizeof job->copy_note
    );
  }
  int ok = 0;
  if (!job->cancel_flag) {
    const dp_copy_slot_state *slot = job->has_copies ? pick_viewer_slot(&job->work_copies) : NULL;
    ok = dp_viewer_load(&job->doc, job->info, slot, job->assets_fn, job->err, sizeof job->err);
  }
  dp_bg_mutex_lock(&job->mu);
  job->ok = ok;
  job->done = 1;
  int free_here = job->canceled;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) viewer_load_job_destroy(job);
}

static viewer_load_job *viewer_load_job_start(
  const dp_module_info *info,
  const dp_copies_state *copies,
  dp_module_assets_fn assets_fn,
  const char *const *paths,
  int path_count,
  const char *preferred_slot,
  int persist
) {
  viewer_load_job *job = (viewer_load_job *)calloc(1u, sizeof *job);
  if (!job) return NULL;
  if (!dp_bg_mutex_init(&job->mu)) {
    free(job);
    return NULL;
  }
  job->info = info;
  job->assets_fn = assets_fn;
  if (copies) {
    job->has_copies = 1;
    job->work_copies = *copies;
  }
  job->persist = persist;
  if (preferred_slot && preferred_slot[0]) {
    snprintf(job->preferred_slot, sizeof job->preferred_slot, "%s", preferred_slot);
    job->has_preferred = 1;
  }
  if (paths && path_count > 0) {
    job->paths = (char **)calloc((size_t)path_count, sizeof(char *));
    if (!job->paths) {
      viewer_load_job_destroy(job);
      return NULL;
    }
    for (int i = 0; i < path_count; i++) {
      const char *p = paths[i] ? paths[i] : "";
      size_t len = strlen(p);
      job->paths[i] = (char *)malloc(len + 1u);
      if (!job->paths[i]) {
        job->path_count = i;
        viewer_load_job_destroy(job);
        return NULL;
      }
      memcpy(job->paths[i], p, len + 1u);
      job->path_count = i + 1;
    }
  }
  if (!dp_bg_spawn(viewer_load_job_run, job)) {
    viewer_load_job_destroy(job);
    return NULL;
  }
  return job;
}

static void viewer_load_job_cancel(viewer_load_job *job) {
  if (!job) return;
  job->cancel_flag = 1;
  dp_bg_mutex_lock(&job->mu);
  int free_here = job->done;
  if (!free_here) job->canceled = 1;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) viewer_load_job_destroy(job);
}

static void sync_viewer_sheet_meta(dp_viewer_ui *ui, const dp_viewer_doc *doc) {
  if (!ui || !doc || !doc->has_sheet_pic) return;
  size_t base_off = 0u;
  size_t len = doc->raw_size;
  const uint8_t *src = doc->raw_data;
  if (strcmp(doc->console_id, "nes") == 0 && src && len >= 16u && memcmp(src, "NES\x1A", 4u) == 0) {
    uint32_t prg_bytes = (uint32_t)src[4] * 16384u;
    uint32_t chr_bytes = (uint32_t)src[5] * 8192u;
    base_off = (chr_bytes > 0u && 16u + (size_t)prg_bytes < len) ? (16u + (size_t)prg_bytes) : 16u;
  } else if (strcmp(doc->console_id, "gb") == 0 || strcmp(doc->console_id, "gbc") == 0) {
    base_off = (len > 0x4200u) ? 0x4000u : 0u;
  } else if (strcmp(doc->console_id, "snes") == 0) {
    size_t smc = (len >= 512u && (len % 1024u) == 512u) ? 512u : 0u;
    base_off = smc + (len > smc + 0x8000u ? 0x8000u : 0u);
  } else if (strcmp(doc->console_id, "gba") == 0) {
    base_off = (len > 0x1000u) ? 0x1000u : 0u;
  }
  uint32_t page = doc->max_pages > 0u ? (doc->offset_page % doc->max_pages) : 0u;
  uint64_t byte_off = (uint64_t)base_off + (uint64_t)page * 4096ULL;
  if (len > 0u && byte_off >= (uint64_t)len) byte_off = (uint64_t)base_off;
  if (doc->palette_idx >= 1 && (uint32_t)(doc->palette_idx - 1) < doc->scanned_palette_count) {
    dp_viewer_ui_set_sheet_meta(ui, doc->scanned_palettes[doc->palette_idx - 1], 16, byte_off);
  } else {
    dp_viewer_ui_set_sheet_meta(ui, NULL, 0, byte_off);
  }
}

static int run_viewer_screen(
  dp_host *host,
  const dp_module_info *info,
  dp_copies_state *copies,
  dp_module_assets_fn assets_fn,
  launcher_theme_state *theme,
  const launcher_opts *opts,
  size_t *io_script_pos,
  FILE *dump_viewer_file,
  const dp_frame *underlay,
  int replace,
  int opened_by_key,
  int *out_window_closed
) {
  if (out_window_closed) *out_window_closed = 0;

  dp_host_config mcfg;
  char title[300];
  snprintf(title, sizeof title, "Assets - %s", (info && info->title && info->title[0]) ? info->title : "Dreamports");
  menu_host_config_for(host, opts, theme, title, &mcfg);
  if (!mcfg.native_ui) {
    mcfg.screen_width = DP_VIEWER_UI_WIDTH;
    mcfg.screen_height = DP_VIEWER_UI_HEIGHT;
  }
  char err[512];
  if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }

  enum { VIEWER_MIX_CAP = 4096 };
  dp_viewer_doc *doc = (dp_viewer_doc *)calloc(1u, sizeof *doc);
  dp_viewer_ui *ui = (dp_viewer_ui *)malloc(sizeof *ui);
  float *mix_l = (float *)calloc((size_t)VIEWER_MIX_CAP, sizeof(float));
  float *mix_r = (float *)calloc((size_t)VIEWER_MIX_CAP, sizeof(float));
  if (!doc || !ui || !mix_l || !mix_r) {
    free(mix_r);
    free(mix_l);
    free(ui);
    free(doc);
    return -1;
  }

  int async_io = (!opts || (!opts->headless && !opts_script_active(opts))) ? 1 : 0;
  viewer_load_job *load_job = NULL;
  char verr[256];
  verr[0] = '\0';
  if (async_io) {
    if (info) {
      snprintf(doc->game_title, sizeof doc->game_title, "%s",
               (info->title && info->title[0]) ? info->title : "Dreamports");
      snprintf(doc->console_id, sizeof doc->console_id, "%s", info->console_id ? info->console_id : "");
    }
    dp_viewer_ui_init(ui, doc);
    load_job = viewer_load_job_start(info, copies, assets_fn, NULL, 0, NULL, 0);
    if (load_job) {
      dp_viewer_ui_set_note(ui, "Loading assets...", 0);
    } else {
      const dp_copy_slot_state *slot = pick_viewer_slot(copies);
      (void)dp_viewer_load(doc, info, slot, assets_fn, verr, sizeof verr);
      dp_viewer_ui_free(ui);
      dp_viewer_ui_init(ui, doc);
    }
  } else {
    const dp_copy_slot_state *slot = pick_viewer_slot(copies);
    (void)dp_viewer_load(doc, info, slot, assets_fn, verr, sizeof verr);
    dp_viewer_ui_init(ui, doc);
    sync_viewer_sheet_meta(ui, doc);
  }
  if (theme) dp_viewer_ui_set_theme(ui, theme->pref, theme->mode);
  if (interactive_keyed_open(opts, opened_by_key)) dp_viewer_ui_set_keyed(ui, 1);
  if (verr[0]) dp_viewer_ui_set_note(ui, verr, 1);

  int animate_view = (underlay && underlay->pixels && views_move(opts, opts && opts->ui_keys_script)) ? 1 : 0;
  if (animate_view) {
    dp_viewer_ui_begin_open(ui, underlay->pixels, underlay->width, underlay->height, current_ui_motion());
  }
  if (!animate_view && replace && views_move(opts, opts && opts->ui_keys_script)) {
    dp_viewer_ui_begin_replace(ui, current_ui_motion());
  }

  size_t script_len = opts && opts->ui_keys_script ? strlen(opts->ui_keys_script) : 0u;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  float wheel_rem = 0.0f;
  int pad_pulling = 0;
  int result = 0;
  int playing_sound = -1;
  int mix_finished = 0;
  double play_phase = 0.0;
  int drops_applied = 0;
  int prev_mx = -32000, prev_my = -32000;
  int prev_w = 0, prev_h = 0, prev_pad = -1, prev_imode = -1;
  int was_search_text = 0;
  uint32_t settle_ms = 260u;
  int need_first_draw = 1;

  for (;;) {
    int state_changed = need_first_draw;
    need_first_draw = 0;

    if (load_job) {
      dp_bg_mutex_lock(&load_job->mu);
      int done = load_job->done;
      dp_bg_mutex_unlock(&load_job->mu);
      if (done) {
        if (load_job->has_copies && load_job->path_count > 0 && copies) {
          *copies = load_job->work_copies;
        }
        playing_sound = -1;
        mix_finished = 0;
        play_phase = 0.0;
        dp_host_clear_audio(host);
        dp_viewer_free(doc);
        *doc = load_job->doc;
        memset(&load_job->doc, 0, sizeof load_job->doc);
        int was_keyed = ui->keyed;
        dp_ui_view_anim saved_anim = ui->view_anim;
        dp_ui_fade_buf saved_fade = ui->fade_buf;
        memset(&ui->view_anim, 0, sizeof ui->view_anim);
        memset(&ui->fade_buf, 0, sizeof ui->fade_buf);
        dp_viewer_ui_free(ui);
        dp_viewer_ui_init(ui, doc);
        sync_viewer_sheet_meta(ui, doc);
        ui->view_anim = saved_anim;
        ui->fade_buf = saved_fade;
        ui->keyed = was_keyed;
        if (theme) dp_viewer_ui_set_theme(ui, theme->pref, theme->mode);
        if (load_job->path_count > 0) {
          if (load_job->copy_note[0]) dp_viewer_ui_set_note(ui, load_job->copy_note, load_job->added == 0);
          else if (load_job->err[0]) dp_viewer_ui_set_note(ui, load_job->err, 1);
          play_ui_sound(host, s_menu_sounds, opts, load_job->added > 0 ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
        } else if (load_job->err[0]) {
          dp_viewer_ui_set_note(ui, load_job->err, 1);
        } else {
          dp_viewer_ui_set_note(ui, "", 0);
        }
        viewer_load_job_destroy(load_job);
        load_job = NULL;
        state_changed = 1;
      }
    }

    if (ui_script_before_poll(host)) {
      result = 0;
      break;
    }
    dp_host_events ev;
    poll_panel(host, &ev, 1);
    if (host_events_active(&ev, &prev_mx, &prev_my)) state_changed = 1;
    theme_state_sync_from_host(theme, host, &ev);
    if (theme) dp_viewer_ui_set_theme(ui, theme->pref, theme->mode);
    dp_ui_input_mode cur_imode = dp_host_input_mode(host);
    int cur_pad = dp_host_gamepad_connected(host);
    if ((int)cur_imode != prev_imode || cur_pad != prev_pad) {
      prev_imode = (int)cur_imode;
      prev_pad = cur_pad;
      state_changed = 1;
    }
    dp_viewer_ui_set_input_mode(ui, cur_imode);
    dp_viewer_ui_set_mouse_down(ui, ev.mouse_down);
    dp_viewer_ui_set_drag_hover(ui, ev.drag_hover);
    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      result = 0;
      break;
    }

    if (!drops_applied && opts && opts->drop_count > 0) {
      drops_applied = 1;
      if (copies && !dp_copies_ready(copies)) {
        char dnote[256];
        int added = dp_copies_add_files(copies, opts->drop_paths, opts->drop_count, NULL, copies->remember, dnote, sizeof dnote);
        playing_sound = -1;
        mix_finished = 0;
        play_phase = 0.0;
        dp_host_clear_audio(host);
        dp_viewer_free(doc);
        verr[0] = '\0';
        (void)dp_viewer_load(doc, info, pick_viewer_slot(copies), assets_fn, verr, sizeof verr);
        dp_viewer_ui_free(ui);
        dp_viewer_ui_init(ui, doc);
        if (theme) dp_viewer_ui_set_theme(ui, theme->pref, theme->mode);
        if (dnote[0]) dp_viewer_ui_set_note(ui, dnote, added == 0);
        else if (verr[0]) dp_viewer_ui_set_note(ui, verr, 1);
        state_changed = 1;
      }
    }

    if (ev.drop_ready) {
      state_changed = 1;
      int dc = dp_host_dropped_count(host);
      if (dc > 0 && copies) {
        const char **arr = (const char **)calloc((size_t)dc, sizeof(const char *));
        if (arr) {
          for (int i = 0; i < dc; i++) arr[i] = dp_host_dropped_path(host, i);
          if (async_io && !load_job) {
            load_job = viewer_load_job_start(info, copies, assets_fn, arr, dc, NULL, copies->remember);
            if (load_job) {
              dp_viewer_ui_set_note(ui, "Verifying copy and loading assets...", 0);
              play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
            }
          }
          if (!load_job) {
            if (async_io) {
              dp_viewer_ui_set_note(ui, "Asset loading is already in progress.", 0);
            } else {
              char dnote[256];
              int added = dp_copies_add_files(copies, arr, dc, NULL, copies->remember, dnote, sizeof dnote);
              playing_sound = -1;
              mix_finished = 0;
              play_phase = 0.0;
              dp_host_clear_audio(host);
              dp_viewer_free(doc);
              verr[0] = '\0';
              (void)dp_viewer_load(doc, info, pick_viewer_slot(copies), assets_fn, verr, sizeof verr);
              dp_viewer_ui_free(ui);
              dp_viewer_ui_init(ui, doc);
              if (theme) dp_viewer_ui_set_theme(ui, theme->pref, theme->mode);
              if (dnote[0]) dp_viewer_ui_set_note(ui, dnote, added == 0);
              else if (verr[0]) dp_viewer_ui_set_note(ui, verr, 1);
              play_ui_sound(host, s_menu_sounds, opts, added > 0 ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
            }
          }
          free(arr);
        }
      }
      dp_host_clear_drops(host);
    }

    if (ev.dialog_done) {
      state_changed = 1;
      if (ev.dialog_error) {
        const char *derr = dp_host_last_dialog_error(host);
        dp_viewer_ui_set_note(ui, (derr && derr[0]) ? derr : "Could not open file picker.", 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!ev.dialog_canceled && copies) {
        int dc = dp_host_dialog_count(host);
        if (dc > 0) {
          const char **arr = (const char **)calloc((size_t)dc, sizeof(const char *));
          if (arr) {
            for (int i = 0; i < dc; i++) arr[i] = dp_host_dialog_path(host, i);
            const char *ps = (ev.dialog_tag >= 0 && (uint32_t)ev.dialog_tag < copies->slot_count)
              ? copies->slots[ev.dialog_tag].id
              : NULL;
            if (async_io && !load_job) {
              load_job = viewer_load_job_start(info, copies, assets_fn, arr, dc, ps, copies->remember);
              if (load_job) {
                dp_viewer_ui_set_note(ui, "Verifying copy and loading assets...", 0);
                play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
              }
            }
            if (!load_job) {
              if (async_io) {
                dp_viewer_ui_set_note(ui, "Asset loading is already in progress.", 0);
              } else {
                char dnote[256];
                int added = dp_copies_add_files(copies, arr, dc, ps, copies->remember, dnote, sizeof dnote);
                playing_sound = -1;
                mix_finished = 0;
                play_phase = 0.0;
                dp_host_clear_audio(host);
                dp_viewer_free(doc);
                verr[0] = '\0';
                (void)dp_viewer_load(doc, info, pick_viewer_slot(copies), assets_fn, verr, sizeof verr);
                dp_viewer_ui_free(ui);
                dp_viewer_ui_init(ui, doc);
                if (theme) dp_viewer_ui_set_theme(ui, theme->pref, theme->mode);
                if (dnote[0]) dp_viewer_ui_set_note(ui, dnote, added == 0);
                else if (verr[0]) dp_viewer_ui_set_note(ui, verr, 1);
                play_ui_sound(host, s_menu_sounds, opts, added > 0 ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
              }
            }
            free(arr);
          }
        }
      }
      dp_host_clear_dialog(host);
    }

    uint32_t keys = ev.ui_keys;
    if (dp_viewer_ui_wants_text_input(ui)) {
      if (ev.text_input[0] == ' ') keys &= ~DP_UI_ACTIVATE;
      if (ev.text_input[0] || ev.text_backspace) {
        dp_viewer_ui_text_input(ui, ev.text_input, ev.text_backspace);
        keys &= (DP_UI_UP | DP_UI_DOWN | DP_UI_LEFT | DP_UI_RIGHT | DP_UI_ACTIVATE | DP_UI_BACK | DP_UI_NEXT_PANE);
        state_changed = 1;
      }
    }
    if (script_len > 0u && io_script_pos) {
      if (*io_script_pos < script_len) {
        keys |= parse_script_key(opts->ui_keys_script[(*io_script_pos)++]);
      } else {
        result = 0;
        break;
      }
    }

    if (mcfg.native_ui) {
      int ww = DP_VIEWER_UI_WIDTH, wh = DP_VIEWER_UI_HEIGHT;
      dp_host_menu_size(host, &ww, &wh);
      if (ww != prev_w || wh != prev_h) {
        prev_w = ww;
        prev_h = wh;
        state_changed = 1;
      }
      dp_viewer_ui_set_viewport(ui, ww, wh);
    }

    int wheel_y = 0;
    {
      int wnotches = 0, wpx = 0;
      consume_wheel_y_px(&ev, &wheel_rem, &wnotches, &wpx);
      if (wnotches != 0) {
        wheel_y = wnotches;
      } else if (wpx != 0) {
        int vw = ui->vp_w > 0 ? ui->vp_w : DP_VIEWER_UI_WIDTH;
        int vh = ui->vp_h > 0 ? ui->vp_h : DP_VIEWER_UI_HEIGHT;
        int ax = (ev.mouse_x >= 0 && ev.mouse_x < vw) ? ev.mouse_x : (vw - 96);
        int ay = (ev.mouse_y >= 0 && ev.mouse_y < vh) ? ev.mouse_y : (vh / 2);
        (void)dp_viewer_ui_pull(ui, doc, 1, ax, ay, 0, wpx);
      }
    }
    if (ev.finger.down || ev.finger.scroll_x != 0 || ev.finger.scroll_y != 0) {
      pad_pulling = 0;
      finger_moved(host, &ev, dp_viewer_ui_pull(ui, doc, ev.finger.landed, ev.finger.from_x, ev.finger.from_y,
                                                ev.finger.scroll_x, ev.finger.scroll_y));
    } else if (ev.pad_scroll_y != 0) {
      int pdy = scale_pad_scroll_px(ev.pad_scroll_y, dt_ms);
      int vw = ui->vp_w > 0 ? ui->vp_w : DP_VIEWER_UI_WIDTH;
      int vh = ui->vp_h > 0 ? ui->vp_h : DP_VIEWER_UI_HEIGHT;
      int in_parts = (ui->focus_pane == DP_VIEWER_PANE_PARTS);
      int ax, ay;
      if (vw < 700) {
        ax = vw / 2;
        ay = in_parts ? 140 : (vh - 110);
      } else {
        ax = in_parts ? 96 : (vw - 96);
        ay = vh / 2;
      }
      (void)dp_viewer_ui_pull(ui, doc, !pad_pulling, ax, ay, 0, pdy);
      pad_pulling = 1;
    } else {
      pad_pulling = 0;
    }

    int act = dp_viewer_ui_step_input(ui, doc, keys, ev.mouse_x, ev.mouse_y, ev.mouse_clicked, wheel_y);
    int wants_vtext = dp_viewer_ui_wants_text_input(ui);
    if (wants_vtext != was_search_text) {
      dp_host_set_text_input(host, wants_vtext);
      was_search_text = wants_vtext;
      state_changed = 1;
    }
    if (act != DP_VIEWER_ACT_NONE) state_changed = 1;
    int ui_snd = dp_viewer_ui_take_sound(ui);
    if (act == DP_VIEWER_ACT_THEME && theme) {
      char tnote[128];
      theme_state_cycle(theme, host, tnote, sizeof tnote);
      dp_viewer_ui_set_theme(ui, theme->pref, theme->mode);
      dp_viewer_ui_set_note(ui, tnote, 0);
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_TICK);
    } else if (act == DP_VIEWER_ACT_SOUND) {
      toggle_ui_menu_sounds(host, opts);
      dp_viewer_ui_set_note(ui, s_menu_sounds ? "Menu sounds: On" : "Menu sounds: Off", 0);
    } else if (act == DP_VIEWER_ACT_PICK_FILE && !load_job && copies && copies->slot_count > 0u) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_OPEN);
      int tag = 0;
      const char *ext = copies->info ? copies->info->copies[tag].extensions : NULL;
      int allow_many = copies->slot_count > 1u || copies->slots[tag].kind == DP_COPY_DISC;
      dp_host_open_file_dialog(host, copies->slots[tag].label, ext, allow_many, tag);
    } else if (act == DP_VIEWER_ACT_UPDATE_SHEET) {
      (void)dp_viewer_update_sheet(doc, ui->palette_idx, ui->bpp_mode, ui->offset_page);
      sync_viewer_sheet_meta(ui, doc);
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_TICK);
    } else if (act == DP_VIEWER_ACT_VOLUME) {
      if (ui_snd >= 0) play_ui_sound(host, s_menu_sounds, opts, ui_snd);
    } else if (act == DP_VIEWER_ACT_STOP_AUDIO) {
      playing_sound = -1;
      mix_finished = 0;
      play_phase = 0.0;
      dp_host_clear_audio(host);
      dp_viewer_ui_set_playback(ui, -1, 0.0f, 0.0f);
    } else if (act == DP_VIEWER_ACT_TOGGLE_PLAY) {
      if (playing_sound == ui->sound_idx) {
        playing_sound = -1;
        mix_finished = 0;
        play_phase = 0.0;
        dp_host_clear_audio(host);
        dp_viewer_ui_set_playback(ui, -1, 0.0f, 0.0f);
      } else if (ui->sound_idx >= 0 && (uint32_t)ui->sound_idx < doc->sound_count) {
        dp_host_clear_audio(host);
        playing_sound = ui->sound_idx;
        mix_finished = 0;
        play_phase = 0.0;
        const dp_viewer_sound *snd = &doc->sounds[playing_sound];
        float dur_s = snd->sample_rate > 0u ? ((float)snd->sample_count / (float)snd->sample_rate) : 0.0f;
        dp_viewer_ui_set_playback(ui, playing_sound, 0.0f, dur_s);
      }
    } else if (act == DP_VIEWER_ACT_SEEK) {
      if (ui->sound_idx >= 0 && (uint32_t)ui->sound_idx < doc->sound_count) {
        const dp_viewer_sound *snd = &doc->sounds[ui->sound_idx];
        float sp = ui->seek_phase < 0.0f ? 0.0f : (ui->seek_phase > 1.0f ? 1.0f : ui->seek_phase);
        dp_host_clear_audio(host);
        playing_sound = ui->sound_idx;
        mix_finished = 0;
        play_phase = (double)sp * (double)snd->sample_count;
        float dur_s = snd->sample_rate > 0u ? ((float)snd->sample_count / (float)snd->sample_rate) : 0.0f;
        dp_viewer_ui_set_playback(ui, playing_sound, sp, dur_s);
      }
    } else if (act == DP_VIEWER_ACT_BACK) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_CLOSE);
      if (animate_view) dp_viewer_ui_begin_close(ui, current_ui_motion());
    } else if (ui_snd >= 0) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd);
    }

    if (playing_sound >= 0 && (uint32_t)playing_sound < doc->sound_count) {
      state_changed = 1;
      const dp_viewer_sound *snd = &doc->sounds[playing_sound];
      dp_audio_stats astats;
      dp_host_audio_stats(host, &astats);
      int need = 0;
      if (!async_io) {
        need = mix_finished ? 0 : 800;
      } else if (!mix_finished) {
        int target = astats.target_frames > 0u ? (int)astats.target_frames : 2400;
        int want = target + 1024;
        if (want > VIEWER_MIX_CAP) want = VIEWER_MIX_CAP;
        if (astats.queued_frames < (uint64_t)want) {
          need = (int)((uint64_t)want - astats.queued_frames);
          if (need > VIEWER_MIX_CAP) need = VIEWER_MIX_CAP;
        }
      }
      if (need > 0) {
        int active = dp_viewer_mix_preview(snd, &play_phase, 48000.0, mix_l, mix_r, need);
        float vgain = (float)dp_viewer_ui_volume(ui) / 100.0f;
        if (vgain < 0.0f) vgain = 0.0f;
        if (vgain > 1.0f) vgain = 1.0f;
        if (vgain < 0.999f) {
          for (int si = 0; si < need; si++) {
            mix_l[si] *= vgain;
            mix_r[si] *= vgain;
          }
        }
        dp_host_push_audio(host, mix_l, mix_r, need);
        if (!active) mix_finished = 1;
      }
      if (mix_finished && (!async_io || astats.queued_frames == 0u)) {
        playing_sound = -1;
        mix_finished = 0;
        play_phase = 0.0;
        dp_viewer_ui_set_playback(ui, -1, 0.0f, 0.0f);
      } else {
        float dur_s = snd->sample_rate > 0u ? ((float)snd->sample_count / (float)snd->sample_rate) : 0.0f;
        double heard_phase = play_phase;
        if (async_io && astats.queued_frames > 0u && snd->sample_rate > 0u) {
          double queued_src = (double)astats.queued_frames * ((double)snd->sample_rate / 48000.0);
          heard_phase = play_phase > queued_src ? (play_phase - queued_src) : 0.0;
        }
        float ph = snd->sample_count > 0u ? (float)(heard_phase / (double)snd->sample_count) : 0.0f;
        if (ph < 0.0f) ph = 0.0f;
        if (ph > 1.0f) ph = 1.0f;
        dp_viewer_ui_set_playback(ui, playing_sound, ph, dur_s);
      }
    }

    if (state_changed) settle_ms = 260u;
    int can_idle = (async_io && !dump_viewer_file && !load_job && playing_sound < 0 && settle_ms == 0u &&
                    !dp_viewer_ui_is_animating(ui) && !ev.mouse_down && !ev.finger.down &&
                    act == DP_VIEWER_ACT_NONE) ? 1 : 0;
    if (can_idle) {
      (void)dp_host_wait_event_timeout(host, 250);
      last_frame_ns = dp_host_now_ns();
      dt_ms = 16u;
      continue;
    }

    uint32_t tick_dt = (!opts || opts->headless || opts->ui_keys_script) ? 16u : dt_ms;
    dp_viewer_ui_tick(ui, tick_dt);
    dp_viewer_ui_set_bar(ui, s_logo_pose, s_logo_colour, s_menu_sounds, cur_pad);
    dp_frame frame;
    dp_viewer_ui_render(ui, doc, &frame);
    if (!ui_present(host, &frame, tick_dt)) {
      result = -1;
      break;
    }
    if (dump_viewer_file) write_frame_pixels(dump_viewer_file, host, &frame);
    if (settle_ms > tick_dt) settle_ms -= tick_dt;
    else settle_ms = 0u;

    if ((!animate_view && act == DP_VIEWER_ACT_BACK) || dp_viewer_ui_close_done(ui)) {
      result = 0;
      break;
    }
    if (!opts || !opts->ui_keys_script) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  if (was_search_text) dp_host_set_text_input(host, 0);
  viewer_load_job_cancel(load_job);
  dp_host_clear_audio(host);
  dp_viewer_free(doc);
  dp_viewer_ui_free(ui);
  free(mix_r);
  free(mix_l);
  free(ui);
  free(doc);
  return result;
}

static const char *effective_server_url(
  const launcher_opts *opts,
  const dp_profile *profile,
  int use_profile
) {
  if (opts && opts->server_url_set && opts->server_url_arg[0]) return opts->server_url_arg;
  if (use_profile && profile && profile->settings.server_url[0]) return profile->settings.server_url;
  return DP_PROFILE_DEFAULT_SERVER;
}

/* How long a browser on its way to a report is waited for once the launcher closes, its window already gone. */
#define REPORT_LAST_WAIT_MS 10000

/**
 * Sends a report the player asked to: with their sign-in, when they have one with this server, or else through their
 * browser where the site checks that a person sends it. Returns 1 when it went or their browser has it to send, and
 * `out_res` says how it went either way.
 */
static int send_report(
  dp_host *host,
  const launcher_opts *opts,
  const dp_report_session *session,
  dp_report_reason reason,
  const dp_profile *profile,
  const dp_profile_auth *auth,
  int use_profile,
  dp_report_send_result *out_res
) {
  const char *srv = effective_server_url(opts, profile, use_profile);
  const char *dir = (use_profile && profile && profile->reports_dir[0]) ? profile->reports_dir : NULL;
  const char *token = (use_profile && dp_sync_is_signed_in_for_server(auth, srv)) ? auth->token : NULL;
  if (dp_report_send(session, reason, srv, token, dir, out_res)) return 1;
  if (out_res->status != DP_REPORT_SEND_NEEDS_BROWSER || opts->headless) return 0;

  char url[96];
  char err[256];
  if (!dp_report_hand_over(session, reason, srv, url, sizeof url, err, sizeof err)) return 0;
  if (!dp_host_open_url(host, url)) {
    (void)dp_net_serve_end(0);
    return 0;
  }
  out_res->status = DP_REPORT_SEND_IN_BROWSER;
  snprintf(out_res->message, sizeof out_res->message, "Your browser is opening to send it. Saved on this computer too.");
  return 1;
}

typedef struct report_send_job {
  dp_bg_mutex mu;
  dp_report_session session;
  dp_report_reason reason;
  char server_url[256];
  char token[128];
  char reports_dir[DP_PROFILE_PATH_MAX];
  dp_report_send_result res;
  int ok;
  int done;
  int canceled;
} report_send_job;

static void report_send_job_destroy(report_send_job *job) {
  if (!job) return;
  dp_report_session_free(&job->session);
  dp_bg_mutex_destroy(&job->mu);
  free(job);
}

static void report_send_job_run(void *arg) {
  report_send_job *job = (report_send_job *)arg;
  int ok = dp_report_send(
    &job->session,
    job->reason,
    job->server_url,
    job->token[0] ? job->token : NULL,
    job->reports_dir[0] ? job->reports_dir : NULL,
    &job->res
  );
  dp_bg_mutex_lock(&job->mu);
  job->ok = ok;
  job->done = 1;
  int free_here = job->canceled;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) report_send_job_destroy(job);
}

static int report_session_clone(const dp_report_session *src, dp_report_session *dst) {
  memset(dst, 0, sizeof *dst);
  if (!src) return 1;
  *dst = *src;
  dst->initial_save = NULL;
  dst->changes = NULL;
  dst->change_cap = 0u;
  if (src->initial_save && src->initial_save_size > 0u) {
    dst->initial_save = (uint8_t *)malloc(src->initial_save_size);
    if (!dst->initial_save) return 0;
    memcpy(dst->initial_save, src->initial_save, src->initial_save_size);
  }
  if (src->changes && src->change_count > 0u) {
    dst->changes = (dp_report_change *)malloc((size_t)src->change_count * sizeof(dp_report_change));
    if (!dst->changes) {
      free(dst->initial_save);
      dst->initial_save = NULL;
      return 0;
    }
    memcpy(dst->changes, src->changes, (size_t)src->change_count * sizeof(dp_report_change));
    dst->change_cap = src->change_count;
  }
  return 1;
}

static report_send_job *report_send_job_start(
  const launcher_opts *opts,
  const dp_report_session *session,
  dp_report_reason reason,
  const dp_profile *profile,
  const dp_profile_auth *auth,
  int use_profile
) {
  report_send_job *job = (report_send_job *)calloc(1u, sizeof *job);
  if (!job) return NULL;
  if (!dp_bg_mutex_init(&job->mu)) {
    free(job);
    return NULL;
  }
  if (!report_session_clone(session, &job->session)) {
    report_send_job_destroy(job);
    return NULL;
  }
  job->reason = reason;
  const char *srv = effective_server_url(opts, profile, use_profile);
  snprintf(job->server_url, sizeof job->server_url, "%s", srv ? srv : DP_PROFILE_DEFAULT_SERVER);
  if (use_profile && profile && profile->reports_dir[0]) {
    snprintf(job->reports_dir, sizeof job->reports_dir, "%s", profile->reports_dir);
  }
  if (use_profile && dp_sync_is_signed_in_for_server(auth, job->server_url)) {
    snprintf(job->token, sizeof job->token, "%s", auth->token);
  }
  if (!dp_bg_spawn(report_send_job_run, job)) {
    report_send_job_destroy(job);
    return NULL;
  }
  return job;
}

static int report_send_job_finish(
  dp_host *host,
  const launcher_opts *opts,
  report_send_job *job,
  dp_report_send_result *out_res
) {
  *out_res = job->res;
  int went = job->ok;
  if (!went && out_res->status == DP_REPORT_SEND_NEEDS_BROWSER && !(opts && opts->headless)) {
    char url[96];
    char herr[256];
    if (dp_report_hand_over(&job->session, job->reason, job->server_url, url, sizeof url, herr, sizeof herr)) {
      if (dp_host_open_url(host, url)) {
        out_res->status = DP_REPORT_SEND_IN_BROWSER;
        snprintf(out_res->message, sizeof out_res->message,
                 "Your browser is opening to send it. Saved on this computer too.");
        went = 1;
      } else {
        (void)dp_net_serve_end(0);
      }
    }
  }
  report_send_job_destroy(job);
  return went;
}

static void report_send_job_cancel(report_send_job *job) {
  if (!job) return;
  dp_bg_mutex_lock(&job->mu);
  int free_here = job->done;
  if (!free_here) job->canceled = 1;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) report_send_job_destroy(job);
}

static int run_report_screen(
  dp_host *host,
  const dp_report_session *session,
  dp_profile *profile,
  const dp_profile_auth *auth,
  int use_profile,
  launcher_theme_state *theme,
  const launcher_opts *opts,
  int in_session,
  size_t *io_script_pos,
  FILE *dump_report_file,
  const dp_frame *underlay,
  int opened_by_key,
  int *out_window_closed
) {
  if (out_window_closed) *out_window_closed = 0;

  dp_host_config mcfg;
  menu_host_config_for(host, opts, theme, "Report a problem - Dreamports", &mcfg);
  char err[512];
  if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }

  dp_report_ui *ui = (dp_report_ui *)malloc(sizeof *ui);
  if (!ui) return -1;
  dp_report_ui_init(ui, in_session);
  if (session) {
    dp_report_ui_set_save_omitted_bytes(ui, session->omitted_save_bytes);
    dp_report_ui_sync_session(ui, session);
  }
  if (theme) dp_report_ui_set_theme(ui, theme->pref, theme->mode);
  if (interactive_keyed_open(opts, opened_by_key)) dp_report_ui_set_keyed(ui, 1);

  int can_send = (session && session->frames >= DP_REPORT_FEWEST_FRAMES) ? 1 : 0;
  int report_sent = 0;
  dp_report_ui_set_send_state(ui, can_send, 0, 0);

  int animate_view = (underlay && underlay->pixels && views_move(opts, opts->ui_keys_script != NULL)) ? 1 : 0;
  if (animate_view) {
    dp_report_ui_begin_open(ui, underlay->pixels, underlay->width, underlay->height, current_ui_motion());
  }

  size_t script_len = opts->ui_keys_script ? strlen(opts->ui_keys_script) : 0u;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  float wheel_rem = 0.0f;
  report_send_job *send_job = NULL;
  int async_io = (!opts->headless && !opts_script_active(opts)) ? 1 : 0;
  int prev_mx = -32000, prev_my = -32000;
  int prev_w = 0, prev_h = 0, prev_pad = -1, prev_imode = -1;
  uint32_t settle_ms = 260u;
  int need_first_draw = 1;
  int result = 0;

  for (;;) {
    int state_changed = need_first_draw;
    need_first_draw = 0;

    if (send_job) {
      dp_bg_mutex_lock(&send_job->mu);
      int done = send_job->done;
      dp_bg_mutex_unlock(&send_job->mu);
      if (done) {
        dp_report_send_result sres;
        int went = report_send_job_finish(host, opts, send_job, &sres);
        send_job = NULL;
        if (sres.status == DP_REPORT_SEND_OK || sres.status == DP_REPORT_SEND_IN_BROWSER) {
          report_sent = 1;
        }
        dp_report_ui_set_send_state(ui, can_send, 0, report_sent);
        dp_report_ui_set_note_kind(ui, sres.message, went ? 1 : 2);
        play_ui_sound(host, s_menu_sounds, opts, went ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
        state_changed = 1;
      }
    }

    if (ui_script_before_poll(host)) {
      result = 0;
      break;
    }
    dp_host_events ev;
    poll_panel(host, &ev, 0);
    if (host_events_active(&ev, &prev_mx, &prev_my)) state_changed = 1;
    theme_state_sync_from_host(theme, host, &ev);
    if (theme) dp_report_ui_set_theme(ui, theme->pref, theme->mode);
    dp_ui_input_mode cur_imode = dp_host_input_mode(host);
    int cur_pad = dp_host_gamepad_connected(host);
    if ((int)cur_imode != prev_imode || cur_pad != prev_pad) {
      prev_imode = (int)cur_imode;
      prev_pad = cur_pad;
      state_changed = 1;
    }
    dp_report_ui_set_input_mode(ui, cur_imode);
    dp_report_ui_set_mouse_down(ui, ev.mouse_down);
    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      result = 0;
      break;
    }

    uint32_t keys = ev.ui_keys;
    if (script_len > 0u) {
      if (*io_script_pos < script_len) {
        keys |= parse_script_key(opts->ui_keys_script[(*io_script_pos)++]);
      } else {
        result = 0;
        break;
      }
    }

    if (mcfg.native_ui) {
      int ww = DP_REPORT_UI_WIDTH, wh = DP_REPORT_UI_HEIGHT;
      dp_host_menu_size(host, &ww, &wh);
      if (ww != prev_w || wh != prev_h) {
        prev_w = ww;
        prev_h = wh;
        state_changed = 1;
      }
      dp_report_ui_set_viewport(ui, ww, wh);
    }
    {
      int wnotches = 0, wpx = 0;
      consume_wheel_y_px(&ev, &wheel_rem, &wnotches, &wpx);
      if (wnotches != 0) (void)dp_report_ui_scroll_wheel(ui, wnotches);
      if (wpx != 0) (void)dp_report_ui_scroll_pixels(ui, wpx);
    }
    if (ev.pad_scroll_y != 0) (void)dp_report_ui_scroll_pixels(ui, scale_pad_scroll_px(ev.pad_scroll_y, dt_ms));
    if (ev.finger.scroll_y != 0) finger_moved(host, &ev, dp_report_ui_scroll_pixels(ui, ev.finger.scroll_y));

    int act = dp_report_ui_step_input_for(ui, session, keys, ev.mouse_x, ev.mouse_y, ev.mouse_clicked);
    if (act != DP_REPORT_ACT_NONE) state_changed = 1;
    int ui_snd = dp_report_ui_take_sound(ui);
    if (act == DP_REPORT_ACT_THEME && theme) {
      char tnote[128];
      theme_state_cycle(theme, host, tnote, sizeof tnote);
      dp_report_ui_set_theme(ui, theme->pref, theme->mode);
      dp_report_ui_set_note_kind(ui, tnote, 0);
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_TICK);
    } else if (act == DP_REPORT_ACT_SOUND) {
      toggle_ui_menu_sounds(host, opts);
      dp_report_ui_set_note_kind(ui, s_menu_sounds ? "Menu sounds: On" : "Menu sounds: Off", 0);
    } else if (act == DP_REPORT_ACT_TOGGLE_SAVE) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : (dp_report_ui_include_save(ui) ? DP_UI_SND_ON : DP_UI_SND_OFF));
    } else if (act == DP_REPORT_ACT_OPEN_FOLDER) {
      if (ui->saved_folder[0] && !opts->headless) {
        char furl[DP_PROFILE_PATH_MAX + 32u];
        format_file_url(ui->saved_folder, furl, sizeof furl);
        if (!furl[0] || !dp_host_open_url(host, furl)) {
          dp_report_ui_set_note_kind(ui, "Could not open the reports folder.", 2);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
        } else {
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_OPEN);
        }
      } else {
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
      }
    } else if (act == DP_REPORT_ACT_SAVE_FILE) {
      char saved[DP_PROFILE_PATH_MAX];
      char serr[256];
      const char *dir = (use_profile && profile && profile->reports_dir[0]) ? profile->reports_dir : ".";
      dp_report_session eff_sess;
      const dp_report_session *use_sess = session;
      if (session && !dp_report_ui_include_save(ui)) {
        eff_sess = *session;
        eff_sess.initial_save = NULL;
        eff_sess.initial_save_size = 0u;
        eff_sess.save_attached = 0;
        use_sess = &eff_sess;
      }
      if (dp_report_save_to_profile(use_sess, ui->reason, dir, saved, sizeof saved, serr, sizeof serr)) {
        const char *base = extract_basename(saved);
        char msg[256];
        snprintf(msg, sizeof msg, "Saved %.160s (+ replay) in your reports folder.",
                 (base && base[0]) ? base : "report");
        dp_report_ui_set_saved_folder(ui, dir);
        dp_report_ui_set_note_kind(ui, msg, 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_ON);
      } else {
        dp_report_ui_set_note_kind(ui, serr[0] ? serr : "Could not save report.", 2);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
      }
    } else if (act == DP_REPORT_ACT_SEND && !send_job) {
      dp_report_session eff_sess;
      const dp_report_session *use_sess = session;
      if (session && !dp_report_ui_include_save(ui)) {
        eff_sess = *session;
        eff_sess.initial_save = NULL;
        eff_sess.initial_save_size = 0u;
        eff_sess.save_attached = 0;
        use_sess = &eff_sess;
      }
      if (async_io) {
        send_job = report_send_job_start(opts, use_sess, ui->reason, profile, auth, use_profile);
        if (send_job) {
          dp_report_ui_set_send_state(ui, can_send, 1, 0);
          dp_report_ui_set_note_kind(ui, "Sending your report...", 0);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
        } else {
          dp_report_ui_set_note_kind(ui, "Could not start sending report.", 2);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      } else {
        dp_frame going;
        dp_report_ui_set_send_state(ui, can_send, 1, 0);
        dp_report_ui_set_note_kind(ui, "Sending your report...", 0);
        dp_report_ui_render(ui, use_sess, &going);
        (void)ui_present(host, &going, 16u);
        dp_report_send_result sres;
        int went = send_report(host, opts, use_sess, ui->reason, profile, auth, use_profile, &sres);
        if (sres.status == DP_REPORT_SEND_OK || sres.status == DP_REPORT_SEND_IN_BROWSER) {
          report_sent = 1;
        }
        dp_report_ui_set_send_state(ui, can_send, 0, report_sent);
        dp_report_ui_set_note_kind(ui, sres.message, went ? 1 : 2);
        play_ui_sound(host, s_menu_sounds, opts, went ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
        last_frame_ns = 0ULL;
        dt_ms = 16u;
      }
    } else if (act == DP_REPORT_ACT_BACK) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_CLOSE);
      if (animate_view) dp_report_ui_begin_close(ui, current_ui_motion());
    } else if (ui_snd >= 0) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd);
    }

    if (state_changed) settle_ms = 260u;
    int can_idle = (async_io && !dump_report_file && !send_job && settle_ms == 0u &&
                    !dp_report_ui_is_animating(ui) && !ev.mouse_down && !ev.finger.down &&
                    act == DP_REPORT_ACT_NONE) ? 1 : 0;
    if (can_idle) {
      (void)dp_host_wait_event_timeout(host, 250);
      last_frame_ns = dp_host_now_ns();
      dt_ms = 16u;
      continue;
    }

    uint32_t tick_dt = (opts->headless || opts->ui_keys_script) ? 16u : dt_ms;
    dp_report_ui_tick(ui, tick_dt);
    dp_report_ui_set_bar(ui, s_logo_pose, s_logo_colour, s_menu_sounds, cur_pad);
    dp_frame frame;
    dp_report_ui_render(ui, session, &frame);
    if (!ui_present(host, &frame, tick_dt)) {
      result = -1;
      break;
    }
    if (dump_report_file) write_frame_pixels(dump_report_file, host, &frame);
    if (settle_ms > tick_dt) settle_ms -= tick_dt;
    else settle_ms = 0u;

    if ((!animate_view && act == DP_REPORT_ACT_BACK) || dp_report_ui_close_done(ui)) {
      result = 0;
      break;
    }
    if (!opts_script_active(opts)) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  report_send_job_cancel(send_job);
  dp_report_ui_free(ui);
  free(ui);
  return result;
}

enum {
  SETTINGS_DIALOG_EXPORT = 1001,
  SETTINGS_DIALOG_IMPORT = 1002,
  SETTINGS_DIALOG_SAVE_EXPORT = 1003
};

static int has_dpprofile_ext(const char *path) {
  if (!path) return 0;
  size_t len = strlen(path);
  const char *suf = ".dpprofile";
  size_t slen = 10u;
  if (len < slen) return 0;
  const char *tail = path + (len - slen);
  for (size_t i = 0u; i < slen; i++) {
    char a = tail[i];
    if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
    if (a != suf[i]) return 0;
  }
  return 1;
}

static void sync_catalog_extras_from_profile(dp_catalog *cat, const dp_profile *profile) {
  if (!cat || !profile) return;
  for (uint32_t i = 0u; i < cat->count; i++) {
    dp_catalog_game *g = &cat->games[i];
    for (uint32_t e = 0u; e < g->extra_count; e++) {
      int val = 0;
      if (dp_profile_get_extra(&profile->settings, g->game_id, g->extras[e].id, &val)) {
        g->extras[e].enabled = (val && g->extras[e].available) ? 1 : 0;
      }
    }
  }
}

static void reload_profile_live(
  dp_profile *profile,
  int use_profile,
  launcher_opts *opts,
  launcher_theme_state *theme,
  dp_controls_store *controls,
  dp_achievements_store *achievements,
  const char *ach_store_path,
  dp_catalog *cat,
  dp_host *host
) {
  if (!use_profile || !profile) return;
  char err[256];
  if (dp_profile_load_settings(profile, err, sizeof err)) {
    if (opts) {
      opts->volume = profile->settings.volume;
      opts->muted = profile->settings.muted;
      opts->integer_scale = profile->settings.integer_scale;
      opts->display_scale = profile->settings.display_scale ? profile->settings.display_scale : DP_DISPLAY_SCALE_1X;
      opts->window_scale = profile->settings.window_scale;
      opts->touch_mode = (dp_touch_mode)profile->settings.touch_mode;
      if (host) {
        dp_host_set_volume(host, opts->volume);
        dp_host_set_muted(host, opts->muted);
        apply_host_global_prefs(host, profile, use_profile);
      }
    }
    if (theme) {
      theme->pref = dp_theme_pref_parse(profile->settings.theme, NULL);
      theme_state_refresh(theme);
      if (host) dp_host_set_clear_color(host, dp_theme_palette_for(theme->mode)->page);
    }
  }
  if (controls) (void)dp_controls_load(controls, profile->controls_path, err, sizeof err);
  if (achievements) {
    const char *ap = ach_store_path ? ach_store_path : profile->achievements_path;
    (void)dp_achievements_load(achievements, ap, err, sizeof err);
  }
  if (cat) {
    sync_catalog_extras_from_profile(cat, profile);
    dp_catalog_sync_achievements(cat, achievements);
  }
}

static void format_archive_note(
  const char *verb,
  const dp_profile_archive_summary *sum,
  char *out,
  size_t out_sz
) {
  if (!out || out_sz == 0u) return;
  uint32_t trophies = (strcmp(verb, "exported") == 0) ? sum->achievement_count : sum->achievement_added;
  if (sum->backup_count > 0u) {
    snprintf(out, out_sz, "Profile %s (%u saves, %u trophies, %u backups)",
             verb, (unsigned)sum->save_count, (unsigned)trophies, (unsigned)sum->backup_count);
  } else {
    snprintf(out, out_sz, "Profile %s (%u saves, %u trophies)",
             verb, (unsigned)sum->save_count, (unsigned)trophies);
  }
}

static void play_ui_sound(
  dp_host *host,
  int menu_sounds,
  const launcher_opts *opts,
  int kind
) {
  if (!host || !menu_sounds || !opts || opts->muted || opts->headless || opts->ui_keys_script || kind < 0) {
    return;
  }
  enum { UI_SND_CAP = 16384 };
  static float s_ui_snd_l[UI_SND_CAP];
  static float s_ui_snd_r[UI_SND_CAP];
  double out_rate = dp_host_output_rate(host);
  if (!(out_rate > 0.0)) out_rate = 48000.0;
  int n = dp_ui_sound_synth((dp_ui_sound_kind)kind, out_rate, s_ui_snd_l, s_ui_snd_r, UI_SND_CAP);
  if (n > 0) {
    int mv = effective_menu_sound_volume();
    if (mv <= 0) return;
    if (mv < 100) {
      float g = (float)mv / 100.0f;
      for (int i = 0; i < n; i++) {
        s_ui_snd_l[i] *= g;
        s_ui_snd_r[i] *= g;
      }
    }
    int bypass_mute = (kind == DP_UI_SND_OFF) ? 1 : 0;
    (void)dp_host_play_ui_sound(host, s_ui_snd_l, s_ui_snd_r, n, bypass_mute);
  }
}

/* whether Dive flew a picture as the last game started: its way off the game, and back over it, are the same picture's */
static int s_dive_flew;
static uint64_t s_launch_began_ns;

/*
 * Draws and presents the delayed "Opening <title>..." launch cover (.game-cover)
 * when a game launch has crossed 700 ms since cover completed. Returns 1 if the
 * user cancelled launch via Esc / B / clicking Back after 6000 ms, -1 on window
 * close, or 0 to continue launching.
 */
static int maybe_present_opening_cover(
  dp_host *host,
  uint32_t **io_pixels,
  size_t *io_cap,
  const char *title,
  const dp_profile *profile,
  int use_profile,
  int *io_shown,
  int *out_window_closed
) {
  if (!host || !s_launch_began_ns) return 0;
  uint64_t now = dp_host_now_ns();
  if (now <= s_launch_began_ns) return 0;
  uint64_t elapsed_ms = (now - s_launch_began_ns) / 1000000ULL;
  if (elapsed_ms < 700ULL) return 0;

  int w = 0, h = 0;
  dp_host_menu_size(host, &w, &h);
  if (w <= 0 || h <= 0) return 0;
  size_t need = (size_t)w * (size_t)h;
  if (need > *io_cap) {
    uint32_t *np = (uint32_t *)realloc(*io_pixels, need * sizeof(uint32_t));
    if (!np) return 0;
    *io_pixels = np;
    *io_cap = need;
  }

  dp_logo_pose pose = (use_profile && profile) ? dp_logo_pose_parse(profile->settings.logo_pose, NULL) : DP_LOGO_POSE_LEAP;
  dp_logo_colour colour = (use_profile && profile) ? dp_logo_colour_parse(profile->settings.logo_colour, NULL) : DP_LOGO_COLOUR_DEEP;
  dp_motion_pref motion = (use_profile && profile) ? dp_motion_parse(profile->settings.motion, NULL) : DP_MOTION_FULL;
  dp_ui_input_mode imode = dp_host_input_mode(host);

  int back_rect[4] = {0, 0, 0, 0};
  uint32_t ems = elapsed_ms > 0xFFFFFFFFULL ? 0xFFFFFFFFu : (uint32_t)elapsed_ms;
  dp_ui_draw_opening_cover(*io_pixels, w, h, title, ems, pose, colour, motion, imode, 0, ems >= 6000u ? 1 : 0, dp_mark_draw, back_rect);
  dp_frame f;
  f.pixels = *io_pixels;
  f.width = w;
  f.height = h;
  f.stride_pixels = w;
  if (dp_host_set_cover(host, &f)) {
    (void)dp_host_present_again(host);
    if (io_shown) *io_shown = 1;
  }

  dp_host_events ev;
  dp_host_poll(host, &ev);
  dp_ui_set_pad_style(effective_pad_style(ev.pad_style));
  if (ev.quit) {
    if (out_window_closed) *out_window_closed = 1;
    return -1;
  }
  if (ems >= 6000u) {
    if (ev.escape_pressed || (ev.ui_keys & DP_UI_BACK) != 0u) return 1;
    if (ev.mouse_clicked && back_rect[2] > 0 && back_rect[3] > 0 &&
        ev.menu_mouse_x >= back_rect[0] && ev.menu_mouse_x < back_rect[0] + back_rect[2] &&
        ev.menu_mouse_y >= back_rect[1] && ev.menu_mouse_y < back_rect[1] + back_rect[3]) {
      return 1;
    }
  }
  return 0;
}

/* The game's half of a transition at `t` of its length, laid over the whole window as the host's cover. */
static int game_fx_cover(
  dp_host *host,
  uint32_t **io_pixels,
  size_t *io_cap,
  const dp_media_frame *picture,
  dp_transition_kind kind,
  dp_fx_phase phase,
  float t
) {
  int w = 0, h = 0;
  dp_host_menu_size(host, &w, &h);
  if (w <= 0 || h <= 0) return 0;
  size_t need = (size_t)w * (size_t)h;
  if (need > *io_cap) {
    uint32_t *np = (uint32_t *)realloc(*io_pixels, need * sizeof(uint32_t));
    if (!np) return 0;
    *io_pixels = np;
    *io_cap = need;
  }
  dp_transition_layer(*io_pixels, w, h, picture, kind, phase, t);
  dp_frame f;
  f.pixels = *io_pixels;
  f.width = w;
  f.height = h;
  f.stride_pixels = w;
  return dp_host_set_cover(host, &f);
}

/* The menu's half of a transition: the way to night as a game starts, and the way back off the menu after it.
   Told by the clock at the site's lengths (the site's first launcher); Calm fades through night.
   Returns 0 if the window closed during the transition, 1 otherwise. */
static int play_catalog_transition(
  dp_host *host,
  const dp_frame *menu_frame,
  const dp_catalog_game *game,
  const dp_catalog_ui *ui,
  dp_transition_kind kind,
  dp_motion_pref motion,
  dp_theme_mode mode,
  const launcher_opts *opts,
  int entering,
  int *out_window_closed
) {
  if (out_window_closed) *out_window_closed = 0;
  if (!host || !menu_frame || !menu_frame->pixels || !ui || !opts || opts->headless || opts->ui_keys_script) {
    return 1;
  }
  dp_canvas_settle(menu_frame->pixels);
  int w = menu_frame->width > 0 ? menu_frame->width : DP_CATALOG_WIDTH;
  int h = menu_frame->height > 0 ? menu_frame->height : DP_CATALOG_HEIGHT;
  size_t px_count = (size_t)w * (size_t)h;
  uint32_t *tmp = (uint32_t *)malloc(px_count * sizeof(uint32_t));
  if (!tmp) return 1;

  if (motion == DP_MOTION_CALM) kind = DP_TRANSITION_FADE;
  /* Dive flies the game's picture from its page; with none showing it fades */
  const dp_media_frame *preview = (game && game->preview.frame_count > 0u && ui->show_w > 0 && ui->show_h > 0)
    ? &game->preview.frames[0] : NULL;
  dp_fx_phase phase = entering ? DP_FX_COVER : DP_FX_UNCOVER;
  if (kind == DP_TRANSITION_DIVE && !preview) kind = DP_TRANSITION_FADE;
  if (entering) s_dive_flew = (kind == DP_TRANSITION_DIVE);
  const double total_ms = (double)dp_transition_ms(kind, phase);
  const dp_theme_palette *pal = dp_theme_palette_for(mode);
  uint64_t last_frame_ns = 0ULL;
  const uint64_t began_ns = dp_host_now_ns();
  int ok = 1;
  for (;;) {
    dp_host_events fev;
    dp_host_poll(host, &fev);
    dp_ui_set_pad_style(effective_pad_style(fev.pad_style));
    if (fev.quit) {
      if (out_window_closed) *out_window_closed = 1;
      ok = 0;
      break;
    }
    double ms = (double)(dp_host_now_ns() - began_ns) / 1000000.0;
    float t = ms >= total_ms ? 1.0f : (float)(ms / total_ms);
    dp_transition_render(
      tmp,
      w,
      h,
      menu_frame->pixels,
      NULL,
      preview,
      ui->show_x,
      ui->show_y,
      ui->show_w,
      ui->show_h,
      pal->page,
      kind,
      phase,
      t
    );
    dp_frame f;
    f.pixels = tmp;
    f.width = w;
    f.height = h;
    f.stride_pixels = w;
    if (!ui_present(host, &f, 16u)) break;
    if (t >= 1.0f) break;
    dp_host_pace_ui_frame(host, &last_frame_ns, NULL);
  }
  if (ok) {
    if (entering) s_launch_began_ns = dp_host_now_ns();
    else s_launch_began_ns = 0ULL;
  }
  free(tmp);
  return ok;
}

typedef struct settings_look_state {
  int menu_sounds;
  dp_motion_pref motion;
  int early_dreamports;
  dp_transition_kind transition;
  dp_logo_pose pose;
  dp_logo_colour colour;
} settings_look_state;

static void settings_look_sync(settings_look_state *st, const dp_profile *profile, int use_profile) {
  if (!st) return;
  if (use_profile && profile) {
    st->menu_sounds = profile->settings.menu_sounds ? 1 : 0;
    st->motion = dp_motion_parse(profile->settings.motion, NULL);
    st->early_dreamports = profile->settings.early_dreamports ? 1 : 0;
    st->transition = dp_transition_parse(profile->settings.transition, NULL);
    st->pose = dp_logo_pose_parse(profile->settings.logo_pose, NULL);
    st->colour = dp_logo_colour_parse(profile->settings.logo_colour, NULL);
  } else {
    st->menu_sounds = 0;
    st->motion = DP_MOTION_FULL;
    st->early_dreamports = 0;
    st->transition = DP_TRANSITION_PIXELS;
    st->pose = DP_LOGO_POSE_LEAP;
    st->colour = DP_LOGO_COLOUR_DEEP;
  }
}

typedef struct game_lifecycle_ctx {
  dp_host *host;
  dp_profile *profile;
  int use_profile;
} game_lifecycle_ctx;

static void on_game_lifecycle(void *userdata) {
  game_lifecycle_ctx *ctx = (game_lifecycle_ctx *)userdata;
  if (!ctx) return;
  /* the app is leaving for the background or closing: stop the game's motors now, before any more frames */
  if (ctx->host) dp_host_rumble_stop(ctx->host);
  if (!ctx->use_profile || !ctx->profile) return;
  char lerr[256];
  (void)dp_profile_save_settings(ctx->profile, lerr, sizeof lerr);
}

static void sync_catalog_ui_look(
  dp_catalog_ui *ui,
  const dp_profile *profile,
  int use_profile
) {
  if (!ui) return;
  if (use_profile && profile) {
    dp_catalog_ui_set_look(
      ui,
      dp_motion_parse(profile->settings.motion, NULL),
      profile->settings.early_dreamports,
      dp_logo_pose_parse(profile->settings.logo_pose, NULL),
      dp_logo_colour_parse(profile->settings.logo_colour, NULL)
    );
  } else {
    dp_catalog_ui_set_look(ui, DP_MOTION_FULL, 0, DP_LOGO_POSE_LEAP, DP_LOGO_COLOUR_DEEP);
  }
}

static int run_about_screen(
  dp_host *host,
  launcher_opts *opts,
  dp_profile *profile,
  int use_profile,
  launcher_theme_state *theme,
  size_t *io_script_pos,
  FILE *dump_about_file,
  const dp_frame *underlay,
  const uint32_t *bare_underlay,
  dp_about_section initial_sec,
  int opened_by_key,
  int *out_open_profile,
  int *out_window_closed
);

typedef enum sync_bg_kind {
  SYNC_BG_ACHIEVEMENTS = 1,
  SYNC_BG_BEGIN_DEVICE = 2,
  SYNC_BG_POLL_DEVICE = 3,
  SYNC_BG_SIGN_OUT = 4,
  SYNC_BG_FINISH_LOOPBACK = 5
} sync_bg_kind;

typedef struct sync_bg_job {
  dp_bg_mutex mu;
  sync_bg_kind kind;
  dp_profile profile;
  dp_profile_auth auth;
  dp_sync_flow flow;
  dp_achievements_store store;
  char loopback_code[128];
  int64_t now_ms;
  dp_sync_result sres;
  char err[512];
  int rc;
  int done;
  int canceled;
} sync_bg_job;

static void sync_bg_job_destroy(sync_bg_job *job) {
  if (!job) return;
  dp_achievements_free(&job->store);
  dp_bg_mutex_destroy(&job->mu);
  memset(&job->auth, 0, sizeof job->auth);
  memset(&job->flow, 0, sizeof job->flow);
  memset(job->loopback_code, 0, sizeof job->loopback_code);
  free(job);
}

static void sync_bg_job_run(void *arg) {
  sync_bg_job *job = (sync_bg_job *)arg;
  int rc = 0;
  if (job->kind == SYNC_BG_ACHIEVEMENTS) {
    rc = dp_sync_achievements(&job->profile, &job->auth, &job->store, &job->sres, job->err, sizeof job->err);
  } else if (job->kind == SYNC_BG_BEGIN_DEVICE) {
    rc = dp_sync_begin_device(&job->flow, job->profile.settings.server_url, job->now_ms, job->err, sizeof job->err);
  } else if (job->kind == SYNC_BG_POLL_DEVICE) {
    rc = dp_sync_poll_device(&job->flow, job->now_ms, &job->profile, &job->auth, &job->store,
                             &job->sres, job->err, sizeof job->err);
  } else if (job->kind == SYNC_BG_SIGN_OUT) {
    rc = dp_sync_sign_out(&job->profile, &job->auth, job->err, sizeof job->err);
  } else if (job->kind == SYNC_BG_FINISH_LOOPBACK) {
    rc = dp_sync_finish_loopback_code(&job->flow, job->loopback_code, &job->profile, &job->auth, &job->store,
                                      &job->sres, job->err, sizeof job->err);
    memset(job->loopback_code, 0, sizeof job->loopback_code);
  }
  dp_bg_mutex_lock(&job->mu);
  job->rc = rc;
  job->done = 1;
  int free_here = job->canceled;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) sync_bg_job_destroy(job);
}

/* Clones unlock records purely in memory (path = NULL) so background sync threads never write disk files. */
static int achievements_store_clone_mem(const dp_achievements_store *src, dp_achievements_store *dst) {
  dp_achievements_init(dst, NULL);
  if (!src || src->count == 0u || !src->items) return 1;
  dst->items = (dp_achievement_unlock *)malloc((size_t)src->count * sizeof(dp_achievement_unlock));
  if (!dst->items) return 0;
  memcpy(dst->items, src->items, (size_t)src->count * sizeof(dp_achievement_unlock));
  dst->count = src->count;
  dst->capacity = src->count;
  return 1;
}

static sync_bg_job *sync_bg_job_start(
  sync_bg_kind kind,
  const dp_profile *profile,
  const dp_profile_auth *auth,
  const dp_sync_flow *flow,
  const dp_achievements_store *achievements,
  const char *loopback_code,
  int64_t now_ms
) {
  if (!profile || !auth) return NULL;
  sync_bg_job *job = (sync_bg_job *)calloc(1u, sizeof *job);
  if (!job) return NULL;
  if (!dp_bg_mutex_init(&job->mu)) {
    free(job);
    return NULL;
  }
  job->kind = kind;
  job->profile = *profile;
  if (kind == SYNC_BG_SIGN_OUT) {
    /* Main thread clears auth.tsv once the best-effort network sign-out completes. */
    job->profile.auth_path[0] = '\0';
  }
  job->auth = *auth;
  if (flow) {
    job->flow = *flow;
    job->flow.loopback = NULL;
  }
  if (loopback_code && loopback_code[0]) {
    snprintf(job->loopback_code, sizeof job->loopback_code, "%s", loopback_code);
  }
  job->now_ms = now_ms;
  if (achievements) {
    if (!achievements_store_clone_mem(achievements, &job->store)) {
      sync_bg_job_destroy(job);
      return NULL;
    }
  } else {
    dp_achievements_init(&job->store, NULL);
  }
  if (!dp_bg_spawn(sync_bg_job_run, job)) {
    sync_bg_job_destroy(job);
    return NULL;
  }
  return job;
}

static int sync_bg_job_apply_store(
  sync_bg_job *job,
  dp_achievements_store *achievements,
  dp_catalog *cat
) {
  if (!job || !achievements) return 0;
  int changed = 0;
  char merr[256];
  for (uint32_t i = 0u; i < job->store.count; i++) {
    const dp_achievement_unlock *u = &job->store.items[i];
    if (dp_achievements_merge_unlock(achievements, u->game_id, u->id, u->timestamp_ms, merr, sizeof merr) > 0) {
      changed = 1;
    }
  }
  if (cat) dp_catalog_sync_achievements(cat, achievements);
  return changed;
}

static void sync_bg_job_cancel(sync_bg_job *job) {
  if (!job) return;
  dp_bg_mutex_lock(&job->mu);
  int free_here = job->done;
  if (!free_here) job->canceled = 1;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) sync_bg_job_destroy(job);
}

typedef struct settings_forget_snapshot {
  int valid;
  dp_theme_pref theme_pref;
  int menu_sounds;
  dp_motion_pref motion;
  int early_dreamports;
  dp_transition_kind transition;
  dp_logo_pose pose;
  dp_logo_colour colour;
  int touch_opacity;
} settings_forget_snapshot;

static void fill_settings_view(
  dp_host *host,
  const launcher_opts *opts,
  const dp_profile *profile,
  const dp_profile_auth *auth,
  int use_profile,
  archive_stats_cache *stats_cache,
  const settings_look_state *look,
  const dp_sync_flow *flow,
  int drag_hover,
  dp_settings_view *view
) {
  memset(view, 0, sizeof *view);
  view->volume = opts->volume;
  view->muted = opts->muted;
  view->fullscreen = dp_host_fullscreen(host);
  view->integer_scale = opts->integer_scale;
  view->menu_sounds = look->menu_sounds;
  view->motion = look->motion;
  view->early_dreamports = look->early_dreamports;
  view->transition = look->transition;
  view->logo_pose = look->pose;
  view->logo_colour = look->colour;
  view->touch_opacity = dp_touch_clamp_opacity(opts->touch_opacity);
  view->drag_hover = drag_hover;
  view->pad_connected = dp_host_gamepad_connected(host);
  view->input_mode = dp_host_input_mode(host);
  view->can_touch_haptic = dp_host_can_touch_haptic(host);
  view->menu_vol_explicit = 1;
  if (use_profile && profile) {
    cached_profile_archive_stats(profile, stats_cache, &view->save_count, &view->achievement_count);
    view->sync_enabled = profile->settings.sync_enabled;
    view->server_url = profile->settings.server_url;
    view->signed_in = dp_sync_is_signed_in_for_server(auth, profile->settings.server_url);
    view->player_name = view->signed_in ? auth->player_name : "";
    view->menu_sound_volume = profile->settings.menu_sound_volume;
    view->display_filter = profile->settings.display_filter;
    view->perf_hud = profile->settings.perf_hud;
    view->refresh_hz = dp_profile_refresh_hz_index(profile->settings.refresh_hz);
    view->pad_style_override = profile->settings.pad_style_override;
    view->stick_deadzone = profile->settings.stick_deadzone;
    view->rumble_level = profile->settings.rumble_level;
    view->touch_mode = profile->settings.touch_mode;
    view->touch_haptics = profile->settings.touch_haptics;
    view->auto_check_updates = profile->settings.auto_check_updates;
  } else {
    view->menu_sound_volume = 100;
    view->stick_deadzone = 22;
    view->rumble_level = 2;
    view->touch_mode = (int)opts->touch_mode;
    view->touch_haptics = 1;
    view->auto_check_updates = 1;
  }
  if (flow) {
    view->flow_kind = (int)flow->kind;
    view->flow_code = flow->user_code;
    view->flow_url = flow->open_url;
  }
}

/** Takes in what the player's profile answered behind the screens (sync.h), and shows on the cards what it brought. */
static int take_sync_answer(
  const dp_profile *profile,
  int use_profile,
  dp_profile_auth *auth,
  dp_achievements_store *achievements,
  dp_catalog *cat,
  int *out_revoked
) {
  if (out_revoked) *out_revoked = 0;
  if (!use_profile) return 0;
  int revoked = 0;
  int gained = dp_sync_take_answer_ex(profile, auth, achievements, &revoked);
  if (revoked) {
    s_sync_session_expired = 1;
    if (out_revoked) *out_revoked = 1;
  }
  if (gained && cat) dp_catalog_sync_achievements(cat, achievements);
  return gained;
}

static void resolve_primary_modules_dir(
  const launcher_opts *opts,
  const dp_profile *profile,
  int use_profile,
  char *out,
  size_t out_sz
);
static const char *sources_spec(const launcher_opts *opts, const dp_profile *profile, int use_profile);
static int run_downloads_screen(
  dp_host *host,
  const char *releases_url,
  const char *modules_dir,
  dp_profile *profile,
  int use_profile,
  launcher_theme_state *theme,
  const launcher_opts *opts,
  size_t *io_script_pos,
  FILE *dump_dl_file,
  const dp_frame *underlay,
  int opened_by_key,
  int *out_installed_any,
  int *out_window_closed
);

typedef struct update_check_job {
  dp_bg_mutex mu;
  volatile int cancel_flag;
  char profile_dir[DP_PROFILE_PATH_MAX];
  char sources[DP_PROFILE_MAX_SOURCES * DP_PROFILE_SOURCE_MAX];
  char modules_dir[4096];
  char target_triple[64];
  dp_verify_policy pol;
  int force_refresh;
  dp_update_check_result res;
  char err[512];
  int ok;
  int done;
  int canceled;
} update_check_job;

static void update_check_job_destroy(update_check_job *job) {
  if (!job) return;
  dp_bg_mutex_destroy(&job->mu);
  free(job);
}

static void update_check_job_run(void *arg) {
  update_check_job *job = (update_check_job *)arg;
  int ok = dp_downloads_check_updates_cached(
    job->profile_dir[0] ? job->profile_dir : NULL,
    job->sources[0] ? job->sources : NULL,
    job->modules_dir,
    DP_LAUNCHER_VERSION,
    &job->pol,
    wall_time_ms(),
    job->force_refresh,
    &job->cancel_flag,
    &job->res,
    NULL,
    job->err,
    sizeof job->err
  );
  dp_bg_mutex_lock(&job->mu);
  job->ok = ok;
  job->done = 1;
  int free_here = job->canceled;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) update_check_job_destroy(job);
}

static update_check_job *update_check_job_start(
  const char *profile_dir,
  const char *sources,
  const char *modules_dir,
  const dp_verify_policy *pol,
  int force_refresh
) {
  update_check_job *job = (update_check_job *)calloc(1u, sizeof *job);
  if (!job) return NULL;
  if (!dp_bg_mutex_init(&job->mu)) {
    free(job);
    return NULL;
  }
  if (profile_dir && profile_dir[0]) snprintf(job->profile_dir, sizeof job->profile_dir, "%s", profile_dir);
  if (sources && sources[0]) snprintf(job->sources, sizeof job->sources, "%s", sources);
  if (modules_dir && modules_dir[0]) snprintf(job->modules_dir, sizeof job->modules_dir, "%s", modules_dir);
  if (pol) {
    job->pol = *pol;
    if (pol->target_triple && pol->target_triple[0]) {
      snprintf(job->target_triple, sizeof job->target_triple, "%s", pol->target_triple);
      job->pol.target_triple = job->target_triple;
    } else {
      job->pol.target_triple = NULL;
    }
  } else {
    dp_verify_policy_default(&job->pol);
  }
  job->force_refresh = force_refresh ? 1 : 0;
  if (!dp_bg_spawn(update_check_job_run, job)) {
    update_check_job_destroy(job);
    return NULL;
  }
  return job;
}

static void update_check_job_cancel(update_check_job *job) {
  if (!job) return;
  job->cancel_flag = 1;
  dp_bg_mutex_lock(&job->mu);
  int free_here = job->done;
  if (!free_here) job->canceled = 1;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) update_check_job_destroy(job);
}

static int run_settings_screen(
  dp_host *host,
  launcher_opts *opts,
  dp_profile *profile,
  dp_profile_auth *auth,
  int use_profile,
  dp_controls_store *controls,
  dp_achievements_store *achievements,
  const char *ach_store_path,
  dp_catalog *cat,
  launcher_theme_state *theme,
  size_t *io_script_pos,
  capture_step *caps,
  int cap_count,
  int *io_cap_pos,
  FILE *dump_settings_file,
  FILE *dump_controls_file,
  const dp_frame *underlay,
  const uint32_t *bare_underlay,
  dp_settings_underlay_refresh_fn refresh_fn,
  void *refresh_ctx,
  int opened_by_key,
  int *out_window_closed
) {
  if (out_window_closed) *out_window_closed = 0;

  dp_host_config mcfg;
  menu_host_config_for(host, opts, theme, "Settings - Dreamports", &mcfg);
  char err[512];
  if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }

  dp_settings_ui *ui = (dp_settings_ui *)malloc(sizeof *ui);
  dp_sync_flow *flow = (dp_sync_flow *)calloc(1u, sizeof *flow);
  if (!ui || !flow) {
    free(ui);
    free(flow);
    return -1;
  }
  dp_settings_ui_init(ui);
  dp_settings_ui_set_can_fullscreen(ui, dp_host_can_fullscreen());
  dp_settings_ui_set_confirm_forget(ui, (!opts->headless && !opts_script_active(opts)) ? 1 : 0);
  theme_state_sync_from_host(theme, host, NULL);
  if (theme) dp_settings_ui_set_theme(ui, theme->pref, theme->mode);
  if (interactive_keyed_open(opts, opened_by_key)) dp_settings_ui_set_opened_by_key(ui, 1);
  if (refresh_fn) dp_settings_ui_set_underlay_refresh(ui, refresh_fn, refresh_ctx);

  settings_look_state look;
  settings_look_sync(&look, profile, use_profile);
  int animate_view = (underlay && underlay->pixels && views_move(opts, opts_script_active(opts))) ? 1 : 0;
  if (animate_view) {
    dp_settings_ui_begin_open(ui, underlay->pixels, underlay->width, underlay->height, look.motion);
    if (bare_underlay) dp_settings_ui_set_bare_underlay(ui, bare_underlay, underlay->width, underlay->height);
  }

  archive_stats_cache stats_cache;
  memset(&stats_cache, 0, sizeof stats_cache);

  if (use_profile && opts->drop_count > 0) {
    for (int i = 0; i < opts->drop_count; i++) {
      if (!has_dpprofile_ext(opts->drop_paths[i])) continue;
      dp_profile_archive_summary sum;
      char note[256];
      if (dp_profile_import(profile, opts->drop_paths[i], &sum, note, sizeof note)) {
        reload_profile_live(profile, use_profile, opts, theme, controls, achievements, ach_store_path, cat, host);
        stats_cache.valid = 0;
        settings_look_sync(&look, profile, use_profile);
        if (theme) dp_settings_ui_set_theme(ui, theme->pref, theme->mode);
        format_archive_note("imported", &sum, note, sizeof note);
        dp_settings_ui_set_note(ui, note, 0);
      } else {
        dp_settings_ui_set_note(ui, note[0] ? note : "Failed importing profile.", 1);
      }
    }
  }

  size_t script_len = opts->ui_keys_script ? strlen(opts->ui_keys_script) : 0u;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  float wheel_rem = 0.0f;
  int async_io = (!opts->headless && !opts_script_active(opts)) ? 1 : 0;
  sync_bg_job *sync_job = NULL;
  profile_archive_job *arch_job = NULL;
  update_check_job *upd_job = NULL;
  settings_forget_snapshot forget_snap;
  memset(&forget_snap, 0, sizeof forget_snap);
  int prev_mx = -32000, prev_my = -32000;
  int prev_w = 0, prev_h = 0, prev_pad = -1, prev_imode = -1;
  uint32_t settle_ms = 260u;
  int need_first_draw = 1;
  int result = 0;

  for (;;) {
    int state_changed = need_first_draw;
    need_first_draw = 0;
    flush_settings_save(0);

    if (upd_job) {
      dp_bg_mutex_lock(&upd_job->mu);
      int done = upd_job->done;
      dp_bg_mutex_unlock(&upd_job->mu);
      if (done) {
        if (upd_job->ok) {
          int total = (int)upd_job->res.outdated_count + (upd_job->res.launcher_update_available ? 1 : 0);
          char unote[192];
          if (total > 0) {
            snprintf(unote, sizeof unote, "%d update%s available in Get Dreamports.", total, total == 1 ? "" : "s");
          } else {
            snprintf(unote, sizeof unote, "Everything is up to date.");
          }
          dp_settings_ui_set_note(ui, unote, 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
        } else {
          dp_settings_ui_set_note(ui, upd_job->err[0] ? upd_job->err : "Could not check for updates.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
        }
        update_check_job_destroy(upd_job);
        upd_job = NULL;
        state_changed = 1;
      }
    }

    if (arch_job) {
      dp_bg_mutex_lock(&arch_job->mu);
      int done = arch_job->done;
      dp_bg_mutex_unlock(&arch_job->mu);
      if (done) {
        if (arch_job->is_import) {
          if (arch_job->ok) {
            reload_profile_live(profile, use_profile, opts, theme, controls, achievements, ach_store_path, cat, host);
            stats_cache.valid = 0;
            settings_look_sync(&look, profile, use_profile);
            if (theme) dp_settings_ui_set_theme(ui, theme->pref, theme->mode);
            char note[256];
            format_archive_note("imported", &arch_job->sum, note, sizeof note);
            dp_settings_ui_set_note(ui, note, 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_settings_ui_set_note(ui, arch_job->note[0] ? arch_job->note : "Failed importing profile.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        } else {
          if (arch_job->ok) {
            char note[256];
            format_archive_note("exported", &arch_job->sum, note, sizeof note);
            dp_settings_ui_set_note(ui, note, 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_settings_ui_set_note(ui, arch_job->note[0] ? arch_job->note : "Failed exporting profile.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        }
        profile_archive_job_destroy(arch_job);
        arch_job = NULL;
        state_changed = 1;
      }
    }

    if (sync_job) {
      dp_bg_mutex_lock(&sync_job->mu);
      int done = sync_job->done;
      dp_bg_mutex_unlock(&sync_job->mu);
      if (done) {
        if (sync_job->kind == SYNC_BG_ACHIEVEMENTS) {
          if (sync_job->sres.signed_out_401) {
            *auth = sync_job->auth;
            if (use_profile) (void)dp_profile_clear_auth(profile, err, sizeof err);
            s_sync_session_expired = 1;
            dp_settings_ui_set_note(ui, "Session expired (401). Sign in again to resume syncing.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          } else if (sync_job->rc) {
            *auth = sync_job->auth;
            s_sync_session_expired = 0;
            if (sync_bg_job_apply_store(sync_job, achievements, cat)) stats_cache.valid = 0;
            dp_settings_ui_set_note(ui, sync_job->sres.message, 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_settings_ui_set_note(ui, sync_job->err[0] ? sync_job->err : "Sync failed.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        } else if (sync_job->kind == SYNC_BG_BEGIN_DEVICE) {
          if (sync_job->rc) {
            *flow = sync_job->flow;
            dp_settings_ui_set_note(ui, "Enter the code shown above on your phone or browser.", 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_settings_ui_set_note(ui, sync_job->err[0] ? sync_job->err : "Could not request a device code.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        } else if (sync_job->kind == SYNC_BG_POLL_DEVICE) {
          if (flow->kind == DP_SYNC_FLOW_DEVICE) {
            *flow = sync_job->flow;
            if (sync_job->rc > 0) {
              *auth = sync_job->auth;
              s_sync_session_expired = 0;
              if (use_profile) {
                (void)dp_profile_save_auth(profile, auth, err, sizeof err);
                snprintf(profile->settings.server_url, sizeof profile->settings.server_url, "%s",
                         sync_job->profile.settings.server_url);
                profile->settings.sync_enabled = 1;
                schedule_settings_save(profile, 1);
              }
              if (sync_bg_job_apply_store(sync_job, achievements, cat)) stats_cache.valid = 0;
              dp_settings_ui_set_note(ui, sync_job->sres.message, 0);
              play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
            } else if (sync_job->rc < 0) {
              dp_settings_ui_set_note(ui, sync_job->err[0] ? sync_job->err : "Device sign-in failed.", 1);
              play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
            }
          }
        } else if (sync_job->kind == SYNC_BG_FINISH_LOOPBACK) {
          dp_sync_flow_cancel(flow);
          if (sync_job->rc > 0) {
            *auth = sync_job->auth;
            s_sync_session_expired = 0;
            if (use_profile) {
              (void)dp_profile_save_auth(profile, auth, err, sizeof err);
              snprintf(profile->settings.server_url, sizeof profile->settings.server_url, "%s",
                       sync_job->profile.settings.server_url);
              profile->settings.sync_enabled = 1;
              schedule_settings_save(profile, 1);
            }
            if (sync_bg_job_apply_store(sync_job, achievements, cat)) stats_cache.valid = 0;
            dp_settings_ui_set_note(ui, sync_job->sres.message, 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_settings_ui_set_note(ui, sync_job->err[0] ? sync_job->err : "Browser sign-in failed.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        } else if (sync_job->kind == SYNC_BG_SIGN_OUT) {
          *auth = sync_job->auth;
          s_sync_session_expired = 0;
          if (!use_profile || dp_profile_clear_auth(profile, err, sizeof err)) {
            dp_settings_ui_set_note(ui, "Signed out. Local achievements remain on this device.", 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OFF);
          } else {
            dp_settings_ui_set_note(ui, err[0] ? err : "Failed clearing sign-in credential.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        }
        sync_bg_job_destroy(sync_job);
        sync_job = NULL;
        state_changed = 1;
      }
    }

    if (ui_script_before_poll(host)) {
      result = 0;
      break;
    }
    dp_host_events ev;
    poll_panel(host, &ev, 0);
    if (host_events_active(&ev, &prev_mx, &prev_my)) state_changed = 1;
    theme_state_sync_from_host(theme, host, &ev);
    if (theme) dp_settings_ui_set_theme(ui, theme->pref, theme->mode);
    dp_ui_input_mode cur_imode = dp_host_input_mode(host);
    int cur_pad = dp_host_gamepad_connected(host);
    if ((int)cur_imode != prev_imode || cur_pad != prev_pad) {
      prev_imode = (int)cur_imode;
      prev_pad = cur_pad;
      state_changed = 1;
    }
    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      result = 0;
      break;
    }

    if (ev.drop_ready) {
      state_changed = 1;
      int dc = dp_host_dropped_count(host);
      for (int i = 0; i < dc; i++) {
        const char *dp = dp_host_dropped_path(host, i);
        if (!dp) continue;
        if (!use_profile) {
          dp_settings_ui_set_note(ui, "No active profile folder for import.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          break;
        }
        if (!has_dpprofile_ext(dp)) {
          dp_settings_ui_set_note(ui, "Drop a .dpprofile archive file here to import.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          continue;
        }
        if (async_io) {
          if (arch_job) {
            dp_settings_ui_set_note(ui, "Profile archive transfer is already in progress.", 0);
          } else {
            flush_settings_save(1);
            arch_job = profile_archive_job_start(1, profile, dp);
            dp_settings_ui_set_note(ui, arch_job ? "Importing profile..." : "Could not start profile import.", !arch_job);
            play_ui_sound(host, look.menu_sounds, opts, arch_job ? DP_UI_SND_TICK : DP_UI_SND_EMPTY);
          }
          break;
        }
        dp_profile_archive_summary sum;
        char note[256];
        if (dp_profile_import(profile, dp, &sum, note, sizeof note)) {
          reload_profile_live(profile, use_profile, opts, theme, controls, achievements, ach_store_path, cat, host);
          stats_cache.valid = 0;
          settings_look_sync(&look, profile, use_profile);
          if (theme) dp_settings_ui_set_theme(ui, theme->pref, theme->mode);
          format_archive_note("imported", &sum, note, sizeof note);
          dp_settings_ui_set_note(ui, note, 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
        } else {
          dp_settings_ui_set_note(ui, note[0] ? note : "Failed importing profile.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      }
      dp_host_clear_drops(host);
    }

    if (ev.dialog_done) {
      state_changed = 1;
      if (ev.dialog_error) {
        const char *derr = dp_host_last_dialog_error(host);
        dp_settings_ui_set_note(ui, (derr && derr[0]) ? derr : "Could not open file picker.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!ev.dialog_canceled && dp_host_dialog_count(host) > 0) {
        const char *path = dp_host_dialog_path(host, 0);
        if (path && use_profile) {
          if (async_io) {
            if (arch_job) {
              dp_settings_ui_set_note(ui, "Profile archive transfer is already in progress.", 0);
            } else if (ev.dialog_tag == SETTINGS_DIALOG_EXPORT || ev.dialog_tag == SETTINGS_DIALOG_IMPORT) {
              flush_settings_save(1);
              int is_imp = (ev.dialog_tag == SETTINGS_DIALOG_IMPORT) ? 1 : 0;
              arch_job = profile_archive_job_start(is_imp, profile, path);
              dp_settings_ui_set_note(ui, arch_job ? (is_imp ? "Importing profile..." : "Exporting profile...")
                                                   : "Could not start profile archive.", !arch_job);
              play_ui_sound(host, look.menu_sounds, opts, arch_job ? DP_UI_SND_TICK : DP_UI_SND_EMPTY);
            }
          } else {
            dp_profile_archive_summary sum;
            char note[256];
            if (ev.dialog_tag == SETTINGS_DIALOG_EXPORT) {
              if (dp_profile_export(profile, path, &sum, note, sizeof note)) {
                format_archive_note("exported", &sum, note, sizeof note);
                dp_settings_ui_set_note(ui, note, 0);
                play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
              } else {
                dp_settings_ui_set_note(ui, note[0] ? note : "Failed exporting profile.", 1);
                play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
              }
            } else if (ev.dialog_tag == SETTINGS_DIALOG_IMPORT) {
              if (dp_profile_import(profile, path, &sum, note, sizeof note)) {
                reload_profile_live(profile, use_profile, opts, theme, controls, achievements, ach_store_path, cat, host);
                stats_cache.valid = 0;
                settings_look_sync(&look, profile, use_profile);
                if (theme) dp_settings_ui_set_theme(ui, theme->pref, theme->mode);
                format_archive_note("imported", &sum, note, sizeof note);
                dp_settings_ui_set_note(ui, note, 0);
                play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
              } else {
                dp_settings_ui_set_note(ui, note[0] ? note : "Failed importing profile.", 1);
                play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
              }
            }
          }
        }
      }
      dp_host_clear_dialog(host);
    }

    {
      int revoked = 0;
      if (take_sync_answer(profile, use_profile, auth, achievements, cat, &revoked)) {
        stats_cache.valid = 0;
        state_changed = 1;
      }
      if (revoked) {
        dp_settings_ui_set_note(ui, "Session expired (401). Sign in again to resume syncing.", 1);
        state_changed = 1;
      }
    }
    if (use_profile && flow->kind == DP_SYNC_FLOW_LOOPBACK && !sync_job) {
      if (async_io) {
        char code[128];
        int cr = dp_sync_poll_loopback_code(flow, code, sizeof code, err, sizeof err);
        if (cr > 0) {
          sync_job = sync_bg_job_start(SYNC_BG_FINISH_LOOPBACK, profile, auth, flow, achievements, code, 0);
          memset(code, 0, sizeof code);
          dp_settings_ui_set_note(ui, sync_job ? "Finishing browser sign-in..." : "Could not finish sign-in.", !sync_job);
          state_changed = 1;
        } else if (cr < 0) {
          dp_settings_ui_set_note(ui, err[0] ? err : "Browser sign-in failed.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          state_changed = 1;
        }
      } else {
        dp_sync_result sres;
        int pr = dp_sync_poll_loopback(flow, profile, auth, achievements, &sres, err, sizeof err);
        if (pr > 0) {
          stats_cache.valid = 0;
          if (cat) dp_catalog_sync_achievements(cat, achievements);
          dp_settings_ui_set_note(ui, sres.message, 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          state_changed = 1;
        } else if (pr < 0) {
          dp_settings_ui_set_note(ui, err[0] ? err : "Browser sign-in failed.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          state_changed = 1;
        }
      }
    } else if (use_profile && flow->kind == DP_SYNC_FLOW_DEVICE && !sync_job) {
      int64_t now_ms = (int64_t)(dp_host_now_ns() / 1000000ULL);
      if ((flow->expires_ms > 0 && now_ms >= flow->expires_ms) || now_ms >= flow->next_poll_ms) {
        if (async_io) {
          sync_job = sync_bg_job_start(SYNC_BG_POLL_DEVICE, profile, auth, flow, achievements, NULL, now_ms);
        } else {
          dp_sync_result sres;
          int pr = dp_sync_poll_device(flow, now_ms, profile, auth, achievements, &sres, err, sizeof err);
          if (pr > 0) {
            stats_cache.valid = 0;
            if (cat) dp_catalog_sync_achievements(cat, achievements);
            dp_settings_ui_set_note(ui, sres.message, 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
            state_changed = 1;
          } else if (pr < 0) {
            dp_settings_ui_set_note(ui, err[0] ? err : "Device sign-in failed.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
            state_changed = 1;
          }
        }
      }
    }

    uint32_t keys = ev.ui_keys;
    if (script_len > 0u && io_script_pos) {
      if (*io_script_pos < script_len) {
        keys |= parse_script_key(opts->ui_keys_script[(*io_script_pos)++]);
      } else {
        result = 0;
        break;
      }
    }

    if (mcfg.native_ui) {
      int ww = DP_SETTINGS_UI_WIDTH, wh = DP_SETTINGS_UI_HEIGHT;
      dp_host_menu_size(host, &ww, &wh);
      if (ww != prev_w || wh != prev_h) {
        prev_w = ww;
        prev_h = wh;
        state_changed = 1;
      }
      dp_settings_ui_set_viewport(ui, ww, wh);
    }
    dp_settings_ui_set_mouse_down(ui, ev.mouse_down);
    if (ui->view_phase != 2) {
      int wnotches = 0, wpx = 0;
      consume_wheel_y_px(&ev, &wheel_rem, &wnotches, &wpx);
      if (wnotches != 0) (void)dp_settings_ui_scroll_wheel(ui, wnotches);
      if (wpx != 0) (void)dp_settings_ui_scroll_pixels(ui, wpx);
      if (ev.pad_scroll_y != 0) (void)dp_settings_ui_scroll_pixels(ui, scale_pad_scroll_px(ev.pad_scroll_y, dt_ms));
      if (ev.finger.scroll_y != 0) finger_moved(host, &ev, dp_settings_ui_scroll_pixels(ui, ev.finger.scroll_y));
    }

    int act = (ui->view_phase == 2)
      ? DP_SETTINGS_ACT_NONE
      : dp_settings_ui_step_input(ui, keys, ev.mouse_x, ev.mouse_y, ev.mouse_clicked);
    if (act != DP_SETTINGS_ACT_NONE) state_changed = 1;
    int ui_snd = (ui->view_phase == 2) ? -1 : dp_settings_ui_last_sound(ui);
    if (act == DP_SETTINGS_ACT_NONE && ui_snd >= 0) {
      play_ui_sound(host, look.menu_sounds, opts, ui_snd);
    }
    if ((act == DP_SETTINGS_ACT_THEME || act == DP_SETTINGS_ACT_THEME_PREV ||
         act == DP_SETTINGS_ACT_THEME_SYSTEM || act == DP_SETTINGS_ACT_THEME_LIGHT ||
         act == DP_SETTINGS_ACT_THEME_DARK) && theme) {
      dp_theme_pref next_pref = theme->pref;
      if (act == DP_SETTINGS_ACT_THEME) next_pref = dp_theme_pref_next(theme->pref);
      else if (act == DP_SETTINGS_ACT_THEME_PREV) {
        next_pref = (theme->pref == DP_THEME_SYSTEM) ? DP_THEME_DARK :
                    ((theme->pref == DP_THEME_LIGHT) ? DP_THEME_SYSTEM : DP_THEME_LIGHT);
      } else if (act == DP_SETTINGS_ACT_THEME_SYSTEM) next_pref = DP_THEME_SYSTEM;
      else if (act == DP_SETTINGS_ACT_THEME_LIGHT) next_pref = DP_THEME_LIGHT;
      else if (act == DP_SETTINGS_ACT_THEME_DARK) next_pref = DP_THEME_DARK;
      if (next_pref != theme->pref) {
        dp_theme_mode prev_mode = theme->mode;
        theme_state_set_pref(theme, host, next_pref);
        if (theme->mode != prev_mode) dp_settings_ui_drop_underlay(ui);
        dp_settings_ui_set_theme(ui, theme->pref, theme->mode);
        forget_snap.valid = 0;
        dp_settings_ui_set_undo_available(ui, 0);
        dp_settings_ui_set_note(ui, "", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      }
    } else if (act == DP_SETTINGS_ACT_VOLUME_DOWN || act == DP_SETTINGS_ACT_VOLUME_UP) {
      float step = (act == DP_SETTINGS_ACT_VOLUME_DOWN) ? -0.10f : 0.10f;
      int pct = (int)((opts->volume + step) * 100.0f + 0.5f);
      if (pct < 0) pct = 0;
      if (pct > 200) pct = 200;
      opts->volume = (float)pct / 100.0f;
      dp_host_set_volume(host, opts->volume);
      if (use_profile) {
        profile->settings.volume = opts->volume;
        schedule_settings_save(profile, 0);
      }
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      char vnote[128];
      snprintf(vnote, sizeof vnote, "Sound volume: %d%%", pct);
      dp_settings_ui_set_note(ui, vnote, 0);
    } else if (act == DP_SETTINGS_ACT_MUTE_TOGGLE) {
      if (!opts->muted) {
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OFF);
        opts->muted = 1;
        dp_host_set_muted(host, 1);
      } else {
        opts->muted = 0;
        dp_host_set_muted(host, 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
      }
      if (use_profile) {
        profile->settings.muted = opts->muted;
        schedule_settings_save(profile, 1);
      }
      dp_settings_ui_set_note(ui, opts->muted ? "Sound muted" : "Sound unmuted", 0);
    } else if (act == DP_SETTINGS_ACT_FULLSCREEN_TOGGLE) {
      dp_host_set_fullscreen(host, !dp_host_fullscreen(host));
      play_ui_sound(host, look.menu_sounds, opts, dp_host_fullscreen(host) ? DP_UI_SND_ON : DP_UI_SND_OFF);
      dp_settings_ui_set_note(ui, dp_host_fullscreen(host) ? "Full screen: ON" : "Full screen: OFF", 0);
    } else if (act == DP_SETTINGS_ACT_SCALE_TOGGLE) {
      opts->integer_scale = !opts->integer_scale;
      if (opts->integer_scale && opts->display_scale == DP_DISPLAY_SCALE_FIT) {
        opts->display_scale = DP_DISPLAY_SCALE_AUTO;
      } else if (!opts->integer_scale && opts->display_scale != DP_DISPLAY_SCALE_FIT) {
        opts->display_scale = DP_DISPLAY_SCALE_FIT;
      }
      if (use_profile) {
        profile->settings.integer_scale = opts->integer_scale;
        profile->settings.display_scale = opts->display_scale;
        schedule_settings_save(profile, 1);
      }
      menu_host_config_for(host, opts, theme, "Settings - Dreamports", &mcfg);
      if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
        dp_settings_ui_set_note(ui, err, 1);
      } else {
        play_ui_sound(host, look.menu_sounds, opts, opts->integer_scale ? DP_UI_SND_ON : DP_UI_SND_OFF);
        dp_settings_ui_set_note(ui, opts->integer_scale ? "Integer pixel scaling: ON" : "Integer pixel scaling: OFF", 0);
      }
    } else if (act == DP_SETTINGS_ACT_CONTROLS) {
      flush_settings_save(1);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      dp_settings_view uview;
      dp_frame uframe;
      memset(&uframe, 0, sizeof uframe);
      if (views_move(opts, opts_script_active(opts))) {
        fill_settings_view(host, opts, profile, auth, use_profile, &stats_cache, &look, flow, 0, &uview);
        dp_settings_ui_render(ui, &uview, &uframe);
      }
      const char *cid = (opts->console_arg && opts->console_arg[0]) ? opts->console_arg : "gba";
      uint32_t bcnt = 0u;
      const char *const *btns = dp_controls_console_buttons(cid, &bcnt);
      const char *cname = dp_controls_console_name(cid);
      int closed = 0;
      int keyed_open = (keys != 0u && !ev.mouse_clicked) ? 1 : 0;
      int cres = run_controls_screen(
        host, controls, theme, cid, cname, btns, bcnt,
        NULL, NULL,
        use_profile ? profile->controls_path : NULL, opts,
        io_script_pos, caps, cap_count, io_cap_pos, dump_controls_file,
        uframe.pixels ? &uframe : NULL, 0, keyed_open, 1, &closed
      );
      if (closed && out_window_closed) *out_window_closed = 1;
      if (cres < 0) {
        result = -1;
        break;
      }
      if (closed) {
        result = 0;
        break;
      }
      settings_look_sync(&look, profile, use_profile);
      if (theme) dp_settings_ui_set_theme(ui, theme->pref, theme->mode);
      menu_host_config_for(host, opts, theme, "Settings - Dreamports", &mcfg);
      if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        result = -1;
        break;
      }
      last_frame_ns = 0ULL;
      dt_ms = 16u;
      need_first_draw = 1;
    } else if (act == DP_SETTINGS_ACT_EXPORT) {
      if (!use_profile) {
        dp_settings_ui_set_note(ui, "No active profile folder to export.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (arch_job) {
        dp_settings_ui_set_note(ui, "Profile archive transfer is already in progress.", 0);
      } else if (!dp_host_save_file_dialog(host, "Dreamports profile", "dreamports-profile.dpprofile",
                                           "dpprofile", SETTINGS_DIALOG_EXPORT)) {
        dp_settings_ui_set_note(ui, "Use --export-profile <file> when running headless.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      }
    } else if (act == DP_SETTINGS_ACT_IMPORT) {
      if (!use_profile) {
        dp_settings_ui_set_note(ui, "No active profile folder for import.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (arch_job) {
        dp_settings_ui_set_note(ui, "Profile archive transfer is already in progress.", 0);
      } else if (!dp_host_open_file_dialog(host, "Dreamports profile", "dpprofile", 0, SETTINGS_DIALOG_IMPORT)) {
        dp_settings_ui_set_note(ui, "Use --import-profile <file> or drop .dpprofile when headless.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      }
    } else if (act == DP_SETTINGS_ACT_FLOW_CANCEL) {
      dp_sync_flow_cancel(flow);
      dp_settings_ui_set_note(ui, "Sign-in cancelled.", 0);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_CLOSE);
    } else if (act == DP_SETTINGS_ACT_SYNC_TOGGLE) {
      if (!use_profile) {
        dp_settings_ui_set_note(ui, "Sync needs an active profile folder.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else {
        profile->settings.sync_enabled = !profile->settings.sync_enabled;
        schedule_settings_save(profile, 1);
        play_ui_sound(host, look.menu_sounds, opts, profile->settings.sync_enabled ? DP_UI_SND_ON : DP_UI_SND_OFF);
        if (profile->settings.sync_enabled &&
            dp_sync_is_signed_in_for_server(auth, profile->settings.server_url)) {
          if (sync_job) {
            dp_settings_ui_set_note(ui, "Sync is already in progress.", 0);
          } else if (async_io) {
            sync_job = sync_bg_job_start(SYNC_BG_ACHIEVEMENTS, profile, auth, NULL, achievements, NULL, 0);
            dp_settings_ui_set_note(ui, sync_job ? "Syncing achievements..." : "Could not start sync.", !sync_job);
          } else {
            dp_sync_result sres;
            if (dp_sync_achievements(profile, auth, achievements, &sres, err, sizeof err)) {
              stats_cache.valid = 0;
              if (cat) dp_catalog_sync_achievements(cat, achievements);
              dp_settings_ui_set_note(ui, sres.message, 0);
            } else {
              dp_settings_ui_set_note(ui, err[0] ? err : "Sync failed.", 1);
            }
          }
        } else {
          dp_settings_ui_set_note(
            ui,
            profile->settings.sync_enabled ? "Sync turned on. Sign in to sync with your profile."
                                           : "Sync turned off. Everything stays offline on this device.",
            0
          );
        }
      }
    } else if (act == DP_SETTINGS_ACT_SERVER_RESET) {
      if (!use_profile) {
        dp_settings_ui_set_note(ui, "Use --profile <dir> --server-url <url> to set server address.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else if (strcmp(profile->settings.server_url, DP_PROFILE_DEFAULT_SERVER) == 0) {
        dp_settings_ui_set_note(ui, "Using dreamports.net. Pass --server-url <url> to change.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        snprintf(profile->settings.server_url, sizeof profile->settings.server_url, "%s", DP_PROFILE_DEFAULT_SERVER);
        schedule_settings_save(profile, 1);
        dp_settings_ui_set_note(ui, "Server address reset to https://dreamports.net.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      }
    } else if (act == DP_SETTINGS_ACT_SIGN_IN_BROWSER) {
      if (!use_profile) {
        dp_settings_ui_set_note(ui, "Sign-in needs an active profile folder.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (sync_job) {
        dp_settings_ui_set_note(ui, "Sync is already in progress.", 0);
      } else if (!dp_sync_begin_loopback(flow, profile->settings.server_url, err, sizeof err)) {
        dp_settings_ui_set_note(ui, err[0] ? err : "Could not start browser sign-in.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!dp_host_open_url(host, flow->open_url)) {
        dp_settings_ui_set_note(ui, "Running headless; browser launch suppressed.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        dp_settings_ui_set_note(ui, "Complete sign-in in your browser.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      }
    } else if (act == DP_SETTINGS_ACT_SIGN_IN_CODE) {
      if (!use_profile) {
        dp_settings_ui_set_note(ui, "Sign-in needs an active profile folder.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (sync_job) {
        dp_settings_ui_set_note(ui, "Sync is already in progress.", 0);
      } else {
        int64_t now_ms = (int64_t)(dp_host_now_ns() / 1000000ULL);
        if (async_io) {
          sync_job = sync_bg_job_start(SYNC_BG_BEGIN_DEVICE, profile, auth, flow, NULL, NULL, now_ms);
          if (sync_job) {
            dp_settings_ui_set_note(ui, "Requesting device code...", 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
          } else {
            dp_settings_ui_set_note(ui, "Could not request a device code.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        } else if (!dp_sync_begin_device(flow, profile->settings.server_url, now_ms, err, sizeof err)) {
          dp_settings_ui_set_note(ui, err[0] ? err : "Could not request a device code.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
        } else {
          dp_settings_ui_set_note(ui, "Enter the code shown above on your phone or browser.", 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
        }
      }
    } else if (act == DP_SETTINGS_ACT_SYNC_NOW) {
      if (!use_profile) {
        dp_settings_ui_set_note(ui, "Sync needs an active profile folder.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!profile->settings.sync_enabled) {
        dp_settings_ui_set_note(ui, "Turn on Sync achievements first.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (sync_job) {
        dp_settings_ui_set_note(ui, "Sync is already in progress.", 0);
      } else if (async_io) {
        sync_job = sync_bg_job_start(SYNC_BG_ACHIEVEMENTS, profile, auth, NULL, achievements, NULL, 0);
        dp_settings_ui_set_note(ui, sync_job ? "Syncing achievements..." : "Could not start sync.", !sync_job);
        play_ui_sound(host, look.menu_sounds, opts, sync_job ? DP_UI_SND_TICK : DP_UI_SND_EMPTY);
      } else {
        dp_sync_result sres;
        if (dp_sync_achievements(profile, auth, achievements, &sres, err, sizeof err)) {
          stats_cache.valid = 0;
          if (cat) dp_catalog_sync_achievements(cat, achievements);
          dp_settings_ui_set_note(ui, sres.message, 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
        } else {
          dp_settings_ui_set_note(ui, err[0] ? err : "Sync failed.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      }
    } else if (act == DP_SETTINGS_ACT_SIGN_OUT) {
      if (!use_profile) {
        dp_settings_ui_set_note(ui, "No active profile folder.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!dp_sync_is_signed_in_for_server(auth, profile->settings.server_url)) {
        dp_settings_ui_set_note(ui, "Already signed out.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else if (sync_job) {
        dp_settings_ui_set_note(ui, "Sync is already in progress.", 0);
      } else if (async_io) {
        sync_job = sync_bg_job_start(SYNC_BG_SIGN_OUT, profile, auth, NULL, NULL, NULL, 0);
        dp_settings_ui_set_note(ui, sync_job ? "Signing out..." : "Could not sign out.", !sync_job);
        play_ui_sound(host, look.menu_sounds, opts, sync_job ? DP_UI_SND_TICK : DP_UI_SND_EMPTY);
      } else {
        if (dp_sync_sign_out(profile, auth, err, sizeof err)) {
          s_sync_session_expired = 0;
          dp_settings_ui_set_note(ui, "Signed out. Local achievements remain on this device.", 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OFF);
        } else {
          dp_settings_ui_set_note(ui, err[0] ? err : "Failed clearing sign-in credential.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      }
    } else if (act == DP_SETTINGS_ACT_MENU_SOUNDS_TOGGLE) {
      if (look.menu_sounds) {
        /* Play 'off' before turning menu sounds off, matching the site's first launcher toggleSound(). */
        play_ui_sound(host, 1, opts, DP_UI_SND_OFF);
        look.menu_sounds = 0;
      } else {
        look.menu_sounds = 1;
        play_ui_sound(host, 1, opts, DP_UI_SND_ON);
      }
      s_menu_sounds = look.menu_sounds;
      forget_snap.valid = 0;
      dp_settings_ui_set_undo_available(ui, 0);
      dp_settings_ui_drop_underlay(ui);
      if (use_profile) {
        profile->settings.menu_sounds = look.menu_sounds;
        schedule_settings_save(profile, 1);
      }
      dp_settings_ui_set_note(ui, "", 0);
    } else if (act == DP_SETTINGS_ACT_MOTION_TOGGLE || act == DP_SETTINGS_ACT_MOTION_FULL ||
               act == DP_SETTINGS_ACT_MOTION_CALM) {
      dp_motion_pref next_m = (act == DP_SETTINGS_ACT_MOTION_FULL) ? DP_MOTION_FULL :
                              ((act == DP_SETTINGS_ACT_MOTION_CALM) ? DP_MOTION_CALM :
                               ((look.motion == DP_MOTION_FULL) ? DP_MOTION_CALM : DP_MOTION_FULL));
      if (next_m != look.motion) {
        look.motion = next_m;
        forget_snap.valid = 0;
        dp_settings_ui_set_undo_available(ui, 0);
        if (use_profile) {
          snprintf(profile->settings.motion, sizeof profile->settings.motion, "%.15s", dp_motion_id(look.motion));
          schedule_settings_save(profile, 1);
        }
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
        dp_settings_ui_set_note(ui, "", 0);
      }
    } else if (act == DP_SETTINGS_ACT_EARLY_TOGGLE) {
      look.early_dreamports = !look.early_dreamports;
      forget_snap.valid = 0;
      dp_settings_ui_set_undo_available(ui, 0);
      dp_settings_ui_drop_underlay(ui);
      if (use_profile) {
        profile->settings.early_dreamports = look.early_dreamports;
        schedule_settings_save(profile, 1);
      }
      play_ui_sound(host, look.menu_sounds, opts, look.early_dreamports ? DP_UI_SND_ON : DP_UI_SND_OFF);
      dp_settings_ui_set_note(ui, "", 0);
    } else if (act == DP_SETTINGS_ACT_TRANSITION_NEXT || act == DP_SETTINGS_ACT_TRANSITION_PREV ||
               act == DP_SETTINGS_ACT_TRANSITION_PIXELS || act == DP_SETTINGS_ACT_TRANSITION_POWER ||
               act == DP_SETTINGS_ACT_TRANSITION_DIVE) {
      dp_transition_kind next_tr = look.transition;
      if (act == DP_SETTINGS_ACT_TRANSITION_NEXT) next_tr = (dp_transition_kind)(((int)look.transition + 1) % 3);
      else if (act == DP_SETTINGS_ACT_TRANSITION_PREV) next_tr = (dp_transition_kind)(((int)look.transition + 2) % 3);
      else if (act == DP_SETTINGS_ACT_TRANSITION_PIXELS) next_tr = DP_TRANSITION_PIXELS;
      else if (act == DP_SETTINGS_ACT_TRANSITION_POWER) next_tr = DP_TRANSITION_POWER;
      else if (act == DP_SETTINGS_ACT_TRANSITION_DIVE) next_tr = DP_TRANSITION_DIVE;
      if (next_tr != look.transition) {
        look.transition = next_tr;
        forget_snap.valid = 0;
        dp_settings_ui_set_undo_available(ui, 0);
        if (use_profile) {
          snprintf(profile->settings.transition, sizeof profile->settings.transition, "%.15s", dp_transition_id(look.transition));
          schedule_settings_save(profile, 1);
        }
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
        dp_settings_ui_set_note(ui, "", 0);
      }
    } else if (act == DP_SETTINGS_ACT_POSE_NEXT || act == DP_SETTINGS_ACT_POSE_PREV ||
               act == DP_SETTINGS_ACT_POSE_LEAP || act == DP_SETTINGS_ACT_POSE_JUMP ||
               act == DP_SETTINGS_ACT_POSE_SLEEP) {
      dp_logo_pose next_p = look.pose;
      if (act == DP_SETTINGS_ACT_POSE_NEXT) next_p = (dp_logo_pose)(((int)look.pose + 1) % 3);
      else if (act == DP_SETTINGS_ACT_POSE_PREV) next_p = (dp_logo_pose)(((int)look.pose + 2) % 3);
      else if (act == DP_SETTINGS_ACT_POSE_LEAP) next_p = DP_LOGO_POSE_LEAP;
      else if (act == DP_SETTINGS_ACT_POSE_JUMP) next_p = DP_LOGO_POSE_JUMP;
      else if (act == DP_SETTINGS_ACT_POSE_SLEEP) next_p = DP_LOGO_POSE_SLEEP;
      if (next_p != look.pose) {
        look.pose = next_p;
        s_logo_pose = look.pose;
        forget_snap.valid = 0;
        dp_settings_ui_set_undo_available(ui, 0);
        dp_settings_ui_drop_underlay(ui);
        if (use_profile) {
          snprintf(profile->settings.logo_pose, sizeof profile->settings.logo_pose, "%.15s", dp_logo_pose_id(look.pose));
          schedule_settings_save(profile, 1);
        }
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
        dp_settings_ui_set_note(ui, "", 0);
      }
    } else if (act == DP_SETTINGS_ACT_COLOUR_NEXT || act == DP_SETTINGS_ACT_COLOUR_PREV ||
               act == DP_SETTINGS_ACT_COLOUR_DEEP || act == DP_SETTINGS_ACT_COLOUR_SOFT ||
               act == DP_SETTINGS_ACT_COLOUR_LAGOON) {
      dp_logo_colour next_c = look.colour;
      if (act == DP_SETTINGS_ACT_COLOUR_NEXT) next_c = (dp_logo_colour)(((int)look.colour + 1) % 3);
      else if (act == DP_SETTINGS_ACT_COLOUR_PREV) next_c = (dp_logo_colour)(((int)look.colour + 2) % 3);
      else if (act == DP_SETTINGS_ACT_COLOUR_DEEP) next_c = DP_LOGO_COLOUR_DEEP;
      else if (act == DP_SETTINGS_ACT_COLOUR_SOFT) next_c = DP_LOGO_COLOUR_SOFT;
      else if (act == DP_SETTINGS_ACT_COLOUR_LAGOON) next_c = DP_LOGO_COLOUR_LAGOON;
      if (next_c != look.colour) {
        look.colour = next_c;
        s_logo_colour = look.colour;
        forget_snap.valid = 0;
        dp_settings_ui_set_undo_available(ui, 0);
        dp_settings_ui_drop_underlay(ui);
        if (use_profile) {
          snprintf(profile->settings.logo_colour, sizeof profile->settings.logo_colour, "%.15s", dp_logo_colour_id(look.colour));
          schedule_settings_save(profile, 1);
        }
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
        dp_settings_ui_set_note(ui, "", 0);
      }
    } else if (act == DP_SETTINGS_ACT_FORGET_CHOICES) {
      forget_snap.valid = 1;
      forget_snap.theme_pref = theme ? theme->pref : DP_THEME_SYSTEM;
      forget_snap.menu_sounds = look.menu_sounds;
      forget_snap.motion = look.motion;
      forget_snap.early_dreamports = look.early_dreamports;
      forget_snap.transition = look.transition;
      forget_snap.pose = look.pose;
      forget_snap.colour = look.colour;
      forget_snap.touch_opacity = dp_touch_clamp_opacity(opts->touch_opacity);

      if (look.menu_sounds) play_ui_sound(host, 1, opts, DP_UI_SND_OFF);
      if (use_profile) {
        dp_profile_forget_choices(&profile->settings);
        schedule_settings_save(profile, 1);
      }
      opts->touch_opacity = DP_TOUCH_OPACITY_DEFAULT;
      dp_host_set_touch_opacity(host, opts->touch_opacity);
      settings_look_sync(&look, profile, 0);
      s_menu_sounds = look.menu_sounds;
      s_logo_pose = look.pose;
      s_logo_colour = look.colour;
      dp_settings_ui_drop_underlay(ui);
      if (theme) {
        theme->pref = DP_THEME_SYSTEM;
        theme_state_refresh(theme);
        if (host) dp_host_set_clear_color(host, dp_theme_palette_for(theme->mode)->page);
        dp_settings_ui_set_theme(ui, theme->pref, theme->mode);
      }
      dp_settings_ui_set_undo_available(ui, 1);
      dp_settings_ui_set_note(ui, "", 0);
    } else if (act == DP_SETTINGS_ACT_UNDO_FORGET) {
      if (forget_snap.valid) {
        look.menu_sounds = forget_snap.menu_sounds;
        look.motion = forget_snap.motion;
        look.early_dreamports = forget_snap.early_dreamports;
        look.transition = forget_snap.transition;
        look.pose = forget_snap.pose;
        look.colour = forget_snap.colour;
        s_menu_sounds = look.menu_sounds;
        s_logo_pose = look.pose;
        s_logo_colour = look.colour;
        opts->touch_opacity = dp_touch_clamp_opacity(forget_snap.touch_opacity);
        dp_host_set_touch_opacity(host, opts->touch_opacity);
        if (use_profile && profile) {
          snprintf(profile->settings.theme, sizeof profile->settings.theme, "%.15s", dp_theme_pref_id(forget_snap.theme_pref));
          profile->settings.menu_sounds = look.menu_sounds;
          snprintf(profile->settings.motion, sizeof profile->settings.motion, "%.15s", dp_motion_id(look.motion));
          profile->settings.early_dreamports = look.early_dreamports;
          snprintf(profile->settings.transition, sizeof profile->settings.transition, "%.15s", dp_transition_id(look.transition));
          snprintf(profile->settings.logo_pose, sizeof profile->settings.logo_pose, "%.15s", dp_logo_pose_id(look.pose));
          snprintf(profile->settings.logo_colour, sizeof profile->settings.logo_colour, "%.15s", dp_logo_colour_id(look.colour));
          profile->settings.touch_opacity = opts->touch_opacity;
          schedule_settings_save(profile, 1);
        }
        if (theme) {
          theme->pref = forget_snap.theme_pref;
          theme_state_refresh(theme);
          if (host) dp_host_set_clear_color(host, dp_theme_palette_for(theme->mode)->page);
          dp_settings_ui_set_theme(ui, theme->pref, theme->mode);
        }
        dp_settings_ui_drop_underlay(ui);
        forget_snap.valid = 0;
        dp_settings_ui_set_undo_available(ui, 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
        dp_settings_ui_set_note(ui, "", 0);
      }
    } else if (act == DP_SETTINGS_ACT_TOUCH_OPACITY_DOWN || act == DP_SETTINGS_ACT_TOUCH_OPACITY_UP ||
               act == DP_SETTINGS_ACT_TOUCH_OPACITY_SET) {
      int cur = dp_touch_clamp_opacity(opts->touch_opacity);
      int next = (act == DP_SETTINGS_ACT_TOUCH_OPACITY_SET)
        ? dp_touch_clamp_opacity(ui->out_value)
        : dp_touch_clamp_opacity(cur + (act == DP_SETTINGS_ACT_TOUCH_OPACITY_UP ? 5 : -5));
      opts->touch_opacity = next;
      forget_snap.valid = 0;
      dp_settings_ui_set_undo_available(ui, 0);
      if (use_profile) {
        profile->settings.touch_opacity = next;
        schedule_settings_save(profile, 0);
      }
      dp_host_set_touch_opacity(host, next);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      char onote[64];
      snprintf(onote, sizeof onote, "Button opacity: %d%%", next);
      dp_settings_ui_set_note(ui, onote, 0);
    } else if (act == DP_SETTINGS_ACT_VOLUME_SET) {
      int pct = ui->out_value;
      if (pct < 0) pct = 0;
      if (pct > 200) pct = 200;
      opts->volume = (float)pct / 100.0f;
      dp_host_set_volume(host, opts->volume);
      if (use_profile) {
        profile->settings.volume = opts->volume;
        schedule_settings_save(profile, 0);
      }
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      char vnote[64];
      snprintf(vnote, sizeof vnote, "Sound volume: %d%%", pct);
      dp_settings_ui_set_note(ui, vnote, 0);
    } else if (act == DP_SETTINGS_ACT_MENU_VOL_DOWN || act == DP_SETTINGS_ACT_MENU_VOL_UP ||
               act == DP_SETTINGS_ACT_MENU_VOL_SET) {
      int cur = effective_menu_sound_volume();
      int next = (act == DP_SETTINGS_ACT_MENU_VOL_SET)
        ? ui->out_value
        : (cur + (act == DP_SETTINGS_ACT_MENU_VOL_UP ? 5 : -5));
      if (next < 0) next = 0;
      if (next > 100) next = 100;
      if (use_profile) {
        profile->settings.menu_sound_volume = next;
        schedule_settings_save(profile, 0);
      }
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      char mnote[64];
      snprintf(mnote, sizeof mnote, "Menu sound volume: %d%%", next);
      dp_settings_ui_set_note(ui, mnote, 0);
    } else if (act == DP_SETTINGS_ACT_FILTER_SET) {
      int fval = ui->out_value;
      if (fval < 0 || fval > 2) fval = 0;
      if (use_profile) {
        profile->settings.display_filter = fval;
        schedule_settings_save(profile, 1);
      }
      dp_host_set_display_filter(host, (dp_display_filter)fval);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      static const char *const FLBL[3] = { "Sharp", "LCD Grid", "CRT Scanlines" };
      char fnote[64];
      snprintf(fnote, sizeof fnote, "Display filter: %s", FLBL[fval]);
      dp_settings_ui_set_note(ui, fnote, 0);
    } else if (act == DP_SETTINGS_ACT_PERF_HUD_SET) {
      int pval = ui->out_value;
      if (pval < 0 || pval > 2) pval = 0;
      if (use_profile) {
        profile->settings.perf_hud = pval;
        schedule_settings_save(profile, 1);
      }
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      static const char *const PLBL[3] = { "Off", "FPS", "Detailed" };
      char pnote[64];
      snprintf(pnote, sizeof pnote, "Performance HUD: %s", PLBL[pval]);
      dp_settings_ui_set_note(ui, pnote, 0);
    } else if (act == DP_SETTINGS_ACT_REFRESH_HZ_SET) {
      int rval = ui->out_value;
      if (rval < 0 || rval > 2) rval = 0;
      int hz = dp_profile_refresh_hz_from_index(rval);
      if (use_profile) {
        profile->settings.refresh_hz = hz;
        schedule_settings_save(profile, 1);
      }
      dp_host_set_refresh_hz(host, hz);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      char rnote[64];
      snprintf(rnote, sizeof rnote, "Refresh rate: %d Hz", hz);
      dp_settings_ui_set_note(ui, rnote, 0);
    } else if (act == DP_SETTINGS_ACT_PAD_STYLE_SET) {
      int sval = ui->out_value;
      if (sval < 0 || sval > 3) sval = 0;
      if (use_profile) {
        profile->settings.pad_style_override = sval;
        schedule_settings_save(profile, 1);
      }
      dp_ui_set_pad_style(effective_pad_style(dp_host_pad_style(host)));
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      static const char *const SLBL[4] = { "Auto", "Xbox", "PlayStation", "Nintendo" };
      char snote[64];
      snprintf(snote, sizeof snote, "Button prompts: %s", SLBL[sval]);
      dp_settings_ui_set_note(ui, snote, 0);
    } else if (act == DP_SETTINGS_ACT_DEADZONE_DOWN || act == DP_SETTINGS_ACT_DEADZONE_UP ||
               act == DP_SETTINGS_ACT_DEADZONE_SET) {
      int cur = (use_profile && profile) ? profile->settings.stick_deadzone : 22;
      int next = (act == DP_SETTINGS_ACT_DEADZONE_SET)
        ? ui->out_value
        : (cur + (act == DP_SETTINGS_ACT_DEADZONE_UP ? 5 : -5));
      if (next < 5) next = 5;
      if (next > 40) next = 40;
      if (use_profile) {
        profile->settings.stick_deadzone = next;
        schedule_settings_save(profile, 0);
      }
      dp_host_set_stick_deadzone(host, next);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      char dnote[64];
      snprintf(dnote, sizeof dnote, "Analog deadzone: %d%%", next);
      dp_settings_ui_set_note(ui, dnote, 0);
    } else if (act == DP_SETTINGS_ACT_RUMBLE_SET) {
      int rval = ui->out_value;
      if (rval < 0 || rval > 2) rval = 2;
      if (use_profile) {
        profile->settings.rumble_level = rval;
        schedule_settings_save(profile, 1);
      }
      dp_host_set_rumble_level(host, rval);
      if (rval > 0 && !opts->headless) (void)dp_host_rumble(host, 24000u, 24000u, 90u);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      static const char *const RLBL[3] = { "Off", "Low", "High" };
      char rnote[64];
      snprintf(rnote, sizeof rnote, "Rumble: %s", RLBL[rval]);
      dp_settings_ui_set_note(ui, rnote, 0);
    } else if (act == DP_SETTINGS_ACT_TOUCH_MODE_SET) {
      int tval = ui->out_value;
      if (tval < 0 || tval > 2) tval = 0;
      opts->touch_mode = (dp_touch_mode)tval;
      if (use_profile) {
        profile->settings.touch_mode = tval;
        schedule_settings_save(profile, 1);
      }
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      static const char *const TLBL[3] = { "Auto", "On", "Off" };
      char tnote[64];
      snprintf(tnote, sizeof tnote, "Touch controls: %s", TLBL[tval]);
      dp_settings_ui_set_note(ui, tnote, 0);
    } else if (act == DP_SETTINGS_ACT_TOUCH_HAPTICS_SET) {
      int hval = ui->out_value;
      if (hval < 0 || hval > 2) hval = 1;
      if (use_profile) {
        profile->settings.touch_haptics = hval;
        schedule_settings_save(profile, 1);
      }
      if (hval > 0 && !opts->headless) (void)dp_host_touch_haptic(host, hval);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      static const char *const HLBL[3] = { "Off", "Light", "Strong" };
      char hnote[64];
      snprintf(hnote, sizeof hnote, "Touch haptics: %s", HLBL[hval]);
      dp_settings_ui_set_note(ui, hnote, 0);
    } else if (act == DP_SETTINGS_ACT_AUTO_UPDATE_TOGGLE) {
      if (use_profile) {
        profile->settings.auto_check_updates = !profile->settings.auto_check_updates;
        schedule_settings_save(profile, 1);
        play_ui_sound(host, look.menu_sounds, opts, profile->settings.auto_check_updates ? DP_UI_SND_ON : DP_UI_SND_OFF);
        dp_settings_ui_set_note(ui, profile->settings.auto_check_updates ? "Auto-check updates: On" : "Auto-check updates: Off", 0);
      } else {
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      }
    } else if (act == DP_SETTINGS_ACT_CHECK_UPDATES) {
      if (upd_job) {
        dp_settings_ui_set_note(ui, "Update check is already running...", 0);
      } else {
        char mod_target_dir[4096];
        resolve_primary_modules_dir(opts, profile, use_profile, mod_target_dir, sizeof mod_target_dir);
        const char *rurl = sources_spec(opts, profile, use_profile);
        if (async_io) {
          upd_job = update_check_job_start(use_profile ? profile->dir : NULL, rurl, mod_target_dir, dp_verify_global_policy(), 1);
          dp_settings_ui_set_note(ui, upd_job ? "Checking for updates..." : "Could not start update check.", !upd_job);
          play_ui_sound(host, look.menu_sounds, opts, upd_job ? DP_UI_SND_TICK : DP_UI_SND_EMPTY);
        } else {
          dp_update_check_result *ures = (dp_update_check_result *)calloc(1u, sizeof *ures);
          char uerr[256];
          if (ures && dp_downloads_check_updates_cached(use_profile ? profile->dir : NULL, rurl, mod_target_dir,
                                                        DP_LAUNCHER_VERSION, dp_verify_global_policy(), wall_time_ms(),
                                                        1, NULL, ures, NULL, uerr, sizeof uerr)) {
            int total = (int)ures->outdated_count + (ures->launcher_update_available ? 1 : 0);
            char unote[192];
            if (total > 0) snprintf(unote, sizeof unote, "%d update%s available in Get Dreamports.", total, total == 1 ? "" : "s");
            else snprintf(unote, sizeof unote, "Everything is up to date.");
            dp_settings_ui_set_note(ui, unote, 0);
          } else {
            dp_settings_ui_set_note(ui, (ures && uerr[0]) ? uerr : "Could not check for updates.", 1);
          }
          free(ures);
        }
      }
    } else if (act == DP_SETTINGS_ACT_RELEASE_SOURCES) {
      flush_settings_save(1);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      dp_settings_view uview;
      dp_frame uframe;
      memset(&uframe, 0, sizeof uframe);
      if (views_move(opts, opts_script_active(opts))) {
        fill_settings_view(host, opts, profile, auth, use_profile, &stats_cache, &look, flow, 0, &uview);
        dp_settings_ui_render(ui, &uview, &uframe);
      }
      char mod_target_dir[4096];
      resolve_primary_modules_dir(opts, profile, use_profile, mod_target_dir, sizeof mod_target_dir);
      const char *rurl = sources_spec(opts, profile, use_profile);
      int closed = 0, inst = 0;
      int keyed_open = (keys != 0u && !ev.mouse_clicked) ? 1 : 0;
      int dres = run_downloads_screen(
        host, rurl, mod_target_dir, profile, use_profile, theme, opts, io_script_pos, NULL,
        uframe.pixels ? &uframe : NULL, keyed_open, &inst, &closed
      );
      if (closed || dres < 0) {
        if (out_window_closed) *out_window_closed = closed;
        result = dres < 0 ? -1 : 0;
        break;
      }
      menu_host_config_for(host, opts, theme, "Settings - Dreamports", &mcfg);
      if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        result = -1;
        break;
      }
      last_frame_ns = 0ULL;
      dt_ms = 16u;
      need_first_draw = 1;
    } else if (act == DP_SETTINGS_ACT_EDIT_TOUCH_LAYOUT) {
      flush_settings_save(1);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      const char *cid = (opts->console_arg && opts->console_arg[0]) ? opts->console_arg : "gba";
      int saved_tl = 0, closed = 0;
      int tres = run_touch_layout_editor(
        host, cid, NULL, 240, 160, profile, use_profile, theme, opts, NULL, &saved_tl, &closed
      );
      if (closed || tres < 0) {
        if (out_window_closed) *out_window_closed = closed;
        result = tres < 0 ? -1 : 0;
        break;
      }
      if (saved_tl) dp_settings_ui_set_note(ui, "Saved touch layout.", 0);
      menu_host_config_for(host, opts, theme, "Settings - Dreamports", &mcfg);
      if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        result = -1;
        break;
      }
      last_frame_ns = 0ULL;
      dt_ms = 16u;
      need_first_draw = 1;
    } else if (act == DP_SETTINGS_ACT_PRIVACY) {
      flush_settings_save(1);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      dp_settings_view uview;
      dp_frame uframe;
      memset(&uframe, 0, sizeof uframe);
      if (views_move(opts, opts_script_active(opts))) {
        fill_settings_view(host, opts, profile, auth, use_profile, &stats_cache, &look, flow, 0, &uview);
        dp_settings_ui_render(ui, &uview, &uframe);
      }
      int closed = 0;
      int keyed_open = (keys != 0u && !ev.mouse_clicked) ? 1 : 0;
      int ares = run_about_screen(
        host, opts, profile, use_profile, theme, io_script_pos, NULL,
        uframe.pixels ? &uframe : NULL, NULL,
        DP_ABOUT_SEC_PRIVACY, keyed_open, NULL, &closed
      );
      if (closed || ares < 0) {
        if (out_window_closed) *out_window_closed = closed;
        result = ares < 0 ? -1 : 0;
        break;
      }
      settings_look_sync(&look, profile, use_profile);
      if (theme) dp_settings_ui_set_theme(ui, theme->pref, theme->mode);
      menu_host_config_for(host, opts, theme, "Settings - Dreamports", &mcfg);
      if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        result = -1;
        break;
      }
      last_frame_ns = 0ULL;
      dt_ms = 16u;
      need_first_draw = 1;
    } else if (act == DP_SETTINGS_ACT_BACK) {
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_CLOSE);
      if (animate_view) dp_settings_ui_begin_close(ui, look.motion);
    }

    if (state_changed) settle_ms = 260u;
    int has_bg = (sync_job != NULL || arch_job != NULL || upd_job != NULL || flow->kind != DP_SYNC_FLOW_NONE || s_settings_save_dirty) ? 1 : 0;
    int can_idle = (async_io && !dump_settings_file && settle_ms == 0u &&
                    !dp_settings_ui_is_animating(ui) && !ev.mouse_down && !ev.finger.down &&
                    act == DP_SETTINGS_ACT_NONE) ? 1 : 0;
    if (can_idle) {
      (void)dp_host_wait_event_timeout(host, has_bg ? 50 : 250);
      last_frame_ns = dp_host_now_ns();
      dt_ms = 16u;
      continue;
    }

    uint32_t tick_dt = (opts->headless || opts_script_active(opts)) ? 16u : dt_ms;
    dp_settings_ui_tick(ui, tick_dt);
    if (opts->headless || opts_script_active(opts)) ui->scroll_vis = (double)ui->scroll_px;

    dp_settings_view view;
    fill_settings_view(host, opts, profile, auth, use_profile, &stats_cache, &look, flow, ev.drag_hover, &view);

    dp_frame frame;
    dp_settings_ui_render(ui, &view, &frame);
    if (!ui_present(host, &frame, tick_dt)) {
      result = -1;
      break;
    }
    if (dump_settings_file) write_frame_pixels(dump_settings_file, host, &frame);
    if (act != DP_SETTINGS_ACT_BACK) emit_ui_trace(host, theme, "settings", NULL, ui, NULL);
    if (settle_ms > tick_dt) settle_ms -= tick_dt;
    else settle_ms = 0u;

    if ((!animate_view && act == DP_SETTINGS_ACT_BACK) || dp_settings_ui_close_done(ui)) {
      if (animate_view && ui->bare_pixels) labels_going_back(ui->labels_from, ui->view_ms, ui->anim_motion);
      result = 0;
      break;
    }
    if (!opts_script_active(opts)) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  flush_settings_save(1);
  update_check_job_cancel(upd_job);
  profile_archive_job_cancel(arch_job);
  sync_bg_job_cancel(sync_job);
  dp_sync_flow_cancel(flow);
  dp_settings_ui_free(ui);
  free(flow);
  free(ui);
  return result;
}

#define ACH_APPEND_CAP 64

typedef struct ach_append_item {
  char path[DP_ACHIEVEMENTS_PATH_MAX];
  char game_id[128];
  char ach_id[DP_ACHIEVEMENT_ID_MAX + 1u];
  int64_t timestamp_ms;
} ach_append_item;

typedef struct ach_append_worker {
  dp_bg_mutex mu;
  int mu_ready;
  int running;
  int io_failed;
  int head;
  int count;
  ach_append_item *items;
} ach_append_worker;

static void ach_append_worker_init(ach_append_worker *w) {
  if (!w) return;
  memset(w, 0, sizeof *w);
  w->mu_ready = dp_bg_mutex_init(&w->mu);
  w->items = (ach_append_item *)calloc(ACH_APPEND_CAP, sizeof(ach_append_item));
}

static void ach_append_worker_run(void *arg) {
  ach_append_worker *w = (ach_append_worker *)arg;
  for (;;) {
    dp_bg_mutex_lock(&w->mu);
    if (w->count == 0) {
      w->running = 0;
      dp_bg_mutex_unlock(&w->mu);
      return;
    }
    ach_append_item *it = (ach_append_item *)malloc(sizeof *it);
    if (!it) {
      w->io_failed = 1;
      w->running = 0;
      dp_bg_mutex_unlock(&w->mu);
      return;
    }
    *it = w->items[w->head];
    w->head = (w->head + 1) % ACH_APPEND_CAP;
    w->count--;
    dp_bg_mutex_unlock(&w->mu);

    dp_achievements_store *tmp = (dp_achievements_store *)calloc(1u, sizeof *tmp);
    int failed = 0;
    if (!tmp) {
      failed = 1;
    } else {
      char err[256];
      dp_achievements_init(tmp, it->path);
      if (dp_achievements_merge_unlock(tmp, it->game_id, it->ach_id, it->timestamp_ms, err, sizeof err) < 0) {
        fprintf(stderr, "%s\n", err[0] ? err : "failed to persist achievement unlock");
        failed = 1;
      }
      dp_achievements_free(tmp);
      free(tmp);
    }
    free(it);
    if (failed) {
      dp_bg_mutex_lock(&w->mu);
      w->io_failed = 1;
      dp_bg_mutex_unlock(&w->mu);
    }
  }
}

static int ach_append_worker_enqueue(
  ach_append_worker *w,
  const char *path,
  const char *game_id,
  const char *ach_id,
  int64_t ts_ms
) {
  if (!w || !w->mu_ready || !w->items || !path || !path[0]) return 0;
  dp_bg_mutex_lock(&w->mu);
  if (w->count >= ACH_APPEND_CAP) {
    dp_bg_mutex_unlock(&w->mu);
    return 0;
  }
  int tail = (w->head + w->count) % ACH_APPEND_CAP;
  ach_append_item *dst = &w->items[tail];
  snprintf(dst->path, sizeof dst->path, "%s", path);
  snprintf(dst->game_id, sizeof dst->game_id, "%s", game_id);
  snprintf(dst->ach_id, sizeof dst->ach_id, "%s", ach_id);
  dst->timestamp_ms = ts_ms;
  w->count++;
  int need_spawn = !w->running;
  if (need_spawn) w->running = 1;
  dp_bg_mutex_unlock(&w->mu);
  if (need_spawn && !dp_bg_spawn(ach_append_worker_run, w)) {
    dp_bg_mutex_lock(&w->mu);
    w->running = 0;
    dp_bg_mutex_unlock(&w->mu);
    return 0;
  }
  return 1;
}

static void ach_append_worker_flush(ach_append_worker *w, int *out_failed) {
  if (!w || !w->mu_ready) return;
  for (;;) {
    dp_bg_mutex_lock(&w->mu);
    int busy = w->running || w->count > 0;
    int failed = w->io_failed;
    dp_bg_mutex_unlock(&w->mu);
    if (!busy) {
      if (out_failed && failed) *out_failed = 1;
      return;
    }
    dp_host_delay_ns(2000000ULL);
  }
}

static void ach_append_worker_destroy(ach_append_worker *w) {
  if (!w) return;
  ach_append_worker_flush(w, NULL);
  free(w->items);
  w->items = NULL;
  if (w->mu_ready) {
    dp_bg_mutex_destroy(&w->mu);
    w->mu_ready = 0;
  }
}

typedef struct unlock_hook_ctx {
  dp_achievements_store *store;
  const dp_profile *profile;
  dp_profile_auth *auth;
  const dp_module_info *info;
  dp_host *host;
  const launcher_theme_state *theme;
  const launcher_opts *opts;
  double sound_rate;
  uint32_t unlocks;
  dp_hud_toast_queue *toasts;
  int toast_uploaded_count;
  uint64_t toast_last_ns;
  ach_append_worker append_worker;
  int io_failed;
} unlock_hook_ctx;

/* In-game trophy chime plays whenever game audio is unmuted (decoupled from menu_sounds). */
static void toast_trigger_chime(unlock_hook_ctx *ctx) {
  if (!ctx || !ctx->host || !ctx->opts || ctx->opts->muted || ctx->opts->headless ||
      ctx->opts->ui_keys_script) {
    return;
  }
  enum { CHIME_CAP = 24576 };
  static float s_chime_l[CHIME_CAP];
  static float s_chime_r[CHIME_CAP];
  double out_rate = dp_host_output_rate(ctx->host);
  if (!(out_rate > 0.0)) out_rate = 48000.0;
  int n = dp_ui_sound_synth(DP_UI_SND_UNLOCK, out_rate, s_chime_l, s_chime_r, CHIME_CAP);
  if (n > 0) (void)dp_host_play_ui_sound(ctx->host, s_chime_l, s_chime_r, n, 0);
}

static void hud_toast_upload(unlock_hook_ctx *ctx, uint8_t alpha, int offset_x) {
  if (!ctx || !ctx->host || !ctx->toasts) return;
  if (!dp_hud_toast_queue_active(ctx->toasts)) {
    dp_host_clear_hud_slot(ctx->host, DP_HUD_SLOT_TOAST);
    ctx->toast_uploaded_count = 0;
    return;
  }
  dp_frame toast_frame;
  dp_theme_mode mode = ctx->theme ? ctx->theme->mode : DP_THEME_MODE_LIGHT;
  if (dp_hud_toast_queue_render(ctx->toasts, mode, &toast_frame)) {
    dp_host_set_hud_slot(ctx->host, DP_HUD_SLOT_TOAST, &toast_frame, DP_HUD_TOP_RIGHT, 16, 16, alpha);
    dp_host_set_hud_slot_anim(ctx->host, DP_HUD_SLOT_TOAST, offset_x, 0, alpha);
    ctx->toast_uploaded_count = ctx->toasts->count;
  }
}

static void hud_push_toast(
  unlock_hook_ctx *ctx,
  dp_toast_kind kind,
  dp_toast_accent accent,
  int is_error,
  const char *kicker,
  const char *title,
  const char *detail
) {
  if (!ctx || !ctx->host || !ctx->toasts || !title || !title[0]) return;
  int was_empty = !dp_hud_toast_queue_active(ctx->toasts);
  dp_hud_toast_item item;
  memset(&item, 0, sizeof item);
  item.kind = kind;
  item.accent = accent;
  item.is_error = is_error ? 1 : 0;
  if (kicker && kicker[0]) snprintf(item.kicker, sizeof item.kicker, "%s", kicker);
  snprintf(item.title, sizeof item.title, "%s", title);
  if (detail && detail[0]) snprintf(item.detail, sizeof item.detail, "%s", detail);
  if (!dp_hud_toast_queue_push(ctx->toasts, &item)) return;

  dp_motion_pref motion = (ctx->opts && ctx->opts->headless) ? DP_MOTION_CALM : current_ui_motion();
  uint8_t alpha = 255u;
  int offset_x = 0;
  (void)dp_hud_toast_queue_tick(ctx->toasts, 0u, motion, &alpha, &offset_x);
  if (was_empty) {
    ctx->toast_last_ns = dp_host_now_ns();
    hud_toast_upload(ctx, alpha, offset_x);
    if (kind == DP_TOAST_TROPHY) toast_trigger_chime(ctx);
  } else {
    hud_toast_upload(ctx, alpha, offset_x);
  }
}

static void toast_queue_step(unlock_hook_ctx *ctx, uint64_t now_ns, int calm) {
  if (!ctx || !ctx->host || !ctx->toasts) return;
  if (!dp_hud_toast_queue_active(ctx->toasts)) {
    if (ctx->toast_uploaded_count > 0) {
      dp_host_clear_hud_slot(ctx->host, DP_HUD_SLOT_TOAST);
      ctx->toast_uploaded_count = 0;
    }
    return;
  }
  uint32_t dt_ms = 0u;
  if (ctx->toast_last_ns > 0ULL && now_ns > ctx->toast_last_ns) {
    uint64_t dt = (now_ns - ctx->toast_last_ns) / 1000000ULL;
    if (dt > 100ULL) dt = 100ULL;
    dt_ms = (uint32_t)dt;
  }
  ctx->toast_last_ns = now_ns;

  int prev_count = ctx->toasts->count;
  dp_motion_pref motion = ((ctx->opts && ctx->opts->headless) || calm) ? DP_MOTION_CALM : DP_MOTION_FULL;
  uint8_t alpha = 255u;
  int offset_x = 0;
  int active = dp_hud_toast_queue_tick(ctx->toasts, dt_ms, motion, &alpha, &offset_x);
  if (!active) {
    dp_host_clear_hud_slot(ctx->host, DP_HUD_SLOT_TOAST);
    ctx->toast_uploaded_count = 0;
    return;
  }
  if (ctx->toasts->count != prev_count || ctx->toast_uploaded_count != ctx->toasts->count) {
    hud_toast_upload(ctx, alpha, offset_x);
    if (ctx->toasts->count < prev_count && ctx->toasts->items[0].kind == DP_TOAST_TROPHY) {
      toast_trigger_chime(ctx);
    }
  } else {
    dp_host_set_hud_slot_anim(ctx->host, DP_HUD_SLOT_TOAST, offset_x, 0, alpha);
  }
}

static void toast_queue_pause(unlock_hook_ctx *ctx) {
  if (!ctx || !ctx->host) return;
  dp_host_clear_hud_slot(ctx->host, DP_HUD_SLOT_TOAST);
  ctx->toast_uploaded_count = 0;
  ctx->toast_last_ns = 0ULL;
}

static void toast_queue_resume(unlock_hook_ctx *ctx, int calm) {
  if (!ctx || !ctx->host || !ctx->toasts) return;
  ctx->toast_last_ns = dp_host_now_ns();
  if (dp_hud_toast_queue_active(ctx->toasts)) {
    dp_motion_pref motion = ((ctx->opts && ctx->opts->headless) || calm) ? DP_MOTION_CALM : DP_MOTION_FULL;
    uint8_t alpha = 255u;
    int offset_x = 0;
    if (dp_hud_toast_queue_tick(ctx->toasts, 0u, motion, &alpha, &offset_x)) {
      hud_toast_upload(ctx, alpha, offset_x);
    }
  }
}

static void on_game_unlock(const char *id, void *userdata) {
  unlock_hook_ctx *ctx = (unlock_hook_ctx *)userdata;
  if (!ctx || !ctx->store || !ctx->info || !id || !id[0]) return;
  int async_disk = (ctx->opts && !ctx->opts->headless && !opts_script_active(ctx->opts) &&
                    ctx->store->path[0] != '\0') ? 1 : 0;
  char err[256];
  int rec = 0;
  if (async_disk) {
    char saved_ch = ctx->store->path[0];
    ctx->store->path[0] = '\0';
    rec = dp_achievements_record(
      ctx->store,
      ctx->info->game_id,
      id,
      0,
      ctx->info->achievements,
      ctx->info->achievement_count,
      err,
      sizeof err
    );
    ctx->store->path[0] = saved_ch;
    if (rec == 1) {
      int64_t ts = 0;
      (void)dp_achievements_earned_at(ctx->store, ctx->info->game_id, id, &ts);
      if (!ach_append_worker_enqueue(&ctx->append_worker, ctx->store->path, ctx->info->game_id, id, ts)) {
        dp_achievements_store *tmp = (dp_achievements_store *)calloc(1u, sizeof *tmp);
        if (!tmp) {
          ctx->io_failed = 1;
          return;
        }
        dp_achievements_init(tmp, ctx->store->path);
        int mr = dp_achievements_merge_unlock(tmp, ctx->info->game_id, id, ts, err, sizeof err);
        dp_achievements_free(tmp);
        free(tmp);
        if (mr < 0) {
          fprintf(stderr, "%s\n", err[0] ? err : "failed to persist achievement unlock");
          ctx->io_failed = 1;
          return;
        }
      }
    }
  } else {
    rec = dp_achievements_record(
      ctx->store,
      ctx->info->game_id,
      id,
      0,
      ctx->info->achievements,
      ctx->info->achievement_count,
      err,
      sizeof err
    );
  }
  if (rec < 0) {
    fprintf(stderr, "%s\n", err[0] ? err : "failed to persist achievement unlock");
    ctx->io_failed = 1;
    return;
  }
  if (rec == 0) return;
  ctx->unlocks++;
  if (ctx->profile && ctx->profile->settings.sync_enabled &&
      dp_sync_is_signed_in_for_server(ctx->auth, ctx->profile->settings.server_url)) {
    int64_t ts = 0;
    if (dp_achievements_earned_at(ctx->store, ctx->info->game_id, id, &ts) && ts > 0) {
      (void)dp_sync_send_unlock(ctx->profile, ctx->auth, ctx->store, ctx->info->game_id, id, ts);
    }
  }
  if (ctx->host && ctx->toasts) {
    const dp_achievement_desc *desc = dp_achievements_find_declared(
      ctx->info->achievements, ctx->info->achievement_count, id
    );
    const char *title = (desc && desc->title && desc->title[0]) ? desc->title : id;
    dp_game_status gstat = dp_achievements_game_status(
      ctx->store, ctx->info->game_id, ctx->info->achievements, ctx->info->achievement_count
    );
    dp_toast_accent accent = DP_TOAST_ACCENT_DEFAULT;
    if (gstat == DP_GAME_STATUS_MASTERED) accent = DP_TOAST_ACCENT_MASTERED;
    else if (desc && desc->beaten) accent = DP_TOAST_ACCENT_BEATEN;
    hud_push_toast(ctx, DP_TOAST_TROPHY, accent, 0, NULL, title, (desc && desc->description) ? desc->description : NULL);
  }
}

static void apply_catalog_session_copies(dp_copies_state *copies, const dp_catalog_game *game) {
  if (!copies || !game || !game->session_copies || game->session_copy_count == 0u) return;
  for (uint32_t i = 0u; i < game->session_copy_count; i++) {
    const dp_session_copy *sc = &game->session_copies[i];
    if (!sc->slot_id[0] || !sc->path[0]) continue;
    int idx = dp_copies_find_slot(copies, sc->slot_id);
    if (idx < 0 || copies->slots[idx].ready) continue;
    const char *p = sc->path;
    char note[256];
    (void)dp_copies_add_files(copies, &p, 1, sc->slot_id, 0, note, sizeof note);
  }
}

static void record_game_error(char *out_err, size_t out_err_size, const char *msg) {
  const char *text = (msg && msg[0]) ? msg : "The game stopped unexpectedly.";
  fprintf(stderr, "%s\n", text);
  if (out_err && out_err_size > 0u) snprintf(out_err, out_err_size, "%s", text);
}

static void build_module_achievement_view(
  const dp_module_info *info,
  const dp_achievements_store *achievements,
  dp_catalog_game *out_view,
  int *out_earned
) {
  memset(out_view, 0, sizeof *out_view);
  if (out_earned) *out_earned = 0;
  if (!info) return;
  snprintf(out_view->game_id, sizeof out_view->game_id, "%s", info->game_id ? info->game_id : "game");
  snprintf(out_view->title, sizeof out_view->title, "%s",
           (info->title && info->title[0]) ? info->title : out_view->game_id);
  if (!info->achievements || info->achievement_count == 0u) return;

  uint32_t acount = info->achievement_count;
  if (acount > DP_ACHIEVEMENTS_MAX_PER_GAME) acount = DP_ACHIEVEMENTS_MAX_PER_GAME;
  out_view->achievements = (dp_catalog_achievement *)calloc(acount, sizeof *out_view->achievements);
  out_view->module_achievements = (dp_achievement_desc *)calloc(acount, sizeof *out_view->module_achievements);
  if (!out_view->achievements || !out_view->module_achievements) {
    free(out_view->achievements);
    free(out_view->module_achievements);
    out_view->achievements = NULL;
    out_view->module_achievements = NULL;
    return;
  }
  out_view->achievement_count = acount;
  int earned = 0;
  for (uint32_t ai = 0u; ai < acount; ai++) {
    const dp_achievement_desc *src = &info->achievements[ai];
    snprintf(out_view->achievements[ai].id, sizeof out_view->achievements[ai].id, "%s", src->id ? src->id : "");
    snprintf(out_view->achievements[ai].title, sizeof out_view->achievements[ai].title, "%s",
             (src->title && src->title[0]) ? src->title : out_view->achievements[ai].id);
    snprintf(out_view->achievements[ai].description, sizeof out_view->achievements[ai].description, "%s",
             src->description ? src->description : "");
    out_view->achievements[ai].beaten = src->beaten ? 1 : 0;
    out_view->module_achievements[ai].id = out_view->achievements[ai].id;
    out_view->module_achievements[ai].title = out_view->achievements[ai].title;
    out_view->module_achievements[ai].description = out_view->achievements[ai].description;
    out_view->module_achievements[ai].beaten = out_view->achievements[ai].beaten;
    if (achievements && dp_achievements_earned_at(achievements, out_view->game_id, out_view->achievements[ai].id,
                                                 &out_view->achievements[ai].timestamp_ms)) {
      out_view->achievements[ai].earned = 1;
      earned++;
    }
  }
  if (out_earned) *out_earned = earned;
}

/* Asks the game to show what the window has room for now: its original screen, or with Widescreen on more around it.
   Every frame, as the window's size, the touch buttons, the picked size and the sheet all change that. */
static void apply_module_view_size(
  const dp_loaded_module *mod,
  const dp_module_info *info,
  const dp_copies_state *copies,
  dp_host *host
) {
  if (!mod || !mod->set_view_fn || !info || !host) return;
  int wide_on = 0;
  if (copies) {
    for (uint32_t i = 0u; i < copies->extra_count && i < DP_COPIES_MAX_EXTRAS; i++) {
      const char *eid = (info->extras && i < info->extra_count) ? info->extras[i].id : NULL;
      if (eid && strcmp(eid, "widescreen") == 0 && dp_copies_extra_available(copies, i) && copies->extra_enabled[i]) {
        wide_on = 1;
        break;
      }
    }
  }
  int max_w = info->screen_width > 0 ? info->screen_width : 240;
  int max_h = info->screen_height > 0 ? info->screen_height : 160;
  if (wide_on) {
    int is_gba = (info->console_id && strcmp(info->console_id, "gba") == 0);
    max_w = is_gba ? 480 : (max_w * 3) / 2;
    max_h = is_gba ? 270 : (max_h * 4) / 3;
  }
  int vw = 0, vh = 0;
  if (dp_host_fit_view(host, max_w, max_h, &vw, &vh)) (void)mod->set_view_fn(vw, vh);
}

/* What the sheet shows of a game that stopped by itself, in place of Settings (pause_ui.h, the stopped view), and what
   the player picked there. */
typedef struct stopped_sheet {
  const char *text;
  const dp_rewind *rewind;
  int rewind_seconds;
} stopped_sheet;

static void write_u32_le(uint8_t *dst, uint32_t v) {
  dst[0] = (uint8_t)(v & 0xFFu);
  dst[1] = (uint8_t)((v >> 8) & 0xFFu);
  dst[2] = (uint8_t)((v >> 16) & 0xFFu);
  dst[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t read_u32_le(const uint8_t *src) {
  return (uint32_t)src[0] | ((uint32_t)src[1] << 8) | ((uint32_t)src[2] << 16) | ((uint32_t)src[3] << 24);
}

static int pack_module_state(const dp_loaded_module *mod, uint8_t **out_buf, size_t *out_size) {
  if (out_buf) *out_buf = NULL;
  if (out_size) *out_size = 0u;
  if (!mod || !mod->state_fn || !out_buf || !out_size) return 0;
  dp_state_part parts[DP_REWIND_MOST_PARTS];
  int part_count = mod->state_fn(parts, DP_REWIND_MOST_PARTS);
  if (part_count <= 0) return 0;
  size_t total = 12u; /* "DPST\x01\0\0\0" + uint32 part_count */
  for (int i = 0; i < part_count; i++) {
    if (!parts[i].bytes && parts[i].size > 0u) return 0;
    if (parts[i].size > DP_STATE_MAX_BYTES || total + 4u + (size_t)parts[i].size > DP_STATE_MAX_BYTES) return 0;
    total += 4u + (size_t)parts[i].size;
  }
  uint8_t *buf = (uint8_t *)malloc(total);
  if (!buf) return 0;
  static const uint8_t MAGIC[8] = { 'D', 'P', 'S', 'T', 1u, 0u, 0u, 0u };
  memcpy(buf, MAGIC, 8u);
  write_u32_le(buf + 8u, (uint32_t)part_count);
  size_t pos = 12u;
  for (int i = 0; i < part_count; i++) {
    write_u32_le(buf + pos, (uint32_t)parts[i].size);
    pos += 4u;
    if (parts[i].size > 0u) {
      memcpy(buf + pos, parts[i].bytes, (size_t)parts[i].size);
      pos += (size_t)parts[i].size;
    }
  }
  *out_buf = buf;
  *out_size = total;
  return 1;
}

static int unpack_module_state(
  const dp_loaded_module *mod,
  const uint8_t *buf,
  size_t size,
  char *err,
  size_t err_sz
) {
  if (err && err_sz > 0u) err[0] = '\0';
  if (!mod || !mod->state_fn || !mod->state_restored_fn || !buf || size < 12u) {
    if (err && err_sz > 0u) snprintf(err, err_sz, "This game does not support quick states.");
    return 0;
  }
  static const uint8_t MAGIC[8] = { 'D', 'P', 'S', 'T', 1u, 0u, 0u, 0u };
  if (memcmp(buf, MAGIC, 8u) != 0) {
    if (err && err_sz > 0u) snprintf(err, err_sz, "Save state header is invalid.");
    return 0;
  }
  dp_state_part parts[DP_REWIND_MOST_PARTS];
  int part_count = mod->state_fn(parts, DP_REWIND_MOST_PARTS);
  uint32_t stored_parts = read_u32_le(buf + 8u);
  if (part_count <= 0 || stored_parts != (uint32_t)part_count) {
    if (err && err_sz > 0u) snprintf(err, err_sz, "Save state was created by a different build of this game.");
    return 0;
  }
  size_t pos = 12u;
  for (int i = 0; i < part_count; i++) {
    if (pos + 4u > size) {
      if (err && err_sz > 0u) snprintf(err, err_sz, "Save state file is truncated.");
      return 0;
    }
    uint32_t psz = read_u32_le(buf + pos);
    pos += 4u;
    if ((size_t)psz != parts[i].size || pos + (size_t)psz > size) {
      if (err && err_sz > 0u) snprintf(err, err_sz, "Save state layout does not match this version.");
      return 0;
    }
    pos += (size_t)psz;
  }
  if (pos != size) {
    if (err && err_sz > 0u) snprintf(err, err_sz, "Save state file size mismatch.");
    return 0;
  }
  pos = 12u;
  for (int i = 0; i < part_count; i++) {
    uint32_t psz = read_u32_le(buf + pos);
    pos += 4u;
    if (psz > 0u && parts[i].bytes) memcpy(parts[i].bytes, buf + pos, (size_t)psz);
    pos += (size_t)psz;
  }
  mod->state_restored_fn();
  if (!mod->state_fn) { /* gone with a crash as it took the state in, which the next step tells of */
    if (err && err_sz > 0u) snprintf(err, err_sz, "The game crashed while loading this save state.");
    return 0;
  }
  if (mod->api && mod->api->clear_error) mod->api->clear_error();
  return 1;
}

static int aspect_mode_from_display_scale(int ds) {
  if (ds == DP_DISPLAY_SCALE_FIT) return 2;
  if (ds == DP_DISPLAY_SCALE_AUTO) return 1;
  return 0;
}

static int display_scale_from_aspect_mode(int am, int cur_scale) {
  if (am == 2) return DP_DISPLAY_SCALE_FIT;
  if (am == 1) return DP_DISPLAY_SCALE_AUTO;
  if (cur_scale >= DP_DISPLAY_SCALE_1X && cur_scale <= DP_DISPLAY_SCALE_4X) return cur_scale;
  return DP_DISPLAY_SCALE_1X;
}

static int take_game_screenshot(
  const dp_profile *profile,
  int use_profile,
  const char *game_id,
  const dp_frame *frame,
  unlock_hook_ctx *hud_ctx,
  char *out_note,
  size_t out_note_sz
) {
  if (out_note && out_note_sz > 0u) out_note[0] = '\0';
  if (!use_profile || !profile) {
    if (out_note && out_note_sz > 0u) snprintf(out_note, out_note_sz, "Screenshots require an active profile folder.");
    return 0;
  }
  if (!frame || !frame->pixels || frame->width <= 0 || frame->height <= 0) {
    if (out_note && out_note_sz > 0u) snprintf(out_note, out_note_sz, "No gameplay frame ready for screenshot.");
    return 0;
  }
  char *saved_path = (char *)calloc(1u, DP_PROFILE_PATH_MAX);
  char serr[256];
  serr[0] = '\0';
  int ok = saved_path && dp_profile_save_screenshot(
    profile, game_id, frame->pixels, frame->width, frame->height, frame->stride_pixels,
    saved_path, DP_PROFILE_PATH_MAX, serr, sizeof serr
  );
  if (ok) {
    const char *base = extract_basename(saved_path);
    if (out_note && out_note_sz > 0u) {
      snprintf(out_note, out_note_sz, "Saved screenshot: %.160s", (base && base[0]) ? base : "screenshot.png");
    }
    if (hud_ctx) {
      hud_push_toast(hud_ctx, DP_TOAST_SCREENSHOT, DP_TOAST_ACCENT_DEFAULT, 0,
                     "Screenshot saved", (base && base[0]) ? base : "screenshot.png", NULL);
    }
  } else {
    if (out_note && out_note_sz > 0u) snprintf(out_note, out_note_sz, "%s", serr[0] ? serr : "Could not save screenshot.");
  }
  free(saved_path);
  return ok;
}

static void free_pause_state_thumbs(dp_media_frame thumbs[DP_PAUSE_STATE_SLOTS]) {
  for (int i = 0; i < DP_PAUSE_STATE_SLOTS; i++) dp_media_frame_free(&thumbs[i]);
}

static void refresh_pause_states(
  dp_pause_ui *ui,
  const dp_profile *profile,
  int use_profile,
  const dp_loaded_module *mod,
  const dp_module_info *info,
  dp_media_frame thumbs[DP_PAUSE_STATE_SLOTS]
) {
  free_pause_state_thumbs(thumbs);
  int supported = (use_profile && profile && mod && mod->state_fn && mod->state_restored_fn) ? 1 : 0;
  dp_pause_state_slot pslots[DP_PAUSE_STATE_SLOTS];
  memset(pslots, 0, sizeof pslots);
  if (supported) {
    dp_state_slot_info *sinfo = (dp_state_slot_info *)calloc(DP_STATE_SLOT_COUNT, sizeof *sinfo);
    if (sinfo) {
      (void)dp_profile_list_states(profile, info->game_id, sinfo);
      for (int i = 0; i < DP_PAUSE_STATE_SLOTS; i++) {
        pslots[i].exists = sinfo[i].exists;
        pslots[i].timestamp_ms = sinfo[i].timestamp_ms;
        pslots[i].bytes = sinfo[i].bytes;
        if (sinfo[i].exists && sinfo[i].thumb_path[0]) {
          char terr[128];
          if (dp_media_load_png_file(sinfo[i].thumb_path, &thumbs[i], terr, sizeof terr) &&
              thumbs[i].pixels && thumbs[i].width > 0 && thumbs[i].height > 0) {
            pslots[i].thumb_pixels = thumbs[i].pixels;
            pslots[i].thumb_w = thumbs[i].width;
            pslots[i].thumb_h = thumbs[i].height;
            pslots[i].thumb_stride = thumbs[i].width;
          }
        }
      }
      free(sinfo);
    }
  }
  dp_pause_ui_set_states(ui, supported, pslots, wall_time_ms());
}

static void sync_pause_display_opts(
  dp_pause_ui *ui,
  const dp_host *host,
  const launcher_opts *opts,
  const dp_game_config *game_cfg,
  int is_game_scope,
  int display_filter,
  int perf_hud,
  int refresh_hz,
  int touch_haptics,
  int game_speed
) {
  dp_pause_display_opts d;
  memset(&d, 0, sizeof d);
  d.is_game_scope = is_game_scope ? 1 : 0;
  d.has_game_override = (game_cfg && !dp_profile_game_config_is_default(game_cfg)) ? 1 : 0;
  d.aspect_mode = aspect_mode_from_display_scale(opts->display_scale);
  d.display_filter = display_filter;
  d.fullscreen = dp_host_fullscreen(host);
  d.can_fullscreen = dp_host_can_fullscreen();
  d.perf_hud = perf_hud;
  d.refresh_hz = dp_profile_refresh_hz_index(refresh_hz);
  d.touch_mode = (int)opts->touch_mode;
  d.touch_haptics = touch_haptics;
  d.can_touch_haptic = dp_host_can_touch_haptic(host);
  d.game_speed = game_speed;
  dp_pause_ui_set_display(ui, &d);
}

/* Returns 0 to go back to the game, 1 to leave it, -1 when the sheet can't be shown, and 2 to rewind by
   `stopped->rewind_seconds` (when stopped) or `*out_rewind_seconds` (voluntary pause rewind). */
static int run_pause_sheet(
  dp_host *host,
  const dp_loaded_module *mod,
  dp_copies_state *copies,
  const dp_frame *last_game_frame,
  int has_game_frame,
  const dp_report_session *rec,
  const dp_rewind *voluntary_rewind,
  int touch_visible,
  launcher_opts *opts,
  dp_profile *profile,
  dp_profile_auth *auth,
  int use_profile,
  dp_controls_store *controls,
  dp_console_controls *resolved_cc,
  dp_console_controls *p2_controls,
  dp_achievements_store *achievements,
  launcher_theme_state *theme,
  dp_catalog_game *sync_game,
  dp_game_config *game_cfg,
  dp_touch_custom_layout *touch_custom,
  int *io_game_speed,
  int *io_display_filter,
  int *io_perf_hud,
  int *io_refresh_hz,
  int *io_touch_haptics,
  int speed_locked,
  unlock_hook_ctx *hud_ctx,
  size_t *io_script_pos,
  FILE *dump_pause_file,
  int hosted,
  stopped_sheet *stopped,
  int *out_rewind_seconds,
  int *out_state_loaded,
  int *out_window_closed
) {
  if (out_window_closed) *out_window_closed = 0;
  if (out_rewind_seconds) *out_rewind_seconds = 0;
  if (out_state_loaded) *out_state_loaded = 0;
  const dp_module_info *info = mod->api->info();

  dp_host_clear_audio(host);
  dp_host_clear_hud_slot(host, DP_HUD_SLOT_TOAST);
  dp_host_clear_hud_slot(host, DP_HUD_SLOT_PERF);
  if (!opts->headless) {
    dp_host_set_vsync(host, 1);
    dp_host_set_screensaver(host, 1);
  }

  dp_host_config mcfg;
  char title[300];
  snprintf(title, sizeof title, "%s - %s", stopped ? "The game stopped" : "Settings",
           (info->title && info->title[0]) ? info->title : "Dreamports");
  menu_host_config_for(host, opts, theme, title, &mcfg);
  char err[512];
  if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }
  play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_OPEN);

  dp_pause_ui *ui = (dp_pause_ui *)calloc(1u, sizeof *ui);
  if (!ui) return -1;
  dp_pause_ui_init(ui);
  if (has_game_frame && last_game_frame && last_game_frame->pixels) {
    dp_pause_ui_set_game_frame(ui, last_game_frame->pixels, last_game_frame->width,
                               last_game_frame->height, last_game_frame->stride_pixels);
  }
  dp_pause_ui_set_extras(ui, info, copies);

  dp_catalog_game *ach_view = (dp_catalog_game *)calloc(1u, sizeof *ach_view);
  if (ach_view) {
    int earned = 0;
    build_module_achievement_view(info, achievements, ach_view, &earned);
    ui->has_achievements = (ach_view->achievement_count > 0u) ? 1 : 0;
    ui->earned_achievements = earned;
    ui->total_achievements = (int)ach_view->achievement_count;
    {
      int beaten_total = 0, beaten_earned = 0;
      for (uint32_t ai = 0u; ai < ach_view->achievement_count; ai++) {
        if (ach_view->achievements[ai].beaten) {
          beaten_total++;
          if (ach_view->achievements[ai].earned) beaten_earned++;
        }
      }
      ui->ach_beaten = (beaten_total > 0 && beaten_earned == beaten_total) ? 1 : 0;
      ui->ach_mastered = (ach_view->achievement_count > 0u && earned == (int)ach_view->achievement_count) ? 1 : 0;
    }
    free(ach_view->achievements);
    free(ach_view->module_achievements);
    free(ach_view);
  }

  ui->has_viewer = (mod->assets_fn != NULL || (copies && copies->slot_count > 0u)) ? 1 : 0;
  ui->extras_implemented = (!mod->extras_supported_fn || mod->extras_supported_fn() != 0) ? 1 : 0;
  ui->base_game_w = info->screen_width > 0 ? info->screen_width : 240;
  ui->base_game_h = info->screen_height > 0 ? info->screen_height : 160;
  ui->sound_on = !opts->muted;
  ui->display_scale = opts->display_scale;
  ui->integer_scale = opts->integer_scale;
  ui->touch_opacity = opts->touch_opacity;
  dp_pause_ui_set_volume(ui, (int)(opts->volume * 100.0f + 0.5f));
  dp_pause_ui_set_touch_visible(ui, (opts->headless || opts_script_active(opts)) ? 1 : touch_visible);
  dp_media_frame state_thumbs[DP_PAUSE_STATE_SLOTS];
  memset(state_thumbs, 0, sizeof state_thumbs);
  refresh_pause_states(ui, profile, use_profile, mod, info, state_thumbs);
  int is_game_scope = (use_profile && game_cfg && !dp_profile_game_config_is_default(game_cfg)) ? 1 : 0;
  int cur_speed = io_game_speed ? *io_game_speed : 100;
  int cur_filter = io_display_filter ? *io_display_filter : (use_profile ? profile->settings.display_filter : 0);
  int cur_perf = io_perf_hud ? *io_perf_hud : (use_profile ? profile->settings.perf_hud : 0);
  int cur_refresh_hz = io_refresh_hz ? dp_profile_normalize_refresh_hz(*io_refresh_hz)
    : (use_profile && profile ? dp_profile_normalize_refresh_hz(profile->settings.refresh_hz) : 60);
  int cur_haptics = io_touch_haptics ? *io_touch_haptics : (use_profile ? profile->settings.touch_haptics : 1);
  dp_pause_ui_set_speed(ui, cur_speed);
  sync_pause_display_opts(ui, host, opts, game_cfg, is_game_scope, cur_filter, cur_perf, cur_refresh_hz, cur_haptics, cur_speed);
  /* only a finger on the game itself brings the touch buttons out, so this can't change while the sheet is open */
  dp_touch_rect in_room;
  ui->size_settled = dp_host_game_behind(host, opts->touch_mode, ui->base_game_w, ui->base_game_h, 0, 0, &in_room);
  theme_state_sync_from_host(theme, host, NULL);
  if (theme) dp_pause_ui_set_theme(ui, theme->pref, theme->mode);
  if (stopped) {
    int seconds[DP_REWIND_CHOICES];
    int count = 0;
    for (int c = 0; stopped->rewind && c < DP_REWIND_CHOICES; c++) {
      if (dp_rewind_can(stopped->rewind, dp_rewind_choice_seconds[c])) seconds[count++] = dp_rewind_choice_seconds[c];
    }
    dp_pause_ui_set_stopped(ui, stopped->text, DP_REPORT_PROMISE, seconds, count);
    stopped->rewind_seconds = 0;
  } else if (voluntary_rewind && mod->state_fn) {
    int seconds[DP_REWIND_CHOICES];
    int count = 0;
    for (int c = 0; c < DP_REWIND_CHOICES; c++) {
      if (dp_rewind_can(voluntary_rewind, dp_rewind_choice_seconds[c])) seconds[count++] = dp_rewind_choice_seconds[c];
    }
    if (count > 0) dp_pause_ui_set_rewind_available(ui, seconds, count);
  }
  int close_result = 0;

  int animate = (!opts->headless && !opts_script_active(opts)) ? 1 : 0;
  dp_motion_pref pause_motion = (use_profile && profile)
    ? dp_motion_parse(profile->settings.motion, NULL) : DP_MOTION_FULL;
  if (animate) dp_pause_ui_begin_open(ui, pause_motion);

  size_t script_len = opts->ui_keys_script ? strlen(opts->ui_keys_script) : 0u;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  float wheel_rem = 0.0f;
  report_send_job *stop_send_job = NULL;
  int async_io = (!opts->headless && !opts_script_active(opts)) ? 1 : 0;
  int prev_mx = -32000, prev_my = -32000;
  int prev_w = 0, prev_h = 0, prev_pad = -1, prev_imode = -1;
  uint32_t settle_ms = 260u;
  int need_first_draw = 1;
  int result = 0;

  for (;;) {
    int state_changed = need_first_draw;
    need_first_draw = 0;
    flush_settings_save(0);

    if (stop_send_job) {
      dp_bg_mutex_lock(&stop_send_job->mu);
      int done = stop_send_job->done;
      dp_bg_mutex_unlock(&stop_send_job->mu);
      if (done) {
        dp_report_send_result sres;
        int went = report_send_job_finish(host, opts, stop_send_job, &sres);
        stop_send_job = NULL;
        dp_pause_ui_set_note(ui, sres.message, !went);
        dp_pause_ui_set_report_sent(ui, sres.status == DP_REPORT_SEND_OK || sres.status == DP_REPORT_SEND_IN_BROWSER);
        play_ui_sound(host, s_menu_sounds, opts, went ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
        state_changed = 1;
      }
    }

    if (ui_script_before_poll(host)) {
      result = 0;
      break;
    }
    dp_host_events ev;
    poll_panel(host, &ev, 0);
    if (host_events_active(&ev, &prev_mx, &prev_my)) state_changed = 1;
    theme_state_sync_from_host(theme, host, &ev);
    if (theme) dp_pause_ui_set_theme(ui, theme->pref, theme->mode);
    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      result = 1;
      break;
    }

    if (mcfg.native_ui) {
      int ww = 0, wh = 0;
      dp_host_menu_size(host, &ww, &wh);
      if (ww != prev_w || wh != prev_h) {
        prev_w = ww;
        prev_h = wh;
        state_changed = 1;
      }
      dp_pause_ui_set_viewport(ui, ww, wh);
      dp_host_window_size(host, &ww, &wh);
      dp_pause_ui_set_window(ui, ww, wh, dp_host_menu_scale(host), dp_host_screen_step(host));
      /* where the game goes on in the window as it is now, turned or not since the sheet opened */
      const int asked = mod->set_view_fn != NULL;
      dp_touch_rect place;
      const int told = dp_host_game_behind(host, opts->touch_mode, ui->base_game_w, ui->base_game_h,
                                           asked ? ui->game_w : 0, asked ? ui->game_h : 0, &place);
      dp_pause_ui_set_game_place(ui, told ? &place : NULL);
    }
    dp_ui_input_mode cur_imode = dp_host_input_mode(host);
    int cur_pad = dp_host_gamepad_connected(host);
    if ((int)cur_imode != prev_imode || cur_pad != prev_pad) {
      prev_imode = (int)cur_imode;
      prev_pad = cur_pad;
      state_changed = 1;
    }
    dp_pause_ui_set_input_mode(ui, cur_imode, cur_pad);

    {
      int wnotches = 0, wpx = 0;
      consume_wheel_y_px(&ev, &wheel_rem, &wnotches, &wpx);
      if (wnotches != 0) (void)dp_pause_ui_scroll_wheel(ui, wnotches);
      if (wpx != 0) (void)dp_pause_ui_scroll_pixels(ui, wpx);
    }
    if (ev.pad_scroll_y != 0) (void)dp_pause_ui_scroll_pixels(ui, scale_pad_scroll_px(ev.pad_scroll_y, dt_ms));
    /* a finger moves the slider it was put on, and the rows from anywhere else */
    int slid = DP_PAUSE_ACT_NONE;
    if (ev.finger.down) {
      if (dp_pause_ui_slide(ui, ev.finger.landed, ev.finger.from_x, ev.finger.from_y, ev.finger.x, &slid)) {
        dp_host_hold_finger(host);
      } else if (ev.finger.scroll_y != 0) {
        finger_moved(host, &ev, dp_pause_ui_scroll_pixels(ui, ev.finger.scroll_y));
      }
    } else {
      ui->sliding = 0;
      if (ev.finger.scroll_y != 0) {
        finger_moved(host, &ev, dp_pause_ui_scroll_pixels(ui, ev.finger.scroll_y));
      }
    }
    dp_pause_ui_set_mouse(ui, ev.mouse_x, ev.mouse_y, (ev.mouse_down && !ui->sliding) ? 1 : 0);

    uint32_t keys = ev.ui_keys;
    if (ev.captured_key == DP_KEY_Z) keys |= DP_UI_ACTIVATE;
    if (ev.escape_pressed || ev.text_backspace || ev.captured_key == DP_KEY_X) {
      keys |= DP_UI_BACK;
    }
    if (script_len > 0u && io_script_pos) {
      if (*io_script_pos < script_len) {
        keys |= parse_script_key(opts->ui_keys_script[(*io_script_pos)++]);
      } else {
        result = 0;
        break;
      }
    }

    int extra_idx = -1;
    int act = dp_pause_ui_step_input(ui, keys, ev.sheet_toggle, ev.mouse_x, ev.mouse_y, ev.mouse_clicked, &extra_idx);
    int ui_snd = dp_pause_ui_take_sound(ui);
    if (act == DP_PAUSE_ACT_NONE) act = slid;
    if (act != DP_PAUSE_ACT_NONE) state_changed = 1;
    if (act == DP_PAUSE_ACT_NONE && ui_snd >= 0) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd);
    }

    if (state_changed) settle_ms = 260u;
    int can_idle = (async_io && !dump_pause_file && !stop_send_job && settle_ms == 0u &&
                    !dp_pause_ui_is_animating(ui) && !ev.mouse_down && !ev.finger.down &&
                    !s_settings_save_dirty && act == DP_PAUSE_ACT_NONE) ? 1 : 0;
    if (can_idle) {
      (void)dp_host_wait_event_timeout(host, 250);
      last_frame_ns = dp_host_now_ns();
      dt_ms = 16u;
      continue;
    }

    uint32_t tick_dt = (opts->headless || opts_script_active(opts)) ? 16u : dt_ms;
    dp_pause_ui_tick(ui, tick_dt);

    dp_frame frame;
    dp_pause_ui_render(ui, &frame);
    if (!ui_present(host, &frame, tick_dt)) {
      result = -1;
      break;
    }
    if (dump_pause_file) write_frame_pixels(dump_pause_file, host, &frame);
    if (settle_ms > tick_dt) settle_ms -= tick_dt;
    else settle_ms = 0u;

    if (act == DP_PAUSE_ACT_RESUME || act == DP_PAUSE_ACT_REWIND) {
      close_result = (act == DP_PAUSE_ACT_REWIND) ? 2 : 0;
      int rsec = dp_pause_ui_rewind_seconds(ui);
      if (stopped) stopped->rewind_seconds = rsec;
      if (out_rewind_seconds) *out_rewind_seconds = rsec;
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_CLOSE);
      if (animate) {
        dp_pause_ui_begin_close(ui, pause_motion);
      } else {
        result = close_result;
        break;
      }
    }
    if (ui->close_anim && dp_pause_ui_close_done(ui)) {
      result = close_result;
      break;
    }
    if (act == DP_PAUSE_ACT_REWIND_PICK) {
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PAUSE_ACT_SEND_REPORT && stopped && !stop_send_job) {
      if (async_io) {
        stop_send_job = report_send_job_start(opts, rec, DP_REPORT_REASON_STOPPED, profile, auth, use_profile);
        if (stop_send_job) {
          dp_pause_ui_set_note(ui, "Sending your report...", 0);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
        } else {
          dp_pause_ui_set_note(ui, "Could not start sending report.", 1);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      } else {
        dp_frame going;
        dp_pause_ui_set_note(ui, "Sending your report", 0);
        dp_pause_ui_render(ui, &going);
        (void)ui_present(host, &going, 16u);
        dp_report_send_result sres;
        int went = send_report(host, opts, rec, DP_REPORT_REASON_STOPPED, profile, auth, use_profile, &sres);
        dp_pause_ui_set_note(ui, sres.message, !went);
        dp_pause_ui_set_report_sent(ui, sres.status == DP_REPORT_SEND_OK);
        play_ui_sound(host, s_menu_sounds, opts, went ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
        last_frame_ns = 0ULL;
        dt_ms = 16u;
      }
    }
    if (act == DP_PAUSE_ACT_QUIT) {
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_CLOSE);
      /* a game the menu opened goes back through its own night; one started by itself is covered by the page's
         colour first, as the kit's quit() does for a page opened by its address */
      if (animate && !hosted) {
        dp_pause_ui_begin_quit(ui, pause_motion);
      } else {
        result = 1;
        break;
      }
    }
    if (ui->cover_anim && dp_pause_ui_quit_done(ui)) {
      result = 1;
      break;
    }
    if (act == DP_PAUSE_ACT_TOGGLE_SOUND) {
      if (!opts->muted) {
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_OFF);
        opts->muted = 1;
        ui->sound_on = 0;
        dp_host_set_muted(host, 1);
      } else {
        opts->muted = 0;
        ui->sound_on = 1;
        dp_host_set_muted(host, 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_ON);
      }
      if (use_profile) {
        profile->settings.muted = opts->muted;
        schedule_settings_save(profile, 1);
      }
      dp_pause_ui_set_note(ui, opts->muted ? "Sound muted" : "Sound on", 0);
    } else if (act == DP_PAUSE_ACT_VOLUME) {
      int pct = dp_pause_ui_volume(ui);
      opts->volume = (float)pct / 100.0f;
      if (pct > 0 && opts->muted) {
        opts->muted = 0;
        ui->sound_on = 1;
        dp_host_set_muted(host, 0);
        if (use_profile) profile->settings.muted = 0;
      }
      dp_host_set_volume(host, opts->volume);
      if (use_profile) {
        if (is_game_scope && game_cfg) {
          game_cfg->volume = pct;
          (void)dp_profile_save_game_config(profile, game_cfg, err, sizeof err);
          ui->display.has_game_override = 1;
        } else {
          profile->settings.volume = opts->volume;
          schedule_settings_save(profile, 0);
        }
      }
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PAUSE_ACT_SCALE_PREV || act == DP_PAUSE_ACT_SCALE_NEXT) {
      opts->display_scale = (act == DP_PAUSE_ACT_SCALE_PREV)
        ? dp_display_scale_prev(opts->display_scale)
        : dp_display_scale_next(opts->display_scale);
      opts->integer_scale = (opts->display_scale != DP_DISPLAY_SCALE_FIT) ? 1 : 0;
      ui->display_scale = opts->display_scale;
      ui->integer_scale = opts->integer_scale;
      dp_host_set_display_scale(host, opts->display_scale);
      dp_pause_ui_invalidate_bg(ui);
      if (use_profile) {
        if (is_game_scope && game_cfg) {
          game_cfg->display_scale = opts->display_scale;
          (void)dp_profile_save_game_config(profile, game_cfg, err, sizeof err);
          ui->display.has_game_override = 1;
        } else {
          profile->settings.display_scale = opts->display_scale;
          profile->settings.integer_scale = opts->integer_scale;
          schedule_settings_save(profile, 1);
        }
      }
      sync_pause_display_opts(ui, host, opts, game_cfg, is_game_scope, cur_filter, cur_perf, cur_refresh_hz, cur_haptics, cur_speed);
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PAUSE_ACT_OPACITY) {
      opts->touch_opacity = ui->touch_opacity;
      dp_host_set_touch_opacity(host, opts->touch_opacity);
      if (use_profile) {
        if (is_game_scope && game_cfg) {
          game_cfg->touch_opacity = opts->touch_opacity;
          (void)dp_profile_save_game_config(profile, game_cfg, err, sizeof err);
          ui->display.has_game_override = 1;
        } else {
          profile->settings.touch_opacity = opts->touch_opacity;
          schedule_settings_save(profile, 0);
        }
      }
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PAUSE_ACT_SCREENSHOT) {
      char snote[256];
      int sok = take_game_screenshot(profile, use_profile, info->game_id,
                                     has_game_frame ? last_game_frame : NULL, hud_ctx, snote, sizeof snote);
      dp_pause_ui_set_note(ui, snote, !sok);
      play_ui_sound(host, s_menu_sounds, opts, sok ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
    } else if (act == DP_PAUSE_ACT_SPEED) {
      if (speed_locked) {
        cur_speed = 100;
        dp_pause_ui_set_speed(ui, 100);
        dp_pause_ui_set_note(ui, "Speed is locked to 1x in proof or scripted mode.", 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EDGE);
      } else {
        cur_speed = ui->game_speed;
        if (io_game_speed) *io_game_speed = cur_speed;
        char spnote[64];
        if ((cur_speed % 100) == 0) snprintf(spnote, sizeof spnote, "Game speed: %dx", cur_speed / 100);
        else snprintf(spnote, sizeof spnote, "Game speed: %.1fx", (double)cur_speed / 100.0);
        dp_pause_ui_set_note(ui, spnote, 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
      }
    } else if (act == DP_PAUSE_ACT_STATE_SAVE && extra_idx >= 0 && extra_idx < DP_PAUSE_STATE_SLOTS) {
      if (!use_profile || !profile || !mod->state_fn) {
        dp_pause_ui_set_note(ui, "Quick states are unavailable for this session.", 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
      } else {
        uint8_t *sbuf = NULL;
        size_t ssz = 0u;
        if (!pack_module_state(mod, &sbuf, &ssz)) {
          dp_pause_ui_set_note(ui, "Could not capture game state.", 1);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
        } else {
          const uint32_t *tpx = (has_game_frame && last_game_frame) ? last_game_frame->pixels : NULL;
          int tw = tpx ? last_game_frame->width : 0;
          int th = tpx ? last_game_frame->height : 0;
          int tstr = tpx ? last_game_frame->stride_pixels : 0;
          char serr[256];
          if (dp_profile_save_state(profile, info->game_id, extra_idx, sbuf, ssz,
                                    tpx, tw, th, tstr, wall_time_ms(), serr, sizeof serr)) {
            refresh_pause_states(ui, profile, use_profile, mod, info, state_thumbs);
            char snote[96];
            snprintf(snote, sizeof snote, "Saved quick state to Slot %d.", extra_idx + 1);
            dp_pause_ui_set_note(ui, snote, 0);
            if (hud_ctx) {
              char stitle[48];
              snprintf(stitle, sizeof stitle, "Saved Slot %d", extra_idx + 1);
              hud_push_toast(hud_ctx, DP_TOAST_SAVE_STATE, DP_TOAST_ACCENT_DEFAULT, 0, "Save state", stitle, NULL);
            }
            play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_pause_ui_set_note(ui, serr[0] ? serr : "Could not save state.", 1);
            play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
          }
          free(sbuf);
        }
      }
    } else if (act == DP_PAUSE_ACT_STATE_LOAD && extra_idx >= 0 && extra_idx < DP_PAUSE_STATE_SLOTS) {
      if (!use_profile || !profile || !mod->state_fn || !mod->state_restored_fn) {
        dp_pause_ui_set_note(ui, "Quick states are unavailable for this session.", 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
      } else {
        uint8_t *sbuf = NULL;
        size_t ssz = 0u;
        char serr[256];
        if (!dp_profile_load_state(profile, info->game_id, extra_idx, &sbuf, &ssz, serr, sizeof serr)) {
          dp_pause_ui_set_note(ui, serr[0] ? serr : "Could not read save state.", 1);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
        } else if (!unpack_module_state(mod, sbuf, ssz, serr, sizeof serr)) {
          free(sbuf);
          dp_pause_ui_set_note(ui, serr[0] ? serr : "Could not restore save state.", 1);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
        } else {
          free(sbuf);
          if (out_state_loaded) *out_state_loaded = 1;
          if (hud_ctx) {
            char stitle[48];
            snprintf(stitle, sizeof stitle, "Loaded Slot %d", extra_idx + 1);
            hud_push_toast(hud_ctx, DP_TOAST_SAVE_STATE, DP_TOAST_ACCENT_DEFAULT, 0, "Save state", stitle, NULL);
          }
          close_result = 0;
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_OPEN);
          if (animate) dp_pause_ui_begin_close(ui, pause_motion);
          else {
            result = 0;
            break;
          }
        }
      }
    } else if (act == DP_PAUSE_ACT_STATE_DELETE && extra_idx >= 0 && extra_idx < DP_PAUSE_STATE_SLOTS) {
      if (use_profile && profile) {
        char derr[256];
        if (dp_profile_delete_state(profile, info->game_id, extra_idx, derr, sizeof derr)) {
          refresh_pause_states(ui, profile, use_profile, mod, info, state_thumbs);
          char dnote[64];
          snprintf(dnote, sizeof dnote, "Deleted Slot %d.", extra_idx + 1);
          dp_pause_ui_set_note(ui, dnote, 0);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_OFF);
        } else {
          dp_pause_ui_set_note(ui, derr[0] ? derr : "Could not delete state.", 1);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      }
    } else if (act == DP_PAUSE_ACT_DISPLAY_SCOPE) {
      is_game_scope = ui->display.is_game_scope ? 1 : 0;
      sync_pause_display_opts(ui, host, opts, game_cfg, is_game_scope, cur_filter, cur_perf, cur_refresh_hz, cur_haptics, cur_speed);
      dp_pause_ui_set_note(ui, is_game_scope ? "Editing display overrides for this game only." : "Editing global display settings.", 0);
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PAUSE_ACT_DISPLAY_RESET) {
      if (use_profile && profile && game_cfg) {
        (void)dp_profile_delete_game_config(profile, info->game_id, err, sizeof err);
        dp_game_config_free(game_cfg);
        dp_game_config_init(game_cfg, info->game_id);
        is_game_scope = 0;
        opts->display_scale = profile->settings.display_scale ? profile->settings.display_scale : DP_DISPLAY_SCALE_1X;
        opts->integer_scale = profile->settings.integer_scale;
        opts->volume = profile->settings.volume;
        opts->touch_opacity = dp_touch_clamp_opacity(profile->settings.touch_opacity);
        opts->touch_mode = (dp_touch_mode)profile->settings.touch_mode;
        cur_filter = profile->settings.display_filter;
        cur_refresh_hz = dp_profile_normalize_refresh_hz(profile->settings.refresh_hz);
        if (io_display_filter) *io_display_filter = cur_filter;
        if (io_refresh_hz) *io_refresh_hz = cur_refresh_hz;
        ui->display_scale = opts->display_scale;
        ui->integer_scale = opts->integer_scale;
        ui->touch_opacity = opts->touch_opacity;
        dp_pause_ui_set_volume(ui, (int)(opts->volume * 100.0f + 0.5f));
        dp_host_set_display_scale(host, opts->display_scale);
        dp_host_set_display_filter(host, (dp_display_filter)cur_filter);
        dp_host_set_refresh_hz(host, cur_refresh_hz);
        dp_host_set_volume(host, opts->volume);
        dp_host_set_touch_opacity(host, opts->touch_opacity);
        dp_pause_ui_invalidate_bg(ui);
        sync_pause_display_opts(ui, host, opts, game_cfg, is_game_scope, cur_filter, cur_perf, cur_refresh_hz, cur_haptics, cur_speed);
        dp_pause_ui_set_note(ui, "Reset per-game display overrides to global.", 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_OFF);
      }
    } else if (act == DP_PAUSE_ACT_ASPECT) {
      opts->display_scale = display_scale_from_aspect_mode(ui->display.aspect_mode, opts->display_scale);
      opts->integer_scale = (opts->display_scale != DP_DISPLAY_SCALE_FIT) ? 1 : 0;
      ui->display_scale = opts->display_scale;
      ui->integer_scale = opts->integer_scale;
      dp_host_set_display_scale(host, opts->display_scale);
      dp_pause_ui_invalidate_bg(ui);
      if (use_profile) {
        if (is_game_scope && game_cfg) {
          game_cfg->display_scale = opts->display_scale;
          (void)dp_profile_save_game_config(profile, game_cfg, err, sizeof err);
          ui->display.has_game_override = 1;
        } else {
          profile->settings.display_scale = opts->display_scale;
          profile->settings.integer_scale = opts->integer_scale;
          schedule_settings_save(profile, 1);
        }
      }
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PAUSE_ACT_FILTER) {
      cur_filter = ui->display.display_filter;
      if (cur_filter < 0 || cur_filter > 2) cur_filter = 0;
      if (io_display_filter) *io_display_filter = cur_filter;
      dp_host_set_display_filter(host, (dp_display_filter)cur_filter);
      if (use_profile) {
        if (is_game_scope && game_cfg) {
          game_cfg->display_filter = cur_filter;
          (void)dp_profile_save_game_config(profile, game_cfg, err, sizeof err);
          ui->display.has_game_override = 1;
        } else {
          profile->settings.display_filter = cur_filter;
          schedule_settings_save(profile, 1);
        }
      }
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PAUSE_ACT_FULLSCREEN) {
      dp_host_set_fullscreen(host, ui->display.fullscreen);
      play_ui_sound(host, s_menu_sounds, opts, ui->display.fullscreen ? DP_UI_SND_ON : DP_UI_SND_OFF);
    } else if (act == DP_PAUSE_ACT_PERF_HUD) {
      cur_perf = ui->display.perf_hud;
      if (cur_perf < 0 || cur_perf > 2) cur_perf = 0;
      if (io_perf_hud) *io_perf_hud = cur_perf;
      if (use_profile) {
        profile->settings.perf_hud = cur_perf;
        schedule_settings_save(profile, 1);
      }
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PAUSE_ACT_REFRESH_HZ) {
      cur_refresh_hz = dp_profile_refresh_hz_from_index(ui->display.refresh_hz);
      if (io_refresh_hz) *io_refresh_hz = cur_refresh_hz;
      dp_host_set_refresh_hz(host, cur_refresh_hz);
      if (use_profile) {
        if (is_game_scope && game_cfg) {
          game_cfg->refresh_hz = cur_refresh_hz;
          (void)dp_profile_save_game_config(profile, game_cfg, err, sizeof err);
          ui->display.has_game_override = 1;
        } else {
          profile->settings.refresh_hz = cur_refresh_hz;
          schedule_settings_save(profile, 1);
        }
      }
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PAUSE_ACT_TOUCH_MODE) {
      int tm = ui->display.touch_mode;
      if (tm < 0 || tm > 2) tm = 0;
      opts->touch_mode = (dp_touch_mode)tm;
      if (use_profile) {
        if (is_game_scope && game_cfg) {
          game_cfg->touch_mode = tm;
          (void)dp_profile_save_game_config(profile, game_cfg, err, sizeof err);
          ui->display.has_game_override = 1;
        } else {
          profile->settings.touch_mode = tm;
          schedule_settings_save(profile, 1);
        }
      }
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PAUSE_ACT_TOUCH_HAPTICS) {
      cur_haptics = ui->display.touch_haptics;
      if (cur_haptics < 0 || cur_haptics > 2) cur_haptics = 1;
      if (io_touch_haptics) *io_touch_haptics = cur_haptics;
      if (use_profile) {
        profile->settings.touch_haptics = cur_haptics;
        schedule_settings_save(profile, 1);
      }
      if (cur_haptics > 0 && !opts->headless) (void)dp_host_touch_haptic(host, cur_haptics);
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PAUSE_ACT_EDIT_TOUCH_LAYOUT) {
      flush_settings_save(1);
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_OPEN);
      int saved_tl = 0, sub_closed = 0;
      int tres = run_touch_layout_editor(
        host, info->console_id, has_game_frame ? last_game_frame : NULL,
        ui->base_game_w, ui->base_game_h, profile, use_profile, theme, opts,
        touch_custom, &saved_tl, &sub_closed
      );
      if (sub_closed) {
        if (out_window_closed) *out_window_closed = 1;
        result = 1;
        break;
      }
      if (tres < 0) {
        result = -1;
        break;
      }
      if (saved_tl) dp_pause_ui_set_note(ui, "Saved touch layout.", 0);
      menu_host_config_for(host, opts, theme, title, &mcfg);
      if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
        result = -1;
        break;
      }
      last_frame_ns = 0ULL;
      dt_ms = 16u;
      need_first_draw = 1;
      continue;
    } else if (act == DP_PAUSE_ACT_TOGGLE_EXTRA && extra_idx >= 0 && (uint32_t)extra_idx < ui->extra_count) {
      dp_pause_extra_item *ex = &ui->extras[extra_idx];
      if (!ui->extras_implemented) {
        dp_pause_ui_set_note(ui, "Not yet implemented in the C port.", 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EDGE);
      } else if (!ex->available) {
        dp_pause_ui_set_note(ui, "Needs the optional copy to turn on.", 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EDGE);
      } else {
        int next = !ex->enabled;
        if (!dp_copies_set_extra(copies, ex->id, next, err, sizeof err)) {
          dp_pause_ui_set_note(ui, err[0] ? err : "Could not change extra.", 1);
        } else {
          if (mod->api->extra_set) (void)mod->api->extra_set(ex->id, next);
          ex->enabled = next;
          if (use_profile) {
            if (is_game_scope && game_cfg) {
              (void)dp_game_config_set_extra(game_cfg, ex->id, next);
              (void)dp_profile_save_game_config(profile, game_cfg, err, sizeof err);
              ui->display.has_game_override = 1;
            }
            dp_profile_capture_extras(profile, copies);
            schedule_settings_save(profile, 1);
          }
          if (sync_game) dp_catalog_sync_game_from_copies(sync_game, copies, use_profile ? profile : NULL);
          play_ui_sound(host, s_menu_sounds, opts, next ? DP_UI_SND_ON : DP_UI_SND_OFF);
        }
      }
    } else if (act == DP_PAUSE_ACT_CONTROLS || act == DP_PAUSE_ACT_ACHIEVEMENTS ||
               act == DP_PAUSE_ACT_VIEWER || act == DP_PAUSE_ACT_REPORT ||
               act == DP_PAUSE_ACT_LAUNCHER_SETTINGS) {
      flush_settings_save(1);
      int sub_closed = 0;
      int sres = 0;
      int keyed_open = (keys != 0u && !ev.mouse_clicked) ? 1 : 0;
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_OPEN);
      if (act == DP_PAUSE_ACT_CONTROLS) {
        sres = run_controls_screen(
          host, controls, theme, info->console_id, info->console_name, info->buttons, info->button_count,
          info->game_id, info->title,
          use_profile ? profile->controls_path : NULL, opts,
          io_script_pos, NULL, 0, NULL, NULL, &frame, 0, keyed_open, 0, &sub_closed
        );
        dp_controls_resolve_ex(controls, info->console_id, info->console_name, info->buttons, info->button_count,
                               info->game_id, 0, resolved_cc);
        if (p2_controls) {
          dp_controls_resolve_ex(controls, info->console_id, info->console_name, info->buttons, info->button_count,
                                 info->game_id, 1, p2_controls);
        }
      } else if (act == DP_PAUSE_ACT_ACHIEVEMENTS) {
        dp_catalog_game *cur_ach = (dp_catalog_game *)calloc(1u, sizeof *cur_ach);
        if (cur_ach) {
          int cur_earned = 0;
          build_module_achievement_view(info, achievements, cur_ach, &cur_earned);
          sres = run_achievements_screen(host, cur_ach, achievements, theme, opts, io_script_pos, NULL, &frame, NULL, keyed_open, &sub_closed);
          free(cur_ach->achievements);
          free(cur_ach->module_achievements);
          free(cur_ach);
        } else {
          sres = -1;
        }
      } else if (act == DP_PAUSE_ACT_VIEWER) {
        sres = run_viewer_screen(host, info, copies, mod->assets_fn, theme, opts, io_script_pos, NULL, &frame, 0, keyed_open, &sub_closed);
      } else if (act == DP_PAUSE_ACT_REPORT) {
        FILE *rdump = opts->dump_report_path ? fopen(opts->dump_report_path, "wb") : NULL;
        sres = run_report_screen(host, rec, profile, auth, use_profile, theme, opts, 1, io_script_pos, rdump, &frame, keyed_open, &sub_closed);
        if (rdump) fclose(rdump);
      } else {
        sres = run_settings_screen(
          host, opts, profile, auth, use_profile, controls, achievements, NULL, NULL,
          theme, io_script_pos, NULL, 0, NULL, NULL, NULL, &frame, NULL, NULL, NULL, keyed_open, &sub_closed
        );
        ui->sound_on = !opts->muted;
        dp_pause_ui_set_volume(ui, (int)(opts->volume * 100.0f + 0.5f));
        ui->display_scale = opts->display_scale;
        ui->integer_scale = opts->integer_scale;
        ui->touch_opacity = opts->touch_opacity;
        if (use_profile && profile) {
          if (!is_game_scope) cur_filter = profile->settings.display_filter;
          if (!is_game_scope) cur_refresh_hz = dp_profile_normalize_refresh_hz(profile->settings.refresh_hz);
          cur_perf = profile->settings.perf_hud;
          cur_haptics = profile->settings.touch_haptics;
          if (io_display_filter) *io_display_filter = cur_filter;
          if (io_perf_hud) *io_perf_hud = cur_perf;
          if (io_refresh_hz) *io_refresh_hz = cur_refresh_hz;
          if (io_touch_haptics) *io_touch_haptics = cur_haptics;
          dp_host_set_refresh_hz(host, cur_refresh_hz);
        }
        sync_pause_display_opts(ui, host, opts, game_cfg, is_game_scope, cur_filter, cur_perf, cur_refresh_hz, cur_haptics, cur_speed);
        dp_pause_ui_invalidate_bg(ui);
      }
      if (sub_closed) {
        if (out_window_closed) *out_window_closed = 1;
        result = 1;
        break;
      }
      if (sres < 0) {
        result = -1;
        break;
      }
      menu_host_config_for(host, opts, theme, title, &mcfg);
      if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
        result = -1;
        break;
      }
      last_frame_ns = 0ULL;
      dt_ms = 16u;
      need_first_draw = 1;
      continue;
    }

    if (!opts_script_active(opts)) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  flush_settings_save(1);
  report_send_job_cancel(stop_send_job);
  free_pause_state_thumbs(state_thumbs);
  /* a script that ends, or a run cut short, leaves a game that stopped: it can't be gone back to as it is */
  if (stopped && result == 0) result = 1;
  dp_pause_ui_free(ui);
  free(ui);
  return result;
}

/* Whether a game that stops by itself is said to the player in the game, with the sheet's stopped view: when someone
   is there to read it, or a test asks for its pictures. A run with nobody there ends as it always has. */
static int stop_is_shown(const launcher_opts *opts) {
  if (opts->dump_stopped_path) return 1;
  return (!opts->headless && !opts_script_active(opts) && opts->max_frames < 0 && !opts->buttons_path) ? 1 : 0;
}

/*
 * A game stopped by itself, at a frame's step, picture or sound: says so over its last frame and does what the player
 * picks. Returns 0 when the game went back to an earlier moment and plays on, 1 when the player left it, and -1 when
 * nothing was shown and the run ends with the game's error, as it does with nobody there.
 */
/* How many samples of sound the frame numbered `frame` of a game has, so that the frames add up to its rate. */
static int sound_count(uint64_t frame, double samples_per_frame) {
  return (int)(floor_of((double)(frame + 1u) * samples_per_frame) - floor_of((double)frame * samples_per_frame));
}

typedef struct game_rumble {
  uint8_t small;
  uint8_t large;
  uint64_t sent_ms;
  int sent;
} game_rumble;

/* Stops the controller's motors at once and forgets what the game last asked for, so the next frame asks again. */
static void game_rumble_stop(dp_host *host, game_rumble *rumble) {
  dp_host_rumble_stop(host);
  memset(rumble, 0, sizeof *rumble);
}

/* Asks the game what its motors do now and sends whatever the controller needs to follow it. */
static void game_rumble_step(dp_host *host, const dp_loaded_module *mod, game_rumble *rumble) {
  if (!host || !mod || !mod->rumble_fn || !rumble) return;
  uint8_t small = 0u, large = 0u;
  if (!mod->rumble_fn(&small, &large)) {
    small = 0u;
    large = 0u;
  }
  uint64_t now_ms = dp_host_now_ns() / 1000000ULL;
  uint64_t since_ms = (rumble->sent && now_ms >= rumble->sent_ms) ? (now_ms - rumble->sent_ms) : 0ULL;
  uint16_t low = 0u, high = 0u;
  uint32_t duration_ms = 0u;
  if (dp_rumble_decide(rumble->small, rumble->large, small, large, since_ms, &low, &high, &duration_ms)) {
    (void)dp_host_rumble(host, low, high, duration_ms);
    rumble->sent_ms = now_ms;
    rumble->sent = 1;
  }
  rumble->small = small;
  rumble->large = large;
}

/* Rewinds to `seconds` back and silently replays recorded inputs to the exact target frame, pumping host events
   periodically so long replays never freeze the OS window. Returns 1 on success, 0 on game stop/error, -1 on window close. */
static int replay_rewind_to_seconds(
  dp_host *host,
  const dp_loaded_module *mod,
  dp_report_session *rec,
  dp_rewind *rewind,
  double samples_per_frame,
  int seconds,
  int pump_events
) {
  if (!mod || !mod->state_fn || !mod->state_restored_fn || !rewind || seconds <= 0) return 0;
  if (host) dp_host_rumble_stop(host);
  const dp_module_api *api = mod->api;
  dp_state_part parts[DP_REWIND_MOST_PARTS];
  int part_count = mod->state_fn(parts, DP_REWIND_MOST_PARTS);
  uint32_t replay = 0u;
  if (part_count <= 0 || !dp_rewind_back(rewind, seconds, parts, part_count, &replay)) return 0;
  mod->state_restored_fn();
  if (!mod->state_fn) return 0; /* it crashed taking the state in */
  api->clear_error();
  if (rec) dp_report_session_truncate(rec, rewind->frames);

  int unheard_room = (int)floor_of(samples_per_frame) + 2;
  if (unheard_room < 16) unheard_room = 16;
  float *unheard = (float *)calloc((size_t)unheard_room * 2u, sizeof(float));
  if (!unheard) return 0;

  int status = 1;
  for (uint32_t i = 0u; i < replay; i++) {
    if (pump_events && host && (i & 15u) == 0u) {
      dp_host_events rev;
      dp_host_poll(host, &rev);
      if (rev.quit || s_term_requested) {
        status = -1;
        break;
      }
    }
    dp_input again = *dp_rewind_replay_input(rewind);
    int count = sound_count(rewind->frames, samples_per_frame);
    if (!api->step(&again) || api->stopped()) {
      status = 0;
      break;
    }
    if (count > unheard_room) count = unheard_room;
    if (!api->sound_render(unheard, unheard + unheard_room, count) || api->stopped()) {
      status = 0;
      break;
    }
    dp_rewind_played(rewind, &again);
    if (rec) (void)dp_report_session_record_frame(rec, again.buttons);
  }
  free(unheard);
  return status;
}

static int offer_after_stop(
  dp_host *host,
  const dp_loaded_module *mod,
  dp_copies_state *copies,
  const dp_frame *last_game_frame,
  int has_game_frame,
  dp_report_session *rec,
  dp_rewind *rewind,
  int touch_visible,
  double samples_per_frame,
  const dp_input *stopped_input,
  const char *why,
  launcher_opts *opts,
  dp_profile *profile,
  dp_profile_auth *auth,
  int use_profile,
  dp_controls_store *controls,
  dp_console_controls *resolved_cc,
  dp_console_controls *p2_controls,
  dp_achievements_store *achievements,
  launcher_theme_state *theme,
  dp_catalog_game *sync_game,
  size_t *io_script_pos,
  FILE *dump,
  int hosted,
  int *out_window_closed
) {
  if (!stop_is_shown(opts)) return -1;
  const dp_module_api *api = mod->api;
  fprintf(stderr, "%s\n", (why && why[0]) ? why : "The game stopped unexpectedly.");
  /* the frame that stopped it is part of what a report plays again */
  if (stopped_input) (void)dp_report_session_record_frame(rec, stopped_input->buttons);
  int result = -1;

  for (;;) {
    stopped_sheet sheet;
    memset(&sheet, 0, sizeof sheet);
    sheet.rewind = (rewind && mod->state_fn) ? rewind : NULL;
    sheet.text = dp_pause_stopped_line(why, sheet.rewind && dp_rewind_can(rewind, dp_rewind_choice_seconds[0]));
    int closed = 0;
    int res = run_pause_sheet(
      host, mod, copies, last_game_frame, has_game_frame, rec, NULL, touch_visible, opts, profile, auth, use_profile,
      controls, resolved_cc, p2_controls, achievements, theme, sync_game, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 1, NULL,
      io_script_pos, dump, hosted, &sheet, NULL, NULL, &closed
    );
    if (closed && out_window_closed) *out_window_closed = 1;
    if (res < 0) break;
    if (res != 2) {
      api->clear_error();
      result = 1;
      break;
    }

    int rstat = replay_rewind_to_seconds(host, mod, rec, rewind, samples_per_frame, sheet.rewind_seconds, !opts->headless);
    if (rstat < 0) {
      if (out_window_closed) *out_window_closed = 1;
      result = 1;
      break;
    }
    if (rstat == 0) {
      if (!mod->state_fn || !dp_rewind_can(rewind, dp_rewind_choice_seconds[0])) rewind = NULL;
      continue;
    }
    result = 0;
    break;
  }
  return result;
}

static int run_game_module(
  const char *module_path,
  launcher_opts *opts,
  dp_profile *profile,
  dp_profile_auth *auth,
  int use_profile,
  const char *store_path,
  dp_controls_store *controls,
  dp_achievements_store *achievements,
  launcher_theme_state *theme,
  dp_catalog_game *sync_game,
  dp_host **host_inout,
  FILE *game_dump_file,
  FILE *game_sound_file,
  int print_summary,
  int catalog_mode,
  dp_report_session **out_last_session,
  int *out_window_closed,
  char *out_err,
  size_t out_err_size,
  size_t *io_script_pos
) {
  if (out_err && out_err_size > 0u) out_err[0] = '\0';
  if (out_window_closed) *out_window_closed = 0;

  dp_loaded_module mod;
  char err[512];
  if (!dp_loader_open(module_path, &mod, err, sizeof err)) {
    record_game_error(out_err, out_err_size, err);
    return 1;
  }
  /* a game that crashes takes only its own process with it; where it can't have one, it runs in this one */
  const int only_shown = !opts->show_setup && (opts->viewer_info || opts->show_controls || opts->show_achievements || opts->show_viewer);
  if (!opts->same_process && !only_shown) {
    int apart = dp_apart_start(&mod, module_path, err, sizeof err);
    if (apart < 0) {
      fprintf(stderr, "%s\n", err);
      dp_loader_close(&mod);
      record_game_error(out_err, out_err_size, err);
      return 1;
    }
    if (!apart) fprintf(stderr, "The game runs inside the launcher: %s\n", err);
  }
  const dp_module_api *api = mod.api;
  const dp_module_info *info = api->info();

  dp_copies_state *copies = (dp_copies_state *)calloc(1u, sizeof *copies);
  if (!copies) {
    record_game_error(out_err, out_err_size, "Out of memory.");
    dp_loader_close(&mod);
    return 1;
  }

  int exit_code = 1;
  int owns_host = 0;
  dp_host *host = NULL;
  dp_hud_toast_queue *hud_toasts = (dp_hud_toast_queue *)calloc(1u, sizeof *hud_toasts);
  uint32_t *perf_pixels = (uint32_t *)malloc((size_t)DP_PERF_HUD_MAX_W * (size_t)DP_PERF_HUD_MAX_H * sizeof(uint32_t));
  dp_game_config *game_cfg = (dp_game_config *)calloc(1u, sizeof *game_cfg);
  dp_touch_custom_layout touch_custom;
  dp_touch_custom_layout_reset(&touch_custom);
  unlock_hook_ctx unlock_ctx;
  memset(&unlock_ctx, 0, sizeof unlock_ctx);
  dp_gpu_frame_buf gpu_frame_buf;
  dp_gpu_frame_buf_init(&gpu_frame_buf);
  uint32_t *fx_pixels = NULL;
  size_t fx_cap = 0;
  int used_3d = 0;
  dp_report_session *rec = (dp_report_session *)calloc(1u, sizeof *rec);
  if (!rec || !hud_toasts || !game_cfg) {
    record_game_error(out_err, out_err_size, "Out of memory.");
    free(rec);
    free(game_cfg);
    free(perf_pixels);
    free(hud_toasts);
    free(copies);
    dp_loader_close(&mod);
    return 1;
  }
  dp_hud_toast_queue_init(hud_toasts);
  dp_game_config_init(game_cfg, info->game_id);

  dp_copies_init(copies, info, store_path);
  copies->remember = opts->remember_opt;

  if (opts->forget_copies && store_path) {
    if (!dp_copies_forget_all(copies, err, sizeof err)) {
      record_game_error(out_err, out_err_size, err);
      goto cleanup;
    }
  }
  if (!dp_copies_load_remembered(copies, err, sizeof err)) {
    record_game_error(out_err, out_err_size, err);
    goto cleanup;
  }
  if (sync_game) apply_catalog_session_copies(copies, sync_game);

  {
    const char *main_slot = info->copy_count && info->copies[0].id ? info->copies[0].id : "main";
    for (int i = 0; i < opts->optional_count; i++) {
      char note[256];
      int idx = dp_copies_find_slot(copies, opts->optionals[i].key);
      if (idx < 0) {
        snprintf(err, sizeof err, "Unknown copy slot: %s", opts->optionals[i].key);
        record_game_error(out_err, out_err_size, err);
        goto cleanup;
      }
      const char *opt_path = opts->optionals[i].val;
      int added = dp_copies_add_files(copies, &opt_path, 1, opts->optionals[i].key,
                                      copies->remember && store_path != NULL, note, sizeof note);
      if (added == 0 && !opts->show_setup) {
        record_game_error(out_err, out_err_size, note[0] ? note : "failed to attach optional copy");
        goto cleanup;
      }
    }

    if (opts->pos_copy_count > 0) {
      char note[256];
      const char *pref = opts->pos_copy_count == 1 ? main_slot : NULL;
      int added = dp_copies_add_files(copies, opts->pos_copies, opts->pos_copy_count, pref,
                                      copies->remember && store_path != NULL, note, sizeof note);
      if (added == 0 && !opts->show_setup) {
        record_game_error(out_err, out_err_size, note[0] ? note : "failed to verify copy");
        goto cleanup;
      }
    }
  }

  int active_filter = (use_profile && profile) ? profile->settings.display_filter : 0;
  int active_refresh_hz = (use_profile && profile) ? dp_profile_normalize_refresh_hz(profile->settings.refresh_hz) : 60;
  if (use_profile && profile) {
    (void)dp_profile_load_game_config(profile, info->game_id, game_cfg, err, sizeof err);
    if (!opts->display_scale_set && !opts->int_scale_set && game_cfg->display_scale != DP_GAME_CFG_INHERIT) {
      opts->display_scale = game_cfg->display_scale;
      opts->integer_scale = (opts->display_scale != DP_DISPLAY_SCALE_FIT) ? 1 : 0;
    }
    if (game_cfg->display_filter != DP_GAME_CFG_INHERIT) active_filter = game_cfg->display_filter;
    if (game_cfg->refresh_hz != DP_GAME_CFG_INHERIT) active_refresh_hz = dp_profile_normalize_refresh_hz(game_cfg->refresh_hz);
    if (!opts->volume_set && game_cfg->volume != DP_GAME_CFG_INHERIT) {
      opts->volume = (float)game_cfg->volume / 100.0f;
    }
    if (!opts->touch_opacity_set && game_cfg->touch_opacity != DP_GAME_CFG_INHERIT) {
      opts->touch_opacity = dp_touch_clamp_opacity(game_cfg->touch_opacity);
    }
    if (!opts->touch_mode_set && game_cfg->touch_mode != DP_GAME_CFG_INHERIT) {
      opts->touch_mode = (dp_touch_mode)game_cfg->touch_mode;
    }
    dp_profile_apply_extras(profile, copies);
    if (info->extras) {
      for (uint32_t ei = 0u; ei < copies->extra_count && ei < info->extra_count; ei++) {
        int ex_val = 0;
        if (dp_copies_extra_available(copies, ei) &&
            dp_profile_resolve_game_extra(profile, game_cfg, info->game_id, info->extras[ei].id, &ex_val)) {
          (void)dp_copies_set_extra(copies, info->extras[ei].id, ex_val, err, sizeof err);
        }
      }
    }
    if (info->console_id && info->console_id[0]) {
      dp_touch_layout_prefs tl_prefs;
      if (dp_profile_load_touch_layout(profile, info->console_id, &tl_prefs, err, sizeof err)) {
        touch_prefs_to_custom(&tl_prefs, &touch_custom);
      }
    }
  }

  if (sync_game) {
    for (uint32_t i = 0u; i < sync_game->extra_count && i < copies->extra_count; i++) {
      if (dp_copies_extra_available(copies, i)) {
        (void)dp_copies_set_extra(copies, sync_game->extras[i].id, sync_game->extras[i].enabled, err, sizeof err);
      }
    }
  }

  for (int i = 0; i < opts->extra_count; i++) {
    int enabled = atoi(opts->extras[i].val) != 0;
    if (!dp_copies_set_extra(copies, opts->extras[i].key, enabled, err, sizeof err)) {
      record_game_error(out_err, out_err_size, err);
      goto cleanup;
    }
  }

  int need_setup = opts->show_setup ||
    (!dp_copies_ready(copies) && !opts->headless && !opts->show_controls &&
     !opts->show_achievements && !opts->show_viewer && !opts->viewer_info);
  if (!opts->show_controls && !opts->show_achievements && !opts->show_viewer &&
      !opts->viewer_info && !need_setup && !dp_copies_ready(copies)) {
    for (uint32_t i = 0; i < copies->slot_count; i++) {
      if (copies->slots[i].required && !copies->slots[i].ready) {
        if (copies->slots[i].status[0]) snprintf(err, sizeof err, "%s", copies->slots[i].status);
        else snprintf(err, sizeof err, "Missing required copy: %s", copies->slots[i].label);
        record_game_error(out_err, out_err_size, err);
      }
    }
    char disabled[256];
    dp_copies_disabled_extras_summary(copies, NULL, disabled, sizeof disabled);
    if (disabled[0]) fprintf(stderr, "Extras off without optional copy: %s\n", disabled);
    goto cleanup;
  }

  if (opts->viewer_info) {
    const dp_copy_slot_state *vslot = pick_viewer_slot(copies);
    int ready = vslot && vslot->ready;
    int vok = print_viewer_info(info, copies, mod.assets_fn);
    exit_code = (!ready || vok) ? 0 : 1;
    goto cleanup;
  }

  int is_gba = info->console_id && strcmp(info->console_id, "gba") == 0;
  double effective_sound_rate = info->sound_rate;
  if (is_gba) {
    if (opts->dump_sound_path) {
      api->sound_set_rate(65536, 1);
      effective_sound_rate = 65536.0;
    } else {
      api->sound_set_rate(48000, 0);
      effective_sound_rate = 48000.0;
    }
  }

  dp_console_controls resolved_cc;
  dp_console_controls p2_controls;
  dp_controls_resolve_ex(controls, info->console_id, info->console_name, info->buttons, info->button_count,
                         info->game_id, 0, &resolved_cc);
  dp_controls_resolve_ex(controls, info->console_id, info->console_name, info->buttons, info->button_count,
                         info->game_id, 1, &p2_controls);

  dp_host_config hcfg;
  fill_game_host_config(info, opts, theme, &resolved_cc, effective_sound_rate,
                        need_setup || opts->show_controls || opts->show_achievements || opts->show_viewer, &hcfg);

  if (!*host_inout) {
    *host_inout = open_window(&hcfg, opts, err, sizeof err);
    if (!*host_inout) {
      record_game_error(out_err, out_err_size, err);
      goto cleanup;
    }
    dp_host_set_volume(*host_inout, opts->volume);
    dp_host_set_muted(*host_inout, opts->muted);
    if (opts->input_mode_set) dp_host_set_input_mode(*host_inout, opts->input_mode);
    owns_host = 1;
  } else {
    if (!dp_host_reconfigure(*host_inout, &hcfg, err, sizeof err)) {
      record_game_error(out_err, out_err_size, err);
      goto cleanup;
    }
  }
  host = *host_inout;
  if (need_setup || opts->show_controls || opts->show_achievements || opts->show_viewer) {
    theme_state_sync_from_host(theme, host, NULL);
  }

  size_t script_pos = 0u;
  capture_step cap_steps[MAX_CAPTURES];
  int cap_count = parse_capture_list(opts->capture_keys_script, cap_steps, MAX_CAPTURES);
  int cap_pos = 0;

  if (opts->show_controls) {
    FILE *ctrl_dump = opts->dump_controls_path ? fopen(opts->dump_controls_path, "wb") : NULL;
    int ctrl_closed = 0;
    int cres = run_controls_screen(
      host, controls, theme, info->console_id, info->console_name, info->buttons, info->button_count,
      info->game_id, info->title,
      use_profile ? profile->controls_path : NULL, opts,
      &script_pos, cap_steps, cap_count, &cap_pos, ctrl_dump, NULL, 0, 0, 0, &ctrl_closed
    );
    if (ctrl_dump) fclose(ctrl_dump);
    if (ctrl_closed && out_window_closed) *out_window_closed = 1;
    if (cres < 0) {
      exit_code = 1;
      goto cleanup;
    }
    dp_controls_resolve_ex(controls, info->console_id, info->console_name, info->buttons, info->button_count,
                           info->game_id, 0, &resolved_cc);
    dp_controls_resolve_ex(controls, info->console_id, info->console_name, info->buttons, info->button_count,
                           info->game_id, 1, &p2_controls);
    if (!opts->show_setup) {
      exit_code = 0;
      goto cleanup;
    }
    fill_game_host_config(info, opts, theme, &resolved_cc, effective_sound_rate, 1, &hcfg);
    if (!dp_host_reconfigure(host, &hcfg, err, sizeof err)) {
      record_game_error(out_err, out_err_size, err);
      goto cleanup;
    }
  }

  if (opts->show_achievements) {
    dp_catalog_game *view = (dp_catalog_game *)calloc(1u, sizeof *view);
    if (!view) {
      exit_code = 1;
      goto cleanup;
    }
    build_module_achievement_view(info, achievements, view, NULL);
    FILE *ach_dump = opts->dump_achievements_path ? fopen(opts->dump_achievements_path, "wb") : NULL;
    int ach_closed = 0;
    int ares = run_achievements_screen(host, view, achievements, theme, opts, &script_pos, ach_dump, NULL, NULL, 0, &ach_closed);
    if (ach_dump) fclose(ach_dump);
    free(view->achievements);
    free(view->module_achievements);
    free(view);
    if (ach_closed && out_window_closed) *out_window_closed = 1;
    exit_code = ares < 0 ? 1 : 0;
    goto cleanup;
  }

  if (opts->show_viewer) {
    FILE *viewer_dump = opts->dump_viewer_path ? fopen(opts->dump_viewer_path, "wb") : NULL;
    int vclosed = 0;
    int vres = run_viewer_screen(host, info, copies, mod.assets_fn, theme, opts, &script_pos, viewer_dump, NULL, 0, 0, &vclosed);
    if (viewer_dump) fclose(viewer_dump);
    if (vclosed && out_window_closed) *out_window_closed = 1;
    if (vres < 0) {
      exit_code = 1;
      goto cleanup;
    }
    if (!opts->show_setup) {
      exit_code = 0;
      goto cleanup;
    }
    fill_game_host_config(info, opts, theme, &resolved_cc, effective_sound_rate, 1, &hcfg);
    if (!dp_host_reconfigure(host, &hcfg, err, sizeof err)) {
      record_game_error(out_err, out_err_size, err);
      goto cleanup;
    }
  }

  if (need_setup) {
    FILE *setup_dump = opts->dump_setup_path ? fopen(opts->dump_setup_path, "wb") : NULL;
    FILE *ctrl_dump = opts->dump_controls_path ? fopen(opts->dump_controls_path, "wb") : NULL;
    FILE *viewer_dump = opts->dump_viewer_path ? fopen(opts->dump_viewer_path, "wb") : NULL;
    int extras_dirty = 0;
    int setup_closed = 0;
    int setup_res = 0;
    int setup_replace = 0;
    int setup_focus = -1;
    int setup_scroll = 0;
    for (;;) {
      setup_res = run_setup_screen(
        host, copies, theme, opts->drop_paths, opts->drop_count, opts->ui_keys_script,
        &script_pos, setup_dump, hcfg.native_ui, NULL, setup_replace, 0,
        &setup_focus, &setup_scroll, NULL, NULL, &extras_dirty, &setup_closed
      );
      if (use_profile && extras_dirty) {
        dp_profile_capture_extras(profile, copies);
        (void)dp_profile_save_settings(profile, err, sizeof err);
      }
      if ((setup_res == 2 || setup_res == 3) && !setup_closed) {
        int sub_res = 0;
        if (setup_res == 2) {
          sub_res = run_controls_screen(
            host, controls, theme, info->console_id, info->console_name, info->buttons, info->button_count,
            info->game_id, info->title,
            use_profile ? profile->controls_path : NULL, opts,
            &script_pos, cap_steps, cap_count, &cap_pos, ctrl_dump, NULL, 1, 0, 0, &setup_closed
          );
        } else {
          sub_res = run_viewer_screen(
            host, info, copies, mod.assets_fn, theme, opts, &script_pos, viewer_dump, NULL, 1, 0, &setup_closed
          );
        }
        if (sub_res < 0) {
          setup_res = -1;
          break;
        }
        if (setup_closed) {
          setup_res = 0;
          break;
        }
        fill_game_host_config(info, opts, theme, &resolved_cc, effective_sound_rate, 1, &hcfg);
        if (!dp_host_reconfigure(host, &hcfg, err, sizeof err)) {
          record_game_error(out_err, out_err_size, err);
          setup_res = -1;
          break;
        }
        setup_replace = 1;
        continue;
      }
      break;
    }
    if (setup_dump) fclose(setup_dump);
    if (ctrl_dump) fclose(ctrl_dump);
    if (viewer_dump) fclose(viewer_dump);
    if (setup_closed && out_window_closed) *out_window_closed = 1;
    if (setup_res <= 0) {
      exit_code = setup_res == 0 ? 0 : 1;
      goto cleanup;
    }
    dp_controls_resolve_ex(controls, info->console_id, info->console_name, info->buttons, info->button_count,
                           info->game_id, 0, &resolved_cc);
    dp_controls_resolve_ex(controls, info->console_id, info->console_name, info->buttons, info->button_count,
                           info->game_id, 1, &p2_controls);
    fill_game_host_config(info, opts, theme, &resolved_cc, effective_sound_rate, 0, &hcfg);
    if (!dp_host_reconfigure(host, &hcfg, err, sizeof err)) {
      record_game_error(out_err, out_err_size, err);
      goto cleanup;
    }
  } else {
    dp_controls_resolve_ex(controls, info->console_id, info->console_name, info->buttons, info->button_count,
                           info->game_id, 0, &resolved_cc);
    dp_controls_resolve_ex(controls, info->console_id, info->console_name, info->buttons, info->button_count,
                           info->game_id, 1, &p2_controls);
    fill_game_host_config(info, opts, theme, &resolved_cc, effective_sound_rate, 0, &hcfg);
    if (!dp_host_reconfigure(host, &hcfg, err, sizeof err)) {
      record_game_error(out_err, out_err_size, err);
      goto cleanup;
    }
  }
  apply_host_global_prefs(host, profile, use_profile);
  dp_host_set_display_filter(host, (dp_display_filter)(active_filter >= 0 && active_filter <= 2 ? active_filter : 0));
  dp_host_set_refresh_hz(host, active_refresh_hz);
  dp_host_set_volume(host, opts->volume);
  dp_host_set_muted(host, opts->muted);
  dp_host_set_touch_opacity(host, opts->touch_opacity);
  dp_host_set_touch_layout_custom(host, info->console_id, touch_custom_is_default(&touch_custom) ? NULL : &touch_custom);

  if (!catalog_mode) {
    char disabled_summary[256];
    dp_copies_disabled_extras_summary(copies, NULL, disabled_summary, sizeof disabled_summary);
    if (disabled_summary[0]) {
      fprintf(stderr, "Extras off without optional copy: %s\n", disabled_summary);
    }
  }

  const char *main_ready_path = copies->slot_count && copies->slots[0].path[0] ? copies->slots[0].path : NULL;
  const char *save_path = opts->save_path;
  char default_save[4096];
  if (!save_path) {
    if (use_profile) {
      if (!dp_profile_save_path(profile, info->game_id, default_save, sizeof default_save)) {
        record_game_error(out_err, out_err_size, "save path too long");
        goto cleanup;
      }
    } else {
      const char *save_base = opts->dump_path ? opts->dump_path : (main_ready_path ? main_ready_path : module_path);
      if (snprintf(default_save, sizeof default_save, "%s.sav", save_base) >= (int)sizeof default_save) {
        record_game_error(out_err, out_err_size, "save path too long");
        goto cleanup;
      }
    }
    save_path = default_save;
  }

  dp_save_guard save_guard;
  dp_save_guard_init(&save_guard, save_path);
  if (!api->set_save_path(save_path)) {
    record_game_error(out_err, out_err_size, api->last_error() ? api->last_error() : "bad save path");
    goto cleanup;
  }
  api->set_save_notify(dp_save_guard_on_write, &save_guard);

  ach_append_worker_init(&unlock_ctx.append_worker);
  unlock_ctx.store = achievements;
  unlock_ctx.profile = use_profile ? profile : NULL;
  unlock_ctx.auth = auth;
  unlock_ctx.info = info;
  unlock_ctx.host = host;
  unlock_ctx.theme = theme;
  unlock_ctx.opts = opts;
  unlock_ctx.sound_rate = effective_sound_rate > 0.0 ? effective_sound_rate : 48000.0;
  unlock_ctx.toasts = hud_toasts;
  api->set_unlock_notify(on_game_unlock, &unlock_ctx);

  if (!dp_copies_apply_to_module(copies, api, err, sizeof err)) {
    record_game_error(out_err, out_err_size, err);
    goto cleanup;
  }

  int opening_cover_shown = 0;
  if (catalog_mode && !opts->headless && !opts->ui_keys_script) {
    const char *ltitle = (sync_game && sync_game->title[0]) ? sync_game->title : (info->title ? info->title : "game");
    int cstat = maybe_present_opening_cover(
      host, &fx_pixels, &fx_cap, ltitle, profile, use_profile, &opening_cover_shown, out_window_closed
    );
    if (cstat != 0) {
      exit_code = 0;
      goto cleanup;
    }
  }

  if (!dp_save_guard_check_external(&save_guard, err, sizeof err)) {
    record_game_error(out_err, out_err_size, err);
    goto cleanup;
  }
  if (!dp_report_session_init(rec, info, opts->start_point) ||
      !dp_report_session_snapshot_save(rec, save_path)) {
    record_game_error(out_err, out_err_size, "failed to prepare report session");
    goto cleanup;
  }
  api->set_start_point(opts->start_point);
  if (!api->start() || api->stopped()) {
    record_game_error(out_err, out_err_size, api->last_error() ? api->last_error() : "game start failed");
    goto cleanup;
  }
  /* a game that can only show its original screen says so, and isn't asked for more */
  if (mod.set_view_fn && !mod.set_view_fn(hcfg.screen_width, hcfg.screen_height)) mod.set_view_fn = NULL;
  if (catalog_mode && !opts->headless && !opts->ui_keys_script) {
    const char *ltitle = (sync_game && sync_game->title[0]) ? sync_game->title : (info->title ? info->title : "game");
    int cstat = maybe_present_opening_cover(
      host, &fx_pixels, &fx_cap, ltitle, profile, use_profile, &opening_cover_shown, out_window_closed
    );
    if (cstat != 0) {
      exit_code = 0;
      goto cleanup;
    }
  }

  FILE *buttons_file = opts->buttons_path ? fopen(opts->buttons_path, "r") : NULL;
  FILE *owned_dump = (!game_dump_file && opts->dump_path) ? fopen(opts->dump_path, "wb") : NULL;
  FILE *owned_sound = (!game_sound_file && opts->dump_sound_path) ? fopen(opts->dump_sound_path, "wb") : NULL;
  FILE *dump_out = game_dump_file ? game_dump_file : owned_dump;
  FILE *sound_out = game_sound_file ? game_sound_file : owned_sound;
  if ((opts->buttons_path && !buttons_file) ||
      (!game_dump_file && opts->dump_path && !owned_dump) ||
      (!game_sound_file && opts->dump_sound_path && !owned_sound)) {
    record_game_error(out_err, out_err_size, "can't open launcher I/O file");
    if (buttons_file) fclose(buttons_file);
    if (owned_dump) fclose(owned_dump);
    if (owned_sound) fclose(owned_sound);
    goto cleanup;
  }

  button_line cur_btn, nxt_btn;
  int has_btn = buttons_file ? read_button_line(buttons_file, &cur_btn) : 0;

  const double samples_per_frame = effective_sound_rate * ((double)info->frame_ticks / (double)info->frame_clock);
  const double target_fps = (info->frame_ticks && info->frame_clock)
    ? ((double)info->frame_clock / (double)info->frame_ticks)
    : 60.0;
  const uint64_t frame_ns = (info->frame_ticks && info->frame_clock)
    ? (uint64_t)((double)info->frame_ticks * 1000000000.0 / (double)info->frame_clock)
    : 16666667ULL;

  float *left = NULL;
  float *right = NULL;
  int sample_room = 0;
  long long frame_no = 0;
  uint64_t sound_frame = 0u; /* the game's own frame, which a rewind takes back, for how many samples it has */
  exit_code = 0;
  int vsync_mult = opts->headless ? 0 : dp_host_set_smart_vsync(host, target_fps);
  if (!opts->headless) dp_host_set_screensaver(host, 0);

  /* the game's half of the transition the menu began: night comes off the game's first frames the way the player
     picked, and goes back over its last when it is quit (`reveal` and `hide` in the site's first launcher) */
  int fx_on = catalog_mode && !opts->headless && !opts->ui_keys_script;
  dp_transition_kind fx_kind = (use_profile && profile) ? dp_transition_parse(profile->settings.transition, NULL) : DP_TRANSITION_PIXELS;
  if (use_profile && profile && dp_motion_parse(profile->settings.motion, NULL) == DP_MOTION_CALM) fx_kind = DP_TRANSITION_FADE;
  const dp_media_frame *fx_picture = NULL;
  if (fx_kind == DP_TRANSITION_DIVE) {
    /* the site's first launcher settle(): once the opening cover has shown, Dive reveals with a plain fade */
    if (!opening_cover_shown && s_dive_flew && sync_game && sync_game->preview.frame_count > 0u) {
      fx_picture = &sync_game->preview.frames[0];
    } else {
      fx_kind = DP_TRANSITION_FADE;
    }
  }
  s_launch_began_ns = 0ULL;
  int fx_revealing = fx_on;
  uint64_t fx_began = 0ULL;
  uint64_t next_frame_at = dp_host_now_ns();
  uint64_t play_start_ns = next_frame_at;
  uint64_t last_save_guard_ns = next_frame_at;
  uint32_t prev_save_backups = save_guard.backup_created;
  int speed_locked = (opts->headless || buttons_file || dump_out || sound_out || opts->max_frames >= 0) ? 1 : 0;
  int active_speed = 100;
  double step_accum = 0.0;
  uint64_t ratio_tick = 0u;
  uint32_t latched_buttons = 0u;
  int active_perf_hud = (use_profile && profile && !opts->headless) ? profile->settings.perf_hud : 0;
  int active_touch_haptics = (use_profile && profile) ? profile->settings.touch_haptics : 1;
  uint64_t perf_win_start_ns = next_frame_at;
  uint32_t perf_win_frames = 0u;
  uint64_t perf_last_ns = next_frame_at;
  float perf_ema_ms = (float)(1000.0 / (target_fps > 1.0 ? target_fps : 60.0));
  if (prev_save_backups > 0u && !opts->headless) {
    hud_push_toast(&unlock_ctx, DP_TOAST_SAVE_WARN, DP_TOAST_ACCENT_DEFAULT, 0,
                   "Save notice", "External save backed up", "Saved a .bak copy before playing.");
  }

  for (int hk = 0; hk < opts->hold_key_count; hk++) dp_host_inject_key(host, opts->hold_keys[hk], 1);
  for (int hp = 0; hp < opts->hold_pad_count; hp++) dp_host_inject_pad(host, opts->hold_pads[hp], 1);

  game_lifecycle_ctx life_ctx;
  life_ctx.host = host;
  life_ctx.profile = profile;
  life_ctx.use_profile = use_profile;
  dp_host_set_lifecycle_hook(host, on_game_lifecycle, &life_ctx);
  game_rumble rumble;
  memset(&rumble, 0, sizeof rumble);

  FILE *pause_dump = opts->dump_pause_path ? fopen(opts->dump_pause_path, "wb") : NULL;
  FILE *stopped_dump = opts->dump_stopped_path ? fopen(opts->dump_stopped_path, "wb") : NULL;
  /* moments to go back to, kept for any interactive game or stop-sheet run that exposes its state */
  dp_rewind *rewind = NULL;
  if (mod.state_fn && (!opts->headless || stop_is_shown(opts))) {
    rewind = (dp_rewind *)malloc(sizeof *rewind);
    if (rewind && !dp_rewind_init(rewind, 1000000000.0 / (double)frame_ns, 0u)) {
      free(rewind);
      rewind = NULL;
    }
  }
  dp_frame last_frame;
  memset(&last_frame, 0, sizeof last_frame);
  int has_last_frame = 0;
  size_t local_pause_script_pos = 0u;
  size_t *pause_script_pos = io_script_pos ? io_script_pos : &local_pause_script_pos;

  dp_host_set_player_count(host, dp_controls_console_players(info->console_id));
  while (opts->max_frames < 0 || frame_no < opts->max_frames) {
    if (buttons_file && !has_btn) break;

    dp_host_events ev;
    dp_host_poll(host, &ev);
    /* the game plays on behind another window, but the controller then belongs to whatever is in front */
    const int rumble_away = ev.unfocused || ev.background_requested;
    if (rumble_away && rumble.sent) game_rumble_stop(host, &rumble);
    dp_ui_set_pad_style(effective_pad_style(ev.pad_style));
    if (!opts->headless) {
      dp_host_hotplug hp;
      while (dp_host_hotplug_event(host, &hp)) {
        char htitle[64];
        int pnum = (hp.port >= 0 && hp.port < DP_MAX_GAMEPAD_PORTS) ? (hp.port + 1) : 1;
        snprintf(htitle, sizeof htitle, "P%d %s", pnum, hp.connected ? "connected" : "disconnected");
        hud_push_toast(&unlock_ctx, DP_TOAST_CONTROLLER, DP_TOAST_ACCENT_DEFAULT, 0,
                       "Controller", htitle, hp.name[0] ? hp.name : NULL);
      }
      if (ev.captured_key == DP_KEY_F12) {
        if (used_3d && !last_frame.pixels && dp_host_gpu_direct_active(host)) {
          dp_frame rb_frame;
          if (dp_host_readback_3d(host, &rb_frame, err, sizeof err) && rb_frame.pixels) {
            last_frame = rb_frame;
            has_last_frame = 1;
          }
        }
        (void)take_game_screenshot(profile, use_profile, info->game_id,
                                   has_last_frame ? &last_frame : NULL, &unlock_ctx, NULL, 0u);
      }
    }
    if (dp_host_take_touch_press(host) && active_touch_haptics > 0) {
      (void)dp_host_touch_haptic(host, active_touch_haptics);
    }
    {
      int hds = dp_host_display_scale(host);
      if (hds != DP_DISPLAY_SCALE_LEGACY && hds != opts->display_scale) {
        opts->display_scale = hds;
        opts->integer_scale = (hds != DP_DISPLAY_SCALE_FIT) ? 1 : 0;
        if (use_profile && profile) {
          profile->settings.display_scale = opts->display_scale;
          profile->settings.integer_scale = opts->integer_scale;
          schedule_settings_save(profile, 1);
        }
      }
    }
    apply_module_view_size(&mod, info, copies, host);
    if (theme && !theme->sys_override && ev.system_theme_changed) {
      theme->sys_theme = ev.system_theme;
      theme_state_refresh(theme);
    }
    if (ev.background_requested && use_profile) {
      flush_settings_save(1);
      (void)dp_profile_save_settings(profile, err, sizeof err);
    }
    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      break;
    }
    if (ev.sheet_toggle || ev.escape_pressed || ev.menu_pressed) {
      game_rumble_stop(host, &rumble);
      if (used_3d && !last_frame.pixels && dp_host_gpu_direct_active(host)) {
        dp_frame rb_frame;
        if (dp_host_readback_3d(host, &rb_frame, err, sizeof err) && rb_frame.pixels) {
          last_frame = rb_frame;
          has_last_frame = 1;
        }
      }
      ach_append_worker_flush(&unlock_ctx.append_worker, &unlock_ctx.io_failed);
      toast_queue_pause(&unlock_ctx);
      dp_host_clear_hud_slot(host, DP_HUD_SLOT_PERF);
      int pause_closed = 0;
      int vol_rewind_sec = 0;
      int state_loaded = 0;
      dp_host_set_player_count(host, 1); /* every controller works in a menu */
      int pres = run_pause_sheet(
        host, &mod, copies, &last_frame, has_last_frame, rec, rewind, ev.touch_controls_visible,
        opts, profile, auth, use_profile, controls, &resolved_cc, &p2_controls, achievements, theme, sync_game,
        game_cfg, &touch_custom, &active_speed, &active_filter, &active_perf_hud, &active_refresh_hz, &active_touch_haptics,
        speed_locked, &unlock_ctx,
        pause_script_pos, pause_dump, catalog_mode, NULL, &vol_rewind_sec, &state_loaded, &pause_closed
      );
      dp_host_set_player_count(host, dp_controls_console_players(info->console_id));
      if (pause_closed && out_window_closed) *out_window_closed = 1;
      if (pres < 0) {
        record_game_error(out_err, out_err_size, "pause sheet error");
        exit_code = 1;
        break;
      }
      if (pres == 1) {
        break;
      }
      if (state_loaded && rewind) {
        dp_rewind_free(rewind);
        if (!dp_rewind_init(rewind, 1000000000.0 / (double)frame_ns, 0u)) {
          free(rewind);
          rewind = NULL;
        }
      }
      if (pres == 2 && rewind && vol_rewind_sec > 0) {
        int rstat = replay_rewind_to_seconds(host, &mod, rec, rewind, samples_per_frame, vol_rewind_sec, !opts->headless);
        if (rstat < 0) {
          if (out_window_closed) *out_window_closed = 1;
          break;
        }
        if (rstat > 0) sound_frame = rewind->frames;
      }
      fill_game_host_config(info, opts, theme, &resolved_cc, effective_sound_rate, 0, &hcfg);
      if (!dp_host_reconfigure(host, &hcfg, err, sizeof err)) {
        record_game_error(out_err, out_err_size, err);
        exit_code = 1;
        break;
      }
      dp_host_set_display_filter(host, (dp_display_filter)(active_filter >= 0 && active_filter <= 2 ? active_filter : 0));
      dp_host_set_refresh_hz(host, active_refresh_hz);
      dp_host_set_touch_layout_custom(host, info->console_id, touch_custom_is_default(&touch_custom) ? NULL : &touch_custom);
      if (active_perf_hud == DP_PERF_HUD_OFF) dp_host_clear_hud_slot(host, DP_HUD_SLOT_PERF);
      vsync_mult = opts->headless ? 0 : dp_host_set_smart_vsync(host, target_fps);
      if (!opts->headless) dp_host_set_screensaver(host, 0);
      toast_queue_resume(&unlock_ctx, current_ui_motion() == DP_MOTION_CALM);
      next_frame_at = 0ULL;
      step_accum = 0.0;
      ratio_tick = 0u;
      latched_buttons = 0u;
      perf_win_start_ns = dp_host_now_ns();
      perf_win_frames = 0u;
      perf_last_ns = perf_win_start_ns;
      last_save_guard_ns = 0ULL;
      continue;
    }
    if (ev.report_pressed) {
      game_rumble_stop(host, &rumble);
      if (used_3d && !last_frame.pixels && dp_host_gpu_direct_active(host)) {
        dp_frame rb_frame;
        if (dp_host_readback_3d(host, &rb_frame, err, sizeof err) && rb_frame.pixels) {
          last_frame = rb_frame;
          has_last_frame = 1;
        }
      }
      dp_host_clear_audio(host);
      toast_queue_pause(&unlock_ctx);
      dp_host_clear_hud_slot(host, DP_HUD_SLOT_PERF);
      if (!opts->headless) {
        dp_host_set_vsync(host, 1);
        dp_host_set_screensaver(host, 1);
      }
      uint32_t *u_px = NULL;
      dp_frame u_frame;
      memset(&u_frame, 0, sizeof u_frame);
      if (has_last_frame && !opts->headless && !opts_script_active(opts)) {
        int mw = DP_REPORT_UI_WIDTH, mh = DP_REPORT_UI_HEIGHT;
        dp_host_menu_size(host, &mw, &mh);
        (void)make_game_underlay(&last_frame, mw, mh, &u_frame, &u_px);
      }
      size_t rep_pos = 0u;
      int rep_closed = 0;
      FILE *rdump = opts->dump_report_path ? fopen(opts->dump_report_path, "wb") : NULL;
      int rres = run_report_screen(
        host, rec, profile, auth, use_profile, theme, opts, 1, &rep_pos, rdump,
        u_frame.pixels ? &u_frame : NULL, 1, &rep_closed
      );
      free(u_px);
      if (rdump) fclose(rdump);
      if (rep_closed) {
        if (out_window_closed) *out_window_closed = 1;
        break;
      }
      if (rres < 0 || !dp_host_reconfigure(host, &hcfg, err, sizeof err)) {
        exit_code = 1;
        break;
      }
      vsync_mult = opts->headless ? 0 : dp_host_set_smart_vsync(host, target_fps);
      if (!opts->headless) dp_host_set_screensaver(host, 0);
      toast_queue_resume(&unlock_ctx, current_ui_motion() == DP_MOTION_CALM);
      next_frame_at = 0ULL;
      step_accum = 0.0;
      ratio_tick = 0u;
      latched_buttons = 0u;
      perf_win_start_ns = dp_host_now_ns();
      perf_win_frames = 0u;
      perf_last_ns = perf_win_start_ns;
      last_save_guard_ns = 0ULL;
      continue;
    }
    if (ev.viewer_pressed) {
      game_rumble_stop(host, &rumble);
      if (used_3d && !last_frame.pixels && dp_host_gpu_direct_active(host)) {
        dp_frame rb_frame;
        if (dp_host_readback_3d(host, &rb_frame, err, sizeof err) && rb_frame.pixels) {
          last_frame = rb_frame;
          has_last_frame = 1;
        }
      }
      dp_host_clear_audio(host);
      toast_queue_pause(&unlock_ctx);
      dp_host_clear_hud_slot(host, DP_HUD_SLOT_PERF);
      if (!opts->headless) {
        dp_host_set_vsync(host, 1);
        dp_host_set_screensaver(host, 1);
      }
      uint32_t *u_px = NULL;
      dp_frame u_frame;
      memset(&u_frame, 0, sizeof u_frame);
      if (has_last_frame && !opts->headless && !opts_script_active(opts)) {
        int mw = DP_VIEWER_UI_WIDTH, mh = DP_VIEWER_UI_HEIGHT;
        dp_host_menu_size(host, &mw, &mh);
        (void)make_game_underlay(&last_frame, mw, mh, &u_frame, &u_px);
      }
      size_t view_pos = 0u;
      int view_closed = 0;
      FILE *vdump = opts->dump_viewer_path ? fopen(opts->dump_viewer_path, "wb") : NULL;
      int vres = run_viewer_screen(
        host, info, copies, mod.assets_fn, theme, opts, &view_pos, vdump,
        u_frame.pixels ? &u_frame : NULL, 0, 1, &view_closed
      );
      free(u_px);
      if (vdump) fclose(vdump);
      if (view_closed) {
        if (out_window_closed) *out_window_closed = 1;
        break;
      }
      if (vres < 0 || !dp_host_reconfigure(host, &hcfg, err, sizeof err)) {
        exit_code = 1;
        break;
      }
      vsync_mult = opts->headless ? 0 : dp_host_set_smart_vsync(host, target_fps);
      if (!opts->headless) dp_host_set_screensaver(host, 0);
      toast_queue_resume(&unlock_ctx, current_ui_motion() == DP_MOTION_CALM);
      next_frame_at = 0ULL;
      step_accum = 0.0;
      ratio_tick = 0u;
      latched_buttons = 0u;
      last_save_guard_ns = 0ULL;
      continue;
    }

    dp_input step_in = ev.input;
    if (buttons_file) {
      has_btn = read_button_line(buttons_file, &nxt_btn);
      step_in.buttons = cur_btn.buttons;
      step_in.next_buttons = has_btn ? nxt_btn.buttons : 0u;
      step_in.has_next_buttons = has_btn ? 1 : 0;
      if (cur_btn.touch_down) {
        step_in.touch_x = cur_btn.touch_x;
        step_in.touch_y = cur_btn.touch_y;
        step_in.touch_down = 1;
      }
      cur_btn = nxt_btn;
    } else if (ev.extra_boost_held && info->console_id && strcmp(info->console_id, "gba") == 0 && copies) {
      for (uint32_t ei = 0; ei < info->extra_count; ei++) {
        if (strcmp(info->extras[ei].id, "rush-boost") == 0 &&
            dp_copies_extra_available(copies, ei) && copies->extra_enabled[ei]) {
          step_in.buttons |= 0x400u;
          break;
        }
      }
    }

    if (!opts->headless && !buttons_file && dp_controls_console_players(info->console_id) > 1) {
      dp_input p2_in;
      memset(&p2_in, 0, sizeof p2_in);
      (void)dp_host_poll_port(host, 1, &p2_controls, &p2_in);
      step_in.buttons = dp_controls_merge_player_buttons(info->console_id, step_in.buttons, p2_in.buttons);
    }

    {
      uint64_t guard_now = opts->headless ? 0ULL : dp_host_now_ns();
      if (opts->headless || last_save_guard_ns == 0ULL ||
          (guard_now >= last_save_guard_ns && (guard_now - last_save_guard_ns) >= 1000000000ULL)) {
        last_save_guard_ns = guard_now;
        if (!dp_save_guard_check_external(&save_guard, err, sizeof err)) {
          record_game_error(out_err, out_err_size, err);
          exit_code = 1;
          break;
        }
        if (save_guard.backup_created > prev_save_backups) {
          prev_save_backups = save_guard.backup_created;
          if (!opts->headless) {
            hud_push_toast(&unlock_ctx, DP_TOAST_SAVE_WARN, DP_TOAST_ACCENT_DEFAULT, 0,
                           "Save notice", "External save backed up", "Saved a .bak copy before writing.");
          }
        }
      }
    }
    const dp_input *stop_input = NULL;
    const char *stop_fallback = NULL;
    dp_input cur_in;
    memset(&cur_in, 0, sizeof cur_in);
    if (opts->stop_at >= 0 && frame_no == opts->stop_at) {
      opts->stop_at = -1;
      stop_fallback = "The game stopped, as the test asked";
      goto game_stopped;
    }
    int steps = 1;
    if (!speed_locked) {
      latched_buttons |= step_in.buttons;
      double effective_game_fps = target_fps * ((double)active_speed / 100.0);
      double present_hz = (double)active_refresh_hz;
      int locked_ratio = 0;
      if (effective_game_fps > 0.1 && present_hz >= effective_game_fps * 0.985) {
        int ticks_per_step = (int)llround(present_hz / effective_game_fps);
        if (ticks_per_step >= 1 && ticks_per_step <= 4) {
          double expected = effective_game_fps * (double)ticks_per_step;
          if (fabs(present_hz - expected) / expected <= 0.015) {
            steps = (ratio_tick % (uint64_t)ticks_per_step == 0u) ? 1 : 0;
            ratio_tick++;
            locked_ratio = 1;
          }
        }
      } else if (effective_game_fps > present_hz * 1.015) {
        int mult_steps = (int)llround(effective_game_fps / present_hz);
        if (mult_steps >= 1 && mult_steps <= 6) {
          double expected = present_hz * (double)mult_steps;
          if (fabs(effective_game_fps - expected) / expected <= 0.015) {
            steps = mult_steps;
            locked_ratio = 1;
          }
        }
      }
      if (!locked_ratio) {
        step_accum += effective_game_fps / present_hz;
        steps = (int)floor(step_accum + 1e-9);
        if (steps > 4) { steps = 4; step_accum = 0.0; }
        else step_accum -= (double)steps;
      }
      if (steps == 0 && !has_last_frame) steps = 1;
    }
    dp_frame frame = last_frame;
    if (steps > 0) {
      for (int si = 0; si < steps; si++) {
        cur_in = step_in;
        if (!speed_locked && si == 0) {
          cur_in.buttons |= latched_buttons;
          latched_buttons = 0u;
        }
        if (rewind && dp_rewind_due(rewind)) {
          dp_state_part parts[DP_REWIND_MOST_PARTS];
          int part_count = mod.state_fn(parts, DP_REWIND_MOST_PARTS);
          if (part_count > 0) (void)dp_rewind_keep(rewind, parts, part_count);
        }
        if (!api->step(&cur_in) || api->stopped()) {
          stop_input = &cur_in;
          stop_fallback = "game step failed";
          goto game_stopped;
        }
        if (rewind) dp_rewind_played(rewind, &cur_in);
        if (!dp_report_session_record_frame(rec, cur_in.buttons)) {
          record_game_error(out_err, out_err_size, "out of memory recording report frames");
          exit_code = 1;
          break;
        }
        if (si + 1 < steps) {
          int sc = sound_count(sound_frame, samples_per_frame);
          if (sc > sample_room) {
            free(left);
            free(right);
            sample_room = sc > 0 ? sc : 1;
            left = (float *)calloc((size_t)sample_room, sizeof(float));
            right = (float *)calloc((size_t)sample_room, sizeof(float));
            if (!left || !right) {
              record_game_error(out_err, out_err_size, "Out of memory.");
              exit_code = 1;
              break;
            }
          }
          if (!api->sound_render(left, right, sc) || api->stopped()) {
            stop_fallback = "game sound failed";
            goto game_stopped;
          }
          frame_no++;
          sound_frame++;
        }
      }
      if (exit_code != 0) break;
      if (mod.rumble_fn && !rumble_away && !opts->headless && !buttons_file) game_rumble_step(host, &mod, &rumble);

      memset(&frame, 0, sizeof frame);
      int drew_3d = 0;
      if (mod.draw_list_fn) {
        dp_draw_list_view dl;
        memset(&dl, 0, sizeof dl);
        if (mod.draw_list_fn(&dl) && dl.struct_size == (uint32_t)sizeof(dl) && dl.format != DP_DRAW_LIST_NONE) {
          const dp_gpu_frame *gframe = NULL;
          dp_gpu_frame decoded;
          if (dl.format == DP_DRAW_LIST_PS2_GS && dl.bytes && dl.byte_size > 0u && dl.byte_size != 0xFFFFFFFFu) {
            int gw = dl.width > 0 ? dl.width : (info->screen_width > 0 ? info->screen_width : 640);
            int gh = dl.height > 0 ? dl.height : (info->screen_height > 0 ? info->screen_height : 448);
            if (!dp_gpu_decode_ps2_gs(dl.bytes, dl.byte_size, gw, gh, &gpu_frame_buf, err, sizeof err)) {
              record_game_error(out_err, out_err_size, err[0] ? err : "failed to decode PS2 GS draw list");
              exit_code = 1;
              break;
            }
            decoded = dp_gpu_frame_buf_view(&gpu_frame_buf);
            gframe = &decoded;
          } else if (dl.format == DP_DRAW_LIST_GPU_CMDS && dl.gpu_frame) {
            gframe = (const dp_gpu_frame *)dl.gpu_frame;
          }
          if (gframe && gframe->width > 0 && gframe->height > 0) {
            int need_rb = (dump_out != NULL || opts->headless ||
                           opts->dump_pause_path != NULL || opts->dump_stopped_path != NULL) ? 1 : 0;
            if (!dp_host_render_3d_ex(host, gframe, need_rb, &frame, err, sizeof err)) {
              record_game_error(out_err, out_err_size, err[0] ? err : "3D GPU render failed");
              exit_code = 1;
              break;
            }
            drew_3d = 1;
            used_3d = 1;
          }
        }
      }
      if (!drew_3d && (!api->draw(&frame) || api->stopped())) {
        stop_fallback = "game draw failed";
        goto game_stopped;
      }
      last_frame = frame;
      has_last_frame = 1;
    }
    uint64_t hud_now_ns = dp_host_now_ns();
    toast_queue_step(&unlock_ctx, hud_now_ns, current_ui_motion() == DP_MOTION_CALM);
    if (!opts->headless && active_perf_hud != DP_PERF_HUD_OFF && perf_pixels) {
      perf_win_frames++;
      if (hud_now_ns > perf_last_ns) {
        float dt_f = (float)(hud_now_ns - perf_last_ns) / 1000000.0f;
        if (dt_f > 0.1f && dt_f < 250.0f) perf_ema_ms = perf_ema_ms * 0.85f + dt_f * 0.15f;
      }
      perf_last_ns = hud_now_ns;
      if (hud_now_ns >= perf_win_start_ns && (hud_now_ns - perf_win_start_ns) >= 150000000ULL) {
        double secs = (double)(hud_now_ns - perf_win_start_ns) / 1000000000.0;
        dp_perf_hud_stats pstats;
        memset(&pstats, 0, sizeof pstats);
        pstats.fps = secs > 0.001 ? (float)((double)perf_win_frames / secs) : (float)(speed_locked ? target_fps : (double)active_refresh_hz);
        pstats.target_fps = (float)(speed_locked ? target_fps : (double)active_refresh_hz);
        pstats.frame_ms = perf_ema_ms;
        dp_audio_stats astats;
        dp_host_audio_stats(host, &astats);
        pstats.audio_skew_pct = (float)(astats.rate_adjust * 100.0);
        pstats.speed_pct = active_speed;
        if (active_speed != 100) {
          if ((active_speed % 100) == 0) snprintf(pstats.scale_label, sizeof pstats.scale_label, "%dx", active_speed / 100);
          else snprintf(pstats.scale_label, sizeof pstats.scale_label, "%.1fx", (double)active_speed / 100.0);
        } else {
          snprintf(pstats.scale_label, sizeof pstats.scale_label, "%s", dp_display_scale_label(opts->display_scale));
        }
        int mw = 0, mh = 0;
        dp_host_menu_size(host, &mw, &mh);
        int compact = (mw > 0 && mw < 500) ? 1 : 0;
        dp_frame pframe;
        if (dp_hud_render_perf((dp_perf_hud_mode)active_perf_hud, &pstats, compact,
                               perf_pixels, DP_PERF_HUD_MAX_W, DP_PERF_HUD_MAX_H, &pframe)) {
          dp_host_set_hud_slot(host, DP_HUD_SLOT_PERF, &pframe, DP_HUD_TOP_LEFT, 12, 12, 255u);
        }
        perf_win_start_ns = hud_now_ns;
        perf_win_frames = 0u;
      }
    }
    if (fx_revealing) {
      uint64_t now = dp_host_now_ns();
      if (!fx_began) fx_began = now;
      double ms = (double)(now - fx_began) / 1000000.0;
      double total = (double)dp_transition_ms(fx_kind, DP_FX_REVEAL);
      if (ms >= total || !game_fx_cover(host, &fx_pixels, &fx_cap, fx_picture, fx_kind, DP_FX_REVEAL, (float)(ms / total))) {
        (void)dp_host_set_cover(host, NULL);
        fx_revealing = 0;
      }
    }
    if (steps > 0) {
      int count = sound_count(sound_frame, samples_per_frame);
      if (count > sample_room) {
        free(left);
        free(right);
        sample_room = count > 0 ? count : 1;
        left = (float *)calloc((size_t)sample_room, sizeof(float));
        right = (float *)calloc((size_t)sample_room, sizeof(float));
        if (!left || !right) {
          record_game_error(out_err, out_err_size, "Out of memory.");
          exit_code = 1;
          break;
        }
      }
      if (!api->sound_render(left, right, count) || api->stopped()) {
        stop_fallback = "game sound failed";
        goto game_stopped;
      }
      if (sound_out) write_sound_samples(sound_out, left, right, count);
      if (!dp_host_push_audio(host, left, right, count)) {
        record_game_error(out_err, out_err_size, "host audio output failed");
        exit_code = 1;
        break;
      }
      if (!dp_host_present(host, &frame)) {
        record_game_error(out_err, out_err_size, "host present failed");
        exit_code = 1;
        break;
      }
      if (dump_out) write_frame_pixels(dump_out, host, &frame);
      frame_no++;
      sound_frame++;
    } else {
      if (!dp_host_present_again(host)) {
        record_game_error(out_err, out_err_size, "host present failed");
        exit_code = 1;
        break;
      }
    }
    if (unlock_ctx.io_failed) {
      record_game_error(out_err, out_err_size, "failed saving achievement progress");
      exit_code = 1;
      break;
    }

    if (!opts->headless) {
      if (!speed_locked) {
        dp_host_pace_ui_frame(host, &next_frame_at, NULL);
      } else {
        uint64_t pace_ns = frame_ns;
        if (vsync_mult == 1) {
          next_frame_at = dp_host_now_ns();
        } else {
          next_frame_at += pace_ns;
          uint64_t now = dp_host_now_ns();
          if (next_frame_at > now) {
            dp_host_delay_ns(next_frame_at - now);
          } else if (now - next_frame_at > pace_ns) {
            next_frame_at = now;
          }
        }
      }
    }
    continue;

  game_stopped: {
      game_rumble_stop(host, &rumble);
      if (used_3d && !last_frame.pixels && dp_host_gpu_direct_active(host)) {
        dp_frame rb_frame;
        if (dp_host_readback_3d(host, &rb_frame, err, sizeof err) && rb_frame.pixels) {
          last_frame = rb_frame;
          has_last_frame = 1;
        }
      }
      char why[512];
      snprintf(why, sizeof why, "%s", api->last_error() ? api->last_error() : stop_fallback);
      ach_append_worker_flush(&unlock_ctx.append_worker, &unlock_ctx.io_failed);
      toast_queue_pause(&unlock_ctx);
      dp_host_clear_hud_slot(host, DP_HUD_SLOT_PERF);
      int stop_closed = 0;
      dp_host_set_player_count(host, 1); /* every controller works in a menu */
      int after = offer_after_stop(
        host, &mod, copies, &last_frame, has_last_frame, rec, rewind, ev.touch_controls_visible,
        samples_per_frame, stop_input, why, opts, profile, auth, use_profile, controls, &resolved_cc, &p2_controls,
        achievements, theme, sync_game, pause_script_pos, stopped_dump, catalog_mode, &stop_closed
      );
      dp_host_set_player_count(host, dp_controls_console_players(info->console_id));
      if (stop_closed && out_window_closed) *out_window_closed = 1;
      if (after < 0) {
        record_game_error(out_err, out_err_size, why);
        exit_code = 1;
        break;
      }
      if (after > 0) break;
      sound_frame = rewind->frames;
      fill_game_host_config(info, opts, theme, &resolved_cc, effective_sound_rate, 0, &hcfg);
      if (!dp_host_reconfigure(host, &hcfg, err, sizeof err)) {
        record_game_error(out_err, out_err_size, err);
        exit_code = 1;
        break;
      }
      vsync_mult = opts->headless ? 0 : dp_host_set_smart_vsync(host, target_fps);
      if (!opts->headless) dp_host_set_screensaver(host, 0);
      toast_queue_resume(&unlock_ctx, current_ui_motion() == DP_MOTION_CALM);
      next_frame_at = 0ULL;
      step_accum = 0.0;
      ratio_tick = 0u;
      latched_buttons = 0u;
      last_save_guard_ns = 0ULL;
    }
  }
  game_rumble_stop(host, &rumble);
  dp_host_set_player_count(host, 1);
  if (rewind) {
    dp_rewind_free(rewind);
    free(rewind);
  }
  ach_append_worker_destroy(&unlock_ctx.append_worker);
  if (unlock_ctx.io_failed && exit_code == 0) {
    record_game_error(out_err, out_err_size, "failed saving achievement progress");
    exit_code = 1;
  }

  if (use_profile && !opts->headless && frame_no > 0) {
    uint64_t play_end_ns = dp_host_now_ns();
    uint64_t elapsed_sec = (play_end_ns > play_start_ns) ? ((play_end_ns - play_start_ns) / 1000000000ULL) : 0ULL;
    (void)dp_profile_record_play(profile, info->game_id, elapsed_sec, wall_time_ms());
  }

  /* quit, not closed: night goes back over the active frame (game or Pause sheet) cleanly with VSync and event pump */
  if (fx_on && exit_code == 0 && frame_no > 0 && !(out_window_closed && *out_window_closed)) {
    if (!opts->headless) {
      dp_host_set_vsync(host, 1);
      dp_host_set_screensaver(host, 1);
    }
    const double total = (double)dp_transition_ms(fx_kind, DP_FX_HIDE);
    const uint64_t began = dp_host_now_ns();
    uint64_t fx_last_ns = 0ULL;
    for (;;) {
      dp_host_events fev;
      dp_host_poll(host, &fev);
      dp_ui_set_pad_style(effective_pad_style(fev.pad_style));
      if (fev.quit || s_term_requested) {
        if (out_window_closed) *out_window_closed = 1;
        break;
      }
      double ms = (double)(dp_host_now_ns() - began) / 1000000.0;
      float t = ms >= total ? 1.0f : (float)(ms / total);
      if (!game_fx_cover(host, &fx_pixels, &fx_cap, fx_picture, fx_kind, DP_FX_HIDE, t)) break;
      if (!dp_host_present_again(host) || t >= 1.0f) break;
      dp_host_pace_ui_frame(host, &fx_last_ns, NULL);
    }
  }
  (void)dp_host_set_cover(host, NULL);

  free(left);
  free(right);
  if (pause_dump) fclose(pause_dump);
  if (stopped_dump) fclose(stopped_dump);
  if (buttons_file) fclose(buttons_file);
  if (owned_dump) fclose(owned_dump);
  if (owned_sound) fclose(owned_sound);

  if (exit_code == 0 && api->last_error()) {
    record_game_error(out_err, out_err_size, api->last_error());
    exit_code = 1;
  }
  if (exit_code == 0 && opts->save_report_set && opts->save_report_path) {
    char rerr[256];
    if (!dp_report_save_files(rec, opts->save_report_reason, opts->save_report_path, rerr, sizeof rerr)) {
      record_game_error(out_err, out_err_size, rerr[0] ? rerr : "failed to save report");
      exit_code = 1;
    } else {
      printf("report_saved=%s\n", opts->save_report_path);
    }
  }
  if (exit_code == 0 && opts->send_report_set) {
    dp_report_send_result sres;
    if (!send_report(host, opts, rec, opts->send_report_reason, profile, auth, use_profile, &sres)) {
      record_game_error(out_err, out_err_size, sres.message[0] ? sres.message : "failed to send report");
      exit_code = 1;
    }
    printf("report_sent=%d saved=%s\n", (int)sres.status, sres.saved_json_path);
  }
  if (print_summary && exit_code == 0 && (opts->headless || opts->max_frames >= 0)) {
    if (used_3d) {
      printf("frames=%lld saves=%u failed=%u unlocks=%u gpu=%s\n",
             frame_no, (unsigned)api->saves_written(), (unsigned)api->saves_failed(),
             (unsigned)unlock_ctx.unlocks, dp_host_gpu_backend_name(host));
    } else {
      printf("frames=%lld saves=%u failed=%u unlocks=%u\n",
             frame_no, (unsigned)api->saves_written(), (unsigned)api->saves_failed(), (unsigned)unlock_ctx.unlocks);
    }
  }
  if (out_last_session) {
    dp_report_session_free(*out_last_session);
    free(*out_last_session);
    *out_last_session = rec;
    rec = NULL;
  }

cleanup:
  ach_append_worker_destroy(&unlock_ctx.append_worker);
  if (rec) {
    dp_report_session_free(rec);
    free(rec);
  }
  if (api && api->set_unlock_notify) api->set_unlock_notify(NULL, NULL);
  if (host) {
    dp_host_rumble_stop(host);
    if (!owns_host && !opts->headless) dp_host_set_vsync(host, 1);
    if (!opts->headless) dp_host_set_screensaver(host, 1);
    dp_host_set_lifecycle_hook(host, NULL, NULL);
    dp_host_clear_hud_slot(host, DP_HUD_SLOT_TOAST);
    dp_host_clear_hud_slot(host, DP_HUD_SLOT_PERF);
    dp_host_set_touch_layout_custom(host, info->console_id, NULL);
    apply_host_global_prefs(host, profile, use_profile);
  }
  if (host) (void)dp_host_set_cover(host, NULL);
  free(fx_pixels);
  dp_gpu_frame_buf_free(&gpu_frame_buf);
  dp_game_config_free(game_cfg);
  free(game_cfg);
  free(perf_pixels);
  free(hud_toasts);
  for (int hk = 0; hk < opts->hold_key_count; hk++) {
    if (host) dp_host_inject_key(host, opts->hold_keys[hk], 0);
  }
  for (int hp = 0; hp < opts->hold_pad_count; hp++) {
    if (host) dp_host_inject_pad(host, opts->hold_pads[hp], 0);
  }
  if (sync_game) dp_catalog_sync_game_from_copies(sync_game, copies, use_profile ? profile : NULL);
  free(copies);
  dp_loader_close(&mod);
  if (host) dp_host_clear_audio(host);
  if (owns_host && host) {
    dp_host_close(host);
    *host_inout = NULL;
  }
  return exit_code;
}

static void catalog_host_config_for(
  dp_host *host,
  const launcher_opts *opts,
  const launcher_theme_state *theme,
  dp_host_config *out
) {
  memset(out, 0, sizeof *out);
  out->title = "Dreamports";
  out->screen_width = DP_CATALOG_WIDTH;
  out->screen_height = DP_CATALOG_HEIGHT;
  out->window_scale = opts->window_scale;
  out->integer_scale = opts->integer_scale;
  out->sound_rate = 48000.0;
  out->headless = opts->headless;
  out->headless_win_w = opts->headless_win_w;
  out->headless_win_h = opts->headless_win_h;
  out->native_ui = opts_native_ui(opts, opts->dump_catalog_path != NULL);
  if (out->native_ui && host) {
    int mw = 0, mh = 0;
    dp_host_menu_size(host, &mw, &mh);
    if (mw > 0 && mh > 0) {
      out->screen_width = mw;
      out->screen_height = mh;
    }
  }
  out->clear_rgba = theme ? dp_theme_palette_for(theme->mode)->page : dp_theme_palette_for(DP_THEME_MODE_LIGHT)->page;
}

static void catalog_host_config(const launcher_opts *opts, const launcher_theme_state *theme, dp_host_config *out) {
  catalog_host_config_for(NULL, opts, theme, out);
}

static int run_catalog_game_setup(
  dp_host *host,
  dp_catalog_game *game,
  dp_profile *profile,
  int use_profile,
  const char *store_path,
  dp_controls_store *controls,
  launcher_theme_state *theme,
  const launcher_opts *opts,
  size_t *io_script_pos,
  capture_step *caps,
  int cap_count,
  int *io_cap_pos,
  FILE *setup_dump_file,
  FILE *ctrl_dump_file,
  FILE *viewer_dump_file,
  const dp_frame *underlay,
  int opened_by_key,
  dp_frame *out_last_frame,
  uint32_t **out_last_pixels,
  int *out_window_closed
) {
  if (out_last_frame) memset(out_last_frame, 0, sizeof *out_last_frame);
  if (out_last_pixels) *out_last_pixels = NULL;
  dp_loaded_module mod;
  char err[512];
  if (!dp_loader_open(game->module_path, &mod, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }
  const dp_module_info *info = mod.api->info();
  dp_copies_state *copies = (dp_copies_state *)calloc(1u, sizeof *copies);
  if (!copies) {
    dp_loader_close(&mod);
    return -1;
  }
  dp_copies_init(copies, info, store_path);
  copies->remember = opts->remember_opt;
  (void)dp_copies_load_remembered(copies, err, sizeof err);
  apply_catalog_session_copies(copies, game);
  if (use_profile) dp_profile_apply_extras(profile, copies);

  dp_host_config scfg;
  fill_game_host_config(info, opts, theme, NULL, 48000.0, 1, &scfg);
  if (!dp_host_reconfigure(host, &scfg, err, sizeof err)) {
    free(copies);
    dp_loader_close(&mod);
    return -1;
  }

  int extras_dirty = 0;
  int setup_res = 0;
  int setup_replace = 0;
  int setup_focus = -1;
  int setup_scroll = 0;
  const dp_frame *cur_underlay = underlay;
  for (;;) {
    setup_res = run_setup_screen(
      host, copies, theme, opts->drop_paths, opts->drop_count, opts->ui_keys_script,
      io_script_pos, setup_dump_file, scfg.native_ui, cur_underlay, setup_replace, opened_by_key,
      &setup_focus, &setup_scroll, out_last_frame, out_last_pixels, &extras_dirty, out_window_closed
    );
    cur_underlay = NULL;
    if (use_profile && extras_dirty) {
      dp_profile_capture_extras(profile, copies);
      (void)dp_profile_save_settings(profile, err, sizeof err);
      extras_dirty = 0;
    }
    if ((setup_res == 2 || setup_res == 3) && (!out_window_closed || !*out_window_closed)) {
      int closed = 0;
      int sub_res = 0;
      if (setup_res == 2) {
        sub_res = run_controls_screen(
          host, controls, theme, info->console_id, info->console_name, info->buttons, info->button_count,
          info->game_id, info->title,
          use_profile ? profile->controls_path : NULL, opts,
          io_script_pos, caps, cap_count, io_cap_pos, ctrl_dump_file, NULL, 1, opened_by_key, 0, &closed
        );
      } else {
        sub_res = run_viewer_screen(
          host, info, copies, mod.assets_fn, theme, opts, io_script_pos, viewer_dump_file, NULL, 1, opened_by_key, &closed
        );
      }
      if (closed && out_window_closed) *out_window_closed = 1;
      if (sub_res < 0) {
        setup_res = -1;
        break;
      }
      if (closed) {
        setup_res = 0;
        break;
      }
      fill_game_host_config(info, opts, theme, NULL, 48000.0, 1, &scfg);
      if (!dp_host_reconfigure(host, &scfg, err, sizeof err)) {
        setup_res = -1;
        break;
      }
      setup_replace = 1;
      continue;
    }
    break;
  }
  dp_catalog_sync_game_from_copies(game, copies, use_profile ? profile : NULL);
  free(copies);
  dp_loader_close(&mod);
  return setup_res;
}

static int run_catalog_game_viewer(
  dp_host *host,
  dp_catalog_game *game,
  dp_profile *profile,
  int use_profile,
  const char *store_path,
  launcher_theme_state *theme,
  const launcher_opts *opts,
  size_t *io_script_pos,
  FILE *viewer_dump_file,
  const dp_frame *underlay,
  int opened_by_key,
  int *out_window_closed
) {
  dp_loaded_module mod;
  char err[512];
  if (!dp_loader_open(game->module_path, &mod, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }
  const dp_module_info *info = mod.api->info();
  dp_copies_state *copies = (dp_copies_state *)calloc(1u, sizeof *copies);
  if (!copies) {
    dp_loader_close(&mod);
    return -1;
  }
  dp_copies_init(copies, info, store_path);
  copies->remember = opts->remember_opt;
  (void)dp_copies_load_remembered(copies, err, sizeof err);
  apply_catalog_session_copies(copies, game);
  if (use_profile) dp_profile_apply_extras(profile, copies);

  int vres = run_viewer_screen(
    host, info, copies, mod.assets_fn, theme, opts, io_script_pos, viewer_dump_file, underlay, 0, opened_by_key, out_window_closed
  );
  dp_catalog_sync_game_from_copies(game, copies, use_profile ? profile : NULL);
  free(copies);
  dp_loader_close(&mod);
  return vres;
}

static int run_catalog_game_controls(
  dp_host *host,
  const dp_catalog_game *game,
  dp_profile *profile,
  int use_profile,
  dp_controls_store *controls,
  launcher_theme_state *theme,
  const launcher_opts *opts,
  size_t *io_script_pos,
  capture_step *caps,
  int cap_count,
  int *io_cap_pos,
  FILE *ctrl_dump_file,
  const dp_frame *underlay,
  int opened_by_key,
  int *out_window_closed
) {
  dp_loaded_module mod;
  char err[512];
  if (!dp_loader_open(game->module_path, &mod, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }
  const dp_module_info *info = mod.api->info();
  int cres = run_controls_screen(
    host, controls, theme, info->console_id, info->console_name, info->buttons, info->button_count,
    info->game_id, info->title,
    use_profile ? profile->controls_path : NULL, opts,
    io_script_pos, caps, cap_count, io_cap_pos, ctrl_dump_file, underlay, 0, opened_by_key, 0, out_window_closed
  );
  dp_loader_close(&mod);
  return cres;
}

static int launch_catalog_game(
  dp_host *host,
  dp_catalog_game *game,
  dp_profile *profile,
  dp_profile_auth *auth,
  int use_profile,
  const char *store_path,
  dp_controls_store *controls,
  dp_achievements_store *achievements,
  launcher_theme_state *theme,
  launcher_opts *opts,
  FILE *game_dump_file,
  FILE *game_sound_file,
  dp_report_session **out_last_session,
  int *out_window_closed,
  char *out_err,
  size_t out_err_size,
  size_t *io_script_pos
) {
  launcher_opts *play_opts = (launcher_opts *)malloc(sizeof *play_opts);
  if (!play_opts) {
    record_game_error(out_err, out_err_size, "Out of memory.");
    return 1;
  }
  *play_opts = *opts;
  play_opts->show_setup = 0;
  play_opts->show_controls = 0;
  play_opts->show_achievements = 0;
  int rc = run_game_module(
    game->module_path, play_opts, profile, auth, use_profile, store_path,
    controls, achievements, theme, game, &host, game_dump_file, game_sound_file,
    0, 1, out_last_session, out_window_closed, out_err, out_err_size, io_script_pos
  );
  opts->muted = play_opts->muted;
  opts->volume = play_opts->volume;
  opts->display_scale = play_opts->display_scale;
  opts->integer_scale = play_opts->integer_scale;
  opts->touch_opacity = play_opts->touch_opacity;
  free(play_opts);
  return rc;
}

static void resolve_primary_modules_dir(
  const launcher_opts *opts,
  const dp_profile *profile,
  int use_profile,
  char *out,
  size_t out_sz
) {
  if (opts && opts->modules_dir_count > 0 && opts->modules_dirs[0] && opts->modules_dirs[0][0]) {
    snprintf(out, out_sz, "%s", opts->modules_dirs[0]);
  } else if (use_profile && profile && profile->dir[0]) {
    size_t plen = strlen(profile->dir);
    if (plen + sizeof("/modules") <= out_sz) {
      memcpy(out, profile->dir, plen);
      memcpy(out + plen, "/modules", sizeof("/modules"));
    } else if (out_sz > 0u) {
      out[0] = '\0';
    }
  } else {
    snprintf(out, out_sz, "modules");
  }
}

/*
 * The sources to look for games in, one to a line, in order: those given with --source or --releases-url,
 * else the profile's own list, else its one releases address. The default address, or none, leaves the
 * downloader to try its built-in sources.
 */
static const char *sources_spec(const launcher_opts *opts, const dp_profile *profile, int use_profile) {
  /* the launcher's one thread asks for it, uses it and asks again */
  static char buf[DP_PROFILE_MAX_SOURCES * DP_PROFILE_SOURCE_MAX];
  const size_t buf_size = sizeof buf;
  if (opts->sources_count > 0) return opts->sources_arg;
  if (opts->releases_url_set) return opts->releases_url_arg;
  if (opts->sources_reset) return DP_PROFILE_DEFAULT_RELEASES;
  if (!use_profile || !profile) return DP_PROFILE_DEFAULT_RELEASES;
  const dp_profile_settings *st = &profile->settings;
  if (st->source_count == 0u) return st->releases_url;
  size_t used = 0u;
  buf[0] = '\0';
  for (uint32_t i = 0u; i < st->source_count && i < DP_PROFILE_MAX_SOURCES; i++) {
    int n = snprintf(buf + used, buf_size - used, "%s%s", used ? "\n" : "", st->sources[i]);
    if (n <= 0 || (size_t)n >= buf_size - used) break;
    used += (size_t)n;
  }
  return buf;
}

/* What Get games says once a list is read: how many, where from, and any source passed over on the way. */
static void downloads_ready_note(const dp_download_list *list, const dp_verify_policy *pol, int refreshed,
                                 char *note, size_t note_size) {
  if (list->warning[0]) {
    snprintf(note, note_size, "%.*s", (int)(note_size > 0u ? note_size - 1u : 0u), list->warning);
  } else if (refreshed) {
    if (list->manifest_serial > 0u) {
      snprintf(note, note_size, "Refreshed (%u available, list #%llu)",
               (unsigned)list->count, (unsigned long long)list->manifest_serial);
    } else {
      snprintf(note, note_size, "Refreshed (%u available)", (unsigned)list->count);
    }
  } else if (list->launcher.present && list->launcher.state == DP_DL_STATE_UPDATE) {
    snprintf(note, note_size, "Launcher %s available, %u Dreamport%s ready for %s",
             list->launcher.version, (unsigned)list->count, list->count == 1u ? "" : "s", pol->target_triple);
  } else if (list->skipped_older_sources > 0u) {
    snprintf(note, note_size, "%u signed Dreamport%s ready for %s (skipped %u older mirror%s)",
             (unsigned)list->count, list->count == 1u ? "" : "s", pol->target_triple,
             (unsigned)list->skipped_older_sources, list->skipped_older_sources == 1u ? "" : "s");
  } else {
    snprintf(note, note_size, "%u signed Dreamport%s ready for %s",
             (unsigned)list->count, list->count == 1u ? "" : "s", pol->target_triple);
  }
}

static void downloads_sync_sources_ui(
  dp_downloads_ui *ui,
  const char *active_sources,
  const dp_profile *profile,
  int use_profile
) {
  int using_defaults = 1;
  if (use_profile && profile && profile->settings.source_count > 0u) {
    using_defaults = 0;
  } else if (active_sources && active_sources[0] && strcmp(active_sources, DP_PROFILE_DEFAULT_RELEASES) != 0) {
    using_defaults = 0;
  }
  dp_downloads_ui_set_sources(ui, using_defaults ? DP_DOWNLOADS_DEFAULT_SOURCES : active_sources, using_defaults);
}

static void downloads_rebuild_active_sources(const dp_profile *profile, char *out, size_t out_sz) {
  if (!out || out_sz == 0u) return;
  if (!profile || profile->settings.source_count == 0u) {
    snprintf(out, out_sz, "%s", DP_PROFILE_DEFAULT_RELEASES);
    return;
  }
  size_t used = 0u;
  out[0] = '\0';
  for (uint32_t i = 0u; i < profile->settings.source_count && i < DP_PROFILE_MAX_SOURCES; i++) {
    int n = snprintf(out + used, out_sz - used, "%s%s", used ? "\n" : "", profile->settings.sources[i]);
    if (n <= 0 || (size_t)n >= out_sz - used) break;
    used += (size_t)n;
  }
}

static void downloads_materialize_defaults(dp_profile *profile) {
  if (!profile || profile->settings.source_count > 0u) return;
  for (const char *p = DP_DOWNLOADS_DEFAULT_SOURCES;
       *p && profile->settings.source_count < DP_PROFILE_MAX_SOURCES;) {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    if (len > 0u && len < DP_PROFILE_SOURCE_MAX) {
      char *dst = profile->settings.sources[profile->settings.source_count];
      memcpy(dst, p, len);
      dst[len] = '\0';
      profile->settings.source_count++;
    }
    p = nl ? nl + 1 : p + len;
  }
}

static int downloads_add_source(
  dp_profile *profile,
  int use_profile,
  const char *raw,
  char *active_sources,
  size_t active_sz,
  char *note,
  size_t note_sz
) {
  if (!use_profile || !profile) {
    snprintf(note, note_sz, "Custom sources require a profile folder.");
    return 0;
  }
  if (!raw || !raw[0]) {
    snprintf(note, note_sz, "Type a https://, rad:..., or folder path first.");
    return 0;
  }
  char norm[DP_PROFILE_SOURCE_MAX];
  if (!dp_profile_normalize_source(raw, norm, sizeof norm)) {
    snprintf(note, note_sz, "Use https://..., http://127.0.0.1, rad:..., or a full folder path.");
    return 0;
  }
  downloads_materialize_defaults(profile);
  for (uint32_t i = 0u; i < profile->settings.source_count; i++) {
    if (strcmp(profile->settings.sources[i], norm) == 0) {
      snprintf(note, note_sz, "That source is already in your list.");
      return 0;
    }
  }
  if (profile->settings.source_count >= DP_PROFILE_MAX_SOURCES) {
    snprintf(note, note_sz, "Maximum of %d sources reached.", DP_PROFILE_MAX_SOURCES);
    return 0;
  }
  snprintf(profile->settings.sources[profile->settings.source_count], DP_PROFILE_SOURCE_MAX, "%s", norm);
  profile->settings.source_count++;
  char serr[256];
  if (!dp_profile_save_sources(profile, serr, sizeof serr)) {
    snprintf(note, note_sz, "%s", serr[0] ? serr : "Could not save sources.");
    return 0;
  }
  downloads_rebuild_active_sources(profile, active_sources, active_sz);
  snprintf(note, note_sz, "Added source.");
  return 1;
}

static int downloads_move_source(
  dp_profile *profile,
  int use_profile,
  int idx,
  int delta,
  char *active_sources,
  size_t active_sz,
  char *note,
  size_t note_sz
) {
  if (!use_profile || !profile) {
    snprintf(note, note_sz, "Custom sources require a profile folder.");
    return 0;
  }
  downloads_materialize_defaults(profile);
  int dst = idx + delta;
  if (idx < 0 || dst < 0 || (uint32_t)idx >= profile->settings.source_count ||
      (uint32_t)dst >= profile->settings.source_count) {
    return 0;
  }
  char tmp[DP_PROFILE_SOURCE_MAX];
  memcpy(tmp, profile->settings.sources[idx], sizeof tmp);
  memcpy(profile->settings.sources[idx], profile->settings.sources[dst], sizeof tmp);
  memcpy(profile->settings.sources[dst], tmp, sizeof tmp);
  char serr[256];
  if (!dp_profile_save_sources(profile, serr, sizeof serr)) {
    snprintf(note, note_sz, "%s", serr[0] ? serr : "Could not save sources.");
    return 0;
  }
  downloads_rebuild_active_sources(profile, active_sources, active_sz);
  snprintf(note, note_sz, "Moved source.");
  return 1;
}

static int downloads_remove_source(
  dp_profile *profile,
  int use_profile,
  int idx,
  char *active_sources,
  size_t active_sz,
  char *note,
  size_t note_sz
) {
  if (!use_profile || !profile) {
    snprintf(note, note_sz, "Custom sources require a profile folder.");
    return 0;
  }
  downloads_materialize_defaults(profile);
  if (idx < 0 || (uint32_t)idx >= profile->settings.source_count) return 0;
  for (uint32_t i = (uint32_t)idx; i + 1u < profile->settings.source_count; i++) {
    memcpy(profile->settings.sources[i], profile->settings.sources[i + 1u], DP_PROFILE_SOURCE_MAX);
  }
  profile->settings.source_count--;
  profile->settings.sources[profile->settings.source_count][0] = '\0';
  char serr[256];
  if (!dp_profile_save_sources(profile, serr, sizeof serr)) {
    snprintf(note, note_sz, "%s", serr[0] ? serr : "Could not save sources.");
    return 0;
  }
  downloads_rebuild_active_sources(profile, active_sources, active_sz);
  snprintf(note, note_sz, profile->settings.source_count == 0u ? "Restored built-in sources." : "Removed source.");
  return 1;
}

static int downloads_reset_sources(
  dp_profile *profile,
  int use_profile,
  char *active_sources,
  size_t active_sz,
  char *note,
  size_t note_sz
) {
  if (!use_profile || !profile) {
    snprintf(note, note_sz, "Custom sources require a profile folder.");
    return 0;
  }
  profile->settings.source_count = 0u;
  char serr[256];
  if (!dp_profile_save_sources(profile, serr, sizeof serr)) {
    snprintf(note, note_sz, "%s", serr[0] ? serr : "Could not reset sources.");
    return 0;
  }
  downloads_rebuild_active_sources(profile, active_sources, active_sz);
  snprintf(note, note_sz, "Restored built-in sources.");
  return 1;
}

typedef struct dl_fetch_job {
#ifdef _WIN32
  CRITICAL_SECTION mu;
#else
  pthread_mutex_t mu;
#endif
  volatile int cancel_flag;
  char sources[DP_PROFILE_MAX_SOURCES * DP_PROFILE_SOURCE_MAX];
  char modules_dir[4096];
  char self_exe_path[4096];
  char target_triple[64];
  dp_verify_policy pol;
  dp_download_list list;
  char err[512];
  int is_refresh;
  int ok;
  int done;
  int canceled;
} dl_fetch_job;

static void dl_job_destroy(dl_fetch_job *job) {
  if (!job) return;
#ifdef _WIN32
  DeleteCriticalSection(&job->mu);
#else
  pthread_mutex_destroy(&job->mu);
#endif
  free(job);
}

static void dl_job_lock(dl_fetch_job *job) {
#ifdef _WIN32
  EnterCriticalSection(&job->mu);
#else
  pthread_mutex_lock(&job->mu);
#endif
}

static void dl_job_unlock(dl_fetch_job *job) {
#ifdef _WIN32
  LeaveCriticalSection(&job->mu);
#else
  pthread_mutex_unlock(&job->mu);
#endif
}

static void dl_fetch_run(dl_fetch_job *job) {
  int ok = dp_downloads_fetch_manifest_ex(
    job->sources[0] ? job->sources : NULL, &job->pol, &job->list,
    &job->cancel_flag, NULL, NULL, job->err, sizeof job->err
  );
  if (ok && !job->cancel_flag) {
    dp_downloads_compare_installed(&job->list, job->modules_dir);
    dp_downloads_compare_launcher(&job->list, DP_LAUNCHER_VERSION, job->self_exe_path);
  }
  dl_job_lock(job);
  job->ok = ok;
  job->done = 1;
  int free_here = job->canceled;
  dl_job_unlock(job);
  if (free_here) dl_job_destroy(job);
}

#ifdef _WIN32
static unsigned __stdcall dl_fetch_thread(void *arg) {
  dl_fetch_run((dl_fetch_job *)arg);
  return 0u;
}
#else
static void *dl_fetch_thread(void *arg) {
  dl_fetch_run((dl_fetch_job *)arg);
  return NULL;
}
#endif

static dl_fetch_job *dl_fetch_start(
  const char *sources,
  const char *modules_dir,
  const char *self_exe_path,
  const dp_verify_policy *pol,
  int is_refresh
) {
  dl_fetch_job *job = (dl_fetch_job *)calloc(1u, sizeof *job);
  if (!job) return NULL;
#ifdef _WIN32
  InitializeCriticalSection(&job->mu);
#else
  if (pthread_mutex_init(&job->mu, NULL) != 0) {
    free(job);
    return NULL;
  }
#endif
  if (sources && sources[0]) snprintf(job->sources, sizeof job->sources, "%s", sources);
  if (modules_dir && modules_dir[0]) snprintf(job->modules_dir, sizeof job->modules_dir, "%s", modules_dir);
  if (self_exe_path && self_exe_path[0]) snprintf(job->self_exe_path, sizeof job->self_exe_path, "%s", self_exe_path);
  if (pol) {
    job->pol = *pol;
    if (pol->target_triple && pol->target_triple[0]) {
      snprintf(job->target_triple, sizeof job->target_triple, "%s", pol->target_triple);
      job->pol.target_triple = job->target_triple;
    } else {
      job->pol.target_triple = NULL;
    }
  } else {
    dp_verify_policy_default(&job->pol);
  }
  job->is_refresh = is_refresh ? 1 : 0;

#ifdef _WIN32
  uintptr_t h = _beginthreadex(NULL, 0u, dl_fetch_thread, job, 0u, NULL);
  if (h == 0u) {
    dl_job_destroy(job);
    return NULL;
  }
  CloseHandle((HANDLE)h);
#else
  pthread_t thr;
  if (pthread_create(&thr, NULL, dl_fetch_thread, job) != 0) {
    dl_job_destroy(job);
    return NULL;
  }
  pthread_detach(thr);
#endif
  return job;
}

typedef struct dl_action_job {
  dp_bg_mutex mu;
  volatile int cancel_flag;
  int is_launcher;
  dp_download_item item;
  dp_launcher_release launcher;
  char modules_dir[4096];
  char self_exe_path[4096];
  char target_triple[64];
  dp_verify_policy pol;
  uint64_t prog_done;
  uint64_t prog_total;
  uint64_t started_ns;
  char prog_phase[64];
  char err[512];
  int ok;
  int done;
  int canceled;
} dl_action_job;

static void dl_action_job_destroy(dl_action_job *job) {
  if (!job) return;
  dp_bg_mutex_destroy(&job->mu);
  free(job);
}

static void dl_action_progress_cb(uint64_t done_bytes, uint64_t total_bytes, const char *phase, void *userdata) {
  dl_action_job *job = (dl_action_job *)userdata;
  if (!job) return;
  dp_bg_mutex_lock(&job->mu);
  job->prog_done = done_bytes;
  job->prog_total = total_bytes;
  if (phase && phase[0]) snprintf(job->prog_phase, sizeof job->prog_phase, "%s", phase);
  dp_bg_mutex_unlock(&job->mu);
}

static void dl_action_job_run(void *arg) {
  dl_action_job *job = (dl_action_job *)arg;
  int ok = 0;
  if (job->is_launcher) {
    ok = dp_downloads_update_launcher_ex(
      &job->launcher, job->self_exe_path, DP_LAUNCHER_VERSION, &job->pol,
      &job->cancel_flag, dl_action_progress_cb, job, job->err, sizeof job->err
    );
  } else {
    ok = dp_downloads_install_game_ex(
      &job->item, job->modules_dir, &job->pol,
      &job->cancel_flag, dl_action_progress_cb, job, job->err, sizeof job->err
    );
  }
  dp_bg_mutex_lock(&job->mu);
  job->ok = ok;
  job->done = 1;
  int free_here = job->canceled;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) dl_action_job_destroy(job);
}

static dl_action_job *dl_action_job_start(
  int is_launcher,
  const dp_download_item *item,
  const dp_launcher_release *launcher,
  const char *modules_dir,
  const char *self_exe_path,
  const dp_verify_policy *pol
) {
  dl_action_job *job = (dl_action_job *)calloc(1u, sizeof *job);
  if (!job) return NULL;
  if (!dp_bg_mutex_init(&job->mu)) {
    free(job);
    return NULL;
  }
  job->is_launcher = is_launcher ? 1 : 0;
  job->started_ns = dp_host_now_ns();
  if (item) job->item = *item;
  if (launcher) job->launcher = *launcher;
  if (modules_dir && modules_dir[0]) snprintf(job->modules_dir, sizeof job->modules_dir, "%s", modules_dir);
  if (self_exe_path && self_exe_path[0]) snprintf(job->self_exe_path, sizeof job->self_exe_path, "%s", self_exe_path);
  if (pol) {
    job->pol = *pol;
    if (pol->target_triple && pol->target_triple[0]) {
      snprintf(job->target_triple, sizeof job->target_triple, "%s", pol->target_triple);
      job->pol.target_triple = job->target_triple;
    } else {
      job->pol.target_triple = NULL;
    }
  } else {
    dp_verify_policy_default(&job->pol);
  }
  if (!dp_bg_spawn(dl_action_job_run, job)) {
    dl_action_job_destroy(job);
    return NULL;
  }
  return job;
}

static void dl_action_job_cancel(dl_action_job *job) {
  if (!job) return;
  job->cancel_flag = 1;
  dp_bg_mutex_lock(&job->mu);
  int free_here = job->done;
  if (!free_here) job->canceled = 1;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) dl_action_job_destroy(job);
}

static int run_downloads_screen(
  dp_host *host,
  const char *releases_url,
  const char *modules_dir,
  dp_profile *profile,
  int use_profile,
  launcher_theme_state *theme,
  const launcher_opts *opts,
  size_t *io_script_pos,
  FILE *dump_dl_file,
  const dp_frame *underlay,
  int opened_by_key,
  int *out_installed_any,
  int *out_window_closed
) {
  if (out_installed_any) *out_installed_any = 0;
  if (out_window_closed) *out_window_closed = 0;

  dp_host_config mcfg;
  menu_host_config_for(host, opts, theme, "Get Dreamports", &mcfg);
  char err[512];
  if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }

  size_t active_sz = DP_PROFILE_MAX_SOURCES * DP_PROFILE_SOURCE_MAX;
  char *active_sources = (char *)calloc(1u, active_sz);
  dp_downloads_ui *ui = (dp_downloads_ui *)malloc(sizeof *ui);
  dp_download_list *list = (dp_download_list *)calloc(1u, sizeof *list);
  if (!active_sources || !ui || !list) {
    free(active_sources);
    free(ui);
    free(list);
    return -1;
  }
  snprintf(active_sources, active_sz, "%s",
           (releases_url && releases_url[0]) ? releases_url : DP_PROFILE_DEFAULT_RELEASES);
  dp_downloads_ui_init(ui);
  downloads_sync_sources_ui(ui, active_sources, profile, use_profile);
  theme_state_sync_from_host(theme, host, NULL);
  if (theme) dp_downloads_ui_set_theme(ui, theme->pref, theme->mode);
  if (interactive_keyed_open(opts, opened_by_key)) dp_downloads_ui_set_keyed(ui, 1);

  int animate_view = (underlay && underlay->pixels && views_move(opts, opts_script_active(opts))) ? 1 : 0;
  if (animate_view) {
    dp_downloads_ui_begin_open(ui, underlay->pixels, underlay->width, underlay->height, current_ui_motion());
  }

  const dp_verify_policy *pol = dp_verify_global_policy();
  int async_fetch = (!opts->headless && !opts->ui_keys_script && !opts_script_active(opts)) ? 1 : 0;
  dl_fetch_job *fetch_job = async_fetch ? dl_fetch_start(active_sources, modules_dir, opts->self_exe_path, pol, 0) : NULL;
  dl_action_job *act_job = NULL;
  if (fetch_job) {
    dp_downloads_ui_set_loading(ui, 1);
    dp_downloads_ui_set_note(ui, "Checking release sources...", 0);
  } else {
    if (dp_downloads_fetch_manifest(active_sources, pol, list, err, sizeof err)) {
      dp_downloads_compare_installed(list, modules_dir);
      dp_downloads_compare_launcher(list, DP_LAUNCHER_VERSION, opts->self_exe_path);
      dp_downloads_ui_set_active_source(ui, list->configured_source[0] ? list->configured_source : list->source_url);
      char note[256];
      downloads_ready_note(list, pol, 0, note, sizeof note);
      dp_downloads_ui_set_note(ui, note, list->warning[0] ? 1 : 0);
    } else {
      dp_downloads_ui_set_note(ui, err[0] ? err : "Could not reach release mirror.", 1);
    }
  }

  size_t script_len = opts->ui_keys_script ? strlen(opts->ui_keys_script) : 0u;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  float wheel_rem = 0.0f;
  int result = 0;
  int was_src_editing = 0;
  int sources_dirty = 0;
  int prev_mx = -32000, prev_my = -32000;
  int prev_w = 0, prev_h = 0, prev_pad = -1, prev_imode = -1;
  uint32_t settle_ms = 260u;
  int need_first_draw = 1;

  for (;;) {
    int state_changed = need_first_draw;
    need_first_draw = 0;

    if (fetch_job) {
      dl_job_lock(fetch_job);
      int done = fetch_job->done;
      dl_job_unlock(fetch_job);
      if (done) {
        dp_downloads_ui_set_loading(ui, 0);
        if (fetch_job->cancel_flag) {
          dp_downloads_ui_set_note(ui, "Refresh cancelled.", 0);
        } else if (fetch_job->ok) {
          *list = fetch_job->list;
          dp_downloads_ui_set_active_source(ui, list->configured_source[0] ? list->configured_source : list->source_url);
          char note[256];
          downloads_ready_note(list, pol, fetch_job->is_refresh, note, sizeof note);
          dp_downloads_ui_set_note(ui, note, list->warning[0] ? 1 : 0);
        } else {
          *list = fetch_job->list;
          dp_downloads_ui_set_note(ui, fetch_job->err[0] ? fetch_job->err
                                                         : (fetch_job->is_refresh ? "Refresh failed."
                                                                                  : "Could not reach release mirror."),
                                   1);
        }
        dl_job_destroy(fetch_job);
        fetch_job = NULL;
        state_changed = 1;
      }
    }

    if (act_job) {
      dp_bg_mutex_lock(&act_job->mu);
      int done = act_job->done;
      uint64_t pdone = act_job->prog_done;
      uint64_t ptot = act_job->prog_total;
      char pphase[64];
      snprintf(pphase, sizeof pphase, "%s", act_job->prog_phase);
      dp_bg_mutex_unlock(&act_job->mu);
      if (done) {
        dp_downloads_ui_set_busy(ui, 0, NULL);
        dp_downloads_ui_set_progress(ui, -1, 0u, 0u, 0u, NULL);
        if (act_job->cancel_flag) {
          dp_downloads_ui_set_note(ui, "Download cancelled.", 0);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_CLOSE);
        } else if (act_job->is_launcher) {
          if (act_job->ok) {
            list->launcher.state = DP_DL_STATE_INSTALLED;
            dp_downloads_ui_set_failed(ui, NULL, NULL);
            dp_downloads_ui_set_restart_ready(ui, 1);
            char note[256];
            snprintf(note, sizeof note, "Updated Dreamports Launcher to %s (Ed25519 verified). Click Restart to update.",
                     act_job->launcher.version);
            dp_downloads_ui_set_note(ui, note, 0);
            play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_ON);
          } else {
            const char *msg = act_job->err[0] ? act_job->err : "Launcher update failed.";
            dp_downloads_ui_set_failed(ui, "launcher", msg);
            dp_downloads_ui_set_note(ui, msg, 1);
            play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        } else {
          if (act_job->ok) {
            dp_downloads_compare_installed(list, modules_dir);
            dp_downloads_ui_set_failed(ui, NULL, NULL);
            if (out_installed_any) *out_installed_any = 1;
            char note[256];
            snprintf(note, sizeof note, "Installed %.200s (Ed25519 verified).",
                     act_job->item.title[0] ? act_job->item.title : act_job->item.game_id);
            dp_downloads_ui_set_note(ui, note, 0);
            play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_ON);
          } else {
            const char *msg = act_job->err[0] ? act_job->err : "Signature verification failed.";
            dp_downloads_ui_set_failed(ui, act_job->item.game_id, msg);
            dp_downloads_ui_set_note(ui, msg, 1);
            play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        }
        dl_action_job_destroy(act_job);
        act_job = NULL;
        state_changed = 1;
      } else {
        int pct = (ptot > 0u) ? (int)((pdone * 100u) / ptot) : -1;
        if (pct > 100) pct = 100;
        uint64_t now_ns = dp_host_now_ns();
        uint64_t el_ns = (now_ns > act_job->started_ns) ? (now_ns - act_job->started_ns) : 0ULL;
        uint64_t bps = (el_ns >= 100000000ULL && pdone > 0u)
          ? (uint64_t)((double)pdone * 1000000000.0 / (double)el_ns)
          : 0u;
        dp_downloads_ui_set_progress(ui, pct, pdone, ptot, bps, pphase[0] ? pphase : NULL);
        state_changed = 1;
      }
    }

    if (ui_script_before_poll(host)) {
      result = 0;
      break;
    }
    dp_host_events ev;
    poll_panel(host, &ev, 0);
    if (host_events_active(&ev, &prev_mx, &prev_my)) state_changed = 1;
    theme_state_sync_from_host(theme, host, &ev);
    if (theme) dp_downloads_ui_set_theme(ui, theme->pref, theme->mode);
    dp_ui_input_mode cur_imode = dp_host_input_mode(host);
    int cur_pad = dp_host_gamepad_connected(host);
    if ((int)cur_imode != prev_imode || cur_pad != prev_pad) {
      prev_imode = (int)cur_imode;
      prev_pad = cur_pad;
      state_changed = 1;
    }
    dp_downloads_ui_set_input_mode(ui, cur_imode);
    dp_downloads_ui_set_mouse_down(ui, ev.mouse_down);
    dp_downloads_ui_set_drag_hover(ui, ev.drag_hover);
    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      result = 0;
      break;
    }

    if (ev.dialog_done) {
      state_changed = 1;
      if (ev.dialog_error) {
        const char *derr = dp_host_last_dialog_error(host);
        dp_downloads_ui_set_note(ui, (derr && derr[0]) ? derr : "Could not open folder picker.", 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!ev.dialog_canceled && dp_host_dialog_count(host) > 0) {
        const char *picked = dp_host_dialog_path(host, 0);
        if (picked && picked[0] && ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES) {
          char note[256];
          if (downloads_add_source(profile, use_profile, picked, active_sources, active_sz, note, sizeof note)) {
            downloads_sync_sources_ui(ui, active_sources, profile, use_profile);
            sources_dirty = 1;
            dp_downloads_ui_set_note(ui, note, 0);
            play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_downloads_ui_set_note(ui, note, 1);
            play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        }
      }
      dp_host_clear_dialog(host);
    }

    int ndrops = dp_host_dropped_count(host);
    if (ndrops > 0) {
      state_changed = 1;
      if (ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES) {
        int added_any = 0;
        char note[256];
        note[0] = '\0';
        for (int di = 0; di < ndrops; di++) {
          const char *dp = dp_host_dropped_path(host, di);
          if (dp && dp[0]) {
            if (downloads_add_source(profile, use_profile, dp, active_sources, active_sz, note, sizeof note)) {
              added_any = 1;
            }
          }
        }
        if (added_any) {
          downloads_sync_sources_ui(ui, active_sources, profile, use_profile);
          sources_dirty = 1;
          dp_downloads_ui_set_note(ui, note, 0);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_ON);
        } else if (note[0]) {
          dp_downloads_ui_set_note(ui, note, 1);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      }
      dp_host_clear_drops(host);
    }

    uint32_t keys = ev.ui_keys;
    if (ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES && ui->source_editing) {
      if (ev.text_input[0] || ev.text_backspace) {
        dp_downloads_ui_text_input(ui, ev.text_input, ev.text_backspace);
        keys &= DP_UI_BACK;
      }
    }
    if (script_len > 0u && io_script_pos) {
      if (*io_script_pos < script_len) {
        keys |= parse_script_key(opts->ui_keys_script[(*io_script_pos)++]);
      } else {
        result = 0;
        break;
      }
    }

    if (mcfg.native_ui) {
      int ww = DP_DOWNLOADS_UI_WIDTH, wh = DP_DOWNLOADS_UI_HEIGHT;
      dp_host_menu_size(host, &ww, &wh);
      if (ww != prev_w || wh != prev_h) {
        prev_w = ww;
        prev_h = wh;
        state_changed = 1;
      }
      dp_downloads_ui_set_viewport(ui, ww, wh);
    }
    {
      int wnotches = 0, wpx = 0;
      consume_wheel_y_px(&ev, &wheel_rem, &wnotches, &wpx);
      if (wnotches != 0) (void)dp_downloads_ui_scroll_wheel(ui, list, wnotches);
      if (wpx != 0) (void)dp_downloads_ui_scroll_pixels(ui, list, wpx);
    }
    if (ev.pad_scroll_y != 0) (void)dp_downloads_ui_scroll_pixels(ui, list, scale_pad_scroll_px(ev.pad_scroll_y, dt_ms));
    if (ev.finger.scroll_y != 0) finger_moved(host, &ev, dp_downloads_ui_scroll_pixels(ui, list, ev.finger.scroll_y));

    int idx = -1;
    dp_downloads_action act = dp_downloads_ui_step_input(
      ui, list, keys, ev.mouse_x, ev.mouse_y, ev.mouse_clicked, &idx
    );
    if (act != DP_DOWNLOADS_ACT_NONE) state_changed = 1;
    int ui_snd = dp_downloads_ui_take_sound(ui);
    int now_editing = (ui->view_mode == DP_DOWNLOADS_VIEW_SOURCES && ui->source_editing) ? 1 : 0;
    if (now_editing != was_src_editing) {
      dp_host_set_text_input(host, now_editing);
      was_src_editing = now_editing;
    }

    if (act == DP_DOWNLOADS_ACT_CANCEL) {
      if (act_job) act_job->cancel_flag = 1;
      if (fetch_job) fetch_job->cancel_flag = 1;
      if (act_job || fetch_job) {
        dp_downloads_ui_set_note(ui, "Cancelling...", 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_CLOSE);
      }
    } else if (act == DP_DOWNLOADS_ACT_THEME && theme) {
      char tnote[128];
      theme_state_cycle(theme, host, tnote, sizeof tnote);
      dp_downloads_ui_set_theme(ui, theme->pref, theme->mode);
      dp_downloads_ui_set_note(ui, tnote, 0);
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_TICK);
    } else if (act == DP_DOWNLOADS_ACT_SOUND) {
      toggle_ui_menu_sounds(host, opts);
      dp_downloads_ui_set_note(ui, s_menu_sounds ? "Menu sounds: On" : "Menu sounds: Off", 0);
    } else if (act == DP_DOWNLOADS_ACT_OPEN_SOURCES) {
      downloads_sync_sources_ui(ui, active_sources, profile, use_profile);
      dp_downloads_ui_set_note(ui, "", 0);
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_OPEN);
    } else if (act == DP_DOWNLOADS_ACT_SOURCE_ADD) {
      char note[256];
      if (downloads_add_source(profile, use_profile, ui->source_input, active_sources, active_sz, note, sizeof note)) {
        dp_downloads_ui_clear_source_input(ui);
        downloads_sync_sources_ui(ui, active_sources, profile, use_profile);
        sources_dirty = 1;
        dp_downloads_ui_set_note(ui, note, 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_ON);
      } else {
        dp_downloads_ui_set_note(ui, note, 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
      }
    } else if (act == DP_DOWNLOADS_ACT_SOURCE_BROWSE_FOLDER) {
      if (dp_host_open_folder_dialog(host, 1)) {
        dp_downloads_ui_set_note(ui, "Choose a release folder...", 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        dp_downloads_ui_set_note(ui, "Type a folder path above or drop a folder onto the window.", 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
      }
    } else if (act == DP_DOWNLOADS_ACT_SOURCE_MOVE_UP) {
      char note[256];
      if (downloads_move_source(profile, use_profile, idx, -1, active_sources, active_sz, note, sizeof note)) {
        downloads_sync_sources_ui(ui, active_sources, profile, use_profile);
        if (ui->source_selected > 0) ui->source_selected--;
        sources_dirty = 1;
        dp_downloads_ui_set_note(ui, note, 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EDGE);
      }
    } else if (act == DP_DOWNLOADS_ACT_SOURCE_MOVE_DOWN) {
      char note[256];
      if (downloads_move_source(profile, use_profile, idx, 1, active_sources, active_sz, note, sizeof note)) {
        downloads_sync_sources_ui(ui, active_sources, profile, use_profile);
        if (ui->source_selected + 1 < ui->source_count) ui->source_selected++;
        sources_dirty = 1;
        dp_downloads_ui_set_note(ui, note, 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EDGE);
      }
    } else if (act == DP_DOWNLOADS_ACT_SOURCE_REMOVE) {
      char note[256];
      if (downloads_remove_source(profile, use_profile, idx, active_sources, active_sz, note, sizeof note)) {
        downloads_sync_sources_ui(ui, active_sources, profile, use_profile);
        sources_dirty = 1;
        dp_downloads_ui_set_note(ui, note, 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        dp_downloads_ui_set_note(ui, note, 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
      }
    } else if (act == DP_DOWNLOADS_ACT_SOURCE_RESET) {
      char note[256];
      if (downloads_reset_sources(profile, use_profile, active_sources, active_sz, note, sizeof note)) {
        downloads_sync_sources_ui(ui, active_sources, profile, use_profile);
        ui->source_selected = -2;
        sources_dirty = 1;
        dp_downloads_ui_set_note(ui, note, 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        dp_downloads_ui_set_note(ui, note, 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
      }
    } else if (act == DP_DOWNLOADS_ACT_CLOSE_SOURCES) {
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_CLOSE);
      if (sources_dirty && !fetch_job && !act_job) {
        sources_dirty = 0;
        fetch_job = async_fetch ? dl_fetch_start(active_sources, modules_dir, opts->self_exe_path, pol, 1) : NULL;
        if (fetch_job) {
          list->count = 0u;
          memset(&list->launcher, 0, sizeof list->launcher);
          dp_downloads_ui_set_loading(ui, 1);
          dp_downloads_ui_set_note(ui, "Refreshing release sources...", 0);
        } else if (dp_downloads_fetch_manifest(active_sources, pol, list, err, sizeof err)) {
          dp_downloads_compare_installed(list, modules_dir);
          dp_downloads_compare_launcher(list, DP_LAUNCHER_VERSION, opts->self_exe_path);
          dp_downloads_ui_set_active_source(ui, list->configured_source[0] ? list->configured_source : list->source_url);
          char note[256];
          downloads_ready_note(list, pol, 1, note, sizeof note);
          dp_downloads_ui_set_note(ui, note, list->warning[0] ? 1 : 0);
        } else {
          list->count = 0u;
          memset(&list->launcher, 0, sizeof list->launcher);
          dp_downloads_ui_set_note(ui, err[0] ? err : "Refresh failed.", 1);
        }
      } else {
        dp_downloads_ui_set_note(ui, "", 0);
      }
    } else if (act == DP_DOWNLOADS_ACT_REFRESH) {
      if (!fetch_job && !act_job) {
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
        fetch_job = async_fetch ? dl_fetch_start(active_sources, modules_dir, opts->self_exe_path, pol, 1) : NULL;
        if (fetch_job) {
          list->count = 0u;
          memset(&list->launcher, 0, sizeof list->launcher);
          dp_downloads_ui_set_loading(ui, 1);
          dp_downloads_ui_set_note(ui, "Refreshing release sources...", 0);
        } else if (dp_downloads_fetch_manifest(active_sources, pol, list, err, sizeof err)) {
          dp_downloads_compare_installed(list, modules_dir);
          dp_downloads_compare_launcher(list, DP_LAUNCHER_VERSION, opts->self_exe_path);
          dp_downloads_ui_set_active_source(ui, list->configured_source[0] ? list->configured_source : list->source_url);
          char note[256];
          downloads_ready_note(list, pol, 1, note, sizeof note);
          dp_downloads_ui_set_note(ui, note, list->warning[0] ? 1 : 0);
        } else {
          dp_downloads_ui_set_note(ui, err[0] ? err : "Refresh failed.", 1);
        }
      }
    } else if (act == DP_DOWNLOADS_ACT_UPDATE_LAUNCHER && !fetch_job && !act_job && list->launcher.present) {
      if (list->launcher.state == DP_DL_STATE_INSTALLED) {
        dp_downloads_ui_set_note(ui, "Dreamports Launcher is already up to date.", 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
      } else if (async_fetch) {
        act_job = dl_action_job_start(1, NULL, &list->launcher, modules_dir, opts->self_exe_path, pol);
        if (act_job) {
          dp_downloads_ui_set_failed(ui, NULL, NULL);
          dp_downloads_ui_set_busy(ui, 1, "Updating launcher");
          dp_downloads_ui_set_progress(ui, -1, 0u, 0u, 0u, "Downloading");
          dp_downloads_ui_set_note(ui, "Downloading signed launcher update...", 0);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
        } else {
          dp_downloads_ui_set_note(ui, "Could not start launcher update.", 1);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      } else if (dp_downloads_update_launcher(&list->launcher, opts->self_exe_path, DP_LAUNCHER_VERSION,
                                              pol, err, sizeof err)) {
        list->launcher.state = DP_DL_STATE_INSTALLED;
        dp_downloads_ui_set_restart_ready(ui, 1);
        char note[256];
        snprintf(note, sizeof note, "Updated Dreamports Launcher to %s (Ed25519 verified). Click Restart to update.",
                 list->launcher.version);
        dp_downloads_ui_set_note(ui, note, 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_ON);
      } else {
        dp_downloads_ui_set_note(ui, err[0] ? err : "Launcher update failed.", 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
      }
    } else if (act == DP_DOWNLOADS_ACT_RELAUNCH) {
      flush_settings_save(1);
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_OPEN);
      if (s_saved_argc > 0 && s_saved_argv && dp_downloads_relaunch_self(s_saved_argc, s_saved_argv)) {
        if (out_window_closed) *out_window_closed = 1;
        result = 0;
        break;
      }
      dp_downloads_ui_set_note(ui, "Could not restart automatically. Reopen Dreamports to finish updating.", 1);
      play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
    } else if (act == DP_DOWNLOADS_ACT_INSTALL && !fetch_job && !act_job && idx >= 0 && (uint32_t)idx < list->count) {
      if (async_fetch) {
        act_job = dl_action_job_start(0, &list->items[idx], NULL, modules_dir, opts->self_exe_path, pol);
        if (act_job) {
          char blbl[64];
          snprintf(blbl, sizeof blbl, "Installing %.48s",
                   list->items[idx].title[0] ? list->items[idx].title : list->items[idx].game_id);
          dp_downloads_ui_set_failed(ui, NULL, NULL);
          dp_downloads_ui_set_busy(ui, 1, blbl);
          dp_downloads_ui_set_progress(ui, -1, 0u, 0u, 0u, "Downloading");
          dp_downloads_ui_set_note(ui, "Downloading and verifying Ed25519 signature...", 0);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_TICK);
        } else {
          dp_downloads_ui_set_note(ui, "Could not start download.", 1);
          play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      } else if (dp_downloads_install_game(&list->items[idx], modules_dir, pol, err, sizeof err)) {
        dp_downloads_compare_installed(list, modules_dir);
        if (out_installed_any) *out_installed_any = 1;
        char note[256];
        snprintf(note, sizeof note, "Installed %.200s (Ed25519 verified).",
                 list->items[idx].title[0] ? list->items[idx].title : list->items[idx].game_id);
        dp_downloads_ui_set_note(ui, note, 0);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_ON);
      } else {
        dp_downloads_ui_set_note(ui, err[0] ? err : "Signature verification failed.", 1);
        play_ui_sound(host, s_menu_sounds, opts, DP_UI_SND_EMPTY);
      }
    } else if (act == DP_DOWNLOADS_ACT_BACK) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd >= 0 ? ui_snd : DP_UI_SND_CLOSE);
      if (animate_view) dp_downloads_ui_begin_close(ui, current_ui_motion());
    } else if (ui_snd >= 0) {
      play_ui_sound(host, s_menu_sounds, opts, ui_snd);
    }

    if (state_changed) settle_ms = 260u;
    int can_idle = (async_fetch && !dump_dl_file && !fetch_job && !act_job && settle_ms == 0u &&
                    !dp_downloads_ui_is_animating(ui) && !ev.mouse_down && !ev.finger.down &&
                    act == DP_DOWNLOADS_ACT_NONE) ? 1 : 0;
    if (can_idle) {
      (void)dp_host_wait_event_timeout(host, 250);
      last_frame_ns = dp_host_now_ns();
      dt_ms = 16u;
      continue;
    }

    uint32_t tick_dt = (opts->headless || opts->ui_keys_script) ? 16u : dt_ms;
    dp_downloads_ui_tick(ui, tick_dt);
    dp_downloads_ui_set_bar(ui, s_logo_pose, s_logo_colour, s_menu_sounds, cur_pad);
    dp_frame frame;
    dp_downloads_ui_render(ui, list, pol->target_triple, &frame);
    if (!ui_present(host, &frame, tick_dt)) {
      result = -1;
      break;
    }
    if (dump_dl_file) write_frame_pixels(dump_dl_file, host, &frame);
    if (settle_ms > tick_dt) settle_ms -= tick_dt;
    else settle_ms = 0u;

    if ((!animate_view && act == DP_DOWNLOADS_ACT_BACK) || dp_downloads_ui_close_done(ui)) {
      result = 0;
      break;
    }
    if (!opts_script_active(opts)) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  if (was_src_editing) dp_host_set_text_input(host, 0);
  dl_action_job_cancel(act_job);
  if (fetch_job) {
    fetch_job->cancel_flag = 1;
    dl_job_lock(fetch_job);
    int free_here = fetch_job->done;
    if (!free_here) fetch_job->canceled = 1;
    dl_job_unlock(fetch_job);
    if (free_here) dl_job_destroy(fetch_job);
  }
  free(active_sources);
  free(list);
  dp_downloads_ui_free(ui);
  free(ui);
  return result;
}

static int run_about_screen(
  dp_host *host,
  launcher_opts *opts,
  dp_profile *profile,
  int use_profile,
  launcher_theme_state *theme,
  size_t *io_script_pos,
  FILE *dump_about_file,
  const dp_frame *underlay,
  const uint32_t *bare_underlay,
  dp_about_section initial_sec,
  int opened_by_key,
  int *out_open_profile,
  int *out_window_closed
) {
  if (out_open_profile) *out_open_profile = 0;
  if (out_window_closed) *out_window_closed = 0;

  dp_host_config mcfg;
  menu_host_config_for(host, opts, theme, "About - Dreamports", &mcfg);
  char err[512];
  if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }

  dp_about_ui *ui = (dp_about_ui *)malloc(sizeof *ui);
  if (!ui) return -1;
  dp_about_ui_init(ui);
  theme_state_sync_from_host(theme, host, NULL);
  if (theme) dp_about_ui_set_theme(ui, theme->pref, theme->mode);
  if (initial_sec != DP_ABOUT_SEC_DREAMPORT) dp_about_ui_jump_section(ui, initial_sec);

  settings_look_state look;
  settings_look_sync(&look, profile, use_profile);
  dp_about_ui_set_motion(ui, look.motion);
  if (interactive_keyed_open(opts, opened_by_key)) dp_about_ui_set_keyed(ui, 1);
  int animate_view = (underlay && underlay->pixels && views_move(opts, opts_script_active(opts))) ? 1 : 0;
  if (animate_view) {
    dp_about_ui_begin_open(ui, underlay->pixels, underlay->width, underlay->height, look.motion);
    if (bare_underlay) dp_about_ui_set_bare_underlay(ui, bare_underlay, underlay->width, underlay->height);
  }

  size_t script_len = opts->ui_keys_script ? strlen(opts->ui_keys_script) : 0u;
  int interactive = (!opts->headless && !opts_script_active(opts)) ? 1 : 0;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  float wheel_rem = 0.0f;
  int prev_mx = -32000, prev_my = -32000;
  int prev_w = 0, prev_h = 0, prev_pad = -1, prev_imode = -1;
  uint32_t settle_ms = 260u;
  int need_first_draw = 1;
  int result = 0;

  for (;;) {
    int state_changed = need_first_draw;
    need_first_draw = 0;

    if (ui_script_before_poll(host)) {
      result = 0;
      break;
    }
    dp_host_events ev;
    poll_panel(host, &ev, 0);
    if (host_events_active(&ev, &prev_mx, &prev_my)) state_changed = 1;
    theme_state_sync_from_host(theme, host, &ev);
    if (theme) dp_about_ui_set_theme(ui, theme->pref, theme->mode);
    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      result = 0;
      break;
    }

    int ww = 0, wh = 0;
    dp_host_menu_size(host, &ww, &wh);
    if (mcfg.native_ui && ww > 0 && wh > 0) {
      if (ww != prev_w || wh != prev_h) {
        prev_w = ww;
        prev_h = wh;
        state_changed = 1;
      }
      dp_about_ui_set_viewport(ui, ww, wh);
    }
    dp_ui_input_mode cur_imode = dp_host_input_mode(host);
    int cur_pad = dp_host_gamepad_connected(host);
    if ((int)cur_imode != prev_imode || cur_pad != prev_pad) {
      prev_imode = (int)cur_imode;
      prev_pad = cur_pad;
      state_changed = 1;
    }
    dp_about_ui_set_input_mode(ui, cur_imode);
    dp_about_ui_set_mouse_down(ui, ev.mouse_down);
    dp_about_ui_set_bar(ui, look.pose, look.colour, look.menu_sounds, cur_pad);

    uint32_t ui_keys = ev.ui_keys;
    if (opts->ui_keys_script && io_script_pos && *io_script_pos < script_len) {
      ui_keys |= parse_script_key(opts->ui_keys_script[(*io_script_pos)++]);
    } else if (opts->ui_keys_script && io_script_pos && *io_script_pos >= script_len) {
      ui_keys |= DP_UI_BACK;
    }

    {
      int wnotches = 0, wpx = 0;
      consume_wheel_y_px(&ev, &wheel_rem, &wnotches, &wpx);
      if (wnotches != 0) (void)dp_about_ui_scroll_wheel(ui, wnotches);
      if (wpx != 0) (void)dp_about_ui_scroll_pixels(ui, wpx);
    }
    if (ev.wheel_x_px != 0.0f) (void)dp_about_ui_scroll_wheel_x(ui, ev.wheel_x_px);
    if (ev.pad_scroll_y != 0) (void)dp_about_ui_scroll_pixels(ui, scale_pad_scroll_px(ev.pad_scroll_y, dt_ms));
    if (ev.finger.scroll_y != 0) finger_moved(host, &ev, dp_about_ui_scroll_pixels(ui, ev.finger.scroll_y));

    int act = dp_about_ui_step_input(ui, ui_keys, ev.mouse_x, ev.mouse_y, ev.mouse_clicked);
    if (act != DP_ABOUT_ACT_NONE) state_changed = 1;
    int ui_snd = dp_about_ui_last_sound(ui);
    if (act != DP_ABOUT_ACT_TOGGLE_SOUND && ui_snd >= 0) {
      play_ui_sound(host, look.menu_sounds, opts, ui_snd);
    }

    if (act == DP_ABOUT_ACT_THEME && theme) {
      theme_state_cycle(theme, host, NULL, 0u);
      dp_about_ui_set_theme(ui, theme->pref, theme->mode);
      if (ui_snd < 0) play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_ABOUT_ACT_TOGGLE_SOUND) {
      if (look.menu_sounds) {
        play_ui_sound(host, 1, opts, DP_UI_SND_OFF);
        look.menu_sounds = 0;
      } else {
        look.menu_sounds = 1;
        play_ui_sound(host, 1, opts, DP_UI_SND_ON);
      }
      s_menu_sounds = look.menu_sounds;
      if (use_profile && profile) {
        profile->settings.menu_sounds = look.menu_sounds;
        schedule_settings_save(profile, 1);
      }
    } else if (act == DP_ABOUT_ACT_OPEN_URL && ui->open_url[0]) {
      if (!opts->headless) (void)dp_host_open_url(host, ui->open_url);
      ui->open_url[0] = '\0';
    } else if (act == DP_ABOUT_ACT_OPEN_PROFILE) {
      if (ui_snd < 0) play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      if (out_open_profile) *out_open_profile = 1;
      result = 0;
      break;
    } else if (act == DP_ABOUT_ACT_BACK) {
      if (animate_view) dp_about_ui_begin_close(ui, look.motion);
    }

    if (state_changed) settle_ms = 260u;
    int can_idle = (interactive && !dump_about_file && settle_ms == 0u &&
                    !dp_about_ui_is_animating(ui) && !ev.mouse_down && !ev.finger.down &&
                    act == DP_ABOUT_ACT_NONE) ? 1 : 0;
    if (can_idle) {
      (void)dp_host_wait_event_timeout(host, 250);
      last_frame_ns = dp_host_now_ns();
      dt_ms = 16u;
      continue;
    }

    uint32_t tick_dt = (opts->headless || opts_script_active(opts)) ? 16u : dt_ms;
    dp_about_ui_tick(ui, tick_dt);

    dp_frame frame;
    dp_about_ui_render(ui, &frame);
    if (!ui_present(host, &frame, tick_dt)) {
      result = -1;
      break;
    }
    if (dump_about_file) write_frame_pixels(dump_about_file, host, &frame);
    if (act != DP_ABOUT_ACT_BACK && act != DP_ABOUT_ACT_OPEN_PROFILE) {
      emit_ui_trace(host, theme, "about", NULL, NULL, ui);
    }
    if (settle_ms > tick_dt) settle_ms -= tick_dt;
    else settle_ms = 0u;

    if ((!animate_view && act == DP_ABOUT_ACT_BACK) || dp_about_ui_close_done(ui)) {
      if (animate_view && ui->bare_pixels) labels_going_back(ui->labels_from, ui->view_ms, ui->anim_motion);
      result = 0;
      break;
    }
    if (!opts_script_active(opts)) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  dp_about_ui_free(ui);
  free(ui);
  return result;
}

static void fetch_player_profile_net(
  const char *server_url,
  const char *handle,
  int headless,
  dp_player_view *out
) {
  memset(out, 0, sizeof *out);
  if (!handle || !handle[0]) {
    snprintf(out->status, sizeof out->status, "Enter a player name to view their public profile.");
    return;
  }
  snprintf(out->name, sizeof out->name, "%.63s", handle);
  const char *srv = (server_url && server_url[0]) ? server_url : DP_PROFILE_DEFAULT_SERVER;
  char enc[128];
  if (!dp_net_url_encode(handle, enc, sizeof enc)) {
    snprintf(out->status, sizeof out->status, "That player name isn't valid.");
    out->status_is_error = 1;
    return;
  }
  snprintf(out->web_url, sizeof out->web_url, "%.110s/players/%.120s/", srv, enc);
  if (headless) {
    snprintf(out->status, sizeof out->status, "Offline mode: open %.190s in a browser to view this profile.", out->web_url);
    return;
  }

  char path[192];
  snprintf(path, sizeof path, "/api/players/%s", enc);
  dp_http_req req;
  memset(&req, 0, sizeof req);
  req.method = "GET";
  req.server_url = srv;
  req.path_query = path;
  req.timeout_ms = 4000;
  req.max_redirects = 2;

  dp_http_res res;
  memset(&res, 0, sizeof res);
  char err[256];
  if (!dp_http_request(&req, &res, err, sizeof err)) {
    snprintf(out->status, sizeof out->status, "The site couldn't be reached. Check your connection and try again.");
    out->status_is_error = 1;
    return;
  }
  if (res.status_code == 404) {
    snprintf(out->status, sizeof out->status, "No public profile with that name.");
    dp_http_res_free(&res);
    return;
  }
  if (res.status_code != 200 || !res.body) {
    snprintf(out->status, sizeof out->status, "Could not load this profile (HTTP %d).", res.status_code);
    out->status_is_error = 1;
    dp_http_res_free(&res);
    return;
  }

  /* Parse lightweight JSON fields: "since": <ms>, and "achievements": { "<game>": { "<id>": <ms> } } */
  const char *sp = strstr(res.body, "\"since\"");
  if (sp) {
    sp = strchr(sp, ':');
    if (sp) {
      long long ms = strtoll(sp + 1, NULL, 10);
      if (ms > 0) {
        static const char *const MON[12] = {
          "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
        };
        int64_t z = ((int64_t)ms / 86400000LL) + 719468LL;
        int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
        unsigned doe = (unsigned)(z - era * 146097LL);
        unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
        int64_t y = (int64_t)yoe + era * 400LL;
        unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
        unsigned mp = (5u * doy + 2u) / 153u;
        unsigned d = doy - (153u * mp + 2u) / 5u + 1u;
        unsigned m = mp < 10u ? mp + 3u : mp - 9u;
        if (m <= 2u) y += 1LL;
        snprintf(out->since, sizeof out->since, "Joined %u %s %lld", d, MON[(m - 1u) % 12u], (long long)y);
      }
    }
  }
  const char *ap = strstr(res.body, "\"achievements\"");
  if (ap) ap = strchr(ap, '{');
  if (ap) {
    const char *p = ap + 1;
    while (*p && out->game_count < DP_PLAYER_MAX_GAMES) {
      while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',')) p++;
      if (*p == '}' || !*p) break;
      if (*p != '"') break;
      p++;
      const char *gs = p;
      while (*p && *p != '"') p++;
      size_t gl = (size_t)(p - gs);
      if (*p == '"') p++;
      while (*p && *p != '{') p++;
      if (*p != '{') break;
      p++;
      dp_player_game_block *gb = &out->games[out->game_count];
      memset(gb, 0, sizeof *gb);
      if (gl >= sizeof(gb->game_id)) gl = sizeof(gb->game_id) - 1u;
      memcpy(gb->game_id, gs, gl);
      gb->game_id[gl] = '\0';
      memcpy(gb->title, gb->game_id, gl + 1u);
      while (*p && *p != '}') {
        while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',')) p++;
        if (*p == '}' || !*p) break;
        if (*p != '"') { p++; continue; }
        p++;
        const char *as = p;
        while (*p && *p != '"') p++;
        size_t al = (size_t)(p - as);
        if (*p == '"') p++;
        while (*p && *p != ':') p++;
        if (*p == ':') p++;
        int64_t ts = (int64_t)strtoll(p, (char **)&p, 10);
        if (gb->earned_count < DP_PLAYER_MAX_ACHS) {
          dp_player_ach_item *it = &gb->items[gb->earned_count++];
          memset(it, 0, sizeof *it);
          char aid[64];
          if (al >= sizeof(aid)) al = sizeof(aid) - 1u;
          memcpy(aid, as, al);
          aid[al] = '\0';
          snprintf(it->title, sizeof it->title, "%s", aid);
          it->earned_ms = ts;
        }
      }
      if (*p == '}') p++;
      if (gb->earned_count > 0u) out->game_count++;
    }
  }
  if (out->game_count == 0u) {
    snprintf(out->status, sizeof out->status, "No achievements earned yet.");
  }
  dp_http_res_free(&res);
}

static void enrich_player_profile_from_catalog(const dp_catalog *cat, dp_player_view *out) {
  if (!cat || !out) return;
  for (uint32_t gi = 0u; gi < out->game_count; gi++) {
    dp_player_game_block *gb = &out->games[gi];
    const dp_catalog_game *cg = NULL;
    for (uint32_t ci = 0u; ci < cat->count; ci++) {
      if (strcmp(cat->games[ci].game_id, gb->game_id) == 0) {
        cg = &cat->games[ci];
        snprintf(gb->title, sizeof gb->title, "%.127s", cg->title);
        gb->total_count = cg->achievement_count;
        break;
      }
    }
    if (!cg || !cg->achievements) continue;
    for (uint32_t ai = 0u; ai < gb->earned_count; ai++) {
      dp_player_ach_item *it = &gb->items[ai];
      for (uint32_t k = 0u; k < cg->achievement_count; k++) {
        if (strcmp(cg->achievements[k].id, it->title) == 0) {
          snprintf(it->title, sizeof it->title, "%.95s", cg->achievements[k].title);
          snprintf(it->description, sizeof it->description, "%.159s", cg->achievements[k].description);
          break;
        }
      }
    }
  }
}

static void fetch_player_profile(
  const char *server_url,
  const char *handle,
  const dp_catalog *cat,
  int headless,
  dp_player_view *out
) {
  fetch_player_profile_net(server_url, handle, headless, out);
  enrich_player_profile_from_catalog(cat, out);
}

typedef struct player_fetch_job {
  dp_bg_mutex mu;
  char server_url[256];
  char handle[64];
  dp_player_view result;
  int done;
  int canceled;
} player_fetch_job;

static void player_fetch_job_destroy(player_fetch_job *job) {
  if (!job) return;
  dp_bg_mutex_destroy(&job->mu);
  free(job);
}

static void player_fetch_job_run(void *arg) {
  player_fetch_job *job = (player_fetch_job *)arg;
  fetch_player_profile_net(job->server_url, job->handle, 0, &job->result);
  dp_bg_mutex_lock(&job->mu);
  job->done = 1;
  int free_here = job->canceled;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) player_fetch_job_destroy(job);
}

static player_fetch_job *player_fetch_job_start(const char *server_url, const char *handle) {
  player_fetch_job *job = (player_fetch_job *)calloc(1u, sizeof *job);
  if (!job) return NULL;
  if (!dp_bg_mutex_init(&job->mu)) {
    free(job);
    return NULL;
  }
  snprintf(job->server_url, sizeof job->server_url, "%s",
           (server_url && server_url[0]) ? server_url : DP_PROFILE_DEFAULT_SERVER);
  snprintf(job->handle, sizeof job->handle, "%.63s", handle ? handle : "");
  if (!dp_bg_spawn(player_fetch_job_run, job)) {
    player_fetch_job_destroy(job);
    return NULL;
  }
  return job;
}

static void player_fetch_job_cancel(player_fetch_job *job) {
  if (!job) return;
  dp_bg_mutex_lock(&job->mu);
  int free_here = job->done;
  if (!free_here) job->canceled = 1;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) player_fetch_job_destroy(job);
}

static void fill_profile_view(
  dp_host *host,
  const dp_profile *profile,
  const dp_profile_auth *auth,
  int use_profile,
  archive_stats_cache *stats_cache,
  const settings_look_state *look,
  const dp_sync_flow *flow,
  const dp_catalog *cat,
  int drag_hover,
  dp_profile_view *view
) {
  memset(view, 0, sizeof *view);
  view->menu_sounds = look->menu_sounds;
  view->pad_connected = dp_host_gamepad_connected(host);
  view->input_mode = dp_host_input_mode(host);
  view->logo_pose = look->pose;
  view->logo_colour = look->colour;
  view->drag_hover = drag_hover;
  view->catalog = cat;
  if (use_profile && profile) {
    cached_profile_archive_stats(profile, stats_cache, &view->save_count, &view->achievement_count);
    view->sync_enabled = profile->settings.sync_enabled;
    view->server_url = profile->settings.server_url;
    view->signed_in = dp_sync_is_signed_in_for_server(auth, profile->settings.server_url);
    view->player_name = view->signed_in ? auth->player_name : "";
  }
  if (flow) {
    view->flow_kind = (int)flow->kind;
    view->flow_code = flow->user_code;
    view->flow_url = flow->open_url;
  }
}

static void refresh_profile_saves(
  dp_profile_ui *ui,
  const dp_profile *profile,
  int use_profile,
  const dp_catalog *cat
) {
  if (!ui) return;
  if (!use_profile || !profile) {
    dp_profile_ui_set_saves(ui, NULL, 0u);
    return;
  }
  dp_save_entry *entries = NULL;
  uint32_t count = 0u;
  char serr[256];
  if (!dp_profile_list_saves(profile, &entries, &count, serr, sizeof serr) || count == 0u) {
    free(entries);
    dp_profile_ui_set_saves(ui, NULL, 0u);
    return;
  }
  dp_profile_save_item *items = (dp_profile_save_item *)calloc(count, sizeof *items);
  if (!items) {
    free(entries);
    return;
  }
  for (uint32_t i = 0u; i < count; i++) {
    snprintf(items[i].game_id, sizeof items[i].game_id, "%s", entries[i].game_id);
    const char *title = entries[i].game_id;
    if (cat) {
      for (uint32_t gi = 0u; gi < cat->count; gi++) {
        if (strcmp(cat->games[gi].game_id, entries[i].game_id) == 0 && cat->games[gi].title[0]) {
          title = cat->games[gi].title;
          break;
        }
      }
    }
    snprintf(items[i].title, sizeof items[i].title, "%s", title);
    items[i].sav_bytes = entries[i].sav_bytes;
    items[i].sav_mtime_ms = (entries[i].sav_mtime > 0 && entries[i].sav_mtime < 100000000000LL)
      ? (entries[i].sav_mtime * 1000LL) : entries[i].sav_mtime;
    items[i].bak_count = entries[i].bak_count;
    items[i].latest_bak_mtime_ms = (entries[i].latest_bak_mtime > 0 && entries[i].latest_bak_mtime < 100000000000LL)
      ? (entries[i].latest_bak_mtime * 1000LL) : entries[i].latest_bak_mtime;
    items[i].latest_bak_bytes = entries[i].latest_bak_bytes;
  }
  dp_profile_ui_set_saves(ui, items, count);
  free(items);
  free(entries);
}

static void refresh_profile_playtimes(
  dp_profile_ui *ui,
  const dp_profile *profile,
  int use_profile
) {
  if (!ui) return;
  if (!use_profile || !profile) {
    dp_profile_ui_set_playtimes(ui, NULL, 0u);
    return;
  }
  dp_history_store hist;
  dp_history_store_init(&hist);
  char herr[256];
  if (dp_profile_load_history(profile, &hist, herr, sizeof herr) && hist.count > 0u) {
    dp_profile_playtime_item *items = (dp_profile_playtime_item *)calloc(hist.count, sizeof *items);
    if (items) {
      for (uint32_t i = 0u; i < hist.count; i++) {
        snprintf(items[i].game_id, sizeof items[i].game_id, "%s", hist.entries[i].game_id);
        items[i].play_time_sec = hist.entries[i].play_time_sec;
      }
      dp_profile_ui_set_playtimes(ui, items, hist.count);
      free(items);
    }
  } else {
    dp_profile_ui_set_playtimes(ui, NULL, 0u);
  }
  dp_history_store_free(&hist);
}

static int run_profile_screen(
  dp_host *host,
  launcher_opts *opts,
  dp_profile *profile,
  dp_profile_auth *auth,
  int use_profile,
  dp_controls_store *controls,
  dp_achievements_store *achievements,
  const char *ach_store_path,
  dp_catalog *cat,
  launcher_theme_state *theme,
  size_t *io_script_pos,
  FILE *dump_profile_file,
  FILE *dump_ach_file,
  FILE *dump_dl_file,
  const dp_frame *underlay,
  const uint32_t *bare_underlay,
  int replace,
  dp_catalog_ui *labels_ui,
  const char *initial_player,
  int opened_by_key,
  int *out_installed_any,
  int *out_window_closed
) {
  if (out_installed_any) *out_installed_any = 0;
  if (out_window_closed) *out_window_closed = 0;

  dp_host_config mcfg;
  menu_host_config_for(host, opts, theme, initial_player ? "Player - Dreamports" : "Profile - Dreamports", &mcfg);
  char err[512];
  if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    return -1;
  }

  dp_profile_ui *ui = (dp_profile_ui *)malloc(sizeof *ui);
  dp_sync_flow *flow = (dp_sync_flow *)calloc(1u, sizeof *flow);
  dp_player_view *pview = (dp_player_view *)calloc(1u, sizeof *pview);
  if (!ui || !flow || !pview) {
    free(ui);
    free(flow);
    free(pview);
    return -1;
  }
  dp_profile_ui_init(ui);
  refresh_profile_saves(ui, profile, use_profile, cat);
  refresh_profile_playtimes(ui, profile, use_profile);
  theme_state_sync_from_host(theme, host, NULL);
  if (theme) dp_profile_ui_set_theme(ui, theme->pref, theme->mode);
  if (s_sync_session_expired) {
    dp_profile_ui_set_sync_status(ui, 1, 0u, "Session expired (401). Sign in again to resume syncing.");
  } else {
    dp_profile_ui_set_sync_status(ui, 0, 0u, NULL);
  }

  int async_io = (!opts->headless && !opts_script_active(opts)) ? 1 : 0;
  player_fetch_job *player_job = NULL;
  sync_bg_job *sync_job = NULL;
  profile_archive_job *arch_job = NULL;
  archive_stats_cache stats_cache;
  memset(&stats_cache, 0, sizeof stats_cache);

  int opened_as_player = (initial_player && initial_player[0]) ? 1 : 0;
  if (opened_as_player) {
    dp_profile_ui_set_player_mode(ui, 1);
    const char *srv = (use_profile && profile) ? profile->settings.server_url : DP_PROFILE_DEFAULT_SERVER;
    if (async_io) {
      snprintf(pview->name, sizeof pview->name, "%.63s", initial_player);
      snprintf(pview->status, sizeof pview->status, "Loading profile...");
      player_job = player_fetch_job_start(srv, initial_player);
      if (!player_job) fetch_player_profile(srv, initial_player, cat, opts->headless, pview);
    } else {
      fetch_player_profile(srv, initial_player, cat, opts->headless, pview);
    }
  }

  settings_look_state look;
  settings_look_sync(&look, profile, use_profile);
  dp_profile_ui_set_motion(ui, look.motion);
  if (interactive_keyed_open(opts, opened_by_key)) dp_profile_ui_set_keyed(ui, 1);
  int animate_view = (underlay && underlay->pixels && views_move(opts, opts_script_active(opts))) ? 1 : 0;
  if (animate_view) {
    dp_profile_ui_begin_open(ui, underlay->pixels, underlay->width, underlay->height, look.motion);
    if (bare_underlay) dp_profile_ui_set_bare_underlay(ui, bare_underlay, underlay->width, underlay->height);
    if (replace) dp_profile_ui_begin_replace(ui, look.motion);
  } else if (replace && views_move(opts, opts_script_active(opts))) {
    dp_profile_ui_begin_replace(ui, look.motion);
  }

  if (use_profile && opts->drop_count > 0 && !opened_as_player) {
    for (int i = 0; i < opts->drop_count; i++) {
      if (!has_dpprofile_ext(opts->drop_paths[i])) continue;
      dp_profile_archive_summary sum;
      char note[256];
      if (dp_profile_import(profile, opts->drop_paths[i], &sum, note, sizeof note)) {
        reload_profile_live(profile, use_profile, opts, theme, controls, achievements, ach_store_path, cat, host);
        stats_cache.valid = 0;
        settings_look_sync(&look, profile, use_profile);
        if (theme) dp_profile_ui_set_theme(ui, theme->pref, theme->mode);
        format_archive_note("imported", &sum, note, sizeof note);
        dp_profile_ui_set_note(ui, note, 0);
      } else {
        dp_profile_ui_set_note(ui, note[0] ? note : "Failed importing profile.", 1);
      }
    }
  }

  size_t script_len = opts->ui_keys_script ? strlen(opts->ui_keys_script) : 0u;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  float wheel_rem = 0.0f;
  int was_editing = 0;
  int prev_mx = -32000, prev_my = -32000;
  int prev_w = 0, prev_h = 0, prev_pad = -1, prev_imode = -1;
  char pending_export_save_id[128];
  pending_export_save_id[0] = '\0';
  uint32_t settle_ms = 260u;
  int need_first_draw = 1;
  int result = 0;

  for (;;) {
    int state_changed = need_first_draw;
    need_first_draw = 0;
    flush_settings_save(0);

    if (player_job) {
      dp_bg_mutex_lock(&player_job->mu);
      int done = player_job->done;
      dp_bg_mutex_unlock(&player_job->mu);
      if (done) {
        *pview = player_job->result;
        enrich_player_profile_from_catalog(cat, pview);
        player_fetch_job_destroy(player_job);
        player_job = NULL;
        state_changed = 1;
      }
    }
    if (arch_job) {
      dp_bg_mutex_lock(&arch_job->mu);
      int done = arch_job->done;
      dp_bg_mutex_unlock(&arch_job->mu);
      if (done) {
        if (arch_job->is_import) {
          if (arch_job->ok) {
            reload_profile_live(profile, use_profile, opts, theme, controls, achievements, ach_store_path, cat, host);
            stats_cache.valid = 0;
            refresh_profile_saves(ui, profile, use_profile, cat);
            refresh_profile_playtimes(ui, profile, use_profile);
            settings_look_sync(&look, profile, use_profile);
            if (theme) dp_profile_ui_set_theme(ui, theme->pref, theme->mode);
            char note[256];
            format_archive_note("imported", &arch_job->sum, note, sizeof note);
            dp_profile_ui_set_note(ui, note, 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_profile_ui_set_note(ui, arch_job->note[0] ? arch_job->note : "Failed importing profile.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        } else {
          if (arch_job->ok) {
            char note[256];
            format_archive_note("exported", &arch_job->sum, note, sizeof note);
            dp_profile_ui_set_note(ui, note, 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_profile_ui_set_note(ui, arch_job->note[0] ? arch_job->note : "Failed exporting profile.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        }
        profile_archive_job_destroy(arch_job);
        arch_job = NULL;
        state_changed = 1;
      }
    }

    if (sync_job) {
      dp_bg_mutex_lock(&sync_job->mu);
      int done = sync_job->done;
      dp_bg_mutex_unlock(&sync_job->mu);
      if (done) {
        if (sync_job->kind == SYNC_BG_ACHIEVEMENTS) {
          if (sync_job->sres.signed_out_401) {
            *auth = sync_job->auth;
            if (use_profile) (void)dp_profile_clear_auth(profile, err, sizeof err);
            s_sync_session_expired = 1;
            dp_profile_ui_set_sync_status(ui, 1, 0u, "Session expired (401). Sign in again to resume syncing.");
            dp_profile_ui_set_note(ui, "Session expired (401). Sign in again to resume syncing.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          } else if (sync_job->rc) {
            *auth = sync_job->auth;
            s_sync_session_expired = 0;
            dp_profile_ui_set_sync_status(ui, 0, 0u, NULL);
            if (sync_bg_job_apply_store(sync_job, achievements, cat)) stats_cache.valid = 0;
            dp_profile_ui_set_note(ui, sync_job->sres.message, 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_profile_ui_set_note(ui, sync_job->err[0] ? sync_job->err : "Sync failed.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        } else if (sync_job->kind == SYNC_BG_BEGIN_DEVICE) {
          if (sync_job->rc) {
            *flow = sync_job->flow;
            dp_profile_ui_set_note(ui, "Enter the code shown above on your phone or browser.", 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_profile_ui_set_note(ui, sync_job->err[0] ? sync_job->err : "Could not request a device code.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        } else if (sync_job->kind == SYNC_BG_POLL_DEVICE) {
          if (flow->kind == DP_SYNC_FLOW_DEVICE) {
            *flow = sync_job->flow;
            if (sync_job->rc > 0) {
              *auth = sync_job->auth;
              s_sync_session_expired = 0;
              dp_profile_ui_set_sync_status(ui, 0, 0u, NULL);
              if (use_profile) {
                (void)dp_profile_save_auth(profile, auth, err, sizeof err);
                snprintf(profile->settings.server_url, sizeof profile->settings.server_url, "%s",
                         sync_job->profile.settings.server_url);
                profile->settings.sync_enabled = 1;
                schedule_settings_save(profile, 1);
              }
              if (sync_bg_job_apply_store(sync_job, achievements, cat)) stats_cache.valid = 0;
              dp_profile_ui_set_note(ui, sync_job->sres.message, 0);
              play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
            } else if (sync_job->rc < 0) {
              dp_profile_ui_set_note(ui, sync_job->err[0] ? sync_job->err : "Device-code sign-in failed.", 1);
              play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
            }
          }
        } else if (sync_job->kind == SYNC_BG_FINISH_LOOPBACK) {
          dp_sync_flow_cancel(flow);
          if (sync_job->rc > 0) {
            *auth = sync_job->auth;
            s_sync_session_expired = 0;
            dp_profile_ui_set_sync_status(ui, 0, 0u, NULL);
            if (use_profile) {
              (void)dp_profile_save_auth(profile, auth, err, sizeof err);
              snprintf(profile->settings.server_url, sizeof profile->settings.server_url, "%s",
                       sync_job->profile.settings.server_url);
              profile->settings.sync_enabled = 1;
              schedule_settings_save(profile, 1);
            }
            if (sync_bg_job_apply_store(sync_job, achievements, cat)) stats_cache.valid = 0;
            dp_profile_ui_set_note(ui, sync_job->sres.message, 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          } else {
            dp_profile_ui_set_note(ui, sync_job->err[0] ? sync_job->err : "Browser sign-in failed.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        } else if (sync_job->kind == SYNC_BG_SIGN_OUT) {
          *auth = sync_job->auth;
          s_sync_session_expired = 0;
          dp_profile_ui_set_sync_status(ui, 0, 0u, NULL);
          if (!use_profile || dp_profile_clear_auth(profile, err, sizeof err)) {
            dp_profile_ui_set_note(ui, "Signed out. Local achievements remain on this device.", 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OFF);
          } else {
            dp_profile_ui_set_note(ui, err[0] ? err : "Failed clearing sign-in credential.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        }
        sync_bg_job_destroy(sync_job);
        sync_job = NULL;
        state_changed = 1;
      }
    }

    if (ui_script_before_poll(host)) {
      result = 0;
      break;
    }
    dp_host_events ev;
    poll_panel(host, &ev, 0);
    if (host_events_active(&ev, &prev_mx, &prev_my)) state_changed = 1;
    theme_state_sync_from_host(theme, host, &ev);
    if (theme) dp_profile_ui_set_theme(ui, theme->pref, theme->mode);
    dp_ui_input_mode cur_imode = dp_host_input_mode(host);
    int cur_pad = dp_host_gamepad_connected(host);
    if ((int)cur_imode != prev_imode || cur_pad != prev_pad) {
      prev_imode = (int)cur_imode;
      prev_pad = cur_pad;
      state_changed = 1;
    }
    if (ev.quit || s_term_requested) {
      if (out_window_closed) *out_window_closed = 1;
      result = 0;
      break;
    }

    if (ev.drop_ready && !ui->is_player) {
      state_changed = 1;
      int dc = dp_host_dropped_count(host);
      for (int i = 0; i < dc; i++) {
        const char *dp = dp_host_dropped_path(host, i);
        if (!dp) continue;
        if (!use_profile) {
          dp_profile_ui_set_note(ui, "No active profile folder for import.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          break;
        }
        if (!has_dpprofile_ext(dp)) {
          dp_profile_ui_set_note(ui, "Drop a .dpprofile archive file here to import.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          continue;
        }
        if (async_io) {
          if (arch_job) {
            dp_profile_ui_set_note(ui, "Profile archive transfer is already in progress.", 0);
          } else {
            flush_settings_save(1);
            arch_job = profile_archive_job_start(1, profile, dp);
            dp_profile_ui_set_note(ui, arch_job ? "Importing profile..." : "Could not start profile import.", !arch_job);
            play_ui_sound(host, look.menu_sounds, opts, arch_job ? DP_UI_SND_TICK : DP_UI_SND_EMPTY);
          }
          break;
        }
        dp_profile_archive_summary sum;
        char note[256];
        if (dp_profile_import(profile, dp, &sum, note, sizeof note)) {
          reload_profile_live(profile, use_profile, opts, theme, controls, achievements, ach_store_path, cat, host);
          stats_cache.valid = 0;
          settings_look_sync(&look, profile, use_profile);
          if (theme) dp_profile_ui_set_theme(ui, theme->pref, theme->mode);
          format_archive_note("imported", &sum, note, sizeof note);
          dp_profile_ui_set_note(ui, note, 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
        } else {
          dp_profile_ui_set_note(ui, note[0] ? note : "Failed importing profile.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      }
      dp_host_clear_drops(host);
    }

    if (ev.dialog_done) {
      state_changed = 1;
      if (ev.dialog_error) {
        const char *derr = dp_host_last_dialog_error(host);
        dp_profile_ui_set_note(ui, (derr && derr[0]) ? derr : "Could not open file picker.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!ev.dialog_canceled && dp_host_dialog_count(host) > 0) {
        const char *path = dp_host_dialog_path(host, 0);
        if (path && use_profile) {
          if (ev.dialog_tag == SETTINGS_DIALOG_SAVE_EXPORT && pending_export_save_id[0]) {
            char serr[256];
            if (dp_profile_export_save(profile, pending_export_save_id, path, serr, sizeof serr)) {
              char note[256];
              snprintf(note, sizeof note, "Exported save for %.120s.", pending_export_save_id);
              dp_profile_ui_set_note(ui, note, 0);
              play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
            } else {
              dp_profile_ui_set_note(ui, serr[0] ? serr : "Could not export save.", 1);
              play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
            }
            pending_export_save_id[0] = '\0';
          } else if (async_io) {
            if (arch_job) {
              dp_profile_ui_set_note(ui, "Profile archive transfer is already in progress.", 0);
            } else if (ev.dialog_tag == SETTINGS_DIALOG_EXPORT || ev.dialog_tag == SETTINGS_DIALOG_IMPORT) {
              flush_settings_save(1);
              int is_imp = (ev.dialog_tag == SETTINGS_DIALOG_IMPORT) ? 1 : 0;
              arch_job = profile_archive_job_start(is_imp, profile, path);
              dp_profile_ui_set_note(ui, arch_job ? (is_imp ? "Importing profile..." : "Exporting profile...")
                                                  : "Could not start profile archive.", !arch_job);
              play_ui_sound(host, look.menu_sounds, opts, arch_job ? DP_UI_SND_TICK : DP_UI_SND_EMPTY);
            }
          } else {
            dp_profile_archive_summary sum;
            char note[256];
            if (ev.dialog_tag == SETTINGS_DIALOG_EXPORT) {
              if (dp_profile_export(profile, path, &sum, note, sizeof note)) {
                format_archive_note("exported", &sum, note, sizeof note);
                dp_profile_ui_set_note(ui, note, 0);
                play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
              } else {
                dp_profile_ui_set_note(ui, note[0] ? note : "Failed exporting profile.", 1);
                play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
              }
            } else if (ev.dialog_tag == SETTINGS_DIALOG_IMPORT) {
              if (dp_profile_import(profile, path, &sum, note, sizeof note)) {
                reload_profile_live(profile, use_profile, opts, theme, controls, achievements, ach_store_path, cat, host);
                stats_cache.valid = 0;
                refresh_profile_saves(ui, profile, use_profile, cat);
                refresh_profile_playtimes(ui, profile, use_profile);
                settings_look_sync(&look, profile, use_profile);
                if (theme) dp_profile_ui_set_theme(ui, theme->pref, theme->mode);
                format_archive_note("imported", &sum, note, sizeof note);
                dp_profile_ui_set_note(ui, note, 0);
                play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
              } else {
                dp_profile_ui_set_note(ui, note[0] ? note : "Failed importing profile.", 1);
                play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
              }
            }
          }
        }
      }
      dp_host_clear_dialog(host);
    }

    {
      int revoked = 0;
      if (take_sync_answer(profile, use_profile, auth, achievements, cat, &revoked)) {
        stats_cache.valid = 0;
        state_changed = 1;
      }
      if (revoked) {
        dp_profile_ui_set_sync_status(ui, 1, 0u, "Session expired (401). Sign in again to resume syncing.");
        dp_profile_ui_set_note(ui, "Session expired (401). Sign in again to resume syncing.", 1);
        state_changed = 1;
      }
    }
    if (use_profile && flow->kind == DP_SYNC_FLOW_LOOPBACK && !sync_job) {
      if (async_io) {
        char code[128];
        int cr = dp_sync_poll_loopback_code(flow, code, sizeof code, err, sizeof err);
        if (cr > 0) {
          sync_job = sync_bg_job_start(SYNC_BG_FINISH_LOOPBACK, profile, auth, flow, achievements, code, 0);
          memset(code, 0, sizeof code);
          dp_profile_ui_set_note(ui, sync_job ? "Finishing browser sign-in..." : "Could not finish sign-in.", !sync_job);
          state_changed = 1;
        } else if (cr < 0) {
          dp_profile_ui_set_note(ui, err[0] ? err : "Browser sign-in failed.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          state_changed = 1;
        }
      } else {
        dp_sync_result sres;
        int pr = dp_sync_poll_loopback(flow, profile, auth, achievements, &sres, err, sizeof err);
        if (pr > 0) {
          stats_cache.valid = 0;
          s_sync_session_expired = 0;
          dp_profile_ui_set_sync_status(ui, 0, 0u, NULL);
          if (cat) dp_catalog_sync_achievements(cat, achievements);
          dp_profile_ui_set_note(ui, sres.message, 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
          state_changed = 1;
        } else if (pr < 0) {
          dp_profile_ui_set_note(ui, err[0] ? err : "Browser sign-in failed.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
          state_changed = 1;
        }
      }
    } else if (use_profile && flow->kind == DP_SYNC_FLOW_DEVICE && !sync_job) {
      int64_t now_ms = (int64_t)(dp_host_now_ns() / 1000000ULL);
      if ((flow->expires_ms > 0 && now_ms >= flow->expires_ms) || now_ms >= flow->next_poll_ms) {
        if (async_io) {
          sync_job = sync_bg_job_start(SYNC_BG_POLL_DEVICE, profile, auth, flow, achievements, NULL, now_ms);
        } else {
          dp_sync_result sres;
          int pr = dp_sync_poll_device(flow, now_ms, profile, auth, achievements, &sres, err, sizeof err);
          if (pr > 0) {
            stats_cache.valid = 0;
            s_sync_session_expired = 0;
            dp_profile_ui_set_sync_status(ui, 0, 0u, NULL);
            if (cat) dp_catalog_sync_achievements(cat, achievements);
            dp_profile_ui_set_note(ui, sres.message, 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
            state_changed = 1;
          } else if (pr < 0) {
            dp_profile_ui_set_note(ui, err[0] ? err : "Device-code sign-in failed.", 1);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
            state_changed = 1;
          }
        }
      }
    }

    int ww = 0, wh = 0;
    dp_host_menu_size(host, &ww, &wh);
    if (mcfg.native_ui && ww > 0 && wh > 0) {
      if (ww != prev_w || wh != prev_h) {
        prev_w = ww;
        prev_h = wh;
        state_changed = 1;
      }
      dp_profile_ui_set_viewport(ui, ww, wh);
    }
    dp_profile_ui_set_mouse_down(ui, ev.mouse_down);

    dp_profile_view view;
    fill_profile_view(host, profile, auth, use_profile, &stats_cache, &look, flow, cat, ev.drag_hover, &view);

    if (ui->lookup_editing && (ev.text_input[0] || ev.text_backspace)) {
      dp_profile_ui_text_input(ui, ev.text_input, ev.text_backspace);
      state_changed = 1;
    }

    uint32_t ui_keys = ev.ui_keys;
    if (opts->ui_keys_script && io_script_pos && *io_script_pos < script_len) {
      ui_keys |= parse_script_key(opts->ui_keys_script[(*io_script_pos)++]);
    } else if (opts->ui_keys_script && io_script_pos && *io_script_pos >= script_len) {
      ui_keys |= DP_UI_BACK;
    }

    {
      int wnotches = 0, wpx = 0;
      consume_wheel_y_px(&ev, &wheel_rem, &wnotches, &wpx);
      if (wnotches != 0) (void)dp_profile_ui_scroll_wheel(ui, wnotches);
      if (wpx != 0) (void)dp_profile_ui_scroll_pixels(ui, wpx);
    }
    if (ev.pad_scroll_y != 0) (void)dp_profile_ui_scroll_pixels(ui, scale_pad_scroll_px(ev.pad_scroll_y, dt_ms));
    if (ev.finger.scroll_y != 0) finger_moved(host, &ev, dp_profile_ui_scroll_pixels(ui, ev.finger.scroll_y));

    int act = dp_profile_ui_step_input(ui, &view, pview, ui_keys, ev.mouse_x, ev.mouse_y, ev.mouse_clicked);
    if (act != DP_PROFILE_ACT_NONE) state_changed = 1;
    int ui_snd = dp_profile_ui_last_sound(ui);
    if (ui->lookup_editing != was_editing) {
      dp_host_set_text_input(host, ui->lookup_editing);
      was_editing = ui->lookup_editing;
      state_changed = 1;
    }
    if (act != DP_PROFILE_ACT_TOGGLE_SOUND && act != DP_PROFILE_ACT_SYNC_TOGGLE &&
        act != DP_PROFILE_ACT_SYNC_NOW && act != DP_PROFILE_ACT_SIGN_OUT &&
        act != DP_PROFILE_ACT_SIGN_IN_BROWSER && act != DP_PROFILE_ACT_SIGN_IN_CODE &&
        act != DP_PROFILE_ACT_EXPORT && act != DP_PROFILE_ACT_IMPORT &&
        act != DP_PROFILE_ACT_FLOW_CANCEL && act != DP_PROFILE_ACT_SERVER_RESET &&
        ui_snd >= 0) {
      play_ui_sound(host, look.menu_sounds, opts, ui_snd);
    }

    if (act == DP_PROFILE_ACT_THEME && theme) {
      char tnote[128];
      theme_state_cycle(theme, host, tnote, sizeof tnote);
      dp_profile_ui_set_theme(ui, theme->pref, theme->mode);
      dp_profile_ui_set_note(ui, tnote, 0);
      if (ui_snd < 0) play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
    } else if (act == DP_PROFILE_ACT_TOGGLE_SOUND) {
      if (look.menu_sounds) {
        play_ui_sound(host, 1, opts, DP_UI_SND_OFF);
        look.menu_sounds = 0;
      } else {
        look.menu_sounds = 1;
        play_ui_sound(host, 1, opts, DP_UI_SND_ON);
      }
      s_menu_sounds = look.menu_sounds;
      if (use_profile && profile) {
        profile->settings.menu_sounds = look.menu_sounds;
        schedule_settings_save(profile, 1);
      }
    } else if (act == DP_PROFILE_ACT_EXPORT) {
      if (!use_profile) {
        dp_profile_ui_set_note(ui, "No active profile folder to export.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!dp_host_save_file_dialog(host, "Dreamports profile", "dreamports-profile.dpprofile",
                                           "dpprofile", SETTINGS_DIALOG_EXPORT)) {
        dp_profile_ui_set_note(ui, "Use --export-profile <file> when running headless.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      }
    } else if (act == DP_PROFILE_ACT_IMPORT) {
      if (!use_profile) {
        dp_profile_ui_set_note(ui, "No active profile folder for import.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!dp_host_open_file_dialog(host, "Dreamports profile", "dpprofile", 0, SETTINGS_DIALOG_IMPORT)) {
        dp_profile_ui_set_note(ui, "Use --import-profile <file> or drop .dpprofile when headless.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      }
    } else if (act == DP_PROFILE_ACT_FLOW_CANCEL) {
      dp_sync_flow_cancel(flow);
      dp_profile_ui_set_note(ui, "Sign-in cancelled.", 0);
      play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_CLOSE);
    } else if (act == DP_PROFILE_ACT_SYNC_TOGGLE) {
      if (!use_profile) {
        dp_profile_ui_set_note(ui, "Sync needs an active profile folder.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else {
        profile->settings.sync_enabled = !profile->settings.sync_enabled;
        schedule_settings_save(profile, 1);
        play_ui_sound(host, look.menu_sounds, opts, profile->settings.sync_enabled ? DP_UI_SND_ON : DP_UI_SND_OFF);
        if (profile->settings.sync_enabled &&
            dp_sync_is_signed_in_for_server(auth, profile->settings.server_url)) {
          if (async_io) {
            if (sync_job) {
              dp_profile_ui_set_note(ui, "Sync is already in progress.", 0);
            } else {
              sync_job = sync_bg_job_start(SYNC_BG_ACHIEVEMENTS, profile, auth, NULL, achievements, NULL, 0);
              dp_profile_ui_set_note(ui, sync_job ? "Syncing achievements..." : "Could not start sync.", !sync_job);
            }
          } else {
            dp_sync_result sres;
            if (dp_sync_achievements(profile, auth, achievements, &sres, err, sizeof err)) {
              stats_cache.valid = 0;
              s_sync_session_expired = 0;
              dp_profile_ui_set_sync_status(ui, 0, 0u, NULL);
              if (cat) dp_catalog_sync_achievements(cat, achievements);
              dp_profile_ui_set_note(ui, sres.message, 0);
            } else if (sres.signed_out_401) {
              s_sync_session_expired = 1;
              dp_profile_ui_set_sync_status(ui, 1, 0u, "Session expired (401). Sign in again to resume syncing.");
              dp_profile_ui_set_note(ui, "Session expired (401). Sign in again to resume syncing.", 1);
            } else {
              dp_profile_ui_set_note(ui, err[0] ? err : "Sync failed.", 1);
            }
          }
        } else {
          dp_profile_ui_set_note(
            ui,
            profile->settings.sync_enabled ? "Sync turned on. Sign in to sync with your profile."
                                           : "Sync turned off. Everything stays offline on this device.",
            0
          );
        }
      }
    } else if (act == DP_PROFILE_ACT_SERVER_RESET) {
      if (!use_profile) {
        dp_profile_ui_set_note(ui, "Use --profile <dir> --server-url <url> to set server address.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else if (strcmp(profile->settings.server_url, DP_PROFILE_DEFAULT_SERVER) == 0) {
        dp_profile_ui_set_note(ui, "Using dreamports.net. Pass --server-url <url> to change.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        snprintf(profile->settings.server_url, sizeof profile->settings.server_url, "%s", DP_PROFILE_DEFAULT_SERVER);
        schedule_settings_save(profile, 1);
        dp_profile_ui_set_note(ui, "Server address reset to https://dreamports.net.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      }
    } else if (act == DP_PROFILE_ACT_SIGN_IN_BROWSER) {
      if (!use_profile) {
        dp_profile_ui_set_note(ui, "Sign-in needs an active profile folder.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!dp_sync_begin_loopback(flow, profile->settings.server_url, err, sizeof err)) {
        dp_profile_ui_set_note(ui, err[0] ? err : "Could not start browser sign-in.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!dp_host_open_url(host, flow->open_url)) {
        dp_profile_ui_set_note(ui, "Running headless; browser launch suppressed.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        dp_profile_ui_set_note(ui, "Complete sign-in in your browser.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      }
    } else if (act == DP_PROFILE_ACT_SIGN_IN_CODE) {
      if (!use_profile) {
        dp_profile_ui_set_note(ui, "Sign-in needs an active profile folder.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else {
        int64_t now_ms = (int64_t)(dp_host_now_ns() / 1000000ULL);
        if (async_io) {
          if (sync_job) {
            dp_profile_ui_set_note(ui, "Wait for current sign-in or sync to finish.", 0);
            play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
          } else {
            sync_job = sync_bg_job_start(SYNC_BG_BEGIN_DEVICE, profile, auth, flow, NULL, NULL, now_ms);
            if (sync_job) {
              dp_profile_ui_set_note(ui, "Requesting device code...", 0);
              play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
            } else {
              dp_profile_ui_set_note(ui, "Could not request a device code.", 1);
              play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
            }
          }
        } else if (!dp_sync_begin_device(flow, profile->settings.server_url, now_ms, err, sizeof err)) {
          dp_profile_ui_set_note(ui, err[0] ? err : "Could not request a device code.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
        } else {
          dp_profile_ui_set_note(ui, "Enter the code shown above on your phone or browser.", 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
        }
      }
    } else if (act == DP_PROFILE_ACT_SYNC_NOW) {
      if (!use_profile) {
        dp_profile_ui_set_note(ui, "Sync needs an active profile folder.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!profile->settings.sync_enabled) {
        dp_profile_ui_set_note(ui, "Turn on Sync achievements first.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (async_io) {
        if (sync_job) {
          dp_profile_ui_set_note(ui, "Sync is already in progress.", 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
        } else {
          sync_job = sync_bg_job_start(SYNC_BG_ACHIEVEMENTS, profile, auth, NULL, achievements, NULL, 0);
          dp_profile_ui_set_note(ui, sync_job ? "Syncing achievements..." : "Could not start sync.", !sync_job);
          play_ui_sound(host, look.menu_sounds, opts, sync_job ? DP_UI_SND_TICK : DP_UI_SND_EMPTY);
        }
      } else {
        dp_sync_result sres;
        if (dp_sync_achievements(profile, auth, achievements, &sres, err, sizeof err)) {
          stats_cache.valid = 0;
          s_sync_session_expired = 0;
          dp_profile_ui_set_sync_status(ui, 0, 0u, NULL);
          if (cat) dp_catalog_sync_achievements(cat, achievements);
          dp_profile_ui_set_note(ui, sres.message, 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
        } else if (sres.signed_out_401) {
          s_sync_session_expired = 1;
          dp_profile_ui_set_sync_status(ui, 1, 0u, "Session expired (401). Sign in again to resume syncing.");
          dp_profile_ui_set_note(ui, "Session expired (401). Sign in again to resume syncing.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
        } else {
          dp_profile_ui_set_note(ui, err[0] ? err : "Sync failed.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      }
    } else if (act == DP_PROFILE_ACT_SIGN_OUT) {
      if (!use_profile) {
        dp_profile_ui_set_note(ui, "No active profile folder.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      } else if (!dp_sync_is_signed_in_for_server(auth, profile->settings.server_url)) {
        dp_profile_ui_set_note(ui, "Already signed out.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else if (async_io) {
        if (sync_job) {
          dp_profile_ui_set_note(ui, "Wait for current sync to finish before signing out.", 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
        } else {
          sync_job = sync_bg_job_start(SYNC_BG_SIGN_OUT, profile, auth, NULL, NULL, NULL, 0);
          dp_profile_ui_set_note(ui, sync_job ? "Signing out..." : "Could not sign out.", !sync_job);
          play_ui_sound(host, look.menu_sounds, opts, sync_job ? DP_UI_SND_TICK : DP_UI_SND_EMPTY);
        }
      } else {
        if (dp_sync_sign_out(profile, auth, err, sizeof err)) {
          s_sync_session_expired = 0;
          dp_profile_ui_set_sync_status(ui, 0, 0u, NULL);
          dp_profile_ui_set_note(ui, "Signed out. Local achievements remain on this device.", 0);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OFF);
        } else {
          dp_profile_ui_set_note(ui, err[0] ? err : "Failed clearing sign-in credential.", 1);
          play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
        }
      }
    } else if (act == DP_PROFILE_ACT_GAME_TROPHIES && cat && ui->selected_game_idx >= 0 &&
               (uint32_t)ui->selected_game_idx < cat->count) {
      dp_frame uframe;
      memset(&uframe, 0, sizeof uframe);
      if (views_move(opts, opts_script_active(opts))) {
        dp_profile_ui_render(ui, &view, pview, &uframe);
      }
      int closed = 0;
      int keyed_open = (ui_keys != 0u && !ev.mouse_clicked) ? 1 : 0;
      int ares = run_achievements_screen(
        host, &cat->games[ui->selected_game_idx], achievements, theme, opts, io_script_pos, dump_ach_file,
        uframe.pixels ? &uframe : NULL, labels_ui, keyed_open, &closed
      );
      if (closed || ares < 0) {
        if (out_window_closed) *out_window_closed = closed;
        result = ares < 0 ? -1 : 0;
        break;
      }
      settings_look_sync(&look, profile, use_profile);
      if (theme) dp_profile_ui_set_theme(ui, theme->pref, theme->mode);
      menu_host_config_for(host, opts, theme, ui->is_player ? "Player - Dreamports" : "Profile - Dreamports", &mcfg);
      if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        result = -1;
        break;
      }
      last_frame_ns = 0ULL;
      dt_ms = 16u;
      settle_ms = 260u;
    } else if (act == DP_PROFILE_ACT_GET_GAMES) {
      char mod_target_dir[4096];
      resolve_primary_modules_dir(opts, profile, use_profile, mod_target_dir, sizeof mod_target_dir);
      const char *rurl = sources_spec(opts, profile, use_profile);
      int closed = 0, inst = 0;
      int keyed_open = (ui_keys != 0u && !ev.mouse_clicked) ? 1 : 0;
      dp_frame uframe;
      memset(&uframe, 0, sizeof uframe);
      if (views_move(opts, opts_script_active(opts))) {
        dp_profile_ui_render(ui, &view, pview, &uframe);
      }
      int dres = run_downloads_screen(
        host, rurl, mod_target_dir, profile, use_profile, theme, opts, io_script_pos, dump_dl_file,
        uframe.pixels ? &uframe : NULL, keyed_open, &inst, &closed
      );
      if (inst && out_installed_any) *out_installed_any = 1;
      if (closed || dres < 0) {
        if (out_window_closed) *out_window_closed = closed;
        result = dres < 0 ? -1 : 0;
        break;
      }
      settings_look_sync(&look, profile, use_profile);
      if (theme) dp_profile_ui_set_theme(ui, theme->pref, theme->mode);
      menu_host_config_for(host, opts, theme, "Profile - Dreamports", &mcfg);
      if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        result = -1;
        break;
      }
      last_frame_ns = 0ULL;
      dt_ms = 16u;
      settle_ms = 260u;
    } else if (act == DP_PROFILE_ACT_PRIVACY) {
      dp_frame uframe;
      memset(&uframe, 0, sizeof uframe);
      if (views_move(opts, opts_script_active(opts))) {
        dp_profile_ui_render(ui, &view, pview, &uframe);
      }
      int closed = 0;
      int keyed_open = (ui_keys != 0u && !ev.mouse_clicked) ? 1 : 0;
      int ares = run_about_screen(
        host, opts, profile, use_profile, theme, io_script_pos, NULL,
        uframe.pixels ? &uframe : NULL, NULL,
        DP_ABOUT_SEC_PRIVACY, keyed_open, NULL, &closed
      );
      if (closed || ares < 0) {
        if (out_window_closed) *out_window_closed = closed;
        result = ares < 0 ? -1 : 0;
        break;
      }
      settings_look_sync(&look, profile, use_profile);
      if (theme) dp_profile_ui_set_theme(ui, theme->pref, theme->mode);
      menu_host_config_for(host, opts, theme, ui->is_player ? "Player - Dreamports" : "Profile - Dreamports", &mcfg);
      if (!dp_host_reconfigure(host, &mcfg, err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        result = -1;
        break;
      }
      last_frame_ns = 0ULL;
      dt_ms = 16u;
      settle_ms = 260u;
    } else if (act == DP_PROFILE_ACT_VIEW_PLAYER && ui->player_query[0]) {
      const char *srv = (use_profile && profile) ? profile->settings.server_url : DP_PROFILE_DEFAULT_SERVER;
      player_fetch_job_cancel(player_job);
      player_job = NULL;
      if (async_io) {
        memset(pview, 0, sizeof *pview);
        snprintf(pview->name, sizeof pview->name, "%.63s", ui->player_query);
        snprintf(pview->status, sizeof pview->status, "Loading profile...");
        player_job = player_fetch_job_start(srv, ui->player_query);
        if (!player_job) fetch_player_profile(srv, ui->player_query, cat, opts->headless, pview);
      } else {
        fetch_player_profile(srv, ui->player_query, cat, opts->headless, pview);
      }
      dp_profile_ui_set_player_mode(ui, 1);
      dp_host_set_title(host, "Player - Dreamports");
      /* the player's page takes Profile's place, as the site's card does, and Profile takes it back */
      if (views_move(opts, opts_script_active(opts))) dp_profile_ui_begin_replace(ui, look.motion);
    } else if (act == DP_PROFILE_ACT_SAVE_BACKUP && use_profile && ui->selected_save_game_id[0]) {
      char *bak_path = (char *)calloc(1u, DP_PROFILE_PATH_MAX);
      char serr[256];
      if (bak_path && dp_profile_backup_save_now(profile, ui->selected_save_game_id, bak_path, DP_PROFILE_PATH_MAX, serr, sizeof serr)) {
        stats_cache.valid = 0;
        refresh_profile_saves(ui, profile, use_profile, cat);
        const char *base = extract_basename(bak_path);
        char note[256];
        snprintf(note, sizeof note, "Created backup %.180s.", (base && base[0]) ? base : "file");
        dp_profile_ui_set_note(ui, note, 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
      } else {
        dp_profile_ui_set_note(ui, (bak_path && serr[0]) ? serr : "Could not back up save.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      }
      free(bak_path);
    } else if (act == DP_PROFILE_ACT_SAVE_RESTORE && use_profile && ui->selected_save_game_id[0]) {
      char serr[256];
      if (dp_profile_restore_latest_backup(profile, ui->selected_save_game_id, serr, sizeof serr)) {
        stats_cache.valid = 0;
        refresh_profile_saves(ui, profile, use_profile, cat);
        dp_profile_ui_set_note(ui, "Restored latest backup over current save.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_ON);
      } else {
        dp_profile_ui_set_note(ui, serr[0] ? serr : "Could not restore backup.", 1);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_EMPTY);
      }
    } else if (act == DP_PROFILE_ACT_SAVE_EXPORT && use_profile && ui->selected_save_game_id[0]) {
      snprintf(pending_export_save_id, sizeof pending_export_save_id, "%s", ui->selected_save_game_id);
      char def_name[160];
      snprintf(def_name, sizeof def_name, "%.120s.sav", pending_export_save_id);
      if (!dp_host_save_file_dialog(host, "Game save", def_name, "sav", SETTINGS_DIALOG_SAVE_EXPORT)) {
        pending_export_save_id[0] = '\0';
        dp_profile_ui_set_note(ui, "Save export dialog is unavailable in headless mode.", 0);
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_TICK);
      } else {
        play_ui_sound(host, look.menu_sounds, opts, DP_UI_SND_OPEN);
      }
    } else if (act == DP_PROFILE_ACT_OPEN_URL && ui->open_url[0]) {
      if (!opts->headless) (void)dp_host_open_url(host, ui->open_url);
      ui->open_url[0] = '\0';
    } else if (act == DP_PROFILE_ACT_BACK) {
      if (ui->is_player && !opened_as_player) {
        player_fetch_job_cancel(player_job);
        player_job = NULL;
        dp_profile_ui_set_player_mode(ui, 0);
        dp_host_set_title(host, "Profile - Dreamports");
        if (views_move(opts, opts_script_active(opts))) dp_profile_ui_begin_replace(ui, look.motion);
        act = DP_PROFILE_ACT_NONE;
      } else if (animate_view) {
        dp_profile_ui_begin_close(ui, look.motion);
      }
    }

    if (state_changed) settle_ms = 260u;
    int can_idle = (async_io && !dump_profile_file && !player_job && !sync_job && !arch_job &&
                    !ui->lookup_editing && settle_ms == 0u && !dp_profile_ui_is_animating(ui) &&
                    !ev.mouse_down && !ev.finger.down && act == DP_PROFILE_ACT_NONE) ? 1 : 0;
    if (can_idle) {
      int wait_ms = (flow->kind != DP_SYNC_FLOW_NONE) ? 100 : 250;
      (void)dp_host_wait_event_timeout(host, wait_ms);
      last_frame_ns = dp_host_now_ns();
      dt_ms = 16u;
      continue;
    }

    uint32_t tick_dt = (opts->headless || opts_script_active(opts)) ? 16u : dt_ms;
    dp_profile_ui_tick(ui, tick_dt);

    dp_frame frame;
    dp_profile_ui_render(ui, &view, pview, &frame);
    if (!ui_present(host, &frame, tick_dt)) {
      result = -1;
      break;
    }
    if (dump_profile_file) write_frame_pixels(dump_profile_file, host, &frame);
    if (act != DP_PROFILE_ACT_BACK && act != DP_PROFILE_ACT_PRIVACY) {
      emit_ui_trace(host, theme, "profile", NULL, NULL, NULL);
    }
    if (settle_ms > tick_dt) settle_ms -= tick_dt;
    else settle_ms = 0u;

    if ((!animate_view && act == DP_PROFILE_ACT_BACK) || dp_profile_ui_close_done(ui)) {
      if (animate_view && ui->bare_pixels) labels_going_back(ui->labels_from, ui->view_ms, ui->anim_motion);
      result = 0;
      break;
    }
    if (!opts_script_active(opts)) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  flush_settings_save(1);
  if (was_editing) dp_host_set_text_input(host, 0);
  player_fetch_job_cancel(player_job);
  sync_bg_job_cancel(sync_job);
  profile_archive_job_cancel(arch_job);
  dp_sync_flow_cancel(flow);
  dp_profile_ui_free(ui);
  free(pview);
  free(flow);
  free(ui);
  return result;
}

static void dir_from_argv0(const char *argv0, char *out, size_t out_size) {
  if (!out || out_size == 0u) return;
  out[0] = '\0';
  if (!argv0) return;
  const char *s1 = strrchr(argv0, '/');
  const char *s2 = strrchr(argv0, '\\');
  const char *sep = (!s1 || (s2 && s2 > s1)) ? s2 : s1;
  if (!sep) return;
  size_t len = (size_t)(sep - argv0);
  if (len == 0u) len = 1u;
  if (len >= out_size) len = out_size - 1u;
  memcpy(out, argv0, len);
  out[len] = '\0';
}

static int has_labels_json(const char *dir) {
  if (!dir || !dir[0]) return 0;
  char path[1024];
  int n = snprintf(path, sizeof path, "%s/labels.json", dir);
  if (n <= 0 || (size_t)n >= sizeof path) return 0;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  fclose(f);
  return 1;
}

static void load_catalog_labels(dp_labels_bg *bg, const char *argv0, const launcher_opts *opts) {
  if (!bg) return;
  char cand[1024];
  if (opts && opts->entries_dir && opts->entries_dir[0] &&
      snprintf(cand, sizeof cand, "%s/../public/labels", opts->entries_dir) < (int)sizeof cand &&
      has_labels_json(cand)) {
    (void)dp_labels_bg_load_dir(bg, cand, 0);
    return;
  }
  if (has_labels_json("public/labels")) {
    (void)dp_labels_bg_load_dir(bg, "public/labels", 0);
    return;
  }
  char exe_dir[768];
  dir_from_argv0(argv0, exe_dir, sizeof exe_dir);
  if (exe_dir[0]) {
    if (snprintf(cand, sizeof cand, "%s/public/labels", exe_dir) < (int)sizeof cand && has_labels_json(cand)) {
      (void)dp_labels_bg_load_dir(bg, cand, 0);
      return;
    }
    if (snprintf(cand, sizeof cand, "%s/../share/dreamports/labels", exe_dir) < (int)sizeof cand && has_labels_json(cand)) {
      (void)dp_labels_bg_load_dir(bg, cand, 0);
      return;
    }
  }
}

typedef struct settings_catalog_refresh_ctx {
  dp_host *host;
  dp_catalog_ui *ui;
  const dp_catalog *cat;
  const dp_profile *profile;
  int use_profile;
  const launcher_theme_state *theme;
} settings_catalog_refresh_ctx;

static void refresh_catalog_underlay_cb(
  void *ctx,
  uint32_t *out_underlay,
  uint32_t *out_bare,
  int w,
  int h
) {
  settings_catalog_refresh_ctx *r = (settings_catalog_refresh_ctx *)ctx;
  if (!r || !r->ui || !r->cat || !out_underlay || w <= 0 || h <= 0) return;
  if (r->theme) dp_catalog_ui_set_theme(r->ui, r->theme->pref, r->theme->mode);
  sync_catalog_ui_look(r->ui, r->profile, r->use_profile);
  if (r->host) {
    dp_catalog_ui_set_status(r->ui, s_menu_sounds, dp_host_gamepad_connected(r->host));
    dp_catalog_ui_set_input_mode(r->ui, dp_host_input_mode(r->host));
  }
  dp_catalog_ui_reclamp(r->ui, r->cat);
  dp_catalog_ui_set_size(r->ui, w, h);
  dp_frame cf;
  memset(&cf, 0, sizeof cf);
  dp_canvas_hold(1);
  dp_catalog_ui_render(r->ui, r->cat, &cf);
  dp_canvas_hold(0);
  if (cf.pixels && cf.width == w && cf.height == h) {
    int stride = cf.stride_pixels > 0 ? cf.stride_pixels : w;
    for (int y = 0; y < h; y++) {
      memcpy(out_underlay + (size_t)y * (size_t)w,
             cf.pixels + (size_t)y * (size_t)stride,
             (size_t)w * sizeof(uint32_t));
    }
  }
  if (out_bare) {
    if (!dp_catalog_ui_render_bare(r->ui, r->cat, out_bare, w, h)) {
      memcpy(out_bare, out_underlay, (size_t)w * (size_t)h * sizeof(uint32_t));
    }
  }
}

static int play_catalog_game_and_return(
  dp_host *host,
  dp_catalog *cat,
  dp_catalog_ui *ui,
  int game_idx,
  dp_profile *profile,
  dp_profile_auth *auth,
  int use_profile,
  const char *store_path,
  dp_controls_store *controls,
  dp_achievements_store *achievements,
  launcher_theme_state *theme,
  launcher_opts *opts,
  FILE *game_dump,
  FILE *game_sound,
  dp_frame *frame,
  const dp_frame *enter_frame,
  dp_host_config *hcfg,
  dp_report_session **io_last_session,
  size_t *io_script_pos,
  uint64_t *io_last_frame_ns,
  uint32_t *io_dt_ms,
  int *out_fatal_err
) {
  *out_fatal_err = 0;
  int closed = 0;
  char game_err[512];
  dp_transition_kind tkind = use_profile ? dp_transition_parse(profile->settings.transition, NULL) : DP_TRANSITION_PIXELS;
  dp_motion_pref tmot = use_profile ? dp_motion_parse(profile->settings.motion, NULL) : DP_MOTION_FULL;
  const dp_frame *start_frame = (enter_frame && enter_frame->pixels) ? enter_frame : frame;
  if (!play_catalog_transition(host, start_frame, &cat->games[game_idx], ui, tkind, tmot, theme->mode, opts, 1, &closed) || closed) {
    return 0;
  }
  /* under the night nothing of the menu plays; the chosen card wakes again once it is back (sleepRow(), wakeRow()) */
  dp_catalog_ui_clips_off(ui);
  dp_host_set_native_ui(host, 0);
  int rc = launch_catalog_game(
    host, &cat->games[game_idx], profile, auth, use_profile, store_path, controls, achievements, theme, opts,
    game_dump, game_sound, io_last_session, &closed, game_err, sizeof game_err, io_script_pos
  );
  if (use_profile) {
    (void)dp_sync_send_achievements(profile, auth, achievements);
    dp_history_store hist;
    dp_history_store_init(&hist);
    char herr[256];
    if (dp_profile_load_history(profile, &hist, herr, sizeof herr)) {
      dp_catalog_sync_history(cat, profile, &hist);
    }
    dp_history_store_free(&hist);
  }
  dp_catalog_sync_achievements(cat, achievements);
  if (closed) return 0;
  if (rc != 0) {
    dp_catalog_ui_set_note(ui, game_err[0] ? game_err : "The game stopped unexpectedly.", 1);
  }
  catalog_host_config_for(host, opts, theme, hcfg);
  char herr[512];
  if (!dp_host_reconfigure(host, hcfg, herr, sizeof herr)) {
    fprintf(stderr, "%s\n", herr);
    *out_fatal_err = 1;
    return 0;
  }
  if (hcfg->native_ui) {
    int ww = 0, wh = 0;
    dp_host_menu_size(host, &ww, &wh);
    dp_catalog_ui_set_size(ui, ww, wh);
  }
  if (theme) dp_catalog_ui_set_theme(ui, theme->pref, theme->mode);
  sync_catalog_ui_look(ui, profile, use_profile);
  dp_catalog_ui_reclamp(ui, cat);
  dp_catalog_ui_set_status(ui, s_menu_sounds, dp_host_gamepad_connected(host));
  dp_catalog_ui_set_input_mode(ui, dp_host_input_mode(host));
  dp_catalog_ui_render(ui, cat, frame);
  if (rc == 0) {
    if (!play_catalog_transition(host, frame, &cat->games[game_idx], ui, tkind, tmot, theme->mode, opts, 0, &closed) || closed) {
      return 0;
    }
  } else if (!ui_present(host, frame, 16u)) {
    *out_fatal_err = 1;
    return 0;
  }
  *io_last_frame_ns = 0ULL;
  *io_dt_ms = 16u;
  return 1;
}

typedef struct catalog_drop_target {
  uint32_t game_idx;
  char game_id[128];
  char title[256];
  char module_path[DP_CATALOG_PATH_MAX];
  dp_session_copy *session_copies;
  uint32_t session_copy_count;
  int added;
  int ready;
  dp_session_copy *result_copies;
  uint32_t result_copy_count;
} catalog_drop_target;

typedef struct catalog_drop_job {
  dp_bg_mutex mu;
  volatile int cancel_flag;
  char store_path[DP_COPIES_PATH_MAX];
  int remember;
  char *paths[MAX_DROPS];
  int path_count;
  catalog_drop_target *targets;
  uint32_t target_count;
  int added_total;
  int matched_games;
  char last_note[256];
  int done;
  int canceled;
} catalog_drop_job;

static void catalog_drop_job_destroy(catalog_drop_job *job) {
  if (!job) return;
  for (int i = 0; i < job->path_count; i++) free(job->paths[i]);
  if (job->targets) {
    for (uint32_t i = 0u; i < job->target_count; i++) {
      free(job->targets[i].session_copies);
      free(job->targets[i].result_copies);
    }
    free(job->targets);
  }
  dp_bg_mutex_destroy(&job->mu);
  free(job);
}

static void catalog_drop_job_exec(catalog_drop_job *job) {
  uint8_t matched[MAX_DROPS];
  memset(matched, 0, sizeof matched);
  dp_copies_state *copies = (dp_copies_state *)calloc(1u, sizeof *copies);
  if (!copies) return;

  for (uint32_t ti = 0u; ti < job->target_count && !job->cancel_flag; ti++) {
    const char *rem[MAX_DROPS];
    int rem_idx[MAX_DROPS];
    int rem_n = 0;
    for (int p = 0; p < job->path_count; p++) {
      if (!matched[p] && job->paths[p]) {
        rem[rem_n] = job->paths[p];
        rem_idx[rem_n] = p;
        rem_n++;
      }
    }
    if (rem_n == 0) break;

    catalog_drop_target *t = &job->targets[ti];
    dp_loaded_module mod;
    char merr[256];
    if (!dp_loader_open(t->module_path, &mod, merr, sizeof merr)) continue;
    const dp_module_info *info = mod.api->info();
    dp_copies_init(copies, info, job->store_path[0] ? job->store_path : NULL);
    copies->remember = job->remember;
    (void)dp_copies_load_remembered(copies, merr, sizeof merr);
    for (uint32_t si = 0u; si < t->session_copy_count; si++) {
      int idx = dp_copies_find_slot(copies, t->session_copies[si].slot_id);
      if (idx >= 0 && !copies->slots[idx].ready) {
        const char *sp = t->session_copies[si].path;
        char snote[128];
        (void)dp_copies_add_files(copies, &sp, 1, t->session_copies[si].slot_id, 0, snote, sizeof snote);
      }
    }

    char note[256];
    note[0] = '\0';
    int added = dp_copies_add_files_ex(
      copies, rem, rem_n, NULL, (job->remember && job->store_path[0]) ? 1 : 0,
      &job->cancel_flag, NULL, NULL, note, sizeof note
    );
    if (added > 0) {
      t->added = added;
      t->ready = dp_copies_ready(copies);
      job->added_total += added;
      job->matched_games++;
      for (int k = 0; k < rem_n; k++) {
        for (uint32_t s = 0u; s < copies->slot_count; s++) {
          if (copies->slots[s].ready && strcmp(copies->slots[s].path, rem[k]) == 0) {
            matched[rem_idx[k]] = 1u;
            break;
          }
        }
      }
      uint32_t rc_n = 0u;
      for (uint32_t s = 0u; s < copies->slot_count; s++) {
        if (copies->slots[s].ready && copies->slots[s].path[0]) rc_n++;
      }
      if (rc_n > 0u) {
        t->result_copies = (dp_session_copy *)calloc(rc_n, sizeof(dp_session_copy));
        if (t->result_copies) {
          uint32_t out_i = 0u;
          for (uint32_t s = 0u; s < copies->slot_count && out_i < rc_n; s++) {
            if (!copies->slots[s].ready || !copies->slots[s].path[0]) continue;
            snprintf(t->result_copies[out_i].slot_id, sizeof t->result_copies[out_i].slot_id, "%s", copies->slots[s].id);
            snprintf(t->result_copies[out_i].path, sizeof t->result_copies[out_i].path, "%s", copies->slots[s].path);
            out_i++;
          }
          t->result_copy_count = out_i;
        }
      }
    } else if (note[0] && !job->last_note[0]) {
      snprintf(job->last_note, sizeof job->last_note, "%s", note);
    }
    dp_loader_close(&mod);
  }
  free(copies);
}

static void catalog_drop_job_run(void *arg) {
  catalog_drop_job *job = (catalog_drop_job *)arg;
  catalog_drop_job_exec(job);
  dp_bg_mutex_lock(&job->mu);
  job->done = 1;
  int free_here = job->canceled;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) catalog_drop_job_destroy(job);
}

static catalog_drop_job *catalog_drop_job_create(
  const dp_catalog *cat,
  const char *preferred_game_id,
  const char *store_path,
  int remember,
  const char *const *paths,
  int path_count
) {
  if (!cat || !paths || path_count <= 0) return NULL;
  catalog_drop_job *job = (catalog_drop_job *)calloc(1u, sizeof *job);
  if (!job) return NULL;
  if (!dp_bg_mutex_init(&job->mu)) {
    free(job);
    return NULL;
  }
  if (store_path && store_path[0]) {
    snprintf(job->store_path, sizeof job->store_path, "%s", store_path);
  }
  job->remember = remember;
  for (int i = 0; i < path_count && job->path_count < MAX_DROPS; i++) {
    if (!paths[i] || !paths[i][0]) continue;
    size_t len = strlen(paths[i]) + 1u;
    job->paths[job->path_count] = (char *)malloc(len);
    if (!job->paths[job->path_count]) {
      catalog_drop_job_destroy(job);
      return NULL;
    }
    memcpy(job->paths[job->path_count], paths[i], len);
    job->path_count++;
  }
  if (job->path_count == 0) {
    catalog_drop_job_destroy(job);
    return NULL;
  }
  uint32_t eligible = 0u;
  for (uint32_t i = 0u; i < cat->count; i++) {
    if (cat->games[i].module_path[0] && cat->games[i].copy_count > 0u) eligible++;
  }
  if (eligible == 0u) {
    catalog_drop_job_destroy(job);
    return NULL;
  }
  job->targets = (catalog_drop_target *)calloc(eligible, sizeof(catalog_drop_target));
  if (!job->targets) {
    catalog_drop_job_destroy(job);
    return NULL;
  }
  uint32_t out_i = 0u;
  for (int pass = 0; pass < 2; pass++) {
    for (uint32_t i = 0u; i < cat->count && out_i < eligible; i++) {
      const dp_catalog_game *g = &cat->games[i];
      if (!g->module_path[0] || g->copy_count == 0u) continue;
      int is_pref = (preferred_game_id && preferred_game_id[0] && strcmp(g->game_id, preferred_game_id) == 0) ? 1 : 0;
      if ((pass == 0 && !is_pref) || (pass == 1 && is_pref)) continue;
      catalog_drop_target *t = &job->targets[out_i++];
      t->game_idx = i;
      snprintf(t->game_id, sizeof t->game_id, "%s", g->game_id);
      snprintf(t->title, sizeof t->title, "%s", g->title[0] ? g->title : g->game_id);
      snprintf(t->module_path, sizeof t->module_path, "%s", g->module_path);
      if (g->session_copies && g->session_copy_count > 0u) {
        t->session_copies = (dp_session_copy *)calloc(g->session_copy_count, sizeof(dp_session_copy));
        if (t->session_copies) {
          memcpy(t->session_copies, g->session_copies, g->session_copy_count * sizeof(dp_session_copy));
          t->session_copy_count = g->session_copy_count;
        }
      }
    }
  }
  job->target_count = out_i;
  return job;
}

static catalog_drop_job *catalog_drop_job_start(
  const dp_catalog *cat,
  const char *preferred_game_id,
  const char *store_path,
  int remember,
  const char *const *paths,
  int path_count
) {
  catalog_drop_job *job = catalog_drop_job_create(cat, preferred_game_id, store_path, remember, paths, path_count);
  if (!job) return NULL;
  if (!dp_bg_spawn(catalog_drop_job_run, job)) {
    catalog_drop_job_destroy(job);
    return NULL;
  }
  return job;
}

static void catalog_drop_job_cancel(catalog_drop_job *job) {
  if (!job) return;
  job->cancel_flag = 1;
  dp_bg_mutex_lock(&job->mu);
  int free_here = job->done;
  if (!free_here) job->canceled = 1;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) catalog_drop_job_destroy(job);
}

static int catalog_drop_job_apply(
  const catalog_drop_job *job,
  dp_catalog *cat,
  dp_catalog_ui *ui,
  const dp_profile *profile,
  int use_profile,
  const char *store_path,
  int remember,
  char *out_note,
  size_t out_note_sz
) {
  if (!job || !cat) return 0;
  const catalog_drop_target *single = NULL;
  if (job->added_total > 0) {
    dp_copies_state *copies = (dp_copies_state *)calloc(1u, sizeof *copies);
    if (copies) {
      for (uint32_t ti = 0u; ti < job->target_count; ti++) {
        const catalog_drop_target *t = &job->targets[ti];
        if (t->added <= 0) continue;
        single = t;
        if (t->game_idx >= cat->count || strcmp(cat->games[t->game_idx].game_id, t->game_id) != 0) continue;
        dp_catalog_game *g = &cat->games[t->game_idx];
        dp_loaded_module mod;
        char merr[256];
        if (!dp_loader_open(g->module_path, &mod, merr, sizeof merr)) continue;
        const dp_module_info *info = mod.api->info();
        dp_copies_init(copies, info, store_path);
        copies->remember = remember;
        (void)dp_copies_load_remembered(copies, merr, sizeof merr);
        for (uint32_t si = 0u; si < t->result_copy_count; si++) {
          int idx = dp_copies_find_slot(copies, t->result_copies[si].slot_id);
          if (idx >= 0 && !copies->slots[idx].ready) {
            const char *sp = t->result_copies[si].path;
            char snote[128];
            (void)dp_copies_add_files(copies, &sp, 1, t->result_copies[si].slot_id, 0, snote, sizeof snote);
          }
        }
        if (use_profile && profile) dp_profile_apply_extras(profile, copies);
        dp_catalog_sync_game_from_copies(g, copies, use_profile ? profile : NULL);
        dp_loader_close(&mod);
      }
      free(copies);
    }
    if (ui) dp_catalog_ui_reclamp(ui, cat);
    if (out_note && out_note_sz > 0u) {
      if (job->matched_games == 1 && single) {
        if (single->ready) {
          snprintf(out_note, out_note_sz, "Added copy for %.180s, ready to play.", single->title);
        } else {
          snprintf(out_note, out_note_sz, "Added %d copy file%s for %.180s.",
                   single->added, single->added == 1 ? "" : "s", single->title);
        }
      } else {
        snprintf(out_note, out_note_sz, "Added %d copy files across %d games.",
                 job->added_total, job->matched_games);
      }
    }
    return job->added_total;
  }
  if (out_note && out_note_sz > 0u) {
    snprintf(out_note, out_note_sz, "%s",
             job->last_note[0] ? job->last_note : "That file didn't match any installed game's copy slots.");
  }
  return 0;
}

static void sync_catalog_meta_to_ui(
  dp_catalog_ui *ui,
  const dp_catalog *cat,
  const dp_update_check_result *upd_res
) {
  if (!ui) return;
  dp_catalog_ui_set_wall_time_ms(ui, wall_time_ms());
  if (!cat || cat->count == 0u) {
    dp_catalog_ui_set_game_meta(ui, NULL, 0);
    return;
  }
  dp_catalog_game_meta *meta = (dp_catalog_game_meta *)calloc(cat->count, sizeof *meta);
  if (!meta) return;
  for (uint32_t i = 0u; i < cat->count; i++) {
    const dp_catalog_game *g = &cat->games[i];
    snprintf(meta[i].game_id, sizeof meta[i].game_id, "%.63s", g->game_id);
    meta[i].last_played_ms = g->last_played_ms;
    meta[i].play_time_sec = g->play_time_sec;
    meta[i].launches = g->launches;
    meta[i].favorite = g->favorite ? 1 : 0;
    meta[i].has_save = g->has_save ? 1 : 0;
    if (upd_res) {
      for (uint32_t u = 0u; u < upd_res->outdated_count && u < DP_UPDATES_MAX_OUTDATED; u++) {
        if (strcmp(upd_res->outdated_game_ids[u], g->game_id) == 0) {
          meta[i].update_available = 1;
          break;
        }
      }
    }
  }
  dp_catalog_ui_set_game_meta(ui, meta, (int)cat->count);
  free(meta);
}

typedef struct catalog_scan_job {
  dp_bg_mutex mu;
  volatile int cancel_flag;
  char *dirs[MAX_MODULE_DIRS];
  int dir_count;
  char entries_dir[4096];
  char media_dir[4096];
  char store_path[DP_COPIES_PATH_MAX];
  int use_profile;
  dp_profile *profile_copy;
  dp_catalog cat;
  int scanned;
  int done;
  int canceled;
} catalog_scan_job;

static void catalog_scan_job_destroy(catalog_scan_job *job) {
  if (!job) return;
  for (int i = 0; i < job->dir_count; i++) free(job->dirs[i]);
  free(job->profile_copy);
  dp_catalog_free(&job->cat);
  dp_bg_mutex_destroy(&job->mu);
  free(job);
}

static void catalog_scan_progress_cb(
  uint32_t scanned,
  uint32_t total,
  const dp_catalog_game *game_opt,
  void *userdata
) {
  (void)total;
  (void)game_opt;
  catalog_scan_job *job = (catalog_scan_job *)userdata;
  if (!job) return;
  dp_bg_mutex_lock(&job->mu);
  job->scanned = (int)scanned;
  dp_bg_mutex_unlock(&job->mu);
}

static void catalog_scan_job_run(void *arg) {
  catalog_scan_job *job = (catalog_scan_job *)arg;
  dp_catalog_init(&job->cat);
  if (job->media_dir[0]) dp_catalog_set_media_dir(&job->cat, job->media_dir);
  const char *cdirs[MAX_MODULE_DIRS];
  for (int i = 0; i < job->dir_count; i++) cdirs[i] = job->dirs[i];
  (void)dp_catalog_scan_dirs_ex(
    &job->cat,
    cdirs,
    job->dir_count,
    job->entries_dir[0] ? job->entries_dir : NULL,
    job->use_profile ? job->profile_copy : NULL,
    job->store_path[0] ? job->store_path : NULL,
    &job->cancel_flag,
    catalog_scan_progress_cb,
    job
  );
  dp_bg_mutex_lock(&job->mu);
  job->done = 1;
  int free_here = job->canceled;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) catalog_scan_job_destroy(job);
}

static catalog_scan_job *catalog_scan_job_start(
  const char *const *dirs,
  int dir_count,
  const char *entries_dir,
  const char *media_dir,
  const dp_profile *profile,
  int use_profile,
  const char *store_path
) {
  catalog_scan_job *job = (catalog_scan_job *)calloc(1u, sizeof *job);
  if (!job) return NULL;
  if (!dp_bg_mutex_init(&job->mu)) {
    free(job);
    return NULL;
  }
  for (int i = 0; i < dir_count && job->dir_count < MAX_MODULE_DIRS; i++) {
    if (!dirs[i] || !dirs[i][0]) continue;
    size_t len = strlen(dirs[i]) + 1u;
    job->dirs[job->dir_count] = (char *)malloc(len);
    if (!job->dirs[job->dir_count]) {
      catalog_scan_job_destroy(job);
      return NULL;
    }
    memcpy(job->dirs[job->dir_count], dirs[i], len);
    job->dir_count++;
  }
  if (entries_dir && entries_dir[0]) snprintf(job->entries_dir, sizeof job->entries_dir, "%s", entries_dir);
  if (media_dir && media_dir[0]) snprintf(job->media_dir, sizeof job->media_dir, "%s", media_dir);
  if (store_path && store_path[0]) snprintf(job->store_path, sizeof job->store_path, "%s", store_path);
  if (use_profile && profile) {
    job->profile_copy = (dp_profile *)malloc(sizeof *job->profile_copy);
    if (!job->profile_copy) {
      catalog_scan_job_destroy(job);
      return NULL;
    }
    *job->profile_copy = *profile;
    job->use_profile = 1;
  }
  if (!dp_bg_spawn(catalog_scan_job_run, job)) {
    catalog_scan_job_destroy(job);
    return NULL;
  }
  return job;
}

static void catalog_scan_job_cancel(catalog_scan_job *job) {
  if (!job) return;
  job->cancel_flag = 1;
  dp_bg_mutex_lock(&job->mu);
  int free_here = job->done;
  if (!free_here) job->canceled = 1;
  dp_bg_mutex_unlock(&job->mu);
  if (free_here) catalog_scan_job_destroy(job);
}

/* ---- Where the player is (place.h) ---- */
static dp_place_fn s_place_fn;
static char s_place[96];
void dp_place_on(dp_place_fn fn) { s_place_fn = fn; }
static void place_is(const char *what, const char *game) {
  if (!s_place_fn) return;
  char now[96];
  snprintf(now, sizeof now, "%s%s%s", what, game && game[0] ? "/" : "", game ? game : "");
  if (strcmp(now, s_place) == 0) return;
  snprintf(s_place, sizeof s_place, "%s", now);
  s_place_fn(s_place);
}
/* opens the place the launcher was started at: what the screen after the row is asked for with, or none */
static int open_place(const char *place, dp_catalog_ui *ui, const dp_catalog *cat, int *io_game) {
  if (strcmp(place, "settings") == 0) return DP_CATALOG_ACT_SETTINGS;
  if (strcmp(place, "about") == 0) return DP_CATALOG_ACT_ABOUT;
  if (strcmp(place, "profile") == 0) return DP_CATALOG_ACT_PROFILE;
  if (strcmp(place, "make") == 0) {
    dp_catalog_ui_open_page(ui, cat, -1, 1);
    return DP_CATALOG_ACT_NONE;
  }
  const char *id = strchr(place, '/');
  for (uint32_t i = 0; id && i < cat->count; i++) {
    if (strcmp(cat->games[i].game_id, id + 1) != 0) continue;
    dp_catalog_ui_open_page(ui, cat, (int)i, strncmp(place, "make/", 5) == 0);
    *io_game = (int)i;
    return strncmp(place, "achievements/", 13) == 0 ? DP_CATALOG_ACT_ACHIEVEMENTS : DP_CATALOG_ACT_NONE;
  }
  return DP_CATALOG_ACT_NONE;
}

static int run_catalog_mode(
  const char *argv0,
  launcher_opts *opts,
  dp_profile *profile,
  dp_profile_auth *auth,
  int use_profile,
  const char *store_path,
  dp_controls_store *controls,
  dp_achievements_store *achievements,
  const char *ach_store_path,
  launcher_theme_state *theme
) {
  char default_dir_buf[3][4096];
  const char *default_dirs[3];
  int default_count = 0;

  const char *const *scan_dirs = opts->modules_dirs;
  int scan_count = opts->modules_dir_count;
  if (scan_count == 0) {
    if (use_profile &&
        snprintf(default_dir_buf[default_count], sizeof default_dir_buf[0], "%s/modules", profile->dir) <
          (int)sizeof default_dir_buf[0]) {
      default_dirs[default_count] = default_dir_buf[default_count];
      default_count++;
    }
    const char *android_libs = dp_host_android_native_lib_dir();
    if (android_libs && android_libs[0] &&
        snprintf(default_dir_buf[default_count], sizeof default_dir_buf[0], "%s", android_libs) <
          (int)sizeof default_dir_buf[0]) {
      default_dirs[default_count] = default_dir_buf[default_count];
      default_count++;
    } else {
      char exe_dir[4096];
      dir_from_argv0(argv0, exe_dir, sizeof exe_dir);
      if (exe_dir[0]) {
        if (snprintf(default_dir_buf[default_count], sizeof default_dir_buf[0], "%s/modules", exe_dir) <
              (int)sizeof default_dir_buf[0]) {
          default_dirs[default_count] = default_dir_buf[default_count];
          default_count++;
        }
      } else if (default_count < 3) {
        snprintf(default_dir_buf[default_count], sizeof default_dir_buf[0], "modules");
        default_dirs[default_count] = default_dir_buf[default_count];
        default_count++;
      }
    }
    scan_dirs = default_dirs;
    scan_count = default_count;
  }

  dp_catalog cat;
  dp_catalog_init(&cat);
  char resolved_media[4096];
  const char *media_dir_str = "public/media";
  if (opts->media_dir && opts->media_dir[0]) {
    media_dir_str = opts->media_dir;
  } else if (opts->entries_dir && opts->entries_dir[0] &&
             snprintf(resolved_media, sizeof resolved_media, "%s/../public/media", opts->entries_dir) <
               (int)sizeof resolved_media) {
    media_dir_str = resolved_media;
  }
  dp_catalog_set_media_dir(&cat, media_dir_str);

  int async_io = (!opts->headless && !opts_script_active(opts)) ? 1 : 0;
  int use_async_scan = (async_io && !opts->dump_catalog_path && opts->drop_count == 0) ? 1 : 0;
  catalog_scan_job *scan_job = NULL;
  if (use_async_scan) {
    scan_job = catalog_scan_job_start(scan_dirs, scan_count, opts->entries_dir, media_dir_str,
                                      profile, use_profile, store_path);
  }
  if (!scan_job) {
    dp_catalog_scan_dirs(&cat, scan_dirs, scan_count, opts->entries_dir, use_profile ? profile : NULL, store_path);
    dp_catalog_sync_achievements(&cat, achievements);
  }

  dp_host_config hcfg;
  catalog_host_config(opts, theme, &hcfg);
  char err[512];
  dp_host *host = open_window(&hcfg, opts, err, sizeof err);
  if (!host) {
    fprintf(stderr, "%s\n", err);
    catalog_scan_job_cancel(scan_job);
    dp_catalog_free(&cat);
    return 1;
  }
  dp_host_set_volume(host, opts->volume);
  dp_host_set_muted(host, opts->muted);
  apply_host_global_prefs(host, profile, use_profile);
  if (opts->input_mode_set) dp_host_set_input_mode(host, opts->input_mode);
  theme_state_sync_from_host(theme, host, NULL);

  dp_catalog_ui *ui = (dp_catalog_ui *)malloc(sizeof *ui);
  if (!ui) {
    catalog_scan_job_cancel(scan_job);
    dp_host_close(host);
    dp_catalog_free(&cat);
    return 1;
  }
  dp_catalog_ui_init(ui, &cat);
  dp_catalog_ui_set_async_video(ui, async_io);
  dp_catalog_ui_set_quit_confirm(ui, !opts->headless && !opts_script_active(opts));
  if (scan_job) {
    dp_catalog_ui_set_async_loading(ui, 1, 0);
  } else {
    sync_catalog_meta_to_ui(ui, &cat, NULL);
  }
  if (hcfg.native_ui) {
    int ww = 0, wh = 0;
    dp_host_menu_size(host, &ww, &wh);
    dp_catalog_ui_set_size(ui, ww, wh);
    dp_catalog_ui_ensure_labels_bg(ui);
    if (ui->labels_bg) load_catalog_labels(ui->labels_bg, argv0, opts);
  }
  int local_menu_sounds = (use_profile && profile) ? (profile->settings.menu_sounds ? 1 : 0) : 0;
  dp_catalog_ui_set_status(ui, local_menu_sounds, dp_host_gamepad_connected(host));
  dp_catalog_ui_set_input_mode(ui, dp_host_input_mode(host));
  if (theme) dp_catalog_ui_set_theme(ui, theme->pref, theme->mode);
  sync_catalog_ui_look(ui, profile, use_profile);
  if (cat.warning_count > 0u) {
    dp_catalog_ui_set_note(ui, cat.warnings[0], 1);
  }

  FILE *cat_dump = opts->dump_catalog_path ? fopen(opts->dump_catalog_path, "wb") : NULL;
  FILE *setup_dump = opts->dump_setup_path ? fopen(opts->dump_setup_path, "wb") : NULL;
  FILE *ctrl_dump = opts->dump_controls_path ? fopen(opts->dump_controls_path, "wb") : NULL;
  FILE *ach_dump = opts->dump_achievements_path ? fopen(opts->dump_achievements_path, "wb") : NULL;
  FILE *settings_dump = opts->dump_settings_path ? fopen(opts->dump_settings_path, "wb") : NULL;
  FILE *about_dump = opts->dump_about_path ? fopen(opts->dump_about_path, "wb") : NULL;
  FILE *profile_dump = opts->dump_profile_path ? fopen(opts->dump_profile_path, "wb") : NULL;
  FILE *report_dump = opts->dump_report_path ? fopen(opts->dump_report_path, "wb") : NULL;
  FILE *viewer_dump = opts->dump_viewer_path ? fopen(opts->dump_viewer_path, "wb") : NULL;
  FILE *dl_dump = opts->dump_downloads_path ? fopen(opts->dump_downloads_path, "wb") : NULL;
  FILE *game_dump = opts->dump_path ? fopen(opts->dump_path, "wb") : NULL;
  FILE *game_sound = opts->dump_sound_path ? fopen(opts->dump_sound_path, "wb") : NULL;
  if ((opts->dump_catalog_path && !cat_dump) ||
      (opts->dump_setup_path && !setup_dump) ||
      (opts->dump_controls_path && !ctrl_dump) ||
      (opts->dump_achievements_path && !ach_dump) ||
      (opts->dump_settings_path && !settings_dump) ||
      (opts->dump_about_path && !about_dump) ||
      (opts->dump_profile_path && !profile_dump) ||
      (opts->dump_report_path && !report_dump) ||
      (opts->dump_viewer_path && !viewer_dump) ||
      (opts->dump_downloads_path && !dl_dump) ||
      (opts->dump_path && !game_dump) ||
      (opts->dump_sound_path && !game_sound)) {
    fprintf(stderr, "can't open launcher output file\n");
    if (cat_dump) fclose(cat_dump);
    if (setup_dump) fclose(setup_dump);
    if (ctrl_dump) fclose(ctrl_dump);
    if (ach_dump) fclose(ach_dump);
    if (settings_dump) fclose(settings_dump);
    if (about_dump) fclose(about_dump);
    if (profile_dump) fclose(profile_dump);
    if (report_dump) fclose(report_dump);
    if (viewer_dump) fclose(viewer_dump);
    if (dl_dump) fclose(dl_dump);
    if (game_dump) fclose(game_dump);
    if (game_sound) fclose(game_sound);
    catalog_scan_job_cancel(scan_job);
    dp_catalog_ui_free(ui);
    free(ui);
    dp_host_close(host);
    dp_catalog_free(&cat);
    return 1;
  }

  if (opts->drop_count > 0) {
    const char *copy_drops[MAX_DROPS];
    int copy_drop_n = 0;
    for (int i = 0; i < opts->drop_count; i++) {
      if (has_dpprofile_ext(opts->drop_paths[i])) {
        if (!use_profile) continue;
        dp_profile_archive_summary sum;
        char note[256];
        if (dp_profile_import(profile, opts->drop_paths[i], &sum, note, sizeof note)) {
          reload_profile_live(profile, use_profile, opts, theme, controls, achievements, ach_store_path, &cat, host);
          local_menu_sounds = (use_profile && profile) ? (profile->settings.menu_sounds ? 1 : 0) : local_menu_sounds;
          if (theme) dp_catalog_ui_set_theme(ui, theme->pref, theme->mode);
          sync_catalog_ui_look(ui, profile, use_profile);
          format_archive_note("imported", &sum, note, sizeof note);
          dp_catalog_ui_set_note(ui, note, 0);
        } else {
          dp_catalog_ui_set_note(ui, note[0] ? note : "Failed importing profile.", 1);
        }
      } else if (copy_drop_n < MAX_DROPS) {
        copy_drops[copy_drop_n++] = opts->drop_paths[i];
      }
    }
    if (copy_drop_n > 0) {
      catalog_drop_job *djob = catalog_drop_job_create(
        &cat, ui->selected_game_id, store_path, opts->remember_opt, copy_drops, copy_drop_n
      );
      if (djob) {
        catalog_drop_job_exec(djob);
        char dnote[256];
        int added = catalog_drop_job_apply(djob, &cat, ui, profile, use_profile, store_path, opts->remember_opt, dnote, sizeof dnote);
        dp_catalog_ui_set_note(ui, dnote, added == 0 ? 1 : 0);
        catalog_drop_job_destroy(djob);
      }
    }
  }

  s_trace_cat_ui = ui;
  s_trace_cat = &cat;

  profile_archive_job *arch_job = NULL;
  catalog_drop_job *drop_job = NULL;
  dp_update_check_result *upd_res = (dp_update_check_result *)calloc(1u, sizeof *upd_res);
  int has_upd_res = 0;
  update_check_job *upd_job = NULL;
  if (async_io && use_profile && profile->settings.auto_check_updates) {
    char mod_target_dir[4096];
    resolve_primary_modules_dir(opts, profile, use_profile, mod_target_dir, sizeof mod_target_dir);
    upd_job = update_check_job_start(profile->dir, sources_spec(opts, profile, use_profile),
                                     mod_target_dir, dp_verify_global_policy(), 0);
  }

  size_t script_pos = 0u;
  size_t script_len = opts->ui_keys_script ? strlen(opts->ui_keys_script) : 0u;
  capture_step cap_steps[MAX_CAPTURES];
  int cap_count = parse_capture_list(opts->capture_keys_script, cap_steps, MAX_CAPTURES);
  int cap_pos = 0;
  dp_report_session *last_session = NULL;
  int prev_search_active = 0;
  float wheel_rem = 0.0f;
  uint64_t last_frame_ns = 0ULL;
  uint32_t dt_ms = 16u;
  int prev_mx = -32000, prev_my = -32000;
  int prev_w = 0, prev_h = 0, prev_pad = -1, prev_imode = -1;
  uint32_t settle_ms = 260u;
  int need_first_draw = 1;
  int exit_code = 0;

  for (;;) {
    int state_changed = need_first_draw;
    need_first_draw = 0;
    flush_settings_save(0);

    if (scan_job) {
      dp_bg_mutex_lock(&scan_job->mu);
      int done = scan_job->done;
      int scanned = scan_job->scanned;
      dp_bg_mutex_unlock(&scan_job->mu);
      if (done) {
        dp_catalog_free(&cat);
        cat = scan_job->cat;
        memset(&scan_job->cat, 0, sizeof scan_job->cat);
        dp_catalog_sync_achievements(&cat, achievements);
        dp_catalog_ui_set_async_loading(ui, 0, (int)cat.count);
        sync_catalog_meta_to_ui(ui, &cat, has_upd_res ? upd_res : NULL);
        dp_catalog_ui_reclamp(ui, &cat);
        if (cat.warning_count > 0u) dp_catalog_ui_set_note(ui, cat.warnings[0], 1);
        catalog_scan_job_destroy(scan_job);
        scan_job = NULL;
        state_changed = 1;
      } else {
        dp_catalog_ui_set_async_loading(ui, 1, scanned);
      }
    }
    if (upd_job) {
      dp_bg_mutex_lock(&upd_job->mu);
      int done = upd_job->done;
      dp_bg_mutex_unlock(&upd_job->mu);
      if (done) {
        if (upd_job->ok && upd_res) {
          *upd_res = upd_job->res;
          has_upd_res = 1;
          int total = (int)upd_res->outdated_count + (upd_res->launcher_update_available ? 1 : 0);
          dp_catalog_ui_set_updates_badge(ui, total);
          sync_catalog_meta_to_ui(ui, &cat, upd_res);
        }
        update_check_job_destroy(upd_job);
        upd_job = NULL;
        state_changed = 1;
      }
    }

    if (arch_job) {
      dp_bg_mutex_lock(&arch_job->mu);
      int done = arch_job->done;
      dp_bg_mutex_unlock(&arch_job->mu);
      if (done) {
        if (arch_job->is_import && arch_job->ok) {
          reload_profile_live(profile, use_profile, opts, theme, controls, achievements, ach_store_path, &cat, host);
          local_menu_sounds = (use_profile && profile) ? (profile->settings.menu_sounds ? 1 : 0) : local_menu_sounds;
          s_menu_sounds = local_menu_sounds;
          if (use_profile && profile) {
            s_logo_pose = dp_logo_pose_parse(profile->settings.logo_pose, NULL);
            s_logo_colour = dp_logo_colour_parse(profile->settings.logo_colour, NULL);
          }
          if (theme) dp_catalog_ui_set_theme(ui, theme->pref, theme->mode);
          sync_catalog_ui_look(ui, profile, use_profile);
          char note[256];
          format_archive_note("imported", &arch_job->sum, note, sizeof note);
          dp_catalog_ui_set_note(ui, note, 0);
          play_ui_sound(host, local_menu_sounds, opts, DP_UI_SND_ON);
        } else {
          dp_catalog_ui_set_note(ui, arch_job->note[0] ? arch_job->note : "Failed importing profile.", 1);
          play_ui_sound(host, local_menu_sounds, opts, DP_UI_SND_EMPTY);
        }
        profile_archive_job_destroy(arch_job);
        arch_job = NULL;
        state_changed = 1;
      }
    }
    if (drop_job) {
      dp_bg_mutex_lock(&drop_job->mu);
      int done = drop_job->done;
      dp_bg_mutex_unlock(&drop_job->mu);
      if (done) {
        char dnote[256];
        int added = catalog_drop_job_apply(drop_job, &cat, ui, profile, use_profile, store_path, opts->remember_opt, dnote, sizeof dnote);
        dp_catalog_ui_set_note(ui, dnote, added == 0 ? 1 : 0);
        play_ui_sound(host, local_menu_sounds, opts, added > 0 ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
        catalog_drop_job_destroy(drop_job);
        drop_job = NULL;
        state_changed = 1;
      }
    }

    if (ui_script_before_poll(host)) break;
    dp_host_events ev;
    /* the row of games follows the finger itself, and a game's page is a panel */
    if (ui->pane == DP_CATALOG_VIEW_ROW) {
      dp_host_poll(host, &ev);
      dp_ui_set_pad_style(effective_pad_style(ev.pad_style));
      if (ev.pointer_away && !ev.mouse_clicked && !ev.mouse_down) {
        ev.mouse_x = -1;
        ev.mouse_y = -1;
      }
      dp_host_hold_finger(host);
    } else {
      poll_panel(host, &ev, 0);
    }
    if (host_events_active(&ev, &prev_mx, &prev_my)) state_changed = 1;
    local_menu_sounds = s_menu_sounds;
    theme_state_sync_from_host(theme, host, &ev);
    if (theme) dp_catalog_ui_set_theme(ui, theme->pref, theme->mode);
    if (ev.quit || s_term_requested) break;

    if (ev.drop_ready) {
      state_changed = 1;
      int dc = dp_host_dropped_count(host);
      const char *copy_drops[MAX_DROPS];
      int copy_drop_n = 0;
      for (int i = 0; i < dc; i++) {
        const char *dp = dp_host_dropped_path(host, i);
        if (!dp) continue;
        if (has_dpprofile_ext(dp)) {
          if (!use_profile) {
            dp_catalog_ui_set_note(ui, "No active profile folder for import.", 1);
            play_ui_sound(host, local_menu_sounds, opts, DP_UI_SND_EMPTY);
            continue;
          }
          if (async_io) {
            if (arch_job) {
              dp_catalog_ui_set_note(ui, "Profile archive transfer is already in progress.", 0);
            } else {
              flush_settings_save(1);
              arch_job = profile_archive_job_start(1, profile, dp);
              dp_catalog_ui_set_note(ui, arch_job ? "Importing profile..." : "Could not start profile import.", !arch_job);
              play_ui_sound(host, local_menu_sounds, opts, arch_job ? DP_UI_SND_TICK : DP_UI_SND_EMPTY);
            }
          } else {
            dp_profile_archive_summary sum;
            char note[256];
            if (dp_profile_import(profile, dp, &sum, note, sizeof note)) {
              reload_profile_live(profile, use_profile, opts, theme, controls, achievements, ach_store_path, &cat, host);
              local_menu_sounds = (use_profile && profile) ? (profile->settings.menu_sounds ? 1 : 0) : local_menu_sounds;
              s_menu_sounds = local_menu_sounds;
              if (use_profile && profile) {
                s_logo_pose = dp_logo_pose_parse(profile->settings.logo_pose, NULL);
                s_logo_colour = dp_logo_colour_parse(profile->settings.logo_colour, NULL);
              }
              if (theme) dp_catalog_ui_set_theme(ui, theme->pref, theme->mode);
              sync_catalog_ui_look(ui, profile, use_profile);
              format_archive_note("imported", &sum, note, sizeof note);
              dp_catalog_ui_set_note(ui, note, 0);
              play_ui_sound(host, local_menu_sounds, opts, DP_UI_SND_ON);
            } else {
              dp_catalog_ui_set_note(ui, note[0] ? note : "Failed importing profile.", 1);
              play_ui_sound(host, local_menu_sounds, opts, DP_UI_SND_EMPTY);
            }
          }
        } else if (copy_drop_n < MAX_DROPS) {
          copy_drops[copy_drop_n++] = dp;
        }
      }
      if (copy_drop_n > 0) {
        if (async_io) {
          if (drop_job) {
            dp_catalog_ui_set_note(ui, "Already checking dropped files...", 0);
          } else {
            drop_job = catalog_drop_job_start(
              &cat, ui->selected_game_id, store_path, opts->remember_opt, copy_drops, copy_drop_n
            );
            if (drop_job) {
              dp_catalog_ui_set_note(ui, "Checking dropped game copy...", 0);
              play_ui_sound(host, local_menu_sounds, opts, DP_UI_SND_TICK);
            } else {
              dp_catalog_ui_set_note(ui, "No installed game accepts dropped copy files.", 1);
              play_ui_sound(host, local_menu_sounds, opts, DP_UI_SND_EMPTY);
            }
          }
        } else {
          catalog_drop_job *djob = catalog_drop_job_create(
            &cat, ui->selected_game_id, store_path, opts->remember_opt, copy_drops, copy_drop_n
          );
          if (djob) {
            catalog_drop_job_exec(djob);
            char dnote[256];
            int added = catalog_drop_job_apply(djob, &cat, ui, profile, use_profile, store_path, opts->remember_opt, dnote, sizeof dnote);
            dp_catalog_ui_set_note(ui, dnote, added == 0 ? 1 : 0);
            play_ui_sound(host, local_menu_sounds, opts, added > 0 ? DP_UI_SND_ON : DP_UI_SND_EMPTY);
            catalog_drop_job_destroy(djob);
          } else {
            dp_catalog_ui_set_note(ui, "No installed game accepts dropped copy files.", 1);
            play_ui_sound(host, local_menu_sounds, opts, DP_UI_SND_EMPTY);
          }
        }
      }
      dp_host_clear_drops(host);
    }

    uint32_t keys = ev.ui_keys;
    if (script_len > 0u) {
      if (script_pos < script_len) keys |= parse_script_key(opts->ui_keys_script[script_pos++]);
      else break;
    }

    if (hcfg.native_ui) {
      int ww = 0, wh = 0;
      dp_host_menu_size(host, &ww, &wh);
      if (ww != prev_w || wh != prev_h) {
        prev_w = ww;
        prev_h = wh;
        state_changed = 1;
      }
      dp_catalog_ui_set_size(ui, ww, wh);
    }
    {
      int revoked = 0;
      if (take_sync_answer(profile, use_profile, auth, achievements, &cat, &revoked)) {
        state_changed = 1;
      }
      if (revoked) {
        dp_catalog_ui_set_note(ui, "Session expired (401). Open Profile to sign in again.", 1);
        state_changed = 1;
      }
    }
    dp_ui_input_mode cur_imode = dp_host_input_mode(host);
    int cur_pad = dp_host_gamepad_connected(host);
    if ((int)cur_imode != prev_imode || cur_pad != prev_pad) {
      prev_imode = (int)cur_imode;
      prev_pad = cur_pad;
      state_changed = 1;
    }
    dp_catalog_ui_set_status(ui, local_menu_sounds, cur_pad);
    dp_catalog_ui_set_input_mode(ui, cur_imode);

    int suppress_click = 0;
    (void)dp_catalog_ui_drag(ui, &cat, ev.mouse_x, ev.mouse_y, ev.mouse_down, &suppress_click);
    if (ui->last_sound >= 0) play_ui_sound(host, local_menu_sounds, opts, ui->last_sound);
    if (ui->pane == DP_CATALOG_VIEW_ROW) {
      wheel_rem = 0.0f;
      if (ev.mouse_wheel_y != 0) {
        (void)dp_catalog_ui_scroll_wheel(ui, &cat, ev.mouse_wheel_y);
        if (ui->last_sound >= 0) play_ui_sound(host, local_menu_sounds, opts, ui->last_sound);
      }
      if (ev.wheel_x_px != 0.0f) {
        dp_catalog_ui_scroll_wheel_x(ui, ev.wheel_x_px);
        if (ui->last_sound >= 0) play_ui_sound(host, local_menu_sounds, opts, ui->last_sound);
      }
    } else {
      int wnotches = 0, wpx = 0;
      consume_wheel_y_px(&ev, &wheel_rem, &wnotches, &wpx);
      if (wnotches != 0) (void)dp_catalog_ui_scroll_wheel(ui, &cat, wnotches);
      if (wpx != 0) (void)dp_catalog_ui_scroll_pixels(ui, &cat, wpx);
      if (ev.pad_scroll_y != 0) (void)dp_catalog_ui_scroll_pixels(ui, &cat, scale_pad_scroll_px(ev.pad_scroll_y, dt_ms));
    }
    if (ev.finger.scroll_y != 0) finger_moved(host, &ev, dp_catalog_ui_scroll_pixels(ui, &cat, ev.finger.scroll_y));
    int eff_clicked = suppress_click ? 0 : ev.mouse_clicked;

    uint32_t step_keys = keys;
    if (dp_catalog_ui_wants_text_input(ui) && ev.text_input[0] == ' ') {
      step_keys &= ~DP_UI_ACTIVATE;
    }
    if (!dp_catalog_ui_wants_text_input(ui) && !(step_keys & DP_UI_SEARCH) && ev.captured_key == DP_KEY_F) {
      step_keys |= DP_CATALOG_UI_FAVORITE_BIT;
    }

    int game_idx = -1;
    int act = dp_catalog_ui_step_input(
      ui, &cat, use_profile ? profile : NULL, step_keys,
      ev.mouse_x, ev.mouse_y, eff_clicked, &game_idx
    );
    if (opts->open_place && !scan_job) {
      act = open_place(opts->open_place, ui, &cat, &game_idx);
      opts->open_place = NULL;
      state_changed = 1;
    }
    if (act != DP_CATALOG_ACT_NONE) state_changed = 1;
    int wants_text = dp_catalog_ui_wants_text_input(ui);
    if (wants_text && (ev.text_input[0] || ev.text_backspace)) {
      dp_catalog_ui_handle_text(ui, &cat, ev.text_input, ev.text_backspace);
      state_changed = 1;
    }
    if (wants_text != prev_search_active) {
      dp_host_set_text_input(host, wants_text);
      prev_search_active = wants_text;
      state_changed = 1;
    }
    if (s_labels_back) {
      dp_catalog_ui_labels_back(ui, s_labels_back_motion, s_labels_back_from, s_labels_back_ms);
      s_labels_back = 0;
      state_changed = 1;
    }
    if (act == DP_CATALOG_ACT_TOGGLE_SOUND) {
      if (local_menu_sounds) {
        /* Play 'off' before turning menu sounds off, matching the site's first launcher toggleSound(). */
        play_ui_sound(host, 1, opts, DP_UI_SND_OFF);
        local_menu_sounds = 0;
      } else {
        local_menu_sounds = 1;
        play_ui_sound(host, 1, opts, DP_UI_SND_ON);
      }
      s_menu_sounds = local_menu_sounds;
      if (use_profile && profile) {
        profile->settings.menu_sounds = local_menu_sounds;
        schedule_settings_save(profile, 1);
      }
      dp_catalog_ui_set_status(ui, local_menu_sounds, cur_pad);
      dp_catalog_ui_set_input_mode(ui, cur_imode);
      dp_catalog_ui_set_note(ui, local_menu_sounds ? "Menu sounds: On" : "Menu sounds: Off", 0);
    }
    if (ui->last_sound >= 0) {
      play_ui_sound(host, local_menu_sounds, opts, ui->last_sound);
    }
    if (act == DP_CATALOG_ACT_THEME && theme) {
      char tnote[128];
      theme_state_cycle(theme, host, tnote, sizeof tnote);
      dp_catalog_ui_set_theme(ui, theme->pref, theme->mode);
      dp_catalog_ui_set_note(ui, tnote, 0);
    } else if (act == DP_CATALOG_ACT_TOGGLE_FAVORITE && game_idx >= 0 && (uint32_t)game_idx < cat.count) {
      int next_fav = !cat.games[game_idx].favorite;
      if (use_profile) (void)dp_profile_set_favorite(profile, cat.games[game_idx].game_id, next_fav);
      cat.games[game_idx].favorite = next_fav;
      sync_catalog_meta_to_ui(ui, &cat, has_upd_res ? upd_res : NULL);
      dp_catalog_ui_reclamp(ui, &cat);
      dp_catalog_ui_set_note(ui, next_fav ? "Added to Favorites." : "Removed from Favorites.", 0);
      play_ui_sound(host, local_menu_sounds, opts, next_fav ? DP_UI_SND_ON : DP_UI_SND_OFF);
    }

    if (state_changed) settle_ms = 260u;
    int can_idle = (async_io && !cat_dump && !scan_job && !arch_job && !drop_job && !wants_text && settle_ms == 0u &&
                    !dp_catalog_ui_is_animating(ui) && !ev.mouse_down && !ev.finger.down &&
                    act == DP_CATALOG_ACT_NONE) ? 1 : 0;
    if (can_idle) {
      (void)dp_host_wait_event_timeout(host, upd_job ? 100 : 250);
      last_frame_ns = dp_host_now_ns();
      dt_ms = 16u;
      continue;
    }

    uint32_t tick_dt = (opts->headless || opts_script_active(opts)) ? 16u : dt_ms;
    dp_catalog_ui_tick(ui, &cat, tick_dt);

    dp_frame frame;
    dp_catalog_ui_render(ui, &cat, &frame);
    if (!ui_present(host, &frame, tick_dt)) {
      exit_code = 1;
      break;
    }
    if (cat_dump) write_frame_pixels(cat_dump, host, &frame);
    if (settle_ms > tick_dt) settle_ms -= tick_dt;
    else settle_ms = 0u;

    if (act == DP_CATALOG_ACT_QUIT) break;

    int opening_child =
      (act == DP_CATALOG_ACT_CONTROLS && game_idx >= 0 && (uint32_t)game_idx < cat.count) ||
      (act == DP_CATALOG_ACT_GET_GAMES) ||
      (act == DP_CATALOG_ACT_SETTINGS) ||
      (act == DP_CATALOG_ACT_ABOUT) ||
      (act == DP_CATALOG_ACT_PROFILE) ||
      (act == DP_CATALOG_ACT_REPORT && last_session && last_session->frames > 0u) ||
      (act == DP_CATALOG_ACT_ACHIEVEMENTS && game_idx >= 0 && (uint32_t)game_idx < cat.count) ||
      (act == DP_CATALOG_ACT_VIEWER && game_idx >= 0 && (uint32_t)game_idx < cat.count) ||
      ((act == DP_CATALOG_ACT_COPIES || act == DP_CATALOG_ACT_SETUP_TO_PLAY) &&
       game_idx >= 0 && (uint32_t)game_idx < cat.count) ||
      ((act == DP_CATALOG_ACT_PLAY || act == DP_CATALOG_ACT_QUICK_PLAY) &&
       game_idx >= 0 && (uint32_t)game_idx < cat.count);
    if (!opening_child) {
      const char *scr = (ui->pane == DP_CATALOG_VIEW_INSPECT) ? (ui->ins_is_make ? "make" : "inspect") : "catalog";
      emit_ui_trace(host, theme, scr, NULL, NULL, NULL);
    }
    if (!scan_job) {
      const char *at = ui->selected >= 0 && (uint32_t)ui->selected < cat.count ? cat.games[ui->selected].game_id : NULL;
      if (act == DP_CATALOG_ACT_SETTINGS) place_is("settings", NULL);
      else if (act == DP_CATALOG_ACT_ABOUT) place_is("about", NULL);
      else if (act == DP_CATALOG_ACT_PROFILE) place_is("profile", NULL);
      else if (act == DP_CATALOG_ACT_ACHIEVEMENTS) place_is("achievements", at);
      else if (act == DP_CATALOG_ACT_PLAY || act == DP_CATALOG_ACT_QUICK_PLAY) place_is("playing", at);
      else if (ui->pane == DP_CATALOG_VIEW_INSPECT && at) place_is(ui->ins_is_make ? "make" : "game", at);
      else place_is(ui->tab_idx == 1 ? "make" : "", NULL);
    }

    if (opening_child && prev_search_active) {
      dp_host_set_text_input(host, 0);
      prev_search_active = 0;
    }

    int keyed_open = (keys != 0u && !eff_clicked) ? 1 : 0;
    int returned_from_child = 0;

    if (act == DP_CATALOG_ACT_CONTROLS && game_idx >= 0 && (uint32_t)game_idx < cat.count) {
      int closed = 0;
      int cres = run_catalog_game_controls(
        host, &cat.games[game_idx], profile, use_profile, controls, theme, opts,
        &script_pos, cap_steps, cap_count, &cap_pos, ctrl_dump, &frame, keyed_open, &closed
      );
      if (closed || cres < 0) {
        if (cres < 0) exit_code = 1;
        break;
      }
      returned_from_child = 1;
    } else if (act == DP_CATALOG_ACT_GET_GAMES) {
      char mod_target_dir[4096];
      resolve_primary_modules_dir(opts, profile, use_profile, mod_target_dir, sizeof mod_target_dir);
      const char *rurl = sources_spec(opts, profile, use_profile);
      int closed = 0;
      int installed_any = 0;
      int dres = run_downloads_screen(
        host, rurl, mod_target_dir, profile, use_profile, theme, opts, &script_pos, dl_dump,
        &frame, keyed_open, &installed_any, &closed
      );
      if (closed || dres < 0) {
        if (dres < 0) exit_code = 1;
        break;
      }
      if (installed_any) {
        dp_catalog_scan_dirs(&cat, scan_dirs, scan_count, opts->entries_dir, use_profile ? profile : NULL, store_path);
        dp_catalog_sync_achievements(&cat, achievements);
        dp_catalog_ui_reclamp(ui, &cat);
        if (theme) dp_catalog_ui_set_theme(ui, theme->pref, theme->mode);
        sync_catalog_ui_look(ui, profile, use_profile);
        dp_catalog_ui_set_note(ui, "Signed module installed.", 0);
      }
      returned_from_child = 1;
    } else if (act == DP_CATALOG_ACT_SETTINGS) {
      int closed = 0;
      const uint32_t *bare = take_bare_menu(ui, &cat, &frame);
      settings_catalog_refresh_ctx rctx = { host, ui, &cat, profile, use_profile, theme };
      int sres = run_settings_screen(
        host, opts, profile, auth, use_profile, controls, achievements, ach_store_path, &cat,
        theme, &script_pos, cap_steps, cap_count, &cap_pos, settings_dump, ctrl_dump,
        &frame, bare, refresh_catalog_underlay_cb, &rctx, keyed_open, &closed
      );
      if (closed || sres < 0) {
        if (sres < 0) exit_code = 1;
        break;
      }
      returned_from_child = 1;
    } else if (act == DP_CATALOG_ACT_ABOUT) {
      int closed = 0, open_prof = 0;
      const uint32_t *bare = take_bare_menu(ui, &cat, &frame);
      int ares = run_about_screen(
        host, opts, profile, use_profile, theme, &script_pos, about_dump, &frame, bare,
        DP_ABOUT_SEC_DREAMPORT, keyed_open, &open_prof, &closed
      );
      if (closed || ares < 0) {
        if (ares < 0) exit_code = 1;
        break;
      }
      if (open_prof) {
        int inst = 0;
        int pres = run_profile_screen(
          host, opts, profile, auth, use_profile, controls, achievements, ach_store_path, &cat,
          theme, &script_pos, profile_dump, ach_dump, dl_dump, &frame, bare, 1, ui, NULL, keyed_open, &inst, &closed
        );
        if (closed || pres < 0) {
          if (pres < 0) exit_code = 1;
          break;
        }
        if (inst) {
          dp_catalog_scan_dirs(&cat, scan_dirs, scan_count, opts->entries_dir, use_profile ? profile : NULL, store_path);
          dp_catalog_sync_achievements(&cat, achievements);
          dp_catalog_ui_reclamp(ui, &cat);
          if (theme) dp_catalog_ui_set_theme(ui, theme->pref, theme->mode);
          sync_catalog_ui_look(ui, profile, use_profile);
          dp_catalog_ui_set_note(ui, "Signed module installed.", 0);
        }
      }
      returned_from_child = 1;
    } else if (act == DP_CATALOG_ACT_PROFILE) {
      int closed = 0, inst = 0;
      const uint32_t *bare = take_bare_menu(ui, &cat, &frame);
      int pres = run_profile_screen(
        host, opts, profile, auth, use_profile, controls, achievements, ach_store_path, &cat,
        theme, &script_pos, profile_dump, ach_dump, dl_dump, &frame, bare, 0, ui, NULL, keyed_open, &inst, &closed
      );
      if (closed || pres < 0) {
        if (pres < 0) exit_code = 1;
        break;
      }
      if (inst) {
        dp_catalog_scan_dirs(&cat, scan_dirs, scan_count, opts->entries_dir, use_profile ? profile : NULL, store_path);
        dp_catalog_sync_achievements(&cat, achievements);
        dp_catalog_ui_reclamp(ui, &cat);
        if (theme) dp_catalog_ui_set_theme(ui, theme->pref, theme->mode);
        sync_catalog_ui_look(ui, profile, use_profile);
        dp_catalog_ui_set_note(ui, "Signed module installed.", 0);
      }
      returned_from_child = 1;
    } else if (act == DP_CATALOG_ACT_COPY_TEXT && ui->copy_text[0]) {
      (void)dp_host_set_clipboard_text(host, ui->copy_text);
      ui->copy_text[0] = '\0';
      continue;
    } else if (act == DP_CATALOG_ACT_OPEN_URL && ui->open_url[0]) {
      if (!opts->headless && !dp_host_open_url(host, ui->open_url)) {
        dp_catalog_ui_set_note(ui, "Could not open link in browser.", 1);
      }
      ui->open_url[0] = '\0';
      continue;
    } else if (act == DP_CATALOG_ACT_REPORT) {
      if (!last_session || last_session->frames == 0u) {
        dp_catalog_ui_set_note(ui, "Play a game first, then report a problem.", 1);
        continue;
      }
      int closed = 0;
      int rres = run_report_screen(
        host, last_session, profile, auth, use_profile, theme, opts, 0, &script_pos, report_dump,
        &frame, keyed_open, &closed
      );
      if (closed || rres < 0) {
        if (rres < 0) exit_code = 1;
        break;
      }
      returned_from_child = 1;
    } else if (act == DP_CATALOG_ACT_ACHIEVEMENTS && game_idx >= 0 && (uint32_t)game_idx < cat.count) {
      int closed = 0;
      int ares = run_achievements_screen(
        host, &cat.games[game_idx], achievements, theme, opts, &script_pos, ach_dump,
        &frame, ui, keyed_open, &closed
      );
      if (closed || ares < 0) {
        if (ares < 0) exit_code = 1;
        break;
      }
      returned_from_child = 1;
    } else if (act == DP_CATALOG_ACT_VIEWER && game_idx >= 0 && (uint32_t)game_idx < cat.count) {
      int closed = 0;
      int vres = run_catalog_game_viewer(
        host, &cat.games[game_idx], profile, use_profile, store_path, theme, opts,
        &script_pos, viewer_dump, &frame, keyed_open, &closed
      );
      if (closed || vres < 0) {
        if (vres < 0) exit_code = 1;
        break;
      }
      returned_from_child = 1;
    } else if ((act == DP_CATALOG_ACT_COPIES || act == DP_CATALOG_ACT_SETUP_TO_PLAY ||
                (act == DP_CATALOG_ACT_QUICK_PLAY && game_idx >= 0 && (uint32_t)game_idx < cat.count &&
                 !cat.games[game_idx].copies_ready)) &&
               game_idx >= 0 && (uint32_t)game_idx < cat.count) {
      int closed = 0;
      dp_frame setup_frame;
      uint32_t *setup_px = NULL;
      memset(&setup_frame, 0, sizeof setup_frame);
      int sres = run_catalog_game_setup(
        host, &cat.games[game_idx], profile, use_profile, store_path, controls, theme, opts,
        &script_pos, cap_steps, cap_count, &cap_pos, setup_dump, ctrl_dump, viewer_dump,
        &frame, keyed_open, &setup_frame, &setup_px, &closed
      );
      if (closed || sres < 0) {
        free(setup_px);
        if (sres < 0) exit_code = 1;
        break;
      }
      int should_play = (sres == 1 && cat.games[game_idx].copies_ready);
      if (should_play) {
        int fatal = 0;
        int ok = play_catalog_game_and_return(
          host, &cat, ui, game_idx, profile, auth, use_profile, store_path, controls, achievements,
          theme, opts, game_dump, game_sound, &frame, setup_frame.pixels ? &setup_frame : &frame,
          &hcfg, &last_session, &script_pos, &last_frame_ns, &dt_ms, &fatal
        );
        free(setup_px);
        if (!ok) {
          if (fatal) exit_code = 1;
          break;
        }
        sync_catalog_meta_to_ui(ui, &cat, has_upd_res ? upd_res : NULL);
        dp_catalog_ui_reclamp(ui, &cat);
        local_menu_sounds = s_menu_sounds;
        settle_ms = 260u;
        continue;
      }
      free(setup_px);
      returned_from_child = 1;
    } else if ((act == DP_CATALOG_ACT_PLAY || act == DP_CATALOG_ACT_QUICK_PLAY) &&
               game_idx >= 0 && (uint32_t)game_idx < cat.count) {
      int fatal = 0;
      if (!play_catalog_game_and_return(
            host, &cat, ui, game_idx, profile, auth, use_profile, store_path, controls, achievements,
            theme, opts, game_dump, game_sound, &frame, &frame, &hcfg, &last_session, &script_pos,
            &last_frame_ns, &dt_ms, &fatal
          )) {
        if (fatal) exit_code = 1;
        break;
      }
      sync_catalog_meta_to_ui(ui, &cat, has_upd_res ? upd_res : NULL);
      dp_catalog_ui_reclamp(ui, &cat);
      local_menu_sounds = s_menu_sounds;
      settle_ms = 260u;
      continue;
    }

    if (returned_from_child) {
      local_menu_sounds = (use_profile && profile) ? (profile->settings.menu_sounds ? 1 : 0) : s_menu_sounds;
      s_menu_sounds = local_menu_sounds;
      if (theme) dp_catalog_ui_set_theme(ui, theme->pref, theme->mode);
      sync_catalog_ui_look(ui, profile, use_profile);
      sync_catalog_meta_to_ui(ui, &cat, has_upd_res ? upd_res : NULL);
      dp_catalog_ui_reclamp(ui, &cat);
      if (s_ui_script && s_ui_script->done) break;
      catalog_host_config_for(host, opts, theme, &hcfg);
      if (!dp_host_reconfigure(host, &hcfg, err, sizeof err)) {
        fprintf(stderr, "%s\n", err);
        exit_code = 1;
        break;
      }
      last_frame_ns = 0ULL;
      dt_ms = 16u;
      settle_ms = 260u;
      continue;
    }

    if (!opts_script_active(opts)) dp_host_pace_ui_frame(host, &last_frame_ns, &dt_ms);
  }

  flush_settings_save(1);
  if (prev_search_active) dp_host_set_text_input(host, 0);
  catalog_scan_job_cancel(scan_job);
  update_check_job_cancel(upd_job);
  free(upd_res);
  profile_archive_job_cancel(arch_job);
  catalog_drop_job_cancel(drop_job);
  s_trace_cat_ui = NULL;
  s_trace_cat = NULL;

  if (cat_dump) fclose(cat_dump);
  if (setup_dump) fclose(setup_dump);
  if (ctrl_dump) fclose(ctrl_dump);
  if (ach_dump) fclose(ach_dump);
  if (settings_dump) fclose(settings_dump);
  if (about_dump) fclose(about_dump);
  if (profile_dump) fclose(profile_dump);
  if (report_dump) fclose(report_dump);
  if (viewer_dump) fclose(viewer_dump);
  if (dl_dump) fclose(dl_dump);
  if (game_dump) fclose(game_dump);
  if (game_sound) fclose(game_sound);
  dp_report_session_free(last_session);
  free(last_session);
  dp_catalog_ui_free(ui);
  free(ui);
  dp_host_close(host);
  dp_catalog_free(&cat);
  return exit_code;
}

static int parse_window_size_arg(const char *arg, int *out_w, int *out_h) {
  int w = 0, h = 0;
  char extra = '\0';
  if (!arg || sscanf(arg, "%dx%d%c", &w, &h, &extra) != 2) return 0;
  if (w < 1 || h < 1 || w > 8192 || h > 8192) return 0;
  *out_w = w;
  *out_h = h;
  return 1;
}

#ifndef _WIN32
static void on_hang_up(int sig) {
  (void)sig;
}
#endif

static int dp_launcher_main(int argc, char **argv) {
  s_saved_argc = argc;
  s_saved_argv = argv;
  (void)signal(SIGINT, on_term_signal);
  (void)signal(SIGTERM, on_term_signal);
#ifndef _WIN32
  /* A server that hangs up while it's written to is an error to read, not the end of the launcher. SIG_IGN would do
     too, but the programs the launcher opens, such as the browser, would start with it. */
  (void)signal(SIGPIPE, on_hang_up);
#endif
  dp_host_init_platform();
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
      usage(argv[0]);
      return 0;
    }
  }

  launcher_opts *opts = (launcher_opts *)calloc(1u, sizeof *opts);
  dp_profile *profile = (dp_profile *)calloc(1u, sizeof *profile);
  dp_profile_auth *auth = (dp_profile_auth *)calloc(1u, sizeof *auth);
  if (!opts || !profile || !auth) {
    free(auth);
    free(profile);
    free(opts);
    return 1;
  }
  opts->start_point = "";
  opts->remember_opt = 1;
  opts->volume = 1.0f;
  opts->display_scale = DP_DISPLAY_SCALE_1X;
  opts->touch_mode = DP_TOUCH_MODE_AUTO;
  opts->touch_opacity = DP_TOUCH_OPACITY_DEFAULT;
  opts->max_frames = -1;
  opts->stop_at = -1;

  int rc = 0;
  dp_controls_store *controls = NULL;
  dp_achievements_store achievements;
  int achievements_inited = 0;
  ui_script_state ui_script;
  memset(&ui_script, 0, sizeof ui_script);

  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--profile") == 0 && i + 1 < argc) {
      opts->profile_arg = argv[++i];
    } else if (strcmp(argv[i], "--console") == 0 && i + 1 < argc) {
      opts->console_arg = argv[++i];
    } else if (strcmp(argv[i], "--modules-dir") == 0 && i + 1 < argc) {
      if (opts->modules_dir_count >= MAX_MODULE_DIRS) {
        fprintf(stderr, "too many --modules-dir arguments\n");
        rc = 2;
        goto done;
      }
      opts->modules_dirs[opts->modules_dir_count++] = argv[++i];
    } else if (strcmp(argv[i], "--entries-dir") == 0 && i + 1 < argc) {
      opts->entries_dir = argv[++i];
    } else if (strcmp(argv[i], "--open") == 0 && i + 1 < argc) {
      opts->open_place = argv[++i];
    } else if (strcmp(argv[i], "--media-dir") == 0 && i + 1 < argc) {
      opts->media_dir = argv[++i];
    } else if (strcmp(argv[i], "--dump-catalog") == 0 && i + 1 < argc) {
      opts->dump_catalog_path = argv[++i];
    } else if (strcmp(argv[i], "--save") == 0 && i + 1 < argc) {
      opts->save_path = argv[++i];
    } else if (strcmp(argv[i], "--start-point") == 0 && i + 1 < argc) {
      opts->start_point = argv[++i];
    } else if (strcmp(argv[i], "--copies-store") == 0 && i + 1 < argc) {
      opts->copies_store_arg = argv[++i];
    } else if (strcmp(argv[i], "--setup") == 0) {
      opts->show_setup = 1;
    } else if (strcmp(argv[i], "--controls") == 0) {
      opts->show_controls = 1;
    } else if (strcmp(argv[i], "--achievements") == 0) {
      opts->show_achievements = 1;
    } else if (strcmp(argv[i], "--settings") == 0) {
      opts->show_settings = 1;
    } else if (strcmp(argv[i], "--about") == 0) {
      opts->show_about = 1;
    } else if (strcmp(argv[i], "--show-profile") == 0) {
      opts->show_profile = 1;
    } else if (strcmp(argv[i], "--player") == 0 && i + 1 < argc) {
      opts->player_arg = argv[++i];
    } else if (strcmp(argv[i], "--viewer") == 0) {
      opts->show_viewer = 1;
    } else if (strcmp(argv[i], "--viewer-info") == 0) {
      opts->viewer_info = 1;
    } else if (strcmp(argv[i], "--achievements-store") == 0 && i + 1 < argc) {
      opts->achievements_store_arg = argv[++i];
    } else if (strcmp(argv[i], "--dump-achievements") == 0 && i + 1 < argc) {
      opts->dump_achievements_path = argv[++i];
    } else if (strcmp(argv[i], "--dump-settings") == 0 && i + 1 < argc) {
      opts->dump_settings_path = argv[++i];
    } else if (strcmp(argv[i], "--dump-pause") == 0 && i + 1 < argc) {
      opts->dump_pause_path = argv[++i];
    } else if (strcmp(argv[i], "--dump-stopped") == 0 && i + 1 < argc) {
      opts->dump_stopped_path = argv[++i];
    } else if (strcmp(argv[i], "--dump-about") == 0 && i + 1 < argc) {
      opts->dump_about_path = argv[++i];
    } else if (strcmp(argv[i], "--dump-profile") == 0 && i + 1 < argc) {
      opts->dump_profile_path = argv[++i];
    } else if (strcmp(argv[i], "--dump-report") == 0 && i + 1 < argc) {
      opts->dump_report_path = argv[++i];
    } else if (strcmp(argv[i], "--dump-viewer") == 0 && i + 1 < argc) {
      opts->dump_viewer_path = argv[++i];
    } else if (strcmp(argv[i], "--allow-unsigned") == 0) {
      opts->allow_unsigned = 1;
    } else if (strcmp(argv[i], "--trust-pubkey") == 0 && i + 1 < argc) {
      snprintf(opts->trust_pubkey_hex, sizeof opts->trust_pubkey_hex, "%s", argv[++i]);
      opts->trust_pubkey_set = 1;
    } else if (strcmp(argv[i], "--releases-url") == 0 && i + 1 < argc) {
      if (!dp_profile_normalize_releases_url(argv[++i], opts->releases_url_arg, sizeof opts->releases_url_arg)) {
        fprintf(stderr, "invalid --releases-url (use https://... or http://127.0.0.1/localhost)\n");
        rc = 2;
        goto done;
      }
      opts->releases_url_set = 1;
    } else if (strcmp(argv[i], "--source") == 0 && i + 1 < argc && strcmp(argv[i + 1], "default") == 0) {
      i++;
      opts->sources_reset = 1;
      opts->sources_count = 0;
      opts->sources_arg[0] = '\0';
    } else if (strcmp(argv[i], "--source") == 0 && i + 1 < argc) {
      char norm[DP_PROFILE_SOURCE_MAX];
      if (!dp_profile_normalize_source(argv[++i], norm, sizeof norm)) {
        fprintf(stderr, "invalid --source (use https://..., http://127.0.0.1/localhost, rad:<rid>, rad://<seed>/<rid>, a folder's full path, or default)\n");
        rc = 2;
        goto done;
      }
      if (opts->sources_count >= (int)DP_PROFILE_MAX_SOURCES) {
        fprintf(stderr, "too many --source (at most %u)\n", (unsigned)DP_PROFILE_MAX_SOURCES);
        rc = 2;
        goto done;
      }
      size_t used = strlen(opts->sources_arg);
      snprintf(opts->sources_arg + used, sizeof opts->sources_arg - used, "%s%s", used ? "\n" : "", norm);
      opts->sources_count++;
    } else if (strcmp(argv[i], "--get-games") == 0) {
      opts->show_get_games = 1;
    } else if (strcmp(argv[i], "--version") == 0) {
      opts->show_version = 1;
    } else if (strcmp(argv[i], "--update-launcher") == 0) {
      opts->update_launcher = 1;
    } else if (strcmp(argv[i], "--same-process") == 0) {
      opts->same_process = 1;
    } else if (strcmp(argv[i], "--self-path") == 0 && i + 1 < argc) {
      opts->self_path_arg = argv[++i];
    } else if (strcmp(argv[i], "--install-game") == 0 && i + 1 < argc) {
      opts->install_game_id = argv[++i];
    } else if (strcmp(argv[i], "--dump-downloads") == 0 && i + 1 < argc) {
      opts->dump_downloads_path = argv[++i];
    } else if (strcmp(argv[i], "--save-report") == 0 && i + 2 < argc) {
      if (!dp_report_reason_parse(argv[i + 1], &opts->save_report_reason)) {
        fprintf(stderr, "invalid --save-report reason (expected looked, sounded, stopped, or other)\n");
        rc = 2;
        goto done;
      }
      opts->save_report_path = argv[i + 2];
      opts->save_report_set = 1;
      i += 2;
    } else if (strcmp(argv[i], "--send-report") == 0 && i + 1 < argc) {
      if (!dp_report_reason_parse(argv[++i], &opts->send_report_reason)) {
        fprintf(stderr, "invalid --send-report reason (expected looked, sounded, stopped, or other)\n");
        rc = 2;
        goto done;
      }
      opts->send_report_set = 1;
    } else if (strcmp(argv[i], "--export-profile") == 0 && i + 1 < argc) {
      opts->export_profile_path = argv[++i];
    } else if (strcmp(argv[i], "--import-profile") == 0 && i + 1 < argc) {
      opts->import_profile_path = argv[++i];
    } else if (strcmp(argv[i], "--server-url") == 0 && i + 1 < argc) {
      if (!dp_profile_normalize_server_url(argv[++i], opts->server_url_arg, sizeof opts->server_url_arg)) {
        fprintf(stderr, "invalid --server-url (use https://... or http://127.0.0.1/localhost)\n");
        rc = 2;
        goto done;
      }
      opts->server_url_set = 1;
    } else if (strcmp(argv[i], "--sync") == 0) {
      opts->sync_now = 1;
    } else if (strcmp(argv[i], "--sign-out") == 0) {
      opts->sign_out_cmd = 1;
    } else if (strcmp(argv[i], "--sync-enable") == 0) {
      opts->sync_enable_cmd = 1;
      opts->sync_disable_cmd = 0;
    } else if (strcmp(argv[i], "--sync-disable") == 0) {
      opts->sync_disable_cmd = 1;
      opts->sync_enable_cmd = 0;
    } else if (strcmp(argv[i], "--remember") == 0) {
      opts->remember_opt = 1;
    } else if (strcmp(argv[i], "--no-remember") == 0) {
      opts->remember_opt = 0;
    } else if (strcmp(argv[i], "--forget-copies") == 0) {
      opts->forget_copies = 1;
    } else if (strcmp(argv[i], "--drop") == 0 && i + 1 < argc) {
      if (opts->drop_count >= MAX_DROPS) {
        fprintf(stderr, "too many --drop arguments\n");
        rc = 2;
        goto done;
      }
      opts->drop_paths[opts->drop_count++] = argv[++i];
    } else if (strcmp(argv[i], "--ui-keys") == 0 && i + 1 < argc) {
      opts->ui_keys_script = argv[++i];
    } else if (strcmp(argv[i], "--ui-script") == 0 && i + 1 < argc) {
      opts->ui_script_path = argv[++i];
    } else if (strcmp(argv[i], "--trace-ui") == 0 && i + 1 < argc) {
      opts->trace_ui_path = argv[++i];
    } else if (strcmp(argv[i], "--view-motion") == 0) {
      opts->view_motion = 1;
    } else if (strcmp(argv[i], "--capture-keys") == 0 && i + 1 < argc) {
      opts->capture_keys_script = argv[++i];
    } else if (strcmp(argv[i], "--dump-setup") == 0 && i + 1 < argc) {
      opts->dump_setup_path = argv[++i];
    } else if (strcmp(argv[i], "--dump-controls") == 0 && i + 1 < argc) {
      opts->dump_controls_path = argv[++i];
    } else if (strcmp(argv[i], "--hold-key") == 0 && i + 1 < argc) {
      dp_key_code hk = dp_key_from_id(argv[++i]);
      if (hk == DP_KEY_NONE || opts->hold_key_count >= MAX_HOLDS) {
        fprintf(stderr, "invalid --hold-key value\n");
        rc = 2;
        goto done;
      }
      opts->hold_keys[opts->hold_key_count++] = hk;
    } else if (strcmp(argv[i], "--hold-pad") == 0 && i + 1 < argc) {
      dp_pad_code hp = dp_pad_from_id(argv[++i]);
      if (hp == DP_PAD_NONE || opts->hold_pad_count >= MAX_HOLDS) {
        fprintf(stderr, "invalid --hold-pad value\n");
        rc = 2;
        goto done;
      }
      opts->hold_pads[opts->hold_pad_count++] = hp;
    } else if (strcmp(argv[i], "--optional") == 0 && i + 1 < argc) {
      if (opts->optional_count >= MAX_OPTIONALS || !parse_kv(argv[++i], &opts->optionals[opts->optional_count])) {
        fprintf(stderr, "invalid --optional argument\n");
        rc = 2;
        goto done;
      }
      opts->optional_count++;
    } else if (strcmp(argv[i], "--extra") == 0 && i + 1 < argc) {
      if (opts->extra_count >= MAX_EXTRAS || !parse_kv(argv[++i], &opts->extras[opts->extra_count])) {
        fprintf(stderr, "invalid --extra argument\n");
        rc = 2;
        goto done;
      }
      opts->extra_count++;
    } else if (strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
      opts->window_scale = atoi(argv[++i]);
      if (opts->window_scale <= 0 || opts->window_scale > 16) {
        fprintf(stderr, "invalid --scale value\n");
        rc = 2;
        goto done;
      }
      opts->scale_set = 1;
    } else if (strcmp(argv[i], "--integer-scale") == 0) {
      opts->integer_scale = 1;
      opts->int_scale_set = 1;
      if (!opts->display_scale_set) opts->display_scale = DP_DISPLAY_SCALE_AUTO;
    } else if (strcmp(argv[i], "--display-scale") == 0 && i + 1 < argc) {
      int ok = 0;
      opts->display_scale = dp_display_scale_parse(argv[++i], &ok);
      if (!ok) {
        fprintf(stderr, "invalid --display-scale value (expected 1x, 2x, 3x, 4x, auto, or fit)\n");
        rc = 2;
        goto done;
      }
      opts->display_scale_set = 1;
      opts->integer_scale = (opts->display_scale != DP_DISPLAY_SCALE_FIT) ? 1 : 0;
      opts->int_scale_set = 1;
    } else if (strcmp(argv[i], "--volume") == 0 && i + 1 < argc) {
      char *end = NULL;
      opts->volume = strtof(argv[++i], &end);
      if (!end || *end != '\0' || !isfinite(opts->volume) || opts->volume < 0.0f || opts->volume > 2.0f) {
        fprintf(stderr, "invalid --volume value (expected 0.0 to 2.0)\n");
        rc = 2;
        goto done;
      }
      opts->volume_set = 1;
    } else if (strcmp(argv[i], "--mute") == 0) {
      opts->muted = 1;
      opts->mute_set = 1;
    } else if (strcmp(argv[i], "--theme") == 0 && i + 1 < argc) {
      int ok = 0;
      opts->theme_pref = dp_theme_pref_parse(argv[++i], &ok);
      if (!ok) {
        fprintf(stderr, "invalid --theme value (expected system, light, or dark)\n");
        rc = 2;
        goto done;
      }
      opts->theme_set = 1;
    } else if (strcmp(argv[i], "--system-theme") == 0 && i + 1 < argc) {
      int ok = 0;
      opts->sys_theme = dp_system_theme_parse(argv[++i], &ok);
      if (!ok || opts->sys_theme == DP_SYSTEM_THEME_UNKNOWN) {
        fprintf(stderr, "invalid --system-theme value (expected light or dark)\n");
        rc = 2;
        goto done;
      }
      opts->sys_theme_set = 1;
    } else if (strcmp(argv[i], "--gpu") == 0 && i + 1 < argc) {
      if (!dp_gpu_parse_mode(argv[++i], &opts->gpu_mode)) {
        fprintf(stderr, "invalid --gpu mode (expected auto, sdl3, gles2, or software)\n");
        rc = 2;
        goto done;
      }
    } else if (strcmp(argv[i], "--draw-menus") == 0 && i + 1 < argc) {
      const char *by = argv[++i];
      if (strcmp(by, "auto") == 0) opts->menu_drawing = DP_MENU_DRAWING_AUTO;
      else if (strcmp(by, "processor") == 0) opts->menu_drawing = DP_MENU_DRAWING_PROCESSOR;
      else if (strcmp(by, "card") == 0) opts->menu_drawing = DP_MENU_DRAWING_CARD;
      else {
        fprintf(stderr, "invalid --draw-menus value (expected auto, processor, or card)\n");
        rc = 2;
        goto done;
      }
    } else if (strcmp(argv[i], "--touch-controls") == 0 && i + 1 < argc) {
      if (!dp_touch_parse_mode(argv[++i], &opts->touch_mode)) {
        fprintf(stderr, "invalid --touch-controls mode (expected auto, on, or off)\n");
        rc = 2;
        goto done;
      }
      opts->touch_mode_set = 1;
    } else if (strcmp(argv[i], "--touch-opacity") == 0 && i + 1 < argc) {
      char *end = NULL;
      long val = strtol(argv[++i], &end, 10);
      if (!end || *end != '\0' || val < DP_TOUCH_OPACITY_MIN || val > DP_TOUCH_OPACITY_MAX) {
        fprintf(stderr, "invalid --touch-opacity value (expected 20 to 100)\n");
        rc = 2;
        goto done;
      }
      opts->touch_opacity = dp_touch_clamp_opacity((int)val);
      opts->touch_opacity_set = 1;
    } else if (strcmp(argv[i], "--window-size") == 0 && i + 1 < argc) {
      if (!parse_window_size_arg(argv[++i], &opts->headless_win_w, &opts->headless_win_h)) {
        fprintf(stderr, "invalid --window-size (expected WxH between 1 and 8192)\n");
        rc = 2;
        goto done;
      }
    } else if (strcmp(argv[i], "--ui-scale") == 0 && i + 1 < argc) {
      char *end = NULL;
      double val = strtod(argv[++i], &end);
      if (end == argv[i] || *end != '\0' || !(val >= 1.0 && val <= 8.0)) {
        fprintf(stderr, "invalid --ui-scale value (expected 1 to 8)\n");
        rc = 2;
        goto done;
      }
      opts->ui_scale = (float)val;
    } else if (strcmp(argv[i], "--ui-size") == 0 && i + 1 < argc) {
      if (!parse_window_size_arg(argv[++i], &opts->headless_win_w, &opts->headless_win_h)) {
        fprintf(stderr, "invalid --ui-size (expected WxH between 1 and 8192)\n");
        rc = 2;
        goto done;
      }
      opts->headless = 1;
      opts->ui_native = 1;
    } else if (strcmp(argv[i], "--input-mode") == 0 && i + 1 < argc) {
      const char *im = argv[++i];
      if (strcmp(im, "keys") == 0) opts->input_mode = DP_UI_INPUT_KEYS;
      else if (strcmp(im, "pad") == 0) opts->input_mode = DP_UI_INPUT_PAD;
      else if (strcmp(im, "touch") == 0) opts->input_mode = DP_UI_INPUT_TOUCH;
      else {
        fprintf(stderr, "invalid --input-mode (expected keys, pad, or touch)\n");
        rc = 2;
        goto done;
      }
      opts->input_mode_set = 1;
    } else if (strcmp(argv[i], "--headless") == 0) {
      opts->headless = 1;
    } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
      opts->max_frames = atoll(argv[++i]);
      if (opts->max_frames < 0) {
        fprintf(stderr, "invalid --frames count\n");
        rc = 2;
        goto done;
      }
    } else if (strcmp(argv[i], "--buttons") == 0 && i + 1 < argc) {
      opts->buttons_path = argv[++i];
    } else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) {
      opts->dump_path = argv[++i];
    } else if (strcmp(argv[i], "--stop-at") == 0 && i + 1 < argc) {
      opts->stop_at = atoll(argv[++i]);
    } else if (strcmp(argv[i], "--dump-sound") == 0 && i + 1 < argc) {
      opts->dump_sound_path = argv[++i];
    } else if (argv[i][0] != '-') {
      if (!opts->module_path) {
        opts->module_path = argv[i];
      } else {
        if (opts->pos_copy_count >= MAX_POS_COPIES) {
          fprintf(stderr, "too many positional copy files\n");
          rc = 2;
          goto done;
        }
        opts->pos_copies[opts->pos_copy_count++] = argv[i];
      }
    } else {
      fprintf(stderr, "unknown or incomplete option: %s\n", argv[i]);
      usage(argv[0]);
      rc = 2;
      goto done;
    }
  }

  if (opts->show_version) {
    printf("dreamports-launcher %s (%s)\n", DP_LAUNCHER_VERSION, dp_verify_target_triple());
    rc = 0;
    goto done;
  }

  if (opts->self_path_arg && opts->self_path_arg[0]) {
    snprintf(opts->self_exe_path, sizeof opts->self_exe_path, "%s", opts->self_path_arg);
  } else {
    (void)dp_downloads_current_exe_path(argv[0], opts->self_exe_path, sizeof opts->self_exe_path);
  }
  dp_downloads_cleanup_old_launcher(opts->self_exe_path);

  char err[512];
  dp_verify_policy vpol;
  dp_verify_policy_default(&vpol);
  vpol.allow_unsigned = opts->allow_unsigned ? 1 : 0;
  if (opts->trust_pubkey_set && !dp_verify_policy_set_hex_pubkey(&vpol, opts->trust_pubkey_hex, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    rc = 2;
    goto done;
  }
  dp_verify_set_global_policy(&vpol);

  const char *env_profile = getenv("DREAMPORTS_PROFILE");
  int use_profile = (opts->profile_arg && opts->profile_arg[0]) || (env_profile && env_profile[0]) ||
                    (!opts->headless) || opts->export_profile_path || opts->import_profile_path ||
                    opts->sync_now || opts->sign_out_cmd || opts->sync_enable_cmd || opts->sync_disable_cmd;
  if (use_profile) {
    char pdir[DP_PROFILE_PATH_MAX];
    int archive_cli_only = (opts->export_profile_path || opts->import_profile_path) ? 1 : 0;
    const char *plat_pdir = (!opts->profile_arg || !opts->profile_arg[0]) ? dp_host_default_profile_dir() : NULL;
    const char *resolved_arg = plat_pdir ? plat_pdir : opts->profile_arg;
    if (!dp_profile_resolve_dir(resolved_arg, pdir, sizeof pdir) ||
        !dp_profile_init(profile, pdir, !archive_cli_only, err, sizeof err) ||
        (!archive_cli_only && !dp_profile_load_settings(profile, err, sizeof err))) {
      fprintf(stderr, "%s\n", err[0] ? err : "failed to initialize profile");
      rc = 1;
      goto done;
    }
    if (!archive_cli_only) {
      (void)dp_profile_load_auth(profile, auth, err, sizeof err);
      int settings_dirty = 0;
      if (opts->server_url_set && strcmp(profile->settings.server_url, opts->server_url_arg) != 0) {
        snprintf(profile->settings.server_url, sizeof profile->settings.server_url, "%s", opts->server_url_arg);
        settings_dirty = 1;
      }
      if (opts->releases_url_set && strcmp(profile->settings.releases_url, opts->releases_url_arg) != 0) {
        snprintf(profile->settings.releases_url, sizeof profile->settings.releases_url, "%s", opts->releases_url_arg);
        settings_dirty = 1;
      }
      /* the sources given are the player's list from now on, in the order given */
      if (opts->sources_count > 0 || opts->sources_reset) {
        dp_profile_settings *st = &profile->settings;
        uint32_t n = 0u;
        for (const char *p = opts->sources_arg; *p && n < DP_PROFILE_MAX_SOURCES;) {
          const char *nl = strchr(p, '\n');
          size_t len = nl ? (size_t)(nl - p) : strlen(p);
          if (len > 0u && len < DP_PROFILE_SOURCE_MAX) {
            memcpy(st->sources[n], p, len);
            st->sources[n][len] = '\0';
            n++;
          }
          p = nl ? nl + 1 : p + len;
        }
        st->source_count = n;
        if (!dp_profile_save_sources(profile, err, sizeof err)) {
          fprintf(stderr, "warning: %s\n", err);
        }
      }
      if (opts->sync_enable_cmd && !profile->settings.sync_enabled) {
        profile->settings.sync_enabled = 1;
        settings_dirty = 1;
      } else if (opts->sync_disable_cmd && profile->settings.sync_enabled) {
        profile->settings.sync_enabled = 0;
        settings_dirty = 1;
      }
      char legacy_copies[DP_COPIES_PATH_MAX];
      if (dp_copies_store_default_path(legacy_copies, sizeof legacy_copies)) {
        (void)dp_profile_migrate_legacy_copies(profile, legacy_copies, err, sizeof err);
      }
      FILE *schk = fopen(profile->settings_path, "rb");
      if (schk) {
        fclose(schk);
        if (settings_dirty) (void)dp_profile_save_settings(profile, err, sizeof err);
      } else {
        (void)dp_profile_save_settings(profile, err, sizeof err);
      }
    }
    if (!opts->volume_set) opts->volume = profile->settings.volume;
    if (!opts->mute_set) opts->muted = profile->settings.muted;
    if (!opts->scale_set) opts->window_scale = profile->settings.window_scale;
    if (!opts->int_scale_set) opts->integer_scale = profile->settings.integer_scale;
    if (!opts->display_scale_set && !opts->int_scale_set && profile->settings.display_scale != DP_DISPLAY_SCALE_LEGACY) {
      opts->display_scale = profile->settings.display_scale;
    }
    if (!opts->touch_opacity_set && profile->settings.touch_opacity > 0) {
      opts->touch_opacity = dp_touch_clamp_opacity(profile->settings.touch_opacity);
    }
    if (!opts->touch_mode_set) {
      opts->touch_mode = (dp_touch_mode)profile->settings.touch_mode;
    }
  }

  if (opts->export_profile_path || opts->import_profile_path) {
    int op_ok = 1;
    dp_profile_archive_summary sum;
    if (opts->export_profile_path) {
      op_ok = dp_profile_export(profile, opts->export_profile_path, &sum, err, sizeof err);
      if (op_ok) {
        printf("Profile exported to %s (%u saves, %u trophies)\n",
               opts->export_profile_path, (unsigned)sum.save_count, (unsigned)sum.achievement_count);
      } else {
        fprintf(stderr, "%s\n", err[0] ? err : "failed to export profile");
      }
    }
    if (op_ok && opts->import_profile_path) {
      op_ok = dp_profile_import(profile, opts->import_profile_path, &sum, err, sizeof err);
      if (op_ok) {
        printf("Profile imported from %s (%u saves, %u new trophies, %u backups)\n",
               opts->import_profile_path, (unsigned)sum.save_count,
               (unsigned)sum.achievement_added, (unsigned)sum.backup_count);
      } else {
        fprintf(stderr, "%s\n", err[0] ? err : "failed to import profile");
      }
    }
    rc = op_ok ? 0 : 1;
    goto done;
  }

  s_ui_opts = opts;
  s_ui_profile = profile;
  s_ui_use_profile = use_profile;
  s_menu_sounds = (use_profile && profile) ? (profile->settings.menu_sounds ? 1 : 0) : 0;
  s_logo_pose = (use_profile && profile) ? dp_logo_pose_parse(profile->settings.logo_pose, NULL) : DP_LOGO_POSE_LEAP;
  s_logo_colour = (use_profile && profile) ? dp_logo_colour_parse(profile->settings.logo_colour, NULL) : DP_LOGO_COLOUR_DEEP;

  controls = (dp_controls_store *)calloc(1u, sizeof *controls);
  if (!controls) {
    rc = 1;
    goto done;
  }
  dp_controls_store_init(controls);
  if (use_profile) {
    if (!dp_controls_load(controls, profile->controls_path, err, sizeof err)) {
      fprintf(stderr, "%s\n", err);
      rc = 1;
      goto done;
    }
  }

  const char *store_path = NULL;
  if (opts->copies_store_arg) {
    store_path = opts->copies_store_arg;
  } else if (use_profile) {
    store_path = profile->copies_path;
  }

  const char *ach_store_path = NULL;
  if (opts->achievements_store_arg) {
    ach_store_path = opts->achievements_store_arg;
  } else if (use_profile) {
    ach_store_path = profile->achievements_path;
  }
  dp_achievements_init(&achievements, ach_store_path);
  achievements_inited = 1;
  if (ach_store_path && !dp_achievements_load(&achievements, ach_store_path, err, sizeof err)) {
    fprintf(stderr, "%s\n", err);
    rc = 1;
    goto done;
  }

  if (opts->sign_out_cmd || opts->sync_now) {
    if (opts->sign_out_cmd) {
      if (!dp_sync_sign_out(profile, auth, err, sizeof err)) {
        fprintf(stderr, "%s\n", err[0] ? err : "failed to sign out");
        rc = 1;
        goto done;
      }
      printf("Signed out\n");
    }
    if (opts->sync_now) {
      dp_sync_result sres;
      if (!dp_sync_achievements(profile, auth, &achievements, &sres, err, sizeof err)) {
        fprintf(stderr, "%s\n", err[0] ? err : "sync failed");
        rc = 1;
        goto done;
      }
      if (sres.synced) {
        printf("Sync complete (%d new from profile)\n", sres.pulled_count);
      } else {
        printf("Sync is off (0 network requests)\n");
      }
    }
    rc = 0;
    goto done;
  }

  launcher_theme_state theme;
  memset(&theme, 0, sizeof theme);
  theme.pref = use_profile ? dp_theme_pref_parse(profile->settings.theme, NULL) : DP_THEME_SYSTEM;
  if (opts->theme_set) theme.pref = opts->theme_pref;
  theme.sys_override = opts->sys_theme_set ? 1 : 0;
  theme.sys_theme = opts->sys_theme_set ? opts->sys_theme : DP_SYSTEM_THEME_UNKNOWN;
  theme.profile = use_profile ? profile : NULL;
  theme.use_profile = use_profile;
  theme_state_refresh(&theme);

  if (!opts->module_path && opts->update_launcher) {
    const char *rurl = sources_spec(opts, profile, use_profile);
    dp_download_list *dlist = (dp_download_list *)calloc(1u, sizeof *dlist);
    if (!dlist) {
      rc = 1;
      goto done;
    }
    if (!dp_downloads_fetch_manifest(rurl, dp_verify_global_policy(), dlist, err, sizeof err)) {
      fprintf(stderr, "%s\n", err[0] ? err : "failed fetching signed release manifest");
      free(dlist);
      rc = 1;
      goto done;
    }
    if (dlist->warning[0]) fprintf(stderr, "%s\n", dlist->warning);
    if (!dlist->launcher.present) {
      fprintf(stderr, "No launcher release is listed for %s in release manifest.\n",
              dp_verify_global_policy()->target_triple);
      free(dlist);
      rc = 1;
      goto done;
    }
    dp_downloads_compare_launcher(dlist, DP_LAUNCHER_VERSION, opts->self_exe_path);
    if (dlist->launcher.state == DP_DL_STATE_INSTALLED) {
      int cmp = dp_downloads_compare_versions(dlist->launcher.version, DP_LAUNCHER_VERSION);
      if (cmp < 0) {
        fprintf(stderr, "Refused launcher downgrade from %s to %s.\n", DP_LAUNCHER_VERSION, dlist->launcher.version);
        free(dlist);
        rc = 1;
        goto done;
      }
      printf("Dreamports Launcher %s is already up to date.\n", DP_LAUNCHER_VERSION);
      free(dlist);
      rc = 0;
      goto done;
    }
    if (!dp_downloads_update_launcher(&dlist->launcher, opts->self_exe_path, DP_LAUNCHER_VERSION,
                                      dp_verify_global_policy(), err, sizeof err)) {
      fprintf(stderr, "%s\n", err[0] ? err : "launcher update failed");
      free(dlist);
      rc = 1;
      goto done;
    }
    printf("Updated Dreamports Launcher to %s (%s, Ed25519 verified) from %s\n",
           dlist->launcher.version, dp_verify_global_policy()->target_triple, dlist->source_url);
    free(dlist);
    rc = 0;
    goto done;
  }

  if (!opts->module_path && opts->install_game_id) {
    char mod_target_dir[4096];
    resolve_primary_modules_dir(opts, profile, use_profile, mod_target_dir, sizeof mod_target_dir);
    const char *rurl = sources_spec(opts, profile, use_profile);
    dp_download_list *dlist = (dp_download_list *)calloc(1u, sizeof *dlist);
    if (!dlist) {
      rc = 1;
      goto done;
    }
    if (!dp_downloads_fetch_manifest(rurl, dp_verify_global_policy(), dlist, err, sizeof err)) {
      fprintf(stderr, "%s\n", err[0] ? err : "failed fetching signed release manifest");
      free(dlist);
      rc = 1;
      goto done;
    }
    if (dlist->warning[0]) fprintf(stderr, "%s\n", dlist->warning);
    const dp_download_item *match = NULL;
    for (uint32_t di = 0u; di < dlist->count; di++) {
      if (strcmp(dlist->items[di].game_id, opts->install_game_id) == 0) {
        match = &dlist->items[di];
        break;
      }
    }
    if (!match) {
      fprintf(stderr, "game %s is not listed for %s in release manifest\n",
              opts->install_game_id, dp_verify_global_policy()->target_triple);
      free(dlist);
      rc = 1;
      goto done;
    }
    if (!dp_downloads_install_game(match, mod_target_dir, dp_verify_global_policy(), err, sizeof err)) {
      fprintf(stderr, "%s\n", err[0] ? err : "module signature verification failed");
      free(dlist);
      rc = 1;
      goto done;
    }
    printf("Installed %s into %s/%s (Ed25519 verified) from %s\n",
           match->game_id, mod_target_dir, match->filename, dlist->source_url);
    free(dlist);
    rc = 0;
    goto done;
  }

  if (opts->ui_script_path || opts->trace_ui_path) {
    if (!ui_script_load(opts->ui_script_path, opts->trace_ui_path, &ui_script)) {
      rc = 1;
      goto done;
    }
    s_ui_script = &ui_script;
  }

  if (!opts->module_path && opts->show_get_games) {
    char mod_target_dir[4096];
    resolve_primary_modules_dir(opts, profile, use_profile, mod_target_dir, sizeof mod_target_dir);
    const char *rurl = sources_spec(opts, profile, use_profile);
    dp_host_config mcfg;
    menu_host_config(opts, &theme, "Get Dreamports", &mcfg);
    dp_host *host = open_window(&mcfg, opts, err, sizeof err);
    if (!host) {
      fprintf(stderr, "%s\n", err);
      rc = 1;
      goto done;
    }
    dp_host_set_volume(host, opts->volume);
    dp_host_set_muted(host, opts->muted);
    if (opts->input_mode_set) dp_host_set_input_mode(host, opts->input_mode);
    theme_state_sync_from_host(&theme, host, NULL);
    size_t spos = 0u;
    FILE *ddump = opts->dump_downloads_path ? fopen(opts->dump_downloads_path, "wb") : NULL;
    int installed_any = 0, closed = 0;
    int dres = run_downloads_screen(
      host, rurl, mod_target_dir, profile, use_profile, &theme, opts, &spos, ddump, NULL, 0, &installed_any, &closed
    );
    if (ddump) fclose(ddump);
    dp_host_close(host);
    rc = dres < 0 ? 1 : 0;
  } else if (!opts->module_path && opts->show_settings) {
    dp_host_config mcfg;
    menu_host_config(opts, &theme, "Settings - Dreamports", &mcfg);
    dp_host *host = open_window(&mcfg, opts, err, sizeof err);
    if (!host) {
      fprintf(stderr, "%s\n", err);
      rc = 1;
      goto done;
    }
    dp_host_set_volume(host, opts->volume);
    dp_host_set_muted(host, opts->muted);
    if (opts->input_mode_set) dp_host_set_input_mode(host, opts->input_mode);
    theme_state_sync_from_host(&theme, host, NULL);
    size_t spos = 0u;
    capture_step caps[MAX_CAPTURES];
    int ccnt = parse_capture_list(opts->capture_keys_script, caps, MAX_CAPTURES);
    int cpos = 0;
    FILE *sdump = opts->dump_settings_path ? fopen(opts->dump_settings_path, "wb") : NULL;
    FILE *cdump = opts->dump_controls_path ? fopen(opts->dump_controls_path, "wb") : NULL;
    int closed = 0;
    int sres = run_settings_screen(
      host, opts, profile, auth, use_profile, controls, &achievements, ach_store_path, NULL,
      &theme, &spos, caps, ccnt, &cpos, sdump, cdump, NULL, NULL, NULL, NULL, 0, &closed
    );
    if (sdump) fclose(sdump);
    if (cdump) fclose(cdump);
    dp_host_close(host);
    rc = sres < 0 ? 1 : 0;
  } else if (!opts->module_path && opts->show_about) {
    dp_host_config mcfg;
    menu_host_config(opts, &theme, "About - Dreamports", &mcfg);
    dp_host *host = open_window(&mcfg, opts, err, sizeof err);
    if (!host) {
      fprintf(stderr, "%s\n", err);
      rc = 1;
      goto done;
    }
    dp_host_set_volume(host, opts->volume);
    dp_host_set_muted(host, opts->muted);
    if (opts->input_mode_set) dp_host_set_input_mode(host, opts->input_mode);
    theme_state_sync_from_host(&theme, host, NULL);
    size_t spos = 0u;
    FILE *adump = opts->dump_about_path ? fopen(opts->dump_about_path, "wb") : NULL;
    int closed = 0;
    int ares = run_about_screen(
      host, opts, profile, use_profile, &theme, &spos, adump, NULL, NULL, DP_ABOUT_SEC_DREAMPORT, 0, NULL, &closed
    );
    if (adump) fclose(adump);
    dp_host_close(host);
    rc = ares < 0 ? 1 : 0;
  } else if (!opts->module_path && (opts->show_profile || opts->player_arg)) {
    dp_host_config mcfg;
    menu_host_config(opts, &theme, opts->player_arg ? "Player - Dreamports" : "Profile - Dreamports", &mcfg);
    dp_host *host = open_window(&mcfg, opts, err, sizeof err);
    if (!host) {
      fprintf(stderr, "%s\n", err);
      rc = 1;
      goto done;
    }
    dp_host_set_volume(host, opts->volume);
    dp_host_set_muted(host, opts->muted);
    if (opts->input_mode_set) dp_host_set_input_mode(host, opts->input_mode);
    theme_state_sync_from_host(&theme, host, NULL);
    size_t spos = 0u;
    FILE *pdump = opts->dump_profile_path ? fopen(opts->dump_profile_path, "wb") : NULL;
    int inst = 0, closed = 0;
    int pres = run_profile_screen(
      host, opts, profile, auth, use_profile, controls, &achievements, ach_store_path, NULL,
      &theme, &spos, pdump, NULL, NULL, NULL, NULL, 0, NULL, opts->player_arg, 0, &inst, &closed
    );
    if (pdump) fclose(pdump);
    dp_host_close(host);
    rc = pres < 0 ? 1 : 0;
  } else if (!opts->module_path && opts->show_controls) {
    const char *cid = (opts->console_arg && opts->console_arg[0]) ? opts->console_arg : "gba";
    uint32_t bcnt = 0u;
    const char *const *btns = dp_controls_console_buttons(cid, &bcnt);
    const char *cname = dp_controls_console_name(cid);
    dp_host_config mcfg;
    menu_host_config(opts, &theme, cname, &mcfg);
    dp_host *host = open_window(&mcfg, opts, err, sizeof err);
    if (!host) {
      fprintf(stderr, "%s\n", err);
      rc = 1;
      goto done;
    }
    dp_host_set_volume(host, opts->volume);
    dp_host_set_muted(host, opts->muted);
    if (opts->input_mode_set) dp_host_set_input_mode(host, opts->input_mode);
    theme_state_sync_from_host(&theme, host, NULL);
    size_t spos = 0u;
    capture_step caps[MAX_CAPTURES];
    int ccnt = parse_capture_list(opts->capture_keys_script, caps, MAX_CAPTURES);
    int cpos = 0;
    FILE *cdump = opts->dump_controls_path ? fopen(opts->dump_controls_path, "wb") : NULL;
    int closed = 0;
    int cres = run_controls_screen(
      host, controls, &theme, cid, cname, btns, bcnt,
      NULL, NULL,
      use_profile ? profile->controls_path : NULL, opts,
      &spos, caps, ccnt, &cpos, cdump, NULL, 0, 0, 1, &closed
    );
    if (cdump) fclose(cdump);
    dp_host_close(host);
    rc = cres < 0 ? 1 : 0;
  } else if (!opts->module_path) {
    rc = run_catalog_mode(argv[0], opts, profile, auth, use_profile, store_path, controls, &achievements, ach_store_path, &theme);
  } else {
    dp_host *host = NULL;
    rc = run_game_module(
      opts->module_path, opts, profile, auth, use_profile, store_path,
      controls, &achievements, &theme, NULL, &host, NULL, NULL, 1, 0, NULL, NULL, NULL, 0u, NULL
    );
  }

done:
  flush_settings_save(1);
  s_ui_script = NULL;
  ui_script_free(&ui_script);
  /* the window is gone by now: a browser still on its way to the report it was opened for gets a moment to take it */
  (void)fflush(stdout);
  (void)dp_net_serve_end(REPORT_LAST_WAIT_MS);
  if (achievements_inited) {
    /* and so does an unlock still on its way */
    (void)dp_sync_wait_sent(SYNC_LAST_WAIT_MS);
    (void)take_sync_answer(profile, use_profile, auth, &achievements, NULL, NULL);
    dp_achievements_free(&achievements);
  }
  memset(auth, 0, sizeof *auth);
  free(auth);
  free(controls);
  free(profile);
  free(opts);
  return rc;
}

#if defined(__ANDROID__)
__attribute__((visibility("default"))) int SDL_main(int argc, char **argv) {
  return dp_launcher_main(argc, argv);
}
#else
int main(int argc, char **argv) {
  int game = dp_apart_main(argc, argv);
  if (game >= 0) return game;
  int rc = dp_launcher_main(argc, argv);
  if (!dp_sync_wait_sent(0)) {
    /* a server that hasn't answered still holds the thread that sends: everything is saved, so end without its libraries being closed under it */
    (void)fflush(NULL);
    _Exit(rc);
  }
  return rc;
}
#endif
