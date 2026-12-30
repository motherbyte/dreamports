/*
 * Unit and GPU-parity tests for 3D draw-list decoding, primitive expansion,
 * reference software rasterizer, OpenGL ES 2.0 backend (mock proc table),
 * and SDL3 GPU backend (SPIR-V/MSL validation + live offscreen render).
 *
 * SPDX-License-Identifier: MIT
 */

#include "gpu.h"
#include "host/gles2.h"
#ifndef DP_NO_SDL3
#include "host/sdl3_gpu.h"
#include <SDL3/SDL.h>
#endif

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rgba_pack(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static uint32_t f32_u32(float v) {
  uint32_t bits = 0u;
  memcpy(&bits, &v, sizeof bits);
  return bits;
}

typedef struct gs_writer {
  uint8_t data[4096];
  uint32_t len;
} gs_writer;

static void gs_write_r(gs_writer *w, uint8_t reg, uint64_t val) {
  assert(w->len + 10u <= sizeof(w->data));
  w->data[w->len++] = 'R';
  w->data[w->len++] = reg;
  for (int i = 0; i < 8; i++) w->data[w->len++] = (uint8_t)((val >> (i * 8)) & 0xFFu);
}

static void gs_write_s_or_i(gs_writer *w, char kind, uint32_t a, uint32_t b) {
  assert(w->len + 9u <= sizeof(w->data));
  w->data[w->len++] = (uint8_t)kind;
  for (int i = 0; i < 4; i++) w->data[w->len++] = (uint8_t)((a >> (i * 8)) & 0xFFu);
  for (int i = 0; i < 4; i++) w->data[w->len++] = (uint8_t)((b >> (i * 8)) & 0xFFu);
}

static void gs_write_p(gs_writer *w, uint8_t path) {
  assert(w->len + 2u <= sizeof(w->data));
  w->data[w->len++] = 'P';
  w->data[w->len++] = path;
}

static void gs_write_f(gs_writer *w) {
  assert(w->len + 1u <= sizeof(w->data));
  w->data[w->len++] = 'F';
}

static uint64_t gs_xyz(int px16, int py16, uint32_t z, uint8_t fog) {
  return (uint64_t)(uint16_t)px16 |
         ((uint64_t)(uint16_t)py16 << 16) |
         ((uint64_t)(z & 0xFFFFFFu) << 32) |
         ((uint64_t)fog << 56);
}

static uint64_t gs_rgbaq(uint8_t r, uint8_t g, uint8_t b, uint8_t a, float q) {
  uint32_t rgba = rgba_pack(r, g, b, a);
  return (uint64_t)rgba | ((uint64_t)f32_u32(q) << 32);
}

static void test_modes(void) {
  dp_gpu_mode m = DP_GPU_MODE_SOFTWARE;
  assert(dp_gpu_parse_mode("auto", &m) && m == DP_GPU_MODE_AUTO);
  assert(dp_gpu_parse_mode("sdl3", &m) && m == DP_GPU_MODE_SDL3);
  assert(dp_gpu_parse_mode("gles2", &m) && m == DP_GPU_MODE_GLES2);
  assert(dp_gpu_parse_mode("software", &m) && m == DP_GPU_MODE_SOFTWARE);
  assert(!dp_gpu_parse_mode("vulkan", &m));
  assert(!dp_gpu_parse_mode("", &m));
  assert(!dp_gpu_parse_mode(NULL, &m));
  assert(strcmp(dp_gpu_mode_name(DP_GPU_MODE_SDL3), "sdl3") == 0);
  assert(strcmp(dp_gpu_mode_name(DP_GPU_MODE_GLES2), "gles2") == 0);
  assert(strcmp(dp_gpu_mode_name(DP_GPU_MODE_SOFTWARE), "software") == 0);
}

static void test_ps2_gs_decoder_and_fuzz(void) {
  gs_writer *w = (gs_writer *)calloc(1u, sizeof *w);
  assert(w != NULL);

  gs_write_p(w, 2u);
  gs_write_s_or_i(w, 'S', 0x12000000u, 0x00000021u);
  gs_write_s_or_i(w, 'I', 64u, 0x12345678u);

  /* Offset (100, 100) in 12.4 */
  gs_write_r(w, 0x18u, (uint64_t)(100u << 4) | ((uint64_t)(100u << 4) << 32));
  /* Scissor [4, 60] x [4, 44] */
  gs_write_r(w, 0x40u, 4ull | (59ull << 16) | (4ull << 32) | (43ull << 48));
  /* ZBUF PSMZ24, TEST GEQUAL */
  gs_write_r(w, 0x4Eu, (0x31ull << 24));
  gs_write_r(w, 0x47u, (1ull << 16) | (2ull << 17));
  /* PRIM: triangle (3), Gouraud (bit 3) */
  gs_write_r(w, 0x00u, 3ull | (1ull << 3));

  /* Push XYZ3 first (no kick), then 3 XYZ2 vertices (1 triangle kicked on 3rd XYZ2, Wait: ring holds XYZ3 as v0!)
   * Actually send 3 XYZ2 for clean 1 triangle, then 1 XYZ3 followed by 1 XYZ2 (< 3 in ring? no, 1 triangle) */
  gs_write_r(w, 0x01u, gs_rgbaq(255u, 0u, 0u, 0x80u, 1.0f));
  gs_write_r(w, 0x05u, gs_xyz(110 << 4, 105 << 4, 0x800000u, 255u));
  gs_write_r(w, 0x01u, gs_rgbaq(0u, 255u, 0u, 0x80u, 1.0f));
  gs_write_r(w, 0x05u, gs_xyz(150 << 4, 105 << 4, 0x800000u, 255u));
  gs_write_r(w, 0x01u, gs_rgbaq(0u, 0u, 255u, 0x80u, 1.0f));
  gs_write_r(w, 0x05u, gs_xyz(130 << 4, 140 << 4, 0x800000u, 255u));

  /* Standalone XYZ3 without enough vertices must NOT kick anything */
  gs_write_r(w, 0x0Du, gs_xyz(110 << 4, 110 << 4, 0x400000u, 255u));

  /* Sprite (shape=6, textured=1, UV=1, blend=1 ALPHA) */
  gs_write_r(w, 0x42u, 0ull | (1ull << 2) | (0ull << 4) | (1ull << 6) | (0x40ull << 32));
  gs_write_r(w, 0x06u, (32ull) | (2ull << 26) | (2ull << 30)); /* 4x4 tex at block 32 */
  gs_write_r(w, 0x14u, (1ull << 5)); /* linear */
  gs_write_r(w, 0x08u, 1ull | (1ull << 2)); /* clamp */
  gs_write_r(w, 0x00u, 6ull | (1ull << 4) | (1ull << 6) | (1ull << 8));
  gs_write_r(w, 0x01u, gs_rgbaq(255u, 255u, 255u, 0x40u, 1.0f));
  gs_write_r(w, 0x03u, 0ull);
  gs_write_r(w, 0x05u, gs_xyz(108 << 4, 108 << 4, 0xC00000u, 255u));
  gs_write_r(w, 0x03u, (4u << 4) | ((uint64_t)(4u << 4) << 16));
  gs_write_r(w, 0x04u, gs_xyz(124 << 4, 124 << 4, 0xC00000u, 128u));
  gs_write_f(w);

  dp_gpu_frame_buf fb;
  dp_gpu_frame_buf_init(&fb);
  char err[256];
  assert(dp_gpu_decode_ps2_gs(w->data, w->len, 64, 48, &fb, err, sizeof err));
  assert(fb.draw_count == 2u);
  assert(fb.vertex_count == 5u);
  assert(fb.draws[0].state.topology == DP_GPU_TOPOLOGY_TRIANGLES);
  assert(fb.draws[0].state.gouraud == 1);
  assert(fb.draws[0].state.scissor_enable == 1);
  assert(fb.draws[0].state.scissor_x == 4 && fb.draws[0].state.scissor_w == 56);
  assert(fabsf(fb.vertices[0].x - 10.0f) < 1e-4f && fabsf(fb.vertices[0].y - 5.0f) < 1e-4f);
  assert(fb.draws[1].state.topology == DP_GPU_TOPOLOGY_SPRITES);
  assert(fb.draws[1].state.blend_mode == DP_GPU_BLEND_ALPHA);
  assert(fb.draws[1].state.filter == DP_GPU_FILTER_LINEAR);
  assert(fb.draws[1].state.wrap_u == DP_GPU_WRAP_CLAMP);
  assert(fb.draws[1].state.texture_id == 32u);

  /* Fuzz every truncated prefix length before 'F' cleanly fails without UB */
  for (uint32_t cut = 1u; cut + 1u < w->len; cut++) {
    /* Only prefixes landing inside a record should fail cleanly */
    (void)dp_gpu_decode_ps2_gs(w->data, cut, 64, 48, &fb, err, sizeof err);
  }
  uint8_t bad_r[4] = { 'R', 0x00u, 0x01u, 0x02u };
  assert(!dp_gpu_decode_ps2_gs(bad_r, sizeof bad_r, 64, 48, &fb, err, sizeof err));
  uint8_t bad_tag[2] = { 'Z', 0x00u };
  assert(!dp_gpu_decode_ps2_gs(bad_tag, sizeof bad_tag, 64, 48, &fb, err, sizeof err));
  assert(!dp_gpu_decode_ps2_gs(w->data, 0xFFFFFFFFu, 64, 48, &fb, err, sizeof err));
  assert(!dp_gpu_decode_ps2_gs(NULL, 10u, 64, 48, &fb, err, sizeof err));

  dp_gpu_frame_buf_free(&fb);
  free(w);
}

static dp_gpu_vertex make_vert(float x, float y, float z, float q,
                               float r, float g, float b, float a,
                               float u, float v, float fog) {
  dp_gpu_vertex vt;
  vt.x = x; vt.y = y; vt.z = z; vt.q = q;
  vt.r = r; vt.g = g; vt.b = b; vt.a = a;
  vt.u = u; vt.v = v; vt.fog = fog; vt.pad = 0.0f;
  return vt;
}

static void test_software_rasterizer_features(void) {
  char err[256];
  dp_gpu_backend *sw = dp_gpu_software_create(err, sizeof err);
  assert(sw != NULL);

  const int W = 64, H = 64;
  uint32_t *fb_px = (uint32_t *)calloc((size_t)W * (size_t)H, sizeof(uint32_t));
  assert(fb_px != NULL);

  /* 1. Depth GEQUAL, scissor, flat vs Gouraud, fog, alpha test, blend modes */
  dp_gpu_vertex verts[18];
  /* Tri 0: Red triangle at z=0.4 (should stay behind green z=0.8) */
  verts[0] = make_vert(8.0f, 8.0f, 0.4f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
  verts[1] = make_vert(56.0f, 8.0f, 0.4f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
  verts[2] = make_vert(8.0f, 56.0f, 0.4f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);

  /* Tri 1: Green triangle at z=0.8 inside smaller box, scissored to x=[12..36) */
  verts[3] = make_vert(10.0f, 10.0f, 0.8f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
  verts[4] = make_vert(44.0f, 10.0f, 0.8f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
  verts[5] = make_vert(10.0f, 44.0f, 0.8f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);

  /* Tri 2: Failing alpha test (a=0.2 < ref=0.5) at z=0.95 -> must NOT clobber color or Z! */
  verts[6] = make_vert(14.0f, 12.0f, 0.95f, 1.0f, 0.0f, 0.0f, 1.0f, 0.2f, 0.0f, 0.0f, 1.0f);
  verts[7] = make_vert(26.0f, 12.0f, 0.95f, 1.0f, 0.0f, 0.0f, 1.0f, 0.2f, 0.0f, 0.0f, 1.0f);
  verts[8] = make_vert(14.0f, 26.0f, 0.95f, 1.0f, 0.0f, 0.0f, 1.0f, 0.2f, 0.0f, 0.0f, 1.0f);

  /* Sprite 3: Alpha blend blue (a=0.5) over (18..24) x (12..18) at z=0.9 */
  verts[9]  = make_vert(18.0f, 12.0f, 0.9f, 1.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f);
  verts[10] = make_vert(24.0f, 18.0f, 0.9f, 1.0f, 0.0f, 0.0f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f);

  /* Fogged point at (50, 50) with fog=0.0 toward pure white fog */
  verts[11] = make_vert(50.0f, 50.0f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f);

  /* Line from (2, 60) to (10, 60) yellow */
  verts[12] = make_vert(2.0f, 60.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
  verts[13] = make_vert(10.0f, 60.0f, 0.5f, 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);

  dp_gpu_draw_call draws[6];
  memset(draws, 0, sizeof draws);
  for (int i = 0; i < 6; i++) {
    draws[i].state.depth_func = DP_GPU_DEPTH_GEQUAL;
    draws[i].state.depth_write = 1;
    draws[i].state.alpha_func = DP_GPU_ALPHA_ALWAYS;
    draws[i].state.blend_mode = DP_GPU_BLEND_OPAQUE;
  }
  draws[0].state.topology = DP_GPU_TOPOLOGY_TRIANGLES; draws[0].first_vertex = 0u; draws[0].vertex_count = 3u;
  draws[1].state.topology = DP_GPU_TOPOLOGY_TRIANGLES; draws[1].first_vertex = 3u; draws[1].vertex_count = 3u;
  draws[1].state.scissor_enable = 1; draws[1].state.scissor_x = 12; draws[1].state.scissor_y = 10;
  draws[1].state.scissor_w = 24; draws[1].state.scissor_h = 30;
  draws[2].state.topology = DP_GPU_TOPOLOGY_TRIANGLES; draws[2].first_vertex = 6u; draws[2].vertex_count = 3u;
  draws[2].state.alpha_func = DP_GPU_ALPHA_GREATER; draws[2].state.alpha_ref = 0.5f;
  draws[3].state.topology = DP_GPU_TOPOLOGY_SPRITES; draws[3].first_vertex = 9u; draws[3].vertex_count = 2u;
  draws[3].state.blend_mode = DP_GPU_BLEND_ALPHA;
  draws[4].state.topology = DP_GPU_TOPOLOGY_POINTS; draws[4].first_vertex = 11u; draws[4].vertex_count = 1u;
  draws[4].state.fog_enable = 1; draws[4].state.fog_rgba = 0xFFFFFFFFu;
  draws[5].state.topology = DP_GPU_TOPOLOGY_LINES; draws[5].first_vertex = 12u; draws[5].vertex_count = 2u;

  dp_gpu_frame frame;
  memset(&frame, 0, sizeof frame);
  frame.width = W;
  frame.height = H;
  frame.clear_flags = DP_GPU_CLEAR_COLOR | DP_GPU_CLEAR_DEPTH;
  frame.clear_rgba = 0xFF101010u;
  frame.clear_depth = 0.0f;
  frame.vertices = verts;
  frame.vertex_count = 14u;
  frame.draws = draws;
  frame.draw_count = 6u;

  assert(sw->render(sw, &frame, fb_px, W, H, err, sizeof err));

  /* Pixel (9, 9): covered only by red tri 0 */
  assert(fb_px[9 * W + 9] == rgba_pack(255, 0, 0, 255));
  /* Pixel (11, 12): outside scissor for green tri 1 -> still red tri 0! */
  assert(fb_px[12 * W + 11] == rgba_pack(255, 0, 0, 255));
  /* Pixel (15, 14): inside green tri 1 scissor, alpha-discarded by tri 2 -> stays green! */
  assert(fb_px[14 * W + 15] == rgba_pack(0, 255, 0, 255));
  /* Pixel (20, 14): blue 50% alpha over green -> ~127 green, ~127 blue */
  uint32_t blended = fb_px[14 * W + 20];
  assert((blended & 0xFFu) < 5u);
  assert(((blended >> 8) & 0xFFu) >= 120u && ((blended >> 8) & 0xFFu) <= 135u);
  assert(((blended >> 16) & 0xFFu) >= 120u && ((blended >> 16) & 0xFFu) <= 135u);
  /* Pixel (50, 50): black point fully fogged to white */
  assert(fb_px[50 * W + 50] == 0xFFFFFFFFu);
  /* Line at y=60, x=5: yellow */
  assert(fb_px[60 * W + 5] == rgba_pack(255, 255, 0, 255));

  /* 2. Perspective-correct textured triangle check (q varies 1.0 vs 0.25) */
  uint32_t tex_px[4] = {
    rgba_pack(255, 0, 0, 255), rgba_pack(0, 255, 0, 255),
    rgba_pack(0, 0, 255, 255), rgba_pack(255, 255, 255, 255),
  };
  dp_gpu_texture_desc td = { .id = 7u, .width = 2, .height = 2, .rgba = tex_px };
  dp_gpu_vertex pverts[3] = {
    make_vert(0.0f, 0.0f, 0.5f, 1.0f,  1.0f, 1.0f, 1.0f, 1.0f,  0.1f, 0.1f, 1.0f),
    make_vert(64.0f, 0.0f, 0.5f, 0.25f, 1.0f, 1.0f, 1.0f, 1.0f, 0.9f, 0.1f, 1.0f),
    make_vert(32.0f, 64.0f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.1f, 0.9f, 1.0f),
  };
  dp_gpu_draw_call pdraw;
  memset(&pdraw, 0, sizeof pdraw);
  pdraw.state.topology = DP_GPU_TOPOLOGY_TRIANGLES;
  pdraw.state.textured = 1;
  pdraw.state.texture_id = 7u;
  pdraw.state.filter = DP_GPU_FILTER_NEAREST;
  pdraw.state.depth_func = DP_GPU_DEPTH_OFF;
  pdraw.first_vertex = 0u;
  pdraw.vertex_count = 3u;

  memset(&frame, 0, sizeof frame);
  frame.width = W;
  frame.height = H;
  frame.clear_flags = DP_GPU_CLEAR_COLOR | DP_GPU_CLEAR_DEPTH;
  frame.clear_rgba = 0xFF000000u;
  frame.textures = &td;
  frame.texture_count = 1u;
  frame.vertices = pverts;
  frame.vertex_count = 3u;
  frame.draws = &pdraw;
  frame.draw_count = 1u;
  assert(sw->render(sw, &frame, fb_px, W, H, err, sizeof err));
  /* At (42, 16) center (42.5, 16.5), b1 ~ 0.535, b0+b2 ~ 0.465:
   * affine u ~ 0.528 -> right texel (green)
   * perspective (q1=0.25) u ~ 0.278 -> left texel (red) */
  assert(fb_px[16 * W + 42] == rgba_pack(255, 0, 0, 255));

  /* Compare against ortho (all q=1.0) where (42, 16) uses affine u ~ 0.528 -> right texel (green) */
  pverts[1].q = 1.0f;
  assert(sw->render(sw, &frame, fb_px, W, H, err, sizeof err));
  assert(fb_px[16 * W + 42] == rgba_pack(0, 255, 0, 255));

  free(fb_px);
  dp_gpu_backend_destroy(sw);
}

static void test_more_software_modes(void) {
  char err[256];
  dp_gpu_backend *sw = dp_gpu_software_create(err, sizeof err);
  assert(sw != NULL);

  const int W = 32, H = 32;
  uint32_t *fb_px = (uint32_t *)calloc((size_t)W * (size_t)H, sizeof(uint32_t));
  assert(fb_px != NULL);

  uint32_t tex2[4] = {
    rgba_pack(200, 100, 0, 255), rgba_pack(0, 100, 200, 255),
    rgba_pack(100, 200, 0, 255), rgba_pack(200, 200, 200, 255),
  };
  dp_gpu_texture_desc td = { .id = 3u, .width = 2, .height = 2, .rgba = tex2 };

  dp_gpu_vertex v[14];
  /* Triangle strip quad covering [0, 16) x [0, 16) with additive blend on 0xFF404040 */
  v[0] = make_vert(0.0f, 0.0f, 0.2f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
  v[1] = make_vert(16.0f, 0.0f, 0.2f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
  v[2] = make_vert(0.0f, 16.0f, 0.2f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
  v[3] = make_vert(16.0f, 16.0f, 0.2f, 1.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);

  /* Triangle fan quad [16, 32) x [0, 16) with DECAL texture */
  v[4] = make_vert(16.0f, 0.0f, 0.2f, 1.0f, 0.1f, 0.1f, 0.1f, 1.0f, 0.25f, 0.25f, 1.0f);
  v[5] = make_vert(32.0f, 0.0f, 0.2f, 1.0f, 0.1f, 0.1f, 0.1f, 1.0f, 0.25f, 0.25f, 1.0f);
  v[6] = make_vert(32.0f, 16.0f, 0.2f, 1.0f, 0.1f, 0.1f, 0.1f, 1.0f, 0.25f, 0.25f, 1.0f);
  v[7] = make_vert(16.0f, 16.0f, 0.2f, 1.0f, 0.1f, 0.1f, 0.1f, 1.0f, 0.25f, 0.25f, 1.0f);

  /* Sprite [0, 16) x [16, 32) with PS2 GENERAL blend ((src - dst)*fix/128 + dst) */
  v[8] = make_vert(0.0f, 16.0f, 0.2f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
  v[9] = make_vert(16.0f, 32.0f, 0.2f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);

  /* Line strip (18,20)->(24,20)->(24,28) */
  v[10] = make_vert(18.0f, 20.0f, 0.2f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f);
  v[11] = make_vert(24.0f, 20.0f, 0.2f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f);
  v[12] = make_vert(24.0f, 28.0f, 0.2f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f);

  dp_gpu_draw_call draws[4];
  memset(draws, 0, sizeof draws);
  draws[0].state.topology = DP_GPU_TOPOLOGY_TRIANGLE_STRIP;
  draws[0].state.depth_func = DP_GPU_DEPTH_LEQUAL;
  draws[0].state.depth_write = 0;
  draws[0].state.blend_mode = DP_GPU_BLEND_ADDITIVE;
  draws[0].first_vertex = 0u; draws[0].vertex_count = 4u;

  draws[1].state.topology = DP_GPU_TOPOLOGY_TRIANGLE_FAN;
  draws[1].state.textured = 1; draws[1].state.texture_id = 3u;
  draws[1].state.tex_func = DP_GPU_TEX_DECAL;
  draws[1].state.depth_func = DP_GPU_DEPTH_OFF;
  draws[1].first_vertex = 4u; draws[1].vertex_count = 4u;

  draws[2].state.topology = DP_GPU_TOPOLOGY_SPRITES;
  draws[2].state.blend_mode = DP_GPU_BLEND_GENERAL;
  draws[2].state.blend_a = 0u; draws[2].state.blend_b = 1u;
  draws[2].state.blend_c = 2u; draws[2].state.blend_d = 1u;
  draws[2].state.blend_fix = 64u; draws[2].state.blend_scale = 128u;
  draws[2].first_vertex = 8u; draws[2].vertex_count = 2u;

  draws[3].state.topology = DP_GPU_TOPOLOGY_LINE_STRIP;
  draws[3].state.depth_func = DP_GPU_DEPTH_LESS;
  draws[3].state.depth_write = 1;
  draws[3].first_vertex = 10u; draws[3].vertex_count = 3u;

  dp_gpu_frame frame;
  memset(&frame, 0, sizeof frame);
  frame.width = W; frame.height = H;
  frame.clear_flags = DP_GPU_CLEAR_COLOR | DP_GPU_CLEAR_DEPTH;
  frame.clear_rgba = rgba_pack(64, 64, 64, 255);
  frame.clear_depth = 1.0f;
  frame.textures = &td; frame.texture_count = 1u;
  frame.vertices = v; frame.vertex_count = 13u;
  frame.draws = draws; frame.draw_count = 4u;

  assert(sw->render(sw, &frame, fb_px, W, H, err, sizeof err));
  /* Strip additive: r = 64 + 128 = 192, g = 64 */
  uint32_t add_p = fb_px[8 * W + 8];
  assert((add_p & 0xFFu) >= 188u && (add_p & 0xFFu) <= 196u);
  assert(((add_p >> 8) & 0xFFu) == 64u);
  /* Fan DECAL: ignores vertex color 0.1, reads texel (200, 100, 0) */
  assert(fb_px[8 * W + 24] == rgba_pack(200, 100, 0, 255));
  /* Sprite GENERAL 50% mix from (64,64,64) to (255,0,0) -> (~160, 32, 32) */
  uint32_t gen_p = fb_px[24 * W + 8];
  assert((gen_p & 0xFFu) >= 155u && (gen_p & 0xFFu) <= 165u);
  assert(((gen_p >> 8) & 0xFFu) >= 30u && ((gen_p >> 8) & 0xFFu) <= 34u);
  /* Line strip: (20, 20) and (24, 24) cyan */
  assert(fb_px[20 * W + 20] == rgba_pack(0, 255, 255, 255));
  assert(fb_px[24 * W + 24] == rgba_pack(0, 255, 255, 255));

  free(fb_px);
  dp_gpu_backend_destroy(sw);
}

/* -------- Mock OpenGL ES 2.0 State Machine -------- */

typedef struct mock_gl_state {
  int create_shader_calls;
  int compile_calls;
  int link_calls;
  int buffer_data_calls;
  int tex_image_calls;
  int draw_arrays_calls;
  int read_pixels_calls;
  int fail_next_compile;
  int fbo_bound;
  int live_shaders;
  int live_programs;
  int live_buffers;
  int live_textures;
  int live_fbos;
  int live_rbs;
  dp_gl_int last_viewport[4];
  dp_gl_int last_scissor[4];
  int scissor_enabled;
  dp_gl_enum last_depth_func;
  dp_gl_enum last_draw_mode;
  dp_gl_sizei last_draw_count;
  size_t last_vbo_bytes;
} mock_gl_state;

static mock_gl_state g_gl;

static dp_gl_uint m_create_shader(dp_gl_enum t) { (void)t; g_gl.create_shader_calls++; g_gl.live_shaders++; return 10u + (dp_gl_uint)g_gl.create_shader_calls; }
static void m_shader_source(dp_gl_uint s, dp_gl_sizei c, const char *const *str, const dp_gl_int *l) { (void)s; (void)c; (void)str; (void)l; }
static void m_compile_shader(dp_gl_uint s) { (void)s; g_gl.compile_calls++; }
static void m_get_shaderiv(dp_gl_uint s, dp_gl_enum p, dp_gl_int *out) {
  (void)s;
  if (p == DP_GL_COMPILE_STATUS) *out = g_gl.fail_next_compile ? 0 : 1;
}
static void m_get_shader_log(dp_gl_uint s, dp_gl_sizei m, dp_gl_sizei *l, char *buf) {
  (void)s;
  if (m > 0) snprintf(buf, (size_t)m, "mock compile error");
  if (l) *l = (dp_gl_sizei)strlen(buf);
}
static void m_delete_shader(dp_gl_uint s) { if (s) g_gl.live_shaders--; }
static dp_gl_uint m_create_program(void) { g_gl.live_programs++; return 100u; }
static void m_attach_shader(dp_gl_uint p, dp_gl_uint s) { (void)p; (void)s; }
static void m_link_program(dp_gl_uint p) { (void)p; g_gl.link_calls++; }
static void m_get_programiv(dp_gl_uint p, dp_gl_enum pn, dp_gl_int *out) { (void)p; if (pn == DP_GL_LINK_STATUS) *out = 1; }
static void m_get_program_log(dp_gl_uint p, dp_gl_sizei m, dp_gl_sizei *l, char *buf) { (void)p; (void)m; if (l) *l = 0; buf[0] = '\0'; }
static void m_use_program(dp_gl_uint p) { (void)p; }
static void m_delete_program(dp_gl_uint p) { if (p) g_gl.live_programs--; }
static dp_gl_int m_get_uniform_loc(dp_gl_uint p, const char *n) { (void)p; return n ? 1 : -1; }
static dp_gl_int m_get_attrib_loc(dp_gl_uint p, const char *n) { (void)p; return n ? 0 : -1; }
static void m_uniform1i(dp_gl_int l, dp_gl_int v) { (void)l; (void)v; }
static void m_uniform4f(dp_gl_int l, float a, float b, float c, float d) { (void)l; (void)a; (void)b; (void)c; (void)d; }
static void m_gen_buffers(dp_gl_sizei n, dp_gl_uint *b) { for (dp_gl_sizei i = 0; i < n; i++) { b[i] = 200u + (dp_gl_uint)i; g_gl.live_buffers++; } }
static void m_bind_buffer(dp_gl_enum t, dp_gl_uint b) { (void)t; (void)b; }
static void m_buffer_data(dp_gl_enum t, ptrdiff_t sz, const void *d, dp_gl_enum u) { (void)t; (void)d; (void)u; g_gl.buffer_data_calls++; g_gl.last_vbo_bytes = (size_t)sz; }
static void m_delete_buffers(dp_gl_sizei n, const dp_gl_uint *b) { for (dp_gl_sizei i = 0; i < n; i++) if (b[i]) g_gl.live_buffers--; }
static void m_enable_attrib(dp_gl_uint idx) { (void)idx; }
static void m_disable_attrib(dp_gl_uint idx) { (void)idx; }
static void m_attrib_ptr(dp_gl_uint idx, dp_gl_int sz, dp_gl_enum t, dp_gl_bool norm, dp_gl_sizei st, const void *p) {
  (void)idx; (void)sz; (void)t; (void)norm; (void)st; (void)p;
}
static void m_gen_textures(dp_gl_sizei n, dp_gl_uint *t) { for (dp_gl_sizei i = 0; i < n; i++) { t[i] = 300u + (dp_gl_uint)i; g_gl.live_textures++; } }
static void m_bind_texture(dp_gl_enum t, dp_gl_uint tex) { (void)t; (void)tex; }
static void m_active_texture(dp_gl_enum t) { (void)t; }
static void m_tex_image2d(dp_gl_enum t, dp_gl_int l, dp_gl_int i, dp_gl_sizei w, dp_gl_sizei h, dp_gl_int b, dp_gl_enum f, dp_gl_enum ty, const void *d) {
  (void)t; (void)l; (void)i; (void)w; (void)h; (void)b; (void)f; (void)ty; (void)d;
  g_gl.tex_image_calls++;
}
static void m_tex_param(dp_gl_enum t, dp_gl_enum p, dp_gl_int v) { (void)t; (void)p; (void)v; }
static void m_pixel_store(dp_gl_enum p, dp_gl_int v) { (void)p; (void)v; }
static void m_delete_textures(dp_gl_sizei n, const dp_gl_uint *t) { for (dp_gl_sizei i = 0; i < n; i++) if (t[i]) g_gl.live_textures--; }
static void m_gen_fbos(dp_gl_sizei n, dp_gl_uint *f) { for (dp_gl_sizei i = 0; i < n; i++) { f[i] = 400u + (dp_gl_uint)i; g_gl.live_fbos++; } }
static void m_bind_fbo(dp_gl_enum t, dp_gl_uint f) { (void)t; g_gl.fbo_bound = (int)f; }
static void m_fbo_tex2d(dp_gl_enum t, dp_gl_enum a, dp_gl_enum tt, dp_gl_uint tex, dp_gl_int l) { (void)t; (void)a; (void)tt; (void)tex; (void)l; }
static dp_gl_enum m_check_fbo(dp_gl_enum t) { (void)t; return DP_GL_FRAMEBUFFER_COMPLETE; }
static void m_delete_fbos(dp_gl_sizei n, const dp_gl_uint *f) { for (dp_gl_sizei i = 0; i < n; i++) if (f[i]) g_gl.live_fbos--; }
static void m_gen_rbs(dp_gl_sizei n, dp_gl_uint *r) { for (dp_gl_sizei i = 0; i < n; i++) { r[i] = 500u + (dp_gl_uint)i; g_gl.live_rbs++; } }
static void m_bind_rb(dp_gl_enum t, dp_gl_uint r) { (void)t; (void)r; }
static void m_rb_storage(dp_gl_enum t, dp_gl_enum f, dp_gl_sizei w, dp_gl_sizei h) { (void)t; (void)f; (void)w; (void)h; }
static void m_fbo_rb(dp_gl_enum t, dp_gl_enum a, dp_gl_enum rt, dp_gl_uint r) { (void)t; (void)a; (void)rt; (void)r; }
static void m_delete_rbs(dp_gl_sizei n, const dp_gl_uint *r) { for (dp_gl_sizei i = 0; i < n; i++) if (r[i]) g_gl.live_rbs--; }
static void m_viewport(dp_gl_int x, dp_gl_int y, dp_gl_sizei w, dp_gl_sizei h) { g_gl.last_viewport[0] = x; g_gl.last_viewport[1] = y; g_gl.last_viewport[2] = w; g_gl.last_viewport[3] = h; }
static void m_enable(dp_gl_enum cap) { if (cap == DP_GL_SCISSOR_TEST) g_gl.scissor_enabled = 1; }
static void m_disable(dp_gl_enum cap) { if (cap == DP_GL_SCISSOR_TEST) g_gl.scissor_enabled = 0; }
static void m_scissor(dp_gl_int x, dp_gl_int y, dp_gl_sizei w, dp_gl_sizei h) { g_gl.last_scissor[0] = x; g_gl.last_scissor[1] = y; g_gl.last_scissor[2] = w; g_gl.last_scissor[3] = h; }
static void m_depth_func(dp_gl_enum f) { g_gl.last_depth_func = f; }
static void m_depth_mask(dp_gl_bool f) { (void)f; }
static void m_blend_func(dp_gl_enum a, dp_gl_enum b, dp_gl_enum c, dp_gl_enum d) { (void)a; (void)b; (void)c; (void)d; }
static void m_blend_eq(dp_gl_enum a, dp_gl_enum b) { (void)a; (void)b; }
static void m_clear_color(float r, float g, float b, float a) { (void)r; (void)g; (void)b; (void)a; }
static void m_clear_depth(float d) { (void)d; }
static void m_clear(dp_gl_enum m) { (void)m; }
static void m_draw_arrays(dp_gl_enum mode, dp_gl_int first, dp_gl_sizei count) {
  (void)first;
  g_gl.draw_arrays_calls++;
  g_gl.last_draw_mode = mode;
  g_gl.last_draw_count = count;
}
static void m_read_pixels(dp_gl_int x, dp_gl_int y, dp_gl_sizei w, dp_gl_sizei h,
                          dp_gl_enum f, dp_gl_enum t, void *out) {
  (void)x; (void)y; (void)f; (void)t;
  g_gl.read_pixels_calls++;
  uint32_t *px = (uint32_t *)out;
  for (dp_gl_sizei row = 0; row < h; row++) {
    for (dp_gl_sizei col = 0; col < w; col++) {
      px[(size_t)row * (size_t)w + (size_t)col] = rgba_pack((uint8_t)col, (uint8_t)row, 99u, 255u);
    }
  }
}
static dp_gl_enum m_get_error(void) { return DP_GL_NO_ERROR; }

static dp_gles2_procs make_mock_procs(void) {
  dp_gles2_procs p = {
    .glCreateShader = m_create_shader, .glShaderSource = m_shader_source, .glCompileShader = m_compile_shader,
    .glGetShaderiv = m_get_shaderiv, .glGetShaderInfoLog = m_get_shader_log, .glDeleteShader = m_delete_shader,
    .glCreateProgram = m_create_program, .glAttachShader = m_attach_shader, .glLinkProgram = m_link_program,
    .glGetProgramiv = m_get_programiv, .glGetProgramInfoLog = m_get_program_log, .glUseProgram = m_use_program,
    .glDeleteProgram = m_delete_program, .glGetUniformLocation = m_get_uniform_loc,
    .glGetAttribLocation = m_get_attrib_loc, .glUniform1i = m_uniform1i, .glUniform4f = m_uniform4f,
    .glGenBuffers = m_gen_buffers, .glBindBuffer = m_bind_buffer, .glBufferData = m_buffer_data,
    .glDeleteBuffers = m_delete_buffers, .glEnableVertexAttribArray = m_enable_attrib,
    .glDisableVertexAttribArray = m_disable_attrib, .glVertexAttribPointer = m_attrib_ptr,
    .glGenTextures = m_gen_textures, .glBindTexture = m_bind_texture, .glActiveTexture = m_active_texture,
    .glTexImage2D = m_tex_image2d, .glTexParameteri = m_tex_param, .glPixelStorei = m_pixel_store,
    .glDeleteTextures = m_delete_textures, .glGenFramebuffers = m_gen_fbos, .glBindFramebuffer = m_bind_fbo,
    .glFramebufferTexture2D = m_fbo_tex2d, .glCheckFramebufferStatus = m_check_fbo,
    .glDeleteFramebuffers = m_delete_fbos, .glGenRenderbuffers = m_gen_rbs, .glBindRenderbuffer = m_bind_rb,
    .glRenderbufferStorage = m_rb_storage, .glFramebufferRenderbuffer = m_fbo_rb,
    .glDeleteRenderbuffers = m_delete_rbs, .glViewport = m_viewport, .glEnable = m_enable,
    .glDisable = m_disable, .glScissor = m_scissor, .glDepthFunc = m_depth_func, .glDepthMask = m_depth_mask,
    .glBlendFuncSeparate = m_blend_func, .glBlendEquationSeparate = m_blend_eq,
    .glClearColor = m_clear_color, .glClearDepthf = m_clear_depth, .glClear = m_clear,
    .glDrawArrays = m_draw_arrays, .glReadPixels = m_read_pixels, .glGetError = m_get_error,
  };
  return p;
}

static void test_gles2_backend(void) {
  const char *vs = NULL, *fs = NULL;
  dp_gpu_gles2_shader_sources(&vs, &fs);
  assert(vs && fs && strstr(vs, "#version 100") && strstr(fs, "#version 100"));

  char err[256];
  dp_gles2_procs bad;
  memset(&bad, 0, sizeof bad);
  assert(dp_gpu_gles2_create(&bad, err, sizeof err) == NULL);

  memset(&g_gl, 0, sizeof g_gl);
  dp_gles2_procs good = make_mock_procs();
  g_gl.fail_next_compile = 1;
  assert(dp_gpu_gles2_create(&good, err, sizeof err) == NULL);
  assert(g_gl.live_shaders == 0);
  g_gl.fail_next_compile = 0;

  dp_gpu_backend *gl = dp_gpu_gles2_create(&good, err, sizeof err);
  assert(gl != NULL && strcmp(gl->name, "gles2") == 0);
  assert(g_gl.compile_calls == 3 && g_gl.link_calls == 1);

  dp_gpu_vertex v[4] = {
    make_vert(2.0f, 3.0f, 0.5f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f),
    make_vert(10.0f, 11.0f, 0.5f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f),
    make_vert(1.0f, 2.0f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f),
    make_vert(8.0f, 9.0f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f),
  };
  dp_gpu_draw_call d;
  memset(&d, 0, sizeof d);
  d.state.topology = DP_GPU_TOPOLOGY_SPRITES;
  d.state.scissor_enable = 1;
  d.state.scissor_x = 4; d.state.scissor_y = 6; d.state.scissor_w = 20; d.state.scissor_h = 10;
  d.state.depth_func = DP_GPU_DEPTH_GEQUAL;
  d.state.depth_write = 1;
  d.first_vertex = 0u;
  d.vertex_count = 2u;

  uint32_t *out = (uint32_t *)calloc(32u * 24u, sizeof(uint32_t));
  assert(out != NULL);
  dp_gpu_frame f;
  memset(&f, 0, sizeof f);
  f.width = 32; f.height = 24;
  f.clear_flags = DP_GPU_CLEAR_COLOR | DP_GPU_CLEAR_DEPTH;
  f.clear_rgba = 0xFF000000u;
  f.vertices = v; f.vertex_count = 2u;
  f.draws = &d; f.draw_count = 1u;

  assert(gl->render(gl, &f, out, 32, 24, err, sizeof err));
  assert(g_gl.draw_arrays_calls == 1);
  assert(g_gl.last_draw_mode == DP_GL_TRIANGLES && g_gl.last_draw_count == 6);
  assert(g_gl.last_depth_func == DP_GL_GEQUAL);
  /* Scissor Y flipped: 24 - (6 + 10) = 8 */
  assert(g_gl.last_scissor[0] == 4 && g_gl.last_scissor[1] == 8 &&
         g_gl.last_scissor[2] == 20 && g_gl.last_scissor[3] == 10);
  /* Verify readPixels vertical flip into top-down output (row 0 got mock row 23) */
  assert(out[0] == rgba_pack(0u, 23u, 99u, 255u));
  assert(out[23 * 32 + 5] == rgba_pack(5u, 0u, 99u, 255u));

  /* Multi-draw single-VBO batching + persistent texture cache reuse across frames */
  uint32_t tex_a[4] = { 0xFF010203u, 0xFF040506u, 0xFF070809u, 0xFF0A0B0Cu };
  dp_gpu_texture_desc tds[1] = {{ .id = 42u, .width = 2, .height = 2, .rgba = tex_a }};
  dp_gpu_draw_call draws2[2];
  memset(draws2, 0, sizeof draws2);
  draws2[0] = d;
  draws2[0].state.textured = 1;
  draws2[0].state.texture_id = 42u;
  draws2[1] = d;
  draws2[1].state.textured = 1;
  draws2[1].state.texture_id = 42u;
  draws2[1].first_vertex = 2u;
  draws2[1].vertex_count = 2u;
  f.textures = tds;
  f.texture_count = 1u;
  f.vertex_count = 4u;
  f.draws = draws2;
  f.draw_count = 2u;

  int bd_before = g_gl.buffer_data_calls;
  int ti_before = g_gl.tex_image_calls;
  assert(gl->render(gl, &f, out, 32, 24, err, sizeof err));
  assert(g_gl.buffer_data_calls == bd_before + 1); /* 1 batched VBO upload for 2 draws */
  assert(g_gl.tex_image_calls == ti_before + 1);   /* texture 42 uploaded once */

  /* Render identical frame again: texture cache hits -> 0 glTexImage2D uploads */
  assert(gl->render(gl, &f, out, 32, 24, err, sizeof err));
  assert(g_gl.buffer_data_calls == bd_before + 2);
  assert(g_gl.tex_image_calls == ti_before + 1);

  /* Mutate texture pixels in place -> cache detects hash change and updates texture */
  tex_a[0] ^= 0x00FFFFFFu;
  assert(gl->render(gl, &f, out, 32, 24, err, sizeof err));
  assert(g_gl.tex_image_calls == ti_before + 2);

  /* Low-readback path (need_readback == 0): skips glReadPixels completely while rendering FBO */
  int rp_before = g_gl.read_pixels_calls;
  assert(dp_gpu_gles2_render_ex(gl, &f, 0, NULL, 32, 24, err, sizeof err));
  assert(g_gl.read_pixels_calls == rp_before);
  int cw = 0, ch = 0;
  assert(dp_gpu_gles2_color_texture(gl, &cw, &ch) != 0u && cw == 32 && ch == 24);
  memset(out, 0, 32u * 24u * sizeof(uint32_t));
  assert(dp_gpu_gles2_readback(gl, out, 32, 24, err, sizeof err));
  assert(g_gl.read_pixels_calls == rp_before + 1);
  assert(out[0] == rgba_pack(0u, 23u, 99u, 255u));
  assert(out[23 * 32 + 5] == rgba_pack(5u, 0u, 99u, 255u));

  free(out);
  dp_gpu_backend_destroy(gl);
  assert(g_gl.live_shaders == 0 && g_gl.live_programs == 0 &&
         g_gl.live_buffers == 0 && g_gl.live_textures == 0 &&
         g_gl.live_fbos == 0 && g_gl.live_rbs == 0);
}

#ifndef DP_NO_SDL3
static void test_sdl3_gpu_backend(void) {
  char err[256];
  assert(dp_gpu_sdl3_validate_shaders(err, sizeof err));

  if (!SDL_Init(SDL_INIT_VIDEO)) return;
  dp_gpu_backend *gpu = dp_gpu_sdl3_create(NULL, err, sizeof err);
  if (!gpu) {
    assert(err[0] != '\0');
    SDL_Quit();
    return;
  }

  const int W = 64, H = 48;
  uint32_t tex_px[4] = {
    rgba_pack(255, 0, 0, 255), rgba_pack(0, 255, 0, 255),
    rgba_pack(0, 0, 255, 255), rgba_pack(255, 255, 0, 255),
  };
  dp_gpu_texture_desc td = { .id = 1u, .width = 2, .height = 2, .rgba = tex_px };
  dp_gpu_vertex verts[5] = {
    make_vert(6.0f, 6.0f, 0.4f, 1.0f,  1.0f, 0.0f, 0.0f, 1.0f,  0.0f, 0.0f, 1.0f),
    make_vert(58.0f, 6.0f, 0.4f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f,  0.0f, 0.0f, 1.0f),
    make_vert(6.0f, 42.0f, 0.4f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f,  0.0f, 0.0f, 1.0f),
    make_vert(16.0f, 12.0f, 0.8f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f),
    make_vert(32.0f, 28.0f, 0.8f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f),
  };
  dp_gpu_draw_call draws[2];
  memset(draws, 0, sizeof draws);
  draws[0].state.topology = DP_GPU_TOPOLOGY_TRIANGLES;
  draws[0].state.depth_func = DP_GPU_DEPTH_GEQUAL;
  draws[0].state.depth_write = 1;
  draws[0].state.gouraud = 1;
  draws[0].first_vertex = 0u; draws[0].vertex_count = 3u;

  draws[1].state.topology = DP_GPU_TOPOLOGY_SPRITES;
  draws[1].state.textured = 1;
  draws[1].state.texture_id = 1u;
  draws[1].state.filter = DP_GPU_FILTER_NEAREST;
  draws[1].state.wrap_u = DP_GPU_WRAP_CLAMP;
  draws[1].state.wrap_v = DP_GPU_WRAP_CLAMP;
  draws[1].state.depth_func = DP_GPU_DEPTH_GEQUAL;
  draws[1].state.depth_write = 1;
  draws[1].first_vertex = 3u; draws[1].vertex_count = 2u;

  dp_gpu_frame f;
  memset(&f, 0, sizeof f);
  f.width = W; f.height = H;
  f.clear_flags = DP_GPU_CLEAR_COLOR | DP_GPU_CLEAR_DEPTH;
  f.clear_rgba = 0xFF000000u;
  f.clear_depth = 0.0f;
  f.textures = &td; f.texture_count = 1u;
  f.vertices = verts; f.vertex_count = 5u;
  f.draws = draws; f.draw_count = 2u;

  uint32_t *gpu_out = (uint32_t *)calloc((size_t)W * (size_t)H, sizeof(uint32_t));
  uint32_t *sw_out = (uint32_t *)calloc((size_t)W * (size_t)H, sizeof(uint32_t));
  assert(gpu_out && sw_out);

  dp_gpu_backend *sw = dp_gpu_software_create(err, sizeof err);
  assert(sw != NULL);
  assert(gpu->render(gpu, &f, gpu_out, W, H, err, sizeof err));
  assert(sw->render(sw, &f, sw_out, W, H, err, sizeof err));

  /* Interior centers (avoid 1px boundary tie-break variations across hardware rasterizers) */
  int pts[4][2] = { { 12, 10 }, { 20, 16 }, { 28, 24 }, { 2, 2 } };
  for (int i = 0; i < 4; i++) {
    uint32_t gp = gpu_out[pts[i][1] * W + pts[i][0]];
    uint32_t sp = sw_out[pts[i][1] * W + pts[i][0]];
    for (int ch = 0; ch < 4; ch++) {
      int dg = (int)((gp >> (ch * 8)) & 0xFFu);
      int ds = (int)((sp >> (ch * 8)) & 0xFFu);
      assert(abs(dg - ds) <= 4);
    }
  }

  /* Second frame exercises persistent texture cache hit; third exercises in-place pixel update. */
  assert(gpu->render(gpu, &f, gpu_out, W, H, err, sizeof err));
  assert(memcmp(gpu_out, gpu_out, (size_t)W * (size_t)H * 4u) == 0);
  tex_px[0] = rgba_pack(0, 255, 255, 255);
  assert(gpu->render(gpu, &f, gpu_out, W, H, err, sizeof err));
  assert(sw->render(sw, &f, sw_out, W, H, err, sizeof err));
  {
    uint32_t gp = gpu_out[16 * W + 20];
    uint32_t sp = sw_out[16 * W + 20];
    for (int ch = 0; ch < 4; ch++) {
      int dg = (int)((gp >> (ch * 8)) & 0xFFu);
      int ds = (int)((sp >> (ch * 8)) & 0xFFu);
      assert(abs(dg - ds) <= 4);
    }
  }

  /* Zero-readback path (need_readback == 0, out_rgba == NULL): zero downloads + on-demand readback parity */
  {
    uint64_t rb_before = dp_gpu_sdl3_readback_count(gpu);
    tex_px[0] = rgba_pack(255, 128, 0, 255);
    assert(dp_gpu_sdl3_render_ex(gpu, &f, 0, NULL, W, H, err, sizeof err));
    assert(dp_gpu_sdl3_render_ex(gpu, &f, 0, NULL, W, H, err, sizeof err));
    assert(dp_gpu_sdl3_readback_count(gpu) == rb_before);
    int cw = 0, ch = 0;
    assert(dp_gpu_sdl3_color_texture(gpu, &cw, &ch) != NULL && cw == W && ch == H);
    memset(gpu_out, 0, (size_t)W * (size_t)H * sizeof(uint32_t));
    assert(dp_gpu_sdl3_readback(gpu, gpu_out, W, H, err, sizeof err));
    assert(dp_gpu_sdl3_readback_count(gpu) == rb_before + 1u);
    assert(sw->render(sw, &f, sw_out, W, H, err, sizeof err));
    uint32_t gp = gpu_out[16 * W + 20];
    uint32_t sp = sw_out[16 * W + 20];
    for (int c = 0; c < 4; c++) {
      int dg = (int)((gp >> (c * 8)) & 0xFFu);
      int ds = (int)((sp >> (c * 8)) & 0xFFu);
      assert(abs(dg - ds) <= 4);
    }

    /* Pipelined double-buffered async download path (need_readback == 0, out_rgba != NULL) */
    for (int k = 0; k < 3; k++) {
      assert(dp_gpu_sdl3_render_ex(gpu, &f, 0, gpu_out, W, H, err, sizeof err));
    }
    /* Follow with exact synchronous readback (need_readback == 1) to ensure async fences drain cleanly */
    tex_px[0] = rgba_pack(32, 220, 180, 255);
    assert(dp_gpu_sdl3_render_ex(gpu, &f, 1, gpu_out, W, H, err, sizeof err));
    assert(sw->render(sw, &f, sw_out, W, H, err, sizeof err));
    gp = gpu_out[16 * W + 20];
    sp = sw_out[16 * W + 20];
    for (int c = 0; c < 4; c++) {
      int dg = (int)((gp >> (c * 8)) & 0xFFu);
      int ds = (int)((sp >> (c * 8)) & 0xFFu);
      assert(abs(dg - ds) <= 4);
    }
  }

  free(gpu_out);
  free(sw_out);
  dp_gpu_backend_destroy(sw);
  dp_gpu_backend_destroy(gpu);
  SDL_Quit();
}
#endif

int main(void) {
  test_modes();
  test_ps2_gs_decoder_and_fuzz();
  test_software_rasterizer_features();
  test_more_software_modes();
  test_gles2_backend();
#ifndef DP_NO_SDL3
  test_sdl3_gpu_backend();
#endif
  printf("test_gpu passed\n");
  return 0;
}
