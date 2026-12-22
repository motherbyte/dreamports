/*
 * Standalone unit tests for Android touch controls (touch_ui.c), button opacity
 * profile/settings integration, and Android HTTPS callback bridging (net.c).
 *
 * SPDX-License-Identifier: MIT
 */

#include "net.h"
#include "profile.h"
#include "settings_ui.h"
#include "touch_ui.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t *g_rgba = NULL;
static int g_rgba_w = 0;
static int g_rgba_h = 0;

static void alloc_fb(int w, int h, uint32_t fill) {
  free(g_rgba);
  g_rgba = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
  assert(g_rgba != NULL);
  g_rgba_w = w;
  g_rgba_h = h;
  for (int i = 0; i < w * h; i++) g_rgba[i] = fill;
}

static uint32_t px_at(int x, int y) {
  assert(x >= 0 && x < g_rgba_w && y >= 0 && y < g_rgba_h);
  return g_rgba[y * g_rgba_w + x];
}

static int rects_overlap_chk(const dp_touch_rect *a, const dp_touch_rect *b) {
  return a->x < b->x + b->w && a->x + a->w > b->x &&
         a->y < b->y + b->h && a->y + a->h > b->y;
}

static void test_modes_and_visibility(void) {
  dp_touch_mode m = DP_TOUCH_MODE_OFF;
  assert(dp_touch_parse_mode("auto", &m) && m == DP_TOUCH_MODE_AUTO);
  assert(dp_touch_parse_mode("ON", &m) && m == DP_TOUCH_MODE_ON);
  assert(dp_touch_parse_mode("off", &m) && m == DP_TOUCH_MODE_OFF);
  assert(!dp_touch_parse_mode("maybe", &m));

  assert(strcmp(dp_touch_mode_name(DP_TOUCH_MODE_AUTO), "auto") == 0);
  assert(strcmp(dp_touch_mode_name(DP_TOUCH_MODE_ON), "on") == 0);
  assert(strcmp(dp_touch_mode_name(DP_TOUCH_MODE_OFF), "off") == 0);

  assert(dp_touch_clamp_opacity(0) == DP_TOUCH_OPACITY_DEFAULT);
  assert(dp_touch_clamp_opacity(15) == 20);
  assert(dp_touch_clamp_opacity(63) == 65);
  assert(dp_touch_clamp_opacity(60) == 60);
  assert(dp_touch_clamp_opacity(140) == 100);

  /* Auto mode visibility rules match kit/gba/ui/touch.js */
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_OFF, 1, 1, 0) == 0);
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_ON, 0, 0, 1) == 1);
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_AUTO, 0, 0, 0) == 0);
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_AUTO, 0, 1, 0) == 1);
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_AUTO, 1, 0, 0) == 1);
  assert(dp_touch_ui_should_show(DP_TOUCH_MODE_AUTO, 1, 1, 1) == 0);
}

static void test_layout_safe_area_and_portrait(void) {
  dp_touch_safe_area sa = { 24, 36, 12, 20 };
  dp_touch_layout lay;

  /* Portrait phone screen (e.g. 400x800 with 240x160 GBA game -> integer 1x fits inside room) */
  dp_touch_ui_compute_layout(400, 800, &sa, 240, 160, 1, &lay);
  assert(lay.portrait == 1);
  assert(lay.controls_visible == 1);
  assert(lay.pad_size >= 104 && lay.pad_size <= 148);
  assert(lay.menu_btn.x >= 14 + sa.left);
  assert(lay.menu_btn.y >= sa.top);
  assert(lay.game_rect.w >= 240 && lay.game_rect.w % 240 == 0);
  assert(lay.game_rect.h >= 160 && lay.game_rect.h % 160 == 0);
  assert(lay.game_rect.y >= lay.menu_btn.y + lay.menu_btn.h);
  assert(!rects_overlap_chk(&lay.game_rect, &lay.dpad));
  assert(!rects_overlap_chk(&lay.game_rect, &lay.shoulders_left));
  assert(!rects_overlap_chk(&lay.game_rect, &lay.face));
  assert(lay.dpad_covers == 0);
  assert(lay.face_covers == 0);

  /* Landscape phone screen (640x360): controls overlap fitted GBA canvas -> .covers = 1 */
  dp_touch_ui_compute_layout(640, 360, &sa, 240, 160, 1, &lay);
  assert(lay.portrait == 0);
  assert(lay.dpad_covers == 1);
  assert(lay.face_covers == 1);
  assert(lay.left_shoulders_covers == 1);
  assert(lay.right_shoulders_covers == 1);
}

