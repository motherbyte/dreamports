// The sprites' list: each sprite drawn takes entries of the console's list, in the order its oamFlags asks, and the
// list goes to the console in the V-blank.
#include "animation.h"
#include "core.h"
#ifndef MATCHING
#include "stack.h"
#endif
#include "time.h"
#include "wide.h"
#include "wide_front.h"

#define SPRITE_FLAG_MASK_ROT_SCALE 0x1F
#define SPRITE_FLAG_MASK_ROT_SCALE_ENABLE 0x20
#define SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE 0x40
#define SPRITE_FLAG_MASK_OBJ_MODE 0x180
#define SPRITE_FLAG_MASK_X_FLIP 0x400
#define SPRITE_FLAG_MASK_Y_FLIP 0x800
#define SPRITE_FLAG_MASK_PRIORITY 0x3000
#define SPRITE_FLAG_MASK_17 0x20000
#define GET_SPRITE_OAM_ORDER(s) (((s)->oamFlags & 0x7C0) >> 6)
#define DISPLAY_WIDTH 240

#ifndef MATCHING
struct WideSprites gWideSprites;
struct WideFrontSprites gWideFrontSprites;
// the same of each entry as OamMalloc gives it, before the list is put in its orders
static uint8_t wideOrderAt[128], wideKnownAt[128], wideUiAt[128], wideShownAt[128];
static int16_t wideXAt[128], wideYAt[128], wideSpriteXAt[128];
static uint32_t wideSpriteAt[128];
#endif

#ifndef MATCHING
void WideSpriteAt(int x, int y) {
  if (gOamFreeIndex == 0 || gOamFreeIndex > 128) return;
  wideKnownAt[gOamFreeIndex - 1] = 1;
  wideShownAt[gOamFreeIndex - 1] = 1;
  wideXAt[gOamFreeIndex - 1] = (int16_t)x;
  wideYAt[gOamFreeIndex - 1] = (int16_t)y;
}
#endif

/** What OamMalloc gives when the list is full. */
extern void *iwram_end;
/** Each list entry's place in the list that goes to the console. */
extern u8 gOamMallocCopiedOrder[128];
/** Each shape and size of sprite's width and height. */
extern const u8 gOamShapesSizes[12][2];

struct OamData *OamMalloc(u8 order);

