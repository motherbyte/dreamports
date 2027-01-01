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
#define DISPLAY_WIDTH 240

/** What OamMalloc gives when the list is full. */
extern void *iwram_end;
/** Each list entry's place in the list that goes to the console. */
extern u8 gOamMallocCopiedOrder[128];
/** Each shape and size of sprite's width and height. */
extern const u8 gOamShapesSizes[12][2];

struct OamData *OamMalloc(u8 order);

/** DisplaySprite, 0x080051E8: a sprite's frame on the screen, an entry of the list for each of its parts, flipped,
 *  turned and placed as its flags say, unless it's off the screen or has no frame. */
void DisplaySprite(struct Sprite *sprite) {
  struct OamData *oam;
  s32 x, y, sprWidth, sprHeight;
  u8 i;
  u32 sprX, sprY;
  const u16 *oamData;
#ifndef MATCHING
  u32 spAt = (u32)sprite;
#endif

  TIME(0x080051E8, 0x080051FE,
       sprite->dimensions != (const struct SpriteDimensions *)-1 ? 0x08005203 : 0x08005201, spAt);
  if (sprite->dimensions != (const struct SpriteDimensions *)-1) {
    const struct SpriteDimensions *sprDims = sprite->dimensions;
#ifndef MATCHING
    u32 dimsAt = (u32)sprDims;
#endif

    sprite->numSubFrames = sprDims->numSubframes;
    x = sprite->x;
    y = sprite->y;
    TIME(0x08005202, 0x08005222,
         (sprite->frameFlags & SPRITE_FLAG_MASK_17) ? 0x08005225 : 0x0800523B, dimsAt, spAt, spAt, spAt, spAt);
    if (sprite->frameFlags & SPRITE_FLAG_MASK_17) {
      x -= gSpriteOffset.x;
      y -= gSpriteOffset.y;
      TIME(0x08005224, 0x08005238, 0x0800523B, IW, IW);
    }

    sprWidth = sprDims->width;
    sprHeight = sprDims->height;
    TIME(0x0800523A, 0x0800524C,
         (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) ? 0x0800524F : 0x08005275, dimsAt, dimsAt);
    if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) {
#ifndef MATCHING
      TIME(0x0800524E, 0x08005254,
           (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) ? 0x08005257 : 0x080052C7);
      if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) TIME(0x08005256, 0x0800526E, 0x080052C7);
#endif
      if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) {
        x -= sprDims->width / 2;
        y -= sprDims->height / 2;
        sprWidth *= 2;
        sprHeight *= 2;
      }
    } else {
#ifndef MATCHING
      TIME(0x08005274, 0x0800527C, (sprite->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) ? 0x0800527F : 0x08005291);
      if (sprite->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) TIME(0x0800527E, 0x0800528E, 0x0800529D, dimsAt);
      else TIME(0x08005290, 0x0800529A, 0x0800529D, dimsAt);
      TIME(0x0800529C, 0x080052A6, (sprite->frameFlags & SPRITE_FLAG_MASK_X_FLIP) ? 0x080052A9 : 0x080052BB, spAt);
      if (sprite->frameFlags & SPRITE_FLAG_MASK_X_FLIP) TIME(0x080052A8, 0x080052B8, 0x080052C7, dimsAt);
      else TIME(0x080052BA, 0x080052C4, 0x080052C7, dimsAt);
#endif
      if (sprite->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) y -= sprHeight - sprDims->offsetY;
      else y -= sprDims->offsetY;
      if (sprite->frameFlags & SPRITE_FLAG_MASK_X_FLIP) x -= sprWidth - sprDims->offsetX;
      else x -= sprDims->offsetX;
    }

#ifndef MATCHING
    TIME(0x080052C6, 0x080052CE, (x + sprWidth < 0) ? 0x080052D1 : 0x080052D3);
    if (x + sprWidth < 0) {
      TIME(0x080052D0, 0x080052D0, 0x080054ED);
    } else {
      TIME(0x080052D2, 0x080052D4, (x > DISPLAY_WIDTH) ? 0x080052D7 : 0x080052D9);
      if (x > DISPLAY_WIDTH) {
        TIME(0x080052D6, 0x080052D6, 0x080054ED);
      } else {
        TIME(0x080052D8, 0x080052DE, (y + sprHeight < 0) ? 0x080052E1 : 0x080052E3);
        if (y + sprHeight < 0) {
          TIME(0x080052E0, 0x080052E0, 0x080054ED);
        } else {
          TIME(0x080052E2, 0x080052E6, (y > DISPLAY_HEIGHT) ? 0x080052E9 : 0x080052F3);
          if (y > DISPLAY_HEIGHT) {
            TIME(0x080052E8, 0x080052E8, 0x080054ED);
          } else {
            TIME(0x080052F2, 0x080052FC, 0 < sprDims->numSubframes ? 0x08005301 : 0x080052FF, dimsAt);
            if (!(0 < sprDims->numSubframes)) TIME(0x080052FE, 0x080052FE, 0x080054ED);
          }
        }
      }
    }
