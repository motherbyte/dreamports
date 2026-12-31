// Sprites and their animations.
#include "core.h"
#include "sprite.h"
#include "time.h"

// A frame's size or offset, a halfword, read by the original's load at `pc` (in Thumb code). A sprite made in memory
// a finished task left still has that one's frame until its animation gives it one, and the pointer can lead where the
// console has no memory, where the load reads the code after it (kit/gba/c/README.md, Where the console has no memory).
#ifdef MATCHING
#define FRAME_SIZE(at, pc) (*(at))
#else
#include "bus.h"
#define FRAME_SIZE(at, pc) ((u16)gba_load16((u32)(at), (pc) | 1))
#endif

/** animCmd_JumpBack, 0x08004AF0: the animation goes back as many words as the command says, and goes on. */
s32 animCmd_JumpBack(void *cursor, struct Sprite *s) {
  struct ACmdJumpBack *cmd = cursor;

  s->animCursor -= cmd->offset;
  TIME(0x08004AF0, 0x08004AFA, BACK, (u32)cmd, (u32)s, (u32)s);
  return 1;
}

/** animCmd_End, 0x08004AFC: the animation is over. */
s32 animCmd_End(void *cursor, struct Sprite *s) {
  s->frameFlags |= SPRITE_FLAG_ANIM_OVER;
  TIME(0x08004AFC, 0x08004B08, BACK, (u32)s, (u32)s);
  return 0;
}

/** The animation command that plays a sound: its number, then the sound's. */
struct ACmdPlaySoundEffect {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ u16 songId;
};

/** animCmd_PlaySoundEffect, 0x08004B0C: the animation plays a sound, and goes on past the command's two words. */
s32 animCmd_PlaySoundEffect(void *cursor, struct Sprite *s) {
  struct ACmdPlaySoundEffect *cmd = cursor;

  s->animCursor += 2;
  TIME(0x08004B0C, 0x08004B18, 0x080977E5u, (u32)s, (u32)s, (u32)cmd);
  m4aSongNumStart(cmd->songId);
  TIME(0x08004B1A, 0x08004B1E, BACK);
  return 1;
}

/** How a sprite is turned, stretched and placed: TransformSprite's second value, as the player's sprite info starts. */
struct SpriteTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
};

extern const s16 gSineTable[1280];
s32 Div(s32 num, s32 denom);
void *memcpy(void *dest, const void *src, unsigned long n);
// the eighth of the turn each octant starts at, by whether x and y are below zero and which is larger, and in its
// lowest bit whether the angle counts back from the eighth's end
extern const u8 sOctantEighths[8];

/** sa2__sub_8004418, 0x0800338C, Sonic Advance 2's sub_8004418 as the decompilation names it: the angle, of the sine
 *  table's 1024, from the origin to the point (x, y), or -1 at the origin itself. The smaller side over the larger,
 *  halved, gives a fraction of an eighth of the turn, and the octant the point is in, counted from the table the
 *  original keeps, says which eighth and whether it counts back from the eighth's end. */
s16 sa2__sub_8004418(s16 x, s16 y) {
  s16 fraction;
  s32 result;
  u8 octant = 0;
  u8 eighths[8];
#ifndef MATCHING
  int divided = 0;
#endif

  memcpy(eighths, sOctantEighths, sizeof(eighths));
#ifndef MATCHING
  {
    // memcpy's byte by byte copy of the 8 bytes, from the cartridge to the stack
    int k;
    TIME(0x0800338C, 0x080033A2, 0x0809B2C5u);
    TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305u);
    TIME(0x0809B304, 0x0809B30E, 0x0809B311u);
    for (k = 0; k < 8; k++) TIME(0x0809B310, 0x0809B31C, k < 7 ? 0x0809B311u : 0x0809B31Fu, ROM, IW);
    TIME(0x0809B31E, 0x0809B320, BACK);
  }