static void test_dpad_angles(void) {
  float pad = 120.0f;
  uint32_t b_right = 1u << DP_PAD_DPAD_RIGHT;
  uint32_t b_left = 1u << DP_PAD_DPAD_LEFT;
  uint32_t b_up = 1u << DP_PAD_DPAD_UP;
  uint32_t b_down = 1u << DP_PAD_DPAD_DOWN;

  /* 10% deadzone center = 12px */
  assert(dp_touch_eval_dpad(0.0f, 0.0f, pad) == 0u);
  assert(dp_touch_eval_dpad(8.0f, 6.0f, pad) == 0u);

  /* Pure cardinals */
  assert(dp_touch_eval_dpad(40.0f, 0.0f, pad) == b_right);
  assert(dp_touch_eval_dpad(-40.0f, 0.0f, pad) == b_left);
  assert(dp_touch_eval_dpad(0.0f, -40.0f, pad) == b_up);
  assert(dp_touch_eval_dpad(0.0f, 40.0f, pad) == b_down);

  /* 45-degree diagonals (30 < |a| < 60 -> hits BOTH adjacent cardinals) */
  assert(dp_touch_eval_dpad(30.0f, -30.0f, pad) == (b_right | b_up));
  assert(dp_touch_eval_dpad(30.0f, 30.0f, pad) == (b_right | b_down));
  assert(dp_touch_eval_dpad(-30.0f, -30.0f, pad) == (b_left | b_up));
  assert(dp_touch_eval_dpad(-30.0f, 30.0f, pad) == (b_left | b_down));
}

