// The engine's backgrounds.
#include "time.h"
#include "background.h"
#include "animation.h"
#include "core.h"

/** DrawBackground, 0x080BCFFC: a background takes its tile map's size, colours and map. Its tiles go on the list to
 *  copy to video memory and its colours to the backgrounds' palette, each once, and the background on the list of those
 *  to draw in the next V-blank. */
void DrawBackground(struct Background *background) {
  const struct MapHeader *mapHeader = gTilemapsRef[background->tilemapId];
  const u16 *pal;
  const u8 *tiles;
  u32 palSize;
  u16 gfxSize;
#ifndef MATCHING
  u32 bgAt = (u32)background;
  u32 hdrAt = (u32)mapHeader;
#endif

  background->xTiles = mapHeader->xTiles;
  background->yTiles = mapHeader->yTiles;
  tiles = mapHeader->tiles;
  gfxSize = mapHeader->tilesSize;

  TIME(0x080BCFFC, 0x080BD024, !(background->flags & BACKGROUND_DISABLE_TILESET_UPDATE) ? 0x080BD027 : 0x080BD065, bgAt,
       IW, ROM, hdrAt, bgAt, hdrAt, bgAt, hdrAt, hdrAt, bgAt);
  if (!(background->flags & BACKGROUND_DISABLE_TILESET_UPDATE)) {
    ADD_TO_GRAPHICS_QUEUE(tiles, background->graphics.dest, gfxSize);
    background->flags ^= BACKGROUND_DISABLE_TILESET_UPDATE;
    TIME(0x080BD026, 0x080BD062, 0x080BD065, IW, IW, IW, bgAt, IW, IW, IW, IW, IW, bgAt, bgAt);
  }

  pal = mapHeader->palette;
  palSize = mapHeader->palLength;
  background->paletteOffset = mapHeader->palOffset;

  TIME(0x080BD064, 0x080BD07A, !(background->flags & BACKGROUND_DISABLE_PALETTE_UPDATE) ? 0x080BD07D : 0x080BD0D7,
       hdrAt, hdrAt, hdrAt, bgAt, bgAt);
  if (!(background->flags & BACKGROUND_DISABLE_PALETTE_UPDATE)) {
    TIME(0x080BD07C, 0x080BD08A, (gFlags & FLAGS_10000) ? 0x080BD08D : 0x080BD0AD, IW);
    if (gFlags & FLAGS_10000) {
      TIME(0x080BD08C, 0x080BD096, 0x080C4285, bgAt);
      CopyBgPaletteMasked(pal, background->paletteOffset, palSize);
      TIME(0x080BD098, 0x080BD098, 0x080BD0CF);
    } else {
      DMA3_COPY16(pal, gBgPalette + background->paletteOffset, palSize * sizeof(*pal));
      gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
      TIME(0x080BD0AC, 0x080BD0CC, 0x080BD0CF, 0x040000D4u, bgAt, 0x040000D8u, 0x040000DCu, 0x040000DCu, IW);
    }
    background->flags ^= BACKGROUND_DISABLE_PALETTE_UPDATE;
    TIME(0x080BD0CE, 0x080BD0D4, 0x080BD0D7, bgAt, bgAt);
  }

  background->layout = mapHeader->map;

  TIME(0x080BD0D6, 0x080BD0E2, (background->flags & BACKGROUND_FLAG_IS_LEVEL_MAP) ? 0x080BD0E5 : 0x080BD0F1, hdrAt,
       bgAt, bgAt);
  if (background->flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
    background->metatileMap = mapHeader->metatileMap;
    background->mapWidth = mapHeader->mapWidth;
    background->mapHeight = mapHeader->mapHeight;
    TIME(0x080BD0E4, 0x080BD0EE, 0x080BD0F1, hdrAt, bgAt, hdrAt, bgAt, hdrAt, bgAt);
  }

  gBackgroundsCopyQueue[gBackgroundsCopyQueueIndex] = background;
  gBackgroundsCopyQueueIndex = (gBackgroundsCopyQueueIndex + 1) & 15;
  TIME(0x080BD0F0, 0x080BD10E, BACK, IW, IW, IW, IW);
}

/** ClearBackgroundMaps, 0x080BEAB0, the same as Sonic Advance 2's: one of the V-blank's steps. Each background with a
 *  stretch of its map marked to clear, from the first column and row in gBgSprites_Unknown2 to the last, has it filled
 *  with the tile gBgSprites_Unknown1 names, a row at a time or, with no last column, to the last row at once, and its
 *  mark cleared. */
