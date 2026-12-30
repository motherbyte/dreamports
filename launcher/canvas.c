/*
 * A menu's picture as a list of what is on it, for the graphics card to draw (canvas.h). Pure C11, zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#include "canvas.h"

#include <stdlib.h>
#include <string.h>

#define CLIPS 8
/* a picture not drawn for this many lists is let go */
#define HELD_FOR 240u

typedef struct { int x0, y0, x1, y1; } box;

static int s_allowed;
static int s_hold;
static uint32_t *s_fb;
static int s_w, s_h;
static uint64_t s_list = 1u;

static dp_canvas_op *s_ops;
static int s_count, s_cap;
static dp_canvas_held **s_held;
static int s_held_count, s_held_cap;

static box s_clips[CLIPS];
static int s_clip_count;
static int s_kept;
static int s_group_from = -1; /* where the group's lines start, or -1 with none open */
static int s_group_to;        /* and where they end, once it has been put */
static int s_failed;          /* no memory for a line: the list can't be drawn whole */

void dp_canvas_allow(int allowed) {
  s_allowed = allowed ? 1 : 0;
  if (!s_allowed) s_fb = NULL;
}

int dp_canvas_allowed(void) { return s_allowed; }

static void held_free(dp_canvas_held *p) {
  if (p->tex && p->tex_free) p->tex_free(p->tex);
  free(p->own_pixels);
  free(p->own_mask);
  free(p);
}

void dp_canvas_hold(int held) { s_hold = held ? 1 : 0; }

int dp_canvas_begin(uint32_t *fb, int w, int h) {
  if (s_hold) return 0;
  s_fb = NULL;
  s_count = 0;
  if (!s_allowed || !fb || w <= 0 || h <= 0) return 0;
  s_list++;
  for (int i = 0; i < s_held_count;) {
    if (s_list - s_held[i]->used > HELD_FOR) {
      held_free(s_held[i]);
      s_held[i] = s_held[--s_held_count];
    } else {
      i++;
    }
  }
  s_fb = fb;
  s_w = w;
  s_h = h;
  s_clip_count = 0;
  s_kept = 0;
  s_group_from = -1;
  s_failed = 0;
  return 1;
}

int dp_canvas_on(const uint32_t *fb) {
  if (!s_fb || !fb) return 0;
  uintptr_t at = (uintptr_t)fb, from = (uintptr_t)s_fb;
  return at >= from && at < from + (size_t)s_w * (size_t)s_h * sizeof(uint32_t);
}

void dp_canvas_close(const uint32_t *fb) {
  if (dp_canvas_on(fb)) s_fb = NULL;
}

/* how many rows down the picture `fb` starts */
static int row_of(const uint32_t *fb) { return (int)((size_t)(fb - s_fb) / (size_t)s_w); }

static int box_cut(box *b, const box *by) {
  if (b->x0 < by->x0) b->x0 = by->x0;
  if (b->y0 < by->y0) b->y0 = by->y0;
  if (b->x1 > by->x1) b->x1 = by->x1;
  if (b->y1 > by->y1) b->y1 = by->y1;
  return b->x0 < b->x1 && b->y0 < b->y1;
}

/* what of `x`, `y`, `w`, `h` can be drawn to `fb`, in the whole picture's places */
static int visible(const uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, box *out) {
  int down = row_of(fb);
  box room = { 0, down, fb_w < s_w ? fb_w : s_w, down + fb_h < s_h ? down + fb_h : s_h };
  out->x0 = x;
  out->y0 = y + down;
  out->x1 = x + w;
  out->y1 = y + down + h;
  if (!box_cut(out, &room)) return 0;
  return !s_clip_count || box_cut(out, &s_clips[s_clip_count - 1]);
}

static dp_canvas_op *add(dp_canvas_kind kind, const box *b, uint32_t rgba) {
  if (s_count == s_cap) {
    int cap = s_cap ? s_cap * 2 : 1024;
    dp_canvas_op *grown = (dp_canvas_op *)realloc(s_ops, (size_t)cap * sizeof *grown);
    if (!grown) {
      s_failed = 1;
      return NULL;
    }
    s_ops = grown;
    s_cap = cap;
  }
  dp_canvas_op *op = &s_ops[s_count++];
  memset(op, 0, sizeof *op);
  op->kind = (uint8_t)kind;
  op->x = b->x0;
  op->y = b->y0;
  op->w = b->x1 - b->x0;
  op->h = b->y1 - b->y0;
  op->rgba = rgba;
  return op;
}

