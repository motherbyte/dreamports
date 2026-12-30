/*
 * Draws a menu's list (canvas.h) with SDL3's renderer, on the graphics card.
 *
 * Rectangles and letters go together, as many as follow one another: every letter is kept in one texture, which has a
 * white corner for the rectangles. Pictures have a texture each, in pieces narrow enough for any card, filled again only
 * when they change. What a part covers is kept in a texture as large as the menu, to be brought back over it.
 *
 * SPDX-License-Identifier: MIT
 */

#include "sdl3_canvas.h"

#include <stdlib.h>
#include <string.h>

/* every letter of every size is some 183,000 pixels, a fifth of this */
#define ATLAS 1024
/* the white corner */
#define WHITE 4
/* letters known, a power of two, never more than half full */
#define LETTERS 8192
#define PIECE_W 2048
#define PIECES 16

typedef struct {
  const uint8_t *alpha;
  int x, y;
} letter;

struct dp_sdl_canvas {
  SDL_Renderer *renderer;
  int software; /* SDL's own renderer, in tests: it has no use for the white corner */
  SDL_Texture *target;
  SDL_Texture *kept[DP_CANVAS_SLOTS];
  int w, h;

  SDL_Texture *atlas;
  letter letters[LETTERS];
  int letter_count;
  int shelf_x, shelf_y, shelf_h;

  SDL_Vertex *verts;
  int *idx;
  int quads, quad_cap;
  SDL_Texture *quads_tex;

  uint32_t *scratch;
  size_t scratch_cap;
};

typedef struct {
  int count;
  SDL_Texture *piece[PIECES];
} pieces;

static void pieces_free(void *tex) {
  pieces *p = (pieces *)tex;
  for (int i = 0; i < p->count; i++) {
    if (p->piece[i]) SDL_DestroyTexture(p->piece[i]);
  }
  free(p);
}

static uint32_t *scratch(dp_sdl_canvas *c, size_t n) {
  if (n > c->scratch_cap) {
    uint32_t *grown = (uint32_t *)realloc(c->scratch, n * sizeof(uint32_t));
    if (!grown) return NULL;
    c->scratch = grown;
    c->scratch_cap = n;
  }
  return c->scratch;
}

static SDL_Texture *texture(dp_sdl_canvas *c, SDL_TextureAccess access, int w, int h, SDL_BlendMode blend) {
  SDL_Texture *t = SDL_CreateTexture(c->renderer, SDL_PIXELFORMAT_RGBA32, access, w, h);
  if (t && (!SDL_SetTextureBlendMode(t, blend) || !SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST))) {
    SDL_DestroyTexture(t);
    t = NULL;
  }
  return t;
}

static void atlas_free(dp_sdl_canvas *c) {
  if (c->atlas) SDL_DestroyTexture(c->atlas);
  c->atlas = NULL;
  memset(c->letters, 0, sizeof c->letters);
  c->letter_count = 0;
}

static int atlas_ready(dp_sdl_canvas *c) {
  if (c->atlas) return 1;
  c->atlas = texture(c, SDL_TEXTUREACCESS_STATIC, ATLAS, ATLAS, SDL_BLENDMODE_BLEND);
  if (!c->atlas) return 0;
  uint32_t white[WHITE * WHITE];
  memset(white, 0xFF, sizeof white);
  SDL_Rect corner = { 0, 0, WHITE, WHITE };
  if (!SDL_UpdateTexture(c->atlas, &corner, white, WHITE * (int)sizeof(uint32_t))) {
    atlas_free(c);
    return 0;
  }
  c->shelf_x = WHITE;
  c->shelf_y = 0;
  c->shelf_h = WHITE;
  return 1;
}

