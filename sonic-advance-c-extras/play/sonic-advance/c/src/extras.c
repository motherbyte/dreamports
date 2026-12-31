// Sonic Advance extras in C: Widescreen view, Sonic Rush boost, Sonic Advance 2 Boost Mode, Mid-air tricks,
// and optional bug fixes. Everything here runs strictly outside MATCHING builds so proven twins stay untouched.
#ifndef MATCHING

#include "extras.h"
#include "core.h"
#include "background.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "wide.h"
#include "extra_hooks.h"
#include "wide_front.h"
#include "animation.h"
#include "rush_tables.h"
#include "rush_sound.h"
#include "sa2_sound.h"
#include "sound.h"

extern u8 gOamMallocCopiedOrder[128];
#include "page.h"

extern const s16 gSineTable[];
#define gRingCount gUnknown_03004FEC
#define gNumLives gUnknown_03005024

// Extra indices matching games/sonic-advance/entry.md order
enum {
  EXTRA_WIDESCREEN = 0,
  EXTRA_RUSH_BOOST = 1,
  EXTRA_BOOST_MODE = 2,
  EXTRA_TRICKS = 3,
  EXTRA_BUG_FIXES = 4,
  EXTRA_COUNT = 5,
};

// Custom key bit (above GBA 10-bit KEYINPUT) sent by the launcher when Xbox X or Shift is held for Rush boost
#define SA_KEY_RUSH_BOOST 0x0400u
// Sonic Advance sound effects (m4aSongNumStart)
#define SA_SE_SPIN 109u
#define SA_SE_JUMP 116u
#define SA_SE_BOOSTER 172u
// and Sonic Advance 2's, from the player's copy (sa2_sound.c): Boost Mode's start (sa2boost.js BOOST_MODE_SE), and a
// trick's jump and trick sounds and the Bound's impact (sa2tricks.js SA2_SE)
#define SA2_SE_JUMP 116
#define SA2_SE_BOOST_MODE 221
#define SA2_SE_BOUND_IMPACT 223
#define SA2_SE_TRICK 230

static int extra_on[EXTRA_COUNT];
static int extras_initialized;

EXPORT("dp_extra_set") void dp_extra_set(uint32_t index, int32_t enabled) {
  if (index < EXTRA_COUNT) extra_on[index] = enabled ? 1 : 0;
}

static void zero_mem(void *p, size_t n) {
  uint8_t *d = (uint8_t *)p;
  for (size_t i = 0; i < n; i++) d[i] = 0;
}
static int mem_eq(const void *a, const void *b, size_t n) {
  const uint8_t *p = (const uint8_t *)a, *q = (const uint8_t *)b;
  for (size_t i = 0; i < n; i++) if (p[i] != q[i]) return 0;
  return 1;
}
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static int16_t rds16(const uint8_t *p) { return (int16_t)rd16(p); }
static uint32_t rd32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// Optional ROM streaming helpers
// bytes of one of the player's copies: an optional one by its slot, or the game's own (MAIN_SLOT)
#define MAIN_SLOT 0xFFFFFFFFu
static uint32_t rom_read(uint32_t slot, uint32_t off, uint8_t *dst, uint32_t size) {
  if (slot != MAIN_SLOT) return kit_optional_read(slot, off, dst, size);
  if (off > kit_copy_size || size > kit_copy_size - off) return 0;
  for (uint32_t i = 0; i < size; i++) dst[i] = kit_copy[off + i];
  return size;
}

static uint32_t opt_u32(uint32_t slot, uint32_t off, int *ok) {
  uint8_t b[4];
  if (rom_read(slot, off, b, 4) != 4) { *ok = 0; return 0; }
  return rd32(b);
}
static uint16_t opt_u16(uint32_t slot, uint32_t off, int *ok) {
  uint8_t b[2];
  if (rom_read(slot, off, b, 2) != 2) { *ok = 0; return 0; }
  return rd16(b);
}
static uint8_t opt_u8(uint32_t slot, uint32_t off, int *ok) {
  uint8_t b = 0;
  if (rom_read(slot, off, &b, 1) != 1) { *ok = 0; return 0; }
  return b;
}

static const uint8_t OBJ_DIM[16][2] = {
  {8, 8}, {16, 16}, {32, 32}, {64, 64},
  {16, 8}, {32, 8}, {32, 16}, {64, 32},
  {8, 16}, {8, 32}, {16, 32}, {32, 64},
  {8, 8}, {8, 8}, {8, 8}, {8, 8},
};

// -----------------------------------------------------------------------------------------------------------------
// Sprite frame storage (for SA2 tricks & particles)
// one of the sprites a frame is made of: where it is in the frame, and its own pixels
typedef struct {
  int16_t x, y, w, h;
  uint32_t *rgba;
} SaPiece;

typedef struct {
  int w, h;
  int anchor_x, anchor_y;
  uint32_t *rgba;
  int n_pieces;
  SaPiece *pieces;
} SaSpriteFrame;

typedef struct {
  int count;
  int loop;
  int oneshot;
  SaSpriteFrame *frames;
  uint8_t *delays;
} SaAnim;

typedef struct {
  const SaAnim *anim;
  int index;
  int delay;
  int active;
} SaAnimPlayer;

static void anim_start(SaAnimPlayer *ap, const SaAnim *anim) {
  ap->anim = anim;
  ap->index = 0;
  ap->delay = (anim && anim->count > 0) ? anim->delays[0] : 0;
  ap->active = (anim && anim->count > 0);
}

static void anim_step(SaAnimPlayer *ap) {
  if (!ap->active || !ap->anim || ap->anim->count <= 0) return;
  if (ap->delay > 0) ap->delay--;
  if (ap->delay > 0) return;
  int next = ap->index + 1;
  if (next >= ap->anim->count) next = ap->anim->loop;
  if (next < 0 || next >= ap->anim->count) next = ap->anim->count - 1;
  ap->index = next;
  ap->delay = ap->anim->delays[next];
}

static void draw_sa_frame(uint32_t *out, int w, int h, const SaSpriteFrame *f, int sx, int sy, int flip_x) {
  if (!f || !f->rgba || f->w <= 0 || f->h <= 0) return;
  int x0 = flip_x ? (sx - (f->w - f->anchor_x)) : (sx - f->anchor_x);
  int y0 = sy - f->anchor_y;
  for (int py = 0; py < f->h; py++) {
    int dy = y0 + py;
    if ((unsigned)dy >= (unsigned)h) continue;
    for (int px = 0; px < f->w; px++) {
      int dx = x0 + (flip_x ? (f->w - 1 - px) : px);
      if ((unsigned)dx >= (unsigned)w) continue;
      uint32_t c = f->rgba[py * f->w + px];
      if (c >> 24) out[dy * w + dx] = c | 0xFF000000u;
    }
  }
}

// -----------------------------------------------------------------------------------------------------------------
// Extra 0: Widescreen view (up to 480 x 270)
#define WIDE_MAX_W 480
#define WIDE_MAX_H 270
#define WIDE_SPRITES_MAX 192
static GbaWideSprite wide_sprites_buf[WIDE_SPRITES_MAX];

static uint16_t sa_level_tile_at(int bg_index, int tile_x, int tile_y, int *out_valid, void *ctx) {
  (void)bg_index;
  const struct Background *bg = (const struct Background *)ctx;
  if (!bg || !bg->metatileMap || !bg->layout || bg->xTiles == 0 || bg->yTiles == 0 ||
      bg->mapWidth == 0 || bg->mapHeight == 0 || tile_x < 0 || tile_y < 0) {
    *out_valid = 0;
    return 0;
  }
  int bx = tile_x / (int)bg->xTiles;
  int by = tile_y / (int)bg->yTiles;
  if (bx >= (int)bg->mapWidth || by >= (int)bg->mapHeight) {
    *out_valid = 0;
    return 0;
  }
  int in_x = tile_x - bx * (int)bg->xTiles;
  int in_y = tile_y - by * (int)bg->yTiles;
  uint8_t block = ((const uint8_t *)bg->metatileMap)[(uint32_t)by * bg->mapWidth + (uint32_t)bx];
  uint32_t idx = (uint32_t)block * (uint32_t)bg->xTiles * (uint32_t)bg->yTiles +
                 (uint32_t)in_y * (uint32_t)bg->xTiles + (uint32_t)in_x;
  *out_valid = 1;
  return bg->layout[idx];
}

// Temporary OAM hiding state used during active SA2 mid-air trick replacement
typedef struct {
  int saved_count;
  uint8_t indices[16];
  uint16_t attr0[16];
} OamHideState;
static OamHideState oam_hide;
static uint16_t oam_before[512];
static int oam_kept;
static int sa_trick_should_hide_sonic(void);
static void rush_mask_sonic(void);
static void rush_shake_view(int wide_w, int wide_h, int sx, int sy);
static void rush_shake_layers(void);
static void rush_shake_done(void);
static int rush_view_dx, rush_view_dy;
static int boost_setting(const struct StagePlayer *p);
static int boost_fx_on;

// Whether the view is on and wider or taller than the original's screen, and its size
static int sa_view_size(int *w, int *h) {
  if (!extras_initialized || !extra_on[EXTRA_WIDESCREEN]) return 0;
  int vw = gba_view_width(), vh = gba_view_height();
  if (vw <= SCREEN_W && vh <= SCREEN_H) return 0;
  if (vw > WIDE_MAX_W) vw = WIDE_MAX_W;
  if (vh > WIDE_MAX_H) vh = WIDE_MAX_H;
  if (vw < SCREEN_W) vw = SCREEN_W;
  if (vh < SCREEN_H) vh = SCREEN_H;
  *w = vw & ~1;
  *h = vh & ~1;
  return 1;
}
// and in a stage
static int sa_wide_size(int *w, int *h) {
  return gGameStageTask && gGameMode <= 1 && sa_view_size(w, h);
}

// A boss's arena (camera.js cam.arena): its walls in the act, which the view doesn't show past, from when the boss's own
// functions set them (sa_wide_arena, declared where each is called) until an act starts (InitCamera)
static struct { int on, x0, y0, x1, y1; } arena;
void sa_wide_arena(int min_x, int max_x, int min_y, int max_y) {
  arena.on = 1;
  arena.x0 = min_x; arena.x1 = max_x;
  arena.y0 = min_y; arena.y1 = max_y;
}
// the walls across alone: those above and below stay, or are the camera's bounds when there were none
void sa_wide_arena_across(int min_x, int max_x) {
  if (!arena.on) { arena.y0 = gStageCamera.minY; arena.y1 = gStageCamera.maxY; }
  arena.on = 1;
  arena.x0 = min_x; arena.x1 = max_x;
}
void sa_wide_arena_none(void) { arena.on = 0; }

// how far the view and its black edges slide in a frame, into an arena and out of it again (camera.js ARENA_SLIDE)
#define ARENA_SLIDE 4
#define WALL_FAR 0x40000000
// where the view is (viewOf): `x` and `y` its top left corner in the act, as drawn, with the screen's shake; `bx` and
// `by` before the shake; `cx` and `cy` the original screen's, and where it and the black's edges are going (`going`,
// none out of an arena); the black's edges in the act (`edged`), and `clip`, what of the view the act shows
typedef struct {
  int w, h, x, y, bx, by, cx, cy;
  int going, tx, ty, targets[4];
  int edged, edges[4], clipped, clip[4];
} WideAt;
// the view the frame before, the one drawn last (viewOf's `prev`), and the one the frame being drawn has, whose clip
// sa_post_draw blacks the view round
static WideAt view_was, view_drawn;
static int view_was_set;
// where in the view the sprites drawn after the black are: those of priority 0 in front of the HUD, and the game's own
// pictures (the HUD, the title card, the results), as the JavaScript game's renderer.js draws them after blackOutside
#define ABOVE_BLACK_MAX 160
typedef struct { int16_t x, y, w, h; } AboveBlack;
static AboveBlack above_black[ABOVE_BLACK_MAX];
static int above_black_n;

static int wide_slide(int from, int to) {
  int d = to - from;
  return from + (d > ARENA_SLIDE ? ARENA_SLIDE : d < -ARENA_SLIDE ? -ARENA_SLIDE : d);
}
// how far toward where it goes now from where it was going, no further than the camera moved
static int wide_keep(int to, int had, int before, int moved) {
  if (!had) return 0;
  int m = moved < 0 ? -moved : moved, d = to - before;
  return d < -m ? -m : d > m ? m : d;
}
// an arena narrower or shorter than the view sits in its middle
static int wide_place(int v, int lo, int hi, int size) {
  if (hi - lo < size) return lo - ((size - (hi - lo)) >> 1);
  if (v > hi - size) v = hi - size;
  return v < lo ? lo : v;
}

// the view of w x h with the camera at (cam_x, cam_y), its shake in: the original screen's area kept inside the act,
// with as much round it as fits inside the act too, and in a boss's arena nothing past its walls but the original
// screen, from the view the frame before (camera.js viewOf)
static void wide_view_of(int w, int h, int cam_x, int cam_y, WideAt *v) {
  int shx = gStageCamera.unk34, shy = gStageCamera.unk36;
  int max_x = gStageCamera.maxX - SCREEN_W, max_y = gStageCamera.maxY - SCREEN_H;
  int cx = cam_x - shx, cy = cam_y - shy;
  if (cx < 0) cx = 0;
  if (cx > max_x) cx = max_x;
  if (cy < 0) cy = 0;
  if (cy > max_y) cy = max_y;
  int x = cx - ((w - SCREEN_W) >> 1), y = cy - ((h - SCREEN_H) >> 1);
  if (x > max_x + SCREEN_W - w) x = max_x + SCREEN_W - w;
  if (x < 0) x = 0;
  if (y > max_y + SCREEN_H - h) y = max_y + SCREEN_H - h;
  if (y < 0) y = 0;
  const WideAt *was = view_was_set && view_was.w == w && view_was.h == h ? &view_was : NULL;
  __builtin_memset(v, 0, sizeof *v);
  v->w = w; v->h = h; v->cx = cx; v->cy = cy;
  if (!arena.on && !(was && was->edged)) {
    v->bx = x; v->by = y;
    v->x = x + shx; v->y = y + shy;
    return;
  }
  // the walls, moved out to the original screen's edges where it is past them; out of an arena, none
  int walls[4] = { -WALL_FAR, -WALL_FAR, WALL_FAR, WALL_FAR };
  if (arena.on) {
    walls[0] = arena.x0 < cx ? arena.x0 : cx;
    walls[1] = arena.y0 < cy ? arena.y0 : cy;
    walls[2] = arena.x1 > cx + SCREEN_W ? arena.x1 : cx + SCREEN_W;
    walls[3] = arena.y1 > cy + SCREEN_H ? arena.y1 : cy + SCREEN_H;
    x = wide_place(x, walls[0], walls[2], w);
    y = wide_place(y, walls[1], walls[3], h);
  }
  int tx = x, ty = y;
  if (was) {
    x = wide_slide(was->bx + wide_keep(tx, was->going, was->tx, cx - was->cx), tx);
    y = wide_slide(was->by + wide_keep(ty, was->going, was->ty, cy - was->cy), ty);
  }
  // the original screen is always in the view, and never black
  if (x > cx) x = cx;
  if (x < cx + SCREEN_W - w) x = cx + SCREEN_W - w;
  if (y > cy) y = cy;
  if (y < cy + SCREEN_H - h) y = cy + SCREEN_H - h;
  // the black's edges go to the walls, or to the view's own past them
  int targets[4] = { walls[0] > x ? walls[0] : x, walls[1] > y ? walls[1] : y,
                     walls[2] < x + w ? walls[2] : x + w, walls[3] < y + h ? walls[3] : y + h };
  int edges[4];
  for (int i = 0; i < 4; i++) {
    edges[i] = targets[i];
    if (!was) continue;
    int from = was->edged ? was->edges[i] : i == 0 ? was->bx : i == 1 ? was->by : i == 2 ? was->bx + w : was->by + h;
    edges[i] = wide_slide(from + wide_keep(targets[i], was->going, was->targets[i], i & 1 ? cy - was->cy : cx - was->cx), targets[i]);
  }
  if (edges[0] > cx) edges[0] = cx;
  if (edges[1] > cy) edges[1] = cy;
  if (edges[2] < cx + SCREEN_W) edges[2] = cx + SCREEN_W;
  if (edges[3] < cy + SCREEN_H) edges[3] = cy + SCREEN_H;
  v->bx = x; v->by = y;
  v->x = x + shx; v->y = y + shy;
  v->going = 1; v->tx = tx; v->ty = ty;
  for (int i = 0; i < 4; i++) { v->targets[i] = targets[i]; v->edges[i] = edges[i]; }
  v->clip[0] = edges[0] - x > 0 ? edges[0] - x : 0;
  v->clip[1] = edges[1] - y > 0 ? edges[1] - y : 0;
  v->clip[2] = edges[2] - x < w ? edges[2] - x : w;
  v->clip[3] = edges[3] - y < h ? edges[3] - y : h;
  v->edged = v->clipped = 1;
  // out of an arena, the black is gone once it has slid off the view's sides, and the view is where it goes
  if (!arena.on && v->clip[0] == 0 && v->clip[1] == 0 && v->clip[2] == w && v->clip[3] == h && x == tx && y == ty)
    v->edged = v->clipped = 0;
}

// where the view's left column and top line are in the act, as it is drawn, with the camera at (cx, cy): the view the
// frame being made will have, as the step sees it
static void sa_wide_view_at(int w, int h, int cx, int cy, int *vx, int *vy) {
  WideAt v;
  wide_view_of(w, h, cx, cy, &v);
  *vx = v.x;
  *vy = v.y;
}

static void boost_snap_now(void);
void StageBgUpdate_Zone1Acts12(s32 x, s32 y);
void StageBgUpdate_Zone2Act1(s32 x, s32 y);
void StageBgUpdate_Zone2Act2(s32 x, s32 y);
void StageBgUpdate_Zone3Acts12(s32 x, s32 y);
void StageBgUpdate_Zone5Acts12(s32 x, s32 y);

// What a zone's background scrolls by, kept as its update had it: the frame shown is the one before the one the
// tasks are making, so what the update makes waits a frame (`bg_made` to `bg_shown`, sa_extras_after_step)
typedef struct { void (*update)(s32, s32); s32 x, y, tick; } WideBg;
// (`bg_drawn` is the one the frame being drawn started with: the lines above and below the original screen are
// drawn once the step is over, when the next one is already here)
static WideBg bg_made, bg_shown, bg_drawn;

static int sa_wide_size(int *w, int *h);
static void sa_wide_view_at(int w, int h, int cx, int cy, int *vx, int *vy);
void sa_wide_bg_sprite(s16 *x, s16 *y) {
  // (a sprite that is part of the background goes with it: from the screen in the view's middle, wherever the
  // camera has the original screen in the view now)
  int w, h, vx, vy;
  if (!sa_wide_size(&w, &h)) return;
  sa_wide_view_at(w, h, gStageCamera.x, gStageCamera.y, &vx, &vy);
  *x += ((w - SCREEN_W) >> 1) - (gStageCamera.x - vx);
  *y += ((h - SCREEN_H) >> 1) - (gStageCamera.y - vy);
}

// How far the Rush boost's shake moves a view on its frame k, the view still inside the act (renderer.js)
static int rush_shake;
static void rush_shake_offset(int k, int vx, int vy, int w, int h, int *dx, int *dy) {
  static const int8_t SHAKE[8][2] = { {-2, 2}, {2, -4}, {2, -4}, {-4, 4}, {4, -2}, {4, -2}, {-2, 0}, {4, 2} };
  *dx = *dy = 0;
  if (k < 0 || k >= 8 || !gGameStageTask || gGameMode > 1) return;
  for (int i = 0; i < 4; i++) {
    const struct Background *bg = &gStageBackgrounds[i];
    if (!(bg->flags & BACKGROUND_FLAG_IS_LEVEL_MAP)) continue;
    int tw = (int)bg->mapWidth * (int)bg->xTiles * 8, th = (int)bg->mapHeight * (int)bg->yTiles * 8;
    int nx = vx + SHAKE[k][0], ny = vy + SHAKE[k][1];
    if (nx > tw - w) nx = tw - w;
    if (nx < 0) nx = 0;
    if (ny > th - h) ny = th - h;
    if (ny < 0) ny = 0;
    *dx = nx - vx;
    *dy = ny - vy;
    return;
  }
}

// What the far background's update was last given, before the shake: something that breaks later in the frame starts
// the shake again after the camera has run, so the update runs once more with the shake the picture is drawn with
// (sa_bg_shake_again)
static struct { void (*update)(s32, s32); s32 x, y; int k, wide; } bg_asked;

void sa_wide_bg_camera(void (*update)(s32, s32), s32 *x, s32 *y) {
  int w, h, vx, vy;
  int dx = 0, dy = 0, k = extra_on[EXTRA_RUSH_BOOST] ? rush_shake : -1;
  bg_made.update = NULL;
  bg_asked.update = update; bg_asked.k = k;
  if (!sa_wide_size(&w, &h)) {
    bg_asked.wide = 0; bg_asked.x = *x; bg_asked.y = *y;
    // the far background goes by the view the Rush boost's shake has moved (renderer.js)
    rush_shake_offset(k, *x, *y, SCREEN_W, SCREEN_H, &dx, &dy);
    *x += dx;
    *y += dy;
    return;
  }
  sa_wide_view_at(w, h, *x, *y, &vx, &vy);
  bg_asked.wide = 1; bg_asked.x = vx; bg_asked.y = vy;
  rush_shake_offset(k, vx, vy, w, h, &dx, &dy);
  *x = vx + dx + ((w - SCREEN_W) >> 1);
  *y = vy + dy + ((h - SCREEN_H) >> 1);
  bg_made.update = update;
  bg_made.x = *x - gStageCamera.unk10;
  bg_made.y = *y - gStageCamera.unk12;
  bg_made.tick = (s32)gUnknown_03005120;
}

/** The far background's update once more, when the shake the frame ends with isn't the one the camera's task had. */
static void sa_bg_shake_again(int k) {
  int w, h, dx = 0, dy = 0;
  if (!bg_asked.update || !extra_on[EXTRA_RUSH_BOOST] || k == bg_asked.k) return;
  bg_asked.k = k;
  if (!bg_asked.wide) {
    rush_shake_offset(k, bg_asked.x, bg_asked.y, SCREEN_W, SCREEN_H, &dx, &dy);
    bg_asked.update(bg_asked.x + dx, bg_asked.y + dy);
    return;
  }
  if (!sa_wide_size(&w, &h)) return;
  rush_shake_offset(k, bg_asked.x, bg_asked.y, w, h, &dx, &dy);
  s32 x = bg_asked.x + dx + ((w - SCREEN_W) >> 1), y = bg_asked.y + dy + ((h - SCREEN_H) >> 1);
  bg_made.x = x - gStageCamera.unk10;
  bg_made.y = y - gStageCamera.unk12;
  bg_asked.update(x, y);
}

// Neo Green Hill's background a line at a time (StageBgUpdate_Zone1Acts12, and backgroundOffset in renderer.js): three
// bands of clouds drift with the clock, the big clouds and the islands stay still, and the sea goes faster toward
// the bottom, on below the original screen as it does on it. The still lines don't repeat cleanly past the map's
// 256 columns, where a big cloud is cut, so they carry on turned round. Above the screen its top line repeats.
static int sa_bg_line_zone1(int bg_index, int line, int *hofs, int *vofs, void *ctx) {
  (void)bg_index;
  *vofs = 0;
  // below the screen the map's own lines go on, scrolled as the sea is; past its last, that one repeats
  int last = ((const struct Background *)ctx)->yTiles * 8 - 1;
  if (line > last) line = last;
  if (line < 8) *hofs = (bg_drawn.tick >> 4) & 0xFF;
  else if (line < 24) *hofs = (bg_drawn.tick >> 5) & 0xFF;
  else if (line < 40) *hofs = (bg_drawn.tick >> 6) & 0xFF;
  else if (line < 88) { *hofs = 0; return GBA_WIDE_LINE_MIRROR; }
  else *hofs = ((line - 86) * bg_drawn.x) >> 8;
  return 0;
}

static int floor_mod(int a, int n) { return ((a % n) + n) % n; }

