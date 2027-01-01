// The sprites' list: each sprite drawn takes entries of the console's list, in the order its oamFlags asks, and the
// list goes to the console in the V-blank.
#include "animation.h"
#include "core.h"
#ifndef MATCHING
#include "stack.h"
#endif
#include "time.h"

#define SPRITE_FLAG_MASK_ROT_SCALE 0x1F
#define SPRITE_FLAG_MASK_ROT_SCALE_ENABLE 0x20
#define SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE 0x40
#define SPRITE_FLAG_MASK_OBJ_MODE 0x180
#define SPRITE_FLAG_MASK_MOSAIC 0x200
#define SPRITE_FLAG_MASK_X_FLIP 0x400
#define SPRITE_FLAG_MASK_Y_FLIP 0x800
#define SPRITE_FLAG_MASK_PRIORITY 0x3000
#define SPRITE_FLAG_MASK_17 0x20000
#define GET_SPRITE_OAM_ORDER(s) (((s)->oamFlags & 0x7C0) >> 6)
/** The number of a tile of the sprites' video memory. */
#define GET_TILE_NUM(at) (((u32)(at) - 0x06010000) / 32)

/** What OamMalloc gives when the list is full. */
extern void *iwram_end;
/** Each list entry's place in the list that goes to the console. */
extern u8 gOamMallocCopiedOrder[128];
/** Each shape and size of sprite's width and height. */
extern const u8 gOamShapesSizes[12][2];

struct OamData *OamMalloc(u8 order);

/** DisplaySprite, 0x080BFFB4: a sprite's frame on the screen, an entry of the list for each of its parts, flipped,
 *  turned or stretched as its flags say, when any of it shows. A frame that says which tiles it's made of has them put
 *  on the list that goes to video memory, those beside each other at once. */