static void test_multitouch_combo_and_game_touch(void) {
  static const char *GBA_BTNS[] = {
    "A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L"
  };
  dp_console_controls cc;
  dp_controls_resolve(NULL, "gba", "Game Boy Advance", GBA_BTNS, 10u, &cc);

  dp_touch_ui ui;
  dp_touch_ui_init(&ui, 60);
  dp_touch_ui_set_game(&ui, 256, 384, 1, 0, 192, 256, 192);

  dp_touch_layout lay;
  dp_touch_ui_compute_layout(800, 480, NULL, 256, 384, 1, &lay);

  /* Simultaneous fingers: D-pad Up+Right, A face button, LB shoulder, and NDS lower screen */
  float dpx = (float)lay.dpad.x + (float)lay.dpad.w * 0.8f;
  float dpy = (float)lay.dpad.y + (float)lay.dpad.h * 0.2f;
  float ax = (float)lay.a_btn.x + (float)lay.a_btn.w * 0.5f;
  float ay = (float)lay.a_btn.y + (float)lay.a_btn.h * 0.5f;
  float lbx = (float)lay.lb_btn.x + (float)lay.lb_btn.w * 0.5f;
  float lby = (float)lay.lb_btn.y + (float)lay.lb_btn.h * 0.5f;
  float gs_x = (float)lay.game_rect.x + (float)lay.game_rect.w * 0.5f;
  float gs_y = (float)lay.game_rect.y + (float)lay.game_rect.h * 0.75f;

  dp_touch_ui_handle_pointer(&ui, &lay, 101u, dpx, dpy, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 102u, ax, ay, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 103u, lbx, lby, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 104u, gs_x, gs_y, DP_TOUCH_DOWN);

  dp_input in;
  memset(&in, 0, sizeof in);
  int menu = dp_touch_ui_step_input(&ui, &cc, &in);
  assert(menu == 0);
  assert((in.buttons & (1u << 0)) != 0u); /* A -> Xbox A/B mapped via GBA controls */
  assert((in.buttons & (1u << 4)) != 0u); /* RIGHT */
  assert((in.buttons & (1u << 6)) != 0u); /* UP */
  assert((in.buttons & (1u << 9)) != 0u); /* L -> LB */
  assert(in.touch_down == 1);
  assert(in.touch_x >= 120 && in.touch_x <= 136);
  assert(in.touch_y >= 90 && in.touch_y <= 102);

  /* Tapping outside lower screen (top NDS screen) must NOT trigger touch_down */
  dp_touch_ui_release_all(&ui);
  float top_y = (float)lay.game_rect.y + (float)lay.game_rect.h * 0.25f;
  dp_touch_ui_handle_pointer(&ui, &lay, 105u, gs_x, top_y, DP_TOUCH_DOWN);
  memset(&in, 0, sizeof in);
  (void)dp_touch_ui_step_input(&ui, &cc, &in);
  assert(in.touch_down == 0);

  /* Select held alone stays delayed during COMBO_WAIT (4 frames), then emits SELECT */
  dp_touch_ui_release_all(&ui);
  float sx = (float)lay.select_btn.x + (float)lay.select_btn.w * 0.5f;
  float sy = (float)lay.select_btn.y + (float)lay.select_btn.h * 0.5f;
  float stx = (float)lay.start_btn.x + (float)lay.start_btn.w * 0.5f;
  float sty = (float)lay.start_btn.y + (float)lay.start_btn.h * 0.5f;
  dp_touch_ui_handle_pointer(&ui, &lay, 201u, sx, sy, DP_TOUCH_DOWN);
  for (int f = 0; f < 4; f++) {
    memset(&in, 0, sizeof in);
    assert(dp_touch_ui_step_input(&ui, &cc, &in) == 0);
    assert((in.buttons & (1u << 2)) == 0u);
  }
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &cc, &in) == 0);
  assert((in.buttons & (1u << 2)) != 0u);

  /* Select + Start together fires Menu edge once without leaking Select/Start */
  dp_touch_ui_release_all(&ui);
  dp_touch_ui_handle_pointer(&ui, &lay, 202u, sx, sy, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 203u, stx, sty, DP_TOUCH_DOWN);
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &cc, &in) == 1);
  assert((in.buttons & ((1u << 2) | (1u << 3))) == 0u);
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &cc, &in) == 0);

  /* A + B + Select + Start soft-reset must NOT trigger Menu */
  dp_touch_ui_release_all(&ui);
  float bx = (float)lay.b_btn.x + (float)lay.b_btn.w * 0.5f;
  float by = (float)lay.b_btn.y + (float)lay.b_btn.h * 0.5f;
  dp_touch_ui_handle_pointer(&ui, &lay, 301u, ax, ay, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 302u, bx, by, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 303u, sx, sy, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 304u, stx, sty, DP_TOUCH_DOWN);
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &cc, &in) == 0);

  /* Corner Menu tap still fires even when gamepad hides game controls */
  dp_touch_ui_release_all(&ui);
  dp_touch_layout hid_lay;
  dp_touch_ui_compute_layout(800, 480, NULL, 256, 384, 0, &hid_lay);
  float mx = (float)hid_lay.menu_btn.x + 10.0f;
  float my = (float)hid_lay.menu_btn.y + 10.0f;
  dp_touch_ui_handle_pointer(&ui, &hid_lay, 401u, mx, my, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &hid_lay, 401u, mx, my, DP_TOUCH_UP);
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &cc, &in) == 1);

  /* Default BTNS_GBA display order still emits GBA KEYINPUT bit positions */
  dp_console_controls gba_default;
  dp_controls_resolve(NULL, "gba", NULL, NULL, 0u, &gba_default);
  dp_touch_ui_release_all(&ui);
  dp_touch_ui_handle_pointer(&ui, &lay, 501u, dpx, dpy, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 502u, ax, ay, DP_TOUCH_DOWN);
  dp_touch_ui_handle_pointer(&ui, &lay, 503u, lbx, lby, DP_TOUCH_DOWN);
  memset(&in, 0, sizeof in);
  assert(dp_touch_ui_step_input(&ui, &gba_default, &in) == 0);
  assert(in.buttons == ((1u << 0) | (1u << 4) | (1u << 6) | (1u << 9)));
}