// Inside Secret Base (StageBgUpdate_Zone2_Interior, secretBaseInside in backgrounds.js): the wall, the map's rows 0
// to 63, a quarter of the camera's way, every 64 lines; three bars of 16 lines half its way and one of 24 two
// thirds, each 256 lines from the next of its kind, the later ones over the earlier ones. On above and below the
// original screen as on it.
static void sa_bg_secret_inside(int line, int cx, int cy, int *hofs, int *vofs) {
  int x = (cx >> 2) & 0xFF, row = (line + ((cy >> 2) & 63)) & 63;
  for (int i = 0; i < 3; i++) {
    int k = floor_mod(line + ((cy >> 1) + (i << 6)) + 16, 256);
    if (k < 16) { x = ((cx >> 1) + (i << 5)) & 0xFF; row = 64 + k; }
  }
  int k = floor_mod(line + (cy << 1) / 3 + 288 + 24, 256);
  if (k < 24) { x = ((cx << 1) / 3 + 96) & 0xFF; row = 80 + k; }
  *hofs = x;
  *vofs = row - line;
}
static int sa_bg_line_secret_base(int bg_index, int line, int *hofs, int *vofs, void *ctx) {
  (void)bg_index; (void)ctx;
  int cx = bg_drawn.x, cy = bg_drawn.y;
  // outside, before x 1488, all of it a 78th of the camera's way, the map's bottom 160 rows
  if (bg_drawn.update == StageBgUpdate_Zone2Act1 && cx < 1488) { *hofs = (cx * 16) / (78 * 16); *vofs = 512 - 160; }
  else sa_bg_secret_inside(line, cx, cy, hofs, vofs);
  return 0;
}

// Casino Paradise (StageBgUpdate_Zone3Acts12, casinoParadise in backgrounds.js): the map moves 16 px across over the
// act's width and 96 down over its height, and below the sea each band of hedges and the railing goes on by a
// further share of the camera's x, by the map's row and so on the lines past the original screen too
static int sa_bg_line_casino(int bg_index, int line, int *hofs, int *vofs, void *ctx) {
  (void)bg_index; (void)ctx;
  static const int BANDS[6][2] = { { 134, 5 }, { 140, 4 }, { 152, 3 }, { 168, 2 }, { 192, 1 }, { 256, 0 } };
  int cx = bg_drawn.x, cy = bg_drawn.y;
  int x = (cx << 4) / (gRefCollision->pxWidth - 240), y = ((cy << 6) + (cy << 5)) / (gRefCollision->pxHeight - 160);
  int row = y + line;
  *hofs = x;
  *vofs = y;
  for (int b = 4; b >= 0; b--) {
    if (row >= BANDS[b][0] && row < BANDS[b + 1][0]) { *hofs = (x + (cx >> BANDS[b][1])) & 0xFF; break; }
  }
  return 0;
}

// any other zone's: as the hardware has it on the line, which its update set by the same camera
static int sa_bg_line_hardware(int bg_index, int line, int *hofs, int *vofs, void *ctx) {
  (void)bg_index; (void)line; (void)hofs; (void)vofs; (void)ctx;
  return 0;
}

// Angel Island (StageBgUpdate_Zone5Acts12, drawCloudBackground in renderer.js): the sky stands still and carries on
// turned round past its own columns
static int sa_bg_line_angel_island(int bg_index, int line, int *hofs, int *vofs, void *ctx) {
  (void)bg_index; (void)line; (void)hofs; (void)vofs; (void)ctx;
  return GBA_WIDE_LINE_MIRROR;
}

// -----------------------------------------------------------------------------------------------------------------
// Widescreen before an act: the screens with no act running (the JavaScript game's front/, drawn by its gba/engine.js).
// The view carries each layer on past the original screen's edges as the screen asked when it started (wrapping
// unless it said otherwise), draws the sprites where they really are, and the spotlights' windows whole. The title
// screen and the menus after it are made for the original screen alone: the view is black around it. What a screen
// asks waits a frame, as the frame shown is the one before the one the tasks are making (`front_made` to
// `front_shown`, sa_extras_after_step). A new start of the front end, at power-on, a soft reset or an act, starts
// it over (createFrontEnd).
#define SA_WIDE_FRONT (-1)
// The act's last picture, which stays while the game, all its tasks gone, writes the save and loads what comes next:
// the console shows the same then, and the JavaScript game goes on drawing that frame (game.js `frozen`). It stays
// for as long as the original screen the console draws is as it was in that frame (`held_screen`), from the first
// frame with no act running, and into the next act's first frames while that is so.
static uint32_t held_px[WIDE_MAX_W * WIDE_MAX_H], held_screen[SCREEN_W * SCREEN_H];
static int held_w, held_h, held_valid, hold_maybe, hold_drawn, hold_before, stage_drawn;
static int same_screen(const uint32_t *out, int w, int ox, int oy) {
  for (int y = 0; y < SCREEN_H; y++)
    if (!mem_eq(out + (y + oy) * w + ox, held_screen + y * SCREEN_W, SCREEN_W * sizeof *out)) return 0;
  return 1;
}

static int front_made = SA_WIDE_FRONT, front_shown = SA_WIDE_FRONT;
static int bars_drawn;
// the sprites that slide in from past the screen's right edge, and their x when they first show (wideFrom)
#define WIDE_FROM_MAX 32
static struct { uint32_t sprite; uint16_t anim; int16_t from; } wide_from[WIDE_FROM_MAX];
static int wide_from_count;
// the spotlights' beams, by the H-blank buffer their lines went in and their window (wideWindows), and the ones the
// frame being drawn has
typedef struct { int set, x, y, tan_left, tan_right; } WideBeam;
static WideBeam beams[2][2], beams_drawn[2];
// the lines' scroll in each H-blank buffer, where it is more than the register keeps (hblankTrue)
static int32_t line_true[2][0x140];
static uint8_t line_true_set[2][0x140];

static void front_reset(void) {
  front_made = SA_WIDE_FRONT;
  wide_from_count = 0;
  zero_mem(beams, sizeof beams);
  zero_mem(line_true_set, sizeof line_true_set);
}

void sa_wide_front_reset(void) {
  front_reset();
  held_valid = 0;
}

void sa_wide_screen(int screen) { front_made = screen; }
void sa_wide_intro(void) { front_made = SA_WIDE_INTRO; }
void sa_wide_intro_characters(void) { front_made = SA_WIDE_INTRO_CHARACTERS; }

void sa_wide_from(struct Sprite *s, int x) {
  uint32_t at = (uint32_t)(uintptr_t)s;
  int k = 0;
  while (k < wide_from_count && wide_from[k].sprite != at) k++;
  if (k == WIDE_FROM_MAX) return;
  if (k == wide_from_count) wide_from_count++;
  wide_from[k].sprite = at;
  wide_from[k].anim = s->graphics.anim;
  wide_from[k].from = (int16_t)x;
}

// the H-blank buffer an address is in, and its halfword there, or -1
static int line_buffer(uintptr_t at, int *index) {
  for (int k = 0; k < 2; k++) {
    uintptr_t from = (uintptr_t)gBgOffsetsBuffer[k];
    if (at >= from && at < from + sizeof gBgOffsetsBuffer[k]) {
      *index = (int)((at - from) >> 1);
      return k;
    }
  }
  return -1;
}

void sa_wide_line_true(const void *at, int value) {
  int i, k = line_buffer((uintptr_t)at, &i);
  if (k < 0) return;
  line_true[k][i] = value;
  line_true_set[k][i] = 1;
}

int sa_wide_line_true_at(unsigned src, unsigned value, int *true_value) {
  if (!extras_initialized || !extra_on[EXTRA_WIDESCREEN] || gGameStageTask) return 0;
  int i, k = line_buffer((uintptr_t)src, &i);
  // (only while it still holds there: an effect that writes the line without saying leaves it behind)
  if (k < 0 || !line_true_set[k][i] || ((unsigned)line_true[k][i] & 0x1FFu) != (value & 0x1FFu)) return 0;
  *true_value = line_true[k][i];
  return 1;
}

// the tangent of an angle of the sine table's 1,024, with 8 bits of fraction, as the BIOS's Div gives it, which a
// division by 0 makes 1 or -1 (spotlight.js tan)
static int wide_tan(int a) {
  int num = (gSineTable[a] >> 6) * 256, den = gSineTable[a + 0x100] >> 6;
  return (int16_t)(den == 0 ? (num < 0 ? -1 : 1) : num / den);
}

void sa_wide_beam(int bg, int x, int y, int angle_left, int angle_right) {
  int k = gBgOffsetsHBlankPrimary == (void *)gBgOffsetsBuffer[1] ? 1 : 0;
  beams[k][bg & 1] = (WideBeam){ 1, x, y, wide_tan(angle_left), wide_tan(angle_right) };
}
// the beam's edges on line `line`, above and below the screen too
static int beam_left(int line, void *ctx) {
  const WideBeam *b = ctx;
  return b->x - (((b->y - line) * b->tan_left) >> 8);
}
static int beam_right(int line, void *ctx) {
  const WideBeam *b = ctx;
  return b->x + (((b->y - line) * b->tan_right) >> 8) + 1;
}

// Whether the widescreen view is on and bigger than the original's screen, and its size
static int sa_view_size(int *w, int *h);
int console_hblank_copy(u32 *src, u32 *dest, u32 *halfwords);

static void sa_wide_front(GbaWideView *view, int w, int h) {
  view->w = w;
  view->h = h;
  if (front_shown == SA_WIDE_BARS) {
    // the original screen as it is, in the view's middle, and black around it (sa_post_draw)
    bars_drawn = 1;
    held_valid = 0;
    return;
  }
  int wider = w - SCREEN_W, taller = h - SCREEN_H, ox = wider >> 1, oy = taller >> 1;
  GbaWideLayer *l = view->layers;
  switch (front_shown) {
  case SA_WIDE_LOGO:
    // the logo's map once across, nothing either side of it
    l[2].x.once = 1;
    break;
  case SA_WIDE_INTRO:
    // Eggman and his hands once, nothing past their pictures (their maps' last 16 columns, and their rows past the
    // pictures, are left over), and the streaks going on down for ever, their first and last columns carried on out
    // to the sides
    l[0].x = (GbaWideAxis){ 1, 1, 0, 240, 0 };
    l[0].y = (GbaWideAxis){ 1, 1, 0, 280, 0 };
    l[1].x = (GbaWideAxis){ 1, 1, 0, 240, 1 };
    l[2].x = (GbaWideAxis){ 1, 1, 0, 240, 0 };
    l[2].y = (GbaWideAxis){ 1, 1, 0, 216, 0 };
    break;
  case SA_WIDE_INTRO_CHARACTERS:
    // each picture once, its edges carried on, and the backdrop's too (its map's last 16 columns are left over)
    l[0].x = (GbaWideAxis){ 1, 0, 0, 0, 1 };
    l[0].y = (GbaWideAxis){ 1, 0, 0, 0, 1 };
    l[1].x = (GbaWideAxis){ 1, 1, 0, 240, 1 };
    l[1].y = (GbaWideAxis){ 1, 0, 0, 0, 1 };
    break;
  default:
    break;
  }

  // the spotlights' windows whole, where the H-blank's copy this frame draws a window's edges from a beam's lines
  u32 src, dest, halfwords;
  if (console_hblank_copy(&src, &dest, &halfwords)) {
    int i, k = line_buffer((uintptr_t)src, &i);
    for (int n = 0; n < 2 && k >= 0; n++) {
      int from = dest == 0x04000040u ? (n == 0 || halfwords == 2) : dest == 0x04000042u ? n == 1 : 0;
      if (!from || !beams[k][n].set) continue;
      beams_drawn[n] = beams[k][n];
      view->win_left[n] = beam_left;
      view->win_right[n] = beam_right;
      view->win_ctx[n] = &beams_drawn[n];
    }
  }

  // the sprites the next frame draws: as far past the original screen as the view shows
  gWideSprites.left = (int16_t)ox;
  gWideSprites.right = (int16_t)(wider - ox);
  gWideSprites.top = (int16_t)oy;
  gWideSprites.bottom = (int16_t)(taller - oy);

  // a sprite that slides in from past the screen's right edge slides in from past the view's instead: faster across
  // the margin, so it reaches the screen's edge when it would, and on from there as it is (engine.js wideView). Its
  // leftmost part, and where that was on the first frame it showed
  static struct { uint32_t sprite; int left, first; } groups[WIDE_FROM_MAX];
  int n_groups = 0;
  for (int i = 0; i < 128 && wide_from_count; i++) {
    if (!gWideSprites.known[i] || gWideSprites.order[i] == 0xFF || !gWideFrontSprites.sprite[i]) continue;
    int f = 0;
    while (f < wide_from_count && wide_from[f].sprite != gWideFrontSprites.sprite[i]) f++;
    if (f == wide_from_count || ((const struct Sprite *)(uintptr_t)wide_from[f].sprite)->graphics.anim != wide_from[f].anim) continue;
    int g = 0;
    while (g < n_groups && groups[g].sprite != wide_from[f].sprite) g++;
    if (g < n_groups && gWideSprites.x[i] >= groups[g].left) continue;
    if (g == n_groups) n_groups++;
    groups[g].sprite = wide_from[f].sprite;
    groups[g].left = gWideSprites.x[i];
    groups[g].first = wide_from[f].from + gWideSprites.x[i] - gWideFrontSprites.sx[i];
  }

  int sc = 0;
  for (int i = 0; i < 128; i++) {
    uint16_t a = gba_oam[i * 4], b = gba_oam[i * 4 + 1], c = gba_oam[i * 4 + 2];
    int affine = a & 0x100;
    if (!affine && (a & 0x200)) continue;
    // what only the view's wider test put in the list, the console doesn't draw
    if (!gWideFrontSprites.shown[i]) gba_oam[i * 4] = (uint16_t)((a & ~0x0300u) | 0x0200u);
    if (!gWideSprites.known[i] || gWideSprites.order[i] == 0xFF) continue;
    int shape_sz = ((a >> 14) * 4) + (b >> 14);
    int sw = OBJ_DIM[shape_sz][0], sh = OBJ_DIM[shape_sz][1];
    if (affine) { int d = (a >> 9) & 1; sw <<= d; sh <<= d; }
    int px = gWideSprites.x[i], py = gWideSprites.y[i];
    for (int g = 0; g < n_groups; g++) {
      if (groups[g].sprite != gWideFrontSprites.sprite[i]) continue;
      int dl = groups[g].left - SCREEN_W, df = groups[g].first - SCREEN_W;
      // (Math.round of a number above 0)
      if (dl > 0 && df > 0) px += (2 * dl * ox + df) / (2 * df);
      break;
    }
    int in_view = px + sw > -ox && px < SCREEN_W + wider - ox && py + sh > -oy && py < SCREEN_H + taller - oy;
    int all_on_screen = px >= 0 && px + sw <= SCREEN_W && py >= 0 && py + sh <= SCREEN_H;
    if (in_view && !all_on_screen && sc < WIDE_SPRITES_MAX) wide_sprites_buf[sc++] = (GbaWideSprite){ a, b, c, px, py };
  }
  view->sprites = wide_sprites_buf;
  view->sprite_count = sc;

  // the act's last picture, while no screen has asked for its own and the console draws what it drew then
  hold_maybe = held_valid && front_shown == SA_WIDE_FRONT && w == held_w && h == held_h;
  if (!hold_maybe) held_valid = 0;
}

static void sa_wide_prepare(GbaWideView *view) {
  // the list as the game left it, put back once the frame is drawn (sa_post_draw)
  for (int i = 0; i < 512; i++) oam_before[i] = gba_oam[i];
  oam_kept = 1;
  rush_mask_sonic();
  // Temporarily hide Sonic's GBA OAM pieces during an active SA2 trick animation
  oam_hide.saved_count = 0;
  if (sa_trick_should_hide_sonic() && gGameStageTask && gStagePlayer.bodySprite) {
    const struct PlayerSprite2 *ps = &gStagePlayer.bodySprite->s;
    uint8_t base = ps->oamBaseIndex;
    int pieces = ps->dimensions ? (int)ps->dimensions->numSubframes : 0;
    if (base < 128 && pieces > 0) {
      if (pieces > 16) pieces = 16;
      if (base + pieces > 128) pieces = 128 - base;
      for (int i = 0; i < pieces; i++) {
        // (the sprite keeps its parts' places as OamMalloc gave them; the list that goes to the console has them here)
        uint8_t idx = gOamMallocCopiedOrder[base + i];
        if (idx >= 128) continue;
        oam_hide.indices[oam_hide.saved_count] = idx;
        oam_hide.attr0[oam_hide.saved_count] = gba_oam[idx * 4];
        oam_hide.saved_count++;
        gba_oam[idx * 4] = (gba_oam[idx * 4] & ~0x0100u) | 0x0200u;
      }
    }
  }

  bg_drawn = bg_shown;
  boost_snap_now();
  gWideSprites.left = gWideSprites.top = gWideSprites.right = gWideSprites.bottom = 0;
  int w, h;
  bars_drawn = hold_maybe = hold_drawn = stage_drawn = 0;
  view_drawn.clipped = 0;
  above_black_n = 0;
  if (!gGameStageTask) view_was_set = 0;
  if (!gGameStageTask && sa_view_size(&w, &h)) {
    sa_wide_front(view, w, h);
    return;
  }
  if (!sa_wide_size(&w, &h)) {
    held_valid = 0;
    view_was_set = 0;
    // the Rush boost's shake moves the level and what is in it, and leaves the HUD and the far background
    rush_shake_view(SCREEN_W, SCREEN_H, 0, 0);
    if (rush_view_dx || rush_view_dy) {
      rush_shake_layers();
      for (int i = 0; i < 128; i++) {
        uint16_t a = gba_oam[i * 4], b = gba_oam[i * 4 + 1];
        if (!(a & 0x100) && (a & 0x200)) continue;
        if (gWideSprites.order[i] != 0xFF && gWideSprites.ui[i] != 0) continue;
        gba_oam[i * 4] = (uint16_t)((a & 0xFF00u) | ((unsigned)((int)(a & 0xFFu) - rush_view_dy) & 0xFFu));
        gba_oam[i * 4 + 1] = (uint16_t)((b & 0xFE00u) | ((unsigned)((int)(b & 0x1FFu) - rush_view_dx) & 0x1FFu));
      }
    }
    return;
  }
  view->w = w;
  view->h = h;
  int wider = view->w - SCREEN_W, taller = view->h - SCREEN_H;

  // where the original screen is in the view: in its middle, or nearer an edge of the view where the view would
  // show past an edge of the act (viewOf in the JavaScript game's camera.js)
  int sx = wider >> 1, sy = taller >> 1, have_map = 0;
  for (int i = 0; i < 4; i++) {
    const struct Background *bg = &gStageBackgrounds[i];
    if (bg->flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
      view->layers[i].tile_at = sa_level_tile_at;
      view->layers[i].tile_ctx = (void *)bg;
      view->layers[i].use_world_scroll = 1;
      view->layers[i].world_scroll_x = bg->scrollX;
      view->layers[i].world_scroll_y = bg->scrollY;
      if (!have_map) {
        // (the view this frame is drawn with, which the next one goes on from)
        wide_view_of(view->w, view->h, bg->scrollX, bg->scrollY, &view_drawn);
        view_was = view_drawn;
        view_was_set = 1;
        sx = bg->scrollX - view_drawn.x;
        sy = bg->scrollY - view_drawn.y;
        have_map = 1;
      }
    } else if (i == 3) {
      view->layers[3].x.once = 0;
      view->layers[3].y.once = 1;
      view->layers[3].y.edge = 1;
      view->layers[3].y.has_box = 1;
      view->layers[3].y.box_from = 0;
      int mh = ((gBgCntRegs[3] >> 14) & 2) ? 512 : 256;
      if (bg->yTiles * 8 >= SCREEN_H && bg->yTiles * 8 < mh) mh = bg->yTiles * 8;
      view->layers[3].y.box_to = mh;
      if (bg_drawn.update) {
        view->layers[3].line_ctx = (void *)bg;
        void (*u)(s32, s32) = bg_drawn.update;
        gba_wide_line_fn by_row = u == StageBgUpdate_Zone3Acts12 ? sa_bg_line_casino
                                : u == StageBgUpdate_Zone2Act1 || u == StageBgUpdate_Zone2Act2 ? sa_bg_line_secret_base : NULL;
        view->layers[3].line_scroll = u == StageBgUpdate_Zone1Acts12 ? sa_bg_line_zone1 : by_row ? by_row : sa_bg_line_hardware;
        // (these maps go round both ways, as the console has them)
        if (by_row) view->layers[3].y.once = view->layers[3].y.edge = view->layers[3].y.has_box = 0;
        if (u == StageBgUpdate_Zone5Acts12) {
          view->layers[3].line_scroll = sa_bg_line_angel_island;
          view->layers[3].x.has_box = 1;
          view->layers[3].x.box_to = bg->xTiles * 8;
          // the clouds over it, background 0, go round across, and are drawn on its screen's lines only: the rest of
          // their map holds other things
          view->layers[0].line_scroll = sa_bg_line_hardware;
          view->layers[0].y.once = view->layers[0].y.has_box = 1;
          view->layers[0].y.box_to = SCREEN_H;
        }
      }
    }
  }
  rush_shake_view(view->w, view->h, sx, sy);
  if (rush_view_dx || rush_view_dy) {
    rush_shake_layers();
    for (int i = 0; i < 4; i++) {
      if (!view->layers[i].use_world_scroll) continue;
      view->layers[i].world_scroll_x += rush_view_dx;
      view->layers[i].world_scroll_y += rush_view_dy;
    }
  }
  view->placed = 1;
  view->sx = sx;
  view->sy = sy;
  int left = sx, right = wider - sx, top = sy, bottom = taller - sy;
  int hud_left = view_drawn.clipped ? view_drawn.clip[0] : 0, hud_top = view_drawn.clipped ? view_drawn.clip[1] : 0;
  int hud_bottom = view_drawn.clipped ? view_drawn.clip[3] : view->h;
  // the sprites and rings the next frame draws: as far past the original screen as the view shows, and a little
  // more for where the camera goes meanwhile
  gWideSprites.left = (int16_t)(left + 8);
  gWideSprites.right = (int16_t)(right + 8);
  gWideSprites.top = (int16_t)(top + 8);
  gWideSprites.bottom = (int16_t)(bottom + 8);

  // the title card is up while its zigzag band is: its parts and the HUD's have priority 0 and their own
  // UI pictures, drawn as text (CreateStageUI: the band 6, its letters 7, the white bar 8, the zone's Japanese name
  // 9, the act 10, the zone's name going by 2; Task_StageHudMain: the HUD's labels 3, the lives' face 1,
  // StageHudDrawCounters: the digits 0)
  int card = 0, bar_first = -1, bar_last = -1, zone_first = -1, zone_count = 0, band_low = -1;
  static uint8_t zone_at[128];
  for (int i = 0; i < 128; i++) {
    uint16_t a = gba_oam[i * 4];
    if ((a & 0x300) == 0x200 || ((gba_oam[i * 4 + 2] >> 10) & 3) != 0) continue;
    int ui = gWideSprites.order[i] == 0xFF ? -1 : gWideSprites.ui[i] - 1;
    if (ui == 6) {
      // (its lowest parts, which nothing of it wraps round the top to reach)
      int y = (int)(a & 0xFFu);
      card = 1;
      if (y < 224 && y > band_low) band_low = y;
    }
    if (ui == 8) { if (bar_first < 0) bar_first = i; bar_last = i; }
    if (ui == 2) { if (zone_first < 0) zone_first = i; zone_at[zone_count++] = (uint8_t)i; }
  }

  // the act's results are up while their band is, with no zigzag: the band has the white bar's picture number and
  // the words going by on it the zone's name's (CreateStageResults: its labels 4, its numbers 0)
  int results = !card && bar_first >= 0;
  // the name's seven letters in turn (the results' words' eight), kept from a frame that has them all for the
  // frames in which it leaves
  static uint16_t zone_cycle[8];
  static int zone_cycle_known;
  int cycle = results ? 8 : 7;
  if (zone_cycle_known != cycle) zone_cycle_known = 0;
  if (!card && !results) zone_cycle_known = 0;
  if (zone_count >= cycle) {
    for (int k = 0; k < cycle; k++) zone_cycle[k] = gba_oam[zone_at[zone_count - cycle + k] * 4 + 2];
    zone_cycle_known = cycle;
  }

  int sc = 0;
  // what of the parts the view adds is on the original screen: each goes in the list right after the entry it
  // repeats, so that it is in front of and behind what that entry is
  static struct { uint8_t after; uint16_t a, b, c; } added[64];
  int n_added = 0;
  int shift_bar = 0, shift_zone = 0;
  // (from the list's last entry to its first, so that what an earlier entry adds is in front of what a later one
  // adds, as the entries themselves are)
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 127; i >= 0; i--) {
      uint16_t a = gba_oam[i * 4], b = gba_oam[i * 4 + 1], c = gba_oam[i * 4 + 2];
      int affine = a & 0x100;
      if (!affine && (a & 0x200)) continue;
      int shape_sz = ((a >> 14) * 4) + (b >> 14);
      int sw = OBJ_DIM[shape_sz][0], sh = OBJ_DIM[shape_sz][1];
      if (affine) { int d = (a >> 9) & 1; sw <<= d; sh <<= d; }
      int rx = (int)(b & 0x1FFu), ry = (int)(a & 0xFFu);
      int order = gWideSprites.order[i], front = ((c >> 10) & 3) == 0;
      int ui = order == 0xFF ? -1 : gWideSprites.ui[i] - 1;
      int is_card = card && front && (ui == 2 || (ui >= 6 && ui <= 10));
      int is_results = results && front && (ui == 2 || ui == 8 || ui == 4 || ui == 0);
      // where it is before the list's 9 and 8 bits wrap it
      int tx, ty;
      if (gWideSprites.known[i] && order != 0xFF) {
        tx = gWideSprites.x[i];
        ty = gWideSprites.y[i];
        // (the card's parts work with their height as a 9-bit signed number: the name drops in from above the
        // screen, from 422 and up)
        if (is_card || is_results) ty = ((ty & 0x1FF) ^ 0x100) - 0x100;
      } else if (is_card) {
        tx = rx >= (ui == 6 ? 256 : ui == 2 || ui == 8 ? 464 : 512) ? rx - 512 : rx;
        ty = ry >= (ui == 7 ? 192 : 224) ? ry - 256 : ry;
      } else {
        tx = rx >= SCREEN_W + 128 ? rx - 512 : rx;
        ty = (ry + sh > 256 || ry >= SCREEN_H + 56) ? ry - 256 : ry;
      }
      if (ui < 0) { tx -= rush_view_dx; ty -= rush_view_dy; }
      if (pass == 0) {
        // how far the white bar and the zone's name still have to slide in, stretched to start from the view's
        // right edge (drawCard in the JavaScript game's renderer.js)
        if (i == bar_first && tx > -16) shift_bar = ((tx + 16) * wider + (SCREEN_W + 16) / 2) / (SCREEN_W + 16);
        if (i == zone_first && tx > 0) shift_zone = (tx * wider + SCREEN_W / 2) / SCREEN_W;
        continue;
      }
      // where it goes in the view, from the original screen's corner
      int fx = tx, fy = ty, copies = 0, step_x = 0, step_y = 0;
      if (is_card) {
        if (ui == 6 || ui == 7) {
          // the band keeps to the view's left edge, and its last part runs down to the view's bottom
          fx = tx - left;
          fy = ty - top;
          if (ui == 6 && ty == band_low) { copies = (taller + sh - 1) / sh; step_y = sh; }
        } else if (ui == 9 || ui == 10) {
          fx = tx + right;
          fy = ty + bottom;
        } else {
          // the bar goes on to the view's right edge with more of itself, the name with its next letters, which
          // come round again every seven
          fx = tx - left + (ui == 8 ? shift_bar : shift_zone);
          fy = ty + bottom;
          if (ui == 8 ? i == bar_last : zone_cycle_known && i == zone_at[zone_count - 1]) {
            copies = (wider + 31) / 32;
            step_x = 32;
          }
        }
      } else if (is_results && (ui == 2 || ui == 8)) {
        // the results' band and the words on it start from the view's left edge and go on to its right one, as
        // the card's bar and name do; all of the results sit as high as on a screen in the view's middle
        // (drawResults in renderer.js)
        fx = tx - left + (ui == 8 ? shift_bar : shift_zone);
        fy = ty - top + (taller >> 1);
        if (ui == 8 ? i == bar_last : zone_cycle_known && i == zone_at[zone_count - 1]) {
          copies = (wider + 31) / 32;
          step_x = 32;
        }
      } else if (front && (ui == 0 || ui == 1 || ui == 3) && ((tx < 96 && ty < 32) || (tx < 48 && ty >= 136))) {
        // the HUD keeps to the view's corners, or in a boss's arena to those of what of it the act shows (drawHud)
        fx = tx + hud_left - left;
        fy = ty < SCREEN_H / 2 ? ty + hud_top - top : ty + hud_bottom - SCREEN_H - top;
      } else if (is_results) {
        // the results' labels and numbers, on a screen in the view's middle
        fx = tx - left + (wider >> 1);
        fy = ty - top + (taller >> 1);
      }
      for (int k = 0; k <= copies; k++) {
        int px = fx + k * step_x, py = fy + k * step_y;
        int in_view = px + sw > -left && px < SCREEN_W + right && py + sh > -top && py < SCREEN_H + bottom;
        int on_screen = px + sw > 0 && px < SCREEN_W && py + sh > 0 && py < SCREEN_H;
        int all_on_screen = px >= 0 && px + sw <= SCREEN_W && py >= 0 && py + sh <= SCREEN_H;
        if (k == 0) {
          // the console draws what of it is on the original screen, from where it now is
          if (on_screen) {
            gba_oam[i * 4] = (uint16_t)((a & 0xFF00u) | ((unsigned)py & 0xFFu));
            gba_oam[i * 4 + 1] = (uint16_t)((b & 0xFE00u) | ((unsigned)px & 0x1FFu));
          } else {
            gba_oam[i * 4] = (uint16_t)((a & ~0x0300u) | 0x0200u);
          }
        }
        uint16_t ka = a, kb = b, kc = c;
        if (k > 0 && ui == 2) {
          // the name's next letter, of its seven that come round again
          int at = 0;
          while (at < cycle && zone_cycle[at] != c) at++;
          if (at == cycle) break;
          kc = zone_cycle[(at + k) % cycle];
        }
        if (k > 0 && on_screen) {
          if (n_added < 64) {
            added[n_added].after = (uint8_t)i;
            added[n_added].a = (uint16_t)((ka & 0xFF00u) | ((unsigned)py & 0xFFu));
            added[n_added].b = (uint16_t)((kb & 0xFE00u) | ((unsigned)px & 0x1FFu));
            added[n_added].c = kc;
            n_added++;
          }
        }
        if (in_view && !all_on_screen && sc < WIDE_SPRITES_MAX) wide_sprites_buf[sc++] = (GbaWideSprite){ ka, kb, kc, px, py };
        if (in_view && front && order != 0xFF && (order < 3 || ui >= 0) && above_black_n < ABOVE_BLACK_MAX)
          above_black[above_black_n++] = (AboveBlack){ (int16_t)(px + left), (int16_t)(py + top), (int16_t)sw, (int16_t)sh };
      }
    }
  }
  if (n_added) {
    // the list again, the entries that show in their order and each one's additions after it (the fourth word of
    // an entry is a rotation's and stays where it is)
    static uint16_t list[128 * 3];
    int n = 0;
    for (int i = 0; i < 128 && n < 128; i++) {
      if ((gba_oam[i * 4] & 0x0300u) != 0x0200u) {
        list[n * 3] = gba_oam[i * 4]; list[n * 3 + 1] = gba_oam[i * 4 + 1]; list[n * 3 + 2] = gba_oam[i * 4 + 2];
        n++;
      }
      for (int k = 0; k < n_added && n < 128; k++) {
        if (added[k].after != i) continue;
        list[n * 3] = added[k].a; list[n * 3 + 1] = added[k].b; list[n * 3 + 2] = added[k].c;
        n++;
      }
    }
    for (int i = 0; i < 128; i++) {
      gba_oam[i * 4] = i < n ? list[i * 3] : 0x0200u;
      gba_oam[i * 4 + 1] = i < n ? list[i * 3 + 1] : 0;
      gba_oam[i * 4 + 2] = i < n ? list[i * 3 + 2] : 0;
    }
  }
  for (int lo = 0, hi = sc - 1; lo < hi; lo++, hi--) {
    GbaWideSprite t = wide_sprites_buf[lo];
    wide_sprites_buf[lo] = wide_sprites_buf[hi];
    wide_sprites_buf[hi] = t;
  }
  view->sprites = wide_sprites_buf;
  view->sprite_count = sc;

  // the next act's first frames, which load it, keep the last act's picture while the console still draws it;
  // otherwise this frame is the one kept for when the act's tasks go (sa_post_draw)
  stage_drawn = 1;
  hold_maybe = hold_before && held_valid && w == held_w && h == held_h;
}