void DisplaySprite(struct Sprite *s) {
  struct OamData *oam;
  s32 x, y;
  s32 width, height;
  char shape;
  u8 i;
  u32 partX, partY;
  u16 *oamData;
  u16 attr0;
  s32 attr1;
  u32 attr2;
  s32 yFlip, xFlip;
  u32 stretches;
  const struct SpriteDimensionsTiles *dimensions;
  u8 shapeAndSize;
  const s32 *stretch;
  u16 tileSize;
#ifdef MATCHING
  int atOnce;
#endif
  u16 size;
  u8 j;
  void *next;
  u8 *tiles;
  u8 *src;
  u8 *dest;

  attr0 = 0;
  attr1 = 0;
  attr2 = 0;
  yFlip = 0;
  xFlip = 0;
  TIME(0x080BFFB4, 0x080BFFE0, s->frameNum == (u32)-1 ? 0x080BFFE3 : 0x080BFFE5, IW);
  if (s->frameNum == (u32)-1) {
    TIME(0x080BFFE2, 0x080BFFE2, 0x080C0441);
    TIME(0x080C0440, 0x080C044E, BACK);
    return;
  }

  TIME(0x080BFFE4, 0x080BFFE8, (s->frameNum >> 28) == 0 ? 0x080BFFEB : 0x080C000D);
  if ((s->frameNum >> 28) == 0) {
    dimensions = (const struct SpriteDimensionsTiles *)&gRefSpriteTables->dimensions[s->anim][s->frameNum];
    TIME(0x080BFFEA, 0x080C0004, 0x080C0023, IW, IW, ROM, ROM);
  } else {
    dimensions = &((const struct SpriteDimensionsTiles *)gRefSpriteTables->dimensions[s->anim])[s->frameNum];
    TIME(0x080C000C, 0x080C0020, 0x080C0023, IW, IW, ROM, ROM);
  }

  s->numSubFrames = (u8)dimensions->base.numSubframes;
  x = s->x;
  y = s->y;
  TIME(0x080C0022, 0x080C0044, (s->frameFlags & SPRITE_FLAG_MASK_17) ? 0x080C0047 : 0x080C005D, ROM, IW, IW, IW, IW);
  if (s->frameFlags & SPRITE_FLAG_MASK_17) {
    x -= gSpriteOffset.x;
    y -= gSpriteOffset.y;
    TIME(0x080C0046, 0x080C005A, 0x080C005D, IW, IW);
  }
  width = dimensions->base.width;
  height = dimensions->base.height;
  TIME(0x080C005C, 0x080C0072, (s->frameFlags & SPRITE_FLAG_MASK_MOSAIC) ? 0x080C0075 : 0x080C0081, ROM, ROM);
  if (s->frameFlags & SPRITE_FLAG_MASK_MOSAIC) {
    attr0 |= 0x1000;
    TIME(0x080C0074, 0x080C007E, 0x080C0081);
  }
  TIME(0x080C0080, 0x080C0086, (s->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) ? 0x080C0089 : 0x080C00E1);
  if (s->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) {
    TIME(0x080C0088, 0x080C00AA, (s->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) ? 0x080C00AD : 0x080C0157);
    attr0 |= 0x100;
    attr1 |= (s->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE) << 9;
    if (s->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) {
      u16 w = width;
      u16 h;
      x -= w / 2;
      h = height;
      y -= h / 2;
      width *= 2;
      height *= 2;
      attr0 |= 0x200;
      TIME(0x080C00AC, 0x080C00D6, 0x080C0157);
    }
  } else {
    TIME(0x080C00E0, 0x080C00E8, (s->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) ? 0x080C00EB : 0x080C00FD);
    if (s->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) {
      s32 offsetY = dimensions->base.offsetY;
      y -= height - offsetY;
      TIME(0x080C00EA, 0x080C00FA, 0x080C0109, ROM);
    } else {
      s32 offsetY = dimensions->base.offsetY;
      y -= offsetY;
      TIME(0x080C00FC, 0x080C0106, 0x080C0109, ROM);
    }
    TIME(0x080C0108, 0x080C0110, (s->frameFlags & SPRITE_FLAG_MASK_X_FLIP) ? 0x080C0113 : 0x080C0125);
    if (s->frameFlags & SPRITE_FLAG_MASK_X_FLIP) {
      s32 offsetX = dimensions->base.offsetX;
      x -= width - offsetX;
      TIME(0x080C0112, 0x080C0122, 0x080C0131, ROM);
    } else {
      s32 offsetX = dimensions->base.offsetX;
      x -= offsetX;
      TIME(0x080C0124, 0x080C012E, 0x080C0131, ROM);
    }

    if (((s->frameFlags >> 11) & 1) != (dimensions->base.oamIndex >> 15)) yFlip = 1;
    TIME(0x080C0130, 0x080C0140, yFlip ? 0x080C0143 : 0x080C0147, ROM);
#ifndef MATCHING
    if (yFlip) TIME(0x080C0142, 0x080C0144, 0x080C0147);
#endif
    {
      u32 sprite = (s->frameFlags >> 10);
      u32 frame = (dimensions->base.oamIndex >> 14);
      frame = sprite ^ frame;
      if (frame & 1) xFlip = 1;
      TIME(0x080C0146, 0x080C0150, xFlip ? 0x080C0153 : 0x080C0157);
#ifndef MATCHING
      if (xFlip) TIME(0x080C0152, 0x080C0154, 0x080C0157);
#endif
    }
  }

#ifndef MATCHING
  TIME(0x080C0156, 0x080C015A, width == 0 ? 0x080C017F : 0x080C015D);
  if (width != 0) {
    TIME(0x080C015C, 0x080C0162, x + width >= 0 ? 0x080C0167 : 0x080C0165);
    if (x + width < 0) TIME(0x080C0164, 0x080C0164, 0x080C0441);
    else {
      TIME(0x080C0166, 0x080C0168, x <= DISPLAY_WIDTH ? 0x080C016D : 0x080C016B);
      if (x > DISPLAY_WIDTH) TIME(0x080C016A, 0x080C016A, 0x080C0441);
      else {
        TIME(0x080C016C, 0x080C0172, height + y >= 0 ? 0x080C0177 : 0x080C0175);
        if (height + y < 0) TIME(0x080C0174, 0x080C0174, 0x080C0441);
        else {
          TIME(0x080C0176, 0x080C017A, y <= DISPLAY_HEIGHT ? 0x080C017F : 0x080C017D);
          if (y > DISPLAY_HEIGHT) TIME(0x080C017C, 0x080C017C, 0x080C0441);
        }
      }
    }
  }
#endif
  if (width == 0 || (x + width >= 0 && x <= DISPLAY_WIDTH && height + y >= 0 && y <= DISPLAY_HEIGHT)) {
    u32 palette = (attr2 + (s->palId << 12)) << 0x10;
    attr0 |= (SPRITE_FLAG_MASK_OBJ_MODE & s->frameFlags) << 3;
    attr2 = (((SPRITE_FLAG_MASK_PRIORITY & s->frameFlags) << 0xE) | palette) >> 0x10;
    oamData = (u16 *)gRefSpriteTables->oamData[s->anim];
    s->oamBaseIndex = gOamFreeIndex;
    TIME(0x080C017E, 0x080C01C4, dimensions->base.numSubframes ? 0x080C01C9 : 0x080C01C7, IW, IW, ROM, ROM, IW, IW, ROM);
#ifndef MATCHING
    if (dimensions->base.numSubframes == 0) TIME(0x080C01C6, 0x080C01C6, 0x080C02F1);
#endif
    for (i = 0; i < dimensions->base.numSubframes; i++) {
      TIME(0x080C01C8, 0x080C01D8, 0x080C0D05, IW);
      oam = OamMalloc(GET_SPRITE_OAM_ORDER(s));
      TIME(0x080C01DA, 0x080C01E2, iwram_end == oam ? 0x080C01E5 : 0x080C01E7, IW);
      if (iwram_end == oam) {
        TIME(0x080C01E4, 0x080C01E4, 0x080C0441);
        TIME(0x080C0440, 0x080C044E, BACK);
        return;
      }

#ifdef MATCHING
      {
        vu32 *dma = (vu32 *)0x040000D4;
        dma[0] = (vu32)(oamData + (((dimensions->base.oamIndex & 0x3FFF) + i) * 3));
        dma[1] = (vu32)oam;
        atOnce = 0x0000;
        dma[2] = (vu32)((u32)((((((0x8000 | atOnce)))) << 16) | 3));
        dma[2];
      }
#else
      // (the frame can end just before the copy, as it does in the first one drawn)
      TIME(0x080C01E6, 0x080C01FE, 0x080C0201, ROM);
      DMA3_COPY16(oamData + ((dimensions->base.oamIndex & 0x3FFF) + i) * 3, oam, 6);
#endif

      partX = oam->attr1 & 0x1FF;
      partY = oam->attr0 & 0xFF;
      oam->attr1 &= 0xFE00;
      oam->attr0 &= 0xFE00;
      TIME(0x080C0200, 0x080C0230, (yFlip | xFlip) ? 0x080C0233 : 0x080C0287, DMA3, IW, IW, IW, IW, IW);
      if ((yFlip | xFlip) != 0) {
        shape = (oam->attr0 & 0xC000) >> 12;
        shapeAndSize = shape;
        shapeAndSize |= ((oam->attr1 & 0xC000) >> 14);

        TIME(0x080C0232, 0x080C024A, yFlip ? 0x080C024D : 0x080C0267);
        if (yFlip != 0) {
          oam->attr1 = oam->attr1 ^ 0x2000;
          partY = (height - gOamShapesSizes[shapeAndSize][1]) - partY;
          TIME(0x080C024C, 0x080C0264, 0x080C0267, IW, ROM);
        }
        TIME(0x080C0266, 0x080C026A, xFlip ? 0x080C026D : 0x080C0287);
        if (xFlip != 0) {
          oam->attr1 ^= 0x1000;
          partX = (width - gOamShapesSizes[shapeAndSize][0]) - partX;
          TIME(0x080C026C, 0x080C0284, 0x080C0287, IW, IW, ROM);
        }
      }
      TIME(0x080C0286, 0x080C02A2, 0x080C02A5, IW, IW);
      oam->attr0 += ((y + partY) & 0xFF);
      oam->attr1 += ((x + partX) & 0x1FF);
      oam->attr0 |= attr0;
      oam->attr1 |= attr1;
      oam->attr2 |= attr2;
      TIME(0x080C02A4, 0x080C02BE, (oam->attr0 & 0x2000) ? 0x080C02C1 : 0x080C02CD, IW, IW, IW, IW);
      if (oam->attr0 & 0x2000) {
        oam->attr2 += (oam->attr2 & 0x3FF);
        TIME(0x080C02C0, 0x080C02CA, 0x080C02CD, IW);
      }

      oam->attr2 += GET_TILE_NUM(s->tiles);
      TIME(0x080C02CC, 0x080C02EC, i + 1 < dimensions->base.numSubframes ? 0x080C02EF : 0x080C02F1, IW, IW, IW, ROM);
#ifndef MATCHING
      if (i + 1 < dimensions->base.numSubframes) TIME(0x080C02EE, 0x080C02EE, 0x080C01C9);
#endif
    }
    TIME(0x080C02F0, 0x080C02F8, (s->frameNum >> 28) == 1 ? 0x080C02FD : 0x080C02FB, IW);
#ifndef MATCHING
    if ((s->frameNum >> 28) != 1) TIME(0x080C02FA, 0x080C02FA, 0x080C0441);
#endif

    if ((s->frameNum >> 28) == 1) {
      TIME(0x080C02FC, 0x080C0306, (SPRITE_FLAG_MASK_26 & s->frameFlags) ? 0x080C030B : 0x080C0309, IW);
#ifndef MATCHING
      if (!(SPRITE_FLAG_MASK_26 & s->frameFlags)) TIME(0x080C0308, 0x080C0308, 0x080C0441);
#endif
      if (SPRITE_FLAG_MASK_26 & s->frameFlags) {
        u32 first;
        s->frameFlags = s->frameFlags & ~SPRITE_FLAG_MASK_26;
        first = dimensions->tiles & 0xFFFFFF;
        stretches = dimensions->tiles >> 24;
        stretch = &gRefSpriteTables->tileStretches[first];
        TIME(0x080C030A, 0x080C032C, *stretch >= 0 ? 0x080C032F : 0x080C036D, IW, ROM, IW, ROM, ROM);
        if (*stretch >= 0) {
          tileSize = 32;
          tiles = (u8 *)gRefSpriteTables->tiles_4bpp;
          TIME(0x080C032E, 0x080C0334, 0x080C0373, ROM);
        } else {
          tileSize = 64;
          tiles = (u8 *)gRefSpriteTables->tiles_8bpp;
          TIME(0x080C036C, 0x080C0370, 0x080C0373, ROM);
        }
        size = tileSize;
        src = &tiles[*stretch++ * tileSize];
        dest = s->tiles;
        TIME(0x080C0372, 0x080C0390, 1 < stretches ? 0x080C0393 : 0x080C0409, ROM, stretch[-1], IW);
#ifndef MATCHING
        if (1 < stretches) TIME(0x080C0392, 0x080C0396, 0x080C0399);
#endif
        for (j = 1; j < stretches; j++) {
          next = &tiles[*stretch++ * tileSize];
          TIME(0x080C0398, 0x080C03B0, &src[size] == next ? 0x080C03B3 : 0x080C03C5, ROM, tileSize);
          if (&src[size] == next) {
            size += tileSize;
            TIME(0x080C03B2, 0x080C03BA, 0x080C03FD);
          } else {
            ADD_TO_GRAPHICS_QUEUE(src, dest, size);
            dest += size;
            size = tileSize;
            src = next;
            TIME(0x080C03C4, 0x080C03FA, 0x080C03FD, IW, IW, IW, IW, IW, IW, IW, IW);
          }
          TIME(0x080C03FC, 0x080C0406, j + 1u < stretches ? 0x080C0399 : 0x080C0409);
        }
        ADD_TO_GRAPHICS_QUEUE(src, dest, size);
        TIME(0x080C0408, 0x080C043E, 0x080C0441, IW, IW, IW, IW, IW, IW, IW, IW);
      }
    }
  }
  TIME(0x080C0440, 0x080C044E, BACK);
}

