// A sprite drawn into a background and its animation, text written on a background, and the commands of an animation
// drawn into one.
#include "bg_anim.h"
#include "animation.h"
#include "core.h"
#include "screen.h"
#include "time.h"
#include "time_objects.h"

/** Which background a sprite is drawn into, in its flags. */
#define SPRITE_FLAG_MASK_BG_ID 0x18000
// where a command is in its list, in words
#define ReadInstruction(script, cursor) ((void *)(script) + (cursor) * sizeof(s32))

/** The sprites the game put on a background this frame, for the V-blank to draw (background.c). */
extern struct Sprite *gBgSprites[];
/** The commands of an animation drawn into a background, by their number: -1 is the first. */
extern const AnimationCommandFunc gAnimCmdTable_BG[12];
s32 Mod(s32 num, s32 denom);

/** UpdateSpriteAnimation_BG, 0x08002658: a sprite drawn into a background, a frame on in its animation. As
 *  UpdateSpriteAnimation, but an animation that is over stays over even when it's given another, and the commands
 *  are the backgrounds' own. */
s32 UpdateSpriteAnimation_BG(struct Sprite *s) {
#ifndef MATCHING
  u32 sAt = (u32)s;
  TIME(0x08002658, 0x08002666, (s->frameFlags & SPRITE_FLAG_ANIM_OVER) ? 0x08002669 : 0x0800266D, sAt);
#endif
  if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
    TIME(0x08002668, 0x0800266A, 0x08002773);
    TIME(0x08002772, 0x08002776, BACK);
    return 0;
  }

#ifndef MATCHING
  TIME(0x0800266C, 0x0800267C, (s->prevVariant != s->variant) ? 0x08002687 : 0x0800267F, sAt, sAt);
  if (s->prevVariant == s->variant) {
    TIME(0x0800267E, 0x08002684, (s->prevAnim != s->graphics.anim) ? 0x08002687 : 0x0800269D, sAt, sAt);
  }