int dp_canvas_rect(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, uint32_t rgba) {
  if (!dp_canvas_on(fb)) return 0;
  box b;
  if ((rgba >> 24) != 0u && w > 0 && h > 0 && visible(fb, fb_w, fb_h, x, y, w, h, &b)) (void)add(DP_CANVAS_RECT, &b, rgba);
  return 1;
}

int dp_canvas_glyph(uint32_t *fb, int fb_w, int fb_h, int x, int y, int clip_x1, const uint8_t *alpha, int w, int h,
                    uint32_t rgba) {
  if (!dp_canvas_on(fb)) return 0;
  box b;
  int cut = x + w > clip_x1 ? clip_x1 - x : w;
  if ((rgba >> 24) == 0u || !alpha || cut <= 0 || h <= 0 || !visible(fb, fb_w, fb_h, x, y, cut, h, &b)) return 1;
  dp_canvas_op *op = add(DP_CANVAS_GLYPH, &b, rgba);
  if (op) {
    op->u = b.x0 - x;
    op->v = b.y0 - (y + row_of(fb));
    op->gw = w;
    op->gh = h;
    op->alpha = alpha;
  }
  return 1;
}

uint64_t dp_canvas_key(void) {
  static uint64_t s_next;
  return ++s_next;
}

static int held_fill(dp_canvas_held *p, const dp_canvas_pic *pic) {
  size_t n = (size_t)pic->w * (size_t)pic->h;
  int resized = !p->pic.key || p->pic.w != pic->w || p->pic.h != pic->h || !p->pic.mask != !pic->mask;
  if (resized || (pic->flags & DP_CANVAS_KEPT)) {
    free(p->own_pixels);
    free(p->own_mask);
    p->own_pixels = NULL;
    p->own_mask = NULL;
  }
  if (resized && p->tex) {
    if (p->tex_free) p->tex_free(p->tex);
    p->tex = NULL;
  }
  dp_canvas_pic now = *pic;
  if (!(pic->flags & DP_CANVAS_KEPT)) {
    if (pic->mask) {
      if (!p->own_mask && !(p->own_mask = (uint8_t *)malloc(n))) return 0;
      for (int y = 0; y < pic->h; y++) memcpy(p->own_mask + (size_t)y * (size_t)pic->w, pic->mask + (size_t)y * (size_t)pic->stride, (size_t)pic->w);
      now.mask = p->own_mask;
    } else {
      if (!p->own_pixels && !(p->own_pixels = (uint32_t *)malloc(n * sizeof(uint32_t)))) return 0;
      for (int y = 0; y < pic->h; y++) memcpy(p->own_pixels + (size_t)y * (size_t)pic->w, pic->pixels + (size_t)y * (size_t)pic->stride, (size_t)pic->w * sizeof(uint32_t));
      now.pixels = p->own_pixels;
    }
    now.stride = pic->w;
  }
  p->pic = now;
  p->dirty = 1;
  return 1;
}

static dp_canvas_held *hold(const dp_canvas_pic *pic) {
  dp_canvas_held *old = NULL;
  for (int i = 0; i < s_held_count; i++) {
    dp_canvas_held *p = s_held[i];
    if (p->pic.key != pic->key) continue;
    if (p->pic.gen == pic->gen && p->pic.w == pic->w && p->pic.h == pic->h) {
      p->used = s_list;
      return p;
    }
    /* the list may already have the picture as it was: that one stays, and this is another */
    if (p->used != s_list) old = p;
  }
  if (!old) {
    if (s_held_count == s_held_cap) {
      int cap = s_held_cap ? s_held_cap * 2 : 64;
      dp_canvas_held **grown = (dp_canvas_held **)realloc(s_held, (size_t)cap * sizeof *grown);
      if (!grown) return NULL;
      s_held = grown;
      s_held_cap = cap;
    }
    old = (dp_canvas_held *)calloc(1u, sizeof *old);
    if (!old) return NULL;
    s_held[s_held_count++] = old;
  }
  if (!held_fill(old, pic)) {
    for (int i = 0; i < s_held_count; i++) {
      if (s_held[i] == old) s_held[i] = s_held[--s_held_count];
    }
    held_free(old);
    return NULL;
  }
  old->used = s_list;
  return old;
}

