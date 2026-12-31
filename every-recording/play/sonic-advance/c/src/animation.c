// A sprite's animation.
#include "animation.h"
#include "core.h"
#include "time.h"

// where a command is in its list, in words
#define ReadInstruction(script, cursor) ((void *)(script) + (cursor) * sizeof(s32))

/** UpdateSpriteAnimation, 0x080034CC: a sprite a frame on in its animation. A new animation or variant starts at its
 *  first command. When the frame shown has had its time, the commands up to the next frame run, each as the table
 *  says, and the next frame shows for its own time. Gives back 0 when the animation is over, and what a command that
 *  ended it gave. */
s32 UpdateSpriteAnimation(struct Sprite *s) {
#ifndef MATCHING
  u32 sAt = (u32)s;
  TIME(0x080034CC, 0x080034DE, (s->prevVariant != s->variant) ? 0x080034E9 : 0x080034E1, sAt, sAt);
  if (s->prevVariant == s->variant) {
    TIME(0x080034E0, 0x080034E6, (s->prevAnim != s->graphics.anim) ? 0x080034E9 : 0x08003501, sAt, sAt);
  }
#endif
  if (s->prevVariant != s->variant || s->prevAnim != s->graphics.anim) {
    s->graphics.size = 0;
    s->prevVariant = s->variant;
    s->prevAnim = s->graphics.anim;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    TIME(0x080034E8, 0x080034FE, 0x08003501, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt);
  }

  TIME(0x08003500, 0x0800350A, (s->frameFlags & SPRITE_FLAG_ANIM_OVER) ? 0x0800350D : 0x08003515, sAt);
  if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
    TIME(0x0800350C, 0x0800350E, 0x080035EF);
    TIME(0x080035EE, 0x080035F2, BACK);
    return 0;
  }

  TIME(0x08003514, 0x0800351C, s->qAnimDelay > 0 ? 0x0800351F : 0x0800352D, sAt, sAt);
  if (s->qAnimDelay > 0) {
    s->qAnimDelay -= s->animSpeed * 16;
    TIME(0x0800351E, 0x0800352A, 0x080035ED, sAt, sAt);
    TIME(0x080035EC, 0x080035F2, BACK);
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
    TIME(0x0800352C, 0x08003552, *cmd < 0 ? 0x08003555 : 0x0800359D, IW, sAt, tblAt, ROM, sAt, ROM, sAt, ROM);
    {
#ifndef MATCHING
      u32 loopAt = 0x08003554;
#endif
      while (*cmd < 0) {
#ifndef MATCHING
        // a command timed by its own runs is called through the veneer at 0x0809984C; the rest aren't timed yet
        s32 animCmd_AddHitbox(void *cursor, struct Sprite *s);
        s32 animCmd_PlaySoundEffect(void *cursor, struct Sprite *s);
        AnimationCommandFunc timedCmd = gAnimCmdTable[~*cmd];
        if (timedCmd == CODE(animCmd_GetTiles) || timedCmd == CODE(animCmd_GetPalette) || timedCmd == CODE(animCmd_JumpBack) ||
            timedCmd == CODE(animCmd_End) || timedCmd == CODE(animCmd_AddHitbox) ||
            (u32)timedCmd == ((u32)CODE(animCmd_PlaySoundEffect) | 1)) {
          TIME(loopAt, 0x08003564, 0x0809984D, ROM);
          TIME(0x0809984C, 0x0809984C, (u32)gAnimCmdTable[~*cmd]);
        } else {
          TIME(loopAt, 0x08003560, 0x08003567, ROM);
        }
        loopAt = 0x08003556;
#endif
        ret = CALL(gAnimCmdTable[~*cmd])((void *)cmd, s);
        TIME(0x08003566, 0x0800356A, ret == 1 ? 0x08003591 : 0x0800356D);
        if (ret != 1) {
#ifdef MATCHING
          register const s32 *newScript asm("r2");
#else
          const s32 *newScript;
#endif
          TIME(0x0800356C, 0x08003572, ret != -1 ? 0x080035E1 : 0x08003575);
          if (ret != -1) {
            TIME(0x080035E0, 0x080035E2, 0x080035EF);
            TIME(0x080035EE, 0x080035F2, BACK);
            return ret;
          }
          variants = gRefSpriteTablesFull->animations[s->graphics.anim];
          newScript = variants[s->variant];
          s->animCursor = 0;
          script = newScript;
          TIME(0x08003574, 0x0800358E, 0x08003591, IW, sAt, tblAt, ROM, sAt, ROM, sAt);
        }
        cmd = ReadInstruction(script, s->animCursor);
        TIME(0x08003590, 0x0800359A, *cmd < 0 ? 0x08003557 : 0x0800359D, sAt, ROM);
      }
    }

    s->qAnimDelay += ((const struct ACmd_ShowFrame *)cmd)->delay << 8;
    s->qAnimDelay -= s->animSpeed * 0x10;
    {
      s32 frame = ((const struct ACmd_ShowFrame *)cmd)->index;

      TIME(0x0800359C, 0x080035BA, frame == -1 ? 0x080035E5 : 0x080035BD, ROM, sAt, sAt, sAt, sAt, ROM);
      if (frame != -1) {
        const struct SpriteTables *sprTables = gRefSpriteTablesFull;
        s->dimensions = (const struct SpriteDimensions *)&sprTables->dimensions[s->graphics.anim][frame];
        TIME(0x080035BC, 0x080035D4, 0x080035E7, IW, sAt, tblAt, ROM, sAt);
      } else {
        s->dimensions = (const struct SpriteDimensions *)-1;
        TIME(0x080035E4, 0x080035E4, 0x080035E7, sAt);
      }
    }
    s->animCursor += 2;
    TIME(0x080035E6, 0x080035F2, BACK, sAt, sAt);
  }
  return 1;
}

