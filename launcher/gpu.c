/*
 * Console-agnostic 3D draw-list decoder (PS2 GS byte streams) and pure-C11
 * perspective-correct software rasterizer. Keeps zero SDL3/OpenGL headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "gpu.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DP_GPU_MAX_VERTICES (1u << 20)
#define DP_GPU_MAX_DRAWS (1u << 16)
#define DP_GPU_MAX_TEXTURES (1u << 12)

static void set_err(char *err, size_t err_size, const char *msg) {
  if (!err || err_size == 0u) return;
  snprintf(err, err_size, "%s", msg ? msg : "unknown gpu error");
}

static uint32_t read_u32_le(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t read_u64_le(const uint8_t *p) {
  return (uint64_t)read_u32_le(p) | ((uint64_t)read_u32_le(p + 4) << 32);
}

static float bits_to_float(uint32_t bits) {
  float out = 0.0f;
  memcpy(&out, &bits, sizeof out);
  return out;
}

static uint32_t field64(uint64_t value, int shift, int width) {
  if (width >= 32) return (uint32_t)(value >> shift);
  return (uint32_t)(value >> shift) & ((1u << width) - 1u);
}

static int sign_ext16(uint32_t value) {
  value &= 0xFFFFu;
  return (value & 0x8000u) ? (int)(value | ~0xFFFFu) : (int)value;
}

static float clamp01(float v) {
  if (!(v > 0.0f)) return 0.0f;
  if (v > 1.0f) return 1.0f;
  return v;
}

static uint8_t float_to_u8(float v) {
  float c = clamp01(v) * 255.0f + 0.5f;
  int n = (int)c;
  if (n < 0) n = 0;
  if (n > 255) n = 255;
  return (uint8_t)n;
}

int dp_gpu_parse_mode(const char *text, dp_gpu_mode *out_mode) {
  if (!text || !out_mode) return 0;
  if (strcmp(text, "auto") == 0) {
    *out_mode = DP_GPU_MODE_AUTO;
    return 1;
  }
  if (strcmp(text, "sdl3") == 0) {
    *out_mode = DP_GPU_MODE_SDL3;
    return 1;
  }
  if (strcmp(text, "gles2") == 0) {
    *out_mode = DP_GPU_MODE_GLES2;
    return 1;
  }
  if (strcmp(text, "software") == 0) {
    *out_mode = DP_GPU_MODE_SOFTWARE;
    return 1;
  }
  return 0;
}

const char *dp_gpu_mode_name(dp_gpu_mode mode) {
  switch (mode) {
    case DP_GPU_MODE_AUTO: return "auto";
    case DP_GPU_MODE_SDL3: return "sdl3";
    case DP_GPU_MODE_GLES2: return "gles2";
    case DP_GPU_MODE_SOFTWARE: return "software";
    default: return "auto";
  }
}

void dp_gpu_frame_buf_init(dp_gpu_frame_buf *buf) {
  if (!buf) return;
  memset(buf, 0, sizeof *buf);
}

void dp_gpu_frame_buf_reset(dp_gpu_frame_buf *buf) {
  if (!buf) return;
  buf->width = 0;
  buf->height = 0;
  buf->clear_flags = 0u;
  buf->clear_rgba = 0u;
  buf->clear_depth = 0.0f;
  buf->texture_count = 0u;
  buf->vertex_count = 0u;
  buf->draw_count = 0u;
}

void dp_gpu_frame_buf_free(dp_gpu_frame_buf *buf) {
  if (!buf) return;
  free(buf->textures);
  free(buf->vertices);
  free(buf->draws);
  memset(buf, 0, sizeof *buf);
}

static int grow_array(void **ptr, uint32_t *cap, uint32_t needed, size_t elem_size, uint32_t max_cap) {
  if (needed <= *cap) return 1;
  if (needed > max_cap) return 0;
  uint32_t next = *cap ? *cap : 64u;
  while (next < needed) {
    if (next > max_cap / 2u) {
      next = max_cap;
      break;
    }
    next *= 2u;
  }
  void *grown = realloc(*ptr, (size_t)next * elem_size);
  if (!grown) return 0;
  *ptr = grown;
  *cap = next;
  return 1;
}

int dp_gpu_frame_buf_add_vertex(dp_gpu_frame_buf *buf, const dp_gpu_vertex *v) {
  if (!buf || !v) return 0;
  if (!grow_array((void **)&buf->vertices, &buf->vertex_cap, buf->vertex_count + 1u,
                  sizeof(*buf->vertices), DP_GPU_MAX_VERTICES)) {
    return 0;
  }
  buf->vertices[buf->vertex_count++] = *v;
  return 1;
}

int dp_gpu_state_equal(const dp_gpu_state *a, const dp_gpu_state *b) {
  if (!a || !b) return 0;
  if (a->topology != b->topology) return 0;
  if (a->textured != b->textured) return 0;
  if (a->textured) {
    if (a->texture_id != b->texture_id || a->filter != b->filter ||
        a->wrap_u != b->wrap_u || a->wrap_v != b->wrap_v || a->tex_func != b->tex_func) {
      return 0;
    }
  }
  if (a->scissor_enable != b->scissor_enable) return 0;
  if (a->scissor_enable && (a->scissor_x != b->scissor_x || a->scissor_y != b->scissor_y ||
                            a->scissor_w != b->scissor_w || a->scissor_h != b->scissor_h)) {
    return 0;
  }
  if (a->depth_func != b->depth_func || a->depth_write != b->depth_write) return 0;
  if (a->alpha_func != b->alpha_func) return 0;
  if (a->alpha_func != DP_GPU_ALPHA_ALWAYS && a->alpha_func != DP_GPU_ALPHA_NEVER) {
    if (fabsf(a->alpha_ref - b->alpha_ref) > 1e-6f) return 0;
  }
  if (a->blend_mode != b->blend_mode) return 0;
  if (a->blend_mode == DP_GPU_BLEND_GENERAL) {
    if (a->blend_a != b->blend_a || a->blend_b != b->blend_b || a->blend_c != b->blend_c ||
        a->blend_d != b->blend_d || a->blend_fix != b->blend_fix || a->blend_scale != b->blend_scale) {
      return 0;
    }
  }
  if (a->fog_enable != b->fog_enable) return 0;
  if (a->fog_enable && a->fog_rgba != b->fog_rgba) return 0;
  if (a->gouraud != b->gouraud) return 0;
  return 1;
}

static int topology_coalescible(dp_gpu_topology topo) {
  return topo == DP_GPU_TOPOLOGY_POINTS ||
         topo == DP_GPU_TOPOLOGY_LINES ||
         topo == DP_GPU_TOPOLOGY_TRIANGLES ||
         topo == DP_GPU_TOPOLOGY_SPRITES;
}

int dp_gpu_frame_buf_add_draw(dp_gpu_frame_buf *buf, const dp_gpu_draw_call *draw) {
  if (!buf || !draw || draw->vertex_count == 0u) return 0;
  if (buf->draw_count > 0u) {
    dp_gpu_draw_call *prev = &buf->draws[buf->draw_count - 1u];
    if (topology_coalescible(draw->state.topology) &&
        prev->first_vertex + prev->vertex_count == draw->first_vertex &&
        dp_gpu_state_equal(&prev->state, &draw->state)) {
      prev->vertex_count += draw->vertex_count;
      return 1;
    }
  }
  if (!grow_array((void **)&buf->draws, &buf->draw_cap, buf->draw_count + 1u,
                  sizeof(*buf->draws), DP_GPU_MAX_DRAWS)) {
    return 0;
  }
  buf->draws[buf->draw_count++] = *draw;
  return 1;
}

int dp_gpu_frame_buf_add_texture(dp_gpu_frame_buf *buf, const dp_gpu_texture_desc *tex) {
  if (!buf || !tex || tex->width <= 0 || tex->height <= 0 || !tex->rgba) return 0;
  if (!grow_array((void **)&buf->textures, &buf->texture_cap, buf->texture_count + 1u,
                  sizeof(*buf->textures), DP_GPU_MAX_TEXTURES)) {
    return 0;
  }
  buf->textures[buf->texture_count++] = *tex;
  return 1;
}

dp_gpu_frame dp_gpu_frame_buf_view(const dp_gpu_frame_buf *buf) {
  dp_gpu_frame out;
  memset(&out, 0, sizeof out);
  if (!buf) return out;
  out.width = buf->width;
  out.height = buf->height;
  out.clear_flags = buf->clear_flags;
  out.clear_rgba = buf->clear_rgba;
  out.clear_depth = buf->clear_depth;
  out.textures = buf->textures;
  out.texture_count = buf->texture_count;
  out.vertices = buf->vertices;
  out.vertex_count = buf->vertex_count;
  out.draws = buf->draws;
  out.draw_count = buf->draw_count;
  return out;
}

static void apply_flat_color(dp_gpu_vertex *v, const dp_gpu_vertex *provoke) {
  v->r = provoke->r;
  v->g = provoke->g;
  v->b = provoke->b;
  v->a = provoke->a;
  v->fog = provoke->fog;
}

uint32_t dp_gpu_expand_draw(
  const dp_gpu_draw_call *draw,
  const dp_gpu_vertex *src_verts,
  uint32_t src_vert_count,
  dp_gpu_vertex *out_verts,
  uint32_t out_cap,
  dp_gpu_topology *out_topology
) {
  if (!draw || !src_verts || draw->first_vertex >= src_vert_count) {
    if (out_topology) *out_topology = DP_GPU_TOPOLOGY_TRIANGLES;
    return 0u;
  }
  uint32_t avail = src_vert_count - draw->first_vertex;
  uint32_t count = draw->vertex_count < avail ? draw->vertex_count : avail;
  const dp_gpu_vertex *in = src_verts + draw->first_vertex;
  uint32_t written = 0u;
  int gouraud = draw->state.gouraud;

  if (draw->state.topology == DP_GPU_TOPOLOGY_LINES || draw->state.topology == DP_GPU_TOPOLOGY_LINE_STRIP) {
    if (out_topology) *out_topology = DP_GPU_TOPOLOGY_LINES;
    if (draw->state.topology == DP_GPU_TOPOLOGY_LINES) {
      uint32_t segs = count / 2u;
      for (uint32_t i = 0u; i < segs; i++) {
        dp_gpu_vertex v0 = in[i * 2u];
        dp_gpu_vertex v1 = in[i * 2u + 1u];
        if (!gouraud) apply_flat_color(&v0, &v1);
        if (out_verts && written + 2u <= out_cap) {
          out_verts[written] = v0;
          out_verts[written + 1u] = v1;
        }
        written += 2u;
      }
    } else if (count >= 2u) {
      for (uint32_t i = 0u; i + 1u < count; i++) {
        dp_gpu_vertex v0 = in[i];
        dp_gpu_vertex v1 = in[i + 1u];
        if (!gouraud) apply_flat_color(&v0, &v1);
        if (out_verts && written + 2u <= out_cap) {
          out_verts[written] = v0;
          out_verts[written + 1u] = v1;
        }
        written += 2u;
      }
    }
    return written;
  }

  if (out_topology) *out_topology = DP_GPU_TOPOLOGY_TRIANGLES;

  if (draw->state.topology == DP_GPU_TOPOLOGY_POINTS) {
    for (uint32_t i = 0u; i < count; i++) {
      dp_gpu_vertex p = in[i];
      float x0 = floorf(p.x);
      float y0 = floorf(p.y);
      float x1 = x0 + 1.0f;
      float y1 = y0 + 1.0f;
      dp_gpu_vertex v[4] = {p, p, p, p};
      v[0].x = x0; v[0].y = y0;
      v[1].x = x1; v[1].y = y0;
      v[2].x = x1; v[2].y = y1;
      v[3].x = x0; v[3].y = y1;
      if (out_verts && written + 6u <= out_cap) {
        out_verts[written + 0u] = v[0];
        out_verts[written + 1u] = v[1];
        out_verts[written + 2u] = v[2];
        out_verts[written + 3u] = v[0];
        out_verts[written + 4u] = v[2];
        out_verts[written + 5u] = v[3];
      }
      written += 6u;
    }
    return written;
  }

  if (draw->state.topology == DP_GPU_TOPOLOGY_SPRITES) {
    uint32_t rects = count / 2u;
    for (uint32_t i = 0u; i < rects; i++) {
      const dp_gpu_vertex *a = &in[i * 2u];
      const dp_gpu_vertex *b = &in[i * 2u + 1u];
      float x0 = a->x <= b->x ? a->x : b->x;
      float x1 = a->x <= b->x ? b->x : a->x;
      float y0 = a->y <= b->y ? a->y : b->y;
      float y1 = a->y <= b->y ? b->y : a->y;
      float u_left = a->x <= b->x ? a->u : b->u;
      float u_right = a->x <= b->x ? b->u : a->u;
      float v_top = a->y <= b->y ? a->v : b->v;
      float v_bot = a->y <= b->y ? b->v : a->v;
      dp_gpu_vertex base = *b;
      base.q = 1.0f;
      dp_gpu_vertex tl = base, tr = base, br = base, bl = base;
      tl.x = x0; tl.y = y0; tl.u = u_left;  tl.v = v_top;
      tr.x = x1; tr.y = y0; tr.u = u_right; tr.v = v_top;
      br.x = x1; br.y = y1; br.u = u_right; br.v = v_bot;
      bl.x = x0; bl.y = y1; bl.u = u_left;  bl.v = v_bot;
      if (out_verts && written + 6u <= out_cap) {
        out_verts[written + 0u] = tl;
        out_verts[written + 1u] = tr;
        out_verts[written + 2u] = br;
        out_verts[written + 3u] = tl;
        out_verts[written + 4u] = br;
        out_verts[written + 5u] = bl;
      }
      written += 6u;
    }
    return written;
  }

  if (draw->state.topology == DP_GPU_TOPOLOGY_TRIANGLES) {
    uint32_t tris = count / 3u;
    for (uint32_t i = 0u; i < tris; i++) {
      dp_gpu_vertex v0 = in[i * 3u];
      dp_gpu_vertex v1 = in[i * 3u + 1u];
      dp_gpu_vertex v2 = in[i * 3u + 2u];
      if (!gouraud) {
        apply_flat_color(&v0, &v2);
        apply_flat_color(&v1, &v2);
      }
      if (out_verts && written + 3u <= out_cap) {
        out_verts[written + 0u] = v0;
        out_verts[written + 1u] = v1;
        out_verts[written + 2u] = v2;
      }
      written += 3u;
    }
    return written;
  }

  if (draw->state.topology == DP_GPU_TOPOLOGY_TRIANGLE_STRIP && count >= 3u) {
    for (uint32_t i = 0u; i + 2u < count; i++) {
      dp_gpu_vertex v0 = (i & 1u) ? in[i + 1u] : in[i];
      dp_gpu_vertex v1 = (i & 1u) ? in[i] : in[i + 1u];
      dp_gpu_vertex v2 = in[i + 2u];
      if (!gouraud) {
        apply_flat_color(&v0, &v2);
        apply_flat_color(&v1, &v2);
      }
      if (out_verts && written + 3u <= out_cap) {
        out_verts[written + 0u] = v0;
        out_verts[written + 1u] = v1;
        out_verts[written + 2u] = v2;
      }
      written += 3u;
    }
    return written;
  }

  if (draw->state.topology == DP_GPU_TOPOLOGY_TRIANGLE_FAN && count >= 3u) {
    for (uint32_t i = 1u; i + 1u < count; i++) {
      dp_gpu_vertex v0 = in[0];
      dp_gpu_vertex v1 = in[i];
      dp_gpu_vertex v2 = in[i + 1u];
      if (!gouraud) {
        apply_flat_color(&v0, &v2);
        apply_flat_color(&v1, &v2);
      }
      if (out_verts && written + 3u <= out_cap) {
        out_verts[written + 0u] = v0;
        out_verts[written + 1u] = v1;
        out_verts[written + 2u] = v2;
      }
      written += 3u;
    }
    return written;
  }

  return 0u;
}

/* ---------------- PS2 GS Draw-List Decoder ---------------- */

