// The sprites' function that nothing in the game calls: one sprite drawn at several places. It runs only if something
// is changed to call it, so it doesn't keep the console's time.
#include "animation.h"
#include "core.h"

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

/** What OamMalloc gives when the list is full. */
extern void *iwram_end;
/** Each shape and size of sprite's width and height. */
extern const u8 gOamShapesSizes[12][2];

struct OamData *OamMalloc(u8 order);

/** Where one of the copies goes. */
struct SpritePlace {
  s16 x, y;
};

/** DisplaySprites, 0x0800550C: a sprite's frame on the screen as DisplaySprite puts it, and a copy of each of its
 *  parts at each of the places given, unless the sprite itself is off the screen or has no frame. */
void DisplaySprites(struct Sprite *sprite, struct SpritePlace *places, u8 count) {
  volatile s32 x, y;
  s32 sprWidth, sprHeight;
  u8 part, i;
  s32 partX, partY, fromX, fromY;

  if (sprite->dimensions != (const struct SpriteDimensions *)-1) {
    const struct SpriteDimensions *sprDims = sprite->dimensions;

    sprite->numSubFrames = sprDims->numSubframes;
    x = sprite->x;
    y = sprite->y;
    if (sprite->frameFlags & SPRITE_FLAG_MASK_17) {
      x -= gSpriteOffset.x;
      y -= gSpriteOffset.y;
    }

    sprWidth = sprDims->width;
    sprHeight = sprDims->height;
    if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) {
      if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) {
        x -= sprDims->width / 2;
        y -= sprDims->height / 2;
        sprWidth *= 2;
        sprHeight *= 2;
      }
    } else {
      if (sprite->frameFlags & SPRITE_FLAG_MASK_Y_FLIP) y -= sprHeight - sprDims->offsetY;
      else y -= sprDims->offsetY;
      if (sprite->frameFlags & SPRITE_FLAG_MASK_X_FLIP) x -= sprWidth - sprDims->offsetX;
      else x -= sprDims->offsetX;
    }

    fromX = x - sprite->x;
    fromY = y - sprite->y;
    if (x + sprWidth >= 0 && x <= DISPLAY_WIDTH && y + sprHeight >= 0 && y <= DISPLAY_HEIGHT) {
      for (part = 0; part < sprDims->numSubframes; part++) {
        const u16 *oamData = gRefSpriteTablesFull->oamData[sprite->graphics.anim];
        struct OamData *oam = OamMalloc(GET_SPRITE_OAM_ORDER(sprite));

        if (iwram_end == oam) return;

        DMA3_COPY16(&oamData[((sprDims->oamIndex & 0x3FFF) + part) * 3], oam, 6);
        partX = oam->attr1 & 0x1FF;
        partY = oam->attr0 & 0xFF;
        oam->attr1 &= 0xFE00;
        oam->attr0 &= 0xFE00;
        oam->attr2 += sprite->palId << 12;

        if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_ENABLE) {
          oam->attr0 |= 0x100;
          if (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE_DOUBLE_SIZE) oam->attr0 |= 0x200;
          oam->attr1 |= (sprite->frameFlags & SPRITE_FLAG_MASK_ROT_SCALE) << 9;
        } else {
          u32 shapeAndSize = ((oam->attr0 & 0xC000) >> 12);
          u32 flipY, one;

          shapeAndSize |= ((oam->attr1 & 0xC000) >> 14);
          flipY = sprite->frameFlags >> 11;
          one = 1;
          if ((((sprDims->flip >> 1) ^ flipY) & one) != 0) {
            oam->attr1 ^= 0x2000;
            partY = sprHeight - gOamShapesSizes[shapeAndSize][1] - partY;
          }
          if (((sprite->frameFlags >> 10) & one) != (sprDims->flip & 1)) {
            oam->attr1 ^= 0x1000;
            partX = sprWidth - gOamShapesSizes[shapeAndSize][0] - partX;
          }
        }

        oam->attr0 |= (sprite->frameFlags & SPRITE_FLAG_MASK_OBJ_MODE) * 8;
        oam->attr2 |= (sprite->frameFlags & SPRITE_FLAG_MASK_PRIORITY) >> 2;
        oam->attr0 += ((y + partY) & 0xFF);
        oam->attr1 += ((x + partX) & 0x1FF);
        if (oam->attr0 & (1 << 13)) oam->attr2 += oam->attr2 & 0x3FF;
        oam->attr2 += ((u32)sprite->graphics.dest - 0x06010000) / 32;

        for (i = 0; i < count; i++) {
          struct OamData *copy = OamMalloc(GET_SPRITE_OAM_ORDER(sprite));

          // (the original looks again at the first entry, which it has, and not at the copy's)
          if (iwram_end == oam) return;
          DMA3_COPY16(oam, copy, 6);
          copy->attr1 &= 0xFE00;
          copy->attr0 &= 0xFF00;
          copy->attr0 += (places[i].y + fromY + partY) & 0xFF;
          copy->attr1 += (places[i].x + fromX + partX) & 0x1FF;
        }
      }
    }
  }
}