int dp_canvas_pic_fit(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, const dp_canvas_pic *pic,
                      uint32_t rgb, int opacity) {
  if (!dp_canvas_on(fb)) return 0;
  box b;
  if (opacity <= 0 || w <= 0 || h <= 0 || !visible(fb, fb_w, fb_h, x, y, w, h, &b)) return 1;
  dp_canvas_held *held = hold(pic);
  if (!held) {
    s_failed = 1;
    return 1;
  }
  dp_canvas_op *op = add(DP_CANVAS_PIC, &b, (rgb & 0x00FFFFFFu) | ((uint32_t)(opacity > 255 ? 255 : opacity) << 24));
  if (op) {
    op->u = b.x0 - x;
    op->v = b.y0 - (y + row_of(fb));
    op->gw = w;
    op->gh = h;
    op->held = held;
  }
  return 1;
}

int dp_canvas_pic_at(uint32_t *fb, int fb_w, int fb_h, int x, int y, const dp_canvas_pic *pic, int sx, int sy, int w,
                     int h, uint32_t rgb, int opacity) {
  if (!dp_canvas_on(fb)) return 0;
  if (!pic || !pic->key || pic->w <= 0 || pic->h <= 0 || pic->stride < pic->w || (!pic->pixels && !pic->mask)) return 1;
  if (sx < 0) { w += sx; x -= sx; sx = 0; }
  if (sy < 0) { h += sy; y -= sy; sy = 0; }
  if (w > pic->w - sx) w = pic->w - sx;
  if (h > pic->h - sy) h = pic->h - sy;
  box b;
  if (opacity <= 0 || w <= 0 || h <= 0 || !visible(fb, fb_w, fb_h, x, y, w, h, &b)) return 1;
  dp_canvas_held *held = hold(pic);
  if (!held) {
    s_failed = 1;
    return 1;
  }
  dp_canvas_op *op = add(DP_CANVAS_PIC, &b, (rgb & 0x00FFFFFFu) | ((uint32_t)(opacity > 255 ? 255 : opacity) << 24));
  if (op) {
    op->u = sx + b.x0 - x;
    op->v = sy + b.y0 - (y + row_of(fb));
    op->held = held;
  }
  return 1;
}

void dp_canvas_forget(uint64_t key) {
  if (!key) return;
  for (int i = 0; i < s_held_count;) {
    dp_canvas_held *p = s_held[i];
    if (p->pic.key != key) {
      i++;
      continue;
    }
    if (s_fb && p->used == s_list) dp_canvas_settle(s_fb);
    held_free(p);
    s_held[i] = s_held[--s_held_count];
  }
}

void dp_canvas_clip(uint32_t *fb, int x, int y, int w, int h) {
  if (!dp_canvas_on(fb) || s_clip_count >= CLIPS) return;
  int down = row_of(fb);
  box b = { x, y + down, x + w, y + down + h };
  if (s_clip_count && !box_cut(&b, &s_clips[s_clip_count - 1])) b.x1 = b.x0;
  s_clips[s_clip_count++] = b;
}

void dp_canvas_unclip(uint32_t *fb) {
  if (dp_canvas_on(fb) && s_clip_count) s_clip_count--;
}

int dp_canvas_keep(uint32_t *fb, int x, int y, int w, int h) {
  if (!dp_canvas_on(fb) || s_kept >= DP_CANVAS_SLOTS) return 0;
  box b;
  if (visible(fb, s_w, s_h - row_of(fb), x, y, w, h, &b)) {
    dp_canvas_op *op = add(DP_CANVAS_KEEP, &b, 0u);
    if (op) op->slot = (uint8_t)s_kept;
  }
  s_kept++;
  return 1;
}

void dp_canvas_mix(uint32_t *fb, int x, int y, int w, int h, int amount) {
  box b;
  if (!dp_canvas_on(fb) || !s_kept || amount <= 0 || !visible(fb, s_w, s_h - row_of(fb), x, y, w, h, &b)) return;
  dp_canvas_op *op = add(DP_CANVAS_MIX, &b, 0x00FFFFFFu | ((uint32_t)(amount > 255 ? 255 : amount) << 24));
  if (op) op->slot = (uint8_t)(s_kept - 1);
}