#endif
  if (s->prevVariant != s->variant || s->prevAnim != s->graphics.anim) {
    s->graphics.size = 0;
    s->prevVariant = s->variant;
    s->prevAnim = s->graphics.anim;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    TIME(0x08002686, 0x0800269A, 0x0800269D, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt, sAt);
  }

  TIME(0x0800269C, 0x080026A4, s->qAnimDelay > 0 ? 0x080026A7 : 0x080026B9, sAt, sAt);
  if (s->qAnimDelay > 0) {
    s->qAnimDelay -= s->animSpeed * 16;
    TIME(0x080026A6, 0x080026B2, 0x08002771, sAt, sAt);
    TIME(0x08002770, 0x08002776, BACK);
  } else {
    s32 ret;
    const s32 *cmd;
    const s32 *script;
    const s32 *const *variants;
    u32 tblAt = (u32)gRefSpriteTablesFull;
#ifndef MATCHING
    u32 loopAt;
#endif

    variants = gRefSpriteTablesFull->animations[s->graphics.anim];
    script = variants[s->variant];
    cmd = ReadInstruction(script, s->animCursor);
    TIME(0x080026B8, 0x080026D8, *cmd < 0 ? 0x080026DB : 0x08002723, IW, sAt, tblAt, ROM, sAt, ROM, sAt, ROM);
#ifndef MATCHING
    // the first command loads the table's address at 0x080026DA, and each one after starts past that load
    loopAt = 0x080026DA;
#endif
    while (*cmd < 0) {
#ifndef MATCHING
      // a command timed by its own runs is called through the veneer at 0x0809984C; the rest aren't timed yet
      s32 animCmd_JumpBack_BG(void *cursor, struct Sprite *s);
      if (gAnimCmdTable_BG[~*cmd] == CODE(animCmd_GetPalette_BG) || gAnimCmdTable_BG[~*cmd] == CODE(animCmd_GetTiles_BG) ||
          gAnimCmdTable_BG[~*cmd] == CODE(animCmd_JumpBack_BG)) {
        TIME(loopAt, 0x080026EA, 0x0809984D, ROM);
        TIME(0x0809984C, 0x0809984C, (u32)gAnimCmdTable_BG[~*cmd]);
      } else {
        TIME(loopAt, 0x080026E6, 0x080026ED, ROM);
      }
      loopAt = 0x080026DC;
#endif
      ret = CALL(gAnimCmdTable_BG[~*cmd])((void *)cmd, s);
      TIME(0x080026EC, 0x080026F0, ret == 1 ? 0x08002717 : 0x080026F3);
      if (ret != 1) {
#ifdef MATCHING
        register const s32 *newScript asm("r1");
#else
        const s32 *newScript;
#endif
        TIME(0x080026F2, 0x080026F8, ret != -1 ? 0x08002765 : 0x080026FB);
        if (ret != -1) {
          TIME(0x08002764, 0x08002766, 0x08002773);
          TIME(0x08002772, 0x08002776, BACK);
          return ret;
        }
        variants = gRefSpriteTablesFull->animations[s->graphics.anim];
        newScript = variants[s->variant];
        s->animCursor = 0;
        script = newScript;
        TIME(0x080026FA, 0x08002714, 0x08002717, IW, sAt, tblAt, ROM, sAt, ROM, sAt);
      }
      cmd = ReadInstruction(script, s->animCursor);
      TIME(0x08002716, 0x08002720, *cmd < 0 ? 0x080026DD : 0x08002723, sAt, ROM);
    }

    s->qAnimDelay += ((const struct ACmd_ShowFrame *)cmd)->delay << 8;
    s->qAnimDelay -= s->animSpeed * 0x10;
    {
      s32 frame = ((const struct ACmd_ShowFrame *)cmd)->index;

      TIME(0x08002722, 0x08002740, frame == -1 ? 0x08002769 : 0x08002743, ROM, sAt, sAt, sAt, sAt, ROM);
      if (frame != -1) {
        const struct SpriteTables *sprTables = gRefSpriteTablesFull;
        s->dimensions = (const struct SpriteDimensions *)&sprTables->dimensions[s->graphics.anim][frame];
        TIME(0x08002742, 0x0800275A, 0x0800276B, IW, sAt, tblAt, ROM, sAt);
      } else {
        s->dimensions = (const struct SpriteDimensions *)-1;
        TIME(0x08002768, 0x08002768, 0x0800276B, sAt);
      }
    }
    s->animCursor += 2;
    TIME(0x0800276A, 0x08002776, BACK, sAt, sAt);
  }
  return 1;
}

/** animCmd_GetTiles_BG, 0x08002778: the frame's tiles, by the command's index, go on the list to copy to video
 *  memory, unless the sprite keeps its own. */
s32 animCmd_GetTiles_BG(void *cursor, struct Sprite *s) {
  struct ACmd_GetTiles *cmd = cursor;
#ifndef MATCHING
  u32 sAt = (u32)s, cmdAt = (u32)cmd, tblAt = (u32)gRefSpriteTablesFull;
#endif

  s->animCursor += 3;
  if ((s->frameFlags & SPRITE_FLAG_MASK_19) == 0) {
    s32 tileIndex = cmd->tileIndex;

    TIME(0x08002778, 0x08002792, tileIndex < 0 ? 0x08002795 : 0x080027AD, sAt, sAt, sAt, cmdAt);
    if (tileIndex < 0) {
      s->graphics.src = &gRefSpriteTablesFull->tiles_8bpp[tileIndex * 64];
      s->graphics.size = cmd->numTilesToCopy * 64;
    } else {
      s->graphics.src = &gRefSpriteTablesFull->tiles_4bpp[tileIndex * 32];
      s->graphics.size = cmd->numTilesToCopy * 32;
    }
    gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex] = &s->graphics;
    gVramGraphicsCopyQueueIndex = (gVramGraphicsCopyQueueIndex + 1) & 31;
#ifndef MATCHING
    // the two ways to the tiles' address and size meet at the store of the size
    if (tileIndex < 0) {
      TIME(0x08002794, 0x080027A4, 0x080027BD, IW, tblAt, sAt, cmdAt);
      TIME(0x080027BC, 0x080027D6, BACK, sAt, IW, IW, IW, IW);
    } else {
      TIME(0x080027AC, 0x080027D6, BACK, IW, tblAt, sAt, cmdAt, sAt, IW, IW, IW, IW);
    }
#endif
  }
