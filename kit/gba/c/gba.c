// The Game Boy Advance's part of what the page calls, by name, to run a game in C (game.js as WebAssembly, native.c on
// a computer): starting it, its frames, drawing them with the video hardware, and showing the proof tools what that
// hardware holds. The copy, the save memory, the start point's words and memory are what every console's kit in C
// shares (kit/c/kit.c).

#include "gba.h"
#include "kit.h"
#include "page.h"
#include "sound.h"

static int req_w = SCREEN_W, req_h = SCREEN_H;
static GbaWideView frame_wide;
static int cur_w = SCREEN_W, cur_h = SCREEN_H;
static int frame_started;
static void (*wide_prepare_fn)(GbaWideView *view);
static int (*view_set_fn)(int width, int height);
static void (*post_draw_fn)(uint32_t *out, int w, int h, int ox, int oy);

static void clamp_view_size(int *w, int *h) {
  int vw = *w, vh = *h;
  if (vw <= 0 || vh <= 0) { *w = SCREEN_W; *h = SCREEN_H; return; }
  if (vw < SCREEN_W) vw = SCREEN_W;
  if (vw > GBA_MAX_W) vw = GBA_MAX_W;
  if (vh < SCREEN_H) vh = SCREEN_H;
  if (vh > GBA_MAX_H) vh = GBA_MAX_H;
  *w = vw & ~1;
  *h = vh & ~1;
}

int gba_view_width(void) { return req_w; }
int gba_view_height(void) { return req_h; }
void gba_on_wide_prepare(void (*fn)(GbaWideView *view)) { wide_prepare_fn = fn; }
void gba_on_view_set(int (*fn)(int width, int height)) { view_set_fn = fn; }
void gba_on_post_draw(void (*fn)(uint32_t *out, int w, int h, int ox, int oy)) { post_draw_fn = fn; }

static void prepare_frame_view(void) {
  if (frame_started) return;
  __builtin_memset(&frame_wide, 0, sizeof frame_wide);
  frame_wide.w = SCREEN_W;
  frame_wide.h = SCREEN_H;
  if (wide_prepare_fn) wide_prepare_fn(&frame_wide);
  clamp_view_size(&frame_wide.w, &frame_wide.h);
  cur_w = frame_wide.w;
  cur_h = frame_wide.h;
  gba_set_wide((cur_w > SCREEN_W || cur_h > SCREEN_H) ? &frame_wide : NULL);
  (void)kit_screen(cur_w, cur_h);
  frame_started = 1;
}

/** Starts the game. */
EXPORT("dp_start") void dp_start(void) {
  req_w = SCREEN_W;
  req_h = SCREEN_H;
  cur_w = SCREEN_W;
  cur_h = SCREEN_H;
  frame_started = 0;
  gba_set_wide(NULL);
  kit_screen(SCREEN_W, SCREEN_H);
  game_start();
}
// the buttons the frame's V-blank finds held, when the page has said, and the frame's own
static uint16_t vblankKeys, stepKeys;
static int vblankKeysGiven;
uint16_t gba_vblank_keys(void) { return vblankKeysGiven ? vblankKeys : stepKeys; }
/** The buttons the next frame's step will find held at its V-blank, said before it runs. */
EXPORT("dp_vblank_keys") void dp_vblank_keys(uint32_t keys) {
  vblankKeys = (uint16_t)keys;
  vblankKeysGiven = 1;
}
/** Sets the requested screen view dimensions (240x160 default, or wider/taller for widescreen). */
EXPORT("dp_view_set") int dp_view_set(int width, int height) {
  clamp_view_size(&width, &height);
  req_w = width;
  req_h = height;
  if (view_set_fn) (void)view_set_fn(req_w, req_h);
  return 1;
}
/** Runs one frame with the buttons in `keys` held. */
EXPORT("dp_step") void dp_step(uint32_t keys) {
  stepKeys = (uint16_t)keys;
  game_step((uint16_t)keys);
  if (kit_frame_paused()) return;   // partway through its frame, for the link cable (link.c)
  vblankKeysGiven = 0;
  gba_sound_frame_done();
}
/** Draws the frame, and gives where its `cur_w` × `cur_h` words are. */
EXPORT("dp_draw") uint32_t *dp_draw(void) {
  prepare_frame_view();
  uint32_t *screen = kit_screen(cur_w, cur_h);
  gba_draw_frame(screen);
  if (post_draw_fn) {
    int ox, oy;
    gba_wide_origin(&frame_wide, &ox, &oy);
    post_draw_fn(screen, cur_w, cur_h, ox, oy);
  }
  frame_started = 0;
  return screen;
}
void gba_draw_line_now(int y) {
  prepare_frame_view();
  gba_draw_lines_to(y, kit_screen(cur_w, cur_h));
}
/** Where the video hardware is, for the page to show the proof tools what it holds (proof.js `video`). */
EXPORT("dp_vram") uint8_t *dp_vram(void) { return gba_vram; }
EXPORT("dp_pal") uint16_t *dp_pal(void) { return gba_pal; }
EXPORT("dp_oam") uint16_t *dp_oam(void) { return gba_oam; }
EXPORT("dp_io") uint16_t *dp_io(void) { return gba_io; }