static int sa_on_view_set(int w, int h) {
  (void)w; (void)h;
  return 1;
}

// -----------------------------------------------------------------------------------------------------------------
// Extra 1: Sonic Rush boost (reads act/ac_eff_boost.bac from Sonic Rush NDS slot 1)
#define RUSH_SLOT 1u
#define RUSH_TRAIL_NODES 11
#define RUSH_TRAIL_LEN 10
#define RUSH_TRAIL_HALF ((24 << 8) >> 1)
#define RUSH_OBJ_INV 3898

typedef struct {
  uint16_t a0, a1;
  int w, h;
  uint8_t *pixels;
} BacOam;

typedef struct {
  uint16_t duration;
  int16_t center_x, center_y;
  uint32_t colors[16];
  int oam_count;
  BacOam *oam;
} BacFrame;

typedef struct {
  int frame_count;
  int loop;
  BacFrame *frames;
} BacAnim;

typedef struct { int32_t start_x, start_y, end_x, end_y; } TrailNode;

static int rush_load_tried, rush_art_ok;
static BacAnim rush_aura, rush_burst;

// The boost's state, as the JavaScript game's player has it (player.js rushBoost) and its camera (camera.js
// updateLead), and its effects (rushfx.js): a list of trails, bursts and auras, in the order they started
static int rush_on, rush_slow, rush_cool, rush_held, rush_pressed;
static uint16_t rush_prev_keys;
static int32_t rush_last_x, rush_last_y;
static int rush_has_last;
static int rush_shake = -1;
static int rush_scroll, rush_cam_has;
static int32_t rush_lead_x, rush_lead_y, rush_lead_tx, rush_lead_ty, rush_cam_px, rush_cam_py;
static struct Task *rush_stage;

enum { RFX_TRAIL = 1, RFX_BURST, RFX_AURA };
enum { RTRAIL_INIT = 0, RTRAIL_ACTIVE, RTRAIL_FINISH };
#define RUSH_FX_MAX 8
typedef struct {
  int kind;
  TrailNode nodes[RUSH_TRAIL_NODES];
  int head, count, state;
  int32_t x, y;
  int angle, flip_x, i, remain, frozen, done;
} RushFx;
static RushFx rush_fx[RUSH_FX_MAX];
static int rush_fx_count, rush_fx_has;
static int32_t rush_fx_px, rush_fx_py;
// what a frame shows of them. The picture a step draws is of the step before, as on the console, so the frame drawn
// is the one kept before the last (`rush_drawn`)
typedef struct { RushFx list[RUSH_FX_MAX]; int count, shake; int32_t cam_x, cam_y; } RushShow;
static RushShow rush_made, rush_drawn;

static uint8_t *ds_lz10_unpack(const uint8_t *src, uint32_t src_max, uint32_t *out_len) {
  if (src_max < 4) return NULL;
  uint32_t size = (uint32_t)src[1] | ((uint32_t)src[2] << 8) | ((uint32_t)src[3] << 16);
  if (src[0] != 0x10) {
    uint32_t avail = src_max - 4;
    if (size > avail) size = avail;
    uint8_t *out = (uint8_t *)kit_alloc(size ? size : 1u);
    for (uint32_t i = 0; i < size; i++) out[i] = src[4 + i];
    *out_len = size;
    return out;
  }
  uint8_t *out = (uint8_t *)kit_alloc(size ? size : 1u);
  uint32_t i = 4, o = 0;
  while (o < size && i < src_max) {
    uint8_t flags = src[i++];
    for (int bit = 0x80; bit && o < size; bit >>= 1) {
      if (flags & bit) {
        if (i + 1 >= src_max) { *out_len = o; return out; }
        uint32_t x = ((uint32_t)src[i] << 8) | src[i + 1];
        i += 2;
        uint32_t back = (x & 0xFFFu) + 1u;
        uint32_t cnt = (x >> 12) + 3u;
        for (uint32_t n = 0; n < cnt && o < size; n++, o++) {
          out[o] = (back <= o) ? out[o - back] : 0;
        }
      } else {
        if (i >= src_max) { *out_len = o; return out; }
        out[o++] = src[i++];
      }
    }
  }
  *out_len = size;
  return out;
}

static uint32_t bgr555_to_rgba(uint16_t c) {
  return 0xFF000000u | gba_color555(c);
}

static int decode_bac(const uint8_t *bac, uint32_t bac_len, int anim_id, BacAnim *out) {
  if (bac_len < 24 || bac[0] != 'B' || bac[1] != 'A' || bac[2] != 'C') return 0;
  uint32_t anim_hdr = rd32(bac + 4), seq = rd32(bac + 8), asm_off = rd32(bac + 12);
  uint32_t pal = rd32(bac + 16), pix = rd32(bac + 20);
  if (anim_hdr + 4 + (uint32_t)anim_id * 8 + 4 > bac_len) return 0;
  uint32_t at = rd32(bac + anim_hdr + 4 + (uint32_t)anim_id * 8);

  BacFrame tmp_frames[64];
  uint32_t starts[64];
  int fc = 0;
  uint32_t cur_start = at;
  int16_t cur_cx = 0, cur_cy = 0;
  int cur_oam_n = 0;
  uint16_t cur_a0[16], cur_a1[16];
  uint8_t *cur_parts[16];
  uint32_t cur_part_lens[16];
  int cur_parts_n = 0;
  uint32_t cur_colors[16];
  zero_mem(cur_parts, sizeof cur_parts);
  zero_mem(cur_colors, sizeof cur_colors);

  for (int guard = 0; guard < 256 && seq + at + 4 <= bac_len; guard++) {
    uint16_t id = rd16(bac + seq + at);
    uint16_t size = rd16(bac + seq + at + 2);
    if (size < 4 || seq + at + size > bac_len) return 0;
    uint32_t body = seq + at + 4;
    if (id == 1) {
      if (body + 4 > bac_len) return 0;
      uint32_t f = asm_off + rd32(bac + body);
      if (f + 16 > bac_len) return 0;
      uint16_t count = rd16(bac + f);
      if (count > 16) count = 16;
      cur_cx = rds16(bac + f + 12);
      cur_cy = rds16(bac + f + 14);
      cur_oam_n = count;
      for (int k = 0; k < count && f + 16 + (uint32_t)k * 8 + 4 <= bac_len; k++) {
        cur_a0[k] = rd16(bac + f + 16 + k * 8);
        cur_a1[k] = rd16(bac + f + 18 + k * 8);
      }
    } else if (id == 2) {
      cur_parts_n = 0;
      for (uint32_t k = 0; k + 6 <= (uint32_t)(size - 4) && cur_parts_n < 16; k += 8) {
        uint32_t poff = pix + rd32(bac + body + k);
        if (poff + 4 > bac_len) return 0;
        uint32_t plen = 0;
        cur_parts[cur_parts_n] = ds_lz10_unpack(bac + poff, bac_len - poff, &plen);
        cur_part_lens[cur_parts_n] = plen;
        cur_parts_n++;
      }
    } else if (id == 3) {
      if (body + 4 > bac_len) return 0;
      uint32_t coff = pal + rd32(bac + body);
      if (coff + 4 <= bac_len) {
        uint32_t clen = 0;
        uint8_t *cb = ds_lz10_unpack(bac + coff, bac_len - coff, &clen);
        for (int i = 0; i < 16 && (uint32_t)(i * 2 + 1) < clen; i++) {
          cur_colors[i] = bgr555_to_rgba(rd16(cb + i * 2));
        }
      }
    } else if (id == 0) {
      if (fc < 64 && body + 6 <= bac_len) {
        BacFrame *fr = &tmp_frames[fc];
        starts[fc] = cur_start;
        fr->duration = rd16(bac + body + 4);
        fr->center_x = cur_cx;
        fr->center_y = cur_cy;
        for (int i = 0; i < 16; i++) fr->colors[i] = cur_colors[i];
        fr->oam_count = cur_oam_n;
        fr->oam = (BacOam *)kit_alloc((size_t)(cur_oam_n ? cur_oam_n : 1) * sizeof(BacOam));
        for (int k = 0; k < cur_oam_n; k++) {
          uint16_t a0 = cur_a0[k], a1 = cur_a1[k];
          int shape = ((a0 >> 14) * 4) + (a1 >> 14);
          int ow = OBJ_DIM[shape][0], oh = OBJ_DIM[shape][1];
          fr->oam[k].a0 = a0;
          fr->oam[k].a1 = a1;
          fr->oam[k].w = ow;
          fr->oam[k].h = oh;
          uint8_t *px = (uint8_t *)kit_alloc((size_t)(ow * oh));
          const uint8_t *src = k < cur_parts_n ? cur_parts[k] : NULL;
          uint32_t slen = k < cur_parts_n ? cur_part_lens[k] : 0;
          if (src && slen > 0) {
            for (int y = 0; y < oh; y++) {
              for (int x = 0; x < ow; x++) {
                uint32_t idx = (uint32_t)((((y >> 3) * (ow >> 3) + (x >> 3)) << 5) + ((y & 7) << 2) + ((x & 7) >> 1));
                uint8_t byte = idx < slen ? src[idx] : 0;
                px[y * ow + x] = (x & 1) ? (uint8_t)(byte >> 4) : (uint8_t)(byte & 15);
              }
            }
          }
          fr->oam[k].pixels = px;
        }
        fc++;
        cur_start = at + size;
      }
    } else if (id == 4) {
      if (body + 4 > bac_len || fc == 0) return 0;
      uint32_t target = rd32(bac + body);
      int loop_idx = 0;
      for (int i = 0; i < fc; i++) if (starts[i] == target) { loop_idx = i; break; }
      out->frame_count = fc;
      out->loop = loop_idx;
      out->frames = (BacFrame *)kit_alloc((size_t)fc * sizeof(BacFrame));
      for (int i = 0; i < fc; i++) out->frames[i] = tmp_frames[i];
      return 1;
    } else {
      return 0;
    }
    at += size;
  }
  return 0;
}

static int nds_find_file(uint32_t slot, uint32_t rom_size, const char *const *parts, int count, uint32_t *out_start, uint32_t *out_size) {
  int ok = 1;
  uint32_t fnt = opt_u32(slot, 0x40, &ok);
  uint32_t fat = opt_u32(slot, 0x48, &ok);
  if (!ok || fnt + 8 > rom_size || fat > rom_size) return 0;
  int dir = 0;
  for (int p = 0; p < count; p++) {
    int last = (p == count - 1);
    const char *want = parts[p];
    size_t want_len = 0;
    while (want[want_len]) want_len++;
    uint32_t hdr_off = fnt + (uint32_t)dir * 8u;
    uint32_t at = fnt + opt_u32(slot, hdr_off, &ok);
    uint16_t id = opt_u16(slot, hdr_off + 4u, &ok);
    if (!ok) return 0;
    int found = -1;
    for (;;) {
      uint8_t len = opt_u8(slot, at++, &ok);
      if (!ok || len == 0 || at >= rom_size) break;
      int is_dir = (len & 0x80) != 0;
      uint8_t n = len & 0x7F;
      char name[128];
      if (kit_optional_read(slot, at, (uint8_t *)name, n) != n) return 0;
      at += n;
      if (is_dir) {
        uint16_t sub = opt_u16(slot, at, &ok) & 0x0FFFu;
        at += 2;
        if (!ok) return 0;
        if (!last && n == want_len && mem_eq(name, want, n)) { found = (int)sub; break; }
      } else {
        if (last && n == want_len && mem_eq(name, want, n)) { found = (int)id; break; }
        id++;
      }
    }
    if (found < 0) return 0;
    if (last) {
      uint32_t s = opt_u32(slot, fat + (uint32_t)found * 8u, &ok);
      uint32_t e = opt_u32(slot, fat + (uint32_t)found * 8u + 4u, &ok);
      if (!ok || e <= s || e > rom_size) return 0;
      *out_start = s;
      *out_size = e - s;
      return 1;
    }
    dir = found;
  }
  return 0;
}

static void rush_sound_load(uint32_t rom_size, const uint8_t *hdr);
static int rush_ensure_loaded(void) {
  if (rush_art_ok) return 1;
  if (rush_load_tried) return 0;
  uint32_t rom_size = kit_optional_size(RUSH_SLOT);
  if (rom_size < 0x200) return 0;
  rush_load_tried = 1;
  uint8_t hdr[0x200];
  if (kit_optional_read(RUSH_SLOT, 0, hdr, 0x200) != 0x200) return 0;
  if (rd16(hdr + 0x15C) != 0xCF56) return 0;
  if (!mem_eq(hdr, "SONIC RUSH", 10) || !mem_eq(hdr + 0x0C, "ASC", 3)) return 0;
  uint32_t off = 0, sz = 0;
  static const char *const boost_file[] = { "act", "ac_eff_boost.bac" };
  if (!nds_find_file(RUSH_SLOT, rom_size, boost_file, 2, &off, &sz)) return 0;
  if (sz > 512u * 1024u) return 0;
  uint8_t *bac = (uint8_t *)kit_alloc(sz);
  if (kit_optional_read(RUSH_SLOT, off, bac, sz) != sz) return 0;
  if (!decode_bac(bac, sz, 4, &rush_aura)) return 0;
  if (!decode_bac(bac, sz, 5, &rush_burst)) return 0;
  rush_art_ok = 1;
  rush_sound_load(rom_size, hdr);
  return 1;
}

// Sonic Rush's own boost sound (rush_sound.c, and rush.js): Leaf Storm's sound archive, the stage the boost was checked
// in, and the SDK's sound tables, each found in the copy's ARM7 or ARM9 program by its first values. The game counts
// each time it asks for the sound, and where the sound runs starts it as many times (game_sound_mix); Sonic Advance's
// booster sound plays when the copy's sound isn't there to play.
static volatile uint32_t rush_sound_asked;
static uint32_t rush_sound_played;
static const uint8_t *rush_sdat;
static uint32_t rush_sdat_size;
static uint8_t rush_tab_dbsq[256], rush_tab_sine[33], rush_tab_attack[19], rush_tab_decibel[256];
static volatile int rush_sound_ready, rush_sound_rate;

static int rush_find_table(uint32_t start, uint32_t size, const uint8_t *head, uint32_t head_n, uint32_t step, uint8_t *out, uint32_t out_n) {
  static uint8_t buf[4096 + 16];
  if (size < out_n) return 0;
  for (uint32_t at = 0; at < size; at += 4096) {
    uint32_t n = size - at < sizeof buf ? size - at : (uint32_t)sizeof buf;
    if (kit_optional_read(RUSH_SLOT, start + at, buf, n) != n) return 0;
    for (uint32_t i = 0; i < 4096 && i + head_n <= n; i += step) {
      if (!mem_eq(buf + i, head, head_n) || at + i + out_n > size) continue;
      return kit_optional_read(RUSH_SLOT, start + at + i, out, out_n) == out_n;
    }
  }
  return 0;
}

static void rush_sound_load(uint32_t rom_size, const uint8_t *hdr) {
  static const uint8_t dbsq[] = { 0x2D, 0xFD, 0x2E, 0xFD, 0x2F, 0xFD, 0x75, 0xFD };       // -723, -722, -721, -651
  static const uint8_t sine[] = { 0, 6, 12, 19, 25, 31 };
  static const uint8_t attack[] = { 0, 1, 5, 14, 26, 38, 51, 63 };
  static const uint8_t decibel[] = { 0x2D, 0xFD, 0x5B, 0xFE, 0x97, 0xFE, 0xBB, 0xFE };    // -723, -421, -361, -325
  uint32_t a9 = rd32(hdr + 0x20), a9n = rd32(hdr + 0x2C), a7 = rd32(hdr + 0x30), a7n = rd32(hdr + 0x3C);
  if (a9 > rom_size || a9n > rom_size - a9 || a7 > rom_size || a7n > rom_size - a7) return;
  if (!rush_find_table(a7, a7n, dbsq, sizeof dbsq, 2, rush_tab_dbsq, 256)) return;
  if (!rush_find_table(a7, a7n, sine, sizeof sine, 1, rush_tab_sine, 33)) return;
  if (!rush_find_table(a7, a7n, attack, sizeof attack, 1, rush_tab_attack, 19)) return;
  if (!rush_find_table(a9, a9n, decibel, sizeof decibel, 2, rush_tab_decibel, 256)) return;
  uint32_t off = 0, sz = 0;
  static const char *const sound_file[] = { "snd", "z1s", "sound_data.sdat" };
  if (!nds_find_file(RUSH_SLOT, rom_size, sound_file, 3, &off, &sz)) return;
  if (sz > 2u * 1024u * 1024u) return;
  uint8_t *bytes = (uint8_t *)kit_alloc(sz);
  if (kit_optional_read(RUSH_SLOT, off, bytes, sz) != sz) return;
  rush_sdat = bytes;
  rush_sdat_size = sz;
  rush_sound_ready = 1;
}