enum {
  GS_REG_PRIM = 0x00,
  GS_REG_RGBAQ = 0x01,
  GS_REG_ST = 0x02,
  GS_REG_UV = 0x03,
  GS_REG_XYZF2 = 0x04,
  GS_REG_XYZ2 = 0x05,
  GS_REG_TEX0_1 = 0x06,
  GS_REG_TEX0_2 = 0x07,
  GS_REG_CLAMP_1 = 0x08,
  GS_REG_CLAMP_2 = 0x09,
  GS_REG_FOG = 0x0A,
  GS_REG_XYZF3 = 0x0C,
  GS_REG_XYZ3 = 0x0D,
  GS_REG_TEX1_1 = 0x14,
  GS_REG_TEX1_2 = 0x15,
  GS_REG_XYOFFSET_1 = 0x18,
  GS_REG_XYOFFSET_2 = 0x19,
  GS_REG_PRMODECONT = 0x1A,
  GS_REG_PRMODE = 0x1B,
  GS_REG_FOGCOL = 0x3D,
  GS_REG_SCISSOR_1 = 0x40,
  GS_REG_SCISSOR_2 = 0x41,
  GS_REG_ALPHA_1 = 0x42,
  GS_REG_ALPHA_2 = 0x43,
  GS_REG_TEST_1 = 0x47,
  GS_REG_TEST_2 = 0x48,
  GS_REG_ZBUF_1 = 0x4E,
  GS_REG_ZBUF_2 = 0x4F
};