void dp_canvas_drop(uint32_t *fb) {
  if (dp_canvas_on(fb) && s_kept) s_kept--;
}

/* A group's lines stay where they were written until it ends, with each place it's put in after them, and are taken out
   then. */
int dp_canvas_group_begin(uint32_t *fb) {
  if (!dp_canvas_on(fb) || s_group_from >= 0) return 0;
  s_group_from = s_count;
  s_group_to = -1;
  return 1;
}

void dp_canvas_group_put(uint32_t *fb, int x, int y, int w, int h, int dx, int dy, int opacity) {
  if (!dp_canvas_on(fb) || s_group_from < 0) return;
  if (s_group_to < 0) s_group_to = s_count;
  if (opacity <= 0) return;
  int down = row_of(fb);
  box to = { x + dx, y + down + dy, x + w + dx, y + down + h + dy };
  box all = { 0, 0, s_w, s_h };
  if (!box_cut(&to, &all)) return;
  int faded = opacity < 255;
  if (faded && !dp_canvas_keep(s_fb, to.x0, to.y0, to.x1 - to.x0, to.y1 - to.y0)) faded = 0;
  for (int i = s_group_from; i < s_group_to; i++) {
    dp_canvas_op was = s_ops[i];
    box b = { was.x + dx, was.y + dy, was.x + was.w + dx, was.y + was.h + dy };
    if (!box_cut(&b, &to)) continue;
    dp_canvas_op *op = add((dp_canvas_kind)was.kind, &b, was.rgba);
    if (!op) return;
    op->u = was.u + b.x0 - (was.x + dx);
    op->v = was.v + b.y0 - (was.y + dy);
    op->gw = was.gw;
    op->gh = was.gh;
    op->alpha = was.alpha;
    op->held = was.held;
    /* what the group keeps for itself goes beside what is kept for its fading */
    op->slot = (uint8_t)(was.slot + (faded ? 1 : 0));
    if (op->slot >= DP_CANVAS_SLOTS) s_failed = 1;
  }
  if (faded) {
    dp_canvas_mix(s_fb, to.x0, to.y0, to.x1 - to.x0, to.y1 - to.y0, 255 - opacity);
    dp_canvas_drop(s_fb);
  }
}

void dp_canvas_group_end(uint32_t *fb) {
  if (!dp_canvas_on(fb) || s_group_from < 0) return;
  if (s_group_to < 0) s_group_to = s_count;
  memmove(s_ops + s_group_from, s_ops + s_group_to, (size_t)(s_count - s_group_to) * sizeof *s_ops);
  s_count -= s_group_to - s_group_from;
  s_group_from = -1;
}

const dp_canvas_op *dp_canvas_ops(int *count, int *w, int *h) {
  if (!s_fb || !s_count || s_failed || s_group_from >= 0) return NULL;
  *count = s_count;
  *w = s_w;
  *h = s_h;
  return s_ops;
}

/* ---- The same picture, by the processor ---- */

static uint32_t div255(uint32_t v) { return (v + 127u) / 255u; }

static uint32_t over(uint32_t under, uint32_t rgb, uint32_t a) {
  if (a == 0u) return under;
  if (a >= 255u) return 0xFF000000u | (rgb & 0x00FFFFFFu);
  uint32_t inv = 255u - a;
  uint32_t r = div255((rgb & 0xFFu) * a + (under & 0xFFu) * inv);
  uint32_t g = div255(((rgb >> 8) & 0xFFu) * a + ((under >> 8) & 0xFFu) * inv);
  uint32_t b = div255(((rgb >> 16) & 0xFFu) * a + ((under >> 16) & 0xFFu) * inv);
  return 0xFF000000u | (b << 16) | (g << 8) | r;
}

static uint32_t over_premul(uint32_t under, uint32_t px, uint32_t opacity) {
  uint32_t inv = 255u - div255((px >> 24) * opacity), out = 0xFF000000u;
  for (int sh = 0; sh < 24; sh += 8) {
    uint32_t c = div255(((px >> sh) & 0xFFu) * opacity) + div255(((under >> sh) & 0xFFu) * inv);
    out |= (c > 255u ? 255u : c) << sh;
  }
  return out;
}

