// A sprite's animation.
#include "animation.h"
#include "core.h"
#include "time.h"

// where a command is in its list, in words
#define ReadInstruction(script, cursor) ((void *)(script) + (cursor) * sizeof(s32))

/** UpdateSpriteAnimation, 0x08004558: a sprite a frame on in its animation. A new animation or variant starts at its
 *  first command. When the frame shown has had its time, the commands up to the next frame run, each as the table
 *  says, and the next frame shows for its own time. Gives back 0 when the animation is over, and what a command that
 *  ended it gave. */
s32 UpdateSpriteAnimation(struct Sprite *s) {
#ifndef MATCHING
  u32 sAt = (u32)s;
  TIME(0x08004558, 0x0800456A, (s->prevVariant != s->variant) ? 0x08004575 : 0x0800456D, sAt, sAt);
  if (s->prevVariant == s->variant) {
    TIME(0x0800456C, 0x08004572, (s->prevAnim != s->graphics.anim) ? 0x08004575 : 0x0800458D, sAt, sAt);
  }
#endif
  if (s->prevVariant != s->variant || s->prevAnim != s->graphics.anim) {
    s->graphics.size = 0;
    s->prevVariant = s->variant;
    s->prevAnim = s->graphics.anim;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    TIME(0x08004574, 0x0800458A, 0x0800458D, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt);
  }

  TIME(0x0800458C, 0x08004596, (s->frameFlags & SPRITE_FLAG_ANIM_OVER) ? 0x08004599 : 0x080045A1, sAt);
  if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
    TIME(0x08004598, 0x0800459A, 0x0800467B);
    TIME(0x0800467A, 0x0800467E, BACK);
    return 0;
  }

  TIME(0x080045A0, 0x080045A8, s->qAnimDelay > 0 ? 0x080045AB : 0x080045B9, sAt, sAt);
  if (s->qAnimDelay > 0) {
    s->qAnimDelay -= s->animSpeed * 16;
    TIME(0x080045AA, 0x080045B6, 0x08004679, sAt, sAt);
    TIME(0x08004678, 0x0800467E, BACK);
  } else {
    s32 ret;
    const s32 *cmd;
    const s32 *script;
    const s32 *const *variants;
    u32 tblAt;

    variants = gRefSpriteTablesFull->animations[s->graphics.anim];
    script = variants[s->variant];
    cmd = ReadInstruction(script, s->animCursor);
    tblAt = (u32)gRefSpriteTablesFull;
    TIME(0x080045B8, 0x080045DE, *cmd < 0 ? 0x080045E1 : 0x08004629, IW, sAt, tblAt, ROM, sAt, ROM, sAt, ROM);
    {
#ifndef MATCHING
      u32 loopAt = 0x080045E0;
#endif
      while (*cmd < 0) {
#ifndef MATCHING
        // a command timed by its own runs is called through the veneer at 0x080971B4; the rest aren't timed yet
        s32 animCmd_AddHitbox(void *cursor, struct Sprite *s);
        s32 animCmd_PlaySoundEffect(void *cursor, struct Sprite *s);
        AnimationCommandFunc timedCmd = gAnimCmdTable[~*cmd];
        if (timedCmd == CODE(animCmd_GetTiles) || timedCmd == CODE(animCmd_GetPalette) || timedCmd == CODE(animCmd_JumpBack) ||
            timedCmd == CODE(animCmd_End) || timedCmd == CODE(animCmd_AddHitbox) ||
            (u32)timedCmd == ((u32)CODE(animCmd_PlaySoundEffect) | 1)) {
          TIME(loopAt, 0x080045F0, 0x080971B5, ROM);
          TIME(0x080971B4, 0x080971B4, (u32)gAnimCmdTable[~*cmd]);
        } else {
          TIME(loopAt, 0x080045EC, 0x080045F3, ROM);
        }
        loopAt = 0x080045E2;
#endif
        ret = CALL(gAnimCmdTable[~*cmd])((void *)cmd, s);
        TIME(0x080045F2, 0x080045F6, ret == 1 ? 0x0800461D : 0x080045F9);
        if (ret != 1) {
#ifdef MATCHING
          register const s32 *newScript asm("r2");
#else
          const s32 *newScript;
#endif
          TIME(0x080045F8, 0x080045FE, ret != -1 ? 0x0800466D : 0x08004601);
          if (ret != -1) {
            TIME(0x0800466C, 0x0800466E, 0x0800467B);
            TIME(0x0800467A, 0x0800467E, BACK);
            return ret;
          }
          variants = gRefSpriteTablesFull->animations[s->graphics.anim];
          newScript = variants[s->variant];
          s->animCursor = 0;
          script = newScript;
          TIME(0x08004600, 0x0800461A, 0x0800461D, IW, sAt, tblAt, ROM, sAt, ROM, sAt);
        }
        cmd = ReadInstruction(script, s->animCursor);
        TIME(0x0800461C, 0x08004626, *cmd < 0 ? 0x080045E3 : 0x08004629, sAt, ROM);
      }
    }

    s->qAnimDelay += ((const struct ACmd_ShowFrame *)cmd)->delay << 8;
    s->qAnimDelay -= s->animSpeed * 0x10;
    {
      s32 frame = ((const struct ACmd_ShowFrame *)cmd)->index;

      TIME(0x08004628, 0x08004646, frame == -1 ? 0x08004671 : 0x08004649, ROM, sAt, sAt, sAt, sAt, ROM);
      if (frame != -1) {
        const struct SpriteTables *sprTables = gRefSpriteTablesFull;
        s->dimensions = (const struct SpriteDimensions *)&sprTables->dimensions[s->graphics.anim][frame];
        TIME(0x08004648, 0x08004660, 0x08004673, IW, sAt, tblAt, ROM, sAt);
      } else {
        s->dimensions = (const struct SpriteDimensions *)-1;
        TIME(0x08004670, 0x08004670, 0x08004673, sAt);
      }
    }
    s->animCursor += 2;
    TIME(0x08004672, 0x0800467E, BACK, sAt, sAt);
  }
  return 1;
}