typedef struct gs_corner {
  int32_t x16;
  int32_t y16;
  uint32_t z;
  uint32_t rgba;
  uint8_t fog;
  float s;
  float t;
  float q;
  int32_t u16;
  int32_t v16;
} gs_corner;

typedef struct gs_decode_ctx {
  uint64_t regs[0x63];
  gs_corner ring[3];
  int ring_count;
  uint8_t fog_now;
  int width;
  int height;
  dp_gpu_frame_buf *out;
} gs_decode_ctx;

static uint64_t gs_effective_prim(const gs_decode_ctx *ctx) {
  if (ctx->regs[GS_REG_PRMODECONT] & 1ull) return ctx->regs[GS_REG_PRIM];
  return (ctx->regs[GS_REG_PRIM] & 7ull) | (ctx->regs[GS_REG_PRMODE] & ~7ull);
}

static dp_gpu_depth_func gs_map_depth_func(int zte, int ztst) {
  if (!zte) return DP_GPU_DEPTH_OFF;
  switch (ztst) {
    case 0: return DP_GPU_DEPTH_OFF;
    case 1: return DP_GPU_DEPTH_ALWAYS;
    case 2: return DP_GPU_DEPTH_GEQUAL;
    case 3: return DP_GPU_DEPTH_GREATER;
    default: return DP_GPU_DEPTH_ALWAYS;
  }
}

static dp_gpu_blend_mode gs_map_blend(uint64_t alpha_reg, int abe, uint8_t *out_a, uint8_t *out_b,
                                      uint8_t *out_c, uint8_t *out_d, uint8_t *out_fix) {
  uint8_t a = (uint8_t)field64(alpha_reg, 0, 2);
  uint8_t b = (uint8_t)field64(alpha_reg, 2, 2);
  uint8_t c = (uint8_t)field64(alpha_reg, 4, 2);
  uint8_t d = (uint8_t)field64(alpha_reg, 6, 2);
  uint8_t fix = (uint8_t)field64(alpha_reg, 32, 8);
  *out_a = a > 2u ? 2u : a;
  *out_b = b > 2u ? 2u : b;
  *out_c = c > 2u ? 2u : c;
  *out_d = d > 2u ? 2u : d;
  *out_fix = fix;
  if (!abe) return DP_GPU_BLEND_OPAQUE;
  if (a == 0u && b == 1u && c == 0u && d == 1u) return DP_GPU_BLEND_ALPHA;
  if (a == 0u && b >= 2u && c == 0u && d == 1u) return DP_GPU_BLEND_ADDITIVE;
  if (a >= 2u && b == 0u && c == 0u && d == 1u) return DP_GPU_BLEND_SUBTRACTIVE;
  if (a == 0u && b >= 2u && c == 2u && d >= 2u && fix >= 0x80u) return DP_GPU_BLEND_OPAQUE;
  return DP_GPU_BLEND_GENERAL;
}

static float gs_depth_divisor(int zbuf_psm) {
  switch (zbuf_psm & 0x3F) {
    case 0x31: return 16777215.0f;    /* PSMZ24 */
    case 0x32:
    case 0x3A: return 65535.0f;       /* PSMZ16 / PSMZ16S */
    case 0x30:
    default: return 4294967295.0f;    /* PSMZ32 */
  }
}