#endif

  TIME(0x080033A4, 0x080033B2, (x | y) == 0 ? 0x080033B5u : 0x080033C1u);
  if ((x | y) == 0) {
    result = -1;
    TIME(0x080033B4, 0x080033B8, 0x08003443u);
    TIME(0x08003442, 0x08003448, BACK);
  } else {
    TIME(0x080033C0, 0x080033C2, x > 0 ? 0x080033CDu : 0x080033C5u);
    if (x <= 0) {
      x = -x;
      octant = 4;
      TIME(0x080033C4, 0x080033CA, 0x080033CDu);
    }
    TIME(0x080033CC, 0x080033CE, y > 0 ? 0x080033DDu : 0x080033D1u);
    if (y <= 0) {
      y = -y;
      octant += 2;
      TIME(0x080033D0, 0x080033DA, 0x080033DDu);
    }
    TIME(0x080033DC, 0x080033E6, x < y ? 0x080033FDu : 0x080033E9u);
    if (x >= y) {
      y *= 128;
      TIME(0x080033E8, 0x080033EE, x != 0 ? 0x080033F5u : 0x080033F1u);
      if (x == 0) {
        fraction = y;
        TIME(0x080033F0, 0x080033F2, 0x0800341Bu);
      } else {
        fraction = y / x;
        TIME(0x080033F4, 0x080033FA, 0x08003413u);
        TIME(0x08003412, 0x08003414, 0x08099881u);
#ifndef MATCHING
        gba_clock_divsi3(0x08099880, y, x, BACK);
        divided = 1;
#endif
      }
    } else {
      octant += 1;
      x *= 128;
      TIME(0x080033FC, 0x08003408, y != 0 ? 0x0800340Fu : 0x0800340Bu);
      if (y == 0) {
        fraction = x;
        TIME(0x0800340A, 0x0800340C, 0x0800341Bu);
      } else {
        fraction = x / y;
        TIME(0x0800340E, 0x08003414, 0x08099881u);
#ifndef MATCHING
        gba_clock_divsi3(0x08099880, x, y, BACK);
        divided = 1;
#endif
      }
    }
#ifndef MATCHING
    // after the division its result is made a halfword, and the octant's entry read from the stack
    if (divided) TIME(0x08003416, 0x08003426, (eighths[octant] & 1) ? 0x08003429u : 0x08003435u, IW);
    else TIME(0x0800341A, 0x08003426, (eighths[octant] & 1) ? 0x08003429u : 0x08003435u, IW);
#endif

    if (eighths[octant] & 1) {
      fraction = 128 - fraction;
      TIME(0x08003428, 0x08003432, 0x08003435u);
    }

    {
      s32 start = eighths[octant] * 128;
      fraction += start;
      result = ((u32)(fraction << 22) >> 22);
    }
    TIME(0x08003434, 0x08003448, BACK, IW);
  }

  return result;
}

/** The halfword of the turn and stretch values `which` (0 to 3) of set `set` in the OAM buffer. */
#define AFFINE_PARAM(set, which) (*(s16 *)&gOamBuffer[(set) * 4 + (which)].fractional)

/** SetAffineParams, 0x08003710, Sonic Advance 2's sub_80047A0 as the decompilation names it: the console's turn and
 *  stretch values of set `set`, for a turn of `angle`, of the sine table's 1024, and the stretches `scaleX` and
 *  `scaleY`, in 256ths. */
void SetAffineParams(u16 angle, s16 scaleX, s16 scaleY, u16 set) {
  s16 *param = &AFFINE_PARAM(set, 0);
  s16 res;

  res = Div(0x10000, scaleX);
  param[0 * 4] = ((gSineTable[angle + 256] >> 6) * res) >> 8;

  res = Div(0x10000, scaleX);
  param[1 * 4] = ((gSineTable[angle] >> 6) * res) >> 8;

  res = Div(0x10000, scaleY);
  param[2 * 4] = ((-gSineTable[angle] >> 6) * res) >> 8;

  res = Div(0x10000, scaleY);
  param[3 * 4] = ((gSineTable[angle + 256] >> 6) * res) >> 8;
}