u32 ClearBackgroundMaps(void) {
  u8 bg;

  // (the fill's tile is on the stack, as the original's is)
  for (bg = 0; bg < 4; bg++) {
#ifndef MATCHING
    if (gBgSprites_Unknown2[bg][1] == gBgSprites_Unknown2[bg][3] && gBgSprites_Unknown2[bg][0] == gBgSprites_Unknown2[bg][2])
      TIME(bg == 0 ? 0x080BEAB0 : 0x080BEAC4, 0x080BEAF4, 0x080BECE3, IW, IW, IW, IW);
    else if (gBgSprites_Unknown2[bg][1] != gBgSprites_Unknown2[bg][3])
      TIME(bg == 0 ? 0x080BEAB0 : 0x080BEAC4, 0x080BEADE, 0x080BEAF7, IW, IW);
    else
      TIME(bg == 0 ? 0x080BEAB0 : 0x080BEAC4, 0x080BEAF2, 0x080BEAF7, IW, IW, IW, IW);
#endif
    if (gBgSprites_Unknown2[bg][1] != gBgSprites_Unknown2[bg][3] || gBgSprites_Unknown2[bg][0] != gBgSprites_Unknown2[bg][2]) {
      u16 cnt = gBgCntRegs[bg];
      u8 *map = (u8 *)VRAM + ((cnt & 0x1F00) << 3);
      u8 y = gBgSprites_Unknown2[bg][1];
      u8 x = gBgSprites_Unknown2[bg][0];

      TIME(0x080BEAF6, 0x080BEB20, bg > 1 ? 0x080BEB23 : 0x080BEC09, IW, IW, IW);
      if (bg > 1) TIME(0x080BEB22, 0x080BEB2C, (gDispCnt & 3) ? 0x080BEB2F : 0x080BEC09, IW);
      if (bg > 1 && (gDispCnt & 3)) {
        // a rotating background's map: a byte a tile, its width by its size
        u16 width;
        map += x;
        width = 16 << (cnt >> 14);
        TIME(0x080BEB2E, 0x080BEB40, gBgSprites_Unknown2[bg][3] == 0xFF ? 0x080BEB43 : 0x080BEB99);
        if (gBgSprites_Unknown2[bg][3] == 0xFF) {
          u16 tile = gBgSprites_Unknown1[bg];
          tile |= tile << 8;
          DMA3_FILL16(tile, map + y * width, (gBgSprites_Unknown2[bg][3] - y) * width);
          TIME(0x080BEB42, 0x080BEB7A, 0x080BEC61, IW, y, IW, 0x040000D4, 0x040000D8, IW, gBgSprites_Unknown2[bg][3] - y,
               0x040000DC, 0x040000DC);
          TIME(0x080BEC60, 0x080BEC64, 0x080BECCD);
        } else {
          TIME(0x080BEB98, 0x080BEBA2, y <= gBgSprites_Unknown2[bg][3] ? 0x080BEBA7 : 0x080BEBA5);
          if (y <= gBgSprites_Unknown2[bg][3]) TIME(0x080BEBA6, 0x080BEBB6, 0x080BEBB9);
          else TIME(0x080BEBA4, 0x080BEBA4, 0x080BECCD);
          for (; y <= gBgSprites_Unknown2[bg][3]; y++) {
            u16 tile = gBgSprites_Unknown1[bg];
            tile |= tile << 8;
            DMA3_FILL16(tile, map + y * width, (gBgSprites_Unknown2[bg][2] - x + 1) >> 1);
            TIME(0x080BEBB8, 0x080BEBF8, (u8)(y + 1) <= gBgSprites_Unknown2[bg][3] ? 0x080BEBB9 : 0x080BEBFB, IW, y, IW, 0x040000D4,
                 0x040000D8, IW, 0x040000DC, 0x040000DC, IW);
            if ((u8)(y + 1) > gBgSprites_Unknown2[bg][3]) TIME(0x080BEBFA, 0x080BEBFA, 0x080BECCD);
          }
        }
      } else {
        // a text background's map: a halfword a tile, 32 or 64 tiles wide
        int width = 32;
        map += x * 2;
        if ((u8)((gBgCntRegs[bg] >> 14) - 2) <= 1) width = 64;
        TIME(0x080BEC08, 0x080BEC1E, width == 64 ? 0x080BEC21 : 0x080BEC23, IW);
        TIME(width == 64 ? 0x080BEC20 : 0x080BEC22, 0x080BEC2A, gBgSprites_Unknown2[bg][2] == 0xFF ? 0x080BEC2D : 0x080BEC79, IW);
        if (gBgSprites_Unknown2[bg][2] == 0xFF) {
          DMA3_FILL16(gBgSprites_Unknown1[bg], map + y * width * 2, (gBgSprites_Unknown2[bg][3] - y) * width * 2);
          TIME(0x080BEC2C, 0x080BEC64, 0x080BECCD, IW, width * 2, IW, 0x040000D4, 0x040000D8, IW, gBgSprites_Unknown2[bg][3] - y,
               0x040000DC, 0x040000DC);
        } else {
          TIME(0x080BEC78, 0x080BEC88, y > gBgSprites_Unknown2[bg][3] ? 0x080BECCD : 0x080BEC8B, IW);
          for (; y <= gBgSprites_Unknown2[bg][3]; y++) {
            DMA3_FILL16(gBgSprites_Unknown1[bg], map + y * width * 2, (gBgSprites_Unknown2[bg][2] - x + 1) * 2);
            TIME(y == gBgSprites_Unknown2[bg][1] ? 0x080BEC8A : 0x080BEC96, 0x080BECCA, (u8)(y + 1) <= gBgSprites_Unknown2[bg][3] ? 0x080BEC97 : 0x080BECCD, IW, y,
                 IW, 0x040000D4, 0x040000D8, IW, 0x040000DC, 0x040000DC, IW);
          }
        }
      }
      DMA3_FILL32(0, gBgSprites_Unknown2[bg], 4);
      TIME(0x080BECCC, 0x080BECE0, 0x080BECE3, DMA3);
    }
    TIME(0x080BECE2, bg + 1 < 4 ? 0x080BECEC : 0x080BECEA, bg + 1 < 4 ? 0x080BEAC5 : 0x080BECEF);
  }
  TIME(0x080BECEE, 0x080BECFE, BACK);
  return 1;
}

// ---------------------------------------------------------------------------------------------------------------
// The sprites the game draws into a background's tile map, in the V-blank. The same as Sonic Advance 2's but for where
// a sprite keeps each of its values and how its frame's sizes are found, and written from the original's instructions:
// SAT-R/sa3 keeps this function as assembly.

/** The sprites the game put on backgrounds this frame, and how many. */
extern struct Sprite *gBgSprites[];
extern u8 gBgSpritesCount;
extern u16 gBgCntRegs[4];
/** Each sprite shape and size's width and height in pixels. */
extern const u8 gOamShapesSizes[12][2];

// Each value read through a pointer, as the processor reads it: a word or a halfword where one starts, and where one
// doesn't, the word around it turned round to the address, a halfword the same, and a signed halfword only the byte
// there. A frame's sizes, from `dims`, are read so (struct SpriteDimensions: oamIndex with the flips in its two highest
// bits, numSubframes, width and height halfwords, offsetX and offsetY signed halfwords, at 0, 2, 4, 6, 8 and 0x0A).
#ifdef MATCHING
#define BG_SPRITE_STORE16(at, value) (*(vu16 *)(at) = (value))
#define BG_SPRITE_OAM(from, to, fetching) DMA3_SET(from, to, 0x80000003)
#define ARM_LDR(at) (*(const vu32 *)(at))
#define ARM_LDRH(at) ((u32)*(const vu16 *)(at))
#define ARM_LDRSH(at) ((s32)*(const volatile s16 *)(at))
// A local the C reads before it ever sets it is, as the console's compiler leaves it, what its stack held there.
#define BG_SPRITE_LEFTOVER(local, at) ((void)0)
#else
/** A halfword stored where the console has the address, the lowest bit dropped as its store drops it (hardware.c). */
void console_store16(u32 at, u16 value);
/** DMA channel 3 started as the console's is, copying into a value of the Dreamport's own, as onto the console's stack,
 *  with where the original's processor is fetching as it starts, which a register nobody can read gives its first unit. */
void console_dma3_into(u32 src, void *dest, u32 control, u32 fetching);
#define BG_SPRITE_STORE16(at, value) console_store16((u32)(at), (value))
#define BG_SPRITE_OAM(from, to, fetching) console_dma3_into((u32)(from), to, 0x80000003, (fetching))
#define ARM_LDR(at) ({ u32 at_ = (u32)(at), w_ = *(const u32 *)(at_ & ~3u), by_ = (at_ & 3) * 8; by_ ? w_ >> by_ | w_ << (32 - by_) : w_; })
#define ARM_LDRH(at) ({ u32 at_ = (u32)(at), h_ = *(const u16 *)(at_ & ~1u); at_ & 1 ? h_ >> 8 | h_ << 24 : h_; })
#define ARM_LDRSH(at) ({ u32 at_ = (u32)(at); at_ & 1 ? (s32)*(const s8 *)at_ : (s32)*(const s16 *)at_; })
// A local the C reads before it ever sets it, which the original keeps at `at` in its frame, below its eight pushes and
// its 0x44 bytes of locals: what the console's stack held there, as the Dreamport keeps it (kit/gba/c/stack.h), from
// where the stack pointer was as the function was called.
#include "stack.h"
#define BG_SPRITE_LEFTOVER(local, at) ((local) = (u32)gba_stack_peek((u32)gba_stack_asm_sp(-0x64 + (at)), 4))
#endif