/** Where the sound runs: the archive opened for the output's rate, once it is known or when it changes. */
static int rush_sound_opened(int rate) {
  if (!rush_sound_ready) return 0;
  if (rush_sound_rate == rate) return 1;
  RushSoundTables t = { (const int16_t *)(const void *)rush_tab_dbsq, rush_tab_sine, rush_tab_attack, (const int16_t *)(const void *)rush_tab_decibel };
  if (rate <= 0 || !rush_sound_open(rush_sdat, rush_sdat_size, &t, rate)) { rush_sound_ready = 0; return 0; }
  rush_sound_rate = rate;
  return 1;
}

// the output's rate once the sound is made in this program, which on the page it isn't: the audio thread's copy makes it
static volatile int sound_mix_rate;

/** Sonic Rush's sound, then Sonic Advance 2's, added to the console's (the kit's game_sound_mix, and `mix` in
 *  sound/worklet.js). */
void game_sound_mix(float *left, float *right, int count, int rate, double gain) {
  sound_mix_rate = rate;
  if (rush_sound_opened(rate)) {
    for (; rush_sound_played != rush_sound_asked; rush_sound_played++) rush_sound_start(0, 10);   // SE_Superboast (RUSH_BOOST_SE in rush.js)
    rush_sound_render(left, right, count, gain);
  }
  sa2_sound_mix(left, right, count, rate, gain);
}

/** The boost's sound: Sonic Rush's own where the sound runs, once it has opened the archive, or Sonic Advance's booster. */
static void rush_boost_sound(void) {
  if (rush_sound_ready && rush_sound_rate > 0) rush_sound_asked++;
  else m4aSongNumStart(SA_SE_BOOSTER);
}

// FX_SinCosTable_ (4096 steps a turn, 4.12) and FX_Atan2Idx, as rushfx.js has them
static int32_t ds_sin(int idx) {
  idx &= 4095;
  int q = idx & 1023, quad = idx >> 10;
  int32_t v = (quad & 1) ? RUSH_SIN_QUARTER[1024 - q] : RUSH_SIN_QUARTER[q];
  return (quad & 2) ? -v : v;
}
static int32_t ds_cos(int idx) { return ds_sin(idx + 1024); }
static int32_t floor_shift(int32_t v, int n) {
  return v >= 0 ? (v >> n) : -(((-v) + (1 << n) - 1) >> n);
}
static int64_t floor_shift64(int64_t v, int n) {
  return v >= 0 ? (v >> n) : -(((-v) + ((int64_t)1 << n) - 1) >> n);
}
// FX_Div of two positive values below 2^20: a / b in 4.12, rounded to nearest
static uint32_t rush_fx_div(uint32_t a, uint32_t b) {
  return (uint32_t)(((((uint64_t)a << 32) / b) + 0x80000u) >> 20);
}
// FX_Atan2Idx(y, x): the angle of (x, y), 65536 steps a turn, from the octant and the table
static int rush_atan2(int32_t y, int32_t x) {
  int32_t small, big, base;
  int add;
  if (y > 0) {
    if (x > 0) {
      if (x > y) { small = y; big = x; base = 0; add = 1; }
      else if (x < y) { small = x; big = y; base = 0x4000; add = 0; }
      else return 0x2000;
    } else if (x < 0) {
      x = -x;
      if (x < y) { small = x; big = y; base = 0x4000; add = 1; }
      else if (x > y) { small = y; big = x; base = 0x8000; add = 0; }
      else return 0x6000;
    } else return 0x4000;
  } else if (y < 0) {
    int32_t ny = -y;
    if (x < 0) {
      x = -x;
      if (x > ny) { small = ny; big = x; base = -0x8000; add = 1; }
      else if (x < ny) { small = x; big = ny; base = -0x4000; add = 0; }
      else return 0xA000;
    } else if (x > 0) {
      if (x < ny) { small = x; big = ny; base = -0x4000; add = 1; }
      else if (x > ny) { small = ny; big = x; base = 0; add = 0; }
      else return 0xE000;
    } else return 0xC000;
  } else return x >= 0 ? 0 : 0x8000;
  if (big == 0) return 0;
  int t = RUSH_ATAN[rush_fx_div((uint32_t)small, (uint32_t)big) >> 5];
  return (add ? base + t : base - t) & 0xFFFF;
}

// Sonic's angle as the effects read it: the one his sprite is turned by, walking or off a bounce block
static int rush_angle_of(const struct StagePlayer *p) {
  return ((s8)p->unk40 == 4 || (s8)p->unk40 == 23) ? (int)(p->unk14 & 0xFFu) : 0;
}

// RecordPlayerTrailBuffer: the node's two ends, half the ribbon's height either side of him across the way he goes;
// in the air the way he moved turns it further
static void rush_record_node(TrailNode *n, int32_t x, int32_t y, int32_t px, int32_t py, const struct StagePlayer *p) {
  int32_t turn = (p->moveState & 2) ? rush_atan2(floor_shift(y - py, 8), floor_shift(x - px, 8)) : 0;
  int idx = (((rush_angle_of(p) << 8) + turn) & 0xFFFF) >> 4;
  int32_t s = ds_sin(idx), c = ds_cos(idx);
  n->start_x = x + floor_shift(RUSH_TRAIL_HALF * s, 12);
  n->start_y = y + floor_shift(-RUSH_TRAIL_HALF * c, 12);
  n->end_x = x + floor_shift(-RUSH_TRAIL_HALF * s, 12);
  n->end_y = y + floor_shift(RUSH_TRAIL_HALF * c, 12);
}

// Sprite__Animate stepping one frame: a frame shows for its length, then the next; past the last one an animation
// that loops goes back to its loop frame and one that doesn't stops there
static void rush_advance(RushFx *e, const BacAnim *anim, int loops) {
  if (e->frozen || anim->frame_count <= 0) return;
  if (e->remain > 0) {
    if (--e->remain > 0) return;
    if (e->i == anim->frame_count - 1) {
      if (!loops) { e->frozen = 1; return; }
      e->i = anim->loop;
    } else e->i++;
  }
  e->remain = anim->frames[e->i].duration;
}

static RushFx *rush_fx_push(int kind) {
  if (rush_fx_count >= RUSH_FX_MAX) return NULL;
  RushFx *e = &rush_fx[rush_fx_count++];
  zero_mem(e, sizeof *e);
  e->kind = kind;
  return e;
}

// the boost's start (startRushFx): a new trail, the burst where he is and the aura on him, in that order, each after
// whatever is still running
static void rush_fx_start(const struct StagePlayer *p) {
  int32_t x = p->x, y = p->y;
  RushFx *e = rush_fx_push(RFX_TRAIL);
  if (e) {
    for (int i = 0; i < RUSH_TRAIL_NODES; i++) {
      e->nodes[i].start_x = e->nodes[i].end_x = x;
      e->nodes[i].start_y = e->nodes[i].end_y = y;
    }
    rush_record_node(&e->nodes[0], x, y, rush_fx_has ? rush_fx_px : x, rush_fx_has ? rush_fx_py : y, p);
    e->state = RTRAIL_INIT;
  }
  if ((e = rush_fx_push(RFX_BURST)) != NULL) { e->x = x; e->y = y; e->angle = rush_angle_of(p); e->flip_x = !(p->moveState & 1); }
  if ((e = rush_fx_push(RFX_AURA)) != NULL) { e->x = x; e->y = y; e->angle = rush_angle_of(p); }
}

// one frame of the effects, after Sonic's (stepRushFx): each runs its state in the order it started
static void rush_fx_step(const struct StagePlayer *p) {
  int32_t x = p->x, y = p->y, px = rush_fx_has ? rush_fx_px : x, py = rush_fx_has ? rush_fx_py : y;
  int kept = 0;
  for (int k = 0; k < rush_fx_count; k++) {
    RushFx *e = &rush_fx[k];
    int keep = 1;
    if (e->kind == RFX_TRAIL) {
      int push = 0;
      if (e->state == RTRAIL_INIT) {
        if (!rush_on) e->state = RTRAIL_FINISH;
        else { push = 1; if (e->count + 1 >= RUSH_TRAIL_LEN) e->state = RTRAIL_ACTIVE; }
      } else if (e->state == RTRAIL_ACTIVE) {
        push = 2;
        if (!rush_on) e->state = RTRAIL_FINISH;
      } else if (rush_on) keep = 0;   // a new boost's trail takes over
      else push = 3;
      if (push) {
        e->head = (e->head + 1) % RUSH_TRAIL_NODES;
        rush_record_node(&e->nodes[e->head], x, y, px, py, p);
        if (push == 1) e->count++;
        if (push == 3) keep = --e->count > 0;
      }
    } else if (e->kind == RFX_BURST) {
      if (e->done) keep = 0;   // its animation ended last frame
      else { rush_advance(e, &rush_burst, 0); e->done = e->frozen; }
    } else if (!rush_on) keep = 0;
    else {
      // the aura follows him and turns the way he moved this frame; it goes when the boost does
      e->x = x; e->y = y;
      int32_t mx = x - px, my = y - py;
      e->angle = mx == 0 && my == 0 ? rush_angle_of(p) : rush_atan2(my, mx) >> 8;
      if (e->angle == 0 && rush_angle_of(p) == 0 && (p->moveState & 1)) e->angle = 0x80;
      rush_advance(e, &rush_aura, 1);
    }
    if (keep) { if (kept != k) rush_fx[kept] = *e; kept++; }
  }
  rush_fx_count = kept;
  rush_fx_px = x; rush_fx_py = y; rush_fx_has = 1;
}

// whether the boost can run: its setting on, with the player's Sonic Rush read, for Sonic by himself outside a demo
static int rush_setting(const struct StagePlayer *p) {
  return extras_initialized && extra_on[EXTRA_RUSH_BOOST] && gGameStageTask && gGameMode <= 1 && p == &gStagePlayer &&
         p->character == 0 && !(gStageFlags & 0x40) && rush_ensure_loaded();
}

static void rush_stop(void) { rush_on = 0; rush_cool = 8; }

// Sonic Rush's ObjSpdUpSet and ObjSpdDownSet on 8.8 speeds: add, capped only on the side it adds toward; slow down
// toward 0 without crossing it
static int32_t rush_spd_up(int32_t v, int32_t a, int32_t max) {
  v += a;
  if (a >= 0) return v < max ? v : max;
  return v > -max ? v : -max;
}
static int32_t rush_spd_down(int32_t v, int32_t d) {
  if (v > 0) return v - d > 0 ? v - d : 0;
  return v + d < 0 ? v + d : 0;
}
// the boost's acceleration, tapering off above jogging speed until 8/256 of it is left at the top speed
static int32_t rush_accel(int32_t speed, int32_t top) {
  int32_t a = speed < 0 ? -speed : speed;
  if (a <= 691) return 0x30;
  int32_t s = ((a - 691) * 0x100) / (top - 691);
  if (s > 0x100) s = 0x100;
  return 0x30 - ((0x30 * ((s * 0xF800) >> 16)) >> 8);
}
// left or right held: right wins when both are, as in Rush
static int rush_dir(const struct StagePlayer *p) { return (p->unk38 & 0x10) ? 1 : (p->unk38 & 0x20) ? -1 : 0; }
static void rush_face(struct StagePlayer *p, int dir) {
  if (dir < 0) p->moveState |= 1;
  else p->moveState &= ~1u;
}

// Sonic Rush's boost, before the player moves (rushBoost): it starts on a press, on the ground, and lasts while the
// button is held, until he has moved less than 6 px a frame on the ground for more than 8 frames, or is knocked out
// of it. Then the next one can't start for 8 frames.
void sa_rush_state(struct StagePlayer *p) {
  if (p != &gStagePlayer) return;
  int pressed = rush_pressed;
  rush_pressed = 0;
  if (!rush_setting(p)) { if (rush_on) rush_stop(); return; }
  int32_t dx = p->x - rush_last_x, dy = p->y - rush_last_y;
  int32_t moved = rush_has_last ? (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) : 0;
  rush_last_x = p->x; rush_last_y = p->y; rush_has_last = 1;
  u32 ms = p->moveState;
  if (!rush_on) {
    // on the ground, his own, standing up and with nothing else going (canBoost)
    int can = !(ms & (2 | 0x80 | 0x400000 | 0x200000 | 4 | 0x1000000 | 0x400)) && (s8)p->unk3E == 0 && (s8)p->unk40 != 15;
    if (pressed && rush_cool == 0 && can) {
      // he turns to the held direction and runs at least 12 px a frame that way, with a screen shake and the
      // camera falling behind (startBoost, game.js boosted)
      int held = p->unk38 & 0x30;
      if (held == 0x10) rush_face(p, 1);
      else if (held == 0x20) rush_face(p, -1);
      rush_on = 1;
      rush_slow = 0;
      int32_t g = p->speedGroundX < 0 ? -p->speedGroundX : p->speedGroundX;
      if (g < 0xC00) g = 0xC00;
      p->speedGroundX = (s16)((p->moveState & 1) ? -g : g);
      p->moveState &= ~0x20u;
      if (!(p->moveState & 0x8000)) p->unk40 = 4;
      rush_fx_start(p);
      // Sonic Rush's own boost sound, on that game's sound engine (game.js boosted)
      rush_boost_sound();
      rush_shake = 0;
      rush_scroll = 8;
    }
  } else {
    int slow = 0;
    if (!(ms & 2)) {
      if (moved >= 0x600) rush_slow = 0;
      else if (++rush_slow > 8) slow = 1;
    }
    if (slow || !rush_held || (ms & (0x80 | 0x400000)) || (s8)p->unk40 == 15) rush_stop();
  }
  if (rush_cool > 0) rush_cool--;
  // Boost Mode's afterimages run while he boosts too
  if (rush_on && boost_setting(p)) boost_fx_on = 1;
}

// boosting on the ground, in place of his own walk (groundStep's boost branch and boostWalkStep): 0 when he isn't
// boosting, 2 when he jumped, 1 when he goes on to move along the ground. B does nothing. A held direction turns
// him, brakes against his motion and accelerates up to the top speed, which slopes raise; none keeps him under the
// top speed and slows him on floors within 45 degrees of level.
int sa_rush_ground(struct StagePlayer *p) {
  if (p != &gStagePlayer || !rush_on) return 0;
  // (the jump is the twin named PlayerCheckCrouchOrRoll)
  if (PlayerCheckCrouchOrRoll(p) != 0) return 2;
  PlayerApplySlopeForce(p);
  int dir = rush_dir(p);
  int32_t bonus = (0x200 * (gSineTable[p->unk14 * 4] >> 6)) >> 8;
  int32_t top = 0xC00 + (bonus > 0 ? bonus : 0), g = p->speedGroundX;
  if (!dir) {
    if (g > top) g = top;
    if (g < -top) g = -top;
    if (((p->unk14 + 0x20) & 0xFF) <= 0x40) g = rush_spd_down(g, 0x50);
  } else {
    int32_t acc = rush_accel(g, top);
    rush_face(p, dir);
    if (g * dir < 0) g = rush_spd_down(g, 0x50);
    g = rush_spd_up(g, acc * dir, top);
  }
  p->speedGroundX = (s16)g;
  if (!(p->moveState & 0x8000)) p->unk40 = 4;
  PlayerLookUpDown(p);
  g = p->speedGroundX;
  u8 rot = p->unk14;
  p->speedAirX = (g * (gSineTable[rot * 4 + 256] >> 6)) >> 8;
  p->speedAirY = (g * (gSineTable[rot * 4] >> 6)) >> 8;
  PlayerWallCollision(p);
  return 1;
}

// boosting in the air, in place of his own steering and the air's drag (rushAir): the same, braking twice as hard,
// and without a direction he slows down; the braking is a quarter as strong while he is tilted
int sa_rush_air(struct StagePlayer *p) {
  if (p != &gStagePlayer || !rush_on) return 0;
  int dir = rush_dir(p);
  int32_t top = 0xC00, v = p->speedAirX, dec = 0x50;
  if (((p->unk14 + 0x20) & 0xC0) || p->unk14 == 0xE0) dec >>= 2;
  if (!dir) {
    if (v > top) v = top;
    if (v < -top) v = -top;
    v = rush_spd_down(v, dec);
  } else {
    int32_t acc = rush_accel(v, top);
    if ((s8)p->unk40 != 23) rush_face(p, dir);
    if (v * dir < 0) v = rush_spd_down(v, dec * 2);
    v = rush_spd_up(v, acc * dir, top);
  }
  p->speedAirX = (s16)v;
  return 1;
}

/** Whether nothing hurts him, as while he boosts (hurt). */
int sa_rush_protects(struct StagePlayer *p) { return p == &gStagePlayer && rush_on; }

/** Whether the boost's attack box, 32 px each way round him, is on a sprite's first box at a place (overlap). */
int sa_rush_box(struct Sprite *s, s32 x, s32 y, struct StagePlayer *p) {
  if (p != &gStagePlayer || !rush_on || (p->moveState & 0x80) || s->hitboxes[0].index == -1) return 0;
  int l0 = x + s->hitboxes[0].left, r0 = x + s->hitboxes[0].right, t0 = y + s->hitboxes[0].top, b0 = y + s->hitboxes[0].bottom;
  int px = p->x >> 8, py = p->y >> 8;
  int l1 = px - 32, r1 = px + 32, t1 = py - 32, b1 = py + 32;
  return ((l0 <= l1 && r0 >= l1) || (l0 >= l1 && r1 >= l0)) && ((t0 <= t1 && b0 >= t1) || (t0 >= t1 && b1 >= t0));
}

/** The screen shakes from its start again, as on each thing the boost breaks (game.js shake). */
void sa_rush_shake(void) { rush_shake = 0; }
/** The same when something breaks while he boosts, whatever of his broke it. */
void sa_rush_broke(struct StagePlayer *p) { if (p == &gStagePlayer && rush_on) rush_shake = 0; }

/** The camera's task, each frame: the shake goes on a frame, for its 8. */
void sa_rush_camera_tick(void) {
  if (rush_shake >= 0 && ++rush_shake >= 8) rush_shake = -1;
}

// Rush's camera lead, while boosting (updateLead): for the delay after the start the target grows with each frame's
// movement, so the view falls behind him, eased by 1/4; then it is 16 times his last frame's movement ahead (8 times
// vertically, each ignored while small), eased by 1/16. Once the boost is over it eases back to 0.
static int32_t rush_ease(int32_t lead, int32_t target, int shift) {
  int32_t d = (target - lead) >> shift;
  return d == 0 && target == 0 ? 0 : lead + d;
}
void sa_rush_lead(struct StagePlayer *p) {
  int32_t mx = rush_cam_has ? p->x - rush_cam_px : 0, my = rush_cam_has ? p->y - rush_cam_py : 0;
  rush_cam_px = p->x; rush_cam_py = p->y; rush_cam_has = 1;
  if (!rush_on && !rush_scroll && !rush_lead_x && !rush_lead_y) return;
  int32_t tx = 0, ty = 0;
  int shift = 4;
  if (rush_scroll > 0) {
    rush_scroll--;
    tx = rush_lead_tx + 16 * mx; ty = rush_lead_ty + 16 * my; shift = 2;
  } else if (rush_on) {
    tx = -16 * mx; ty = -8 * my;
    if ((tx < 0 ? -tx : tx) < 0x1000) tx = 0;
    if ((ty < 0 ? -ty : ty) < 0x2800) ty = 0;
  }
  rush_lead_tx = tx < -0x5800 ? -0x5800 : tx > 0x5800 ? 0x5800 : tx;
  rush_lead_ty = ty < -0x4800 ? -0x4800 : ty > 0x1600 ? 0x1600 : ty;
  rush_lead_x = rush_ease(rush_lead_x, rush_lead_tx, shift);
  rush_lead_y = rush_ease(rush_lead_y, rush_lead_ty, shift);
}
/** How far off the target's centre the lead shows Sonic, in pixels. */
int sa_rush_lead_x(void) { return rush_lead_x >> 8; }
int sa_rush_lead_y(void) { return rush_lead_y >> 8; }
/** With a lead the camera keeps to its target sideways, as Rush's does, without a dead zone or a speed limit. */
int sa_rush_follows(void) { return rush_on || rush_lead_x || rush_scroll; }

// after the frame's tasks: the effects go on a frame, and what the frame shows of them is kept for the pictures
static void rush_step(struct StagePlayer *p) {
  rush_drawn = rush_made;
  rush_made.count = 0;
  rush_made.shake = -1;
  if (rush_stage != gGameStageTask || !gGameStageTask || gGameMode > 1) {
    // an act started, or started again
    rush_stage = gGameStageTask;
    rush_on = 0; rush_cool = 0; rush_slow = 0; rush_has_last = 0;
    rush_shake = -1; rush_scroll = 0; rush_cam_has = 0;
    rush_lead_x = rush_lead_y = rush_lead_tx = rush_lead_ty = 0;
    rush_fx_count = 0; rush_fx_has = 0;
    if (!gGameStageTask || gGameMode > 1) return;
  }
  if ((p->moveState & 0x80) && rush_on) rush_stop();
  if (rush_art_ok && (rush_setting(p) || rush_fx_count > 0)) rush_fx_step(p);
  rush_made.count = rush_fx_count;
  for (int i = 0; i < rush_fx_count; i++) rush_made.list[i] = rush_fx[i];
  rush_made.shake = rush_shake;
  rush_made.cam_x = gStageCamera.x;
  rush_made.cam_y = gStageCamera.y;
}

// ---- the Nintendo DS's drawing (the JavaScript game's dsdraw.js, after melonDS's software renderers)

// the 3D engine's slope along an edge, for the left (side 0) or right (side 1) one
typedef struct { int x0, y0, xmin, xmax, neg, y; int32_t inc; int64_t dx; } DsSlope;
static void ds_slope(DsSlope *s, int x0, int x1, int y0, int y1, int y, int side) {
  int neg = 0;
  if (x1 > x0) { s->xmin = x0; s->xmax = x1 - 1; }
  else if (x1 < x0) { s->xmin = x1; s->xmax = x0 - 1; neg = 1; }
  else { s->xmin = x0; s->xmax = x0; }
  int xlen = s->xmax + 1 - s->xmin, ylen = y1 - y0;
  int32_t inc;
  if (ylen == 0) inc = 0;
  else if (ylen == xlen && xlen != 1) inc = 0x40000;
  else { inc = (x1 - x0) * (0x40000 / ylen); if (inc < 0) inc = -inc; }
  int x_major = inc > 0x40000;
  int64_t dx;
  if (side) dx = x_major ? (neg ? 0x60000 : inc - 0x20000) : inc != 0 ? (neg ? 0x40000 : 0) : 0;
  else dx = x_major ? (neg ? inc - 0x20000 + 0x40000 : 0x20000) : inc != 0 ? (neg ? 0x40000 : 0) : 0;
  dx += (int64_t)(y - y0) * inc;
  s->x0 = x0; s->y0 = y0; s->neg = neg; s->inc = inc; s->dx = dx; s->y = y;
}
static int ds_x_at(const DsSlope *s, int y) {
  int d = (int)floor_shift64(s->dx + (int64_t)(y - s->y) * s->inc, 18);
  int x = s->neg ? s->x0 - d : s->x0 + d;
  return x < s->xmin ? s->xmin : x > s->xmax ? s->xmax : x;
}

typedef struct { int v[3][2]; int alpha, vtop, vbot, ytop, ybot, facing, key; } DsTri;
// a triangle's set-up (the bounds, which way it faces, as GPU3D.cpp's SubmitPolygon works them out)
static void ds_triangle(DsTri *t, const int *a, const int *b, const int *c, int alpha) {
  t->v[0][0] = a[0]; t->v[0][1] = a[1]; t->v[1][0] = b[0]; t->v[1][1] = b[1]; t->v[2][0] = c[0]; t->v[2][1] = c[1];
  int vtop = 0, vbot = 0, ytop = 0x7FFFFFFF, ybot = 0, xbot = 0;
  for (int i = 0; i < 3; i++) {
    int x = t->v[i][0], y = t->v[i][1];
    if (y < ytop) { ytop = y; vtop = i; }
    if (y > ybot || (y == ybot && x > xbot)) { xbot = x; ybot = y; vbot = i; }
  }
  t->alpha = alpha; t->vtop = vtop; t->vbot = vbot; t->ytop = ytop; t->ybot = ybot;
  t->facing = (a[0] - b[0]) * (c[1] - b[1]) - (a[1] - b[1]) * (c[0] - b[0]) >= 0;
  t->key = ybot * 1024 + (ytop > 0 ? ytop : 0);
}

static void ds_span(uint8_t *buf, int W, int y, int xs, int xe, int alpha, int *any) {
  if (xs > xe) { int t = xs; xs = xe; xe = t; }
  if (xs < 0) xs = 0;
  if (xe > W - 1) xe = W - 1;
  for (int x = xs; x <= xe; x++) {
    if (buf[y * W + x]) continue;
    buf[y * W + x] = (uint8_t)(alpha + 1);
    *any = 1;
  }
}