// (for the console's time: a division by the BIOS's stub at 0x080997E4, its swi and its way back)
#ifdef MATCHING
#define SPRITE_DIV_TIME(num, denom)
#else
#define SPRITE_DIV_TIME(num, denom)                                                                               \
  do {                                                                                                            \
    if (gba_clock_swi(0x080997E4, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK); \
  } while (0)
#endif

/** TransformSprite, 0x080037D0: a sprite turned by its rotation and stretched by its two scales, its set of the
 *  console's turn and stretch values worked out, and its place moved so it turns about its frame's own offset. */
void TransformSprite(struct Sprite *s, struct SpriteTransform *transform) {
  const struct SpriteDimensions *dims = s->dimensions;
  u16 set;
  s16 cosine, sine;
  s16 scaleX, scaleY;
  s16 m[4];
  s16 inverse;
  s32 posX, posY;
  s32 fromX, fromY;
  u16 width, height;
#ifndef MATCHING
  // (for the console's time: where the sprite, its turn and stretch and its frame's sizes are; the original keeps its
  // values on the stack, which is the fast work memory, and the console's turn and stretch values are there too)
  u32 sAt = (u32)s, tAt = (u32)transform, dAt = (u32)dims;

  TIME(0x080037D0, 0x080037E8, dims == (const struct SpriteDimensions *)-1 ? 0x080037EB : 0x080037ED, sAt);
  if (dims == (const struct SpriteDimensions *)-1) {
    TIME(0x080037EA, 0x080037EA, 0x08003A1B);
    TIME(0x08003A1A, 0x08003A28, BACK);
  }
#endif

  if (dims == (const struct SpriteDimensions *)-1) return;

  set = s->frameFlags & 0x1F;
  cosine = gSineTable[(transform->rotation & 0x3FF) + 256] >> 6;
  sine = gSineTable[transform->rotation & 0x3FF] >> 6;
  scaleX = transform->scaleX;
  scaleY = transform->scaleY;
  TIME(0x080037EC, 0x08003854, 0x080997E5, sAt, IW, IW, tAt, ROM, IW, ROM, IW, tAt, IW, tAt, IW, IW);

  // the console's values undo the stretch: one over each scale, turned
  SPRITE_DIV_TIME(0x10000, scaleX);
  inverse = Div(0x10000, scaleX);
  AFFINE_PARAM(set, 0) = (cosine * inverse) >> 8;
  TIME(0x08003856, 0x08003872, 0x080997E5, IW, (u32)inverse, IW, IW);
  SPRITE_DIV_TIME(0x10000, scaleX);
  inverse = Div(0x10000, scaleX);
  AFFINE_PARAM(set, 1) = (sine * inverse) >> 8;
  TIME(0x08003874, 0x08003892, 0x080997E5, IW, (u32)inverse, IW, IW);
  SPRITE_DIV_TIME(0x10000, scaleY);
  inverse = Div(0x10000, scaleY);
  AFFINE_PARAM(set, 2) = (-sine * inverse) >> 8;
  TIME(0x08003894, 0x080038B4, 0x080997E5, IW, (u32)inverse, IW, IW);
  SPRITE_DIV_TIME(0x10000, scaleY);
  inverse = Div(0x10000, scaleY);
  AFFINE_PARAM(set, 3) = (cosine * inverse) >> 8;

  // the sprite's own turn and stretch, by the scales' sizes, to move its place by
  if (transform->scaleX < 0) scaleX = -transform->scaleX;
  if (transform->scaleY < 0) scaleY = -transform->scaleY;
#ifndef MATCHING
  TIME(0x080038B6, 0x080038D0, transform->scaleX < 0 ? 0x080038D3 : 0x080038D7, IW, (u32)inverse, IW, tAt, tAt);
  if (transform->scaleX < 0) TIME(0x080038D2, 0x080038D4, 0x080038D7, IW);
  TIME(0x080038D6, 0x080038E0, transform->scaleY < 0 ? 0x080038E3 : 0x080038EB, tAt, tAt);
  if (transform->scaleY < 0) TIME(0x080038E2, 0x080038E8, 0x080038EB, IW);
#endif
  m[0] = (cosine * scaleX) >> 8;
  m[1] = (-sine * scaleX) >> 8;
  m[2] = (sine * scaleY) >> 8;
  m[3] = (cosine * scaleY) >> 8;

  posX = transform->x;
  posY = transform->y;
  // (the original also keeps a turn and stretch of none on the stack here, four stores no one reads)
  TIME(0x080038EA, 0x08003978, transform->scaleX > 0 ? 0x0800397B : 0x08003991, IW, IW, (u32)scaleX, IW, IW, IW,
       (u32)scaleX, IW, IW, IW, (u32)scaleY, IW, IW, IW, (u32)scaleY, IW, IW, IW, IW, IW, tAt, tAt);

  // the frame's offset, from its other side when it's flipped
  if (transform->scaleX > 0) {
    fromX = (s16)FRAME_SIZE(&dims->offsetX, 0x0800397C);
    width = FRAME_SIZE(&dims->width, 0x0800397E);
  } else {
    width = FRAME_SIZE(&dims->width, 0x08003992);
    fromX = (s16)(width - FRAME_SIZE(&dims->offsetX, 0x08003994));
  }
#ifndef MATCHING
  if (transform->scaleX > 0) TIME(0x0800397A, 0x08003980, 0x0800399F, dAt, dAt);
  else TIME(0x08003990, 0x0800399C, 0x0800399F, dAt, dAt);
  TIME(0x0800399E, 0x080039A4, transform->scaleY > 0 ? 0x080039A7 : 0x080039AF);
#endif
  if (transform->scaleY > 0) {
    fromY = (s16)FRAME_SIZE(&dims->offsetY, 0x080039A8);
    height = FRAME_SIZE(&dims->height, 0x080039AA);
  } else {
    height = FRAME_SIZE(&dims->height, 0x080039B0);
    fromY = (s16)(height - FRAME_SIZE(&dims->offsetY, 0x080039B2));
  }
#ifndef MATCHING
  if (transform->scaleY > 0) TIME(0x080039A6, 0x080039AC, 0x080039BD, dAt, dAt);
  else TIME(0x080039AE, 0x080039BA, 0x080039BD, dAt, dAt);
#endif
  fromX -= width >> 1;
  fromY -= height >> 1;

  posX -= (m[0] * fromX + m[1] * fromY + ((width >> 1) << 8)) >> 8;
  posY -= (m[2] * fromX + m[3] * fromY + ((height >> 1) << 8)) >> 8;
  s->x = posX;
  s->y = posY;
  TIME(0x080039BC, 0x08003A28, BACK, IW, (u32)m[0], IW, (u32)m[1], IW, (u32)m[2], IW, (u32)m[3], sAt, sAt);
}

/** UnusedTransform, 0x08003A2C, as the decompilation names it, though the Egg Hammer Tank's arm and hammer use it:
 *  TransformSprite with a turn, a stretch and a place shared by several sprites as well: a sprite turned by its
 *  rotation and the shared angle, stretched by its scales and the shared ones, its set of the console's turn and
 *  stretch values worked out, and its place, from the point the sprites turn about, moved to where the shared turn
 *  and stretch take it, then so it turns about its frame's own offset. */
void UnusedTransform(struct Sprite *s, struct SpriteTransform *transform) {
  const struct SpriteDimensions *dims = s->dimensions;
  u16 set;
  s16 cosine, sine;
  s16 scaleX, scaleY;
  s16 m[4];
  s16 shared[4];
  s16 inverse;
  s32 posX, posY;
  s16 offsetX, offsetY;
  s32 fromX, fromY;
  u16 width, height;

  if (dims == (const struct SpriteDimensions *)-1) return;

  set = s->frameFlags & 0x1F;
  cosine = gSineTable[((transform->rotation + gUnknown_03001204) & 0x3FF) + 256] >> 6;
  sine = gSineTable[(transform->rotation + gUnknown_03001204) & 0x3FF] >> 6;
  scaleX = (transform->scaleX * gUnknown_030010B0) >> 8;
  scaleY = (transform->scaleY * gUnknown_03004C34) >> 8;

  // the console's values undo the stretch: one over each scale, turned
  inverse = Div(0x10000, scaleX);
  AFFINE_PARAM(set, 0) = (inverse * cosine) >> 8;
  inverse = Div(0x10000, scaleX);
  AFFINE_PARAM(set, 1) = (inverse * sine) >> 8;
  inverse = Div(0x10000, scaleY);
  AFFINE_PARAM(set, 2) = (inverse * -sine) >> 8;
  inverse = Div(0x10000, scaleY);
  AFFINE_PARAM(set, 3) = (inverse * cosine) >> 8;

  // the sprite's own turn and stretch, by the scales' sizes, to move its place by
  if (transform->scaleX < 0) scaleX = (-transform->scaleX * gUnknown_030010B0) >> 8;
  if (transform->scaleY < 0) scaleY = (-transform->scaleY * gUnknown_03004C34) >> 8;
  m[0] = (scaleX * cosine) >> 8;
  m[1] = (scaleX * -sine) >> 8;
  m[2] = (scaleY * sine) >> 8;
  m[3] = (scaleY * cosine) >> 8;

  // the shared turn by its angle alone, each row stretched by one of the shared scales
  shared[0] = ((gSineTable[gUnknown_03001204 + 256] >> 6) * gUnknown_030010B0) >> 8;
  shared[1] = (((-gSineTable[gUnknown_03001204]) >> 6) * gUnknown_030010B0) >> 8;
  shared[2] = ((gSineTable[gUnknown_03001204] >> 6) * gUnknown_03004C34) >> 8;
  shared[3] = ((gSineTable[gUnknown_03001204 + 256] >> 6) * gUnknown_03004C34) >> 8;

  // its place from the point the sprites turn about, turned, stretched and put back about that point
  posX = (shared[0] * transform->x + shared[1] * transform->y + ((s16)gUnknown_0300120C << 8)) >> 8;
  posY = (shared[2] * transform->x + shared[3] * transform->y + ((s16)gUnknown_030020C0 << 8)) >> 8;

  // the frame's offset, from its other side when it's flipped
  if (transform->scaleX > 0) {
    offsetX = dims->offsetX;
    width = dims->width;
  } else {
    offsetX = dims->width - dims->offsetX;
    width = dims->width;
  }
  if (transform->scaleY > 0) {
    offsetY = dims->offsetY;
    height = dims->height;
  } else {
    offsetY = dims->height - dims->offsetY;
    height = dims->height;
  }
  fromX = offsetX - (width >> 1);
  fromY = offsetY - (height >> 1);

  posX -= (m[0] * fromX + m[1] * fromY + ((width >> 1) << 8)) >> 8;
  posY -= (m[2] * fromX + m[3] * fromY + ((height >> 1) << 8)) >> 8;
  s->x = posX;
  s->y = posY;
}

/** sa2__sub_8004E14, 0x08003D84: TransformSprite with the whole screen turned and stretched as well: a sprite turned
 *  by its rotation and the screen's angle, stretched by its scales and the screen's, its set of the console's turn and
 *  stretch values worked out, and its place, from the middle the screen turns about, moved to where the screen's turn,
 *  stretch and zoom take it, then so it turns about its frame's own offset. */
void sa2__sub_8004E14(struct Sprite *s, struct SpriteTransform *transform) {
  const struct SpriteDimensions *dims = s->dimensions;
  u16 set;
  s16 cosine, sine;
  s16 scaleX, scaleY;
  s16 m[4];
  s16 screen[4];
  s16 inverse;
  s32 posX, posY;
  s16 offsetX, offsetY;
  s32 fromX, fromY;
  u16 width, height;

  if (dims == (const struct SpriteDimensions *)-1) return;

  set = s->frameFlags & 0x1F;
  cosine = gSineTable[((transform->rotation + gUnknown_03001204) & 0x3FF) + 256] >> 6;
  sine = gSineTable[(transform->rotation + gUnknown_03001204) & 0x3FF] >> 6;
  scaleX = (transform->scaleX * gUnknown_030010B0) >> 8;
  scaleY = (transform->scaleY * gUnknown_03004C34) >> 8;

  // the console's values undo the stretch: one over each scale, turned
  inverse = Div(0x10000, scaleX);
  AFFINE_PARAM(set, 0) = (inverse * cosine) >> 8;
  inverse = Div(0x10000, scaleX);
  AFFINE_PARAM(set, 1) = (inverse * sine) >> 8;
  inverse = Div(0x10000, scaleY);
  AFFINE_PARAM(set, 2) = (inverse * -sine) >> 8;
  inverse = Div(0x10000, scaleY);
  AFFINE_PARAM(set, 3) = (inverse * cosine) >> 8;

  // the sprite's own turn and stretch, by the scales' sizes, to move its place by
  if (transform->scaleX < 0) scaleX = (-transform->scaleX * gUnknown_030010B0) >> 8;
  if (transform->scaleY < 0) scaleY = (-transform->scaleY * gUnknown_03004C34) >> 8;
  m[0] = (scaleX * cosine) >> 8;
  m[1] = (scaleX * -sine) >> 8;
  m[2] = (scaleY * sine) >> 8;
  m[3] = (scaleY * cosine) >> 8;

  // the screen's turn by its angle alone, each row stretched by one of the screen's scales and by its zoom
  screen[0] = ((s16)((scaleX * (s16)gUnknown_03004C38) >> 8)
               * (s16)(((gSineTable[gUnknown_03001204 + 256] >> 6) * gUnknown_030010B0) >> 8)) >> 8;
  screen[1] = ((s16)((scaleX * (s16)gUnknown_03004C38) >> 8)
               * (s16)((((-gSineTable[gUnknown_03001204]) >> 6) * gUnknown_030010B0) >> 8)) >> 8;
  screen[2] = ((s16)((scaleY * (s16)gUnknown_03004C38) >> 8)
               * (s16)(((gSineTable[gUnknown_03001204] >> 6) * gUnknown_03004C34) >> 8)) >> 8;
  screen[3] = ((s16)((scaleY * (s16)gUnknown_03004C38) >> 8)
               * (s16)(((gSineTable[gUnknown_03001204 + 256] >> 6) * gUnknown_03004C34) >> 8)) >> 8;

  // its place from the middle the screen turns about, turned, stretched and put back about that middle
  posX = (transform->x * screen[0] + transform->y * screen[1] + ((s16)gUnknown_0300120C << 8)) >> 8;
  posY = (transform->x * screen[2] + transform->y * screen[3] + ((s16)gUnknown_030020C0 << 8)) >> 8;

  // the frame's offset, from its other side when it's flipped
  if (transform->scaleX > 0) {
    offsetX = dims->offsetX;
    width = dims->width;
  } else {
    offsetX = dims->width - dims->offsetX;
    width = dims->width;
  }
  if (transform->scaleY > 0) {
    offsetY = dims->offsetY;
    height = dims->height;
  } else {
    offsetY = dims->height - dims->offsetY;
    height = dims->height;
  }
  fromX = offsetX - (width >> 1);
  fromY = offsetY - (height >> 1);

  posX -= (m[0] * fromX + m[1] * fromY + ((width >> 1) << 8)) >> 8;
  posY -= (m[2] * fromX + m[3] * fromY + ((height >> 1) << 8)) >> 8;
  s->x = posX;
  s->y = posY;
}
