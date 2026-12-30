/*
 * A menu's picture as a list of what is on it, for the graphics card to draw. A screen draws as it always has, to its
 * own pixels (`fb`), through ui_draw.c and font.c; while the list is open for those pixels, each of those calls writes
 * a line in the list in place of filling them, and host/sdl3_canvas.c has the graphics card draw the list. Where there
 * is no graphics card, or no window, the list is never opened and nothing here runs.
 *
 * The rules a screen keeps, once it opens the list:
 *   - it draws through the calls that know the list, and never reads or writes its own pixels by hand;
 *   - what it used to do by hand has one of the calls below: a picture (dp_canvas_pic_at), a part faded or moved as
 *     one (dp_canvas_group_*), or what lies under a part brought back over it (dp_canvas_keep and dp_canvas_mix);
 *   - whoever needs its pixels, as the next screen does to fade over them, calls dp_canvas_settle() first, which
 *     fills them from the list, the same picture, by the processor.
 *
 * One list, on the menus' own thread. Pure C11, zero SDL3 headers.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef DREAMPORTS_LAUNCHER_CANVAS_H
#define DREAMPORTS_LAUNCHER_CANVAS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Says whether a screen may open the list: whether there is a graphics card to draw it. 0 until it's called. */
void dp_canvas_allow(int allowed);
int dp_canvas_allowed(void);

/**
 * Opens the list for the picture whose pixels are `fb`, `w` by `h`, empty, in place of the last one. Returns 1, or 0
 * when it isn't allowed, and then the screen is drawn in its pixels as ever. The first thing drawn has to cover it all.
 */
int dp_canvas_begin(uint32_t *fb, int w, int h);

/** While held, no list opens and the one that's open stays: for a screen drawn while another one is. */
void dp_canvas_hold(int held);

/** Whether `fb`, or a row inside it, is the picture the list is open for: what a screen asks before it does by one of
 *  the calls below what it does by hand otherwise. */
int dp_canvas_on(const uint32_t *fb);

/** Fills the picture's pixels from the list, when `fb` is the picture it's open for, and closes the list. */
void dp_canvas_settle(const uint32_t *fb);

/** Closes the list, when `fb` is the picture it's open for, without filling its pixels: before they're freed or moved. */
void dp_canvas_close(const uint32_t *fb);

/* ---- What is drawn. A drawing call returns 1 when it's in the list, or 0 when `fb` isn't the list's and the caller draws it. ---- */

/** A rectangle of one colour, over what is there (dp_ui_blend_rect). */
int dp_canvas_rect(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, uint32_t rgba);

/** A letter: `w` by `h` strengths at `alpha`, which stay where they are for as long as the program runs, in `rgba`, cut
 *  at `clip_x1` on its right. */
int dp_canvas_glyph(uint32_t *fb, int fb_w, int fb_h, int x, int y, int clip_x1, const uint8_t *alpha, int w, int h,
                    uint32_t rgba);

/** A picture's own number, never 0 and never given twice. */
uint64_t dp_canvas_key(void);

typedef enum dp_canvas_pic_flags {
  DP_CANVAS_PREMUL = 1, /* its colours are already multiplied by their strength */
  DP_CANVAS_SMOOTH = 4, /* stretched evenly, by dp_canvas_pic_fit() */
  DP_CANVAS_KEPT = 2    /* its owner keeps its pixels as they are until dp_canvas_forget(), so they aren't copied */
} dp_canvas_pic_flags;

/** A picture to draw: `pixels` (RGBA, red in the low byte), or `mask`, strengths to draw in one colour. It goes to the
 *  graphics card once, and again only when `gen` isn't what it was: count it up whenever its pixels change. */
typedef struct dp_canvas_pic {
  uint64_t key;
  uint32_t gen;
  int flags;
  int w;
  int h;
  int stride; /* in pixels, or in strengths */
  const uint32_t *pixels;
  const uint8_t *mask;
} dp_canvas_pic;

/** The part of `pic` that is `w` by `h` from `sx`, `sy`, at `x`, `y`, pixel for pixel, at `opacity` of 255. `rgb` is a
 *  mask's colour. */
