// What the options' screens share.
#include "core.h"
#include "options_screen.h"
#include "time.h"

s32 MaxSpriteSize(const struct ScreenText *text, s8 length);
struct NameCharTile sub_806B908(u16 character);

/** 0x0806A568, sub_806A568: a sprite made, `obj` or one of its own when there's none, whose colours are then all that's
 *  kept: its tiles after the last one's, with the screen's or with a menu's over it, `size` of them. */
void sub_806A568(struct Sprite *obj, s8 target, u32 size, u16 anim, u32 frameFlags, s16 x, s16 y, u16 oamOrder, u8 variant, u8 palId) {
  struct Sprite own;
  struct Sprite *s;
  s = &own;

  TIME(0x0806A568, 0x0806A5A2, obj != NULL ? 0x0806A5A5 : 0x0806A5A7);
  if (obj != NULL) {
    s = obj;
    TIME(0x0806A5A4, 0x0806A5A4, 0x0806A5A7);
  }

  TIME(0x0806A5A6, 0x0806A5AC, target != RENDER_TARGET_SCREEN ? 0x0806A5AF : 0x0806A5C9);
  if (target != RENDER_TARGET_SCREEN) {
    TIME(0x0806A5AE, 0x0806A5B4, gProfileScreenSubMenuNextVramAddress == NULL ? 0x0806A5B7 : 0x0806A5BD, IW);
    if (gProfileScreenSubMenuNextVramAddress == NULL) {
      gProfileScreenSubMenuNextVramAddress = gProfileScreenNextVramAddress;
      TIME(0x0806A5B6, 0x0806A5BA, 0x0806A5BD, IW, IW);
    }
    s->graphics.dest = gProfileScreenSubMenuNextVramAddress;
    TIME(0x0806A5BC, 0x0806A5BE, 0x0806A5CD, IW);
  } else {
    s->graphics.dest = gProfileScreenNextVramAddress;
    TIME(0x0806A5C8, 0x0806A5CA, 0x0806A5CD, IW);
  }

  s->graphics.size = 0;
  s->graphics.anim = anim;
  s->frameFlags = frameFlags;
  s->x = x;
  s->y = y;
  s->oamFlags = SPRITE_OAM_ORDER(oamOrder);
  s->qAnimDelay = 0;
  s->prevAnim = -1;
  s->variant = variant;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = palId;
  s->hitboxes[0].index = -1;

#ifndef MATCHING
  u32 at = (u32)s;
  TIME(0x0806A5CC, 0x0806A612, 0x08004559, at, at, at, at, at, at, at, at, at, at, at, at, at, at);
#endif
  UpdateSpriteAnimation(s);
  TIME(0x0806A614, 0x0806A618, target == RENDER_TARGET_SCREEN ? 0x0806A629 : 0x0806A61B);
#ifndef MATCHING
  if (target != RENDER_TARGET_SCREEN) {
    TIME(0x0806A61A, 0x0806A61C, target == RENDER_TARGET_SUB_MENU ? 0x0806A645 : 0x0806A61F);
    if (target != RENDER_TARGET_SUB_MENU) TIME(0x0806A61E, 0x0806A61E, 0x0806A651);
  }
#endif

  switch (target) {
    case RENDER_TARGET_SCREEN:
      gProfileScreenNextVramAddress += size * 32;
      // a menu over the screen starts after it again
      gProfileScreenSubMenuNextVramAddress = NULL;
      TIME(0x0806A628, 0x0806A638, 0x0806A651, IW, IW, IW);
      break;
    case RENDER_TARGET_SUB_MENU:
      gProfileScreenSubMenuNextVramAddress += size * 32;
      TIME(0x0806A644, 0x0806A64E, 0x0806A651, IW, IW);
      break;
  }
  TIME(0x0806A650, 0x0806A65C, BACK);
}

/** OptionsInitBackground, 0x0806B854: one of the game's tile maps on background `bgId`, drawn from its first tile. */
void OptionsInitBackground(struct Background *background, u32 charBlock, u32 screenBlock, u8 tilemapId, u16 width, u16 height,
                           u16 paletteOffset, u8 bgId, u16 scrollX, u16 scrollY) {
  background->graphics.dest = (void *)(0x06000000 + charBlock * 0x4000);
  background->graphics.anim = 0;
  background->layoutVram = (void *)(0x06000000 + screenBlock * 0x800);
  background->unk18 = 0;
  background->unk1A = 0;
  background->tilemapId = tilemapId;
  background->unk1E = 0;
  background->unk20 = 0;
  background->unk22 = 0;
  background->unk24 = 0;
  background->targetTilesX = width;
  background->targetTilesY = height;
  background->paletteOffset = paletteOffset;
  background->animFrameCounter = 0;
  background->animDelayCounter = 0;
  background->flags = bgId;
  background->scrollX = scrollX;
  background->scrollY = scrollY;
#ifndef MATCHING
  u32 at = (u32)background;
  TIME(0x0806B854, 0x0806B8C4, 0x08002A3D, at, at, at, at, at, at, at, at, at, at, at, at, at, at, at, at, at, at);
#endif
  DrawBackground(background);
  TIME(0x0806B8C6, 0x0806B8D2, BACK);
}

/** MaxSpriteSize, 0x0806B8D4: how many tiles the largest of `length` texts takes, so any of them fits in its place. */
s32 MaxSpriteSize(const struct ScreenText *text, s8 length) {
  s32 result = 0;
  s16 i;

  TIME(0x0806B8D4, 0x0806B8E2, length > 0 ? 0x0806B8E5 : 0x0806B8FF);
  for (i = 0; i < length; i++, text++) {
    TIME(0x0806B8E4, 0x0806B8E8, text->tiles > result ? 0x0806B8EB : 0x0806B8ED, ROM);
    if (text->tiles > result) {
      result = text->tiles;
      TIME(0x0806B8EA, 0x0806B8EA, 0x0806B8ED);
    }
    TIME(0x0806B8EC, 0x0806B8FC, i + 1 < length ? 0x0806B8E5 : 0x0806B8FF);
  }
  TIME(0x0806B8FE, 0x0806B904, BACK);
  return result;
}

/** 0x0806B908, sub_806B908: the picture of a character of a name, a blank one for a number past the last. */
struct NameCharTile sub_806B908(u16 character) {
  struct NameCharTile tile;

  if (character >= 0x10C) {
    tile.anim = 0x3BB;
    tile.variant = 17;
  } else {
    if (character & 0x100) tile.anim = 0x3C3;
    else tile.anim = 0x3BB;
    tile.variant = character & 0xFF;
  }
  tile.tiles = 4;

  return tile;
}