#endif
    if (x + sprWidth >= 0 && x <= DISPLAY_WIDTH && y + sprHeight >= 0 && y <= DISPLAY_HEIGHT) {
      u8 mosaicHVSizes = gMosaicReg >> 8;
      for (i = 0; i < sprDims->numSubframes; i++) {
        oamData = gRefSpriteTablesFull->oamData[sprite->graphics.anim];
        TIME(0x08005300, 0x0800531C, 0x080058B5, IW, spAt, (u32)gRefSpriteTablesFull->oamData,
             (u32)&gRefSpriteTablesFull->oamData[sprite->graphics.anim], spAt);
#ifndef MATCHING
        // (r4, which OamMalloc leaves on the stack 12 bytes under this frame: the caller's at the first part and then
        // the last part's entry, as a function called later can read what is left there)
        uint64_t r4 = i == 0 ? gba_stack_asm_caller(4) : (u32)(uintptr_t)oam;
#endif
        oam = OamMalloc(GET_SPRITE_OAM_ORDER(sprite));
#ifndef MATCHING
        if (r4 != GBA_STACK_NONE) gba_stack_store(-12, (u32)r4, 4);
#endif
        TIME(0x0800531E, 0x08005326, iwram_end == oam ? 0x08005329 : 0x0800532B, IW);
        if (iwram_end == oam) {
          TIME(0x08005328, 0x08005328, 0x080054ED);
          TIME(0x080054EC, 0x080054FA, BACK);
          return;
        }
#ifndef MATCHING
        if (i == 0) TIME(0x0800532A, 0x0800533A, 0x0800533D, IW, spAt);
        else TIME(0x0800532A, 0x0800532E, 0x0800533D);
#endif
        if (i == 0) sprite->oamBaseIndex = gOamFreeIndex - 1;

        DMA3_COPY16(&oamData[((sprDims->oamIndex & 0x3FFF) + i) * 3], oam, 6);
        sprX = oam->attr1 & 0x1FF;
        sprY = oam->attr0 & 0xFF;
        oam->attr1 &= 0xFE00;
        oam->attr0 &= 0xFE00;
        oam->attr2 += sprite->palId << 12;

        TIME(0x0800533C, 0x08005392,
             (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) ? 0x08005395 : 0x080053E5, dimsAt, DMA3, IW, IW,
             IW, IW, IW, spAt, IW, IW, spAt);
        if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) {
          oam->attr0 |= 0x100;
          if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) oam->attr0 |= 0x200;
          oam->attr1 |= (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE) << 9;
#ifndef MATCHING
          TIME(0x08005394, 0x080053AA,
               (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) ? 0x080053AD : 0x080053B7, IW, spAt);
          if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) TIME(0x080053AC, 0x080053B4, 0x080053B7, IW);
          TIME(0x080053B6, 0x080053C4, 0x08005459, spAt, IW, IW);
#endif
        } else {
          u32 flipY, r6, shapeAndSize;

          shapeAndSize = ((oam->attr0 & 0xC000) >> 12);
          shapeAndSize |= ((oam->attr1 & 0xC000) >> 14);
          flipY = sprite->frameFlags >> 11;
          r6 = 1;
          TIME(0x080053E4, 0x08005406, ((((sprDims->flip >> 1) ^ flipY) & r6) != 0) ? 0x08005409 : 0x08005429, dimsAt);
          if ((((sprDims->flip >> 1) ^ flipY) & r6) != 0) {
            oam->attr1 ^= 0x2000;
            sprY = sprHeight - gOamShapesSizes[shapeAndSize][1] - sprY;
            TIME(0x08005408, 0x08005426, 0x08005429, IW, ROM);
          }
          TIME(0x08005428, 0x08005438, (((sprite->frameFlags >> 10) & r6) != (sprDims->flip & 1)) ? 0x0800543B : 0x08005459,
               spAt, dimsAt);
          if (((sprite->frameFlags >> 10) & r6) != (sprDims->flip & 1)) {
            oam->attr1 ^= 0x1000;
            sprX = sprWidth - gOamShapesSizes[shapeAndSize][0] - sprX;
            TIME(0x0800543A, 0x08005456, 0x08005459, IW, IW, ROM);
          }
        }

#ifndef MATCHING
        TIME(0x08005458, 0x0800545C, mosaicHVSizes != 0 ? 0x0800545F : 0x08005477);
        if (mosaicHVSizes != 0) {
          TIME(0x0800545E, 0x08005468, (sprite->frameFlags & SPRITE_FLAG_MASK_MOSAIC) != 0 ? 0x0800546B : 0x08005477, spAt);
          if ((sprite->frameFlags & SPRITE_FLAG_MASK_MOSAIC) != 0) TIME(0x0800546A, 0x08005474, 0x08005477, IW, IW);
        }