/* where a letter is in the texture, putting it there the first time */
static const letter *letter_at(dp_sdl_canvas *c, const dp_canvas_op *op) {
  size_t at = (((uintptr_t)op->alpha) * 2654435761u >> 7) & (LETTERS - 1);
  while (c->letters[at].alpha) {
    if (c->letters[at].alpha == op->alpha) return &c->letters[at];
    at = (at + 1u) & (LETTERS - 1);
  }
  if (c->letter_count >= LETTERS / 2 || op->gw > ATLAS) return NULL;
  if (c->shelf_x + op->gw > ATLAS) {
    c->shelf_x = 0;
    c->shelf_y += c->shelf_h;
    c->shelf_h = 0;
  }
  if (c->shelf_y + op->gh > ATLAS) return NULL;
  size_t n = (size_t)op->gw * (size_t)op->gh;
  uint32_t *px = scratch(c, n);
  if (!px) return NULL;
  for (size_t i = 0; i < n; i++) px[i] = 0x00FFFFFFu | ((uint32_t)op->alpha[i] << 24);
  SDL_Rect to = { c->shelf_x, c->shelf_y, op->gw, op->gh };
  if (!SDL_UpdateTexture(c->atlas, &to, px, op->gw * (int)sizeof(uint32_t))) return NULL;
  letter *l = &c->letters[at];
  l->alpha = op->alpha;
  l->x = c->shelf_x;
  l->y = c->shelf_y;
  c->letter_count++;
  c->shelf_x += op->gw;
  if (op->gh > c->shelf_h) c->shelf_h = op->gh;
  return l;
}

static int quads_flush(dp_sdl_canvas *c) {
  if (!c->quads) return 1;
  int n = c->quads;
  c->quads = 0;
  return SDL_RenderGeometry(c->renderer, c->quads_tex, c->verts, n * 4, c->idx, n * 6) ? 1 : 0;
}

static int quad(dp_sdl_canvas *c, SDL_Texture *tex, const dp_canvas_op *op, float u0, float v0, float u1, float v1) {
  if (c->quads && tex != c->quads_tex && !quads_flush(c)) return 0;
  c->quads_tex = tex;
  if (c->quads == c->quad_cap) {
    int cap = c->quad_cap ? c->quad_cap * 2 : 1024;
    SDL_Vertex *verts = (SDL_Vertex *)realloc(c->verts, (size_t)cap * 4u * sizeof *verts);
    if (!verts) return 0;
    c->verts = verts;
    int *idx = (int *)realloc(c->idx, (size_t)cap * 6u * sizeof *idx);
    if (!idx) return 0;
    c->idx = idx;
    for (int q = c->quad_cap; q < cap; q++) {
      static const int CORNER[6] = { 0, 1, 2, 0, 2, 3 };
      for (int k = 0; k < 6; k++) idx[q * 6 + k] = q * 4 + CORNER[k];
    }
    c->quad_cap = cap;
  }
  SDL_FColor colour = { (float)(op->rgba & 0xFFu) / 255.0f, (float)((op->rgba >> 8) & 0xFFu) / 255.0f,
                        (float)((op->rgba >> 16) & 0xFFu) / 255.0f, (float)(op->rgba >> 24) / 255.0f };
  float x0 = (float)op->x, y0 = (float)op->y, x1 = (float)(op->x + op->w), y1 = (float)(op->y + op->h);
  SDL_Vertex *v = c->verts + (size_t)c->quads++ * 4u;
  v[0].position = (SDL_FPoint){ x0, y0 };
  v[1].position = (SDL_FPoint){ x1, y0 };
  v[2].position = (SDL_FPoint){ x1, y1 };
  v[3].position = (SDL_FPoint){ x0, y1 };
  v[0].tex_coord = (SDL_FPoint){ u0 / ATLAS, v0 / ATLAS };
  v[1].tex_coord = (SDL_FPoint){ u1 / ATLAS, v0 / ATLAS };
  v[2].tex_coord = (SDL_FPoint){ u1 / ATLAS, v1 / ATLAS };
  v[3].tex_coord = (SDL_FPoint){ u0 / ATLAS, v1 / ATLAS };
  for (int k = 0; k < 4; k++) v[k].color = colour;
  return 1;
}