/** 0x080C0D04, OamMalloc: the next entry of the list, at the end of the run of its `order`, or iwram_end when all 128
 *  are taken. */
struct OamData *OamMalloc(u8 order) {
  struct OamData *result;

#ifndef MATCHING
  TIME(0x080C0D04, 0x080C0D0C, order > 31 ? 0x080C0D0F : 0x080C0D11);
  if (order > 31) TIME(0x080C0D0E, 0x080C0D0E, 0x080C0D11);
#endif
  if (order > 31) order = 31;
  TIME(0x080C0D10, 0x080C0D1A, gOamFreeIndex > 127 ? 0x080C0D1D : 0x080C0D2D, IW);
  if (gOamFreeIndex > 127) {
    result = iwram_end;
    TIME(0x080C0D1C, 0x080C0D20, 0x080C0D89, IW);
    TIME(0x080C0D88, 0x080C0D8C, BACK);
  } else {
    TIME(0x080C0D2C, 0x080C0D34, (u8)gOamMallocOrders_StartIndex[order] == 0xFF ? 0x080C0D37 : 0x080C0D5D, IW);
    if ((u8)gOamMallocOrders_StartIndex[order] == 0xFF) {
      gOamMallocBuffer[gOamFreeIndex].fractional = 0xFF;
      gOamMallocOrders_StartIndex[order] = gOamFreeIndex;
      gOamMallocOrders_EndIndex[order] = gOamFreeIndex;
      TIME(0x080C0D36, 0x080C0D4E, 0x080C0D7B, IW, IW, IW, IW, IW, IW);
    } else {
      gOamMallocBuffer[gOamFreeIndex].fractional = 0xFF;
      gOamMallocBuffer[(u8)gOamMallocOrders_EndIndex[order]].fractional = gOamFreeIndex;
      gOamMallocOrders_EndIndex[order] = gOamFreeIndex;
      TIME(0x080C0D5C, 0x080C0D78, 0x080C0D7B, IW, IW, IW, IW, IW, IW, IW);
    }
    gOamFreeIndex++;
    result = &gOamMallocBuffer[gOamFreeIndex - 1];
    TIME(0x080C0D7A, 0x080C0D8C, BACK, IW, IW, IW);
  }
  return result;
}