/** DisplaySprite, 0x08004158: a sprite's frame on the screen, an entry of the list for each of its parts, flipped,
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

  TIME(0x08004158, 0x0800416E,
       sprite->dimensions != (const struct SpriteDimensions *)-1 ? 0x08004173 : 0x08004171, spAt);
  if (sprite->dimensions != (const struct SpriteDimensions *)-1) {
    const struct SpriteDimensions *sprDims = sprite->dimensions;
#ifndef MATCHING
    u32 dimsAt = (u32)sprDims;
#endif

    sprite->numSubFrames = sprDims->numSubframes;
    x = sprite->x;
    y = sprite->y;
    TIME(0x08004172, 0x08004192,
         (sprite->frameFlags & SPRITE_FLAG_MASK_17) ? 0x08004195 : 0x080041AB, dimsAt, spAt, spAt, spAt, spAt);
    if (sprite->frameFlags & SPRITE_FLAG_MASK_17) {
      x -= gSpriteOffset.x;
      y -= gSpriteOffset.y;
      TIME(0x08004194, 0x080041A8, 0x080041AB, IW, IW);
    }

    sprWidth = sprDims->width;
    sprHeight = sprDims->height;
    TIME(0x080041AA, 0x080041BC,
         (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) ? 0x080041BF : 0x080041E5, dimsAt, dimsAt);
    if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) {
#ifndef MATCHING
      TIME(0x080041BE, 0x080041C4,
           (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) ? 0x080041C7 : 0x08004237);
      if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) TIME(0x080041C6, 0x080041DE, 0x08004237);
#endif
      if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) {
        x -= sprDims->width / 2;
        y -= sprDims->height / 2;
        sprWidth *= 2;
        sprHeight *= 2;
      }
    } else {
#ifndef MATCHING
      TIME(0x080041E4, 0x080041EC, (sprite->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) ? 0x080041EF : 0x08004201);
      if (sprite->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) TIME(0x080041EE, 0x080041FE, 0x0800420D, dimsAt);
      else TIME(0x08004200, 0x0800420A, 0x0800420D, dimsAt);
      TIME(0x0800420C, 0x08004216, (sprite->frameFlags & SPRITE_FLAG_MASK_X_FLIP) ? 0x08004219 : 0x0800422B, spAt);
      if (sprite->frameFlags & SPRITE_FLAG_MASK_X_FLIP) TIME(0x08004218, 0x08004228, 0x08004237, dimsAt);
      else TIME(0x0800422A, 0x08004234, 0x08004237, dimsAt);
#endif
      if (sprite->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) y -= sprHeight - sprDims->offsetY;
      else y -= sprDims->offsetY;
      if (sprite->frameFlags & SPRITE_FLAG_MASK_X_FLIP) x -= sprWidth - sprDims->offsetX;
      else x -= sprDims->offsetX;
    }

#ifndef MATCHING
    TIME(0x08004236, 0x0800423E, (x + sprWidth < 0) ? 0x08004241 : 0x08004243);
    if (x + sprWidth < 0) {
      TIME(0x08004240, 0x08004240, 0x08004431);
    } else {
      TIME(0x08004242, 0x08004244, (x > DISPLAY_WIDTH) ? 0x08004247 : 0x08004249);
      if (x > DISPLAY_WIDTH) {
        TIME(0x08004246, 0x08004246, 0x08004431);
      } else {
        TIME(0x08004248, 0x0800424E, (y + sprHeight < 0) ? 0x08004251 : 0x08004253);
        if (y + sprHeight < 0) {
          TIME(0x08004250, 0x08004250, 0x08004431);
        } else {
          TIME(0x08004252, 0x08004256, (y > DISPLAY_HEIGHT) ? 0x08004259 : 0x0800425B);
          if (y > DISPLAY_HEIGHT) {
            TIME(0x08004258, 0x08004258, 0x08004431);
          } else {
            TIME(0x0800425A, 0x08004264, 0 < sprDims->numSubframes ? 0x08004269 : 0x08004267, dimsAt);
            if (!(0 < sprDims->numSubframes)) TIME(0x08004266, 0x08004266, 0x08004431);
          }
        }
      }
    }
#endif
#ifndef MATCHING
    // (whether the original puts it in the list: the entries the view adds past its edges are drawn by the view alone)
    int shownByOriginal = !(x + sprWidth < 0 || x > DISPLAY_WIDTH || y + sprHeight < 0 || y > DISPLAY_HEIGHT);
#endif
    // (the widescreen view draws the sprites past the original screen's edges too, as far as it shows)
    if (x + sprWidth >= -WIDE_LEFT && x <= DISPLAY_WIDTH + WIDE_RIGHT && y + sprHeight >= -WIDE_TOP
        && y <= DISPLAY_HEIGHT + WIDE_BOTTOM) {
      for (i = 0; i < sprDims->numSubframes; i++) {
        oamData = gRefSpriteTablesFull->oamData[sprite->graphics.anim];
        TIME(0x08004268, 0x08004284, 0x080047FD, IW, spAt, (u32)gRefSpriteTablesFull->oamData,
             (u32)&gRefSpriteTablesFull->oamData[sprite->graphics.anim], spAt);
#ifndef MATCHING
        // (r4, which OamMalloc leaves on the stack 12 bytes under this frame: the caller's at the first part and then
        // the last part's entry. CreateOptionsMenu later reads what is left there)
        uint64_t r4 = i == 0 ? gba_stack_asm_caller(4) : (u32)(uintptr_t)oam;
#endif
        oam = OamMalloc(GET_SPRITE_OAM_ORDER(sprite));
#ifndef MATCHING
        if (r4 != GBA_STACK_NONE) gba_stack_store(-12, (u32)r4, 4);
#endif
        TIME(0x08004286, 0x0800428E, iwram_end == oam ? 0x08004291 : 0x08004293, IW);
        if (iwram_end == oam) {
          TIME(0x08004290, 0x08004290, 0x08004431);
          TIME(0x08004430, 0x0800443E, BACK);
          return;
        }
#ifndef MATCHING
        if (i == 0) TIME(0x08004292, 0x080042A2, 0x080042A5, IW, spAt);
        else TIME(0x08004292, 0x08004296, 0x080042A5);
#endif
        if (i == 0) sprite->oamBaseIndex = gOamFreeIndex - 1;

        DMA3_COPY16(&oamData[((sprDims->oamIndex & 0x3FFF) + i) * 3], oam, 6);
        sprX = oam->attr1 & 0x1FF;
        sprY = oam->attr0 & 0xFF;
        oam->attr1 &= 0xFE00;
        oam->attr0 &= 0xFE00;
        oam->attr2 += sprite->palId << 12;

        TIME(0x080042A4, 0x080042FA,
             (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) ? 0x080042FD : 0x08004349, dimsAt, DMA3, IW, IW,
             IW, IW, IW, spAt, IW, IW, spAt);
        if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) {
          oam->attr0 |= 0x100;
          if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) oam->attr0 |= 0x200;
          oam->attr1 |= (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE) << 9;
#ifndef MATCHING
          TIME(0x080042FC, 0x08004312,
               (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) ? 0x08004315 : 0x0800431F, IW, spAt);
          if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) TIME(0x08004314, 0x0800431C, 0x0800431F, IW);
          TIME(0x0800431E, 0x0800432C, 0x080043BB, spAt, IW, IW);
#endif
        } else {
          u32 flipY, r6, shapeAndSize;

          shapeAndSize = ((oam->attr0 & 0xC000) >> 12);
          shapeAndSize |= ((oam->attr1 & 0xC000) >> 14);
          flipY = sprite->frameFlags >> 11;
          r6 = 1;
          TIME(0x08004348, 0x0800436A, ((((sprDims->flip >> 1) ^ flipY) & r6) != 0) ? 0x0800436D : 0x0800438B, dimsAt);
          if ((((sprDims->flip >> 1) ^ flipY) & r6) != 0) {
            oam->attr1 ^= 0x2000;
            sprY = sprHeight - gOamShapesSizes[shapeAndSize][1] - sprY;
            TIME(0x0800436C, 0x08004388, 0x0800438B, IW, ROM);
          }
          TIME(0x0800438A, 0x0800439A, (((sprite->frameFlags >> 10) & r6) != (sprDims->flip & 1)) ? 0x0800439D : 0x080043BB,
               spAt, dimsAt);
          if (((sprite->frameFlags >> 10) & r6) != (sprDims->flip & 1)) {
            oam->attr1 ^= 0x1000;
            sprX = sprWidth - gOamShapesSizes[shapeAndSize][0] - sprX;
            TIME(0x0800439C, 0x080043B8, 0x080043BB, IW, IW, ROM);
          }
        }

        oam->attr0 |= (sprite->frameFlags & SPRITE_FLAG_MASK_OBJ_MODE) * 8;
        oam->attr2 |= (sprite->frameFlags & SPRITE_FLAG_MASK_PRIORITY) >> 2;
        oam->attr0 += ((y + sprY) & 0xFF);
        oam->attr1 += ((x + sprX) & 0x1FF);
#ifndef MATCHING
        wideKnownAt[gOamFreeIndex - 1] = 1;
        wideXAt[gOamFreeIndex - 1] = (int16_t)(x + (s32)sprX);
        wideYAt[gOamFreeIndex - 1] = (int16_t)(y + (s32)sprY);
        wideShownAt[gOamFreeIndex - 1] = (uint8_t)shownByOriginal;
        wideSpriteAt[gOamFreeIndex - 1] = (uint32_t)(uintptr_t)sprite;
        wideSpriteXAt[gOamFreeIndex - 1] = sprite->x;
#endif
        TIME(0x080043BA, 0x08004400, (oam->attr0 & (1 << 13)) ? 0x08004403 : 0x0800440F, spAt, IW, IW, spAt, IW, IW,
             IW, IW, IW);
#ifndef MATCHING
        if (oam->attr0 & (1 << 13)) TIME(0x08004402, 0x0800440C, 0x0800440F, IW);
#endif
        if (oam->attr0 & (1 << 13)) oam->attr2 += oam->attr2 & 0x3FF;
        oam->attr2 += ((u32)sprite->graphics.dest - 0x06010000) / 32;
        TIME(0x0800440E, i + 1 < sprDims->numSubframes ? 0x0800442E : 0x0800442C, i + 1 < sprDims->numSubframes ? 0x08004269 : 0x08004431, spAt, IW, IW, dimsAt);
      }
    }
#ifndef MATCHING
  } else {
    TIME(0x08004170, 0x08004170, 0x08004431);
#endif
  }
  TIME(0x08004430, 0x0800443E, BACK);
}

/** 0x080047FC, OamMalloc: the next entry of the list, at the end of the run of its `order`, or iwram_end when all 128
 *  are taken. */
