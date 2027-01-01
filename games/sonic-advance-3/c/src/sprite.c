// Sprites and their animations.
#include "animation.h"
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

/** The animation command that plays a sound: its number, then the sound's. */
struct ACmdPlaySoundEffect {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ u16 songId;
};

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

/** AngleTo, 0x080BEF84: the angle, of the sine
 *  table's 1024, from the origin to the point (x, y), or -1 at the origin itself. The smaller side over the larger,
 *  halved, gives a fraction of an eighth of the turn, and the octant the point is in, counted from the table the
 *  original keeps, says which eighth and whether it counts back from the eighth's end. */
s16 AngleTo(s16 x, s16 y) {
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
    TIME(0x080BEF84, 0x080BEF9A, 0x080CA029u);
    TIME(0x080CA028, 0x080CA032, 0x080CA069u);
    TIME(0x080CA068, 0x080CA072, 0x080CA075u);
    for (k = 0; k < 8; k++) TIME(0x080CA074, 0x080CA080, k < 7 ? 0x080CA075u : 0x080CA083u, ROM, IW);
    TIME(0x080CA082, 0x080CA084, BACK);
  }
#endif

  TIME(0x080BEF9C, 0x080BEFAA, (x | y) == 0 ? 0x080BEFADu : 0x080BEFB9u);
  if ((x | y) == 0) {
    result = -1;
    TIME(0x080BEFAC, 0x080BEFB0, 0x080BF03Bu);
    TIME(0x080BF03A, 0x080BF040, BACK);
  } else {
    TIME(0x080BEFB8, 0x080BEFBA, x > 0 ? 0x080BEFC5u : 0x080BEFBDu);
    if (x <= 0) {
      x = -x;
      octant = 4;
      TIME(0x080BEFBC, 0x080BEFC2, 0x080BEFC5u);
    }
    TIME(0x080BEFC4, 0x080BEFC6, y > 0 ? 0x080BEFD5u : 0x080BEFC9u);
    if (y <= 0) {
      y = -y;
      octant += 2;
      TIME(0x080BEFC8, 0x080BEFD2, 0x080BEFD5u);
    }
    TIME(0x080BEFD4, 0x080BEFDE, x < y ? 0x080BEFF5u : 0x080BEFE1u);
    if (x >= y) {
      y *= 128;
      TIME(0x080BEFE0, 0x080BEFE6, x != 0 ? 0x080BEFEDu : 0x080BEFE9u);
      if (x == 0) {
        fraction = y;
        TIME(0x080BEFE8, 0x080BEFEA, 0x080BF013u);
      } else {
        fraction = y / x;
        TIME(0x080BEFEC, 0x080BEFF2, 0x080BF00Bu);
        TIME(0x080BF00A, 0x080BF00C, 0x080C85D9u);
#ifndef MATCHING
        gba_clock_divsi3(0x080C85D8, y, x, BACK);
        divided = 1;
#endif
      }
    } else {
      octant += 1;
      x *= 128;
      TIME(0x080BEFF4, 0x080BF000, y != 0 ? 0x080BF007u : 0x080BF003u);
      if (y == 0) {
        fraction = x;
        TIME(0x080BF002, 0x080BF004, 0x080BF013u);
      } else {
        fraction = x / y;
        TIME(0x080BF006, 0x080BF00C, 0x080C85D9u);
#ifndef MATCHING
        gba_clock_divsi3(0x080C85D8, x, y, BACK);
        divided = 1;
#endif
      }
    }
#ifndef MATCHING
    // after the division its result is made a halfword, and the octant's entry read from the stack
    if (divided) TIME(0x080BF00E, 0x080BF01E, (eighths[octant] & 1) ? 0x080BF021u : 0x080BF02Du, IW);
    else TIME(0x080BF012, 0x080BF01E, (eighths[octant] & 1) ? 0x080BF021u : 0x080BF02Du, IW);
#endif

    if (eighths[octant] & 1) {
      fraction = 128 - fraction;
      TIME(0x080BF020, 0x080BF02A, 0x080BF02Du);
    }

    {
      s32 start = eighths[octant] * 128;
      fraction += start;
      result = ((u32)(fraction << 22) >> 22);
    }
    TIME(0x080BF02C, 0x080BF040, BACK, IW);
  }

  return result;
}