/** 0x080C0D9C, ProcessOamBuffers: the list's entries, run by run in their orders, copied to the list that goes to the
 *  console, the rest hidden. While paused, the sprites drawn before stay, at the list's end. */
void ProcessOamBuffers(void) {
  struct OamData *dstOam = &gOamBuffer[0];
  u8 i = 0;
  s32 r3;
#ifndef MATCHING
  int plain = 0;
#endif

  for (r3 = 0; r3 < 32; r3++) {
    s8 index = gOamMallocOrders_StartIndex[r3];

    TIME(r3 == 0 ? 0x080C0D9C : 0x080C0DBA, 0x080C0DCC, index != -1 ? 0x080C0DCF : 0x080C0E03, IW);
#ifndef MATCHING
    if (index != -1) TIME(0x080C0DCE, 0x080C0DD6, 0x080C0DD9);
#endif
    while (index != -1) {
      u8 newI;
      u8 *byteArray = gOamMallocCopiedOrder;

      DMA3_COPY16(&gOamMallocBuffer[index], dstOam, 6);
      dstOam++;
      byteArray += index;
      newI = i++;
      *byteArray = newI;
      index = gOamMallocBuffer[index].fractional;
      TIME(0x080C0DD8, 0x080C0E00, index != -1 ? 0x080C0DD9 : 0x080C0E03, DMA3, IW, IW);
    }
    TIME(0x080C0E02, 0x080C0E06, r3 + 1 < 32 ? 0x080C0DBB : 0x080C0E09);
  }

  if (gFlags & FLAGS_PAUSED) {
    r3 = gOamFreeIndex;
    dstOam = &gOamBuffer[r3];
    while (r3 < gOamFirstPausedIndex) {
      DMA3_FILL16(0x200, dstOam, 6);
      dstOam++;
      r3++;
    }
  } else if (gFlags & FLAGS_PAUSE_GAME) {
    s32 k, l;

    r3 = gOamFreeIndex - 1;
    dstOam = &gOamBuffer[r3];
    for (k = l = 0; r3 >= 0;) {
      s32 size = 6;
      DMA3_COPY16(dstOam - k, &gOamBuffer[127 - l], size);
      k++, r3--, l++;
    }
    gOamFirstPausedIndex = 128 - gOamFreeIndex;
    for (r3 = 0; r3 < gOamFirstPausedIndex; r3++) {
      DMA3_FILL16(0x200, &gOamBuffer[r3], 6);
#ifdef MATCHING
      asm("" ::"r"(r3));
#endif
    }
  } else {
    // (the game not paused is the path timed)
    TIME(0x080C0E08, 0x080C0E14, 0x080C0E75, IW);
    TIME(0x080C0E74, 0x080C0E7C, 0x080C0EFD);
    gOamFirstPausedIndex = 0;
#ifndef MATCHING
    plain = 1;
#endif
  }

  gOamFreeIndex = 0;
#ifndef MATCHING
  if (plain && !(gFlags & FLAGS_UPDATE_WITH_CPU_SET)) TIME(0x080C0EFC, 0x080C0F12, 0x080C0F49, IW, IW, IW);
#endif
  if (gFlags & FLAGS_UPDATE_WITH_CPU_SET) {
    CpuFill32(-1, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
    CpuFill32(-1, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
  } else {
    DMA3_FILL32(-1, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
    DMA3_FILL32(-1, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
    TIME(0x080C0F48, 0x080C0F7A, BACK, DMA3, DMA3);
  }
}