int dp_canvas_pic_at(uint32_t *fb, int fb_w, int fb_h, int x, int y, const dp_canvas_pic *pic, int sx, int sy, int w,
                     int h, uint32_t rgb, int opacity);

/** The whole of `pic` stretched to `w` by `h`, for one that has no edges to keep sharp, such as a glow: at most 2048 wide. */
int dp_canvas_pic_fit(uint32_t *fb, int fb_w, int fb_h, int x, int y, int w, int h, const dp_canvas_pic *pic,
                      uint32_t rgb, int opacity);

/** The owner of a picture that is DP_CANVAS_KEPT lets go of its pixels, before it changes or frees them. A list with it
 *  in is settled first. */
void dp_canvas_forget(uint64_t key);

/** From here on, nothing is drawn outside `x`, `y`, `w`, `h` either, until dp_canvas_unclip(). */
void dp_canvas_clip(uint32_t *fb, int x, int y, int w, int h);
void dp_canvas_unclip(uint32_t *fb);

/**
 * Keeps what `x`, `y`, `w`, `h` shows now, for dp_canvas_mix() to bring back over what is drawn there next: at `amount`
 * of 255 of it, over the part it's asked for. Keeping and dropping go in pairs, one inside another. Returns 0 when one
 * more can't be kept.
 */
int dp_canvas_keep(uint32_t *fb, int x, int y, int w, int h);
void dp_canvas_mix(uint32_t *fb, int x, int y, int w, int h, int amount);
void dp_canvas_drop(uint32_t *fb);

/**
 * A part drawn once and then put in place, faded as one: what is drawn between dp_canvas_group_begin() and
 * dp_canvas_group_put() isn't shown until dp_canvas_group_put() puts what of it lies in `x`, `y`, `w`, `h` moved by `dx`,
 * `dy`, at `opacity` of 255, as often as it's called, with dp_canvas_group_end() after the last. Never one in another.
 */
int dp_canvas_group_begin(uint32_t *fb);
void dp_canvas_group_put(uint32_t *fb, int x, int y, int w, int h, int dx, int dy, int opacity);
void dp_canvas_group_end(uint32_t *fb);

/* ---- The list, for what draws it (host/sdl3_canvas.c) and for tests ---- */

typedef enum dp_canvas_kind {
  DP_CANVAS_RECT = 0,
  DP_CANVAS_GLYPH = 1,
  DP_CANVAS_PIC = 2,
  DP_CANVAS_KEEP = 3, /* what is under it goes to `slot` */
  DP_CANVAS_MIX = 4   /* and comes back from it, at rgba's strength */
} dp_canvas_kind;

/** How many parts can be kept one inside another. */
#define DP_CANVAS_SLOTS 4

/** A picture as the list holds it. `tex` is the graphics card's, with what frees it, and is made again when `dirty`. */
typedef struct dp_canvas_held {
  dp_canvas_pic pic;
  uint32_t *own_pixels;
  uint8_t *own_mask;
  uint64_t used; /* the last list it was in */
  int dirty;
  void *tex;
  void (*tex_free)(void *tex);
} dp_canvas_held;

typedef struct dp_canvas_op {
  uint8_t kind;
  uint8_t slot;
  int x, y, w, h;
  int u, v;       /* where its first pixel is in its letter or its picture */
  int gw, gh;     /* the whole letter's size; or the whole picture's as it's stretched, 0 when it isn't */
  uint32_t rgba;
  const uint8_t *alpha;
  dp_canvas_held *held;
} dp_canvas_op;

/** The list as it stands, `*count` lines, and its picture's size; or NULL when it is closed or empty. */
const dp_canvas_op *dp_canvas_ops(int *count, int *w, int *h);

/** The graphics card has lost its pictures: each is made again when it's next drawn. */
void dp_canvas_lose_textures(int free_them);

/** Frees everything, as the launcher closes. */
void dp_canvas_free(void);

#ifdef __cplusplus
}
#endif

#endif