/** The halfword of the turn and stretch values `which` (0 to 3) of set `set` in the OAM buffer. */
#define AFFINE_PARAM(set, which) (*(s16 *)&gOamBuffer[(set) * 4 + (which)].fractional)

/** SetAffineParams, 0x080BF4AC, Sonic Advance 2's sub_8005858 as the decompilation names it: the console's turn and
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

// (for the console's time: a division by the BIOS's stub at 0x080C719C, its swi and its way back)
#ifdef MATCHING
#define SPRITE_DIV_TIME(num, denom)
#else
#define SPRITE_DIV_TIME(num, denom)                                                                               \
  do {                                                                                                            \
    if (gba_clock_swi(0x080C719C, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080C719E, 0x080C719E, BACK); \
  } while (0)
#endif

/** TransformSprite, 0x080BF56C: a sprite turned by its rotation and stretched by its two scales, its set of the
 *  console's turn and stretch values worked out, and its place moved so it turns about its frame's own offset. */
void TransformSprite(struct Sprite *s, struct SpriteTransform *transform) {
  s16 *param;
  const struct SpriteDimensions *dims;
  s16 fromX, fromY;
  u32 width, height;
  s32 byX, byY;
  // (the original keeps these on the stack, each read again every time it's used)
  volatile s16 m0, m1, m2, m3;
  volatile s16 cosine, sine;
  volatile s16 scaleX, scaleY;
  volatile s32 posX, posY;
  volatile s16 none0, none1, none2, none3;
  vu16 set;

#ifndef MATCHING
  // (for the console's time: where the sprite, its turn and stretch and its frame's sizes are; the original keeps its
  // values on the stack, which is the fast work memory, and the console's turn and stretch values are there too)
  u32 sAt = (u32)s, tAt = (u32)transform, dAt;
  TIME(0x080BF56C, 0x080BF584, s->frameNum != (u32)-1 ? 0x080BF589 : 0x080BF587, sAt);
  if (s->frameNum == (u32)-1) {
    TIME(0x080BF586, 0x080BF586, 0x080BF7F7);
    TIME(0x080BF7F6, 0x080BF804, BACK);
  }
#endif

  if (s->frameNum == (u32)-1) return;

  TIME(0x080BF588, 0x080BF58C, (s->frameNum >> 28) != 0 ? 0x080BF5AD : 0x080BF58F);
  if ((s->frameNum >> 28) == 0) {
    dims = &gRefSpriteTables->dimensions[s->anim][s->frameNum];
    TIME(0x080BF58E, 0x080BF5A6, 0x080BF5C1, IW, sAt, (u32)gRefSpriteTables, (u32)&gRefSpriteTables->dimensions[s->anim]);
  } else {
    dims = (const struct SpriteDimensions *)((u8 *)gRefSpriteTables->dimensions[s->anim] + s->frameNum * 16);
    TIME(0x080BF5AC, 0x080BF5BE, 0x080BF5C1, IW, sAt, (u32)gRefSpriteTables, (u32)&gRefSpriteTables->dimensions[s->anim]);
  }
#ifndef MATCHING
  dAt = (u32)dims;
#endif

  set = s->frameFlags & 0x1F;
  param = &AFFINE_PARAM(set, 0);

  cosine = gSineTable[(transform->rotation & 0x3FF) + 256] >> 6;
  sine = gSineTable[transform->rotation & 0x3FF] >> 6;
  scaleX = transform->scaleX;
  scaleY = transform->scaleY;

  TIME(0x080BF5C0, 0x080BF628, 0x080C719D, sAt, IW, IW, tAt, ROM, IW, ROM, IW, tAt, IW, tAt, IW, IW);

  // the console's values undo the stretch: one over each scale, turned
#ifdef MATCHING
  param[0 * 4] = (cosine * (s16)Div(0x10000, scaleX)) >> 8;
  param[1 * 4] = (sine * (s16)Div(0x10000, scaleX)) >> 8;
  param[2 * 4] = (-sine * (s16)Div(0x10000, scaleY)) >> 8;
  param[3 * 4] = (cosine * (s16)Div(0x10000, scaleY)) >> 8;
#else
  {
    // (each division's result goes through a halfword before it's multiplied)
    s32 by;
    SPRITE_DIV_TIME(0x10000, scaleX);
    by = (s16)Div(0x10000, scaleX);
    param[0 * 4] = (cosine * by) >> 8;
    TIME(0x080BF62A, 0x080BF648, 0x080C719D, IW, (u32)by, IW, IW);
    SPRITE_DIV_TIME(0x10000, scaleX);
    by = (s16)Div(0x10000, scaleX);
    param[1 * 4] = (sine * by) >> 8;
    TIME(0x080BF64A, 0x080BF668, 0x080C719D, IW, (u32)by, IW, IW);
    SPRITE_DIV_TIME(0x10000, scaleY);
    by = (s16)Div(0x10000, scaleY);
    param[2 * 4] = (-sine * by) >> 8;
    TIME(0x080BF66A, 0x080BF68A, 0x080C719D, IW, (u32)by, IW, IW);
    SPRITE_DIV_TIME(0x10000, scaleY);
    by = (s16)Div(0x10000, scaleY);
    param[3 * 4] = (cosine * by) >> 8;
    TIME(0x080BF68C, 0x080BF6A8, transform->scaleX >= 0 ? 0x080BF6B1 : 0x080BF6AB, IW, (u32)by, IW, tAt, tAt);
    if (transform->scaleX < 0) TIME(0x080BF6AA, 0x080BF6AE, 0x080BF6B1, IW);
    TIME(0x080BF6B0, 0x080BF6BA, transform->scaleY >= 0 ? 0x080BF6C5 : 0x080BF6BD, tAt, tAt);
    if (transform->scaleY < 0) TIME(0x080BF6BC, 0x080BF6C2, 0x080BF6C5, IW);
  }
#endif

  // the sprite's own turn and stretch, by the scales' sizes, to move its place by
  if (transform->scaleX < 0) scaleX = -transform->scaleX;
  if (transform->scaleY < 0) scaleY = -transform->scaleY;
  m0 = (cosine * scaleX) >> 8;
  m1 = (-sine * scaleX) >> 8;
  m2 = (sine * scaleY) >> 8;
  m3 = (cosine * scaleY) >> 8;

  none0 = 0x100;
  none1 = 0;
  none2 = 0;
  none3 = 0x100;

  posX = transform->x;
  posY = transform->y;

  TIME(0x080BF6C4, 0x080BF756, transform->scaleX <= 0 ? 0x080BF771 : 0x080BF759, IW, IW, (u32)scaleX, IW, IW, IW,
       (u32)scaleX, IW, IW, IW, (u32)scaleY, IW, IW, IW, (u32)scaleY, IW, IW, IW, IW, IW, tAt, tAt);

  // the frame's offset, from its other side when it's flipped
  if (transform->scaleX > 0) {
    fromX = dims->offsetX;
    width = dims->width;
    TIME(0x080BF758, 0x080BF75C, 0x080BF77D, dAt, dAt);
  } else {
    s32 w = dims->width;
    fromX = w - dims->offsetX;
    width = w;
    TIME(0x080BF770, 0x080BF77A, 0x080BF77D, dAt, dAt);
  }
  TIME(0x080BF77C, 0x080BF782, transform->scaleY <= 0 ? 0x080BF78B : 0x080BF785);
  if (transform->scaleY > 0) {
    fromY = dims->offsetY;
    height = dims->height;
    TIME(0x080BF784, 0x080BF788, 0x080BF797, dAt, dAt);
  } else {
    s32 h = dims->height;
    fromY = h - dims->offsetY;
    height = h;
    TIME(0x080BF78A, 0x080BF794, 0x080BF797, dAt, dAt);
  }

  byX = m0 * (fromX - width / 2) + m1 * (fromY - height / 2) + ((width / 2) << 8);
  posX -= byX >> 8;
  byY = m2 * (fromX - width / 2) + m3 * (fromY - height / 2) + ((height / 2) << 8);
  posY -= byY >> 8;

  s->x = posX;
  s->y = posY;
  TIME(0x080BF796, 0x080BF7F4, 0x080BF7F7, IW, (u32)m0, IW, (u32)m1, IW, (u32)m2, IW, (u32)m3, sAt, sAt);
  TIME(0x080BF7F6, 0x080BF804, BACK);
}
