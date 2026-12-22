// Casino Paradise's background: its sky and sea, its bands of greenery and its railing, each band moved faster than
// the one above it as the camera moves, by the H-blank's copy, and fireworks going off in its sky now and then.
#include "core.h"
#include "stage_init.h"
#include "sprite.h"
#include "task.h"
#include "time.h"
#include "casino_paradise_bg.h"
#include "extra_hooks.h"

s32 Div(s32 num, s32 denom);
struct Task *PlayerCreateEffect(s16 x, s16 y, u8 flags, s8 playerId, void (*main)(void),
                                void (*destructor)(struct Task *));
void TaskDestructor_PlayerEffect(struct Task *t);

#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)

/** A firework's sprite: its animation, its variant and the tiles it takes. */
struct FireworkTiles {
  /* 0x00 */ u16 anim;
  /* 0x02 */ u8 variant;
  /* 0x03 */ u8 numTiles;
};

/** The two fireworks, small and big. */
extern const struct FireworkTiles gUnknown_084A6C38[2];

/** A firework, in the task of a player's effect (stage_player_effects.c): its place against the background, and its
 *  sprite. */
struct Firework {
  /* 0x00 */ s32 x;
  /* 0x04 */ s32 y;
  /* 0x08 */ u8 filler8[0x10];
  /* 0x18 */ struct Sprite s;
};

// the sprite drawn mirrored across, and upside down
#define SPRITE_FLIP_X 0x400
#define SPRITE_FLIP_Y 0x800
// the sprite keeps its own colours, and its own tiles, not those its animation loads
#define SPRITE_OWN_PALETTE 0x40000
#define SPRITE_OWN_TILES 0x80000
// the register the H-blank's copy writes each line, background 3's place across and down
#define REG_BG3HOFS 0x0400001C
// the lines of the background's map where each band starts: the greenery's four, the railing, and the map's end
#define BG_LINE_GREENERY_0 134
#define BG_LINE_GREENERY_1 140
#define BG_LINE_GREENERY_2 152
#define BG_LINE_GREENERY_3 168
#define BG_LINE_RAILING 192
#define BG_LINE_END 256
// how far the background moves across the whole stage, in pixels (and down it, 96 lines, worked out below as 64 and
// 32)
#define BG_SCROLL_X 16
// how far left and up a firework can be from the screen's corner, in pixels
#define FIREWORK_LEFT 8
#define FIREWORK_UP 32

/** Each line of a band of the background from its map's line `top` down to `bottom` that's on the screen, from
 *  `offsets`, moved by `value`. */
#define BAND(top, bottom)                       \
  {                                             \
    line = (top) - scrollY;                     \
    offsets += line;                            \
    for (i = 0; i < (bottom) - (top); i++) {    \
      if (line + i >= 0) {                      \
        if (line + i >= DISPLAY_HEIGHT) {       \
          break;                                \
        }                                       \
        *offsets++ = value;                     \
      }                                         \
    }                                           \
  }