/** 0x08004680, animCmd_GetTiles: the frame's tiles, by the command's index, go on the list to copy to video memory,
 *  unless the sprite keeps its own. */
s32 animCmd_GetTiles(void *cursor, struct Sprite *s) {
  struct ACmd_GetTiles *cmd = cursor;
#ifndef MATCHING
  u32 sAt = (u32)s, cmdAt = (u32)cmd, tblAt = (u32)gRefSpriteTablesFull;
#endif

  s->animCursor += 3;
  if ((s->frameFlags & SPRITE_FLAG_MASK_19) == 0) {
    s32 tileIndex = cmd->tileIndex;

    if (tileIndex < 0) {
      TIME(0x08004680, 0x080046AE, 0x080046C5, sAt, sAt, sAt, cmdAt, IW, tblAt, sAt, cmdAt);
      s->graphics.src = &gRefSpriteTablesFull->tiles_8bpp[tileIndex * 64];
      s->graphics.size = cmd->numTilesToCopy * 64;
      TIME(0x080046C4, 0x080046E0, BACK, sAt, IW, IW, IW, IW);
    } else {
      TIME(0x08004680, 0x0800469C, 0x080046B5, sAt, sAt, sAt, cmdAt);
      s->graphics.src = &gRefSpriteTablesFull->tiles_4bpp[tileIndex * 32];
      s->graphics.size = cmd->numTilesToCopy * 32;
      TIME(0x080046B4, 0x080046E0, BACK, IW, tblAt, sAt, cmdAt, sAt, IW, IW, IW, IW);
    }
    gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex] = &s->graphics;
    gVramGraphicsCopyQueueIndex = (gVramGraphicsCopyQueueIndex + 1) & 31;
  }
#ifndef MATCHING
  else {
    TIME(0x08004680, 0x08004696, 0x080046DD, sAt, sAt, sAt);
    TIME(0x080046DC, 0x080046E0, BACK);
  }
#endif
  return 1;
}