struct OamData *OamMalloc(u8 order) {
  struct OamData *result;

#ifndef MATCHING
  TIME(0x080047FC, 0x08004804, order > 31 ? 0x08004807 : 0x08004809);
  if (order > 31) TIME(0x08004806, 0x08004806, 0x08004809);
#endif
  if (order > 31) order = 31;
  TIME(0x08004808, 0x08004812, gOamFreeIndex > 127 ? 0x08004815 : 0x08004825, IW);
  if (gOamFreeIndex > 127) {
    result = iwram_end;
    TIME(0x08004814, 0x08004818, 0x08004881, IW);
    TIME(0x08004880, 0x08004884, BACK);
  } else {
    TIME(0x08004824, 0x0800482C, (u8)gOamMallocOrders_StartIndex[order] == 0xFF ? 0x0800482F : 0x08004855, IW);
    if ((u8)gOamMallocOrders_StartIndex[order] == 0xFF) {
      gOamMallocBuffer[gOamFreeIndex].fractional = 0xFF;
      gOamMallocOrders_StartIndex[order] = gOamFreeIndex;
      gOamMallocOrders_EndIndex[order] = gOamFreeIndex;
      TIME(0x0800482E, 0x08004846, 0x08004873, IW, IW, IW, IW, IW, IW);
    } else {
      gOamMallocBuffer[gOamFreeIndex].fractional = 0xFF;
      gOamMallocBuffer[(u8)gOamMallocOrders_EndIndex[order]].fractional = gOamFreeIndex;
      gOamMallocOrders_EndIndex[order] = gOamFreeIndex;
      TIME(0x08004854, 0x08004870, 0x08004873, IW, IW, IW, IW, IW, IW, IW);
    }
    gOamFreeIndex++;
    result = &gOamMallocBuffer[gOamFreeIndex - 1];
#ifndef MATCHING
    wideOrderAt[gOamFreeIndex - 1] = order;
    wideUiAt[gOamFreeIndex - 1] = gWideSprites.ui_now;
    wideKnownAt[gOamFreeIndex - 1] = 0;
    wideShownAt[gOamFreeIndex - 1] = 1;
    wideSpriteAt[gOamFreeIndex - 1] = 0;
#endif
    TIME(0x08004872, 0x08004884, BACK, IW, IW, IW);
  }
  return result;
}