static dp_gpu_vertex gs_to_gpu_vertex(const gs_decode_ctx *ctx, const gs_corner *c, int context, int is_uv,
                                      int tex_w, int tex_h, float z_div) {
  uint64_t xyoff = ctx->regs[GS_REG_XYOFFSET_1 + context];
  int32_t offx = (int32_t)field64(xyoff, 0, 16);
  int32_t offy = (int32_t)field64(xyoff, 32, 16);

  dp_gpu_vertex v;
  memset(&v, 0, sizeof v);
  v.x = (float)(c->x16 - offx) / 16.0f;
  v.y = (float)(c->y16 - offy) / 16.0f;
  v.z = clamp01((float)((double)c->z / (double)z_div));

  /* PS2 GS color channels run 0..128 for nominal 1.0 modulation when textured; scale carefully when untextured/textured */
  v.r = (float)(c->rgba & 0xFFu) / 255.0f;
  v.g = (float)((c->rgba >> 8) & 0xFFu) / 255.0f;
  v.b = (float)((c->rgba >> 16) & 0xFFu) / 255.0f;
  float alpha = (float)((c->rgba >> 24) & 0xFFu) / 128.0f;
  v.a = clamp01(alpha);

  if (is_uv) {
    float tw = tex_w > 0 ? (float)tex_w : 1.0f;
    float th = tex_h > 0 ? (float)tex_h : 1.0f;
    v.u = ((float)c->u16 / 16.0f) / tw;
    v.v = ((float)c->v16 / 16.0f) / th;
    v.q = 1.0f;
  } else {
    float q = c->q;
    if (!(q > 1e-6f)) q = 1.0f;
    v.u = c->s / q;
    v.v = c->t / q;
    v.q = q;
  }
  v.fog = (float)c->fog / 255.0f;
  return v;
}

static dp_gpu_state gs_build_state(const gs_decode_ctx *ctx, dp_gpu_topology topo) {
  uint64_t prim = gs_effective_prim(ctx);
  int c = (int)field64(prim, 9, 1);

  dp_gpu_state st;
  memset(&st, 0, sizeof st);
  st.topology = topo;
  st.gouraud = (int)field64(prim, 3, 1);
  st.textured = (int)field64(prim, 4, 1);
  st.fog_enable = (int)field64(prim, 5, 1);

  uint64_t tex0 = ctx->regs[GS_REG_TEX0_1 + c];
  uint64_t tex1 = ctx->regs[GS_REG_TEX1_1 + c];
  uint64_t clamp = ctx->regs[GS_REG_CLAMP_1 + c];
  st.texture_id = field64(tex0, 0, 14);
  st.filter = field64(tex1, 5, 1) ? DP_GPU_FILTER_LINEAR : DP_GPU_FILTER_NEAREST;
  st.wrap_u = field64(clamp, 0, 2) ? DP_GPU_WRAP_CLAMP : DP_GPU_WRAP_REPEAT;
  st.wrap_v = field64(clamp, 2, 2) ? DP_GPU_WRAP_CLAMP : DP_GPU_WRAP_REPEAT;
  st.tex_func = field64(tex0, 35, 2) == 1u ? DP_GPU_TEX_DECAL : DP_GPU_TEX_MODULATE;

  uint64_t scissor = ctx->regs[GS_REG_SCISSOR_1 + c];
  int sx0 = (int)field64(scissor, 0, 11);
  int sx1 = (int)field64(scissor, 16, 11);
  int sy0 = (int)field64(scissor, 32, 11);
  int sy1 = (int)field64(scissor, 48, 11);
  if (sx1 >= sx0 && sy1 >= sy0) {
    st.scissor_enable = 1;
    st.scissor_x = sx0;
    st.scissor_y = sy0;
    st.scissor_w = sx1 - sx0 + 1;
    st.scissor_h = sy1 - sy0 + 1;
  }

  uint64_t test = ctx->regs[GS_REG_TEST_1 + c];
  uint64_t zbuf = ctx->regs[GS_REG_ZBUF_1 + c];
  int ate = (int)field64(test, 0, 1);
  int atst = (int)field64(test, 1, 3);
  int aref = (int)field64(test, 4, 8);
  int zte = (int)field64(test, 16, 1);
  int ztst = (int)field64(test, 17, 2);

  st.alpha_func = ate ? (dp_gpu_alpha_func)(atst & 7) : DP_GPU_ALPHA_ALWAYS;
  st.alpha_ref = clamp01((float)aref / 128.0f);
  st.depth_func = gs_map_depth_func(zte, ztst);
  st.depth_write = field64(zbuf, 32, 1) ? 0 : 1;

  int abe = (int)field64(prim, 6, 1);
  st.blend_mode = gs_map_blend(ctx->regs[GS_REG_ALPHA_1 + c], abe, &st.blend_a, &st.blend_b,
                               &st.blend_c, &st.blend_d, &st.blend_fix);
  st.blend_scale = 128u;
  st.fog_rgba = ((uint32_t)(ctx->regs[GS_REG_FOGCOL] & 0xFFFFFFull)) | 0xFF000000u;
  return st;
}

static int gs_emit_prim(gs_decode_ctx *ctx, const gs_corner *pts, int pt_count, dp_gpu_topology topo) {
  uint64_t prim = gs_effective_prim(ctx);
  int c = (int)field64(prim, 9, 1);
  int is_uv = (int)field64(prim, 8, 1);
  uint64_t tex0 = ctx->regs[GS_REG_TEX0_1 + c];
  int tw = 1 << field64(tex0, 26, 4);
  int th = 1 << field64(tex0, 30, 4);
  int zpsm = (int)field64(ctx->regs[GS_REG_ZBUF_1 + c], 24, 4) | 0x30;
  float z_div = gs_depth_divisor(zpsm);

  dp_gpu_draw_call draw;
  memset(&draw, 0, sizeof draw);
  draw.state = gs_build_state(ctx, topo);
  draw.first_vertex = ctx->out->vertex_count;
  draw.vertex_count = (uint32_t)pt_count;

  for (int i = 0; i < pt_count; i++) {
    dp_gpu_vertex v = gs_to_gpu_vertex(ctx, &pts[i], c, is_uv, tw, th, z_div);
    if (!dp_gpu_frame_buf_add_vertex(ctx->out, &v)) return 0;
  }
  return dp_gpu_frame_buf_add_draw(ctx->out, &draw);
}

static int gs_push_vertex(gs_decode_ctx *ctx, gs_corner corner, int kick) {
  uint64_t prim = gs_effective_prim(ctx);
  int shape = (int)field64(prim, 0, 3);
  int need = shape == 0 ? 1 : (shape == 3 || shape == 4 || shape == 5) ? 3 : 2;
  if (ctx->ring_count < need) {
    ctx->ring[ctx->ring_count++] = corner;
  } else {
    if (shape == 5) {
      ctx->ring[1] = ctx->ring[2];
      ctx->ring[2] = corner;
    } else {
      for (int i = 0; i + 1 < need; i++) ctx->ring[i] = ctx->ring[i + 1];
      ctx->ring[need - 1] = corner;
    }
  }
  if (!kick || ctx->ring_count < need) return 1;

  if (shape == 0) {
    return gs_emit_prim(ctx, ctx->ring, 1, DP_GPU_TOPOLOGY_POINTS);
  }
  if (shape == 1) {
    int ok = gs_emit_prim(ctx, ctx->ring, 2, DP_GPU_TOPOLOGY_LINES);
    ctx->ring_count = 0;
    return ok;
  }
  if (shape == 2) {
    return gs_emit_prim(ctx, ctx->ring, 2, DP_GPU_TOPOLOGY_LINES);
  }
  if (shape == 3) {
    int ok = gs_emit_prim(ctx, ctx->ring, 3, DP_GPU_TOPOLOGY_TRIANGLES);
    ctx->ring_count = 0;
    return ok;
  }
  if (shape == 4 || shape == 5) {
    return gs_emit_prim(ctx, ctx->ring, 3, DP_GPU_TOPOLOGY_TRIANGLES);
  }
  if (shape == 6) {
    int ok = gs_emit_prim(ctx, ctx->ring, 2, DP_GPU_TOPOLOGY_SPRITES);
    ctx->ring_count = 0;
    return ok;
  }
  ctx->ring_count = 0;
  return 1;
}