// the triangles into `buf` (W x H, 0 where none, else the alpha + 1): sorted by their bottom then top line, and a
// pixel taken by the first one only
static int ds_rasterize(DsTri *polys, int n, int W, int H, uint8_t *buf) {
  int any = 0;
  for (int i = 1; i < n; i++) {
    DsTri t = polys[i];
    int j = i - 1;
    while (j >= 0 && polys[j].key > t.key) { polys[j + 1] = polys[j]; j--; }
    polys[j + 1] = t;
  }
  for (int k = 0; k < n; k++) {
    const DsTri *p = &polys[k];
    const int (*v)[2] = p->v;
    if (p->ybot <= 0 && p->ytop != p->ybot) continue;
    if (p->ytop >= H || p->ybot < 0) continue;
    if (p->ytop == p->ybot) {
      // a flat one: one line from its leftmost vertex to its rightmost
      int l = 0, r = 0;
      for (int i = 1; i < 3; i++) {
        if (v[i][0] < v[l][0]) l = i;
        if (v[i][0] > v[r][0]) r = i;
      }
      if (p->ytop >= 0) {
        int xs = v[l][0], xe = v[r][0];
        if (xs != xe && xe != 0) xe--;   // a right edge with no slope is pushed a pixel left
        ds_span(buf, W, p->ytop, xs, xe, p->alpha, &any);
      }
      continue;
    }
    // the left edge goes from the top vertex the way the polygon faces, the right edge the other way
    int dl = p->facing ? 1 : -1;
    int curL = p->vtop, nextL = (curL + dl + 3) % 3, curR = p->vtop, nextR = (curR - dl + 3) % 3;
    DsSlope L, R;
    int first = p->ytop > 0 ? p->ytop : 0;
    for (int y = first; y < p->ybot && y < H; y++) {
      if (y == first || (y >= v[nextL][1] && curL != p->vbot)) {
        while (y >= v[nextL][1] && curL != p->vbot) { curL = nextL; nextL = (curL + dl + 3) % 3; }
        ds_slope(&L, v[curL][0], v[nextL][0], v[curL][1], v[nextL][1], y, 0);
      }
      if (y == first || (y >= v[nextR][1] && curR != p->vbot)) {
        while (y >= v[nextR][1] && curR != p->vbot) { curR = nextR; nextR = (curR - dl + 3) % 3; }
        ds_slope(&R, v[curR][0], v[nextR][0], v[curR][1], v[nextR][1], y, 1);
      }
      int xs = ds_x_at(&L, y), xe = ds_x_at(&R, y);
      if (R.inc == 0 && (L.inc != 0 || xs != xe) && xe != 0) xe--;
      ds_span(buf, W, y, xs, xe, p->alpha, &any);
    }
  }
  return any;
}

// the ARM's division routine as Rush calls it: truncated, and a division by 0 gives the dividend back
static int rush_div(int a, int b) { return b == 0 ? a : a / b; }

// the trail's polygons a frame shows (rushTrailStrips), in the order it sends them: for each segment from the newest
// node back, a triangle strip of its two nodes' ends in screen pixels, and its alpha (of 31)
static int rush_trail_tris(const RushShow *show, int cx, int cy, DsTri *out, int max) {
  int n_out = 0;
  for (int k = 0; k < show->count; k++) {
    const RushFx *e = &show->list[k];
    if (e->kind != RFX_TRAIL) continue;
    int n = e->count, peak = rush_div(n * 3, 10);
    for (int s = 0; s < n && n_out + 2 <= max; s++) {
      int alpha = s > peak ? 18 - rush_div((18 - 1) * (s - peak), n - peak) : 6 - rush_div(s * (6 - 18), peak);
      const TrailNode *cur = &e->nodes[(((e->head - s) % RUSH_TRAIL_NODES) + RUSH_TRAIL_NODES) % RUSH_TRAIL_NODES];
      const TrailNode *next = &e->nodes[(((e->head - s - 1) % RUSH_TRAIL_NODES) + RUSH_TRAIL_NODES) % RUSH_TRAIL_NODES];
      int a[2] = { floor_shift(cur->start_x, 8) - cx, floor_shift(cur->start_y, 8) - cy };
      int b[2] = { floor_shift(cur->end_x, 8) - cx, floor_shift(cur->end_y, 8) - cy };
      int c[2] = { floor_shift(next->start_x, 8) - cx, floor_shift(next->start_y, 8) - cy };
      int d[2] = { floor_shift(next->end_x, 8) - cx, floor_shift(next->end_y, 8) - cy };
      ds_triangle(&out[n_out++], a, b, c, alpha & 0x1F);
      ds_triangle(&out[n_out++], c, b, d, alpha & 0x1F);
    }
  }
  return n_out;
}

// an OAM entry one draw of a sprite effect writes: its screen box, its size, its pixels and colours, and for a
// turned one the 8.8 matrix
typedef struct { int x, y, box_w, box_h, w, h, flip_x, flip_y, turned; int m[4]; const uint8_t *pixels; const uint32_t *colors; } RushObj;
#define RUSH_OBJ_MAX 96

// FUN_02032480's matrices for one flip: its rotation scaled by +-k (x then y), MTX_ScaleApply22
static void rush_scaled(int angle, int32_t sx, int32_t sy, int32_t *m) {
  int i = angle << 4;
  int32_t c = ds_cos(i), s = ds_sin(i);
  m[0] = floor_shift(c * sx, 12); m[1] = floor_shift(s * sx, 12); m[2] = floor_shift(-s * sy, 12); m[3] = floor_shift(c * sy, 12);
}

// the OAM entries one draw of a frame writes (entries): with an angle, through the rotation hardware in a
// double-size box, turned around the effect's position; without one, placed as they are, flipped around it
static int rush_entries(const BacFrame *frame, int32_t ex, int32_t ey, int angle, int flip_x, int flip_y, int cx, int cy, RushObj *out, int n, int max) {
  int px = floor_shift(ex, 8) - cx, py = floor_shift(ey, 8) - cy;
  int fcx = frame->center_x, fcy = frame->center_y, flip = (flip_x ? 0x1000 : 0) | (flip_y ? 0x2000 : 0);
  for (int k = 0; k < frame->oam_count && n < max; k++) {
    const BacOam *o = &frame->oam[k];
    int w = o->w, h = o->h, f = (flip ^ o->a1) & 0x3000;
    int fx = (f & 0x1000) != 0, fy = (f & 0x2000) != 0;
    int lx = o->a1 & 0x1FF, ly = o->a0 & 0xFF;
    RushObj *e = &out[n++];
    e->w = w; e->h = h; e->pixels = o->pixels; e->colors = frame->colors;
    if (angle == 0) {
      e->x = fx ? px + fcx - lx - w : lx + px - fcx;
      e->y = fy ? py + fcy - ly - h : ly + py - fcy;
      e->box_w = w; e->box_h = h; e->flip_x = fx; e->flip_y = fy; e->turned = 0;
      continue;
    }
    int32_t sx = fx ? -1 : 1, sy = fy ? -1 : 1, m[4];
    rush_scaled(angle, sx * 0x1000, sy * 0x1000, m);
    int64_t X = (int64_t)(lx - fcx + (w >> 1)) * 4096, Y = (int64_t)(ly - fcy + (h >> 1)) * 4096;
    int64_t sxp = (int64_t)px * 4096 - w * 0x800 + floor_shift64(m[0] * X + 0x800, 12) + floor_shift64(m[2] * Y + 0x800, 12) - w * 0x800;
    int64_t syp = (int64_t)py * 4096 - h * 0x800 + floor_shift64(m[1] * X + 0x800, 12) + floor_shift64(m[3] * Y + 0x800, 12) - h * 0x800;
    rush_scaled(angle, sx * RUSH_OBJ_INV, sy * RUSH_OBJ_INV, m);
    for (int i = 0; i < 4; i++) e->m[i] = m[i] >> 4;
    e->x = (int)floor_shift64(sxp, 12); e->y = (int)floor_shift64(syp, 12);
    e->box_w = w * 2; e->box_h = h * 2; e->flip_x = e->flip_y = 0; e->turned = 1;
  }
  return n;
}

// The sprites of the frame being drawn that the effects go behind or round, in the original screen's places with a
// margin round it: 1 where Sonic's sprite has a pixel, who stands between the trail and the sprite effects, and 2
// where a sprite of his priority before him in the list has one, which is in front of him (the frame's own record
// of priorities tells the nearer ones)
#define RUSH_MASK_PAD 64
#define RUSH_MASK_W (SCREEN_W + 2 * RUSH_MASK_PAD)
#define RUSH_MASK_H (SCREEN_H + 2 * RUSH_MASK_PAD)
static uint8_t rush_mask[RUSH_MASK_W * RUSH_MASK_H];
static int rush_mask_on, rush_sonic_prio = 1;
static int boost_obj_texel(uint16_t a0, uint16_t a2, int ow, int px, int py);
static void rush_mask_entry(int idx, int value, int cx, int cy, int near) {
  uint16_t a0 = gba_oam[idx * 4], a1 = gba_oam[idx * 4 + 1], a2 = gba_oam[idx * 4 + 2];
  int affine = (a0 & 0x100) != 0;
  if (!affine && (a0 & 0x200)) return;
  if ((a0 & 0x0C00) == 0x0800) return;   // a window's shape shows nothing
  int shape = ((a0 >> 14) * 4) + (a1 >> 14);
  int ow = OBJ_DIM[shape][0], oh = OBJ_DIM[shape][1], bw = ow, bh = oh;
  if (affine && (a0 & 0x200)) { bw *= 2; bh *= 2; }
  int x = a1 & 0x1FF, y = a0 & 0xFF;
  if (near) {
    // a place wraps every 512 across and 256 down: the one nearest Sonic is his
    while (x - cx > 256) x -= 512;
    while (x - cx < -256) x += 512;
    while (y - cy > 128) y -= 256;
    while (y - cy < -128) y += 256;
  } else {
    if (x >= SCREEN_W + 128) x -= 512;
    if (y + bh > 256 || y >= SCREEN_H + 56) y -= 256;
  }
  int g = (a1 >> 9) & 31;
  int pa = (int16_t)gba_oam[g * 16 + 3], pb = (int16_t)gba_oam[g * 16 + 7], pc = (int16_t)gba_oam[g * 16 + 11], pd = (int16_t)gba_oam[g * 16 + 15];
  int hflip = !affine && (a1 & 0x1000), vflip = !affine && (a1 & 0x2000);
  for (int iy = 0; iy < bh; iy++) {
    int my = y + iy + RUSH_MASK_PAD;
    if ((unsigned)my >= RUSH_MASK_H) continue;
    for (int ix = 0; ix < bw; ix++) {
      int mx = x + ix + RUSH_MASK_PAD;
      if ((unsigned)mx >= RUSH_MASK_W) continue;
      int tx = ix, ty = iy;
      if (affine) {
        int rx = ix - (bw >> 1), ry = iy - (bh >> 1);
        tx = ((pa * rx + pb * ry) >> 8) + (ow >> 1);
        ty = ((pc * rx + pd * ry) >> 8) + (oh >> 1);
        if ((unsigned)tx >= (unsigned)ow || (unsigned)ty >= (unsigned)oh) continue;
      } else {
        if (hflip) tx = ow - 1 - ix;
        if (vflip) ty = oh - 1 - iy;
      }
      if (rush_mask[my * RUSH_MASK_W + mx] < value && boost_obj_texel(a0, a2, ow, tx, ty)) rush_mask[my * RUSH_MASK_W + mx] = (uint8_t)value;
    }
  }
}
static void rush_mask_sonic(void) {
  rush_mask_on = 0;
  if (!rush_made.count || !gGameStageTask || !gStagePlayer.bodySprite) return;
  zero_mem(rush_mask, sizeof rush_mask);
  rush_mask_on = 1;
  const struct PlayerSprite2 *ps = &gStagePlayer.bodySprite->s;
  int base = ps->oamBaseIndex, pieces = ps->dimensions ? (int)ps->dimensions->numSubframes : 0;
  if (base >= 128 || pieces <= 0) pieces = 0;
  if (base + pieces > 128) pieces = 128 - base;
  int cx = (int)(gStagePlayer.x >> 8) - gStageCamera.x, cy = (int)(gStagePlayer.y >> 8) - gStageCamera.y;
  int first = 128;
  for (int pi = 0; pi < pieces; pi++) {
    int idx = gOamMallocCopiedOrder[base + pi];
    if (idx >= 128) continue;
    uint16_t a0 = gba_oam[idx * 4];
    if (!(a0 & 0x100) && (a0 & 0x200)) continue;
    rush_sonic_prio = (gba_oam[idx * 4 + 2] >> 10) & 3;
    if (idx < first) first = idx;
    rush_mask_entry(idx, 1, cx, cy, 1);
  }
  for (int idx = 0; idx < 128; idx++) {
    int prio = (gba_oam[idx * 4 + 2] >> 10) & 3;
    if (prio == rush_sonic_prio && idx < first) rush_mask_entry(idx, 2, cx, cy, 0);
  }
}

// The boost's screen shake, in the frame being drawn (renderer.js): the view moved by the frame's offset, still inside
// the act. The level's layers and what is in the level move with it; the HUD and the far background stay.
static uint16_t rush_io_kept[8], rush_io_set[8];
static int rush_io_on;
static void rush_shake_view(int wide_w, int wide_h, int sx, int sy) {
  rush_view_dx = rush_view_dy = 0;
  if (!extra_on[EXTRA_RUSH_BOOST]) return;
  rush_shake_offset(rush_made.shake, rush_made.cam_x - sx, rush_made.cam_y - sy, wide_w, wide_h, &rush_view_dx, &rush_view_dy);
}
// The level's tiles a shaken layer shows past where the game has put them in the console's map, written there from
// the level itself: a column or a row past the screen's edge, in the place the game would write it once the camera
// went there
static int rush_floor8(int v) { return v >= 0 ? v >> 3 : -((7 - v) >> 3); }
static void rush_shake_tiles(int i, int h0, int v0) {
  const struct Background *bg = &gStageBackgrounds[i];
  int cam_x = rush_made.cam_x, cam_y = rush_made.cam_y;
  if ((h0 & 7) != (cam_x & 7) || (v0 & 7) != (cam_y & 7)) return;
  uint16_t cnt = gba_io[(REG_BG0CNT >> 1) + i];
  int size = cnt >> 14, cols = (size & 1) ? 64 : 32, rows = (size & 2) ? 64 : 32;
  uint32_t base = (uint32_t)((cnt >> 8) & 0x1F) << 11;
  int c0 = h0 >> 3, c1 = (h0 + SCREEN_W - 1) >> 3, r0 = v0 >> 3, r1 = (v0 + SCREEN_H - 1) >> 3;
  int nc0 = rush_floor8(h0 + rush_view_dx), nc1 = rush_floor8(h0 + rush_view_dx + SCREEN_W - 1);
  int nr0 = rush_floor8(v0 + rush_view_dy), nr1 = rush_floor8(v0 + rush_view_dy + SCREEN_H - 1);
  for (int ry = nr0; ry <= nr1; ry++) {
    for (int cx = nc0; cx <= nc1; cx++) {
      if (cx >= c0 && cx <= c1 && ry >= r0 && ry <= r1) continue;
      int valid = 0;
      uint16_t t = sa_level_tile_at(i, cx - c0 + rush_floor8(cam_x), ry - r0 + rush_floor8(cam_y), &valid, (void *)bg);
      if (!valid) continue;
      int mx = cx & (cols - 1), my = ry & (rows - 1);
      uint32_t off = base + (uint32_t)(((my & 31) * 32 + (mx & 31)) * 2) + (uint32_t)((mx >> 5) * 0x800) +
                     (uint32_t)((my >> 5) * ((size & 1) ? 0x1000 : 0x800));
      if (off + 1 >= 0x10000) continue;
      gba_vram[off] = (uint8_t)(t & 0xFF);
      gba_vram[off + 1] = (uint8_t)(t >> 8);
    }
  }
}
static void rush_shake_layers(void) {
  rush_io_on = 0;
  for (int i = 0; i < 4; i++) {
    int r = (REG_BG0HOFS >> 1) + i * 2;
    rush_io_kept[i * 2] = gba_io[r];
    rush_io_kept[i * 2 + 1] = gba_io[r + 1];
    if (gStageBackgrounds[i].flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
      rush_shake_tiles(i, gba_io[r] & 0x1FF, gba_io[r + 1] & 0x1FF);
      gba_io[r] = (uint16_t)((gba_io[r] + rush_view_dx) & 0x1FF);
      gba_io[r + 1] = (uint16_t)((gba_io[r + 1] + rush_view_dy) & 0x1FF);
    }
    rush_io_set[i * 2] = gba_io[r];
    rush_io_set[i * 2 + 1] = gba_io[r + 1];
  }
  rush_io_on = 1;
}
// once the frame is drawn the layers are back where the game has them, unless it has moved them since
static void rush_shake_done(void) {
  if (!rush_io_on) return;
  rush_io_on = 0;
  for (int k = 0; k < 8; k++) {
    int r = (REG_BG0HOFS >> 1) + k;
    if (gba_io[r] == rush_io_set[k]) gba_io[r] = rush_io_kept[k];
  }
}

// The boost's effects, drawn the DS's way over the frame (renderer.js drawRushTrail and drawRushObjs). The trail is a
// translucent polygon of the DS's 3D layer, blended with what is below it by its alpha. The burst and the aura are
// semi-transparent sprites in front of it, blended at 12/16 over 14/16 of what is below them: the trail's own colour
// where it shows, otherwise the frame. Sonic stands between the two. All of it is behind what the console has in
// front of Sonic.
#define RUSH_VIEW_MAX (WIDE_MAX_W * WIDE_MAX_H)
static int rush_to6(uint32_t v) { return (int)((v >> 3) << 1); }
static uint32_t rush_out8(int c) { return (uint32_t)((c << 2) | (c >> 4)); }
static void rush_post_draw(uint32_t *out, int w, int h, int ox, int oy) {
  const RushShow *show = &rush_drawn;
  if (!rush_art_ok || !gGameStageTask || show->count == 0 || w * h > RUSH_VIEW_MAX) return;
  static uint8_t trail[RUSH_VIEW_MAX];
  static int16_t objs[RUSH_VIEW_MAX];
  static DsTri tris[RUSH_FX_MAX * RUSH_TRAIL_LEN * 2];
  static RushObj list[RUSH_OBJ_MAX];
  int cam_x = show->cam_x + rush_view_dx - ox, cam_y = show->cam_y + rush_view_dy - oy, n = w * h;
  for (int i = 0; i < n; i++) { trail[i] = 0; objs[i] = -1; }
  int n_tris = rush_trail_tris(show, cam_x, cam_y, tris, (int)(sizeof tris / sizeof tris[0]));
  int has_trail = n_tris ? ds_rasterize(tris, n_tris, w, h, trail) : 0;
  int n_objs = 0;
  for (int k = 0; k < show->count; k++) {
    const RushFx *e = &show->list[k];
    if (e->kind == RFX_BURST) {
      const BacFrame *f = &rush_burst.frames[e->i];
      n_objs = rush_entries(f, e->x, e->y, e->angle, e->flip_x, 0, cam_x, cam_y, list, n_objs, RUSH_OBJ_MAX);
      n_objs = rush_entries(f, e->x, e->y, e->angle, e->flip_x, 1, cam_x, cam_y, list, n_objs, RUSH_OBJ_MAX);
    } else if (e->kind == RFX_AURA) {
      n_objs = rush_entries(&rush_aura.frames[e->i], e->x, e->y, e->angle, 1, 0, cam_x, cam_y, list, n_objs, RUSH_OBJ_MAX);
    }
  }
  // the sprite layer the entries make (objLayer): the frontmost entry's texel at each pixel, the first in front
  int has_objs = 0;
  for (int k = 0; k < n_objs; k++) {
    const RushObj *e = &list[k];
    int x0 = e->x < 0 ? 0 : e->x, x1 = e->x + e->box_w - 1 > w - 1 ? w - 1 : e->x + e->box_w - 1;
    int y0 = e->y < 0 ? 0 : e->y, y1 = e->y + e->box_h - 1 > h - 1 ? h - 1 : e->y + e->box_h - 1;
    for (int y = y0; y <= y1; y++) {
      int yoff = y - e->y;
      for (int x = x0; x <= x1; x++) {
        if (objs[y * w + x] >= 0) continue;
        int xoff = x - e->x, tx, ty;
        if (e->turned) {
          int ccx = e->box_w >> 1, ccy = e->box_h >> 1;
          int rx = (xoff - ccx) * e->m[0] + (yoff - ccy) * e->m[1] + (e->w << 7);
          int ry = (xoff - ccx) * e->m[2] + (yoff - ccy) * e->m[3] + (e->h << 7);
          if (rx < 0 || ry < 0 || rx >= e->w << 8 || ry >= e->h << 8) continue;
          tx = rx >> 8; ty = ry >> 8;
        } else {
          tx = e->flip_x ? e->w - 1 - xoff : xoff;
          ty = e->flip_y ? e->h - 1 - yoff : yoff;
        }
        int index = e->pixels[ty * e->w + tx];
        if (!index) continue;
        uint32_t c = e->colors[index];
        objs[y * w + x] = (int16_t)(((c & 0xFF) >> 3) | (((c >> 8) & 0xFF) >> 3) << 5 | (((c >> 16) & 0xFF) >> 3) << 10);
        has_objs = 1;
      }
    }
  }
  if (!has_trail && !has_objs) return;
  // the trail's colour as the DS's 6 bits a channel
  static const int TRAIL_RGB[3] = { (5 << 1) + 1, (5 << 1) + 1, (31 << 1) + 1 };
  for (int y = 0; y < h; y++) {
    int my = y - oy + rush_view_dy + RUSH_MASK_PAD;
    for (int x = 0; x < w; x++) {
      int i = y * w + x;
      if (!trail[i] && objs[i] < 0) continue;
      // behind what the console has in front of Sonic: a background of a nearer priority, or a sprite in front
      if ((gba_depth[i] >> 1) < rush_sonic_prio) continue;
      int mx = x - ox + rush_view_dx + RUSH_MASK_PAD;
      int m = rush_mask_on && (unsigned)mx < RUSH_MASK_W && (unsigned)my < RUSH_MASK_H ? rush_mask[my * RUSH_MASK_W + mx] : 0;
      if (m == 2) continue;
      int sonic = m == 1;
      int under = trail[i] && !sonic;
      uint32_t d = out[i];
      int ch[3] = { (int)(d & 0xFF), (int)((d >> 8) & 0xFF), (int)((d >> 16) & 0xFF) };
      if (under) {
        int eva = trail[i];
        for (int c = 0; c < 3; c++) ch[c] = (int)rush_out8((TRAIL_RGB[c] * eva + rush_to6((uint32_t)ch[c]) * (32 - eva) + 16) >> 5);
      }
      if (objs[i] >= 0) {
        int color = objs[i];
        for (int c = 0; c < 3; c++) {
          int below = under ? TRAIL_RGB[c] : rush_to6((uint32_t)ch[c]);
          int v = (((color >> (5 * c)) & 31) * 2 * 12 + below * 14 + 8) >> 4;
          ch[c] = (int)rush_out8(v > 63 ? 63 : v);
        }
      }
      out[i] = 0xFF000000u | (uint32_t)ch[0] | ((uint32_t)ch[1] << 8) | ((uint32_t)ch[2] << 16);
    }
  }
}

// -----------------------------------------------------------------------------------------------------------------
// Extras 2 & 3: Sonic Advance 2 Boost Mode & Mid-air Tricks (ROM in slot 2)
#define SA2_SLOT 2u

static int sa2_load_tried, sa2_art_ok;
static uint32_t sa2_tables[6]; // anims, dims, oam, palettes, tiles4, tiles8
static uint32_t sa2_boost_pal[16];
static SaAnim sa2_particles[2]; // 0 = boostParticles, 1 = boostParticlesEnd

enum {
  TA_UP_0 = 0, TA_UP_1, TA_UP_2,
  TA_FWD_0, TA_FWD_1, TA_FWD_FX, TA_FALL,
  TA_BACK_0, TA_BACK_1,
  TA_BOUND_0, TA_BOUND_1, TA_BOUND_2, TA_BOUND_TRAIL,
  TA_COUNT = 13
};
static SaAnim sa2_ta[TA_COUNT];

static uint32_t opt_gba_ptr(uint32_t slot, uint32_t off, uint32_t rom_size, int *ok) {
  uint32_t v = opt_u32(slot, off, ok);
  if (!*ok || v < GBA_CARTRIDGE || v - GBA_CARTRIDGE >= rom_size) { *ok = 0; return 0; }
  return v - GBA_CARTRIDGE;
}