/** DrawSpritesOnBackgrounds, 0x080BE308, dp:unaligned: in the V-blank, each sprite the game put on a background is drawn into
 *  that background's tile map, each part of each of its frame's pieces a tile number: in a rotating background, a byte
 *  a tile, two at a time; in a tiled one, a halfword a tile with its palette and flips. Gives back FALSE outside the
 *  V-blank, the step not done, and TRUE once the sprites are drawn and the list emptied. */
bool32 DrawSpritesOnBackgrounds(void) {
  u16 oam[3];
  u32 tileShift = 5, rowBytes, tilesX, tilesY, rows, left, i, part, nextPart;
  u32 bgVram, bgBase, cnt, bgId, s, dims, from, flags, anim, frame;
  // the byte waiting for its neighbour in a rotating background's map, kept at 0x24 in the original's frame: it's set
  // only at an even byte, so a row whose first byte is odd puts beside it what the stack held there
  u32 held;
  s32 x, y, step;
  u32 at, row;
  u16 tile;

  BG_SPRITE_LEFTOVER(held, 0x24);

  // (timed up to the first sprite: the display's status looked at at its load's time, and the ways out before it)
  TIME(0x080BE308, 0x080BE318, 0x080BE31B);
  if (!(REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK)) {
    TIME(0x080BE31A, 0x080BE322, 0x080BE325, 0x04000004);
    TIME(0x080BE324, 0x080BE326, 0x080BE82B);
    TIME(0x080BE82A, 0x080BE838, BACK);
    return FALSE;
  }
  TIME(0x080BE31A, 0x080BE322, 0x080BE32D, 0x04000004);
  if (gBgSpritesCount == 0) {
    TIME(0x080BE32C, 0x080BE334, 0x080BE829, IW);
    TIME(0x080BE828, 0x080BE838, BACK);
    return TRUE;
  }
  TIME(0x080BE32C, 0x080BE332, 0x080BE337, IW);

  for (i = 0; i < gBgSpritesCount; i = (u8)(i + 1)) {
    s = (u32)gBgSprites[i];
    frame = ARM_LDR(s + 0x04);
    if (frame == 0xFFFFFFFF) continue;
    // the frame's sizes, from the tables' list of each animation's: twelve bytes each, or sixteen for a frame that
    // says which tiles it's made of
    anim = ARM_LDRH(s + 0x0C);
    dims = ARM_LDR(ARM_LDR((u32)gRefSpriteTables + 4) + anim * 4);
    dims += (frame >> 28) == 0 ? frame * 12 : frame << 4;

    flags = ARM_LDR(s + 0x08);
    bgId = (flags & 0x18000) >> 15;
    cnt = gBgCntRegs[bgId];
    bgVram = ((cnt & 0xC) << 12) + VRAM;
    bgBase = ((cnt & 0x1F00) << 3) + VRAM;
    if (cnt & 0x80) tileShift = 6;
    // the frame's pieces: the tables' list of each animation's pieces, this animation's, and this frame's first
    from = ARM_LDR((u32)gRefSpriteTables + 8);
    from = ARM_LDR(from + anim * 4);
    from += (ARM_LDRH(dims) & 0x3FFF) * 6;

    if (bgId > 1 && (gDispCnt & 3) != 0) {
      // a rotating background: a byte a tile, its rows as wide as the background, 16 pixels at a time across
      rowBytes = (0x100000u << (cnt >> 14)) >> 16;
      for (part = 0; part < ARM_LDRH(dims + 2); part = nextPart) {
        BG_SPRITE_OAM(from, oam, 0x080BE446);
        from += 6;
        tilesX = gOamShapesSizes[(oam[0] & 0xC000) >> 12 | (oam[1] & 0xC000) >> 14][0] >> 3;
        tilesY = gOamShapesSizes[(oam[0] & 0xC000) >> 12 | (oam[1] & 0xC000) >> 14][1] >> 3;
        y = ARM_LDRSH(s + 0x12) - ARM_LDRSH(dims + 0x0A);
        x = (ARM_LDRSH(s + 0x10) - ARM_LDRSH(dims + 0x08)) & ~0xF;
        row = bgBase + (u32)(((s32)((oam[0] & 0xFF) + y) >> 3) * (s32)rowBytes);
        tile = (u16)(((ARM_LDR(s) - bgVram) >> tileShift) + (oam[2] & 0x3FF)) & 0xFF;
        rows = (u8)(tilesY - 1);
        nextPart = (u8)(part + 1);
        if (tilesY == 0) continue;
        for (;;) {
          at = row + (u32)((s32)((oam[1] & 0x1FF) + x) >> 3);
          left = (u8)(tilesX - 1);
          if (tilesX != 0) {
            for (;;) {
              if (!(at & 1)) {
                held = tile;
              } else {
                held = (u16)(held | (u32)tile << 8);
                BG_SPRITE_STORE16(at, (u16)held);
              }
              tile = (u16)(tile + 1);
              at++;
              if (left == 0) break;
              left = (u8)(left - 1);
            }
          }
          // a byte left over at an odd address: the processor's halfword load there turns the halfword round, so
          // the byte beside it it meant to keep comes back 0, and goes in so
          if (at & 1) BG_SPRITE_STORE16(at, (u16)held);
          row += (u32)(s32)(s8)rowBytes;
          if (rows == 0) break;
          rows = (u8)(rows - 1);
        }
      }
    } else {
      // a tiled background: a halfword a tile, with the sprite's palette and its flips, 8 pixels at a time
      rowBytes = (u8)((gBgCntRegs[bgId] >> 14) - 2) <= 1 ? 0x40 : 0x20;
      for (part = 0; part < ARM_LDRH(dims + 2); part = nextPart) {
        u32 oamY, oamX, shapeSize;
        s32 across;
        BG_SPRITE_OAM(from, oam, 0x080BE5F8);
        from += 6;
        shapeSize = (oam[0] & 0xC000) >> 12 | (oam[1] & 0xC000) >> 14;
        tilesX = gOamShapesSizes[shapeSize][0] >> 3;
        tilesY = gOamShapesSizes[shapeSize][1] >> 3;
        oamX = oam[1] & 0x1FF;
        oamY = oam[0] & 0xFF;
        oam[2] = (u16)(oam[2] + (*(const u8 *)(s + 0x1F) << 12));

        if (((ARM_LDR(s + 0x08) >> 11) & 1) != ARM_LDRH(dims) >> 15) {
          oam[1] ^= 0x2000;
          y = ARM_LDRSH(s + 0x12) + ((ARM_LDRH(dims) & 0x4000) ? ARM_LDRSH(dims + 0x0A) : (s32)(ARM_LDRH(dims + 6) - ARM_LDRSH(dims + 0x0A))) - 8;
          oamY = (u16)-oamY;
        } else {
          y = ARM_LDRSH(s + 0x12) - ARM_LDRSH(dims + 0x0A);
        }
        if (((ARM_LDR(s + 0x08) >> 10) ^ (ARM_LDRH(dims) >> 14)) & 1) {
          oam[1] ^= 0x1000;
          x = ARM_LDRSH(s + 0x10) + ((ARM_LDRH(dims) & 0x4000) ? ARM_LDRSH(dims + 0x08) : (s32)(ARM_LDRH(dims + 4) - ARM_LDRSH(dims + 0x08))) - 8;
          oamX = (u16)-oamX;
        } else {
          x = ARM_LDRSH(s + 0x10) - ARM_LDRSH(dims + 0x08);
        }
        x &= ~0xF;
        y &= ~7;
        step = (oam[1] & 0x1000) ? -2 : 2;
        // a row of the map on, as a signed byte of twice its width, back for a piece turned upside down
        across = (s32)(s8)(u8)(((oam[1] & 0x2000) ? 0u - (rowBytes << 25) : rowBytes << 25) >> 24);
        row = bgBase + (u32)(((s32)(y + (s16)oamY) >> 2) * (s32)rowBytes);
        tile = (u16)(((ARM_LDR(s) - bgVram) >> tileShift) + (oam[2] & 0xF3FF) + ((oam[1] & 0x3000) >> 2));
        rows = (u8)(tilesY - 1);
        nextPart = (u8)(part + 1);
        if (tilesY == 0) continue;
        for (;;) {
          at = row + (u32)((s32)((s16)oamX + x) >> 2);
          left = (u8)(tilesX - 1);
          if (tilesX != 0) {
            for (;;) {
              BG_SPRITE_STORE16(at, tile);
              tile = (u16)(tile + 1);
              at += (u32)step;
              if (left == 0) break;
              left = (u8)(left - 1);
            }
          }
          row += (u32)across;
          if (rows == 0) break;
          rows = (u8)(rows - 1);
        }
      }
    }
  }
  gBgSpritesCount = 0;
  return TRUE;
}