static void gs_default_registers(gs_decode_ctx *ctx, int width, int height) {
  memset(ctx->regs, 0, sizeof ctx->regs);
  ctx->regs[GS_REG_PRMODECONT] = 1ull;
  uint64_t scissor = ((uint64_t)(width - 1) << 16) | ((uint64_t)(height - 1) << 48);
  ctx->regs[GS_REG_SCISSOR_1] = scissor;
  ctx->regs[GS_REG_SCISSOR_2] = scissor;
  /* Default ZTEST enabled with GEQUAL matching PlayStation 2 */
  uint64_t test_default = (1ull << 16) | (2ull << 17);
  ctx->regs[GS_REG_TEST_1] = test_default;
  ctx->regs[GS_REG_TEST_2] = test_default;
  ctx->regs[GS_REG_ZBUF_1] = (0x31ull << 24); /* PSMZ24 */
  ctx->regs[GS_REG_ZBUF_2] = (0x31ull << 24);
  ctx->fog_now = 255u;
}

int dp_gpu_decode_ps2_gs(
  const uint8_t *bytes,
  uint32_t byte_size,
  int width,
  int height,
  dp_gpu_frame_buf *out_buf,
  char *err,
  size_t err_size
) {
  if (!out_buf || width <= 0 || height <= 0) {
    set_err(err, err_size, "invalid frame dimensions or output buffer");
    return 0;
  }
  if (!bytes && byte_size > 0u) {
    set_err(err, err_size, "null PS2 GS draw-list buffer");
    return 0;
  }
  if (byte_size == 0xFFFFFFFFu) {
    set_err(err, err_size, "PS2 GS draw-list buffer overflowed");
    return 0;
  }

  dp_gpu_frame_buf_reset(out_buf);
  out_buf->width = width;
  out_buf->height = height;
  out_buf->clear_flags = DP_GPU_CLEAR_COLOR | DP_GPU_CLEAR_DEPTH;
  out_buf->clear_rgba = 0xFF000000u;
  out_buf->clear_depth = 0.0f;

  gs_decode_ctx *ctx = (gs_decode_ctx *)calloc(1u, sizeof *ctx);
  if (!ctx) {
    set_err(err, err_size, "out of memory decoding PS2 GS draw list");
    return 0;
  }
  ctx->width = width;
  ctx->height = height;
  ctx->out = out_buf;
  gs_default_registers(ctx, width, height);

  uint32_t pos = 0u;
  while (pos < byte_size) {
    uint8_t tag = bytes[pos++];
    if (tag == 'R') {
      if (pos + 9u > byte_size) {
        free(ctx);
        set_err(err, err_size, "truncated PS2 GS 'R' record");
        return 0;
      }
      uint8_t reg = bytes[pos];
      uint64_t val = read_u64_le(bytes + pos + 1u);
      pos += 9u;
      if (reg >= 0x63u) continue;
      ctx->regs[reg] = val;
      if (reg == GS_REG_PRIM || reg == GS_REG_PRMODE || reg == GS_REG_PRMODECONT) {
        ctx->ring_count = 0;
      } else if (reg == GS_REG_FOG) {
        ctx->fog_now = (uint8_t)field64(val, 56, 8);
      } else if (reg == GS_REG_XYZF2 || reg == GS_REG_XYZ2 ||
                 reg == GS_REG_XYZF3 || reg == GS_REG_XYZ3) {
        uint64_t rgbaq = ctx->regs[GS_REG_RGBAQ];
        uint64_t st = ctx->regs[GS_REG_ST];
        uint64_t uv = ctx->regs[GS_REG_UV];
        int has_fog = (reg == GS_REG_XYZF2 || reg == GS_REG_XYZF3);
        int kick = (reg == GS_REG_XYZF2 || reg == GS_REG_XYZ2);
        if (has_fog) ctx->fog_now = (uint8_t)field64(val, 56, 8);
        gs_corner c;
        memset(&c, 0, sizeof c);
        c.x16 = (int32_t)field64(val, 0, 16);
        c.y16 = (int32_t)field64(val, 16, 16);
        c.z = has_fog ? field64(val, 32, 24) : field64(val, 32, 32);
        c.rgba = (uint32_t)(rgbaq & 0xFFFFFFFFull);
        c.q = bits_to_float((uint32_t)(rgbaq >> 32));
        c.s = bits_to_float((uint32_t)(st & 0xFFFFFFFFull));
        c.t = bits_to_float((uint32_t)(st >> 32));
        c.u16 = sign_ext16(field64(uv, 0, 16));
        c.v16 = sign_ext16(field64(uv, 16, 16));
        c.fog = ctx->fog_now;
        if (!gs_push_vertex(ctx, c, kick)) {
          free(ctx);
          set_err(err, err_size, "PS2 GS draw-list vertex or draw limit exceeded");
          return 0;
        }
      }
    } else if (tag == 'S' || tag == 'I') {
      if (pos + 8u > byte_size) {
        free(ctx);
        set_err(err, err_size, "truncated PS2 GS 'S'/'I' record");
        return 0;
      }
      pos += 8u;
    } else if (tag == 'P') {
      if (pos + 1u > byte_size) {
        free(ctx);
        set_err(err, err_size, "truncated PS2 GS 'P' record");
        return 0;
      }
      pos += 1u;
    } else if (tag == 'F') {
      break;
    } else {
      free(ctx);
      set_err(err, err_size, "unknown PS2 GS draw-list tag");
      return 0;
    }
  }

  free(ctx);
  return 1;
}

/* ---------------- Pure-C11 Reference Software 3D Rasterizer ---------------- */

typedef struct sw_raster_impl {
  float *depth_buf;
  size_t depth_cap;
  dp_gpu_vertex *scratch_verts;
  uint32_t scratch_cap;
} sw_raster_impl;

static const dp_gpu_texture_desc *find_texture(const dp_gpu_frame *frame, uint32_t id) {
  if (!frame || !frame->textures) return NULL;
  for (uint32_t i = 0u; i < frame->texture_count; i++) {
    if (frame->textures[i].id == id && frame->textures[i].width > 0 &&
        frame->textures[i].height > 0 && frame->textures[i].rgba) {
      return &frame->textures[i];
    }
  }
  return NULL;
}

static int wrap_texel(int i, int size, dp_gpu_wrap mode) {
  if (size <= 1) return 0;
  if (mode == DP_GPU_WRAP_CLAMP) {
    if (i < 0) return 0;
    if (i >= size) return size - 1;
    return i;
  }
  int m = i % size;
  return m < 0 ? m + size : m;
}