/* a picture's textures, filled when it's new or has changed */
static pieces *pieces_of(dp_sdl_canvas *c, dp_canvas_held *held) {
  const dp_canvas_pic *pic = &held->pic;
  pieces *p = (pieces *)held->tex;
  if (p && !held->dirty) return p;
  if (!p) {
    int count = (pic->w + PIECE_W - 1) / PIECE_W;
    if (count > PIECES) return NULL;
    p = (pieces *)calloc(1u, sizeof *p);
    if (!p) return NULL;
    p->count = count;
    held->tex = p;
    held->tex_free = pieces_free;
  }
  held->dirty = 1;
  for (int i = 0; i < p->count; i++) {
    int from = i * PIECE_W, w = pic->w - from > PIECE_W ? PIECE_W : pic->w - from;
    if (!p->piece[i]) {
      p->piece[i] = texture(c, SDL_TEXTUREACCESS_STATIC, w, pic->h,
                            (pic->flags & DP_CANVAS_PREMUL) ? SDL_BLENDMODE_BLEND_PREMULTIPLIED : SDL_BLENDMODE_BLEND);
      if (!p->piece[i]) return NULL;
      if (pic->flags & DP_CANVAS_SMOOTH) (void)SDL_SetTextureScaleMode(p->piece[i], SDL_SCALEMODE_LINEAR);
    }
    if (pic->mask) {
      uint32_t *px = scratch(c, (size_t)w * (size_t)pic->h);
      if (!px) return NULL;
      for (int y = 0; y < pic->h; y++) {
        const uint8_t *s = pic->mask + (size_t)y * (size_t)pic->stride + from;
        uint32_t *d = px + (size_t)y * (size_t)w;
        for (int x = 0; x < w; x++) d[x] = 0x00FFFFFFu | ((uint32_t)s[x] << 24);
      }
      if (!SDL_UpdateTexture(p->piece[i], NULL, px, w * (int)sizeof(uint32_t))) return NULL;
    } else if (!SDL_UpdateTexture(p->piece[i], NULL, pic->pixels + from, pic->stride * (int)sizeof(uint32_t))) {
      return NULL;
    }
  }
  held->dirty = 0;
  return p;
}

static int draw_pic(dp_sdl_canvas *c, const dp_canvas_op *op) {
  pieces *p = pieces_of(c, op->held);
  if (!p) return 0;
  const dp_canvas_pic *pic = &op->held->pic;
  uint8_t a = (uint8_t)(op->rgba >> 24), r = 255u, g = 255u, b = 255u;
  if (pic->mask) {
    r = (uint8_t)op->rgba;
    g = (uint8_t)(op->rgba >> 8);
    b = (uint8_t)(op->rgba >> 16);
  } else if (pic->flags & DP_CANVAS_PREMUL) {
    r = g = b = a;
  }
  if (op->gw) {
    float kx = (float)pic->w / (float)op->gw, ky = (float)pic->h / (float)op->gh;
    SDL_FRect src = { (float)op->u * kx, (float)op->v * ky, (float)op->w * kx, (float)op->h * ky };
    SDL_FRect dst = { (float)op->x, (float)op->y, (float)op->w, (float)op->h };
    return p->count == 1 && SDL_SetTextureColorMod(p->piece[0], r, g, b) && SDL_SetTextureAlphaMod(p->piece[0], a) &&
           SDL_RenderTexture(c->renderer, p->piece[0], &src, &dst);
  }
  for (int i = op->u / PIECE_W; i < p->count && i * PIECE_W < op->u + op->w; i++) {
    int from = i * PIECE_W;
    int u0 = op->u > from ? op->u : from;
    int u1 = op->u + op->w < from + PIECE_W ? op->u + op->w : from + PIECE_W;
    SDL_FRect src = { (float)(u0 - from), (float)op->v, (float)(u1 - u0), (float)op->h };
    SDL_FRect dst = { (float)(op->x + u0 - op->u), (float)op->y, (float)(u1 - u0), (float)op->h };
    if (!SDL_SetTextureColorMod(p->piece[i], r, g, b) || !SDL_SetTextureAlphaMod(p->piece[i], a) ||
        !SDL_RenderTexture(c->renderer, p->piece[i], &src, &dst)) {
      return 0;
    }
  }
  return 1;
}