void dp_canvas_settle(const uint32_t *fb) {
  if (!dp_canvas_on(fb)) return;
  uint32_t *kept[DP_CANVAS_SLOTS + 1] = { NULL }; /* and one that a fading group moved past the last */
  size_t row = (size_t)s_w;
  for (int i = 0; i < s_count; i++) {
    const dp_canvas_op *op = &s_ops[i];
    uint32_t a = op->rgba >> 24;
    if (op->kind == DP_CANVAS_KEEP && !kept[op->slot]) kept[op->slot] = (uint32_t *)malloc(row * (size_t)s_h * sizeof(uint32_t));
    uint32_t *keep = (op->kind == DP_CANVAS_KEEP || op->kind == DP_CANVAS_MIX) ? kept[op->slot] : NULL;
    if (!keep && (op->kind == DP_CANVAS_KEEP || op->kind == DP_CANVAS_MIX)) continue;
    for (int y = 0; y < op->h; y++) {
      size_t at = (size_t)(op->y + y) * row + (size_t)op->x;
      uint32_t *d = s_fb + at;
      if (op->kind == DP_CANVAS_RECT) {
        if (a == 255u) for (int x = 0; x < op->w; x++) d[x] = op->rgba;
        else for (int x = 0; x < op->w; x++) d[x] = over(d[x], op->rgba, a);
      } else if (op->kind == DP_CANVAS_GLYPH) {
        const uint8_t *s = op->alpha + (size_t)(op->v + y) * (size_t)op->gw + op->u;
        for (int x = 0; x < op->w; x++) if (s[x]) d[x] = over(d[x], op->rgba, a == 255u ? s[x] : div255(s[x] * a));
      } else if (op->kind == DP_CANVAS_KEEP) {
        memcpy(keep + at, d, (size_t)op->w * sizeof(uint32_t));
      } else if (op->kind == DP_CANVAS_MIX) {
        const uint32_t *s = keep + at;
        for (int x = 0; x < op->w; x++) if (s[x] != d[x]) d[x] = over(d[x], s[x], a);
      } else if (op->gw) {
        const dp_canvas_pic *pic = &op->held->pic;
        size_t from = (size_t)((int64_t)(op->v + y) * pic->h / op->gh) * (size_t)pic->stride;
        for (int x = 0; x < op->w; x++) {
          size_t s = from + (size_t)((int64_t)(op->u + x) * pic->w / op->gw);
          uint32_t px = pic->mask ? (op->rgba & 0x00FFFFFFu) | ((uint32_t)pic->mask[s] << 24) : pic->pixels[s];
          d[x] = over(d[x], px, div255((px >> 24) * a));
        }
      } else if (op->held->pic.mask) {
        const uint8_t *s = op->held->pic.mask + (size_t)(op->v + y) * (size_t)op->held->pic.stride + op->u;
        for (int x = 0; x < op->w; x++) if (s[x]) d[x] = over(d[x], op->rgba, div255(s[x] * a));
      } else {
        const uint32_t *s = op->held->pic.pixels + (size_t)(op->v + y) * (size_t)op->held->pic.stride + op->u;
        if (op->held->pic.flags & DP_CANVAS_PREMUL) for (int x = 0; x < op->w; x++) { if (s[x] >> 24) d[x] = over_premul(d[x], s[x], a); }
        else for (int x = 0; x < op->w; x++) d[x] = over(d[x], s[x], a == 255u ? s[x] >> 24 : div255((s[x] >> 24) * a));
      }
    }
  }
  for (int i = 0; i <= DP_CANVAS_SLOTS; i++) free(kept[i]);
  s_fb = NULL;
  s_count = 0;
}

void dp_canvas_lose_textures(int free_them) {
  for (int i = 0; i < s_held_count; i++) {
    dp_canvas_held *p = s_held[i];
    if (free_them && p->tex && p->tex_free) p->tex_free(p->tex);
    p->tex = NULL;
    p->dirty = 1;
  }
}

void dp_canvas_free(void) {
  s_fb = NULL;
  for (int i = 0; i < s_held_count; i++) held_free(s_held[i]);
  free(s_held);
  free(s_ops);
  s_held = NULL;
  s_ops = NULL;
  s_held_count = s_held_cap = s_count = s_cap = 0;
}