// ---------------------------------------------------------------------------------------------------------------
// The V-blank's fourth step, the same as Sonic Advance 2's but for what it keeps on the stack. SAT-R/sa3 keeps it as
// assembly, so this is written from the instructions.

// background.flags, as this step reads them: a background that scrolls, copied only when it moves onto another tile
// and kept within its map; a map turned upside down, its rows from the bottom; and one turned left to right, each row
// from its end. A tile turned so has the matching flip bits of its number changed.
#define BACKGROUND_SCROLLS 0x20
#define BACKGROUND_FLIP_Y 0x80
#define BACKGROUND_FLIP_X 0x100
#define TILE_FLIP_X 0x400
#define TILE_FLIP_Y 0x800

/** The backgrounds' scroll registers as the game keeps them (core.h has them). The BIOS's division (hardware.c). */
s32 Div(s32 num, s32 denom);

#ifdef MATCHING
#define BG_COPY(from, to, control) DMA3_SET(from, to, control)
#define BG_MAP_LDRH(at) ARM_LDRH(at)
#else
#define BG_COPY(from, to, control) console_dma3((u32)(from), (u32)(to), (control))
/** A halfword loaded where the console has the address, in whichever memory shows there (hardware.c): a map's rows
 *  read backwards can run off the start of a memory, which shows again below it. */
u16 console_load16(u32 at);
#define BG_MAP_LDRH(at) ({ u32 at_ = (u32)(at), h_ = console_load16(at_); at_ & 1 ? h_ >> 8 | h_ << 24 : h_; })
#endif

// The original keeps seventeen words of its own on the stack, under its eight pushes, and reads them back as it goes. A
// pointer can lead a read into them, and a copy long enough writes over them, after which the original goes on with
// what the copy left. So each is stored where and when the original stores it and read back where it reads it. `frame`
// is where they start, 0x64 bytes under the stack pointer as the function was called: the map's width at 0, a wide
// row's second half at 4, a tile's bytes at 8, a row's at 12, the column and row the view starts at at 16 and 20, a
// level's block column, the column in it, a run's bytes and the next column at 24, 28, 32 and 56, or at 36, 40, 44 and
// 52 when it scrolls, the columns past the map's edge, 16 bits up, at 48, the place a turned tile goes at 60, and
// where a level's rows come from, or how far apart a scrolled map's are, at 64.
#ifdef MATCHING
// (the stack takes the frame's room from what the console's compiler makes of this C: the five registers it pushes for
// it, a word it keeps beside these, and 19 words here are the original's 100 bytes, its eight pushes and seventeen words,
// so the stack goes as far down as the original's and no further)
#define BG_FRAME_ROOM u32 frameRoom[19];
#define BG_FRAME_AT() ((u32)frameRoom)
#define BG_FRAME_PUSHES(frame) ((void)0)
#define BG_SLOT(frame, at) (*(vu32 *)((frame) + (at)))
#define BG_FRAME(frame, at, value) (BG_SLOT(frame, at) = (u32)(value))
#else
#define BG_FRAME_ROOM
#define BG_FRAME_AT() ((u32)gba_stack_asm_sp(-0x64))
// The eight pushes above them, as the original's start makes them: lr, r7, r6, r5 and r4, then r10, r9 and r8 through
// r7, r6 and r5, each as whoever called the function left it, where the stack knows it.
#define BG_FRAME_PUSH(frame, at, reg) do { \
    uint64_t v_ = gba_stack_asm_caller(reg); \
    if (v_ != GBA_STACK_NONE) BG_FRAME(frame, at, (u32)v_); \
  } while (0)
#define BG_FRAME_PUSHES(frame) do { \
    BG_FRAME_PUSH(frame, 0x44, 8); BG_FRAME_PUSH(frame, 0x48, 9); BG_FRAME_PUSH(frame, 0x4C, 10); BG_FRAME_PUSH(frame, 0x50, 4); \
    BG_FRAME_PUSH(frame, 0x54, 5); BG_FRAME_PUSH(frame, 0x58, 6); BG_FRAME_PUSH(frame, 0x5C, 7); BG_FRAME_PUSH(frame, 0x60, 14); \
  } while (0)