static int draw_keep(dp_sdl_canvas *c, const dp_canvas_op *op) {
  SDL_Texture **slot = &c->kept[op->slot];
  if (!*slot && !(*slot = texture(c, SDL_TEXTUREACCESS_TARGET, c->w, c->h, SDL_BLENDMODE_BLEND))) return 0;
  SDL_FRect at = { (float)op->x, (float)op->y, (float)op->w, (float)op->h };
  return SDL_SetRenderTarget(c->renderer, *slot) && SDL_RenderTexture(c->renderer, c->target, &at, &at) &&
         SDL_SetRenderTarget(c->renderer, c->target);
}

static int draw_mix(dp_sdl_canvas *c, const dp_canvas_op *op) {
  SDL_Texture *slot = c->kept[op->slot];
  SDL_FRect at = { (float)op->x, (float)op->y, (float)op->w, (float)op->h };
  return slot && SDL_SetTextureAlphaMod(slot, (uint8_t)(op->rgba >> 24)) && SDL_RenderTexture(c->renderer, slot, &at, &at);
}

static void targets_free(dp_sdl_canvas *c) {
  if (c->target) SDL_DestroyTexture(c->target);
  c->target = NULL;
  for (int i = 0; i < DP_CANVAS_SLOTS; i++) {
    if (c->kept[i]) SDL_DestroyTexture(c->kept[i]);
    c->kept[i] = NULL;
  }
}

SDL_Texture *dp_sdl_canvas_draw(dp_sdl_canvas **canvas, SDL_Renderer *renderer) {
  int count = 0, w = 0, h = 0;
  const dp_canvas_op *ops = dp_canvas_ops(&count, &w, &h);
  if (!ops || !renderer) return NULL;
  if (!*canvas) {
    *canvas = (dp_sdl_canvas *)calloc(1u, sizeof **canvas);
    if (!*canvas) return NULL;
    const char *name = SDL_GetRendererName(renderer);
    (*canvas)->renderer = renderer;
    (*canvas)->software = name && strcmp(name, SDL_SOFTWARE_RENDERER) == 0;
  }
  dp_sdl_canvas *c = *canvas;
  if (c->w != w || c->h != h) targets_free(c);
  c->w = w;
  c->h = h;
  /* the menu has no see-through part: it replaces what it's drawn over */
  if (!c->target && !(c->target = texture(c, SDL_TEXTUREACCESS_TARGET, w, h, SDL_BLENDMODE_NONE))) return NULL;
  if (!atlas_ready(c) || !SDL_SetRenderTarget(renderer, c->target)) return NULL;
  (void)SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
  (void)SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
  int ok = SDL_RenderClear(renderer) ? 1 : 0;
  (void)SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
  c->quads = 0;
  for (int i = 0; ok && i < count; i++) {
    const dp_canvas_op *op = &ops[i];
    if (op->kind == DP_CANVAS_RECT) {
      ok = quad(c, c->software ? NULL : c->atlas, op, WHITE / 2.0f, WHITE / 2.0f, WHITE / 2.0f, WHITE / 2.0f);
    } else if (op->kind == DP_CANVAS_GLYPH) {
      const letter *l = letter_at(c, op);
      float u = l ? (float)(l->x + op->u) : 0.0f, v = l ? (float)(l->y + op->v) : 0.0f;
      ok = l && quad(c, c->atlas, op, u, v, u + (float)op->w, v + (float)op->h);
    } else {
      ok = quads_flush(c);
      if (ok) ok = op->kind == DP_CANVAS_PIC ? draw_pic(c, op) : op->kind == DP_CANVAS_KEEP ? draw_keep(c, op) : draw_mix(c, op);
    }
  }
  if (ok) ok = quads_flush(c);
  if (!SDL_SetRenderTarget(renderer, NULL)) ok = 0;
  (void)SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
  return ok ? c->target : NULL;
}

void dp_sdl_canvas_lost(dp_sdl_canvas *canvas) {
  dp_canvas_lose_textures(1);
  if (!canvas) return;
  targets_free(canvas);
  atlas_free(canvas);
}

void dp_sdl_canvas_free(dp_sdl_canvas **canvas) {
  if (!canvas || !*canvas) return;
  dp_sdl_canvas_lost(*canvas);
  free((*canvas)->verts);
  free((*canvas)->idx);
  free((*canvas)->scratch);
  free(*canvas);
  *canvas = NULL;
}