static int find_sa2_tables(uint32_t rom_size) {
  static uint8_t chunk[65536];
  uint32_t pos = 0;
  while (pos + 24 <= rom_size) {
    uint32_t want = rom_size - pos;
    if (want > sizeof chunk) want = sizeof chunk;
    if (kit_optional_read(SA2_SLOT, pos, chunk, want) < 24) break;
    uint32_t limit = want >= 24 ? want - 24 : 0;
    for (uint32_t i = 0; i <= limit; i += 4) {
      int pointers = 1;
      for (int k = 0; k < 6 && pointers; k++) {
        uint32_t ptr = rd32(chunk + i + (uint32_t)k * 4);
        if (ptr < GBA_CARTRIDGE || ptr - GBA_CARTRIDGE >= rom_size) pointers = 0;
      }
      if (!pointers) continue;
      int ok = 1;
      uint32_t anims = rd32(chunk + i) - GBA_CARTRIDGE;
      uint32_t dims = rd32(chunk + i + 4) - GBA_CARTRIDGE;
      uint32_t oam = rd32(chunk + i + 8) - GBA_CARTRIDGE;
      uint32_t variants = opt_gba_ptr(SA2_SLOT, anims, rom_size, &ok);
      uint32_t script = opt_gba_ptr(SA2_SLOT, variants, rom_size, &ok);
      int32_t first = (int32_t)opt_u32(SA2_SLOT, script, &ok);
      if (!ok || first >= 0 || first < -12) continue;
      uint32_t frames = opt_gba_ptr(SA2_SLOT, dims, rom_size, &ok);
      (void)opt_gba_ptr(SA2_SLOT, oam, rom_size, &ok);
      uint16_t w = opt_u16(SA2_SLOT, frames + 4u, &ok);
      uint16_t h = opt_u16(SA2_SLOT, frames + 6u, &ok);
      if (ok && w > 0 && w <= 256 && h > 0 && h <= 256) {
        for (int k = 0; k < 6; k++) sa2_tables[k] = rd32(chunk + i + (uint32_t)k * 4) - GBA_CARTRIDGE;
        return 1;
      }
    }
    if (want < sizeof chunk) break;
    pos += (uint32_t)(sizeof chunk - 20u);
  }
  return 0;
}

// An animation of the sprite engine both games share, from a copy's tables (its animations, frames' sizes, frames'
// sprites, colours and tiles): its frames as pictures in `base_pal`'s colours and the ones its commands load. `whole`
// keeps each frame's sprites apart too, for a frame drawn turned, and the colours as given.
static int sa_decode_anim(uint32_t slot, const uint32_t *tables, uint32_t rom_size, int anim_id, int variant_id,
                          const uint32_t *base_pal, int whole, SaAnim *out) {
  int ok = 1;
  uint32_t variants = opt_gba_ptr(slot, tables[0] + (uint32_t)anim_id * 4u, rom_size, &ok);
  uint32_t script = opt_gba_ptr(slot, variants + (uint32_t)variant_id * 4u, rom_size, &ok);
  if (!ok) return 0;

  uint32_t cur_pal[256];
  if (base_pal) for (int i = 0; i < 256; i++) cur_pal[i] = base_pal[i];
  else zero_mem(cur_pal, sizeof cur_pal);

  uint32_t tiles_at = tables[4];
  int eight_bpp = 0;
  SaSpriteFrame tmp_f[48];
  uint8_t tmp_d[48];
  uint32_t tmp_cur[48];
  int fc = 0, loop_idx = 0, oneshot = 0;
  uint32_t cur = 0;

  for (int guard = 0; guard < 256; guard++) {
    uint32_t at = script + cur * 4u;
    int32_t id = (int32_t)opt_u32(slot, at, &ok);
    if (!ok) return 0;
    if (id >= 0) {
      int32_t frame_id = (int32_t)opt_u32(slot, at + 4u, &ok);
      if (!ok) return 0;
      if (fc < 48) {
        tmp_d[fc] = (uint8_t)(id > 255 ? 255 : id);
        tmp_cur[fc] = cur;
        SaPiece *kept = NULL;
        int n_kept = 0;
        if (frame_id < 0) {
          tmp_f[fc] = (SaSpriteFrame){ 0, 0, 0, 0, NULL, 0, NULL };
        } else {
          uint32_t dims_base = opt_gba_ptr(slot, tables[1] + (uint32_t)anim_id * 4u, rom_size, &ok);
          uint32_t oam_base = opt_gba_ptr(slot, tables[2] + (uint32_t)anim_id * 4u, rom_size, &ok);
          if (!ok) return 0;
          uint8_t dbytes[12];
          if (rom_read(slot, dims_base + (uint32_t)frame_id * 12u, dbytes, 12) != 12) return 0;
          uint8_t flip = dbytes[0], oam_idx = dbytes[1];
          uint16_t pieces = rd16(dbytes + 2), fw = rd16(dbytes + 4), fh = rd16(dbytes + 6);
          int16_t ax = rds16(dbytes + 8), ay = rds16(dbytes + 10);
          if (fw == 0) fw = 1;
          if (fh == 0) fh = 1;
          uint32_t *rgba = (uint32_t *)kit_alloc((size_t)fw * (size_t)fh * sizeof(uint32_t));
          if (whole && pieces) kept = (SaPiece *)kit_alloc((size_t)pieces * sizeof(SaPiece));
          for (uint16_t pi = 0; pi < pieces; pi++) {
            uint8_t ob[6];
            if (rom_read(slot, oam_base + (uint32_t)(oam_idx + pi) * 6u, ob, 6) != 6) break;
            uint16_t a0 = rd16(ob), a1 = rd16(ob + 2), a2 = rd16(ob + 4);
            int sh = ((a0 >> 14) & 3) * 4 + ((a1 >> 14) & 3);
            int pw = OBJ_DIM[sh][0], ph = OBJ_DIM[sh][1];
            int bpp8 = eight_bpp || (((a0 >> 13) & 1) != 0);
            int tile0 = (int)(a2 & 0x3FFu), bank = (int)((a2 >> 12) & 15u), tiles_w = pw / 8;
            int px0 = (int)(a1 & 0x1FFu), py0 = (int)(a0 & 0xFFu);
            if (px0 >= 256) px0 -= 512;
            if (py0 >= 128) py0 -= 256;
            int hflip = (a1 >> 12) & 1, vflip = (a0 >> 13) & 1;
            if (a0 & 0x100) { hflip = 0; vflip = 0; } else { hflip = (a1 >> 12) & 1; vflip = (a1 >> 13) & 1; }
            if (flip & 2) { vflip ^= 1; py0 = (int)fh - ph - py0; }
            if (flip & 1) { hflip ^= 1; px0 = (int)fw - pw - px0; }
            uint32_t *own = NULL;
            if (kept) {
              own = (uint32_t *)kit_alloc((size_t)pw * (size_t)ph * sizeof(uint32_t));
              for (int k = 0; k < pw * ph; k++) own[k] = 0;
              kept[n_kept++] = (SaPiece){ (int16_t)px0, (int16_t)py0, (int16_t)pw, (int16_t)ph, own };
            }
            for (int py = 0; py < ph; py++) {
              int dy = py0 + (vflip ? (ph - 1 - py) : py);
              if ((unsigned)dy >= (unsigned)fh) continue;
              int ty = py >> 3, iy = py & 7;
              for (int px = 0; px < pw; px++) {
                int dx = px0 + (hflip ? (pw - 1 - px) : px);
                if ((unsigned)dx >= (unsigned)fw) continue;
                int tx = px >> 3, ix = px & 7;
                int c = 0;
                if (bpp8) {
                  uint32_t toff = tiles_at + (uint32_t)(tile0 * 64 + (ty * tiles_w + tx) * 64 + iy * 8 + ix);
                  uint8_t val = opt_u8(slot, toff, &ok);
                  c = val;
                } else {
                  uint32_t toff = tiles_at + (uint32_t)((tile0 + ty * tiles_w + tx) * 32 + iy * 4 + (ix >> 1));
                  uint8_t b = opt_u8(slot, toff, &ok);
                  uint8_t nib = (ix & 1) ? (uint8_t)(b >> 4) : (uint8_t)(b & 0xFu);
                  c = nib ? (nib + bank * 16) : 0;
                }
                if (c) rgba[dy * fw + dx] = cur_pal[c];
                if (c && own) own[(dy - py0) * pw + (dx - px0)] = cur_pal[c];
              }
            }
          }
          tmp_f[fc] = (SaSpriteFrame){ (int)fw, (int)fh, (int)ax, (int)ay, rgba, n_kept, kept };
        }
        fc++;
      }
      cur += 2;
      continue;
    }
    if (id == -1) {
      int32_t tidx = (int32_t)opt_u32(slot, at + 4u, &ok);
      tiles_at = (tidx < 0 ? tables[5] : tables[4]) + (uint32_t)(tidx < 0 ? -tidx : tidx) * 32u;
      eight_bpp = (tidx < 0);
      cur += 3;
    } else if (id == -2) {
      int32_t pal_id = (int32_t)opt_u32(slot, at + 4u, &ok);
      uint16_t count = opt_u16(slot, at + 8u, &ok);
      uint16_t ins = opt_u16(slot, at + 10u, &ok);
      for (uint16_t i = 0; !whole && i < count && (ins + i) < 256; i++) {
        uint16_t col = opt_u16(slot, tables[3] + (uint32_t)pal_id * 32u + (uint32_t)i * 2u, &ok);
        cur_pal[ins + i] = bgr555_to_rgba(col);
      }
      cur += 3;
    } else if (id == -3) {
      int32_t back = (int32_t)opt_u32(slot, at + 4u, &ok);
      // back that many words of the script: the first frame from there on is where it carries on
      uint32_t to = back > 0 && (uint32_t)back <= cur ? cur - (uint32_t)back : 0;
      loop_idx = 0;
      while (loop_idx < fc - 1 && tmp_cur[loop_idx] < to) loop_idx++;
      break;
    } else if (id == -4 || id == -9) {
      loop_idx = fc > 0 ? fc - 1 : 0;
      oneshot = 1;
      break;
    } else if (id == -6 || id == -8) {
      cur += 3;
    } else if (id == -10) {
      cur += 4;
    } else if (id == -5 || id == -7 || id == -11 || id == -12) {
      cur += 2;
    } else {
      break;
    }
  }
  if (!ok || fc == 0) return 0;
  out->count = fc;
  out->loop = loop_idx;
  out->oneshot = oneshot;
  out->frames = (SaSpriteFrame *)kit_alloc((size_t)fc * sizeof(SaSpriteFrame));
  out->delays = (uint8_t *)kit_alloc((size_t)fc);
  for (int i = 0; i < fc; i++) { out->frames[i] = tmp_f[i]; out->delays[i] = tmp_d[i]; }
  return 1;
}

static int sa2_decode_anim(uint32_t rom_size, int anim_id, int variant_id, const uint32_t *base_pal, SaAnim *out) {
  return sa_decode_anim(SA2_SLOT, sa2_tables, rom_size, anim_id, variant_id, base_pal, 0, out);
}

static int sa2_ensure_loaded(void);
// Sonic Advance 2's sounds (sa2_sound.c): the player's copy, read whole once an act has its art and the sound is made in
// this program. On the page the audio thread's copy makes it, which has no copy of Sonic Advance 2, so Sonic Advance's
// own sounds play in their place there, as Sonic Rush's do.
static int sa2_sound_tried;
static void sa2_sound_prepare(void) {
  if (sa2_sound_tried || !sa2_art_ok || sound_mix_rate <= 0) return;
  sa2_sound_tried = 1;
  uint32_t size = kit_optional_size(SA2_SLOT);
  uint8_t *bytes = (uint8_t *)kit_alloc(size);
  if (kit_optional_read(SA2_SLOT, 0, bytes, size) != size) return;
  (void)sa2_sound_load(bytes, size, SA2_SE_TRICK);
}
// a sound of Sonic Advance 2's where it plays, and otherwise Sonic Advance's `instead`, or none for -1
static void sa2_sound(int song, int instead) {
  if (sa2_sound_ready()) sa2_sound_play(song);
  else if (instead >= 0) m4aSongNumStart((u16)instead);
}

static int sa2_ensure_loaded(void) {
  if (sa2_art_ok) return 1;
  if (sa2_load_tried) return 0;
  uint32_t rom_size = kit_optional_size(SA2_SLOT);
  if (rom_size < 0x200) return 0;
  sa2_load_tried = 1;
  uint8_t hdr[0x200];
  if (kit_optional_read(SA2_SLOT, 0, hdr, 0x200) != 0x200) return 0;
  if (hdr[0xB2] != 0x96 || !mem_eq(hdr + 0xA0, "SONICADVANC2", 12) || !mem_eq(hdr + 0xAC, "A2N", 3)) return 0;
  if (!find_sa2_tables(rom_size)) return 0;

  // Find Sonic's boost palette from anim 74
  int ok = 1;
  uint32_t v74 = opt_gba_ptr(SA2_SLOT, sa2_tables[0] + 74u * 4u, rom_size, &ok);
  uint32_t s74 = opt_gba_ptr(SA2_SLOT, v74, rom_size, &ok);
  uint32_t base_pal[256];
  zero_mem(base_pal, sizeof base_pal);
  uint32_t p74 = sa2_tables[3];
  int found_bpal = 0;
  for (int step = 0, cur = 0; ok && step < 16; step++) {
    int32_t id = (int32_t)opt_u32(SA2_SLOT, s74 + (uint32_t)cur * 4u, &ok);
    if (id == -2) {
      int32_t pal_id = (int32_t)opt_u32(SA2_SLOT, s74 + (uint32_t)cur * 4u + 4u, &ok);
      for (int i = 0; i < 16; i++) sa2_boost_pal[i] = bgr555_to_rgba(opt_u16(SA2_SLOT, p74 + (uint32_t)pal_id * 32u + (uint32_t)i * 2u, &ok));
      found_bpal = 1;
      break;
    }
    if (id == -3 || id == -4 || id == -9) break;
    cur += (id >= 0 || id == -5 || id == -7 || id == -11 || id == -12) ? 2 : (id == -10 ? 4 : 3);
  }
  if (!found_bpal) return 0;

  // Grab Sonic's trick palette from anim 48
  uint32_t v48 = opt_gba_ptr(SA2_SLOT, sa2_tables[0] + 48u * 4u, rom_size, &ok);
  uint32_t s48 = opt_gba_ptr(SA2_SLOT, v48, rom_size, &ok);
  for (int step = 0, cur = 0; ok && step < 16; step++) {
    int32_t id = (int32_t)opt_u32(SA2_SLOT, s48 + (uint32_t)cur * 4u, &ok);
    if (id == -2) {
      int32_t pal_id = (int32_t)opt_u32(SA2_SLOT, s48 + (uint32_t)cur * 4u + 4u, &ok);
      for (int i = 0; i < 16; i++) base_pal[i] = bgr555_to_rgba(opt_u16(SA2_SLOT, p74 + (uint32_t)pal_id * 32u + (uint32_t)i * 2u, &ok));
      break;
    }
    if (id == -3 || id == -4 || id == -9) break;
    cur += (id >= 0 || id == -5 || id == -7 || id == -11 || id == -12) ? 2 : (id == -10 ? 4 : 3);
  }

  sa2_decode_anim(rom_size, 873, 0, NULL, &sa2_particles[0]);
  sa2_decode_anim(rom_size, 873, 1, NULL, &sa2_particles[1]);

  sa2_decode_anim(rom_size, 48, 0, base_pal, &sa2_ta[TA_UP_0]);
  sa2_decode_anim(rom_size, 48, 1, base_pal, &sa2_ta[TA_UP_1]);
  sa2_decode_anim(rom_size, 48, 2, base_pal, &sa2_ta[TA_UP_2]);
  sa2_decode_anim(rom_size, 49, 0, base_pal, &sa2_ta[TA_FWD_0]);
  sa2_decode_anim(rom_size, 49, 1, base_pal, &sa2_ta[TA_FWD_1]);
  sa2_decode_anim(rom_size, 49, 2, base_pal, &sa2_ta[TA_FWD_FX]);
  sa2_decode_anim(rom_size, 13, 0, base_pal, &sa2_ta[TA_FALL]);
  sa2_decode_anim(rom_size, 50, 0, base_pal, &sa2_ta[TA_BACK_0]);
  sa2_decode_anim(rom_size, 50, 1, base_pal, &sa2_ta[TA_BACK_1]);
  sa2_decode_anim(rom_size, 51, 0, base_pal, &sa2_ta[TA_BOUND_0]);
  sa2_decode_anim(rom_size, 51, 1, base_pal, &sa2_ta[TA_BOUND_1]);
  sa2_decode_anim(rom_size, 51, 2, base_pal, &sa2_ta[TA_BOUND_2]);
  sa2_decode_anim(rom_size, 51, 3, base_pal, &sa2_ta[TA_BOUND_TRAIL]);

  sa2_art_ok = 1;
  return 1;
}

// Boost Mode, as the JavaScript game runs it (player.js boostModeState, walk and capBoostMode; camera.js boostSpeedX;
// boostmode.js for the afterimages and the particles; game.js for when each runs), with Sonic Advance 2's numbers
// (constants.js BOOST_MODE). Its rules sit inside the player's own movement through extra_hooks.h.
#define BOOST_HIST 16
#define BOOST_SNAP 80
#define BOOST_PARTICLES 16
#define BOOST_CAM_FULL (16 << 8)
static const int BOOST_ACCEL[5] = { 8, 12, 14, 16, 18 };
static const int BOOST_FULL[5] = { 0x800, 0x7F8, 0x690, 0x5A0, 0x438 };

// Sonic as an afterimage copies him: where he was, and his sprite's pixels as colour numbers around that place
#define BOOST_PIECES 12
typedef struct {
  int valid;
  int32_t x, y;
  // his sprite's parts as the frame's list of sprites has them, drawn into `pixels` once their tiles are in video
  // memory, which is when the frame is shown (`pending` until then)
  int pieces, pending, cx, cy;
  // what his sprite showed, for the afterimages to play again: the animation and how fast, the way he faced, the
  // ground's angle, and whether the sprite was turned by it; none during a trick, whose frames are another game's
  int anim, variant, speed, right, rot, turned, trick;
  uint16_t attr[BOOST_PIECES][3];
  int16_t mat[BOOST_PIECES][4], at_x[BOOST_PIECES], at_y[BOOST_PIECES];
  uint8_t pixels[BOOST_SNAP * BOOST_SNAP];
} SonicSnap;
static SonicSnap *boost_hist;
static int boost_hist_at, boost_turn[3], boost_mode, boost_meter, boost_tier;
static int32_t boost_cam_speed = BOOST_CAM_FULL;
// whether the afterimages run this frame, as the player's own step leaves Boost Mode: what a booster, a spring or a
// hit changes after it counts from the next frame, as the afterimages' task runs before those do (game.js)
static int boost_hist_fresh;
// what a frame shows of the effects. The picture a step draws is of the step before, as on the console, so the frame
// drawn is the one kept before the last (`boost_drawn`)
typedef struct {
  int now;               // Sonic himself, in the history
  // the afterimage: its frame, or NULL, where it is in the act, flipped to face right, and turned by the angle
  const SaSpriteFrame *after;
  int32_t after_x, after_y;
  int after_right, after_turned, after_rot;
  int32_t cam_x, cam_y;
  struct { int on, count; int32_t x, y; int16_t pos[BOOST_PARTICLES / 2][2]; const SaSpriteFrame *frame; } bursts[4];
} BoostFrame;
static BoostFrame boost_frame, boost_drawn;
static struct Task *boost_stage;

// an animation stepped as animator.js steps one: a frame lasts its delay in ticks, a one-shot holds its last frame
typedef struct { const SaAnim *anim; int i, q, done; } BoostAnimator;
static void boost_anim_set(BoostAnimator *a, const SaAnim *anim) {
  if (a->anim == anim) return;
  a->anim = anim; a->i = -1; a->q = 0; a->done = 0;
}
static void boost_anim_tick(BoostAnimator *a) {
  if (a->done || !a->anim || a->anim->count <= 0) return;
  if (a->q > 0) { a->q -= 256; return; }
  if (++a->i >= a->anim->count) {
    if (a->anim->oneshot) { a->i = a->anim->count - 1; a->done = 1; return; }
    a->i = a->anim->loop;
  }
  a->q += a->anim->delays[a->i] * 256 - 256;
}

typedef struct {
  int active, frame, end, name;
  BoostAnimator anim;
  int16_t pos[BOOST_PARTICLES][2], acc[BOOST_PARTICLES][2], back_x, back_y;
  // what this frame shows of it: the particles' places from Sonic, and where he is
  int shown, shown_at[BOOST_PARTICLES / 2];
  int32_t x, y;
} BoostBurst;
static BoostBurst boost_bursts[4];
static uint32_t boost_rng_prev, boost_rng_cur;

// Sonic Advance 2's own random numbers, two 32-bit values summed (boostmode.js rng)
static void boost_seed(uint32_t prev, uint32_t cur) { boost_rng_prev = prev; boost_rng_cur = cur; }
static uint32_t boost_rand(void) {
  uint32_t prev = boost_rng_prev;
  boost_rng_prev = boost_rng_cur;
  boost_rng_cur = prev + 0x37119371u + boost_rng_cur;
  return boost_rng_cur >> 16;
}
static int32_t boost_sin(int a) { return gSineTable[(a & 0xFF) * 4] >> 6; }
static int32_t boost_cos(int a) { return gSineTable[(a & 0xFF) * 4 + 256] >> 6; }
static int16_t boost_mul(int32_t a, int32_t b) { return (int16_t)((a * b) >> 8); }
// the angle of Sonic's way ahead, from the ground's angle and the way he faces
static int boost_ahead(const struct StagePlayer *p) { return (p->moveState & 1) ? (p->unk14 + 128) & 0xFF : p->unk14; }

static int boost_setting(const struct StagePlayer *p) {
  return extras_initialized && extra_on[EXTRA_BOOST_MODE] && gGameStageTask && gGameMode <= 1 && p == &gStagePlayer &&
         p->character == 0 && sa2_ensure_loaded();
}
// past the goal, or a boss beaten: Sonic runs on his own, the meter stays empty and Boost Mode ends (game.js actOver)
static int boost_act_over(void) { return (gStageFlags & 1) != 0; }

// the particles of its start (startBurst), from Sonic's place and angle and the camera's left edge
static void boost_start_burst(const struct StagePlayer *p) {
  BoostBurst *b = NULL;
  for (int i = 0; i < 4; i++) if (!boost_bursts[i].active) { b = &boost_bursts[i]; break; }
  if (!b) return;
  zero_mem(b, sizeof *b);
  b->active = 1;
  boost_seed((uint32_t)p->x, (uint32_t)(int32_t)gStageCamera.x);
  int a = boost_ahead(p), normal = (p->moveState & 1) ? (p->unk14 + 192) & 0xFF : (p->unk14 + 64) & 0xFF;
  boost_anim_set(&b->anim, &sa2_particles[0]);
  boost_anim_tick(&b->anim);
  for (int i = 0; i < BOOST_PARTICLES; i++) {
    int16_t r = (int16_t)((boost_rand() & 0x7FF) + 0x1000);
    b->pos[i][0] = boost_mul(boost_cos(a), r);
    b->pos[i][1] = boost_mul(boost_sin(a), r);
    int32_t v = (int32_t)(boost_rand() & 0x3FF) + 512;
    b->acc[i][0] = boost_mul(boost_cos(normal), v);
    b->acc[i][1] = boost_mul(boost_sin(normal), v);
  }
}

// the switch to their second part: new random speeds, from a new seed, and the sweep back the way he came (turnBack)
static void boost_turn_back(BoostBurst *b, const struct StagePlayer *p) {
  boost_seed((uint32_t)p->x, (uint32_t)(int32_t)gStageCamera.x);
  int a = boost_ahead(p);
  b->name = 1;
  for (int i = 0; i < BOOST_PARTICLES; i++) {
    int angle = (p->moveState & 1) ? (int)((boost_rand() + 64) & 0xFF) : (int)(boost_rand() & 0xFF);
    b->back_x = (int16_t)(boost_cos(a) * 4);
    b->back_y = (int16_t)(boost_sin(a) * 4);
    int32_t v = (int32_t)(boost_rand() & 0x3FF) + 0x600;
    b->acc[i][0] = boost_mul(boost_cos(angle), v);
    b->acc[i][1] = boost_mul(boost_sin(angle), v);
  }
  b->end = 1;
}