static void sample_texture(
  const dp_gpu_texture_desc *tex,
  float u,
  float v,
  dp_gpu_filter filter,
  dp_gpu_wrap wrap_u,
  dp_gpu_wrap wrap_v,
  float out_rgba[4]
) {
  if (!tex || !tex->rgba || tex->width <= 0 || tex->height <= 0) {
    out_rgba[0] = out_rgba[1] = out_rgba[2] = out_rgba[3] = 1.0f;
    return;
  }
  if (filter == DP_GPU_FILTER_NEAREST) {
    int ix = wrap_texel((int)floorf(u * (float)tex->width), tex->width, wrap_u);
    int iy = wrap_texel((int)floorf(v * (float)tex->height), tex->height, wrap_v);
    uint32_t c = tex->rgba[(size_t)iy * (size_t)tex->width + (size_t)ix];
    out_rgba[0] = (float)(c & 0xFFu) / 255.0f;
    out_rgba[1] = (float)((c >> 8) & 0xFFu) / 255.0f;
    out_rgba[2] = (float)((c >> 16) & 0xFFu) / 255.0f;
    out_rgba[3] = (float)((c >> 24) & 0xFFu) / 255.0f;
    return;
  }

  float tx = u * (float)tex->width - 0.5f;
  float ty = v * (float)tex->height - 0.5f;
  int x0 = (int)floorf(tx);
  int y0 = (int)floorf(ty);
  float fx = tx - (float)x0;
  float fy = ty - (float)y0;
  int ix0 = wrap_texel(x0, tex->width, wrap_u);
  int ix1 = wrap_texel(x0 + 1, tex->width, wrap_u);
  int iy0 = wrap_texel(y0, tex->height, wrap_v);
  int iy1 = wrap_texel(y0 + 1, tex->height, wrap_v);
  uint32_t p00 = tex->rgba[(size_t)iy0 * (size_t)tex->width + (size_t)ix0];
  uint32_t p10 = tex->rgba[(size_t)iy0 * (size_t)tex->width + (size_t)ix1];
  uint32_t p01 = tex->rgba[(size_t)iy1 * (size_t)tex->width + (size_t)ix0];
  uint32_t p11 = tex->rgba[(size_t)iy1 * (size_t)tex->width + (size_t)ix1];
  float w00 = (1.0f - fx) * (1.0f - fy);
  float w10 = fx * (1.0f - fy);
  float w01 = (1.0f - fx) * fy;
  float w11 = fx * fy;
  for (int ch = 0; ch < 4; ch++) {
    int shift = ch * 8;
    float c00 = (float)((p00 >> shift) & 0xFFu) / 255.0f;
    float c10 = (float)((p10 >> shift) & 0xFFu) / 255.0f;
    float c01 = (float)((p01 >> shift) & 0xFFu) / 255.0f;
    float c11 = (float)((p11 >> shift) & 0xFFu) / 255.0f;
    out_rgba[ch] = c00 * w00 + c10 * w10 + c01 * w01 + c11 * w11;
  }
}

static int depth_passes(dp_gpu_depth_func func, float z, float cur) {
  switch (func) {
    case DP_GPU_DEPTH_OFF:
    case DP_GPU_DEPTH_ALWAYS: return 1;
    case DP_GPU_DEPTH_GEQUAL: return z >= cur;
    case DP_GPU_DEPTH_GREATER: return z > cur;
    case DP_GPU_DEPTH_LEQUAL: return z <= cur;
    case DP_GPU_DEPTH_LESS: return z < cur;
    default: return 1;
  }
}

static int alpha_passes(dp_gpu_alpha_func func, float a, float ref) {
  int qa = (int)(clamp01(a) * 255.0f + 0.5f);
  int qref = (int)(clamp01(ref) * 255.0f + 0.5f);
  switch (func) {
    case DP_GPU_ALPHA_ALWAYS: return 1;
    case DP_GPU_ALPHA_NEVER: return 0;
    case DP_GPU_ALPHA_LESS: return qa < qref;
    case DP_GPU_ALPHA_LEQUAL: return qa <= qref;
    case DP_GPU_ALPHA_EQUAL: return qa == qref;
    case DP_GPU_ALPHA_GEQUAL: return qa >= qref;
    case DP_GPU_ALPHA_GREATER: return qa > qref;
    case DP_GPU_ALPHA_NOTEQUAL: return qa != qref;
    default: return 1;
  }
}

static void shade_and_plot(
  const dp_gpu_state *st,
  const dp_gpu_texture_desc *tex,
  int x,
  int y,
  float z,
  float r,
  float g,
  float b,
  float a,
  float u,
  float v,
  float fog,
  int fb_w,
  uint32_t *color_buf,
  float *depth_buf
) {
  size_t idx = (size_t)y * (size_t)fb_w + (size_t)x;
  float cz = clamp01(z);
  if (!depth_passes(st->depth_func, cz, depth_buf[idx])) return;

  float sr = clamp01(r), sg = clamp01(g), sb = clamp01(b), sa = clamp01(a);
  if (st->textured && tex) {
    float tc[4];
    sample_texture(tex, u, v, st->filter, st->wrap_u, st->wrap_v, tc);
    if (st->tex_func == DP_GPU_TEX_DECAL) {
      sr = tc[0];
      sg = tc[1];
      sb = tc[2];
    } else {
      sr *= tc[0];
      sg *= tc[1];
      sb *= tc[2];
    }
    sa *= tc[3];
  }

  if (!alpha_passes(st->alpha_func, sa, st->alpha_ref)) return;

  if (st->fog_enable) {
    float f = clamp01(fog);
    float fr = (float)(st->fog_rgba & 0xFFu) / 255.0f;
    float fg = (float)((st->fog_rgba >> 8) & 0xFFu) / 255.0f;
    float fb = (float)((st->fog_rgba >> 16) & 0xFFu) / 255.0f;
    sr = fr + (sr - fr) * f;
    sg = fg + (sg - fg) * f;
    sb = fb + (sb - fb) * f;
  }

  float or_ = sr, og = sg, ob = sb, oa = sa;
  if (st->blend_mode != DP_GPU_BLEND_OPAQUE) {
    uint32_t dst = color_buf[idx];
    float dr = (float)(dst & 0xFFu) * (1.0f / 255.0f);
    float dg = (float)((dst >> 8) & 0xFFu) * (1.0f / 255.0f);
    float db = (float)((dst >> 16) & 0xFFu) * (1.0f / 255.0f);
    float da = (float)((dst >> 24) & 0xFFu) * (1.0f / 255.0f);
    if (st->blend_mode == DP_GPU_BLEND_ALPHA) {
      or_ = sr * sa + dr * (1.0f - sa);
      og = sg * sa + dg * (1.0f - sa);
      ob = sb * sa + db * (1.0f - sa);
      oa = sa + da * (1.0f - sa);
    } else if (st->blend_mode == DP_GPU_BLEND_ADDITIVE) {
      or_ = sr * sa + dr;
      og = sg * sa + dg;
      ob = sb * sa + db;
      oa = da;
    } else if (st->blend_mode == DP_GPU_BLEND_SUBTRACTIVE) {
      or_ = dr - sr * sa;
      og = dg - sg * sa;
      ob = db - sb * sa;
      oa = da;
    } else if (st->blend_mode == DP_GPU_BLEND_GENERAL) {
      float scale = st->blend_scale > 0u ? (float)st->blend_scale * (1.0f / 255.0f) : (128.0f / 255.0f);
      float cf = st->blend_c == 0u ? (sa / scale) : st->blend_c == 1u ? (da / scale) : ((float)st->blend_fix * (1.0f / 128.0f));
      float sc[3] = {sr, sg, sb};
      float dc[3] = {dr, dg, db};
      float oc[3] = {0.0f, 0.0f, 0.0f};
      for (int ch = 0; ch < 3; ch++) {
        float va = st->blend_a == 0u ? sc[ch] : st->blend_a == 1u ? dc[ch] : 0.0f;
        float vb = st->blend_b == 0u ? sc[ch] : st->blend_b == 1u ? dc[ch] : 0.0f;
        float vd = st->blend_d == 0u ? sc[ch] : st->blend_d == 1u ? dc[ch] : 0.0f;
        oc[ch] = (va - vb) * cf + vd;
      }
      or_ = oc[0];
      og = oc[1];
      ob = oc[2];
      oa = sa;
    }
  }

  color_buf[idx] = (uint32_t)float_to_u8(or_) |
                   ((uint32_t)float_to_u8(og) << 8) |
                   ((uint32_t)float_to_u8(ob) << 16) |
                   ((uint32_t)float_to_u8(oa) << 24);
  if (st->depth_write && st->depth_func != DP_GPU_DEPTH_OFF) {
    depth_buf[idx] = cz;
  }
}

