// What the engine draws: a sprite, and the list of commands that is its animation.
#ifndef SPRITE_H
#define SPRITE_H
#include "console.h"

#define SPRITE_FLAG_ANIM_OVER 0x4000

/** Tiles to copy to video memory. */
struct GraphicsData {
  /* 0x00 */ const void *src;
  /* 0x04 */ void *dest;
  /* 0x08 */ u16 size;
  /* 0x0A */ u16 anim;
};

/** A box a sprite hits or is hit with: none while index is -1. */
struct Hitbox {
  /* 0x00 */ s32 index;
  /* 0x04 */ s8 left, top, right, bottom;
};

/** A frame's size, where it's drawn from, and which of the sprites' list entries make it. */
struct SpriteDimensions {
  /* 0x00 */ u16 oamIndex;      // with the frame's own flips in its two highest bits
  /* 0x02 */ u16 numSubframes;
  /* 0x04 */ u16 width;
  /* 0x06 */ u16 height;
  /* 0x08 */ s16 offsetX;
  /* 0x0A */ s16 offsetY;
};

/** The same for a frame that says which tiles it's made of: how many stretches in the highest byte, and where their list
 *  starts in the rest. */
struct SpriteDimensionsTiles {
  /* 0x00 */ struct SpriteDimensions base;
  /* 0x0C */ u32 tiles;
};

/** A sprite: its tiles, its animation and where it is on the screen. */
struct Sprite {
  /* 0x00 */ u8 *tiles;         // where its tiles go in video memory
  /* 0x04 */ u32 frameNum;      // its frame, or -1 for none
  /* 0x08 */ u32 frameFlags;
  /* 0x0C */ u16 anim;
  /* 0x0E */ u16 animCursor;    // where it is in its animation, in 32-bit words
  /* 0x10 */ s16 x;
  /* 0x12 */ s16 y;
  /* 0x14 */ s16 oamFlags;
  /* 0x16 */ s16 qAnimDelay;
  /* 0x18 */ u16 prevAnim;
  /* 0x1A */ u8 variant;
  /* 0x1B */ u8 prevVariant;
  /* 0x1C */ u8 animSpeed;
  /* 0x1D */ u8 oamBaseIndex;
  /* 0x1E */ u8 numSubFrames;
  /* 0x1F */ u8 palId;
  /* 0x20 */ struct Hitbox hitboxes[1];
};

#define SPRITE_ANIM_SPEED_1 0x10
#define SPRITE_OAM_ORDER(index) ((index) << 6)
#define SPRITE_PRIORITY(priority) ((priority) << 12)

s32 UpdateSpriteAnimation(struct Sprite *s);
void DisplaySprite(struct Sprite *s);
void *VramMalloc(u32 numTiles);

/** The command that sends an animation back: how many words. */
struct ACmdJumpBack {
  /* 0x00 */ s32 id;
  /* 0x04 */ s32 offset;
};

s32 animCmd_JumpBack(void *cursor, struct Sprite *s);
s32 animCmd_End(void *cursor, struct Sprite *s);
s16 AngleTo(s16 x, s16 y);

#endif
