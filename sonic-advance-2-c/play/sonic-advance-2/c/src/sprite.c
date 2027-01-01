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

/** animCmd_JumpBack, 0x08005BA8: the animation goes back as many words as the command says, and goes on. */
s32 animCmd_JumpBack(void *cursor, struct Sprite *s) {
  struct ACmdJumpBack *cmd = cursor;

  s->animCursor -= cmd->offset;
  TIME(0x08005BA8, 0x08005BB2, BACK, (u32)cmd, (u32)s, (u32)s);
  return 1;
}

/** animCmd_End, 0x08005BB4: the animation is over. */
s32 animCmd_End(void *cursor, struct Sprite *s) {
  s->frameFlags |= SPRITE_FLAG_ANIM_OVER;
  TIME(0x08005BB4, 0x08005BC0, BACK, (u32)s, (u32)s);
  return 0;
}

/** The animation command that plays a sound: its number, then the sound's. */
struct ACmdPlaySoundEffect {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ u16 songId;
};

/** animCmd_PlaySoundEffect, 0x08005BC4: the animation plays a sound, and goes on past the command's two words. */
s32 animCmd_PlaySoundEffect(void *cursor, struct Sprite *s) {
  struct ACmdPlaySoundEffect *cmd = cursor;

  s->animCursor += 2;
  TIME(0x08005BC4, 0x08005BD0, 0x0809532Du, (u32)s, (u32)s, (u32)cmd);
  m4aSongNumStart(cmd->songId);
  TIME(0x08005BD2, 0x08005BD6, BACK);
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

/** sub_8004418, 0x08004418, Sonic Advance 2's sub_8004418 as the decompilation names it: the angle, of the sine
 *  table's 1024, from the origin to the point (x, y), or -1 at the origin itself. The smaller side over the larger,
 *  halved, gives a fraction of an eighth of the turn, and the octant the point is in, counted from the table the
 *  original keeps, says which eighth and whether it counts back from the eighth's end. */
s16 sub_8004418(s16 x, s16 y) {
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
    TIME(0x08004418, 0x0800442E, 0x08097945u);
    TIME(0x08097944, 0x0809794E, 0x08097985u);
    TIME(0x08097984, 0x0809798E, 0x08097991u);
    for (k = 0; k < 8; k++) TIME(0x08097990, 0x0809799C, k < 7 ? 0x08097991u : 0x0809799Fu, ROM, IW);
    TIME(0x0809799E, 0x080979A0, BACK);
  }
#endif

  TIME(0x08004430, 0x0800443E, (x | y) == 0 ? 0x08004441u : 0x0800444Du);
  if ((x | y) == 0) {
    result = -1;
    TIME(0x08004440, 0x08004444, 0x080044CFu);
    TIME(0x080044CE, 0x080044D4, BACK);
  } else {
    TIME(0x0800444C, 0x0800444E, x > 0 ? 0x08004459u : 0x08004451u);
    if (x <= 0) {
      x = -x;
      octant = 4;
      TIME(0x08004450, 0x08004456, 0x08004459u);
    }
    TIME(0x08004458, 0x0800445A, y > 0 ? 0x08004469u : 0x0800445Du);
    if (y <= 0) {
      y = -y;
      octant += 2;
      TIME(0x0800445C, 0x08004466, 0x08004469u);
    }
    TIME(0x08004468, 0x08004472, x < y ? 0x08004489u : 0x08004475u);
    if (x >= y) {
      y *= 128;
      TIME(0x08004474, 0x0800447A, x != 0 ? 0x08004481u : 0x0800447Du);
      if (x == 0) {
        fraction = y;
        TIME(0x0800447C, 0x0800447E, 0x080044A7u);
      } else {
        fraction = y / x;
        TIME(0x08004480, 0x08004486, 0x0800449Fu);
        TIME(0x0800449E, 0x080044A0, 0x0809761Du);
#ifndef MATCHING
        gba_clock_divsi3(0x0809761C, y, x, BACK);
        divided = 1;
#endif
      }
    } else {
      octant += 1;
      x *= 128;
      TIME(0x08004488, 0x08004494, y != 0 ? 0x0800449Bu : 0x08004497u);
      if (y == 0) {
        fraction = x;
        TIME(0x08004496, 0x08004498, 0x080044A7u);
      } else {
        fraction = x / y;
        TIME(0x0800449A, 0x080044A0, 0x0809761Du);
#ifndef MATCHING
        gba_clock_divsi3(0x0809761C, x, y, BACK);
        divided = 1;
#endif
      }
    }
#ifndef MATCHING
    // after the division its result is made a halfword, and the octant's entry read from the stack
    if (divided) TIME(0x080044A2, 0x080044B2, (eighths[octant] & 1) ? 0x080044B5u : 0x080044C1u, IW);
    else TIME(0x080044A6, 0x080044B2, (eighths[octant] & 1) ? 0x080044B5u : 0x080044C1u, IW);
#endif

    if (eighths[octant] & 1) {
      fraction = 128 - fraction;
      TIME(0x080044B4, 0x080044BE, 0x080044C1u);
    }

    {
      s32 start = eighths[octant] * 128;
      fraction += start;
      result = ((u32)(fraction << 22) >> 22);
    }
    TIME(0x080044C0, 0x080044D4, BACK, IW);
  }

  return result;
}