static void clip_scissor(const dp_gpu_state *st, int w, int h, int *x0, int *y0, int *x1, int *y1) {
  *x0 = 0;
  *y0 = 0;
  *x1 = w - 1;
  *y1 = h - 1;
  if (!st->scissor_enable) return;
  int sx0 = st->scissor_x;
  int sy0 = st->scissor_y;
  int sx1 = sx0 + st->scissor_w - 1;
  int sy1 = sy0 + st->scissor_h - 1;
  if (sx0 > *x0) *x0 = sx0;
  if (sy0 > *y0) *y0 = sy0;
  if (sx1 < *x1) *x1 = sx1;
  if (sy1 < *y1) *y1 = sy1;
}

static void raster_line(
  const dp_gpu_state *st,
  const dp_gpu_texture_desc *tex,
  const dp_gpu_vertex *a,
  const dp_gpu_vertex *b,
  int clip_x0, int clip_y0, int clip_x1, int clip_y1,
  int fb_w,
  uint32_t *color_buf,
  float *depth_buf
) {
  float dx = b->x - a->x;
  float dy = b->y - a->y;
  float adx = fabsf(dx), ady = fabsf(dy);
  int steps = (int)ceilf(adx > ady ? adx : ady);
  if (steps < 1) steps = 1;
  float qa = a->q > 1e-6f ? a->q : 1.0f;
  float qb = b->q > 1e-6f ? b->q : 1.0f;
  for (int i = 0; i <= steps; i++) {
    float t = (float)i / (float)steps;
    float s = 1.0f - t;
    float px = a->x * s + b->x * t;
    float py = a->y * s + b->y * t;
    int ix = (int)floorf(px);
    int iy = (int)floorf(py);
    if (ix < clip_x0 || ix > clip_x1 || iy < clip_y0 || iy > clip_y1) continue;
    float w0 = s * qa, w1 = t * qb;
    float wp = w0 + w1;
    if (!(wp > 1e-8f)) continue;
    float iw = 1.0f / wp;
    shade_and_plot(
      st, tex, ix, iy,
      (a->z * w0 + b->z * w1) * iw,
      (a->r * w0 + b->r * w1) * iw,
      (a->g * w0 + b->g * w1) * iw,
      (a->b * w0 + b->b * w1) * iw,
      (a->a * w0 + b->a * w1) * iw,
      (a->u * w0 + b->u * w1) * iw,
      (a->v * w0 + b->v * w1) * iw,
      (a->fog * w0 + b->fog * w1) * iw,
      fb_w, color_buf, depth_buf
    );
  }
}

static float edge_fn(float ax, float ay, float bx, float by, float cx, float cy) {
  return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
}

static int is_top_left(float ax, float ay, float bx, float by) {
  float dx = bx - ax, dy = by - ay;
  return (dy == 0.0f && dx > 0.0f) || dy < 0.0f;
}

static void raster_triangle(
  const dp_gpu_state *st,
  const dp_gpu_texture_desc *tex,
  const dp_gpu_vertex *v0,
  const dp_gpu_vertex *v1,
  const dp_gpu_vertex *v2,
  int clip_x0, int clip_y0, int clip_x1, int clip_y1,
  int fb_w,
  uint32_t *color_buf,
  float *depth_buf
) {
  float area = edge_fn(v0->x, v0->y, v1->x, v1->y, v2->x, v2->y);
  if (fabsf(area) < 1e-5f) return;
  const dp_gpu_vertex *a = v0, *b = v1, *c = v2;
  if (area < 0.0f) {
    b = v2;
    c = v1;
    area = -area;
  }

  float minx = a->x < b->x ? (a->x < c->x ? a->x : c->x) : (b->x < c->x ? b->x : c->x);
  float maxx = a->x > b->x ? (a->x > c->x ? a->x : c->x) : (b->x > c->x ? b->x : c->x);
  float miny = a->y < b->y ? (a->y < c->y ? a->y : c->y) : (b->y < c->y ? b->y : c->y);
  float maxy = a->y > b->y ? (a->y > c->y ? a->y : c->y) : (b->y > c->y ? b->y : c->y);

  int x0 = (int)floorf(minx);
  int y0 = (int)floorf(miny);
  int x1 = (int)ceilf(maxx);
  int y1 = (int)ceilf(maxy);
  if (x0 < clip_x0) x0 = clip_x0;
  if (y0 < clip_y0) y0 = clip_y0;
  if (x1 > clip_x1) x1 = clip_x1;
  if (y1 > clip_y1) y1 = clip_y1;
  if (x0 > x1 || y0 > y1) return;

  float qa = a->q > 1e-6f ? a->q : 1.0f;
  float qb = b->q > 1e-6f ? b->q : 1.0f;
  float qc = c->q > 1e-6f ? c->q : 1.0f;

  int tl0 = is_top_left(b->x, b->y, c->x, c->y);
  int tl1 = is_top_left(c->x, c->y, a->x, a->y);
  int tl2 = is_top_left(a->x, a->y, b->x, b->y);

  float inv_area = 1.0f / area;
  float qa_inv = qa * inv_area;
  float qb_inv = qb * inv_area;
  float qc_inv = qc * inv_area;

  /* Incremental edge stepping eliminates 3x edge_fn() evaluations per pixel. */
  float dx0 = b->y - c->y, dy0 = c->x - b->x;
  float dx1 = c->y - a->y, dy1 = a->x - c->x;
  float dx2 = a->y - b->y, dy2 = b->x - a->x;
  float px0 = (float)x0 + 0.5f;
  float py0 = (float)y0 + 0.5f;
  float row_e0 = edge_fn(b->x, b->y, c->x, c->y, px0, py0);
  float row_e1 = edge_fn(c->x, c->y, a->x, a->y, px0, py0);
  float row_e2 = edge_fn(a->x, a->y, b->x, b->y, px0, py0);

  for (int y = y0; y <= y1; y++) {
    float e0 = row_e0;
    float e1 = row_e1;
    float e2 = row_e2;
    for (int x = x0; x <= x1; x++) {
      if (!((tl0 ? (e0 < 0.0f) : (e0 <= 0.0f)) ||
            (tl1 ? (e1 < 0.0f) : (e1 <= 0.0f)) ||
            (tl2 ? (e2 < 0.0f) : (e2 <= 0.0f)))) {
        float b0 = e0 * qa_inv;
        float b1 = e1 * qb_inv;
        float b2 = e2 * qc_inv;
        float wp = b0 + b1 + b2;
        if (wp > 1e-8f) {
          float iw = 1.0f / wp;
          shade_and_plot(
            st, tex, x, y,
            (a->z * b0 + b->z * b1 + c->z * b2) * iw,
            (a->r * b0 + b->r * b1 + c->r * b2) * iw,
            (a->g * b0 + b->g * b1 + c->g * b2) * iw,
            (a->b * b0 + b->b * b1 + c->b * b2) * iw,
            (a->a * b0 + b->a * b1 + c->a * b2) * iw,
            (a->u * b0 + b->u * b1 + c->u * b2) * iw,
            (a->v * b0 + b->v * b1 + c->v * b2) * iw,
            (a->fog * b0 + b->fog * b1 + c->fog * b2) * iw,
            fb_w, color_buf, depth_buf
          );
        }
      }
      e0 += dx0;
      e1 += dx1;
      e2 += dx2;
    }
    row_e0 += dy0;
    row_e1 += dy1;
    row_e2 += dy2;
  }
}