// each burst for a frame (stepBursts), around Sonic as he is now
static void boost_step_bursts(const struct StagePlayer *p) {
  for (int k = 0; k < 4; k++) {
    BoostBurst *b = &boost_bursts[k];
    if (!b->active) continue;
    b->shown = 0;
    if (!b->end) {
      boost_anim_set(&b->anim, &sa2_particles[b->name]);
      boost_anim_tick(&b->anim);
      for (int i = 0; i < BOOST_PARTICLES / 2; i++) {
        int sign = (i & 1) ? 1 : -1;
        b->pos[i][0] = (int16_t)(b->pos[i][0] + sign * b->acc[i][0]);
        b->pos[i][1] = (int16_t)(b->pos[i][1] + sign * b->acc[i][1]);
        b->acc[i][0] = boost_mul(b->acc[i][0], 200);
        b->acc[i][1] = boost_mul(b->acc[i][1], 200);
        b->shown_at[b->shown++] = i;
      }
      if (b->frame++ > 10 - 2) boost_turn_back(b, p);
    } else {
      if (b->frame++ > 25 - 1) { b->active = 0; continue; }
      for (int i = 0; i < BOOST_PARTICLES; i++) {
        b->pos[i][0] = (int16_t)(b->pos[i][0] + b->acc[i][0] - b->back_x);
        b->pos[i][1] = (int16_t)(b->pos[i][1] + b->acc[i][1] - b->back_y);
        b->acc[i][0] = boost_mul(b->acc[i][0], 200);
        b->acc[i][1] = boost_mul(b->acc[i][1], 200);
        b->back_x = boost_mul(b->back_x, 257);
        b->back_y = boost_mul(b->back_y, 257);
      }
      int odd = b->frame & 1;
      for (int i = 0; i < BOOST_PARTICLES / 2; i++) {
        if (odd) {
          boost_anim_set(&b->anim, &sa2_particles[b->name]);
          boost_anim_tick(&b->anim);
        }
        b->shown_at[b->shown++] = odd ? i : i + BOOST_PARTICLES / 2;
      }
    }
    b->x = p->x >> 8;
    b->y = p->y >> 8;
  }
}

// one sprite's pixel at (px, py) of its picture, as a colour number, from the sprites' tiles
static int boost_obj_texel(uint16_t a0, uint16_t a2, int ow, int px, int py) {
  int map1d = (gDispCnt & DISPCNT_OBJ_1D_MAP) != 0, num = a2 & 0x3FF;
  if (a0 & 0x2000) {
    int tile = map1d ? num + ((py >> 3) * (ow >> 3) + (px >> 3)) * 2 : (num & ~1) + (py >> 3) * 32 + (px >> 3) * 2;
    return gba_vram[0x10000u + (uint32_t)((tile & 0x3FF) * 32 + (py & 7) * 8 + (px & 7))];
  }
  int tile = map1d ? num + (py >> 3) * (ow >> 3) + (px >> 3) : num + (py >> 3) * 32 + (px >> 3);
  uint8_t two = gba_vram[0x10000u + (uint32_t)((tile & 0x3FF) * 32 + (py & 7) * 4 + ((px & 7) >> 1))];
  return (px & 1) ? two >> 4 : two & 15;
}

// Sonic's place and his sprite at the end of his frame (recordSonic): the parts of his sprite in the list of sprites
// the frame made, which goes to the console at the next V-blank with their tiles
static void boost_record_sonic(const struct StagePlayer *p) {
  boost_hist_at = (boost_hist_at + 1) % BOOST_HIST;
  SonicSnap *s = &boost_hist[boost_hist_at];
  s->valid = 0;
  s->pending = 0;
  s->pieces = 0;
  s->x = p->x;
  s->y = p->y;
  s->trick = sa_trick_should_hide_sonic() || !p->bodySprite;
  s->right = !(p->moveState & 1);
  s->rot = p->unk14;
  if (p->bodySprite) {
    s->anim = p->bodySprite->s.graphics.anim;
    s->variant = p->bodySprite->s.variant;
    s->speed = p->bodySprite->s.animSpeed;
    s->turned = (p->bodySprite->s.frameFlags & 0x20) != 0;
  }
  if (!p->bodySprite || !p->bodySprite->s.dimensions || sa_trick_should_hide_sonic()) return;
  const struct PlayerSprite2 *ps = &p->bodySprite->s;
  int base = ps->oamBaseIndex, pieces = (int)ps->dimensions->numSubframes;
  if (base >= 128 || pieces <= 0) return;
  if (base + pieces > 128) pieces = 128 - base;
  // the tasks' own list, in the order they asked for sprites
  const uint16_t *made = (const uint16_t *)(const void *)gOamMallocBuffer;
  s->cx = (int)(p->x >> 8) - gStageCamera.x;
  s->cy = (int)(p->y >> 8) - gStageCamera.y;
  for (int pi = 0; pi < pieces && s->pieces < BOOST_PIECES; pi++) {
    int at = base + pi;
    uint16_t a0 = made[at * 4], a1 = made[at * 4 + 1];
    if (!(a0 & 0x100) && (a0 & 0x200)) continue;
    // a place wraps every 512 across and 256 down: the one nearest Sonic is his
    int n = s->pieces++, x = a1 & 0x1FF, y = a0 & 0xFF;
    while (x - s->cx > 256) x -= 512;
    while (x - s->cx < -256) x += 512;
    while (y - s->cy > 128) y -= 256;
    while (y - s->cy < -128) y += 256;
    s->attr[n][0] = a0; s->attr[n][1] = a1; s->attr[n][2] = made[at * 4 + 2];
    s->at_x[n] = (int16_t)x; s->at_y[n] = (int16_t)y;
  }
  s->pending = s->pieces > 0;
}

// his sprite's parts into the colour numbers an afterimage is drawn from, from the tiles in video memory
static void boost_draw_snap(SonicSnap *s) {
  s->pending = 0;
  zero_mem(s->pixels, sizeof s->pixels);
  for (int n = 0; n < s->pieces; n++) {
    uint16_t a0 = s->attr[n][0], a1 = s->attr[n][1], a2 = s->attr[n][2];
    int affine = (a0 & 0x100) != 0;
    int shape = ((a0 >> 14) * 4) + (a1 >> 14);
    int ow = OBJ_DIM[shape][0], oh = OBJ_DIM[shape][1];
    int bw = ow, bh = oh;
    if (affine && (a0 & 0x200)) { bw *= 2; bh *= 2; }
    int left = s->at_x[n] - s->cx + BOOST_SNAP / 2, top = s->at_y[n] - s->cy + BOOST_SNAP / 2;
    int pa = s->mat[n][0], pb = s->mat[n][1], pc = s->mat[n][2], pd = s->mat[n][3];
    int hflip = !affine && (a1 & 0x1000), vflip = !affine && (a1 & 0x2000);
    for (int iy = 0; iy < bh; iy++) {
      int dy = top + iy;
      if ((unsigned)dy >= BOOST_SNAP) continue;
      for (int ix = 0; ix < bw; ix++) {
        int dx = left + ix;
        if ((unsigned)dx >= BOOST_SNAP) continue;
        int tx = ix, ty = iy;
        if (affine) {
          int rx = ix - (bw >> 1), ry = iy - (bh >> 1);
          tx = ((pa * rx + pb * ry) >> 8) + (ow >> 1);
          ty = ((pc * rx + pd * ry) >> 8) + (oh >> 1);
          if ((unsigned)tx >= (unsigned)ow || (unsigned)ty >= (unsigned)oh) continue;
        } else {
          if (hflip) tx = ow - 1 - ix;
          if (vflip) ty = oh - 1 - iy;
        }
        int c = boost_obj_texel(a0, a2, ow, tx, ty);
        if (c && !s->pixels[dy * BOOST_SNAP + dx]) s->pixels[dy * BOOST_SNAP + dx] = (uint8_t)c;
      }
    }
    s->valid = 1;
  }
}

// Sonic's animations in Boost Mode's colours, from the game's own tables, made the first time each is needed
#define BOOST_ANIMS 48
typedef struct { int anim, variant, ok; SaAnim def; } BoostAnim;
static BoostAnim boost_anims[BOOST_ANIMS];
static int boost_anim_count;
static const SaAnim *boost_sonic_anim(int anim, int variant) {
  for (int i = 0; i < boost_anim_count; i++) {
    if (boost_anims[i].anim == anim && boost_anims[i].variant == variant) return boost_anims[i].ok ? &boost_anims[i].def : NULL;
  }
  if (boost_anim_count == BOOST_ANIMS || !gRefSpriteTablesFull) return NULL;
  BoostAnim *b = &boost_anims[boost_anim_count++];
  b->anim = anim;
  b->variant = variant;
  b->ok = 0;
  const struct SpriteTables *t = gRefSpriteTablesFull;
  uint32_t tables[6] = {
    (uint32_t)(uintptr_t)t->animations - GBA_CARTRIDGE, (uint32_t)(uintptr_t)t->dimensions - GBA_CARTRIDGE,
    (uint32_t)(uintptr_t)t->oamData - GBA_CARTRIDGE,    (uint32_t)(uintptr_t)t->palettes - GBA_CARTRIDGE,
    (uint32_t)(uintptr_t)t->tiles_4bpp - GBA_CARTRIDGE, (uint32_t)(uintptr_t)t->tiles_8bpp - GBA_CARTRIDGE,
  };
  for (int k = 0; k < 6; k++) if (tables[k] >= kit_copy_size) return NULL;
  static uint32_t pal[256];
  for (int i = 0; i < 256; i++) pal[i] = sa2_boost_pal[i & 15] | 0xFF000000u;
  b->ok = sa_decode_anim(MAIN_SLOT, tables, kit_copy_size, anim, variant, pal, 1, &b->def);
  return b->ok ? &b->def : NULL;
}

// an afterimage's own copy of the animation Sonic had, stepped as the sprite engine steps one: a frame's delay counts
// down in 8.8 by the speed times 16 a tick (animator.js)
typedef struct { int named, anim, variant, i, q, done, speed; const SaAnim *def; } BoostReplay;
static BoostReplay boost_replay[3];
static void boost_replay_set(BoostReplay *a, int anim, int variant) {
  if (a->named && a->anim == anim && a->variant == variant) return;
  a->named = 1; a->anim = anim; a->variant = variant;
  a->i = -1; a->q = 0; a->done = 0;
  a->def = boost_sonic_anim(anim, variant);
}
static void boost_replay_tick(BoostReplay *a) {
  if (a->done || !a->def) return;
  if (a->q > 0) { a->q -= a->speed * 16; return; }
  if (++a->i >= a->def->count) {
    if (a->def->oneshot) { a->i = a->def->count - 1; a->done = 1; return; }
    a->i = a->def->loop;
  }
  a->q += a->def->delays[a->i] * 256 - a->speed * 16;
}

// the pixels an afterimage has drawn, so that an earlier sprite of its frame stays in front of a later one, and the
// frame's lines they are on
static uint8_t boost_layer[WIDE_MAX_W * WIDE_MAX_H];

// One sprite of a frame through the rotation hardware at (ox, oy), sampled line by line as the console's own
// renderer does: 8.8 steps from the sprite's centre, the nearest texel, the line's run stopping at the first one
// outside the sprite once its start is skipped ahead (drawPiece in renderer.js)
static void boost_draw_piece(uint32_t *out, int W, int H, const SaPiece *p, int ox, int oy, const int16_t *m,
                             const uint8_t *hide) {
  int pw = p->w, ph = p->h, pa = m[0], pb = m[1], pc = m[2], pd = m[3];
  if (oy >= H || ox >= W) return;
  int end_y = oy + ph;
  for (int line = oy < 0 ? 0 : oy; line < end_y && line < H; line++) {
    int in_y = line - oy;
    int out_x = ox > 0 ? ox : 0, in_x = out_x - ox;
    int end = ox + pw < W ? ox + pw : W;
    int x_acc = pa * (in_x - 1 - (pw >> 1)) + pb * (in_y - (ph >> 1)) + (pw << 7);
    int y_acc = pc * (in_x - 1 - (pw >> 1)) + pd * (in_y - (ph >> 1)) + (ph << 7);
    int n;
    if (pa) {
      n = 0;
      if ((x_acc >> 8) < 0) n = (-x_acc - 1) / pa;
      else if ((x_acc >> 8) >= pw) n = ((pw << 8) - x_acc) / pa;
      x_acc += pa * n; y_acc += pc * n; out_x += n; in_x += n;
    }
    if (pc) {
      n = 0;
      if ((y_acc >> 8) < 0) n = (-y_acc - 1) / pc;
      else if ((y_acc >> 8) >= ph) n = ((ph << 8) - y_acc) / pc;
      x_acc += pa * n; y_acc += pc * n; out_x += n; in_x += n;
    }
    if (out_x < 0 || out_x >= end) continue;
    for (; out_x < end; out_x++) {
      x_acc += pa; y_acc += pc;
      int lx = x_acc >> 8, ly = y_acc >> 8;
      if (lx < 0 || lx >= pw || ly < 0 || ly >= ph) break;
      uint32_t c = p->rgba[ly * pw + lx];
      int o = line * W + out_x;
      if (!(c >> 24) || boost_layer[o]) continue;
      boost_layer[o] = 1;
      if (!hide[o]) out[o] = c | 0xFF000000u;
    }
  }
}

// A frame through the rotation hardware: TransformSprite's matrix, the sprite moved so that its anchor stays at
// (x, y) once turned, and each of its sprites turning around its own centre (drawAffine in renderer.js)
static void boost_draw_turned(uint32_t *out, int W, int H, const SaSpriteFrame *f, int x, int y, int rotation,
                              int scale_x, const uint8_t *hide) {
  if (!f->n_pieces) return;
  int cos = gSineTable[(rotation & 1023) + 256] >> 6, sin = gSineTable[rotation & 1023] >> 6;
  int rx = (int16_t)(0x10000 / scale_x), ry = 256;
  int16_t m[4] = { (int16_t)((cos * rx) >> 8), (int16_t)((sin * rx) >> 8), (int16_t)((-sin * ry) >> 8), (int16_t)((cos * ry) >> 8) };
  int u0 = (int16_t)((cos * 256) >> 8), u1 = (int16_t)((-sin * 256) >> 8), u2 = (int16_t)((sin * 256) >> 8), u3 = (int16_t)((cos * 256) >> 8);
  int thw = f->w >> 1, thh = f->h >> 1;
  int ax = (scale_x > 0 ? f->anchor_x : f->w - f->anchor_x) - thw, ay = f->anchor_y - thh;
  int sx = (int16_t)(x - ((u0 * ax + u1 * ay + (thw << 8)) >> 8));
  int sy = (int16_t)(y - ((u2 * ax + u3 * ay + (thh << 8)) >> 8));
  if (sx + f->w < 0 || sx > W || sy + f->h < 0 || sy > H) return;
  for (int k = 0; k < f->n_pieces; k++) boost_draw_piece(out, W, H, &f->pieces[k], sx + f->pieces[k].x, sy + f->pieces[k].y, m, hide);
}

// as a frame's first line is drawn, the tiles of the sprites it shows are in video memory: Sonic's, of the frame
// the tasks last made, go into his afterimage's picture then
static void boost_snap_now(void) {
  if (!boost_hist || !boost_hist[boost_frame.now].pending) return;
  SonicSnap *s = &boost_hist[boost_frame.now];
  // (and the turns of a turned sprite are in the console's own list)
  for (int n = 0; n < s->pieces; n++) {
    int g = (s->attr[n][1] >> 9) & 31;
    for (int k = 0; k < 4; k++) s->mat[n][k] = (int16_t)gba_oam[g * 16 + 3 + k * 4];
  }
  boost_draw_snap(s);
}

static void boost_started(const struct StagePlayer *p) {
  boost_cam_speed = 0x400;
  boost_start_burst(p);
  // Sonic Advance 2's own start sound, as the JavaScript game plays it through that game's sound engine
  sa2_sound(SA2_SE_BOOST_MODE, SA_SE_BOOSTER);
}

void sa_boost_state(struct StagePlayer *p) {
  if (p != &gStagePlayer) return;
  if (!boost_setting(p)) { boost_mode = 0; boost_meter = 0; return; }
  // the ring count's tier: 150 or more, 100, 50, more than 10, fewer (boostTier)
  static const int RINGS[4] = { 150, 100, 50, 11 };
  int t = 0;
  while (t < 4 && gRingCount < RINGS[t]) t++;
  boost_tier = t == 4 ? 0 : 4 - t;
  int full = BOOST_FULL[boost_tier], air = (p->moveState & 2) != 0;
  int32_t speed = p->speedGroundX < 0 ? -p->speedGroundX : p->speedGroundX;
  if (boost_act_over()) { boost_mode = 0; boost_meter = 0; }
  else if (boost_mode) {
    if (!air) {
      boost_meter = full;
      if (speed < 0x480) { boost_mode = 0; boost_meter = 0; }
    }
  } else if (!air && !rush_on && speed >= p->unk2C) {
    if (boost_meter >= full) { boost_mode = 1; boost_started(p); }
  } else boost_meter = 0;
  // Sonic Advance 2's top speed and its acceleration for the ring count, which speed shoes leave as they are
  if (boost_mode) { p->unk2C = 0xC00; p->unk30 = BOOST_ACCEL[boost_tier]; }
  boost_fx_on = boost_mode;
}

void sa_boost_fill(struct StagePlayer *p, int at_top) {
  if (at_top && boost_setting(p) && !boost_act_over()) boost_meter += BOOST_ACCEL[boost_tier];
}

void sa_boost_cap(struct StagePlayer *p) {
  if (p != &gStagePlayer || !boost_mode) return;
  if (p->speedGroundX > 0xF00) p->speedGroundX = 0xF00;
  if (p->speedGroundX < -0xF00) p->speedGroundX = -0xF00;
}

void sa_boost_enter(struct StagePlayer *p) {
  if (boost_setting(p) && !boost_act_over()) boost_mode = 1;
}

void sa_boost_spring(struct StagePlayer *p) {
  int32_t speed = p->speedGroundX < 0 ? -p->speedGroundX : p->speedGroundX;
  if (boost_setting(p) && !boost_act_over() && !(p->moveState & 2) && speed > 0x900) boost_mode = 1;
}

void sa_boost_hit(struct StagePlayer *p) {
  if (p == &gStagePlayer) boost_mode = 0;
}

int sa_boost_camera(int cap) {
  int now = boost_cam_speed >> 8;
  return now < cap ? now : cap;
}

// after the frame: Sonic's place and sprite kept, the afterimage this frame shows, and the particles (game.js)
static void boost_mode_step(struct StagePlayer *p) {
  if (!boost_hist) {
    boost_hist = (SonicSnap *)kit_alloc(BOOST_HIST * sizeof(SonicSnap));
    zero_mem(boost_hist, BOOST_HIST * sizeof(SonicSnap));
  }
  boost_drawn = boost_frame;
  zero_mem(&boost_frame, sizeof boost_frame);
  int fx_on = boost_fx_on;
  boost_fx_on = 0;
  if (boost_cam_speed < BOOST_CAM_FULL) boost_cam_speed += 0x20;
  if (!gGameStageTask || gGameMode > 1) {
    boost_mode = 0; boost_meter = 0; boost_stage = NULL; boost_cam_speed = BOOST_CAM_FULL;
    for (int i = 0; i < 4; i++) boost_bursts[i].active = 0;
    return;
  }
  int dead = (p->moveState & 0x80) != 0;
  // an act started, or started again: the afterimages take their turns from the start
  if (boost_stage != gGameStageTask) {
    boost_stage = gGameStageTask;
    boost_turn[0] = boost_turn[1] = boost_turn[2] = 0;
    for (int i = 0; i < BOOST_HIST; i++) boost_hist[i].valid = boost_hist[i].pending = 0;
    for (int k = 0; k < 3; k++) boost_replay[k].named = 0;
    boost_hist_fresh = 1;
    for (int i = 0; i < 4; i++) boost_bursts[i].active = 0;
  }
  if (dead) boost_mode = 0;
  else {
    boost_record_sonic(p);
    // the act starts with the history full of where he starts
    if (boost_hist_fresh) {
      SonicSnap *first = &boost_hist[boost_hist_at];
      for (int i = 0; i < BOOST_HIST; i++) {
        SonicSnap *h = &boost_hist[i];
        if (h == first) continue;
        h->x = first->x; h->y = first->y; h->trick = first->trick; h->right = first->right; h->rot = first->rot;
        h->anim = first->anim; h->variant = first->variant; h->speed = first->speed; h->turned = first->turned;
      }
      boost_hist_fresh = 0;
    }
  }
  boost_frame.now = boost_hist_at;
  boost_frame.cam_x = gStageCamera.x;
  boost_frame.cam_y = gStageCamera.y;
  if (!boost_setting(p)) {
    for (int i = 0; i < 4; i++) boost_bursts[i].active = 0;
    return;
  }
  // three copies of Sonic as he was 2, 4 and 6 frames before, each playing the animation he had then at the speed
  // he had it, and one of them shown each frame in turn (stepAfterimages)
  if (!dead && fx_on) {
    static const int AGO[3] = { 2, 4, 6 };
    for (int k = 0; k < 3; k++) {
      const SonicSnap *then = &boost_hist[(boost_hist_at - AGO[k] + BOOST_HIST) % BOOST_HIST];
      BoostReplay *a = &boost_replay[k];
      if (!then->trick) {
        boost_replay_set(a, then->anim, then->variant);
        a->speed = then->speed;
        boost_replay_tick(a);
      }
      if (++boost_turn[k] > 2) boost_turn[k] = 0;
      if (boost_turn[k] != k || then->trick || !a->def || a->i < 0) continue;
      boost_frame.after = &a->def->frames[a->i];
      boost_frame.after_x = then->x >> 8;
      boost_frame.after_y = then->y >> 8;
      boost_frame.after_right = then->right;
      boost_frame.after_turned = then->turned;
      boost_frame.after_rot = then->rot << 2;
    }
  }
  boost_step_bursts(p);
  for (int k = 0; k < 4; k++) {
    const BoostBurst *b = &boost_bursts[k];
    if (!b->active || !b->anim.anim || b->anim.i < 0) continue;
    boost_frame.bursts[k].on = 1;
    boost_frame.bursts[k].count = b->shown;
    boost_frame.bursts[k].x = b->x;
    boost_frame.bursts[k].y = b->y;
    boost_frame.bursts[k].frame = &b->anim.anim->frames[b->anim.i];
    for (int i = 0; i < b->shown; i++) {
      boost_frame.bursts[k].pos[i][0] = b->pos[b->shown_at[i]][0];
      boost_frame.bursts[k].pos[i][1] = b->pos[b->shown_at[i]][1];
    }
  }
}

// (in two parts: the afterimage, which the Rush boost's effects go over, and then the particles)
static void boost_post_draw(uint32_t *out, int w, int h, int ox, int oy, int part) {
  if (!sa2_art_ok || !gGameStageTask || !boost_hist) return;
  const BoostFrame *f = &boost_drawn;
  int cam_x = f->cam_x + rush_view_dx - ox, cam_y = f->cam_y + rush_view_dy - oy;
  if (part == 0 && f->after && f->after->rgba && w * h <= (int)sizeof boost_layer) {
    // a sprite of Sonic's own priority just behind him: over the backgrounds of that priority and the ones behind,
    // and behind everything else, as the console would have it
    static uint8_t hide[WIDE_MAX_W * WIDE_MAX_H];
    for (int i = 0; i < w * h; i++) {
      hide[i] = !((gba_depth[i] & 1) && (gba_depth[i] >> 1) >= 2);
      boost_layer[i] = 0;
    }
    int x = f->after_x - cam_x, y = f->after_y - cam_y;
    if (f->after_turned && f->after->n_pieces) {
      boost_draw_turned(out, w, h, f->after, x, y, f->after_rot, f->after_right ? -256 : 256, hide);
    } else {
      const SaSpriteFrame *fr = f->after;
      int x0 = f->after_right ? x - (fr->w - fr->anchor_x) : x - fr->anchor_x, y0 = y - fr->anchor_y;
      for (int py = 0; py < fr->h; py++) {
        int dy = y0 + py;
        if ((unsigned)dy >= (unsigned)h) continue;
        for (int px = 0; px < fr->w; px++) {
          int dx = x0 + (f->after_right ? fr->w - 1 - px : px);
          uint32_t c = fr->rgba[py * fr->w + px];
          if ((unsigned)dx < (unsigned)w && (c >> 24) && !hide[dy * w + dx]) out[dy * w + dx] = c | 0xFF000000u;
        }
      }
    }
  }
  if (part == 0) return;
  // the particles, in front of him; all of a frame's show the frame its animation is on
  for (int k = 0; k < 4; k++) {
    if (!f->bursts[k].on) continue;
    for (int i = 0; i < f->bursts[k].count; i++) {
      draw_sa_frame(out, w, h, f->bursts[k].frame, f->bursts[k].x + (f->bursts[k].pos[i][0] >> 8) - cam_x,
                    f->bursts[k].y + (f->bursts[k].pos[i][1] >> 8) - cam_y, 0);
    }
  }
}