static void test_render_palette_alpha_and_circles(void) {
  dp_touch_ui ui;
  dp_touch_ui_init(&ui, 100);
  dp_touch_layout lay;
  dp_touch_ui_compute_layout(400, 800, NULL, 240, 160, 1, &lay);

  /* Solid opaque canvas renders with uniform alpha per pixel (border never bleeds) */
  alloc_fb(400, 800, 0xFF000000u);
  dp_touch_ui_render_rgba(&ui, &lay, g_rgba, 400, 800);
  /* Outer corner of A button is trimmed cleanly by the 20-vertex stepped circle */
  uint32_t corner = px_at(lay.a_btn.x + lay.a_btn.w - 1, lay.a_btn.y + lay.a_btn.h - 1);
  assert(corner == 0xFF000000u);
  uint32_t frame_px = px_at(lay.a_btn.x + lay.a_btn.w / 2, lay.a_btn.y + 1);
  assert(frame_px == DP_TOUCH_COL_FRAME);

  /* Menu button uses opacity * 0.70 against black = 0.70 * channel */
  uint32_t menu_fill = px_at(lay.menu_btn.x + 2, lay.menu_btn.y + 8);
  uint32_t mr = menu_fill & 0xFFu;
  uint32_t expected_fill_r = ((DP_TOUCH_COL_FILL & 0xFFu) * 179u + 127u) / 255u;
  assert(mr >= expected_fill_r - 1u && mr <= expected_fill_r + 1u);

  /* Transparent overlay buffer (alpha=0 dst) gets straight alpha directly */
  ui.opacity = 60;
  alloc_fb(400, 800, 0x00000000u);
  dp_touch_ui_render_rgba(&ui, &lay, g_rgba, 400, 800);
  uint32_t dpad_border = px_at(lay.dpad.x + lay.dpad.w / 2, lay.dpad.y + 1);
  assert((dpad_border & 0x00FFFFFFu) == (DP_TOUCH_COL_FRAME & 0x00FFFFFFu));
  uint32_t alpha = dpad_border >> 24;
  assert(alpha >= 152u && alpha <= 154u); /* 60% of 255 = 153 */

  /* Landscape .covers scales alpha by 0.65 (60% * 0.65 = 39% -> ~99) */
  dp_touch_ui_compute_layout(640, 360, NULL, 240, 160, 1, &lay);
  assert(lay.dpad_covers == 1);
  alloc_fb(640, 360, 0x00000000u);
  dp_touch_ui_render_rgba(&ui, &lay, g_rgba, 640, 360);
  uint32_t cov_border = px_at(lay.dpad.x + lay.dpad.w / 2, lay.dpad.y + 1);
  uint32_t cov_alpha = cov_border >> 24;
  assert(cov_alpha >= 98u && cov_alpha <= 101u);

  /* Held A button uses held fill color #8fd1ff */
  ui.held_pad_mask = 1u << DP_PAD_A;
  alloc_fb(640, 360, 0x00000000u);
  dp_touch_ui_render_rgba(&ui, &lay, g_rgba, 640, 360);
  uint32_t held_px = px_at(lay.a_btn.x + lay.a_btn.w / 2, lay.a_btn.y + 5);
  assert((held_px & 0x00FFFFFFu) == (DP_TOUCH_COL_HELD & 0x00FFFFFFu));

  free(g_rgba);
  g_rgba = NULL;
}