#define BG_SLOT(frame, at) (*(const vu32 *)((frame) + (at)))
// (through the kit's stack, from where the running function's own frame starts, so the stack knows how far down it went)
#define BG_FRAME(frame, at, value) gba_stack_store((s32)((frame) + (at) - gba_stack_sp()), (u32)(value), 4)
#endif
#define L(at) BG_SLOT(frame, at)
#define S(at, value) BG_FRAME(frame, at, value)
// (for the console's time: where a field of the background `bg` is, and a division by the BIOS's stub at 0x080C719C,
// its swi and its way back)
#define BG_AT(offset) ((u32)bg + (offset))
#ifdef MATCHING
#define BG_DIV_TIME(num, denom) ((void)0)
#define BG_DIV_PUSHES(back, r2) ((void)0)
#else
// (what the BIOS leaves under the seventeen words as it takes a division, where it goes back to and r2: a level whose
// tiles are read from the stack shows them)
#define BG_DIV_PUSHES(back, r2) do { BG_FRAME(frame, -4, back); BG_FRAME(frame, -8, r2); } while (0)
#define BG_DIV_TIME(num, denom)                                                         \
  do {                                                                                  \
    if (gba_clock_swi(0x080C719C, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080C719E, 0x080C719E, BACK); \
  } while (0)
#endif

// `rows` rows of the map, a tile at a time, each turned by `flip`: across, from `from`, forward or back, as many as the
// background is wide, read again after each tile, or, `wrapped`, `w` and then the count kept at 48, none when `w` is 0
// or below, as a wrap past the map's edge by a negative count has; down, `from` moves `step` bytes a row and `to` a
// row of video memory, read from the stack each row. When `keeps`, the place each tile goes is kept at 60 before the
// tile is read, and read back for the store.
static void bg_rows_by_tile(const struct Background *bg, u32 to, u32 from, u16 rows, u32 step, u32 flip, int back, u32 frame, int keeps, int wrapped, s32 w) {
  while (rows-- != 0) {
    u32 next = to + L(12);
    u16 k = 0;
    if (wrapped ? 0 < w : k < bg->targetTilesX) {
      s32 until = wrapped ? (s32)L(48) >> 16 : 0;
      do {
        u32 tile;
        if (keeps) S(60, to + k * 2u);
        tile = BG_MAP_LDRH(back ? from - k * 2u : from + k * 2u) ^ flip;
        BG_SPRITE_STORE16(keeps ? L(60) : to + k * 2u, (u16)tile);
        k++;
      } while (wrapped ? (s32)k < until : k < bg->targetTilesX);
    }
    to = next;
    from += step;
  }
}

// A level's map, built of blocks of tiles that the block map names a byte each, from the column and row kept at 16
// and 20: as much of each block's rows at a time as the background shows, each row by DMA. One that scrolls keeps its
// block column, the column in it, a run's bytes and the next column in other places than one that doesn't.
static void bg_copy_level(struct Background *bg, u32 frame, int scrolled) {
  s32 i = 0;
  if (!(i < (s32)bg->targetTilesX)) return;
  // (timed when it scrolls: each column's and row's division by the BIOS, as its stub's swi, and each row's DMA)
  do {
    s32 at = (s32)L(16) + i;
    s32 blockX;
    s32 xt, inX, rowsLeft, across, cols, j = 0;
    bool32 first = TRUE, copied = FALSE;
    if (scrolled) {
      TIME(0x080BDB20, 0x080BDB2A, 0x080C719D, BG_AT(20));
      BG_DIV_TIME(at, bg->xTiles);
    }
    blockX = Div(at, bg->xTiles);
    S(scrolled ? 36 : 24, blockX);
    xt = bg->xTiles;
    inX = at - blockX * xt;
    S(scrolled ? 40 : 28, inX);
    rowsLeft = bg->targetTilesY;
    across = (s32)bg->targetTilesX - i;
    cols = xt - (scrolled ? (s32)L(40) : inX);
    if (scrolled) {
      TIME(0x080BDB2C, 0x080BDB48, cols > across ? 0x080BDB4B : 0x080BDB4D, BG_AT(20), blockX, BG_AT(40), BG_AT(38));
      if (cols > across) TIME(0x080BDB4A, 0x080BDB4A, 0x080BDB4D);
    }
    if (cols > across) cols = across;
    S(scrolled ? 44 : 32, cols * (s32)L(8));
    S(scrolled ? 52 : 56, cols + i);
    if (scrolled) TIME(0x080BDB4C, 0x080BDB5E, j < rowsLeft ? 0x080BDB61 : 0x080BDC0D, cols);
    if (j < rowsLeft) {
      do {
        s32 atY = (s32)L(20) + j;
        s32 blockY, yTiles, inY, count;
        u32 block, xt2, from, to, mapAt;
        BG_DIV_PUSHES(scrolled ? 0x080BDB6D : 0x080BD541, first ? (u32)i : copied ? 0x040000D4u : L(scrolled ? 40 : 28));
        first = FALSE;
        if (scrolled) {
          TIME(0x080BDB60, 0x080BDB6A, 0x080C719D, BG_AT(22));
          BG_DIV_TIME(atY, bg->yTiles);
        }
        blockY = Div(atY, bg->yTiles);
        yTiles = bg->yTiles;
        inY = atY - blockY * yTiles;
        count = yTiles - inY;
        mapAt = (u32)bg->metatileMap + (u32)bg->mapWidth * (u32)blockY * 2 + L(scrolled ? 36 : 24) * 2;
        block = BG_MAP_LDRH(mapAt);
        xt2 = bg->xTiles;
        from = block * xt2 * (u32)yTiles;
        from += (u32)inY * xt2 + L(scrolled ? 40 : 28);
        if (scrolled)
          TIME(0x080BDB6C, 0x080BDBC0, count > rowsLeft ? 0x080BDBC3 : 0x080BDBC5, BG_AT(22), blockY, BG_AT(60), blockY,
               BG_AT(56), mapAt, BG_AT(20), block, block * xt2, inY, from, BG_AT(16), BG_AT(36), BG_AT(12), j, BG_AT(34), i);
        from *= L(8);
        S(64, from + (u32)bg->layout);
        to = (u32)bg->layoutVram + bg->unk24;
        to += (u32)j * L(12);
        to += bg->unk22;
        to += (u32)i * L(8);
        j += count;
        if (scrolled && count > rowsLeft) TIME(0x080BDBC2, 0x080BDBC2, 0x080BDBC5);
        if (count > rowsLeft) count = rowsLeft;
        rowsLeft -= count;
        if (scrolled) TIME(0x080BDBC4, 0x080BDBD0, count != 0 ? 0x080BDBD3 : 0x080BDC07);
        copied = count != 0;
        if (count != 0) {
          s32 bytes = (s32)L(scrolled ? 44 : 32);
          u32 control = (u32)((bytes + (s32)((u32)bytes >> 31)) >> 1) | 0x80000000u;
          u32 step;
          if (scrolled) TIME(0x080BDBD2, 0x080BDBEA, 0x080BDBED, L(0));
          step = L(0) * L(8);
          do {
            from = L(64);
            BG_COPY(from, to, control);
            if (scrolled) TIME(0x080BDBEC, 0x080BDC04, count != 1 ? 0x080BDBED : 0x080BDC07, 0x040000D4, 0x040000D8, 0x040000DC, 0x040000DC);
            to += L(12);
            S(64, from + step);
          } while (--count != 0);
        }
        if (scrolled) TIME(0x080BDC06, 0x080BDC0A, j < (s32)bg->targetTilesY ? 0x080BDB61 : 0x080BDC0D, BG_AT(40));
      } while (j < (s32)bg->targetTilesY);
    }
    i = (s32)L(scrolled ? 52 : 56);
    if (scrolled) TIME(0x080BDC0C, 0x080BDC14, i < (s32)bg->targetTilesX ? 0x080BDB21 : 0x080BDC17, BG_AT(38));
  } while (i < (s32)bg->targetTilesX);
}

// A background that doesn't scroll, copied whole: by DMA a row at a time, or, turned, a tile at a time. A 512-wide
// tiled background whose rows run past its first 256 pixels has each row in two, the second half as many bytes on as
// 4 keeps. `xt` is the map's width as the step first read it back.
static void bg_copy_whole(struct Background *bg, u32 flags, u32 affine, u32 xt, u32 frame) {
  u32 to = (u32)bg->layoutVram + bg->unk24 * L(12);
  u32 left = bg->unk22, from, size, step;
  u16 rows;
  to += left * L(8);
  rows = bg->targetTilesY;
  // (timed but where it turns the tiles: the flags, then which way it copies)
  TIME(0x080BD21A, (flags & BACKGROUND_FLIP_X) ? 0x080BD23C : 0x080BD23E, (flags & BACKGROUND_FLIP_X) ? 0x080BD241 : 0x080BD34D,
       BG_AT(36), bg->unk24, BG_AT(12), BG_AT(34), left, BG_AT(40));
  if (!(flags & BACKGROUND_FLIP_X)) TIME(0x080BD34C, 0x080BD352, (flags & BACKGROUND_FLIP_Y) ? 0x080BD355 : 0x080BD3D1);
#ifndef MATCHING
  if (!(flags & (BACKGROUND_FLIP_X | BACKGROUND_FLIP_Y))) {
    if (!(affine & 1)) TIME(0x080BD3D0, 0x080BD3D6, 0x080BD47D);
    else if (L(8) != 2) TIME(0x080BD3D0, 0x080BD3DC, 0x080BD47D);
    else if ((s32)(32 - left) <= 0) TIME(0x080BD3D0, 0x080BD3E8, 0x080BD47D);
    else TIME(0x080BD3D0, 0x080BD3F4, (s32)(bg->targetTilesX + left - 32) > 0 ? 0x080BD3F7 : 0x080BD47D, BG_AT(38));
  }
#endif
  if (flags & BACKGROUND_FLIP_X) {
    if (flags & BACKGROUND_FLIP_Y) {
      from = (u32)bg->layout + (u32)(bg->unk20 + rows - 1) * xt * L(8);
      size = L(8);
      from += (u32)(bg->unk1E + bg->targetTilesX - 1) * size;
      if (rows == 0) return;
      step = L(0) * size;
      bg_rows_by_tile(bg, to, from, rows, 0u - step, TILE_FLIP_X | TILE_FLIP_Y, 1, frame, 0, 0, 0);
    } else {
      from = (u32)bg->layout + (u32)bg->unk20 * xt * L(8);
      size = L(8);
      from += (u32)(bg->unk1E + bg->targetTilesX - 1) * size;
      if (rows == 0) return;
      step = L(0) * size;
      bg_rows_by_tile(bg, to, from, rows, step, TILE_FLIP_X, 1, frame, 0, 0, 0);
    }
  } else if (flags & BACKGROUND_FLIP_Y) {
    from = (u32)bg->layout + (u32)(bg->unk20 + rows - 1) * xt * L(8);
    size = L(8);
    from += (u32)bg->unk1E * size;
    if (rows == 0) return;
    step = L(0) * size;
    bg_rows_by_tile(bg, to, from, rows, 0u - step, TILE_FLIP_Y, 0, frame, 0, 0, 0);
  } else if ((affine & 1) && L(8) == 2 && (s32)(32 - left) > 0 && (s32)(bg->targetTilesX + left - 32) > 0) {
    u32 first = (32 - left) * 2, second = (bg->targetTilesX + left - 32) * 2;
    u32 control1 = 0x80000000u | (u32)((s32)first >> 1), control2 = 0x80000000u | (u32)((s32)second >> 1);
    from = (u32)bg->layout + (u32)bg->unk20 * xt * 2 + (u32)bg->unk1E * 2;
    TIME(0x080BD3F6, rows != 0 ? 0x080BD418 : 0x080BD41C, rows != 0 ? 0x080BD41F : 0x080BDC17, BG_AT(32), bg->unk20, BG_AT(16), BG_AT(30));
#ifndef MATCHING
    int once = 1;
#endif
    while (rows-- != 0) {
      BG_COPY(from, to, control1);
      BG_COPY(from + first, to + L(4), control2);
#ifndef MATCHING
      TIME(once ? 0x080BD41E : 0x080BD438, 0x080BD46E, rows != 0 ? 0x080BD439 : 0x080BD471, DMA3, 0x040000D4u, 0x040000D8u,
           0x040000DCu, 0x040000DCu, L(0));
      once = 0;
#endif
      to += L(12);
      step = L(0);
      from += step * L(8);
    }
    TIME(0x080BD470, 0x080BD470, 0x080BDC17);
  } else {
    size = L(8);
    from = (u32)bg->layout + (u32)bg->unk20 * xt * size + (u32)bg->unk1E * size;
    TIME(0x080BD47C, rows != 0 ? 0x080BD49A : 0x080BD49C, rows != 0 ? 0x080BD49F : 0x080BDC17, BG_AT(32), bg->unk20,
         bg->unk20 * xt, BG_AT(16), BG_AT(30), bg->unk1E);
    if (rows == 0) return;
    step = L(0) * size;
#ifndef MATCHING
    int first = 1;
#endif
    while (rows-- != 0) {
      BG_COPY(from, to, 0x80000000u | (u32)((s32)(bg->targetTilesX * L(8)) >> 1));
#ifndef MATCHING
      if (first) TIME(0x080BD49E, 0x080BD4D2, rows != 0 ? 0x080BD4B1 : 0x080BD4D5, L(0), 0x040000D4u, 0x040000D8u, BG_AT(38),
                      bg->targetTilesX, 0x040000DCu, 0x040000DCu);
      else TIME(0x080BD4B0, 0x080BD4D2, rows != 0 ? 0x080BD4B1 : 0x080BD4D5, 0x040000D4u, 0x040000D8u, BG_AT(38),
                bg->targetTilesX, 0x040000DCu, 0x040000DCu);
      first = 0;
#endif
      to += L(12);
      from += step;
    }
    TIME(0x080BD4D4, 0x080BD4D4, 0x080BDC17);
  }
}

// A background that scrolls: kept within its map, unless it's a level's, its scroll's last 3 bits to the scroll
// registers, and copied when it has moved onto another tile, from the tile it's on. Past the map's right edge, the
// columns left over come from the map's left edge, after the rest. `xTiles` is the map's width as the step first read
// it back.
static void bg_copy_scrolled(struct Background *bg, u32 flags, u32 bgId, u32 xTiles, u32 frame) {
  u32 x = bg->scrollX, tileX, xt, tX, from, to, size, step, end;
  u16 wrap, rows;
  s32 w;
  // (timed for a level's map, from the branch to it on)
  if (flags & BACKGROUND_FLAG_IS_LEVEL_MAP) TIME(0x080BD5F0, 0x080BD600, 0x080BD63D, BG_AT(48));
  if (!(flags & BACKGROUND_FLAG_IS_LEVEL_MAP)) {
    u32 yTiles = bg->yTiles, y = bg->scrollY;
    while ((s32)x >= (s32)(xTiles << 3)) {
      bg->scrollX = (u16)(bg->scrollX - (xTiles << 3));
      x = bg->scrollX;
    }
    x = bg->scrollX;
    while ((s32)y >= (s32)(yTiles << 3)) {
      bg->scrollY = (u16)(bg->scrollY - (yTiles << 3));
      y = bg->scrollY;
    }
  }
  gBgScrollRegs[bgId][0] = (s16)(x & 7);
  gBgScrollRegs[bgId][1] = (s16)(bg->scrollY & 7);

  tileX = bg->prevScrollX >> 3;
  x = bg->scrollX;
  if (flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
    int sameX = tileX == x >> 3, sameY = bg->prevScrollY >> 3 == bg->scrollY >> 3;
    TIME(0x080BD63C, 0x080BD65C, sameX ? 0x080BD65F : 0x080BD66D, (u32)&gBgScrollRegs[bgId][0], BG_AT(50),
         (u32)&gBgScrollRegs[bgId][1], BG_AT(52), BG_AT(48));
    if (sameX) TIME(0x080BD65E, 0x080BD668, sameY ? 0x080BD66B : 0x080BD66D, BG_AT(54), BG_AT(50));
    if (sameX && sameY) TIME(0x080BD66A, 0x080BD66A, 0x080BDC17);
  }
  if (tileX == x >> 3 && bg->prevScrollY >> 3 == bg->scrollY >> 3) return;
  tileX = x >> 3;
  flags = bg->flags;
  if (flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
    TIME(0x080BD66C, 0x080BD676, 0x080BD679, BG_AT(46));
    TIME(0x080BD678, 0x080BD678, 0x080BDAFD);
    S(16, (u16)(tileX + bg->unk1E));
    S(20, (u16)((bg->scrollY >> 3) + bg->unk20));
    TIME(0x080BDAFC, 0x080BDB1E, 0 < (s32)bg->targetTilesX ? 0x080BDB21 : 0x080BDC17, BG_AT(30), BG_AT(50), BG_AT(32),
         BG_AT(38));
    bg_copy_level(bg, frame, 1);
    return;
  }

  S(16, (u16)(bg->unk1E + tileX));
  S(20, (u16)((bg->scrollY >> 3) + bg->unk20));
  to = (u32)bg->layoutVram + bg->unk24 * L(12);
  to += bg->unk22 * L(8);
  tX = bg->targetTilesX;
  end = L(16) + tX;
  xt = bg->xTiles;
  wrap = (s32)(end + 1) > (s32)xt ? (u16)(end - (xt - 1)) : 0;
  rows = (u16)(bg->targetTilesY + 1);
  if (flags & BACKGROUND_FLIP_X) {
    size = L(8);
    if (flags & BACKGROUND_FLIP_Y) from = (u32)bg->layout + (u32)(bg->unk20 + rows - 1) * xt * size + (u32)(bg->unk1E + tX - 1) * size;
    else from = (u32)bg->layout + (u32)bg->unk20 * xt * size + (u32)(bg->unk1E + tX - 1) * size;
    if (rows != 0) {
      step = L(0) * size;
      if (flags & BACKGROUND_FLIP_Y) bg_rows_by_tile(bg, to, from, rows, 0u - step, TILE_FLIP_X | TILE_FLIP_Y, 1, frame, 1, 0, 0);
      else bg_rows_by_tile(bg, to, from, rows, step, TILE_FLIP_X, 1, frame, 1, 0, 0);
    }
  } else if (flags & BACKGROUND_FLIP_Y) {
    from = (u32)(L(20) + rows - 1) * xt;
    size = L(8);
    from = (u32)bg->layout + from * size;
    from += L(16) * size;
    if (rows != 0) {
      step = L(0) * size;
      bg_rows_by_tile(bg, to, from, rows, 0u - step, TILE_FLIP_Y, 0, frame, 1, 0, 0);
    }
  } else {
    from = L(20) * xt;
    size = L(8);
    from = (u32)bg->layout + from * size;
    from += L(16) * size;
    if (rows != 0) {
      s32 before = (s16)wrap - 1, units;
      step = L(0);
      S(64, step * L(8));
      while (rows-- != 0) {
        units = (s32)((u32)(bg->targetTilesX - before) * L(8));
        BG_COPY(from, to, 0x80000000u | (u32)((units + (s32)((u32)units >> 31)) >> 1));
        to += L(12);
        from += L(64);
      }
    }
  }

  w = (s16)wrap;
  if (w == 0) return;
  to = (u32)bg->layoutVram + bg->unk24 * L(12);
  xt = bg->xTiles;
  to += (u32)(bg->unk22 + xt - L(16)) * L(8);
  rows = (u16)(bg->targetTilesY + 1);
  flags = bg->flags;
  if (flags & BACKGROUND_FLIP_X) {
    if (flags & BACKGROUND_FLIP_Y) {
      from = (u32)(L(20) + rows - 1) * xt;
      size = L(8);
      from = (u32)bg->layout + from * size + (u32)(w - 1) * size;
      if (rows == 0) return;
      step = L(0) * size;
      bg_rows_by_tile(bg, to, from, rows, 0u - step, TILE_FLIP_X | TILE_FLIP_Y, 1, frame, 0, 0, 0);
    } else {
      from = L(20) * xt;
      size = L(8);
      from = (u32)bg->layout + from * size + (u32)(w - 1) * size;
      if (rows == 0) return;
      step = L(0);
      step *= L(8);
      bg_rows_by_tile(bg, to, from, rows, step, TILE_FLIP_X, 1, frame, 0, 0, 0);
    }
  } else if (flags & BACKGROUND_FLIP_Y) {
    from = (u32)(L(20) + rows - 1) * xt;
    size = L(8);
    from = (u32)bg->layout + from * size;
    if (rows == 0) return;
    S(48, (u32)wrap << 16);
    step = L(0) * size;
    bg_rows_by_tile(bg, to, from, rows, 0u - step, TILE_FLIP_Y, 0, frame, 1, 1, w);
  } else {
    s32 units;
    u32 control;
    from = L(20) * xt;
    size = L(8);
    from = (u32)bg->layout + from * size;
    if (rows == 0) return;
    units = w * (s32)L(8);
    control = 0x80000000u | (u32)((units + (s32)((u32)units >> 31)) >> 1);
    step = L(0);
    step *= L(8);
    while (rows-- != 0) {
      BG_COPY(from, to, control);
      to += L(12);
      from += step;
    }
  }
}

// (for the console's time: the step on from a background on the list, at 0x080BDC26, to the next by a long jump back
// to the loop's start, or to the end, which gives back TRUE)
#define BG_QUEUE_NEXT()                                                                                          \
  do {                                                                                                           \
    TIME(0x080BDC26, 0x080BDC2C, gBackgroundsCopyQueueCursor == gBackgroundsCopyQueueIndex ? 0x080BDC33 : 0x080BDC2F, \
         IW, IW);                                                                                                \
    if (gBackgroundsCopyQueueCursor == gBackgroundsCopyQueueIndex) TIME(0x080BDC32, 0x080BDC42, BACK);           \
    else TIME(0x080BDC2E, 0x080BDC30, 0x080BD145);                                                               \
  } while (0)

/** 0x080BD120 to 0x080BDC34, CopyBackgrounds: in the V-blank, each background on the list to draw has its map
 *  copied to video memory, from the tile its view starts at: a scrolling one only when it has moved onto another tile.
 *  Gives back FALSE outside the V-blank, the rest left for the next, and TRUE once the list is empty. The code map
 *  keeps the code its long jumps go on into as five functions of their own, of which this is the twin too. */
bool32 CopyBackgrounds(void) {
  BG_FRAME_ROOM
  u32 frame = BG_FRAME_AT();
  BG_FRAME_PUSHES(frame);
  // where a wide background's row goes on, kept from one background to the next as the original keeps it
  S(4, 0);
  // (timed with nothing waiting: the way out is the function's end, reached by a `bl` the compiler wrote as a long jump)
  if (gBackgroundsCopyQueueCursor == gBackgroundsCopyQueueIndex) {
    TIME(0x080BD120, 0x080BD142, 0x080BDC33, IW, IW);
    TIME(0x080BDC32, 0x080BDC42, BACK);
  } else {
    TIME(0x080BD120, 0x080BD13E, 0x080BD145, IW, IW);
  }
  // (timed: each look at the display's status at its load's time, the way out when the blank lines are over, a
  // background taken off the list, one that scrolls and hasn't moved, the tile sizes, a level's map that scrolls, and
  // the step on to the next or the end, which the original reaches by long jumps)
  while (gBackgroundsCopyQueueCursor != gBackgroundsCopyQueueIndex) {
    struct Background *bg;
    u32 flags, bgId, affine, xTiles;
    u8 at;
    TIME(0x080BD144, 0x080BD144, 0x080BD147);
    if (!(REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK)) {
      TIME(0x080BD146, 0x080BD14E, 0x080BD151, 0x04000004);
      TIME(0x080BD150, 0x080BD154, 0x080BDC35);
      TIME(0x080BDC34, 0x080BDC42, BACK);
      return FALSE;
    }
    TIME(0x080BD146, 0x080BD14E, 0x080BD165, 0x04000004);
    REG_READ16(REG_VCOUNT);
    at = gBackgroundsCopyQueueCursor;
    bg = gBackgroundsCopyQueue[at];
    gBackgroundsCopyQueueCursor = (u8)((at + 1) & 15);
    flags = bg->flags;
    TIME(0x080BD164, 0x080BD182, (flags & BACKGROUND_SCROLLS) ? 0x080BD185 : 0x080BD191, 0x04000006, IW, IW, IW, BG_AT(46));
    if (flags & BACKGROUND_SCROLLS) {
      int moved = !(bg->scrollX == bg->prevScrollX && bg->scrollY == bg->prevScrollY);
      TIME(0x080BD184, 0x080BD18A, moved ? 0x080BD191 : 0x080BD18D, BG_AT(48), BG_AT(52));
      if (!moved) {
        TIME(0x080BD18C, 0x080BD18E, 0x080BDC27);
        BG_QUEUE_NEXT();
        continue;
      }
    }

    S(0, bg->xTiles);
    bgId = flags & 3;
    xTiles = L(0);
    TIME(0x080BD190, 0x080BD19E, bgId > 1 ? 0x080BD1A1 : 0x080BD1D5, BG_AT(20));
    if (bgId > 1) TIME(0x080BD1A0, 0x080BD1AA, (gDispCnt & 3) ? 0x080BD1AD : 0x080BD1D5, IW);
    if (bgId > 1 && (gDispCnt & 3)) {
      // a rotating background: a byte a tile, its rows 16 tiles wide or more as its size says
      affine = gBgCntRegs[bgId] >> 14;
      S(12, (0x100000u << affine) >> 16);
      S(8, 1);
      TIME(0x080BD1AC, 0x080BD1C2, 0x080BD1F3, IW);
    } else {
      // a tiled one: a halfword a tile, 32 to a row
      S(12, 32);
      affine = gBgCntRegs[bgId] >> 14;
      TIME(0x080BD1D4, 0x080BD1E4, affine == 1 ? 0x080BD1EB : 0x080BD1E7, IW);
      if (affine != 1) TIME(0x080BD1E6, 0x080BD1E8, affine == 3 ? 0x080BD1EB : 0x080BD1F1);
      if (affine == 1 || affine == 3) {
        S(4, 0x800);
        TIME(0x080BD1EA, 0x080BD1EE, 0x080BD1F1);
      }
      S(8, 2);
      TIME(0x080BD1F0, 0x080BD1F0, 0x080BD1F3);
    }
    TIME(0x080BD1F2, 0x080BD20C, (bg->flags & BACKGROUND_SCROLLS) ? 0x080BD20F : 0x080BD211, L(12), BG_AT(46));
    S(12, (u16)(L(12) * L(8)));
    flags = bg->flags;
    if (flags & BACKGROUND_SCROLLS) {
      TIME(0x080BD20E, 0x080BD20E, 0x080BD5F1);
      bg_copy_scrolled(bg, flags, bgId, xTiles, frame);
    } else if (flags & BACKGROUND_FLAG_IS_LEVEL_MAP) {
      TIME(0x080BD210, 0x080BD218, 0x080BD4E1);
      S(16, bg->unk1E);
      S(20, bg->unk20);
      bg_copy_level(bg, frame, 0);
    } else {
      TIME(0x080BD210, 0x080BD216, 0x080BD21B);
      bg_copy_whole(bg, flags, affine, xTiles, frame);
    }

    REG_READ16(REG_VCOUNT);
    bg->prevScrollX = bg->scrollX;
    bg->prevScrollY = bg->scrollY;
    TIME(0x080BDC16, 0x080BDC24, 0x080BDC27, 0x04000006, BG_AT(48), BG_AT(52), BG_AT(50), BG_AT(54));
    BG_QUEUE_NEXT();
  }
  return TRUE;
}
#undef L
#undef S