#endif
        if (mosaicHVSizes != 0 && (sprite->frameFlags & SPRITE_FLAG_MASK_MOSAIC) != 0) oam->attr0 |= 0x1000;

        oam->attr0 |= (sprite->frameFlags & SPRITE_FLAG_MASK_OBJ_MODE) * 8;
        oam->attr2 |= (sprite->frameFlags & SPRITE_FLAG_MASK_PRIORITY) >> 2;
        oam->attr0 += ((y + sprY) & 0xFF);
        oam->attr1 += ((x + sprX) & 0x1FF);
        TIME(0x08005476, 0x080054BC, (oam->attr0 & (1 << 13)) ? 0x080054BF : 0x080054CB, spAt, IW, IW, spAt, IW, IW,
             IW, IW, IW);
#ifndef MATCHING
        if (oam->attr0 & (1 << 13)) TIME(0x080054BE, 0x080054C8, 0x080054CB, IW);
#endif
        if (oam->attr0 & (1 << 13)) oam->attr2 += oam->attr2 & 0x3FF;
        oam->attr2 += ((u32)sprite->graphics.dest - 0x06010000) / 32;
        TIME(0x080054CA, i + 1 < sprDims->numSubframes ? 0x080054EA : 0x080054E8, i + 1 < sprDims->numSubframes ? 0x08005301 : 0x080054ED, spAt, IW, IW, dimsAt);
      }
    }
#ifndef MATCHING
  } else {
    TIME(0x08005200, 0x08005200, 0x080054ED);
#endif
  }
  TIME(0x080054EC, 0x080054FA, BACK);
}

/** 0x080058B4, OamMalloc: the next entry of the list, at the end of the run of its `order`, or iwram_end when all 128
 *  are taken. */
struct OamData *OamMalloc(u8 order) {
  struct OamData *result;

#ifndef MATCHING
  TIME(0x080058B4, 0x080058BC, order > 31 ? 0x080058BF : 0x080058C1);
  if (order > 31) TIME(0x080058BE, 0x080058BE, 0x080058C1);
#endif
  if (order > 31) order = 31;
  TIME(0x080058C0, 0x080058CA, gOamFreeIndex > 127 ? 0x080058CD : 0x080058DD, IW);
  if (gOamFreeIndex > 127) {
    result = iwram_end;
    TIME(0x080058CC, 0x080058D0, 0x08005939, IW);
    TIME(0x08005938, 0x0800593C, BACK);
  } else {
    TIME(0x080058DC, 0x080058E4, (u8)gOamMallocOrders_StartIndex[order] == 0xFF ? 0x080058E7 : 0x0800590D, IW);
    if ((u8)gOamMallocOrders_StartIndex[order] == 0xFF) {
      gOamMallocBuffer[gOamFreeIndex].fractional = 0xFF;
      gOamMallocOrders_StartIndex[order] = gOamFreeIndex;
      gOamMallocOrders_EndIndex[order] = gOamFreeIndex;
      TIME(0x080058E6, 0x080058FE, 0x0800592B, IW, IW, IW, IW, IW, IW);
    } else {
      gOamMallocBuffer[gOamFreeIndex].fractional = 0xFF;
      gOamMallocBuffer[(u8)gOamMallocOrders_EndIndex[order]].fractional = gOamFreeIndex;
      gOamMallocOrders_EndIndex[order] = gOamFreeIndex;
      TIME(0x0800590C, 0x08005928, 0x0800592B, IW, IW, IW, IW, IW, IW, IW);
    }
    gOamFreeIndex++;
    result = &gOamMallocBuffer[gOamFreeIndex - 1];
    TIME(0x0800592A, 0x0800593C, BACK, IW, IW, IW);
  }
  return result;
}

/** 0x0800594C, ProcessOamBuffers: the list's entries, run by run in their orders, copied to the list that goes to the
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

    TIME(r3 == 0 ? 0x0800594C : 0x0800596A, 0x0800597C, index != -1 ? 0x0800597F : 0x080059B3, IW);
#ifndef MATCHING
    if (index != -1) TIME(0x0800597E, 0x08005986, 0x08005989);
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
      TIME(0x08005988, 0x080059B0, index != -1 ? 0x08005989 : 0x080059B3, DMA3, IW, IW);
    }
    TIME(0x080059B2, 0x080059B6, r3 + 1 < 32 ? 0x0800596B : 0x080059B9);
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
    TIME(0x080059B8, 0x080059C4, 0x08005A25, IW);
    TIME(0x08005A24, 0x08005A2C, 0x08005AAD);
    gOamFirstPausedIndex = 0;
#ifndef MATCHING
    plain = 1;
#endif
  }

  gOamFreeIndex = 0;
#ifndef MATCHING
  if (plain && !(gFlags & FLAGS_UPDATE_WITH_CPU_SET)) TIME(0x08005AAC, 0x08005AC2, 0x08005AF9, IW, IW, IW);
#endif
  if (gFlags & FLAGS_UPDATE_WITH_CPU_SET) {
    CpuFill32(-1, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
    CpuFill32(-1, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
  } else {
    DMA3_FILL32(-1, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
    DMA3_FILL32(-1, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
    TIME(0x08005AF8, 0x08005B2A, BACK, DMA3, DMA3);
  }
}