static uint32_t sw_expand_count(const dp_gpu_draw_call *draw, uint32_t src_vert_count) {
  if (!draw || draw->first_vertex >= src_vert_count) return 0u;
  uint32_t avail = src_vert_count - draw->first_vertex;
  uint32_t count = draw->vertex_count < avail ? draw->vertex_count : avail;
  switch (draw->state.topology) {
    case DP_GPU_TOPOLOGY_LINES: return (count / 2u) * 2u;
    case DP_GPU_TOPOLOGY_LINE_STRIP: return count >= 2u ? (count - 1u) * 2u : 0u;
    case DP_GPU_TOPOLOGY_POINTS: return count * 6u;
    case DP_GPU_TOPOLOGY_SPRITES: return (count / 2u) * 6u;
    case DP_GPU_TOPOLOGY_TRIANGLES: return (count / 3u) * 3u;
    case DP_GPU_TOPOLOGY_TRIANGLE_STRIP:
    case DP_GPU_TOPOLOGY_TRIANGLE_FAN: return count >= 3u ? (count - 2u) * 3u : 0u;
    default: return 0u;
  }
}

static int sw_render(
  dp_gpu_backend *self,
  const dp_gpu_frame *frame,
  uint32_t *out_rgba,
  int out_width,
  int out_height,
  char *err,
  size_t err_size
) {
  if (!self || !self->impl || !frame || !out_rgba || out_width <= 0 || out_height <= 0) {
    set_err(err, err_size, "invalid arguments to software 3D rasterizer");
    return 0;
  }
  sw_raster_impl *sw = (sw_raster_impl *)self->impl;
  int w = frame->width > 0 ? frame->width : out_width;
  int h = frame->height > 0 ? frame->height : out_height;
  if (w != out_width || h != out_height) {
    set_err(err, err_size, "software 3D rasterizer frame size mismatch");
    return 0;
  }

  size_t total = (size_t)w * (size_t)h;
  if (total > sw->depth_cap) {
    float *nb = (float *)realloc(sw->depth_buf, total * sizeof(float));
    if (!nb) {
      set_err(err, err_size, "out of memory allocating software Z-buffer");
      return 0;
    }
    sw->depth_buf = nb;
    sw->depth_cap = total;
  }

  if (frame->clear_flags & DP_GPU_CLEAR_COLOR) {
    uint32_t c = frame->clear_rgba;
    for (size_t i = 0u; i < total; i++) out_rgba[i] = c;
  }
  if (frame->clear_flags & DP_GPU_CLEAR_DEPTH) {
    float cd = clamp01(frame->clear_depth);
    for (size_t i = 0u; i < total; i++) sw->depth_buf[i] = cd;
  }

  for (uint32_t di = 0u; di < frame->draw_count; di++) {
    const dp_gpu_draw_call *draw = &frame->draws[di];
    dp_gpu_topology topo = DP_GPU_TOPOLOGY_TRIANGLES;
    uint32_t needed = sw_expand_count(draw, frame->vertex_count);
    if (needed == 0u) continue;
    if (needed > sw->scratch_cap) {
      uint32_t cap = sw->scratch_cap ? sw->scratch_cap : 256u;
      while (cap < needed) {
        if (cap > DP_GPU_MAX_VERTICES / 2u) { cap = needed; break; }
        cap *= 2u;
      }
      dp_gpu_vertex *nv = (dp_gpu_vertex *)realloc(sw->scratch_verts, (size_t)cap * sizeof(dp_gpu_vertex));
      if (!nv) {
        set_err(err, err_size, "out of memory expanding 3D primitives");
        return 0;
      }
      sw->scratch_verts = nv;
      sw->scratch_cap = cap;
    }
    uint32_t vcount = dp_gpu_expand_draw(draw, frame->vertices, frame->vertex_count,
                                         sw->scratch_verts, sw->scratch_cap, &topo);
    const dp_gpu_texture_desc *tex = draw->state.textured ? find_texture(frame, draw->state.texture_id) : NULL;
    int cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;
    clip_scissor(&draw->state, w, h, &cx0, &cy0, &cx1, &cy1);
    if (cx0 > cx1 || cy0 > cy1) continue;

    if (topo == DP_GPU_TOPOLOGY_LINES) {
      for (uint32_t i = 0u; i + 1u < vcount; i += 2u) {
        raster_line(&draw->state, tex, &sw->scratch_verts[i], &sw->scratch_verts[i + 1u],
                    cx0, cy0, cx1, cy1, w, out_rgba, sw->depth_buf);
      }
    } else {
      for (uint32_t i = 0u; i + 2u < vcount; i += 3u) {
        raster_triangle(&draw->state, tex, &sw->scratch_verts[i], &sw->scratch_verts[i + 1u],
                        &sw->scratch_verts[i + 2u], cx0, cy0, cx1, cy1, w, out_rgba, sw->depth_buf);
      }
    }
  }
  return 1;
}

static void sw_destroy(dp_gpu_backend *self) {
  if (!self) return;
  sw_raster_impl *sw = (sw_raster_impl *)self->impl;
  if (sw) {
    free(sw->depth_buf);
    free(sw->scratch_verts);
    free(sw);
  }
  free(self);
}

dp_gpu_backend *dp_gpu_software_create(char *err, size_t err_size) {
  dp_gpu_backend *b = (dp_gpu_backend *)calloc(1u, sizeof *b);
  sw_raster_impl *sw = (sw_raster_impl *)calloc(1u, sizeof *sw);
  if (!b || !sw) {
    free(b);
    free(sw);
    set_err(err, err_size, "out of memory creating software 3D rasterizer");
    return NULL;
  }
  b->name = "software";
  b->kind = DP_GPU_MODE_SOFTWARE;
  b->impl = sw;
  b->render = sw_render;
  b->destroy = sw_destroy;
  return b;
}

void dp_gpu_backend_destroy(dp_gpu_backend *backend) {
  if (!backend) return;
  if (backend->destroy) backend->destroy(backend);
}
