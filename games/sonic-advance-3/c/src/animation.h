// A sprite's animation: the game's tables of sprites, and the commands an animation is a list of.
#ifndef ANIMATION_H
#define ANIMATION_H
#include "sprite.h"

#define SPRITE_FLAG_MASK_18 0x40000
#define SPRITE_FLAG_MASK_19 0x80000
/** The sprite has a new frame, whose tiles go to video memory the next time it's drawn. */
#define SPRITE_FLAG_MASK_26 0x4000000
/** The sprites' colours go to the screen through gRgbMap. */
#define FLAGS_20000 0x20000

/** What the game's sprites are made of: each animation's variants' commands, each frame's size, its sprites' tiles
 *  and colours. */
struct SpriteTables {
  /* 0x00 */ const s32 *const *const *animations;
  /* 0x04 */ const struct SpriteDimensions *const *dimensions;
  /* 0x08 */ const u16 *const *oamData;
  /* 0x0C */ const u16 *palettes;
  /* 0x10 */ const u8 *tiles_4bpp;
  /* 0x14 */ const u8 *tiles_8bpp;
  /* 0x18 */ const s32 *tileStretches;
};

/** The command that loads tiles: which, and how many. */
struct ACmd_GetTiles {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ s32 tileIndex;
  /* 0x08 */ s32 numTilesToCopy;
};

/** The command that loads colours: which, how many, and where in the sprite's palette. */
struct ACmd_GetPalette {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ s32 palId;
  /* 0x08 */ u16 numColors;
  /* 0x0A */ u16 insertOffset;
};

/** A frame shown: for how long, and which. */
struct ACmd_ShowFrame {
  /* 0x00 */ s32 delay;
  /* 0x04 */ s32 index;
};

typedef s32 (*AnimationCommandFunc)(void *cursor, struct Sprite *s);

extern const struct SpriteTables *gRefSpriteTables;
/** The commands, by their number: -1 is the first. */
extern const AnimationCommandFunc gAnimCmdTable[12];

/** Tiles put on the list that goes to video memory in the next V-blank. */
#define ADD_TO_GRAPHICS_QUEUE(source, destination, bytes)                 \
  gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex].src = source;       \
  gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex].dest = destination; \
  gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex].size = bytes;       \
  gVramGraphicsCopyQueueIndex = (gVramGraphicsCopyQueueIndex + 1) % 32u

s32 animCmd_GetTiles(void *cursor, struct Sprite *s);
s32 animCmd_GetPalette(void *cursor, struct Sprite *s);
void CopyObjPaletteMasked(const u16 *palette, u8 offset, u16 count);
void CopyBgPaletteMasked(const u16 *palette, u8 offset, u16 count);

#endif