/** 0x08005B3C, animCmd_GetPalette: the command's colours go to the sprites' palette, unless the sprite keeps its own. */
s32 animCmd_GetPalette(void *cursor, struct Sprite *s) {
  struct ACmd_GetPalette *cmd = cursor;
#ifndef MATCHING
  u32 sAt = (u32)s, cmdAt = (u32)cmd, tblAt = (u32)gRefSpriteTablesFull;
#endif

  s->animCursor += 3;
  TIME(0x08005B3C, 0x08005B52, (s->frameFlags & SPRITE_FLAG_MASK_18) ? 0x08005B91u : 0x08005B55u, sAt, sAt, sAt);
  if (!(s->frameFlags & SPRITE_FLAG_MASK_18)) {
    s32 paletteIndex = cmd->palId;

    DMA3_COPY32(&gRefSpriteTablesFull->palettes[paletteIndex * 16], &gObjPalette[s->palId * 16 + cmd->insertOffset], cmd->numColors * 2);
    gFlags |= 0x2;
    TIME(0x08005B54, 0x08005B8E, 0x08005B91u, cmdAt, IW, tblAt, 0x040000D4u, sAt, cmdAt, 0x040000D8u, cmdAt, 0x040000DCu,
         0x040000DCu, IW, IW);
  }
  TIME(0x08005B90, 0x08005B96, BACK);
  return 1;
}

/** The command that sets one of a sprite's hitboxes, flipped to match the sprite's flags, or clears it when all four
 *  bounds are zero. */
struct ACmd_Hitbox {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ struct Hitbox hitbox;
};

/** 0x080046F0, animCmd_AddHitbox: copies the command's hitbox into the sprite, clears it if all four bounds are zero,
 *  and mirrors its vertical or horizontal bounds when the sprite is flipped. */
s32 animCmd_AddHitbox(void *cursor, struct Sprite *s) {
  struct ACmd_Hitbox *cmd = cursor;
  s32 index = cmd->hitbox.index & 0xF;
#ifndef MATCHING
  u32 sAt = (u32)s, cmdAt = (u32)cmd;
#endif

  s->animCursor += 3;
  DMA3_COPY32(&cmd->hitbox, &s->hitboxes[index], 8);
#ifndef MATCHING
  {
    int none = cmd->hitbox.left == 0 && cmd->hitbox.top == 0 && cmd->hitbox.right == 0 && cmd->hitbox.bottom == 0;
    TIME(0x080046F0, 0x0800471A, none ? 0x0800471Du : 0x08004735u, cmdAt, sAt, sAt, DMA3, cmdAt);
    if (none) TIME(0x0800471C, 0x08004728, 0x08004799u, sAt);
    else {
      TIME(0x08004734, 0x0800473E, (s->frameFlags & 0x800) ? 0x08004741u : 0x08004769u, sAt);
      if (s->frameFlags & 0x800) TIME(0x08004740, 0x08004766, 0x08004769u, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt);
      TIME(0x08004768, 0x08004772, (s->frameFlags & 0x400) ? 0x08004775u : 0x08004799u, sAt);
      if (s->frameFlags & 0x400) TIME(0x08004774, 0x08004796, 0x08004799u, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt);
    }
    TIME(0x08004798, 0x0800479E, BACK);
  }
#endif

  if (cmd->hitbox.left == 0 && cmd->hitbox.top == 0 && cmd->hitbox.right == 0 && cmd->hitbox.bottom == 0) {
    s->hitboxes[index].index = -1;
  } else {
    if (s->frameFlags & 0x800) {
      s->hitboxes[index].top ^= s->hitboxes[index].bottom;
      s->hitboxes[index].bottom ^= s->hitboxes[index].top;
      s->hitboxes[index].top ^= s->hitboxes[index].bottom;
      s->hitboxes[index].top = -s->hitboxes[index].top;
      s->hitboxes[index].bottom = -s->hitboxes[index].bottom;
    }
    if (s->frameFlags & 0x400) {
      s->hitboxes[index].left ^= s->hitboxes[index].right;
      s->hitboxes[index].right ^= s->hitboxes[index].left;
      s->hitboxes[index].left ^= s->hitboxes[index].right;
      s->hitboxes[index].left = -s->hitboxes[index].left;
      s->hitboxes[index].right = -s->hitboxes[index].right;
    }
  }
  return 1;
}
