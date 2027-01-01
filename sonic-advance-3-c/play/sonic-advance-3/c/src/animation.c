// A sprite's animation.
#include "animation.h"
#include "core.h"
#include "time.h"

// where a command is in its list, in words
#define ReadInstruction(script, cursor) ((void *)(script) + (cursor) * sizeof(s32))

/** UpdateSpriteAnimation, 0x080BF0C4: a sprite a frame on in its animation. A new animation or variant starts at its
 *  first command. When the frame shown has had its time, the commands up to the next frame run, each as the table
 *  says, and the next frame shows for its own time. Gives back 0 when the animation is over, and what a command that
 *  ended it gave. */
s32 UpdateSpriteAnimation(struct Sprite *s) {
#ifndef MATCHING
  TIME(0x080BF0C4, 0x080BF0CE, s->prevVariant != s->variant ? 0x080BF0D9 : 0x080BF0D1, IW, IW);
  if (s->prevVariant == s->variant) TIME(0x080BF0D0, 0x080BF0D6, s->prevAnim != s->anim ? 0x080BF0D9 : 0x080BF0ED, IW, IW);
#endif
  if (s->prevVariant != s->variant || s->prevAnim != s->anim) {
    s->prevVariant = s->variant;
    s->prevAnim = s->anim;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    TIME(0x080BF0D8, 0x080BF0EA, 0x080BF0ED, IW, IW, IW, IW, IW, IW, IW);
  }

  TIME(0x080BF0EC, 0x080BF0F6, (s->frameFlags & SPRITE_FLAG_ANIM_OVER) ? 0x080BF0F9 : 0x080BF101, IW);
  if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
    TIME(0x080BF0F8, 0x080BF0FA, 0x080BF1A9);
    TIME(0x080BF1A8, 0x080BF1AC, BACK);
    return 0;
  }

  TIME(0x080BF100, 0x080BF108, s->qAnimDelay > 0 ? 0x080BF10B : 0x080BF119, IW, IW);
  if (s->qAnimDelay > 0) {
    s->qAnimDelay -= s->animSpeed * 16;
    TIME(0x080BF10A, 0x080BF112, 0x080BF1A7, IW, IW);
    TIME(0x080BF1A6, 0x080BF1AC, BACK);
  } else {
    s32 ret;
    const s32 *cmd;
    const s32 *script;
    const s32 *const *variants;

    variants = gRefSpriteTables->animations[s->anim];
    script = variants[s->variant];
    cmd = ReadInstruction(script, s->animCursor);
    TIME(0x080BF118, 0x080BF138, *cmd < 0 ? 0x080BF13B : 0x080BF183, IW, IW, ROM, ROM, IW, ROM, IW, ROM);
#ifndef MATCHING
    if (*cmd < 0) TIME(0x080BF13A, 0x080BF13A, 0x080BF13D);
#endif
    while (*cmd < 0) {
      // (called through the veneer at 0x080C8170)
      TIME(0x080BF13C, 0x080BF14A, 0x080C8171, ROM);
      TIME(0x080C8170, 0x080C8170, (u32)gAnimCmdTable[~*cmd]);
      ret = CALL(gAnimCmdTable[~*cmd])((void *)cmd, s);
      TIME(0x080BF14C, 0x080BF150, ret == 1 ? 0x080BF177 : 0x080BF153);
      if (ret != 1) {
        const s32 *newScript;
        TIME(0x080BF152, 0x080BF158, ret != -1 ? 0x080BF115 : 0x080BF15B);
        if (ret != -1) {
          TIME(0x080BF114, 0x080BF116, 0x080BF1A9);
          TIME(0x080BF1A8, 0x080BF1AC, BACK);
          return ret;
        }
        variants = gRefSpriteTables->animations[s->anim];
        newScript = variants[s->variant];
        s->animCursor = 0;
        script = newScript;
        TIME(0x080BF15A, 0x080BF174, 0x080BF177, IW, IW, ROM, ROM, IW, ROM, IW);
      }
      cmd = ReadInstruction(script, s->animCursor);
      TIME(0x080BF176, 0x080BF180, *cmd < 0 ? 0x080BF13D : 0x080BF183, IW, ROM);
    }

    s->qAnimDelay += ((const struct ACmd_ShowFrame *)cmd)->delay << 8;
    s->qAnimDelay -= s->animSpeed * 0x10;
    s->frameNum = ((const struct ACmd_ShowFrame *)cmd)->index;
    s->frameFlags |= SPRITE_FLAG_MASK_26;
    s->animCursor += 2;
    TIME(0x080BF182, 0x080BF1AC, BACK, ROM, IW, IW, IW, ROM, IW, IW, IW, IW, IW);
  }
  return 1;
}