#ifndef MATCHING
  else {
    TIME(0x08002778, 0x0800278C, 0x080027D5, sAt, sAt, sAt);
    TIME(0x080027D4, 0x080027D6, BACK);
  }
#endif
  return 1;
}

/** DisplaySprite_BG, 0x08002888: the sprite goes on the list of those the V-blank draws into a background, and its
 *  background is scrolled so the frame's corner comes where the sprite is: a rotating background by its own
 *  registers, any other by its scroll. */
void DisplaySprite_BG(struct Sprite *s) {
  const struct SpriteDimensions *dims;

  gBgSprites[gBgSpritesCount] = s;
  gBgSpritesCount++;

  TIME(0x08002888, 0x080028AA, s->dimensions == (void *)-1 ? 0x0800294Bu : 0x080028ADu, IW, IW, IW, IW, IW);
  if (s->dimensions != (void *)-1) {
    u32 bg;

    dims = s->dimensions;
    bg = (s->frameFlags & SPRITE_FLAG_MASK_BG_ID) >> 15;
#ifndef MATCHING
    TIME(0x080028AC, 0x080028BA, bg <= 1 ? 0x08002919u : 0x080028BDu, IW);
    if (bg > 1) TIME(0x080028BC, 0x080028C6, !(gDispCnt & 3) ? 0x08002919u : 0x080028C9u, IW);
#endif
    if (bg > 1 && (gDispCnt & 3)) {
      s32 x, y;

      TIME(0x080028C8, 0x080028D8, 0x080997E9u, ROM, IW);
      TIME_MOD(dims->offsetX - s->x, 16);
      x = Mod(dims->offsetX - s->x, 16);
      gBgAffineRegs[bg - 2].x = x << 8;

      TIME(0x080028DA, 0x080028FA, 0x080997E9u, IW, ROM, IW);
      TIME_MOD(dims->offsetY - s->y, 8);
      y = Mod(dims->offsetY - s->y, 8);
      gBgAffineRegs[bg - 2].y = y << 8;
      TIME(0x080028FC, 0x08002904, 0x0800294Bu, IW);
    } else {
      s32 x, y;

      TIME(0x08002918, 0x08002928, 0x080997E9u, ROM, IW);
      TIME_MOD(dims->offsetX - s->x, 16);
      x = Mod(dims->offsetX - s->x, 16);
      gBgScrollRegs[bg][0] = x;

      TIME(0x0800292A, 0x08002942, 0x080997E9u, IW, ROM, IW);
      TIME_MOD(dims->offsetY - s->y, 8);
      y = Mod(dims->offsetY - s->y, 8);
      gBgScrollRegs[bg][1] = y;
      TIME(0x08002944, 0x08002948, 0x0800294Bu, IW);
    }
  }
  TIME(0x0800294A, 0x08002952, BACK);
}

/** sub_80031E8, 0x080031E8: a line of text written on a background. Each character's tile is copied from the font to
 *  `dest`, one after the other, and the background's map takes them from column `x` of row `y` on, in the palette
 *  given, up to the text's closing zero. Gives back how many bytes of tiles it copied. */
u32 sub_80031E8(void *dest, const void *font, u16 x, u16 y, u8 bg, const u8 *text, u8 palette) {
  u8 i = 0;
  u16 cnt = gBgCntRegs[bg];
  void *tiles = (void *)VRAM + ((cnt & 0xC) << 12);
  u32 screen = 0x1F00;
  u16 *map;

  // where the background's map is, a step at a time, as the original's compiler had it
  screen &= cnt;
  screen <<= 3;
  screen += VRAM;
  screen += y * 64;
  map = (u16 *)(screen + x * 2);
#ifdef MATCHING
  asm("" ::"r"(map));
#endif

  for (; text[i] != 0; i++) {
    void *tile = dest + i * 32;

    CpuFastSet(font + text[i] * 32, tile, 8);
    // the tile's number among the background's, kept where the background's control was
    cnt = (u32)(tile - tiles) / 32;
    *(u16 *)((void *)map + (i << 1)) = cnt | (palette << 12);
  }
  return i * 32;
}