/** 0x080035F4, animCmd_GetTiles: the frame's tiles, by the command's index, go on the list to copy to video memory,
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
      TIME(0x080035F4, 0x08003620, 0x08003639, sAt, sAt, sAt, cmdAt, IW, tblAt, sAt, cmdAt);
      s->graphics.src = &gRefSpriteTablesFull->tiles_8bpp[tileIndex * 64];
      s->graphics.size = cmd->numTilesToCopy * 64;
      TIME(0x08003638, 0x08003652, BACK, sAt, IW, IW, IW, IW);
    } else {
      TIME(0x080035F4, 0x0800360E, 0x08003629, sAt, sAt, sAt, cmdAt);
      s->graphics.src = &gRefSpriteTablesFull->tiles_4bpp[tileIndex * 32];
      s->graphics.size = cmd->numTilesToCopy * 32;
      TIME(0x08003628, 0x08003652, BACK, IW, tblAt, sAt, cmdAt, sAt, IW, IW, IW, IW);
    }
    gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex] = &s->graphics;
    gVramGraphicsCopyQueueIndex = (gVramGraphicsCopyQueueIndex + 1) & 31;
  }
#ifndef MATCHING
  else {
    TIME(0x080035F4, 0x08003608, 0x08003651, sAt, sAt, sAt);
    TIME(0x08003650, 0x08003652, BACK);
  }
#endif
  return 1;
}

/** 0x08004A84, animCmd_GetPalette: the command's colours go to the sprites' palette, unless the sprite keeps its own. */
s32 animCmd_GetPalette(void *cursor, struct Sprite *s) {
  struct ACmd_GetPalette *cmd = cursor;
#ifndef MATCHING
  u32 sAt = (u32)s, cmdAt = (u32)cmd, tblAt = (u32)gRefSpriteTablesFull;
#endif

  s->animCursor += 3;
  TIME(0x08004A84, 0x08004A9A, (s->frameFlags & SPRITE_FLAG_MASK_18) ? 0x08004AD9u : 0x08004A9Du, sAt, sAt, sAt);
  if (!(s->frameFlags & SPRITE_FLAG_MASK_18)) {
    s32 paletteIndex = cmd->palId;

    DMA3_COPY32(&gRefSpriteTablesFull->palettes[paletteIndex * 16], &gObjPalette[s->palId * 16 + cmd->insertOffset], cmd->numColors * 2);
    gFlags |= 0x2;
    TIME(0x08004A9C, 0x08004AD6, 0x08004AD9u, cmdAt, IW, tblAt, 0x040000D4u, sAt, cmdAt, 0x040000D8u, cmdAt, 0x040000DCu,
         0x040000DCu, IW, IW);
  }
  TIME(0x08004AD8, 0x08004ADE, BACK);
  return 1;
}

/** The command that sets one of a sprite's hitboxes, flipped to match the sprite's flags, or clears it when all four
 *  bounds are zero. */
struct ACmd_Hitbox {
  /* 0x00 */ s32 cmdId;
  /* 0x04 */ struct Hitbox hitbox;
};

/** 0x08003660, animCmd_AddHitbox: copies the command's hitbox into the sprite, clears it if all four bounds are zero,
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
    TIME(0x08003660, 0x0800368A, none ? 0x0800368Du : 0x080036A5u, cmdAt, sAt, sAt, DMA3, cmdAt);
    if (none) TIME(0x0800368C, 0x08003698, 0x08003709u, sAt);
    else {
      TIME(0x080036A4, 0x080036AE, (s->frameFlags & 0x800) ? 0x080036B1u : 0x080036D9u, sAt);
      if (s->frameFlags & 0x800) TIME(0x080036B0, 0x080036D6, 0x080036D9u, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt);
      TIME(0x080036D8, 0x080036E2, (s->frameFlags & 0x400) ? 0x080036E5u : 0x08003709u, sAt);
      if (s->frameFlags & 0x400) TIME(0x080036E4, 0x08003706, 0x08003709u, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt);
    }
    TIME(0x08003708, 0x0800370E, BACK);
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