/** animCmd_GetTiles, 0x080BF2CC: the frame's tiles, by the command's index, go on the list to copy to video memory,
 *  unless the sprite keeps its own. */
s32 animCmd_GetTiles(void *cursor, struct Sprite *s) {
  struct ACmd_GetTiles *cmd = cursor;
  void *src;
  u16 size;

  s->animCursor += 3;
  TIME(0x080BF2CC, 0x080BF2E2, (s->frameFlags & SPRITE_FLAG_MASK_19) ? 0x080BF347 : 0x080BF2E5, IW, IW, IW);
  if ((s->frameFlags & SPRITE_FLAG_MASK_19) == 0) {
    s32 tileIndex = cmd->tileIndex;

    TIME(0x080BF2E4, 0x080BF2E8, tileIndex < 0 ? 0x080BF2EB : 0x080BF301, ROM);

    if (tileIndex < 0) {
      src = (void *)&gRefSpriteTables->tiles_8bpp[tileIndex * 64];
      size = cmd->numTilesToCopy * 64;
      TIME(0x080BF2EA, 0x080BF2F8, 0x080BF30F, IW, ROM, ROM);
    } else {
      src = (void *)&gRefSpriteTables->tiles_4bpp[tileIndex * 32];
      size = cmd->numTilesToCopy * 32;
      TIME(0x080BF300, 0x080BF30C, 0x080BF30F, IW, ROM, ROM);
    }
    ADD_TO_GRAPHICS_QUEUE(src, s->tiles, size);
    TIME(0x080BF30E, 0x080BF344, 0x080BF347, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  }
  TIME(0x080BF346, 0x080BF34C, BACK);
  return 1;
}

/** animCmd_GetPalette, 0x080BF35C: the command's colours go to the sprites' palette, unless the sprite keeps its own,
 *  through the colour map when the game changes its colours. */
s32 animCmd_GetPalette(void *cursor, struct Sprite *s) {
  struct ACmd_GetPalette *cmd = cursor;

  s->animCursor += 3;
  TIME(0x080BF35C, 0x080BF372, (s->frameFlags & SPRITE_FLAG_MASK_18) ? 0x080BF3DD : 0x080BF375, IW, IW, IW);
  if (!(s->frameFlags & SPRITE_FLAG_MASK_18)) {
    s32 paletteIndex = cmd->palId;

    TIME(0x080BF374, 0x080BF382, (gFlags & FLAGS_20000) ? 0x080BF385 : 0x080BF3AD, ROM, IW);
    if (gFlags & FLAGS_20000) {
      TIME(0x080BF384, 0x080BF39E, 0x080C41DD, IW, ROM, IW, ROM, ROM);
      CopyObjPaletteMasked(&gRefSpriteTables->palettes[paletteIndex * 16], s->palId * 16 + cmd->insertOffset, cmd->numColors);
      TIME(0x080BF3A0, 0x080BF3A0, 0x080BF3DD);
    } else {
      DMA3_COPY16(&gRefSpriteTables->palettes[paletteIndex * 16], &gObjPalette[s->palId * 16 + cmd->insertOffset],
                  cmd->numColors * 2);
      gFlags |= 0x2;
      TIME(0x080BF3AC, 0x080BF3DA, 0x080BF3DD, IW, ROM, 0x040000D4u, IW, ROM, 0x040000D8u, ROM, 0x040000DCu, 0x040000DCu, IW, IW);
    }
  }
  TIME(0x080BF3DC, 0x080BF3E2, BACK);
  return 1;
}

/** animCmd_JumpBack, 0x080C0F8C: the animation goes back as many words as the command says, and goes on. */
s32 animCmd_JumpBack(void *cursor, struct Sprite *s) {
  struct ACmdJumpBack *cmd = cursor;

  s->animCursor -= cmd->offset;
  TIME(0x080C0F8C, 0x080C0F96, BACK, IW, ROM, IW);
  return 1;
}

/** animCmd_End, 0x080C0F98: the animation is over. */
s32 animCmd_End(void *cursor, struct Sprite *s) {
  s->frameFlags |= SPRITE_FLAG_ANIM_OVER;
  TIME(0x080C0F98, 0x080C0FA4, BACK, IW, IW);
  return 0;
}