// (for the console's time: a division by the BIOS's stub at 0x080997E4, its swi and its way back, and a band's lines
// as the original goes through them)
#ifdef MATCHING
#define BG_DIV_TIME(num, denom)
#define BAND_TIME(c, line, last)
#else
#define BG_DIV_TIME(num, denom)                                                                                   \
  do {                                                                                                            \
    if (gba_clock_swi(0x080997E4, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK); \
  } while (0)
#define BAND_TIME(c, line, last) band_time((c), (line), (last), (u32)gBgOffsetsHBlankPrimary + 4 * (line))

/** A band's lines from its first's test against the screen's top, at `c`, which the run before it ends with: each
 *  line's tests, its store from `store` on where it's on the screen, and the test whether the band has more, to its
 *  end at `c + 26`. Its last line is `last` after its first. */
static void band_time(u32 c, s32 line, s32 last, u32 store) {
  s32 i = 0;
  u32 at, to, next;

  if (line < 0) {
    at = c + 10;
  } else if (line > DISPLAY_HEIGHT - 1) {
    TIME(c + 4, c + 6, c + 27);
    return;
  } else {
    TIME(c + 4, c + 6, c + 9);
    at = c + 8;
  }
  for (;;) {
    i++;
    if (i > last) {
      to = c + 14;
      next = c + 27;
    } else if (line + i < 0) {
      to = c + 20;
      next = c + 11;
    } else {
      to = c + 24;
      next = line + i > DISPLAY_HEIGHT - 1 ? c + 27 : c + 9;
    }
    if (at == c + 8) {
      TIME(c + 8, to, next, store);
      store += 4;
    } else {
      TIME(c + 10, to, next);
    }
    if (next == c + 27) return;
    at = next - 1;
  }
}
#endif

/** Task_UpdateFireworkAnimation, 0x0803E9F0: a frame of a firework, gone once its animation has ended, or else where
 *  its place against the background is on the screen, its tiles and colours loaded by its animation, and drawn four
 *  times, straight and mirrored across, down, and both. */
void Task_UpdateFireworkAnimation(void) {
  struct Firework *firework = TASK_DATA(gCurTask);
  struct Sprite *s = &firework->s;
  struct StageCamera *cam = &gStageCamera;

  TIME(0x0803E9F0, 0x0803EA0E, s->frameFlags & SPRITE_FLAG_ANIM_OVER ? 0x0803EA11 : 0x0803EA21, IW, IW, IW);
  if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
    TIME(0x0803EA10, 0x0803EA14, 0x08001621);
    TaskDestroy(gCurTask);
    TIME(0x0803EA16, 0x0803EA16, 0x0803EA7F);
    TIME(0x0803EA7E, 0x0803EA82, BACK);
    return;
  }

  s->x = firework->x - cam->unk28;
  s->y = firework->y - cam->unk2A;
#ifndef MATCHING
  sa_wide_bg_sprite(&s->x, &s->y);
#endif

  s->frameFlags &= ~(SPRITE_OWN_PALETTE | SPRITE_OWN_TILES);
  TIME(0x0803EA20, 0x0803EA3A, 0x080034CD, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  s->frameFlags |= (SPRITE_OWN_PALETTE | SPRITE_OWN_TILES);

  s->frameFlags &= ~(SPRITE_FLIP_X | SPRITE_FLIP_Y);
  TIME(0x0803EA3C, 0x0803EA4E, 0x08004159, IW, IW);
  DisplaySprite(s);

  s->frameFlags ^= SPRITE_FLIP_X;
  TIME(0x0803EA50, 0x0803EA5E, 0x08004159, IW, IW);
  DisplaySprite(s);

  s->frameFlags ^= SPRITE_FLIP_X;
  s->frameFlags ^= SPRITE_FLIP_Y;
  TIME(0x0803EA60, 0x0803EA70, 0x08004159, IW, IW);
  DisplaySprite(s);

  s->frameFlags ^= SPRITE_FLIP_X;
  TIME(0x0803EA72, 0x0803EA7C, 0x08004159, IW, IW);
  DisplaySprite(s);
  TIME(0x0803EA7E, 0x0803EA82, BACK);
}

/** StageBgUpdate_Zone3Acts12, 0x0803EA8C: Casino Paradise's background, background 3, moved across by up to 16
 *  pixels as the camera crosses the stage, and down by up to 96 lines as it goes down it. Each of its lines is then
 *  moved by the H-blank's copy: its sky and sea as they are, and below them, from its greenery down to its railing,
 *  each band faster than the one above it, from a 32nd of the camera's speed to a half. One frame in four, now and
 *  then, a small or big firework goes off somewhere in its sky. */
void StageBgUpdate_Zone3Acts12(s32 x, s32 y) {
  struct StageCamera *cam = &gStageCamera;
  const struct Collision *collision;
  s32 scrollX, scrollY;
  s32 line;
  s32 value;
  u32 *offsets;
  s32 i;

  x -= cam->unk10;
  y -= cam->unk12;

  collision = gRefCollision;

  TIME(0x0803EA8C, 0x0803EABA, 0x080997E5, IW, IW, IW, (u32)collision);
  BG_DIV_TIME(x * BG_SCROLL_X, collision->pxWidth - 240);
  gBgScrollRegs[3][0] = cam->unk28 = scrollX = Div(x * BG_SCROLL_X, collision->pxWidth - 240);
  TIME(0x0803EABC, 0x0803EAD4, 0x080997E5, IW, IW, (u32)collision);
  BG_DIV_TIME((y << 6) + (y << 5), collision->pxHeight - DISPLAY_HEIGHT);
  gBgScrollRegs[3][1] = cam->unk2A = scrollY = Div((y << 6) + (y << 5), collision->pxHeight - DISPLAY_HEIGHT);

  value = (scrollY << 16) | scrollX;

  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)REG_BG3HOFS;
  gHBlankCopySize = 4;

  // every line as the background is, then the bands below its sea, each from its own line (the first band is gone
  // over again by the second, as the original does)
  offsets = gBgOffsetsHBlankPrimary;
  DMA3_FILL32(value, offsets, DISPLAY_HEIGHT * sizeof(value));
  value = (scrollY << 16) | ((scrollX + (x >> 6)) & 0xFF);
  BAND(BG_LINE_GREENERY_0, BG_LINE_GREENERY_1);
  TIME(0x0803EAD6, 0x0803EB28, line < 0 ? 0x0803EB31 : 0x0803EB2B, IW, IW, IW, IW, IW, IW, IW, DMA3);
  BAND_TIME(0x0803EB26, line, BG_LINE_GREENERY_1 - BG_LINE_GREENERY_0 - 1);

  offsets = gBgOffsetsHBlankPrimary;
  value = (scrollY << 16) | ((scrollX + (x >> 5)) & 0xFF);
  BAND(BG_LINE_GREENERY_0, BG_LINE_GREENERY_1);
  TIME(0x0803EB40, 0x0803EB6E, line < 0 ? 0x0803EB77 : 0x0803EB71, IW);
  BAND_TIME(0x0803EB6C, line, BG_LINE_GREENERY_1 - BG_LINE_GREENERY_0 - 1);

  offsets = gBgOffsetsHBlankPrimary;
  value = (scrollY << 16) | ((scrollX + (x >> 4)) & 0xFF);
  BAND(BG_LINE_GREENERY_1, BG_LINE_GREENERY_2);
  TIME(0x0803EB86, 0x0803EBA2, line < 0 ? 0x0803EBAB : 0x0803EBA5, IW);
  BAND_TIME(0x0803EBA0, line, BG_LINE_GREENERY_2 - BG_LINE_GREENERY_1 - 1);

  offsets = gBgOffsetsHBlankPrimary;
  value = (scrollY << 16) | ((scrollX + (x >> 3)) & 0xFF);
  BAND(BG_LINE_GREENERY_2, BG_LINE_GREENERY_3);
  TIME(0x0803EBBA, 0x0803EBD6, line < 0 ? 0x0803EBDF : 0x0803EBD9, IW);
  BAND_TIME(0x0803EBD4, line, BG_LINE_GREENERY_3 - BG_LINE_GREENERY_2 - 1);

  offsets = gBgOffsetsHBlankPrimary;
  value = (scrollY << 16) | ((scrollX + (x >> 2)) & 0xFF);
  BAND(BG_LINE_GREENERY_3, BG_LINE_RAILING);
  TIME(0x0803EBEE, 0x0803EC0A, line < 0 ? 0x0803EC13 : 0x0803EC0D, IW);
  BAND_TIME(0x0803EC08, line, BG_LINE_RAILING - BG_LINE_GREENERY_3 - 1);

  offsets = gBgOffsetsHBlankPrimary;
  value = (scrollY << 16) | ((scrollX + (x >> 1)) & 0xFF);
  BAND(BG_LINE_RAILING, BG_LINE_END);
  TIME(0x0803EC22, 0x0803EC3E, line < 0 ? 0x0803EC47 : 0x0803EC41, IW);
  BAND_TIME(0x0803EC3C, line, BG_LINE_END - BG_LINE_RAILING - 1);

  // (for the console's time: the frame's count, and one frame in four the random number's first step, its multiply by
  // the number as it was)
#ifndef MATCHING
  {
    u32 seed = gPseudoRandom;
    if (gUnknown_03005120 % 4u != 0) {
      TIME(0x0803EC56, 0x0803EC60, 0x0803ECEF, IW);
    } else {
      TIME(0x0803EC56, 0x0803EC60, 0x0803EC63, IW);
      TIME(0x0803EC62, 0x0803EC78, ((seed * 0x196225 + 0x3C6EF35F) & 0x700) != 0 ? 0x0803ECEF : 0x0803EC7B, IW, seed, IW);
    }
  }
#endif
  if ((gUnknown_03005120 % 4u) == 0 && (PseudoRandom32() & 0x700) == 0) {
    struct Task *t;
    struct Firework *firework;
    struct Sprite *s;
#ifndef MATCHING
    u32 seed = gPseudoRandom;
#endif
    s32 fireworkX = ((PseudoRandom32() & 0xFF00) >> 8) - FIREWORK_LEFT;
    s32 fireworkY = ((PseudoRandom32() & 0x7F00) >> 8) - FIREWORK_UP;
    u8 kind = (PseudoRandom32() & 0x100) >> 8;
    const struct FireworkTiles *tiles = &gUnknown_084A6C38[kind];

    // (for the console's time: the random number's next three steps, each a multiply by the number as it was, and
    // the last kept)
    TIME(0x0803EC7A, 0x0803ECC6, 0x080403A9, seed, seed * 0x196225 + 0x3C6EF35F,
         (seed * 0x196225 + 0x3C6EF35F) * 0x196225 + 0x3C6EF35F, IW);
    t = PlayerCreateEffect(fireworkX, fireworkY, 0, 0, CODE(Task_UpdateFireworkAnimation),
                           CODE(TaskDestructor_PlayerEffect));
    firework = TASK_DATA(t);
    s = &firework->s;

    TIME(0x0803ECC8, 0x0803ECD2, 0x08006B55, IW, ROM);
    s->graphics.dest = VramMalloc(tiles->numTiles);
    s->graphics.anim = tiles->anim;
    s->variant = tiles->variant;
    s->oamFlags = SPRITE_OAM_ORDER(31);
    s->frameFlags = SPRITE_PRIORITY(3);
    TIME(0x0803ECD4, 0x0803ECEC, 0x0803ECEF, IW, ROM, IW, ROM, IW, IW, IW);
  }
  TIME(0x0803ECEE, 0x0803ECFC, BACK);
}