// LZ77UnCompWram and LZ77UnCompVram: a header of the kind, 0x10, and the unpacked size, then groups of a flag byte and eight pieces,
// each a byte as it is, or, with its flag set, a copy of 3 to 18 bytes from 1 to 4096 bytes back: the first byte holds
// the length less 3 and the distance's top bits, the second the rest of the distance less 1. `put` writes a byte and
// `got` reads one back, from wherever the unpacked bytes go.
static uint32_t lz77(const uint8_t *src, uint32_t srcSize, uint32_t max, void (*put)(void *, uint32_t, uint8_t),
                     uint8_t (*got)(void *, uint32_t), void *to) {
  // the BIOS never looks at the header's first byte, the kind, and some games' data has another there
  if (srcSize < 4) return 0;
  uint32_t size = src[1] | src[2] << 8 | (uint32_t)src[3] << 16, at = 4, out = 0;
  if (size > max) size = max;
  while (out < size && at < srcSize) {
    uint8_t flags = src[at++];
    for (int bit = 0x80; bit && out < size; bit >>= 1) {
      if (!(flags & bit)) {
        if (at >= srcSize) return out;
        put(to, out++, src[at++]);
        continue;
      }
      if (at + 1 >= srcSize) return out;
      uint32_t length = (src[at] >> 4) + 3, back = ((src[at] & 0xF) << 8 | src[at + 1]) + 1;
      at += 2;
      if (back > out) return out;
      for (; length && out < size; length--, out++) put(to, out, got(to, out - back));
    }
  }
  return out;
}

static void put_ram(void *to, uint32_t at, uint8_t b) { ((uint8_t *)to)[at] = b; }
static uint8_t got_ram(void *to, uint32_t at) { return ((uint8_t *)to)[at]; }
uint32_t gba_lz77(const uint8_t *src, uint32_t srcSize, uint8_t *dst, uint32_t max) {
  return lz77(src, srcSize, max, put_ram, got_ram, dst);
}

// into VRAM: each even byte waits until the odd one after it makes a halfword
typedef struct { uint32_t base; uint8_t even; } VramOut;
static void put_vram(void *to, uint32_t at, uint8_t b) {
  VramOut *v = to;
  uint32_t a = v->base + at;
  if (!(a & 1)) { v->even = b; return; }
  if (a < sizeof gba_vram) { gba_vram[a - 1] = v->even; gba_vram[a] = b; }
}
static uint8_t got_vram(void *to, uint32_t at) {
  uint32_t a = ((VramOut *)to)->base + at;
  return a < sizeof gba_vram ? gba_vram[a] : 0;
}
uint32_t gba_lz77_vram(const uint8_t *src, uint32_t srcSize, uint32_t at) {
  VramOut v = { at, 0 };
  return at < sizeof gba_vram ? lz77(src, srcSize, sizeof gba_vram - at, put_vram, got_vram, &v) : 0;
}

// The BIOS's Sqrt and ArcTan2 (gba.h)
int gba_sqrt(uint32_t n) {
  uint32_t r = 0, bit = 1u << 30;
  while (bit > n) bit >>= 2;
  while (bit) {
    if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; } else r >>= 1;
    bit >>= 2;
  }
  return (int)r;
}

// the BIOS's ArcTan, which ArcTan2 calls
static int arctan(int i) {
  int a = -(i * i >> 14), b = (0xA9 * a >> 14) + 0x390;
  b = (b * a >> 14) + 0x91C;
  b = (b * a >> 14) + 0xFB6;
  b = (b * a >> 14) + 0x16AA;
  b = (b * a >> 14) + 0x2081;
  b = (b * a >> 14) + 0x3651;
  b = (b * a >> 14) + 0xA2F9;
  return i * b >> 16;
}
int gba_arctan2(int x, int y) {
  if (!y) return x >= 0 ? 0 : 0x8000;
  if (!x) return y >= 0 ? 0x4000 : 0xC000;
  if (y >= 0) {
    if (x >= 0) { if (x >= y) return arctan((y << 14) / x); }
    else if (-x >= y) return arctan((y << 14) / x) + 0x8000;
    return 0x4000 - arctan((x << 14) / y);
  }
  if (x <= 0) { if (-x > -y) return arctan((y << 14) / x) + 0x8000; }
  else if (x >= -y) return arctan((y << 14) / x) + 0x10000;
  return 0xC000 - arctan((x << 14) / y);
}