// -----------------------------------------------------------------------------------------------------------------
// Extra 3: Sonic Advance 2's mid-air tricks, as the JavaScript game runs them (tryTrick, startTrick, trickStep and
// trickMove in games/sonic-advance/src/engine/player.js, the effects in trickfx.js). A press of R in the air picks
// the trick from the d-pad, scores 100 and starts on the next frame. From then on the trick moves him, on Sonic
// Advance 2's order (the bounds, gravity, then the move), through the game's own air functions, until he lands or
// something else takes him.
enum { TRICK_NONE = 0, TRICK_UP, TRICK_FWD, TRICK_BACK, TRICK_BOUND };
enum { TP_START = 0, TP_WINDUP, TP_TRICK, TP_DIVE, TP_LANDED, TP_UP, TP_FALL };
#define TRICK_SCORE 100
#define TRICK_SPIN_FRAMES 45
#define TRICK_BOUND_START 0x200
#define TRICK_BOUND_DROP 0x38
#define TRICK_BOUND_BOUNCE 0x600
#define TRICK_MAX_FALL 0xF00
#define TRICK_TRAIL_SPEED 0x200

void PlayerClampToStageBounds(struct StagePlayer *p);
void PlayerUpdatePosition(struct StagePlayer *p);
void PlayerApplyGravity(struct StagePlayer *p);
void PlayerUpdateAirRotation(struct StagePlayer *p);
void PlayerAirCollision(struct StagePlayer *p);
void PlayerAirGravity(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);

// an animation of the tricks' sheet, stepped as the JavaScript game's animator steps one at the usual speed: a
// frame shows for its delay, and one that doesn't loop is done on the tick after its last frame's
typedef struct { const SaAnim *def; int i, q, done; } TrickAnim;
static void trick_anim_set(TrickAnim *a, const SaAnim *def) {
  if (a->def == def) return;
  a->def = def; a->i = -1; a->q = 0; a->done = 0;
}
static void trick_anim_tick(TrickAnim *a) {
  if (a->done || !a->def || a->def->count <= 0) return;
  if (a->q > 0) { a->q--; return; }
  if (++a->i >= a->def->count) {
    if (a->def->oneshot) { a->i = a->def->count - 1; a->done = 1; return; }
    a->i = a->def->loop;
  }
  a->q += a->def->delays[a->i] - 1;
}
static const SaSpriteFrame *trick_anim_frame(const TrickAnim *a) {
  return a->def && a->i >= 0 && a->i < a->def->count ? &a->def->frames[a->i] : NULL;
}

// the trick under way, the animation it has him in (one of TA_), and the state the game had him in when the trick
// last moved him: once that is another, something else has taken him and the trick is over
static int trick_kind, trick_phase, trick_used, trick_spin, trick_state = -1;
static s8 trick_seen;
// frames after a spring's launch before one can start, fewer for its faster speeds, as Sonic Advance 2's springs hold
// them off (springs.js holdTricks, SA2_TRICKS.springDelay, disableTrickTimer)
static int trick_delay;
void sa_trick_spring(struct StagePlayer *p, int d0) {
  static const uint8_t DELAY[4] = { 4, 3, 2, 2 };
  if (p == &gStagePlayer) trick_delay = DELAY[d0 & 3];
}
static TrickAnim trick_body, trick_fx, trick_trail;
static int trick_fx_on, trick_trail_on, trick_trail_back;
// where he was at the end of each of his last 16 frames, newest first
static int32_t trick_trail_x[16], trick_trail_y[16];
static int trick_trail_count;
// what the trick draws: as the last step left it, and as the step before did, which is what the picture shows
typedef struct {
  int active;
  const SaSpriteFrame *body, *fx, *trail;
  int32_t x, y, trail_x, trail_y, cam_x, cam_y;
  int right, shown;
} TrickShow;
static TrickShow trick_made, trick_drawn;

// Sonic's own sprite is out of the list while a trick has him (the frame the list is of is the last step's)
static int sa_trick_should_hide_sonic(void) {
  return extra_on[EXTRA_TRICKS] && sa2_art_ok && trick_made.active;
}

static void trick_end(void) {
  trick_kind = TRICK_NONE;
  trick_state = -1;
}

// his movement in a trick (trickMove): no gravity unless asked, never faster down than Sonic Advance 2 lets him
static void trick_move(struct StagePlayer *p, int gravity) {
  PlayerClampToStageBounds(p);
  if (gravity) PlayerApplyGravity(p);
  if (p->speedAirY > TRICK_MAX_FALL) p->speedAirY = TRICK_MAX_FALL;
  PlayerUpdatePosition(p);
  PlayerUpdateAirRotation(p);
  PlayerAirCollision(p);
  if (!(p->moveState & 2)) {
    // he touched down: a Bound's dive bounces off it, and anything else is over
    trick_used = 0;
    if (trick_kind == TRICK_BOUND && trick_phase == TP_DIVE) trick_phase = TP_LANDED;
    else trick_end();
  }
}

// he steers, without turning round unless asked, and while rising loses a 32nd of his speed across (airControl
// and airDrag, both in the game's PlayerAirGravity)
static void trick_steer(struct StagePlayer *p, int turn) {
  u32 facing = p->moveState & 1;
  PlayerAirGravity(p);
  if (!turn) p->moveState = (p->moveState & ~1u) | facing;
}

// the Bound off the ground: back up at 6 px a frame away from the surface, half of its part across kept
static void trick_bounce(struct StagePlayer *p) {
  int a = p->unk14, push = -TRICK_BOUND_BOUNCE;
  int up = (push * boost_cos(a)) >> 8;
  p->speedAirX = (s16)((-((push * boost_sin(a)) >> 8)) >> 1);
  p->speedAirY = (s16)-(up < 0 ? -up : up);
  p->moveState |= 2;
  p->moveState &= ~(0x8u | 0x20u);
  trick_used = 1;
  trick_phase = TP_UP;
  trick_state = TA_BOUND_1;
  sa2_sound(SA2_SE_BOUND_IMPACT, -1);
}

static void trick_run(struct StagePlayer *p) {
  static const int WINDUP[5] = { -1, TA_UP_0, TA_FWD_0, TA_BACK_0, TA_BOUND_0 };
  static const int THROWN[5] = { -1, TA_UP_1, TA_FWD_1, TA_BACK_1, TA_BOUND_1 };
  static const s16 SPEED[5][2] = { { 0, 0 }, { 0, -0x600 }, { 0x600, 0 }, { -0x500, -0x380 }, { 0, 0 } };
  int ended = trick_state == WINDUP[trick_kind] && trick_body.done;
  switch (trick_phase) {
    case TP_START:
      // its first frame: it stops him, and plays the jump's and the trick's sounds (none for the Bound)
      p->moveState &= ~0x20u;
      p->speedAirX = 0;
      p->speedAirY = 0;
      trick_state = WINDUP[trick_kind];
      // (he stands up, or curls up for the Bound, his feet staying where they are)
      {
        int height = trick_kind == TRICK_BOUND ? 9 : 14;
        PlayerSetHeight(p, height);
        p->unkE = 6;
        p->unkF = (u8)height;
      }
      if (trick_kind != TRICK_BOUND) {
        if (trick_kind == TRICK_FWD) trick_spin = TRICK_SPIN_FRAMES;
        if (sa2_sound_ready()) {
          sa2_sound_play(SA2_SE_JUMP);
          sa2_sound_play(SA2_SE_TRICK);
        } else m4aSongNumStart(SA_SE_JUMP);
      }
      trick_phase = TP_WINDUP;
      ended = 0;
      if (trick_kind == TRICK_BOUND) { trick_move(p, 0); return; }
      // falls through: the wind-up's first frame
    case TP_WINDUP:
      if (trick_kind == TRICK_BOUND) {
        // it moves first, then dives at 2 px a frame as the wind-up ends, leaving afterimages
        trick_move(p, 0);
        if (trick_kind != TRICK_BOUND || trick_phase != TP_WINDUP || !ended) return;
        p->speedAirY = TRICK_BOUND_START;
        trick_state = TA_BOUND_1;
        trick_phase = TP_DIVE;
        trick_trail_on = 1;
        trick_trail_back = 0;
        trick_trail.def = NULL;
        trick_anim_set(&trick_trail, &sa2_ta[TA_BOUND_TRAIL]);
        return;
      }
      // as the wind-up ends he is thrown
      if (ended) {
        int facing = (p->moveState & 1) ? -1 : 1;
        p->speedAirX = (s16)(SPEED[trick_kind][0] * facing);
        p->speedAirY = SPEED[trick_kind][1];
        trick_state = THROWN[trick_kind];
        trick_phase = TP_TRICK;
      }
      trick_move(p, 0);
      return;
    case TP_TRICK:
      // the Hop Jump turns to its fall once he comes down, and the Humming Top ends in a fall after its spin
      if (trick_kind == TRICK_UP && trick_state == TA_UP_1 && p->speedAirY > 0) trick_state = TA_UP_2;
      if (trick_spin != 0) trick_spin--;
      else if (trick_kind == TRICK_FWD) trick_state = TA_FALL;
      trick_steer(p, 0);
      trick_move(p, 1);
      return;
    case TP_DIVE:
      // faster each frame, until he hits the ground and bounces
      p->speedAirY += TRICK_BOUND_DROP;
      trick_move(p, 0);
      if (trick_kind == TRICK_BOUND && trick_phase == TP_LANDED) trick_bounce(p);
      return;
    case TP_LANDED:
      trick_bounce(p);
      return;
    case TP_UP:
      // slowing the same way, and rising, then he falls
      p->speedAirY += TRICK_BOUND_DROP;
      if (p->speedAirY >= 0) { trick_state = TA_BOUND_2; trick_phase = TP_FALL; }
      trick_move(p, 0);
      return;
    case TP_FALL:
      trick_steer(p, 1);
      trick_move(p, 1);
      return;
  }
}

static int trick_step(struct StagePlayer *p) {
  if (!extra_on[EXTRA_TRICKS] || !sa2_art_ok || p->character != 0) return 0;
  int air = (p->moveState & 2) != 0;
  if (trick_kind != TRICK_NONE) {
    // one that hasn't started is off if he has landed since, and one under way if something else has taken him
    if (trick_phase == TP_START ? !air : p->unk40 != trick_seen) trick_end();
  }
  if (trick_kind == TRICK_NONE) {
    if (!air) { trick_used = 0; return 0; }
    // R just pressed, as the game read the pad this frame, in the air and free to move, once each time he leaves the
    // ground and not just after a spring: not hurt, nor grinding, on a half-pipe or held by an object (canTrick)
    if ((p->unk3A & KEY_R) && !trick_used && trick_delay == 0 && (s8)p->unk40 != 15 &&
        !(p->moveState & (0x1000000u | 0x8000u | 0x200000u))) {
      // up first, then down, then the way he faces, and otherwise the Back Star, from the d-pad as it is held: Sonic
      // Advance 2 keeps up and down while left or right is held, where this game's own reading leaves them out
      // (tryTrick's p.held); this frame goes on as it would
      int held = gInput, ahead = (p->moveState & 1) ? 0x20 : 0x10;
      trick_kind = (held & 0x40) ? TRICK_UP : (held & 0x80) ? TRICK_BOUND : (held & ahead) ? TRICK_FWD : TRICK_BACK;
      trick_phase = TP_START;
      trick_spin = 0;
      trick_used = 1;
      u32 before = gUnknown_03005030;
      gUnknown_03005030 += TRICK_SCORE;
      if (gUnknown_03005030 / 50000 != before / 50000 && gGameMode == 0) {
        gNumLives = (u8)sa_fixes_life_more(gNumLives);
        gUnknown_03005040[3] = 0x10;
      }
    }
    return 0;
  }
  if (rush_on) rush_stop();   // a trick ends the boost (startTrick)
  trick_run(p);
  trick_seen = (s8)p->unk40;
  return 1;
}
int sa_trick_step(struct StagePlayer *p) {
  int moved = trick_step(p);
  // (a spring's hold counts down after his frame, where his animation is updated: player.js animatePlayer)
  if (trick_delay > 0) trick_delay--;
  return moved;
}

// after the frame's tasks: the trick's animations go on a tick and what it draws is kept for the pictures
static void tricks_step(struct StagePlayer *p, uint16_t raw_keys) {
  (void)raw_keys;
  // (the tricks' sheet is read from the player's Sonic Advance 2 the first time an act needs it)
  if (extra_on[EXTRA_TRICKS] && gGameStageTask && p->character == 0) (void)sa2_ensure_loaded();
  if ((extra_on[EXTRA_TRICKS] || extra_on[EXTRA_BOOST_MODE]) && gGameStageTask) sa2_sound_prepare();
  trick_drawn = trick_made;
  trick_made.active = 0;
  trick_made.body = trick_made.fx = trick_made.trail = NULL;
  trick_made.cam_x = gStageCamera.x;
  trick_made.cam_y = gStageCamera.y;
  if (!extra_on[EXTRA_TRICKS] || !sa2_art_ok || !gGameStageTask || p->character != 0) {
    trick_end();
    trick_used = 0;
    trick_delay = 0;
    trick_fx_on = trick_trail_on = 0;
    trick_trail_count = 0;
    trick_body.def = NULL;
    return;
  }
  int dead = (p->moveState & 0x80) != 0;
  if (dead) trick_end();
  if (trick_kind != TRICK_NONE && trick_phase != TP_START && trick_state >= 0) {
    trick_anim_set(&trick_body, &sa2_ta[trick_state]);
    trick_anim_tick(&trick_body);
    trick_made.active = 1;
    trick_made.body = trick_anim_frame(&trick_body);
    trick_made.x = p->x >> 8;
    trick_made.y = p->y >> 8;
    trick_made.right = !(p->moveState & 1);
    // (he blinks after a hit as his own sprite does, sa2__sub_8024B10, by the clock his task had)
    trick_made.shown = (p->moveState & 0x80) || (!(p->moveState & 0x100000) && ((s16)p->unk1C == 0 || ((gUnknown_03005120 - 1) & 2) == 0));
  } else {
    trick_body.def = NULL;
  }
  // the Humming Top's spin effect follows him while he is in its spin
  if (trick_made.active && trick_state == TA_FWD_1) {
    if (!trick_fx_on) { trick_fx_on = 1; trick_fx.def = NULL; trick_anim_set(&trick_fx, &sa2_ta[TA_FWD_FX]); }
    trick_anim_tick(&trick_fx);
    trick_made.fx = trick_anim_frame(&trick_fx);
  } else trick_fx_on = 0;
  // the Bound's afterimages: one a frame, where he was 6, 4, 2 and 0 frames before in turn, for as long as he
  // dives at 2 px a frame or faster
  if (trick_trail_on) {
    if (dead || p->speedAirY < TRICK_TRAIL_SPEED || trick_kind != TRICK_BOUND || trick_phase != TP_DIVE) trick_trail_on = 0;
    else if (trick_trail_count > 0) {
      trick_anim_tick(&trick_trail);
      trick_trail_back = (trick_trail_back - 1) & 6;
      int pick = trick_trail_back < trick_trail_count ? trick_trail_back : trick_trail_count - 1;
      trick_made.trail = trick_anim_frame(&trick_trail);
      trick_made.trail_x = trick_trail_x[pick];
      trick_made.trail_y = trick_trail_y[pick];
    }
  }
  for (int i = 15; i > 0; i--) { trick_trail_x[i] = trick_trail_x[i - 1]; trick_trail_y[i] = trick_trail_y[i - 1]; }
  trick_trail_x[0] = p->x >> 8;
  trick_trail_y[0] = p->y >> 8;
  if (trick_trail_count < 16) trick_trail_count++;
}

static void tricks_post_draw(uint32_t *out, int w, int h, int ox, int oy) {
  const TrickShow *t = &trick_drawn;
  if (!extra_on[EXTRA_TRICKS] || !sa2_art_ok || !gGameStageTask) return;
  int cam_x = t->cam_x + rush_view_dx - ox, cam_y = t->cam_y + rush_view_dy - oy;
  // sprites of Sonic's own priority: behind what the console has in front of that
  static uint32_t under[GBA_MAX_W * GBA_MAX_H];
  int n = w * h, any = 0;
  if (n > GBA_MAX_W * GBA_MAX_H) return;
  for (int i = 0; i < n; i++) if ((gba_depth[i] >> 1) < 2) { under[i] = out[i]; any = 1; }
  if (t->trail) draw_sa_frame(out, w, h, t->trail, (int)t->trail_x - cam_x, (int)t->trail_y - cam_y, t->right);
  if (t->active && t->shown) {
    if (t->body) draw_sa_frame(out, w, h, t->body, (int)t->x - cam_x, (int)t->y - cam_y, t->right);
    if (t->fx) draw_sa_frame(out, w, h, t->fx, (int)t->x - cam_x, (int)t->y - cam_y, t->right);
  }
  if (any) for (int i = 0; i < n; i++) if ((gba_depth[i] >> 1) < 2) out[i] = under[i];
}

// -----------------------------------------------------------------------------------------------------------------
// Extra 4: Bug fixes (fixes.on)
int sa_fixes_on(void) { return extras_initialized && extra_on[EXTRA_BUG_FIXES]; }
int sa_fixes_life_more(int lives) { return sa_fixes_on() ? (lives + 1 > 255 ? 255 : lives + 1) : ((lives + 1) & 0xFF); }
// the Egg Snake's shots (eggsnake.js): the angle a new one goes at, the last one's when it's fired from right where the
// player is, keeping where the boss at `hits` counts its hits; and with no boss given, whether that boss is beaten, which
// a shot asks for after the laser that fired it is gone
int sa_fixes_egg_snake(int angle, const s8 *hits) {
  static int last;
  static const s8 *boss;
  if (!hits) return boss && *boss > 7;
  if (!sa_fixes_on()) return angle;
  if (hits != boss) last = 0;
  boss = hits;
  if (angle < 0) angle = last;
  return last = angle;
}
// (the lives that stop at 255 are fixed where each life is added, by sa_fixes_life_more)
static void fixes_step(struct StagePlayer *p) {
  if (!extra_on[EXTRA_BUG_FIXES]) return;
  if (gGameStageTask && gGameMode <= 1) {
    if (p->moveState & 0x80) p->moveState &= ~0x20u;
  }
}

// in a boss's arena, nothing of the view past its walls (renderer.js blackOutside): black where the act is, as the screen's
// fade has it, over everything but the sprites drawn after it (above_black), where they are in front of the act
static void arena_black(uint32_t *out, int w, int h) {
  static uint8_t keep[GBA_MAX_W * GBA_MAX_H];
  if (w > GBA_MAX_W || h > GBA_MAX_H) return;
  __builtin_memset(keep, 0, (size_t)(w * h));
  for (int k = 0; k < above_black_n; k++) {
    int x0 = above_black[k].x, y0 = above_black[k].y, x1 = x0 + above_black[k].w, y1 = y0 + above_black[k].h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; y++) __builtin_memset(keep + y * w + x0, 1, x1 > x0 ? (size_t)(x1 - x0) : 0);
  }
  uint32_t black = 0xFF000000u;
  int cnt = gba_io[REG_BLDCNT >> 1], y = gba_io[REG_BLDY >> 1] & 31;
  // (the black is where the console would show nothing but its backdrop, outside any window: a fade to white
  // brightens it as it does the backdrop, as the whole screen's fade does, while a boss's flash, kept to its own
  // shape by the sprites' window, leaves it be)
  int windows = gba_io[REG_DISPCNT >> 1] & 0xE000, effect_here = !windows || (gba_io[REG_WINOUT >> 1] & 0x20);
  if (y > 16) y = 16;
  if ((cnt & 0xC0) == 0x80 && (cnt & 0x20) && effect_here && y) {
    // (as the kit's video.c brightens, and the JavaScript game's brightenAll)
    uint32_t c8 = (uint32_t)(0xFF * y) >> 4;
    black |= c8 << 16 | c8 << 8 | c8;
  }
  const int *c = view_drawn.clip;
  for (int py = 0; py < h; py++) {
    int row = py < c[1] || py >= c[3];
    for (int px = 0; px < w; px++) {
      if (!row && px >= c[0] && px < c[2]) continue;
      if (gba_depth[py * w + px] != 0 || !keep[py * w + px]) out[py * w + px] = black;
    }
  }
}

// the act's frame just drawn, as the one to keep showing once its tasks go
static void hold_keep(const uint32_t *out, int w, int h) {
  if (w > WIDE_MAX_W || h > WIDE_MAX_H) return;
  for (int i = 0; i < w * h; i++) held_px[i] = out[i];
  held_w = w;
  held_h = h;
  held_valid = 1;
}

// -----------------------------------------------------------------------------------------------------------------
// Composite hook called by gba.c after hardware rendering completes
static void sa_post_draw(uint32_t *out, int w, int h, int ox, int oy) {
  // Restore any temporarily hidden Sonic body OAM entries right away
  for (int i = 0; i < oam_hide.saved_count; i++) {
    gba_oam[oam_hide.indices[i] * 4] = oam_hide.attr0[i];
  }
  oam_hide.saved_count = 0;
  if (oam_kept) {
    for (int i = 0; i < 512; i++) gba_oam[i] = oam_before[i];
    oam_kept = 0;
  }
  rush_shake_done();
  if (bars_drawn) {
    // the title screen and the menus: black around the original screen (engine.js letterbox)
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
        if (y < oy || y >= oy + SCREEN_H || x < ox || x >= ox + SCREEN_W) out[y * w + x] = 0xFF000000u;
  }
  // the act's last picture, for as long as the original screen is what it was then
  if (hold_maybe) {
    if (same_screen(out, w, ox, oy)) hold_drawn = 1;
    else held_valid = 0;
  }
  hold_before = hold_drawn;
  if (hold_drawn) {
    for (int i = 0; i < w * h; i++) out[i] = held_px[i];
    return;
  }
  if (stage_drawn)
    for (int y = 0; y < SCREEN_H; y++)
      for (int x = 0; x < SCREEN_W; x++) held_screen[y * SCREEN_W + x] = out[(y + oy) * w + ox + x];
  if (!gGameStageTask || gGameMode > 1) {
    if (stage_drawn) hold_keep(out, w, h);
    return;
  }
  int boost = extra_on[EXTRA_BOOST_MODE] || extra_on[EXTRA_RUSH_BOOST];
  if (boost) boost_post_draw(out, w, h, ox, oy, 0);
  if (extra_on[EXTRA_RUSH_BOOST]) rush_post_draw(out, w, h, ox, oy);
  if (boost) boost_post_draw(out, w, h, ox, oy, 1);
  if (extra_on[EXTRA_TRICKS]) tricks_post_draw(out, w, h, ox, oy);
  if (view_drawn.clipped && view_drawn.w == w && view_drawn.h == h) arena_black(out, w, h);
  if (stage_drawn) hold_keep(out, w, h);
}

void sa_extras_init(void) {
  extras_initialized = 1;
  front_reset();
  front_shown = SA_WIDE_FRONT;
  gba_on_wide_prepare(sa_wide_prepare);
  gba_on_view_set(sa_on_view_set);
  gba_on_post_draw(sa_post_draw);
  gba_keep_depth(1);
  rush_load_tried = 0;
  rush_art_ok = 0;
  sa2_load_tried = 0;
  sa2_art_ok = 0;
  rush_on = 0;
  boost_mode = 0;
  trick_kind = TRICK_NONE;
  zero_mem(boost_bursts, sizeof boost_bursts);
}

void sa_extras_before_step(uint16_t *keys) {
  if (!keys) return;
  uint16_t k = *keys;
  rush_held = (k & (KEY_L | SA_KEY_RUSH_BOOST)) != 0;
  if (rush_held && !(rush_prev_keys & (KEY_L | SA_KEY_RUSH_BOOST))) rush_pressed = 1;
  rush_prev_keys = k;
  *keys = (uint16_t)(k & 0x3FFu);
}

void sa_extras_after_step(uint16_t raw_keys) {
  if (!extras_initialized) return;
  // (an act's end starts the screens before the next one over)
  if (gGameStageTask) front_reset();
  front_shown = front_made;
  int any = 0;
  for (int i = 0; i < EXTRA_COUNT; i++) if (extra_on[i]) { any = 1; break; }
  if (!any) return;

  fixes_step(&gStagePlayer);
  rush_step(&gStagePlayer);
  sa_bg_shake_again(rush_made.shake);
  bg_asked.update = NULL;
  bg_shown = bg_made;
  boost_mode_step(&gStagePlayer);
  tricks_step(&gStagePlayer, raw_keys);
}

#endif