static void test_profile_and_settings_row(void) {
  dp_profile *prof = (dp_profile *)calloc(1u, sizeof *prof);
  assert(prof != NULL);
  char err[256];
  char dir[256];
  snprintf(dir, sizeof dir, "%s", "/tmp/dp_touch_prof_test_unused");
#ifdef _WIN32
  snprintf(dir, sizeof dir, "%s", "dp_touch_prof_test_tmp");
#endif
  /* Only use in-memory/temp safe dir passed as argv[1] when given, otherwise test struct defaults & UI directly */
  dp_settings_ui *sui = (dp_settings_ui *)calloc(1u, sizeof *sui);
  assert(sui != NULL);
  dp_settings_ui_init(sui);
  dp_settings_view view;
  memset(&view, 0, sizeof view);
  view.volume = 1.0f;
  view.touch_opacity = 75;
  dp_frame f;
  dp_settings_ui_render(sui, &view, &f);
  assert(f.width == DP_SETTINGS_UI_WIDTH && f.height == DP_SETTINGS_UI_HEIGHT);

  /* Navigate to Button opacity (after Integer pixel scaling) */
  for (int i = 0; i < 11; i++) {
    assert(dp_settings_ui_step_input(sui, DP_UI_DOWN, -1, -1, 0) == DP_SETTINGS_ACT_NONE);
  }
  assert(sui->focus == 11);
  assert(dp_settings_ui_step_input(sui, DP_UI_LEFT, -1, -1, 0) == DP_SETTINGS_ACT_TOUCH_OPACITY_DOWN);
  assert(dp_settings_ui_step_input(sui, DP_UI_RIGHT, -1, -1, 0) == DP_SETTINGS_ACT_TOUCH_OPACITY_UP);

  /* Forget choices resets touch_opacity back to 60 */
  prof->settings.touch_opacity = 90;
  dp_profile_forget_choices(&prof->settings);
  assert(prof->settings.touch_opacity == 60);
  (void)err;
  (void)dir;
  free(sui);
  free(prof);
}

static char g_seen_url[512];
static char g_seen_method[16];
static int g_mock_calls = 0;

static char *alloc_copy(const char *s) {
  size_t len = strlen(s);
  char *out = (char *)malloc(len + 1u);
  assert(out != NULL);
  memcpy(out, s, len + 1u);
  return out;
}

static int mock_android_http(
  const dp_http_req *req,
  const char *full_url,
  size_t max_resp,
  dp_http_res *res,
  char *out_location,
  size_t loc_size,
  char *err,
  size_t err_size
) {
  (void)max_resp;
  (void)err;
  (void)err_size;
  g_mock_calls++;
  snprintf(g_seen_url, sizeof g_seen_url, "%s", full_url);
  snprintf(g_seen_method, sizeof g_seen_method, "%s", req->method);
  if (g_mock_calls == 1 && strcmp(req->method, "GET") == 0) {
    res->status_code = 302;
    res->body = alloc_copy("");
    res->body_len = 0u;
    snprintf(out_location, loc_size, "%s", "http://example.invalid/downgrade");
    return 1;
  }
  res->status_code = 200;
  res->body = alloc_copy("{\"ok\":true}");
  res->body_len = strlen(res->body);
  return 1;
}

static void test_android_http_hook(void) {
  dp_net_set_android_http_fn(mock_android_http);

  dp_http_req req;
  memset(&req, 0, sizeof req);
  req.method = "GET";
  req.server_url = "https://dreamports.net";
  req.path_query = "/api/v1/manifest.json";
  req.max_redirects = 2;

  dp_http_res res;
  char err[256] = { 0 };
  /* HTTPS -> HTTP redirect downgrade must STILL be refused even with Android hook */
  assert(dp_http_request(&req, &res, err, sizeof err) == 0);
  assert(strcmp(g_seen_url, "https://dreamports.net/api/v1/manifest.json") == 0);

  /* POST reaches mock cleanly */
  req.method = "POST";
  req.path_query = "/api/v1/sync";
  req.json_body = "{}";
  req.body_len = 2u;
  assert(dp_http_request(&req, &res, err, sizeof err) == 1);
  assert(res.status_code == 200);
  assert(strcmp(res.body, "{\"ok\":true}") == 0);
  dp_http_res_free(&res);

  dp_net_set_android_http_fn(NULL);
}

int main(void) {
  test_modes_and_visibility();
  test_layout_safe_area_and_portrait();
  test_dpad_angles();
  test_multitouch_combo_and_game_touch();
  test_render_palette_alpha_and_circles();
  test_profile_and_settings_row();
  test_android_http_hook();
  printf("touch tests passed\n");
  return 0;
}