/** The halfword of the turn and stretch values `which` (0 to 3) of set `set` in the OAM buffer. */
#define AFFINE_PARAM(set, which) (*(s16 *)&gOamBuffer[(set) * 4 + (which)].fractional)

/** SetAffineParams, 0x080047A0, Sonic Advance 2's sub_8005858 as the decompilation names it: the console's turn and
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

// (for the console's time: a division by the BIOS's stub at 0x08097118, its swi and its way back)
#ifdef MATCHING
#define SPRITE_DIV_TIME(num, denom)
#else
#define SPRITE_DIV_TIME(num, denom)                                                                               \
  do {                                                                                                            \
    if (gba_clock_swi(0x08097118, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x0809711A, 0x0809711A, BACK); \
  } while (0)
#endif

/** TransformSprite, 0x08004860: a sprite turned by its rotation and stretched by its two scales, its set of the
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

  TIME(0x08004860, 0x08004878, dims == (const struct SpriteDimensions *)-1 ? 0x0800487B : 0x0800487D, sAt);
  if (dims == (const struct SpriteDimensions *)-1) {
    TIME(0x0800487A, 0x0800487A, 0x08004AAB);
    TIME(0x08004AAA, 0x08004AB8, BACK);
  }
#endif

  if (dims == (const struct SpriteDimensions *)-1) return;

  set = s->frameFlags & 0x1F;
  cosine = gSineTable[(transform->rotation & 0x3FF) + 256] >> 6;
  sine = gSineTable[transform->rotation & 0x3FF] >> 6;
  scaleX = transform->scaleX;
  scaleY = transform->scaleY;
  TIME(0x0800487C, 0x080048E4, 0x08097119, sAt, IW, IW, tAt, ROM, IW, ROM, IW, tAt, IW, tAt, IW, IW);

  // the console's values undo the stretch: one over each scale, turned
  SPRITE_DIV_TIME(0x10000, scaleX);
  inverse = Div(0x10000, scaleX);
  AFFINE_PARAM(set, 0) = (cosine * inverse) >> 8;
  TIME(0x080048E6, 0x08004902, 0x08097119, IW, (u32)inverse, IW, IW);
  SPRITE_DIV_TIME(0x10000, scaleX);
  inverse = Div(0x10000, scaleX);
  AFFINE_PARAM(set, 1) = (sine * inverse) >> 8;
  TIME(0x08004904, 0x08004922, 0x08097119, IW, (u32)inverse, IW, IW);
  SPRITE_DIV_TIME(0x10000, scaleY);
  inverse = Div(0x10000, scaleY);
  AFFINE_PARAM(set, 2) = (-sine * inverse) >> 8;
  TIME(0x08004924, 0x08004944, 0x08097119, IW, (u32)inverse, IW, IW);
  SPRITE_DIV_TIME(0x10000, scaleY);
  inverse = Div(0x10000, scaleY);
  AFFINE_PARAM(set, 3) = (cosine * inverse) >> 8;

  // the sprite's own turn and stretch, by the scales' sizes, to move its place by
  if (transform->scaleX < 0) scaleX = -transform->scaleX;
  if (transform->scaleY < 0) scaleY = -transform->scaleY;
#ifndef MATCHING
  TIME(0x08004946, 0x08004960, transform->scaleX < 0 ? 0x08004963 : 0x08004967, IW, (u32)inverse, IW, tAt, tAt);
  if (transform->scaleX < 0) TIME(0x08004962, 0x08004964, 0x08004967, IW);
  TIME(0x08004966, 0x08004970, transform->scaleY < 0 ? 0x08004973 : 0x0800497B, tAt, tAt);
  if (transform->scaleY < 0) TIME(0x08004972, 0x08004978, 0x0800497B, IW);
#endif
  m[0] = (cosine * scaleX) >> 8;
  m[1] = (-sine * scaleX) >> 8;
  m[2] = (sine * scaleY) >> 8;
  m[3] = (cosine * scaleY) >> 8;

  posX = transform->x;
  posY = transform->y;
  // (the original also keeps a turn and stretch of none on the stack here, four stores no one reads)
  TIME(0x0800497A, 0x08004A08, transform->scaleX > 0 ? 0x08004A0B : 0x08004A21, IW, IW, (u32)scaleX, IW, IW, IW,
       (u32)scaleX, IW, IW, IW, (u32)scaleY, IW, IW, IW, (u32)scaleY, IW, IW, IW, IW, IW, tAt, tAt);

  // the frame's offset, from its other side when it's flipped
  if (transform->scaleX > 0) {
    fromX = (s16)FRAME_SIZE(&dims->offsetX, 0x08004A0C);
    width = FRAME_SIZE(&dims->width, 0x08004A0E);
  } else {
    width = FRAME_SIZE(&dims->width, 0x08004A22);
    fromX = (s16)(width - FRAME_SIZE(&dims->offsetX, 0x08004A24));
  }
#ifndef MATCHING
  if (transform->scaleX > 0) TIME(0x08004A0A, 0x08004A10, 0x08004A2F, dAt, dAt);
  else TIME(0x08004A20, 0x08004A2C, 0x08004A2F, dAt, dAt);
  TIME(0x08004A2E, 0x08004A34, transform->scaleY > 0 ? 0x08004A37 : 0x08004A3F);
#endif
  if (transform->scaleY > 0) {
    fromY = (s16)FRAME_SIZE(&dims->offsetY, 0x08004A38);
    height = FRAME_SIZE(&dims->height, 0x08004A3A);
  } else {
    height = FRAME_SIZE(&dims->height, 0x08004A40);
    fromY = (s16)(height - FRAME_SIZE(&dims->offsetY, 0x08004A42));
  }
#ifndef MATCHING
  if (transform->scaleY > 0) TIME(0x08004A36, 0x08004A3C, 0x08004A4D, dAt, dAt);
  else TIME(0x08004A3E, 0x08004A4A, 0x08004A4D, dAt, dAt);
#endif
  fromX -= width >> 1;
  fromY -= height >> 1;

  posX -= (m[0] * fromX + m[1] * fromY + ((width >> 1) << 8)) >> 8;
  posY -= (m[2] * fromX + m[3] * fromY + ((height >> 1) << 8)) >> 8;
  s->x = posX;
  s->y = posY;
  TIME(0x08004A4C, 0x08004AB8, BACK, IW, (u32)m[0], IW, (u32)m[1], IW, (u32)m[2], IW, (u32)m[3], sAt, sAt);
}