// The commands of an animation drawn into a background, each as the sprites' own (animation.c) but for the colours,
// which go to the backgrounds' palette.

/** animCmd_GetPalette_BG, 0x08003288: the command's colours go to the backgrounds' palette, unless the sprite keeps
 *  its own. */
s32 animCmd_GetPalette_BG(void *cursor, struct Sprite *s) {
  struct ACmd_GetPalette *cmd = cursor;
#ifndef MATCHING
  u32 cAt = (u32)cursor, sAt = (u32)s;
#endif

  s->animCursor += 3;
  TIME(0x08003288, 0x0800329E, !(s->frameFlags & SPRITE_FLAG_MASK_18) ? 0x080032A1 : 0x080032DD, sAt, sAt, sAt);
  if (!(s->frameFlags & SPRITE_FLAG_MASK_18)) {
    s32 paletteIndex = cmd->palId;

    DMA3_COPY32(&gRefSpriteTablesFull->palettes[paletteIndex * 16], &gBgPalette[s->palId * 16 + cmd->insertOffset], cmd->numColors * 2);
    gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
    TIME(0x080032A0, 0x080032DA, 0x080032DD, cAt, IW, (u32)gRefSpriteTablesFull, 0x040000D4u, sAt, cAt, 0x040000D8u,
         cAt, 0x040000DCu, 0x040000DCu, IW, IW);
  }
  TIME(0x080032DC, 0x080032E2, BACK);
  return 1;
}

/** animCmd_JumpBack_BG, 0x080032F4: the animation goes back as many words as the command says, and goes on. */
s32 animCmd_JumpBack_BG(void *cursor, struct Sprite *s) {
  struct ACmdJumpBack *cmd = cursor;

  s->animCursor -= cmd->offset;
  TIME(0x080032F4, 0x080032FE, BACK, (u32)cmd, (u32)s, (u32)s);
  return 1;
}

/** animCmd_End_BG, 0x08003300: the animation is over. */
s32 animCmd_End_BG(void *cursor, struct Sprite *s) {
  s->frameFlags |= SPRITE_FLAG_ANIM_OVER;
  return 0;
}

/** animCmd_PlaySoundEffect_BG, 0x08003310: the command's sound starts. */
s32 animCmd_PlaySoundEffect_BG(void *cursor, struct Sprite *s) {
  struct ACmd_PlaySoundEffect *cmd = cursor;

  s->animCursor += 2;
  m4aSongNumStart(cmd->songId);
  return 1;
}

/** animCmd_TranslateSprite_BG, 0x08003324: the sprite moves by what the command says. */
s32 animCmd_TranslateSprite_BG(void *cursor, struct Sprite *s) {
  struct ACmd_TranslateSprite *cmd = cursor;

  s->animCursor += 2;
  s->x += cmd->x;
  s->y += cmd->y;
  return 1;
}

/** animCmd_8_BG, 0x08003340: a command of three words that does nothing here. */
s32 animCmd_8_BG(void *cursor, struct Sprite *s) {
  s->animCursor += 3;
  return 1;
}

/** animCmd_SetIdAndVariant_BG, 0x0800334C: the sprite takes the command's animation and variant, and starts it from
 *  its first command. */
s32 animCmd_SetIdAndVariant_BG(void *cursor, struct Sprite *s) {
  struct ACmd_SetIdAndVariant *cmd = cursor;

  s->animCursor += 2;
  s->graphics.anim = cmd->animId;
  s->prevVariant = 0xFF;
  s->variant = cmd->variant;
  return -1;
}

/** animCmd_10_BG, 0x0800336C: a command of four words that does nothing here. The original sets nothing to give
 *  back, so what it gives back is what it was given first, the command's address. */
s32 animCmd_10_BG(void *cursor, struct Sprite *s) {
  s->animCursor += 4;
  return (s32)cursor;
}

/** animCmd_11_BG, 0x08003374: a command of two words that does nothing here. */
s32 animCmd_11_BG(void *cursor, struct Sprite *s) {
  s->animCursor += 2;
  return 1;
}

/** animCmd_12_BG, 0x08003380: a command of two words that does nothing here. */
s32 animCmd_12_BG(void *cursor, struct Sprite *s) {
  s->animCursor += 2;
  return 1;
}