/** 0x08004894, ProcessOamBuffers: the list's entries, run by run in their orders, copied to the list that goes to the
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

    TIME(r3 == 0 ? 0x08004894 : 0x080048B2, 0x080048C4, index != -1 ? 0x080048C7 : 0x080048FB, IW);
#ifndef MATCHING
    if (index != -1) TIME(0x080048C6, 0x080048CE, 0x080048D1);
#endif
    while (index != -1) {
      u8 newI;
      u8 *byteArray = gOamMallocCopiedOrder;

      DMA3_COPY16(&gOamMallocBuffer[index], dstOam, 6);
      dstOam++;
      byteArray += index;
      newI = i++;
      *byteArray = newI;
#ifndef MATCHING
      gWideSprites.order[newI] = wideOrderAt[(u8)index];
      gWideSprites.ui[newI] = wideUiAt[(u8)index];
      gWideSprites.known[newI] = wideKnownAt[(u8)index];
      gWideSprites.x[newI] = wideXAt[(u8)index];
      gWideSprites.y[newI] = wideYAt[(u8)index];
      gWideFrontSprites.shown[newI] = wideShownAt[(u8)index];
      gWideFrontSprites.sprite[newI] = wideSpriteAt[(u8)index];
      gWideFrontSprites.sx[newI] = wideSpriteXAt[(u8)index];
#endif
      index = gOamMallocBuffer[index].fractional;
      TIME(0x080048D0, 0x080048F8, index != -1 ? 0x080048D1 : 0x080048FB, DMA3, IW, IW);
    }
    TIME(0x080048FA, 0x080048FE, r3 + 1 < 32 ? 0x080048B3 : 0x08004901);
  }

  if (gFlags & FLAGS_PAUSED) {
    r3 = gOamFreeIndex;
    dstOam = &gOamBuffer[r3];
    while (r3 < gOamFirstPausedIndex) {
      DMA3_FILL16(0x200, dstOam, 6);
#ifndef MATCHING
      gWideSprites.order[r3] = 0xFF;
#endif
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
#ifndef MATCHING
      gWideSprites.order[127 - l] = gWideSprites.order[r3];
      gWideSprites.ui[127 - l] = gWideSprites.ui[r3];
      gWideSprites.known[127 - l] = gWideSprites.known[r3];
      gWideSprites.x[127 - l] = gWideSprites.x[r3];
      gWideSprites.y[127 - l] = gWideSprites.y[r3];
      gWideFrontSprites.shown[127 - l] = gWideFrontSprites.shown[r3];
      gWideFrontSprites.sprite[127 - l] = gWideFrontSprites.sprite[r3];
      gWideFrontSprites.sx[127 - l] = gWideFrontSprites.sx[r3];
#endif
      k++, r3--, l++;
    }
    gOamFirstPausedIndex = 128 - gOamFreeIndex;
    for (r3 = 0; r3 < gOamFirstPausedIndex; r3++) {
      DMA3_FILL16(0x200, &gOamBuffer[r3], 6);
#ifndef MATCHING
      gWideSprites.order[r3] = 0xFF;
#endif
#ifdef MATCHING
      asm("" ::"r"(r3));
#endif
    }
  } else {
    // (the game not paused is the path timed)
    TIME(0x08004900, 0x0800490C, 0x0800496D, IW);
    TIME(0x0800496C, 0x08004974, 0x080049F5);
    gOamFirstPausedIndex = 0;
#ifndef MATCHING
    plain = 1;
    for (r3 = gOamFreeIndex; r3 < 128; r3++) gWideSprites.order[r3] = 0xFF;
#endif
  }

  gOamFreeIndex = 0;
#ifndef MATCHING
  if (plain && !(gFlags & FLAGS_UPDATE_WITH_CPU_SET)) TIME(0x080049F4, 0x08004A0A, 0x08004A41, IW, IW, IW);
#endif
  if (gFlags & FLAGS_UPDATE_WITH_CPU_SET) {
    CpuFill32(-1, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
    CpuFill32(-1, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
  } else {
    DMA3_FILL32(-1, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
    DMA3_FILL32(-1, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
    TIME(0x08004A40, 0x08004A72, BACK, DMA3, DMA3);
  }
}
