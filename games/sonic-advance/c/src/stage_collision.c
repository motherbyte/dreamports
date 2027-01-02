// The stage's collision with walls and with objects that Secret Base's parts first need: how wide a tile's wall is in
// a row, and how the player meets a gate.
#include "stage_init.h"
#include "time_memcpy.h"
#include "time_objects.h"
#include "extra_hooks.h"
#ifndef MATCHING
#include "stack.h"
#include "time.h"
#endif

/** sub_803FC64, 0x0803FC30: how wide the wall is in the row of the tile at a place, with the tile flipped as its
 *  metatile says, and the platforms one passes through left out when asked: sa2__sub_801EC3C's height, across. */
s32 sub_803FC64(s32 x, s32 y, s32 layer) {
  u32 tile, index;
  s32 row, width;

#ifndef MATCHING
  TIME(0x0803FC30, 0x0803FC3E, x < 0 ? 0x0803FC59u : 0x0803FC41u);
  if (x < 0) {
    TIME(0x0803FC58, 0x0803FC58, 0x0803FC5Bu);
  } else {
    TIME(0x0803FC40, 0x0803FC4C, x <= gRefCollision->pxWidth - 1 ? 0x0803FC5Bu : 0x0803FC4Fu, IW, (u32)gRefCollision);
    if (x > gRefCollision->pxWidth - 1) TIME(0x0803FC4E, 0x0803FC50, 0x0803FC5Bu);
  }
  TIME(0x0803FC5A, 0x0803FC5E, y < 0 ? 0x0803FC79u : 0x0803FC61u);
  if (y < 0) {
    TIME(0x0803FC78, 0x0803FC78, 0x0803FC7Bu);
  } else {
    TIME(0x0803FC60, 0x0803FC6C, y <= gRefCollision->pxHeight - 1 ? 0x0803FC7Bu : 0x0803FC6Fu, IW, (u32)gRefCollision);
    if (y > gRefCollision->pxHeight - 1) TIME(0x0803FC6E, 0x0803FC70, 0x0803FC7Bu);
  }
#endif
  x = (x < 0) ? 0 : ((x > gRefCollision->pxWidth - 1) ? gRefCollision->pxWidth - 1 : x);
  y = (y < 0) ? 0 : ((y > gRefCollision->pxHeight - 1) ? gRefCollision->pxHeight - 1 : y);

  TIME(0x0803FC7A, 0x0803FC88, 0x08040081u);
  tile = GetMetatileId(x, y, layer & 1);
  index = tile & 0x3FF;
  row = y & 7;
  TIME(0x0803FC8A, 0x0803FC9E, !(tile & 0x800) ? 0x0803FCA3u : 0x0803FCA1u);
  if (tile & 0x800) {
    TIME(0x0803FCA0, 0x0803FCA0, 0x0803FCA3u);
    row = 7 - row;
  }

  // each row's width is the bottom half of a signed byte
  width = ((const s8 *)gRefCollision->heightMap)[(index << 3) + row];
  width &= 0xF;
  TIME(0x0803FCA2, 0x0803FCBC, !(width & 8) ? 0x0803FCC5u : 0x0803FCBFu, IW, (u32)gRefCollision,
       (u32)&gRefCollision->heightMap[(index << 3) + row]);
  if (width & 8) {
    TIME(0x0803FCBE, 0x0803FCC2, 0x0803FCC5u);
    width |= -16;
  }
  TIME(0x0803FCC4, 0x0803FCCA, width != -8 ? 0x0803FCCFu : 0x0803FCCDu);
  if (width == -8) {
    TIME(0x0803FCCC, 0x0803FCCC, 0x0803FCCFu);
    width = 8;
  }

  TIME(0x0803FCCE, 0x0803FCD4, !(layer & 0x80) ? 0x0803FCF1u : 0x0803FCD7u);
  if (layer & 0x80) {
    TIME(0x0803FCD6, 0x0803FCEC, !((gRefCollision->flags[index >> 3] >> ((index & 7) * 2)) & 1) ? 0x0803FCF1u :
         0x0803FCEFu, (u32)gRefCollision, (u32)&gRefCollision->flags[index >> 3]);
    if ((gRefCollision->flags[index >> 3] >> ((index & 7) * 2)) & 1) {
      TIME(0x0803FCEE, 0x0803FCEE, 0x0803FCF1u);
      width = 0;
    }
  }

  // mirrored, a row's wall stands from the tile's other side
  TIME(0x0803FCF0, 0x0803FCF8, !(tile & 0x400) ? 0x0803FD1Du : 0x0803FCFBu);
  if (tile & 0x400) {
    s32 flipped;
#ifndef MATCHING
    TIME(0x0803FCFA, 0x0803FCFC, width == 8 ? 0x0803FD19u : 0x0803FCFFu);
    if (width != 8) TIME(0x0803FCFE, 0x0803FD00, width == 0 ? 0x0803FD19u : 0x0803FD03u);
    if (width != 8 && width != 0) TIME(0x0803FD02, 0x0803FD08, width <= 0 ? 0x0803FD1Bu : 0x0803FD0Bu);
    if (width != 8 && width > 0) TIME(0x0803FD0A, 0x0803FD0C, 0x0803FD1Bu);
    if (width == 8 || width == 0) TIME(0x0803FD18, 0x0803FD18, 0x0803FD1Bu);
    TIME(0x0803FD1A, 0x0803FD1A, 0x0803FD1Du);
#endif
    if (width != 8 && width != 0) {
      flipped = width + 8;
      flipped = (width > 0) ? width - 8 : flipped;
    } else {
      flipped = width;
    }
    width = flipped;
  }
  TIME(0x0803FD1C, 0x0803FD26, BACK);
  return width;
}

/** Whether two boxes meet, each at its place: across, one's left side between the other's sides, and the same down. */
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
#define BOXES_MEET_X(x0, b0, x1, b1)                                                   \
  ((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))  \
   || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))
#define BOXES_MEET_Y(y0, b0, y1, b1)                                               \
  ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))  \
   || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0)))
#define BOXES_MEET(x0, y0, b0, x1, y1, b1) (BOXES_MEET_X(x0, b0, x1, b1) && BOXES_MEET_Y(y0, b0, y1, b1))

/** A box's four sides, from its middle. */
struct Box {
  s8 left, top, right, bottom;
};

s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
s32 GetTileWidthAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);
void PlayerSetHeight(struct StagePlayer *p, s32 height);
void PlayerLand(struct StagePlayer *p);

// what a solid object says of a player: standing on it, pushing it, under it, and against its left or right side
#define SOLID_ON_TOP 0x8
#define SOLID_PUSHED 0x20
#define SOLID_UNDER 0x10000
#define SOLID_AT_LEFT 0x20000
#define SOLID_AT_RIGHT 0x40000

/** sub_800C934, 0x0800C934: a player whose box meets a solid object's put on top of it or under it, by which half
 *  of it they're in, and the other way up with the stage upside down. On top and not rising, they stand on it: the
 *  fall ended, the object kept as what they stand on, and unless they stood on it already, landed. Under it, they
 *  stop rising. It says whether the object holds them. A place past the stage's top or bottom is put back there. */
bool32 sub_800C934(struct Sprite *s, s32 x, s32 y, struct Box *player, u32 stoodOn, struct StagePlayer *p,
                   u32 *result) {
  u16 inverted = gStageFlags & 0x80;
#ifdef MATCHING
  register s32 middleY asm("r10") = y + ((s->hitboxes[0].top + s->hitboxes[0].bottom) >> 1);
#else
  s32 middleY = y + ((s->hitboxes[0].top + s->hitboxes[0].bottom) >> 1);
#endif
  s32 wholePixels = 0xFFFFFF00;
#ifndef MATCHING
  u32 sAt = (u32)s;
  // the tops of the object's box and the player's, which the original still has in r6 and r5 as the player lands
  s32 objectTop = y + s->hitboxes[0].top, playerTop = (p->y >> 8) + player->top;

  gba_stack_store(0, inverted, 4);

  // the original's test of whether the boxes meet, a side at a time: across, then down
  {
    s32 left0 = x + s->hitboxes[0].left, left1 = (p->x >> 8) + player->left;
    s32 right0 = left0 + (s->hitboxes[0].right - s->hitboxes[0].left), right1 = left1 + (player->right - player->left);
    s32 top0 = y + s->hitboxes[0].top, top1 = (p->y >> 8) + player->top;
    s32 bottom0 = top0 + (s->hitboxes[0].bottom - s->hitboxes[0].top), bottom1 = top1 + (player->bottom - player->top);
    // whether it goes on to test the player's far side against the object's near one
    bool32 beyond = left0 > left1;
    bool32 across = TRUE;

    TIME(0x0800C934, 0x0800C988, beyond ? 0x0800C9A3 : 0x0800C98B, IW, sAt, sAt, sAt, IW, IW);
    if (!beyond) {
      TIME(0x0800C98A, 0x0800C99A, right0 >= left1 ? 0x0800C9B1 : 0x0800C99D, sAt);
      if (right0 < left1) {
        beyond = left0 >= left1;
        TIME(0x0800C99C, 0x0800C99E, beyond ? 0x0800C9A3 : 0x0800C9A1);
        if (!beyond) {
          TIME(0x0800C9A0, 0x0800C9A0, 0x0800CBA9);
          across = FALSE;
        }
      }
    }
    if (beyond) {
      TIME(0x0800C9A2, 0x0800C9AC, right1 >= left0 ? 0x0800C9B1 : 0x0800C9AF, IW);
      if (right1 < left0) {
        TIME(0x0800C9AE, 0x0800C9AE, 0x0800CBA9);
        across = FALSE;
      }
    }

    if (across) {
      // (where the box's top is, which the original keeps in its frame)
      gba_stack_store(4, gba_stack_address((uint32_t)(uintptr_t)&s->hitboxes[0].top), 4);
      beyond = top0 > top1;
      TIME(0x0800C9B0, 0x0800C9CC, beyond ? 0x0800C9E9 : 0x0800C9CF, sAt, IW, IW);
      if (!beyond) {
        TIME(0x0800C9CE, 0x0800C9E0, bottom0 >= top1 ? 0x0800C9F7 : 0x0800C9E3, sAt);
        if (bottom0 < top1) {
          beyond = top0 >= top1;
          TIME(0x0800C9E2, 0x0800C9E4, beyond ? 0x0800C9E9 : 0x0800C9E7);
          if (!beyond) TIME(0x0800C9E6, 0x0800C9E6, 0x0800CBA9);
        }
      }
      if (beyond) {
        TIME(0x0800C9E8, 0x0800C9F2, bottom1 >= top0 ? 0x0800C9F7 : 0x0800C9F5, IW);
        if (bottom1 < top0) TIME(0x0800C9F4, 0x0800C9F4, 0x0800CBA9);
      }
    }
  }
#endif

  if (!BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, *player)) {
    TIME(0x0800CBA8, 0x0800CBB8, BACK);
    return FALSE;
  }

  if (!inverted) {
    TIME(0x0800C9F6, 0x0800C9FA, 0x0800C9FD);
    TIME(0x0800C9FC, 0x0800CA00, (p->y >> 8) > middleY ? 0x0800CA03 : 0x0800CA29);
    if ((p->y >> 8) > middleY) {
      s32 posY = (s->hitboxes[0].bottom + y - player->top) << 8;
      TIME(0x0800CA02, 0x0800CA18, 0x0800CB4D, sAt, IW, IW);
#ifdef MATCHING
      p->y = *(u8 *)&p->y + posY;
#else
      p->y = (p->y & 0xFF) + posY;
#endif
      goto under;
    }
  } else {
    TIME(0x0800C9F6, 0x0800C9FA, 0x0800CA21);
    TIME(0x0800CA20, 0x0800CA24, (p->y >> 8) < middleY ? 0x0800CA27 : 0x0800CA29);
    if ((p->y >> 8) < middleY) {
      TIME(0x0800CA26, 0x0800CA26, 0x0800CB39);
      goto under_inverted;
    }
  }

  {
#ifdef MATCHING
    register s32 posY asm("r0");
#else
    s32 posY;
#endif
    if (!inverted) {
      TIME(0x0800CA28, 0x0800CA2C, 0x0800CA2F);
      TIME(0x0800CA2E, 0x0800CA3C, 0x0800CA51, sAt, IW);
      posY = s->hitboxes[0].top + y - player->bottom;
    } else {
      TIME(0x0800CA28, 0x0800CA2C, 0x0800CA3F);
      TIME(0x0800CA3E, 0x0800CA4E, 0x0800CA51, sAt, IW);
      posY = s->hitboxes[0].bottom + y + player->bottom;
    }
    posY <<= 8;
#ifdef MATCHING
    p->y = *(u8 *)&p->y + posY;
#else
    p->y = (p->y & 0xFF) + posY;
#endif
  }

#ifdef MATCHING
  asm("" : "+m"(p->y));
  {
    register struct StageCamera *cam asm("r3") = &gStageCamera;
    s32 limit = cam->minY << 8;
    if (p->y < limit) {
      p->y = limit;
      return FALSE;
    }
  }
  {
    register struct StageCamera *cam asm("r2") = &gStageCamera;
    s32 limit = cam->maxY << 8;
    if (p->y >= limit) {
      p->y = limit;
      return FALSE;
    }
  }
#else
  TIME(0x0800CA50, 0x0800CA64, p->y < gStageCamera.minY << 8 ? 0x0800CA67 : 0x0800CA71, IW, IW, IW, IW);
  if (p->y < gStageCamera.minY << 8) {
    TIME(0x0800CA66, 0x0800CA68, 0x0800CBA9, IW);
    p->y = gStageCamera.minY << 8;
    TIME(0x0800CBA8, 0x0800CBB8, BACK);
    return FALSE;
  }
  TIME(0x0800CA70, 0x0800CA7A, p->y >= gStageCamera.maxY << 8 ? 0x0800CA67 : 0x0800CA7D, IW);
  if (p->y >= gStageCamera.maxY << 8) {
    TIME(0x0800CA66, 0x0800CA68, 0x0800CBA9, IW);
    p->y = gStageCamera.maxY << 8;
    TIME(0x0800CBA8, 0x0800CBB8, BACK);
    return FALSE;
  }
#endif

  TIME(0x0800CA7C, 0x0800CA82, p->speedAirY < 0 ? 0x0800CA85 : 0x0800CA87, IW);
  if (p->speedAirY < 0) {
    TIME(0x0800CA84, 0x0800CA84, 0x0800CBA9);
    TIME(0x0800CBA8, 0x0800CBB8, BACK);
    return FALSE;
  }

  TIME(0x0800CA86, 0x0800CA9C, (p->moveState & 2) ? 0x0800CAAD : 0x0800CA9F, IW, IW, IW, IW, IW, IW);
  player->top = -p->unkF;
  player->bottom = p->unkF;
#ifdef MATCHING
  {
    register s32 zero asm("r0") = 0;
    p->speedAirY = zero;
  }
#else
  p->speedAirY = 0;
#endif

#ifndef MATCHING
  if (!(p->moveState & 2)) TIME(0x0800CA9E, 0x0800CAA8, ((p->unk14 + 0x20) & 0x40) ? 0x0800CAAB : 0x0800CAAD, IW);
#endif
  if (!(p->moveState & 2) && ((p->unk14 + 0x20) & 0x40)) {
    TIME(0x0800CAAA, 0x0800CAAA, 0x0800CAAD, IW);
    p->speedGroundX = 0;
  }

  TIME(0x0800CAAC, 0x0800CACA, p->character == 2 ? 0x0800CACD : 0x0800CADD, IW, IW, IW, IW, IW, IW);
  p->moveState |= SOLID_ON_TOP;
  *result |= SOLID_ON_TOP;

#ifndef MATCHING
  if (p->character == 2) {
    if ((s8)p->unk3D == 1) TIME(0x0800CACC, 0x0800CAD6, 0x0800CB01, IW);
    else TIME(0x0800CACC, 0x0800CADA, (s8)p->unk3D == 3 ? 0x0800CB01 : 0x0800CADD, IW);
  }
  if (p->character != 2 || ((s8)p->unk3D != 1 && (s8)p->unk3D != 3)) {
    TIME(0x0800CADC, 0x0800CADE, p->character == 3 ? 0x0800CAE1 : 0x0800CAF9);
    if (p->character == 3) {
      TIME(0x0800CAE0, 0x0800CAE8, (p->moveState & 0x04000000) ? 0x0800CAEB : 0x0800CAF9);
      if (p->moveState & 0x04000000) TIME(0x0800CAEA, 0x0800CAF6, (s8)p->unk3E != 0 ? 0x0800CB01 : 0x0800CAF9, IW);
    }
  }
#endif
  // Knuckles gliding or climbing, and Amy in her hammer jump, stay in the air
  if (p->character == 2 && ((s8)p->unk3D == 1 || (s8)p->unk3D == 3)) {
  } else if (p->character != 3 || !(p->moveState & 0x04000000) || (s8)p->unk3E == 0) {
    TIME(0x0800CAF8, 0x0800CAFE, 0x0800CB01, IW);
    p->moveState &= ~2;
  }

  TIME(0x0800CB00, 0x0800CB08, stoodOn ? 0x0800CB9B : 0x0800CB0B, IW);
  p->unk28 = (u32)s;

  if (stoodOn == 0) {
    TIME(0x0800CB0A, 0x0800CB10, p->character == 2 ? 0x0800CB13 : 0x0800CB25, IW);
#ifndef MATCHING
    if (p->character == 2) {
      if ((s8)p->unk3D == 1) TIME(0x0800CB12, 0x0800CB1E, 0x0800CB2F, IW);
      else TIME(0x0800CB12, 0x0800CB22, (s8)p->unk3D == 3 ? 0x0800CB2F : 0x0800CB25, IW);
    }
#endif
    if (p->character != 2 || ((s8)p->unk3D != 1 && (s8)p->unk3D != 3)) {
      TIME(0x0800CB24, 0x0800CB28, 0x08042815);
#ifndef MATCHING
      // (what PlayerLand saves of this function's r5 and r6)
      gba_stack_store(-12, playerTop, 4);
      gba_stack_store(-8, objectTop, 4);
#endif
      PlayerLand(p);
      TIME(0x0800CB2A, 0x0800CB2C, 0x0800CB2F, IW, IW);
      p->speedGroundX = p->speedAirX;
    }
    TIME(0x0800CB2E, 0x0800CB32, 0x0800CB9B, IW);
    p->unk14 = 0;
  }
  TIME(0x0800CB9A, 0x0800CB9C, 0x0800CBAB);
  TIME(0x0800CBAA, 0x0800CBB8, BACK);
  return TRUE;

under_inverted : {
  s32 posY = (s->hitboxes[0].top + y + player->top) << 8;
  TIME(0x0800CB38, 0x0800CB4A, 0x0800CB4D, sAt, IW);
  p->y = (p->y & ~wholePixels) + posY;
}

under:
#ifdef MATCHING
  {
    register struct StageCamera *cam asm("r1") = &gStageCamera;
    s32 limit = cam->minY << 8;
    if (p->y < limit) {
      p->y = limit;
      return FALSE;
    }
  }
  {
    register struct StageCamera *cam asm("r3") = &gStageCamera;
    s32 limit = cam->maxY << 8;
    if (p->y >= limit) {
      p->y = limit;
      return FALSE;
    }
  }
#else
  TIME(0x0800CB4C, 0x0800CB58, p->y < gStageCamera.minY << 8 ? 0x0800CB5B : 0x0800CB5D, IW, IW);
  if (p->y < gStageCamera.minY << 8) {
    TIME(0x0800CB5A, 0x0800CB5A, 0x0800CA67);
    TIME(0x0800CA66, 0x0800CA68, 0x0800CBA9, IW);
    p->y = gStageCamera.minY << 8;
    TIME(0x0800CBA8, 0x0800CBB8, BACK);
    return FALSE;
  }
  TIME(0x0800CB5C, 0x0800CB66, p->y >= gStageCamera.maxY << 8 ? 0x0800CB69 : 0x0800CB6B, IW);
  if (p->y >= gStageCamera.maxY << 8) {
    TIME(0x0800CB68, 0x0800CB68, 0x0800CA67);
    TIME(0x0800CA66, 0x0800CA68, 0x0800CBA9, IW);
    p->y = gStageCamera.maxY << 8;
    TIME(0x0800CBA8, 0x0800CBB8, BACK);
    return FALSE;
  }
#endif

  TIME(0x0800CB6A, 0x0800CB7C, p->speedAirY > 0 ? 0x0800CBA9 : 0x0800CB7F, IW, IW, IW);
  *result |= SOLID_UNDER;

  if (p->speedAirY <= 0) {
    TIME(0x0800CB7E, 0x0800CB8A, (p->moveState & 2) ? 0x0800CB9B : 0x0800CB8D, IW, IW);
    p->speedAirY = 0;
#ifndef MATCHING
    if (!(p->moveState & 2)) TIME(0x0800CB8C, 0x0800CB96, ((p->unk14 + 0x20) & 0x40) ? 0x0800CB99 : 0x0800CB9B, IW);
#endif
    if (!(p->moveState & 2) && ((p->unk14 + 0x20) & 0x40)) {
      TIME(0x0800CB98, 0x0800CB98, 0x0800CB9B, IW);
      p->speedGroundX = 0;
    }
    TIME(0x0800CB9A, 0x0800CB9C, 0x0800CBAB);
    TIME(0x0800CBAA, 0x0800CBB8, BACK);
    return TRUE;
  }

  TIME(0x0800CBA8, 0x0800CBB8, BACK);
  return FALSE;
}

/** sub_800CBBC, 0x0800CBBC: a player whose box meets a solid object's put beside it, on the side of its middle
 *  they're on, or on the other side when a wall of the stage is in the way. Moving into it they stop, and on the
 *  ground, walking into it, they push it: stopped, facing it, as tall as when they stand. It says whether the
 *  object holds them. Nothing happens to a player on a wall. */
bool32 sub_800CBBC(struct Sprite *s, s32 x, s32 y, struct Box *player, u32 unused, struct StagePlayer *p,
                   u32 *result) {
  s32 left = s->hitboxes[0].left;
  s32 right = s->hitboxes[0].right;
  s32 middleX = x + ((left + right) >> 1);
  s32 at;
#ifndef MATCHING
  u32 sAt = (u32)s;
#endif

  TIME(0x0800CBBC, 0x0800CC00, ((((p->unk14 + 0x20) & 0xC0) >> 6) & 1) ? 0x0800CC03 : 0x0800CC05, sAt, sAt, IW);
  if ((((p->unk14 + 0x20) & 0xC0) >> 6) & 1) {
    TIME(0x0800CC02, 0x0800CC02, 0x0800CE21);
    TIME(0x0800CE20, 0x0800CE30, BACK);
    return FALSE;
  }

#ifndef MATCHING
  // the original's test of whether the boxes meet, a side at a time: across, then down
  {
    s32 left0 = x + s->hitboxes[0].left, left1 = (p->x >> 8) + player->left;
    s32 right0 = left0 + (s->hitboxes[0].right - s->hitboxes[0].left), right1 = left1 + (player->right - player->left);
    s32 top0 = y + s->hitboxes[0].top, top1 = (p->y >> 8) + player->top;
    s32 bottom0 = top0 + (s->hitboxes[0].bottom - s->hitboxes[0].top), bottom1 = top1 + (player->bottom - player->top);
    // whether it goes on to test the player's far side against the object's near one
    bool32 beyond = left0 > left1;
    bool32 meets = TRUE;

    TIME(0x0800CC04, 0x0800CC18, beyond ? 0x0800CC2B : 0x0800CC1B, IW, IW);
    if (!beyond) {
      TIME(0x0800CC1A, 0x0800CC22, right0 >= left1 ? 0x0800CC3B : 0x0800CC25);
      if (right0 < left1) {
        beyond = left0 >= left1;
        TIME(0x0800CC24, 0x0800CC26, beyond ? 0x0800CC2B : 0x0800CC29);
        if (!beyond) {
          TIME(0x0800CC28, 0x0800CC28, 0x0800CE21);
          meets = FALSE;
        }
      }
    }
    if (beyond) {
      TIME(0x0800CC2A, 0x0800CC36, right1 >= left0 ? 0x0800CC3B : 0x0800CC39, IW);
      if (right1 < left0) {
        TIME(0x0800CC38, 0x0800CC38, 0x0800CE21);
        meets = FALSE;
      }
    }

    if (meets) {
      beyond = top0 > top1;
      TIME(0x0800CC3A, 0x0800CC5A, beyond ? 0x0800CC77 : 0x0800CC5D, sAt, IW, IW);
      if (!beyond) {
        TIME(0x0800CC5C, 0x0800CC6E, bottom0 >= top1 ? 0x0800CC87 : 0x0800CC71, sAt);
        if (bottom0 < top1) {
          beyond = top0 >= top1;
          TIME(0x0800CC70, 0x0800CC72, beyond ? 0x0800CC77 : 0x0800CC75);
          if (!beyond) {
            TIME(0x0800CC74, 0x0800CC74, 0x0800CE21);
            meets = FALSE;
          }
        }
      }
      if (beyond) {
        TIME(0x0800CC76, 0x0800CC82, bottom1 >= top0 ? 0x0800CC87 : 0x0800CC85, IW);
        if (bottom1 < top0) {
          TIME(0x0800CC84, 0x0800CC84, 0x0800CE21);
          meets = FALSE;
        }
      }
    }
    // where they don't meet it goes back here, so the two ifs below only give back, as the stack's copy reads the
    // player's place again after the second (tools/gba/stack.mjs, fieldRead)
    if (!meets) TIME(0x0800CE20, 0x0800CE30, BACK);
  }
#endif

  if (!BOXES_MEET_X(x, s->hitboxes[0], p->x >> 8, *player)) {
    return FALSE;
  }

  if (!BOXES_MEET_Y(y, s->hitboxes[0], p->y >> 8, *player)) {
    return FALSE;
  }

  if ((p->x >> 8) <= middleX) {
    TIME(0x0800CC86, 0x0800CC8E, 0x0800CC91);
    TIME(0x0800CC90, 0x0800CCBC, 0x0803FA41, sAt, IW, IW);
    at = x + s->hitboxes[0].left - player->right;
    if (PlayerSensorCast(at, p->y >> 8, p->unk27, -8, NULL, CODE(GetTileWidthAndRotation)) >= 0) {
      TIME(0x0800CCBE, 0x0800CCC0, 0x0800CCC3);
      TIME(0x0800CCC2, 0x0800CCC4, 0x0800CCE3);
      p->x = at << 8;
    } else {
      TIME(0x0800CCBE, 0x0800CCC0, 0x0800CCCD);
      TIME(0x0800CCCC, 0x0800CCE0, 0x0800CCE3, sAt, IW);
      p->x = (x + s->hitboxes[0].right - player->left + 1) << 8;
    }

    TIME(0x0800CCE2, 0x0800CCEA, p->speedAirX < 0 ? 0x0800CCED : 0x0800CCEF, IW, IW);
    if (p->speedAirX < 0) {
      TIME(0x0800CCEC, 0x0800CCEC, 0x0800CE21);
      TIME(0x0800CE20, 0x0800CE30, BACK);
      return FALSE;
    }

    TIME(0x0800CCEE, 0x0800CD02, (p->moveState & 2) ? 0x0800CDD1 : 0x0800CD05, IW, IW, IW);
    *result |= SOLID_AT_LEFT;

#ifndef MATCHING
    if (!(p->moveState & 2)) TIME(0x0800CD04, 0x0800CD0E, (s8)p->unk3E != 0 ? 0x0800CDD1 : 0x0800CD11, IW);
#endif
    // in the air, or on something, they only stop
    if ((p->moveState & 2) || (s8)p->unk3E != 0) {
      TIME(0x0800CDD0, 0x0800CDD6, 0x0800CE23, IW);
      p->speedAirX = 0;
      TIME(0x0800CE22, 0x0800CE30, BACK);
      return TRUE;
    }

    TIME(0x0800CD10, 0x0800CD16, p->speedAirX > 0 ? 0x0800CD19 : 0x0800CDD5, IW);
    if (p->speedAirX > 0) {
      TIME(0x0800CD18, 0x0800CD4C, 0x08045139, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
      p->moveState |= SOLID_PUSHED;
      *result |= SOLID_PUSHED;
      p->moveState &= ~4;
      *result &= ~4;
      p->moveState &= ~1;
      *result &= ~1;
      p->speedGroundX = 0;
      p->speedAirX = 0;
      PlayerSetHeight(p, 14);
      TIME(0x0800CD4E, 0x0800CD56, 0x0800CDD5, IW, IW);
      p->unkE = 6;
      p->unkF = 14;
    }
    TIME(0x0800CDD4, 0x0800CDD6, 0x0800CE23);
    TIME(0x0800CE22, 0x0800CE30, BACK);
    return TRUE;
  } else {
    TIME(0x0800CC86, 0x0800CC8E, 0x0800CD59);
    TIME(0x0800CD58, 0x0800CD82, 0x0803FA41, sAt, IW);
    at = x + s->hitboxes[0].right - player->left + 1;
    if (PlayerSensorCast(at, p->y >> 8, p->unk27, 8, NULL, CODE(GetTileWidthAndRotation)) >= 0) {
      TIME(0x0800CD84, 0x0800CD86, 0x0800CD89);
      TIME(0x0800CD88, 0x0800CD8A, 0x0800CDA5);
      p->x = at << 8;
    } else {
      TIME(0x0800CD84, 0x0800CD86, 0x0800CD91);
      TIME(0x0800CD90, 0x0800CDA2, 0x0800CDA5, sAt, IW);
      p->x = (x + s->hitboxes[0].left - player->right) << 8;
    }

    TIME(0x0800CDA4, 0x0800CDAC, p->speedAirX > 0 ? 0x0800CE21 : 0x0800CDAF, IW, IW);
    if (p->speedAirX <= 0) {
      TIME(0x0800CDAE, 0x0800CDC2, (p->moveState & 2) ? 0x0800CDD1 : 0x0800CDC5, IW, IW, IW);
      *result |= SOLID_AT_RIGHT;

#ifndef MATCHING
      if (!(p->moveState & 2)) TIME(0x0800CDC4, 0x0800CDCE, (s8)p->unk3E != 0 ? 0x0800CDD1 : 0x0800CDD9, IW);
#endif
      if ((p->moveState & 2) || (s8)p->unk3E != 0) {
        TIME(0x0800CDD0, 0x0800CDD6, 0x0800CE23, IW);
        p->speedAirX = 0;
        TIME(0x0800CE22, 0x0800CE30, BACK);
        return TRUE;
      }

      TIME(0x0800CDD8, 0x0800CDDE, p->speedAirX < 0 ? 0x0800CDE1 : 0x0800CDD5, IW);
      if (p->speedAirX < 0) {
        TIME(0x0800CDE0, 0x0800CE14, 0x08045139, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
        p->moveState |= SOLID_PUSHED;
        *result |= SOLID_PUSHED;
        p->moveState &= ~4;
        *result &= ~4;
        p->moveState |= 1;
        *result |= 1;
        p->speedGroundX = 0;
        p->speedAirX = 0;
        PlayerSetHeight(p, 14);
        TIME(0x0800CE16, 0x0800CE1E, 0x0800CDD5, IW, IW);
        p->unkE = 6;
        p->unkF = 14;
      }
      TIME(0x0800CDD4, 0x0800CDD6, 0x0800CE23);
      TIME(0x0800CE22, 0x0800CE30, BACK);
      return TRUE;
    }
  }

  TIME(0x0800CE20, 0x0800CE30, BACK);
  return FALSE;
}

#ifndef MATCHING
// What a test of a solid object saves of its caller's registers under the caller's frame: r10, r5 and r6, which hold the
// object's place in one form or another
#define SOLID_SAVES(r10, r5, r6)       \
  (gba_stack_store(-24, (r10), 4),     \
   gba_stack_store(-16, (u32)(r5), 4), \
   gba_stack_store(-12, (u32)(r6), 4))
#endif

/** sub_80096B0, 0x080096B0: a solid object's sprite at a place against a player who is alive: stood on, when they
 *  come down on it, or else pushed out of its side, or else held under or over it. One who stood on it and no
 *  longer does is in the air again. It answers what the object says of the player. */
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p) {
  s8 body[4] = { -(p->unkE + 5), 1 - p->unkF, p->unkE + 5, p->unkF - 1 };
  s8 whole[4] = { -p->unkE, -p->unkF, +p->unkE, +p->unkF };
  u32 result = 0;
  bool32 inAir;
  bool32 stoodOn = FALSE;

  // the two boxes, each made on the stack and copied into place by the original's memcpy, a byte at a time as it
  // copies fewer than 16
  TIME(0x080096B0, 0x080096F8, 0x0809B2C5, IW, IW, IW, IW, IW, IW);
  TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305);
  TIME(0x0809B304, 0x0809B31C, 0x0809B311, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B31F, IW, IW);
  TIME(0x0809B31E, 0x0809B320, BACK);
  TIME(0x080096FA, 0x0800971A, 0x0809B2C5, IW, IW, IW, IW, IW, IW);
  TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305);
  TIME(0x0809B304, 0x0809B31C, 0x0809B311, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B31F, IW, IW);
  TIME(0x0809B31E, 0x0809B320, BACK);

  TIME(0x0800971C, 0x0800972A, s->hitboxes[0].index == -1 ? 0x08009737 : 0x0800972D, (u32)s);
#ifndef MATCHING
  if (s->hitboxes[0].index != -1) TIME(0x0800972C, 0x08009734, (p->moveState & 0x80) ? 0x08009737 : 0x0800973B, IW);
#endif
  if (s->hitboxes[0].index == -1 || (p->moveState & 0x80)) {
    TIME(0x08009736, 0x08009738, 0x080097D5);
    TIME(0x080097D4, 0x080097E2, BACK);
    return result;
  }

  TIME(0x0800973A, 0x08009746, (p->moveState & SOLID_ON_TOP) ? 0x08009749 : 0x0800975D);
  inAir = p->moveState & 2;
#ifndef MATCHING
  if (p->moveState & SOLID_ON_TOP) TIME(0x08009748, 0x0800974C, p->unk28 == (u32)s ? 0x0800974F : 0x0800975D, IW);
#endif
  if ((p->moveState & SOLID_ON_TOP) && p->unk28 == (u32)s) {
    TIME(0x0800974E, 0x0800975A, 0x0800975D, IW);
    p->moveState &= ~SOLID_ON_TOP;
    inAir |= 2;
    stoodOn = TRUE;
  }

  // each call's run before it, and after it the test of what it answered: on to the next when it doesn't hold them
  TIME(0x0800975C, 0x08009768, inAir ? 0x0800976B : 0x08009783);
#ifndef MATCHING
  if (inAir) TIME(0x0800976A, 0x0800977C, 0x0800C935);
  SOLID_SAVES((u16)y, y << 16, x << 16);
#endif
  if (!inAir || !sub_800C934(s, x, y, (struct Box *)whole, stoodOn, p, &result)) {
#ifndef MATCHING
    if (inAir) TIME(0x0800977E, 0x08009780, 0x08009783);
#endif
    TIME(0x08009782, 0x08009798, 0x0800CBBD);
#ifndef MATCHING
    SOLID_SAVES((u16)y, y, x);
#endif
    if (!sub_800CBBC(s, x, y, (struct Box *)body, stoodOn, p, &result)) {
      TIME(0x0800979A, 0x0800979C, 0x0800979F);
      TIME(0x0800979E, 0x080097B0, 0x0800C935);
#ifndef MATCHING
      SOLID_SAVES((u16)y, y, x);
#endif
      if (!sub_800C934(s, x, y, (struct Box *)whole, stoodOn, p, &result)) {
        TIME(0x080097B2, 0x080097B4, 0x080097B7);
        TIME(0x080097B6, 0x080097BA, stoodOn ? 0x080097BD : 0x080097D3);
#ifndef MATCHING
        if (stoodOn) TIME(0x080097BC, 0x080097C4, (p->moveState & SOLID_ON_TOP) ? 0x080097D3 : 0x080097C7, IW);
#endif
        if (stoodOn && !(p->moveState & SOLID_ON_TOP)) {
          TIME(0x080097C6, 0x080097D0, 0x080097D3, IW);
          p->moveState &= ~SOLID_PUSHED;
          p->moveState |= 2;
        }
      }
#ifndef MATCHING
      else {
        TIME(0x080097B2, 0x080097B4, 0x080097D3);
      }
#endif
    }
#ifndef MATCHING
    else {
      TIME(0x0800979A, 0x0800979C, 0x080097D3);
    }
#endif
  }
#ifndef MATCHING
  else {
    TIME(0x0800977E, 0x08009780, 0x080097D3);
  }
#endif

  TIME(0x080097D2, 0x080097E2, BACK);
  return result;
}

// Amy's hammer at its swing, as her character state numbers it
#define CHARACTER_AMY 3
#define AMY_HAMMER_FIRST 87
#define AMY_HAMMER_LAST 90

/** Coll_AmyHammer_Spring, 0x0800A768: whether Amy, swinging her hammer, hits a spring's sprite at a place with the
 *  hammer's box. */
u32 Coll_AmyHammer_Spring(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p) {
  bool32 hit = FALSE;

#ifndef MATCHING
  TIME(0x0800A768, 0x0800A78A, p->character != CHARACTER_AMY ? 0x0800A843u : 0x0800A78Du, IW);
  if (p->character == CHARACTER_AMY) {
    int swings = (u8)(p->unk40 - AMY_HAMMER_FIRST) <= AMY_HAMMER_LAST - AMY_HAMMER_FIRST;

    TIME(0x0800A78C, 0x0800A79A, swings ? 0x0800A79Du : 0x0800A843u, IW);
    if (swings) {
      TIME(0x0800A79C, 0x0800A7AA, p->bodySprite->s.hitboxes[1].index == -1 ? 0x0800A843u : 0x0800A7ADu, IW, IW);
      if (p->bodySprite->s.hitboxes[1].index != -1)
        TIME_BOXES(0x0800A7AC, 0x20, 0x1E, 0x0800A843u, x, y, s->hitboxes[0], p->x >> 8, p->y >> 8,
                   p->bodySprite->s.hitboxes[1]);
    }
  }
#endif
  if (p->character == CHARACTER_AMY) {
    if (p->unk40 == AMY_HAMMER_FIRST || p->unk40 == AMY_HAMMER_FIRST + 1 || p->unk40 == AMY_HAMMER_FIRST + 2
        || p->unk40 == AMY_HAMMER_LAST) {
      if (p->bodySprite->s.hitboxes[1].index != -1) {
        if (BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, p->bodySprite->s.hitboxes[1])) {
          hit = TRUE;
          TIME(0x0800A83E, 0x0800A840, 0x0800A843u);
        }
      }
    }
  }

  TIME(0x0800A842, 0x0800A84C, BACK);
  return hit;
}

/** Coll_Player_Spring_Sideways, 0x0800A850: a spring that points sideways, its sprite at a place, against a player
 *  who is alive. In the air, one who comes down on it stands on it, as on a solid object, and one who meets its side
 *  stops beside it. Then a player whose body meets its side, moving into it or still, is against it, 0x20000 on its
 *  left and 0x40000 on its right, and one moving into it pushes it, 0x20, put beside it and facing it. It answers
 *  what the spring says of the player, with 2 while they're in the air. */
u32 Coll_Player_Spring_Sideways(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p) {
  s8 body[4] = { -(p->unkE + 5), 1 - p->unkF, p->unkE + 5, p->unkF - 1 };
  s8 whole[4] = { -(p->unkE + 0), 0 - p->unkF, p->unkE + 0, p->unkF + 0 };
  struct Box *wholeBox;
  u32 result = 0;
  bool32 stoodOn = FALSE;
#ifndef MATCHING
  // (for the console's time: where the original's last test of the body's box starts, and the sides of the boxes)
  u32 lastTest = 0x0800AAABu;
  s32 sl, sr, st, sb, l, r, t, b;
  int meet;
#endif

  // the two boxes, each made on the stack and copied into place by the original's memcpy, a byte at a time
  TIME(0x0800A850, 0x0800A898, 0x0809B2C5u, IW, IW, IW, IW, IW, IW);
  TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305u);
  TIME(0x0809B304, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B31Fu, IW, IW);
  TIME(0x0809B31E, 0x0809B320, BACK);
  TIME(0x0800A89A, 0x0800A8BA, 0x0809B2C5u, IW, IW, IW, IW, IW, IW);
  TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305u);
  TIME(0x0809B304, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B31Fu, IW, IW);
  TIME(0x0809B31E, 0x0809B320, BACK);
  TIME(0x0800A8BC, 0x0800A8CA, s->hitboxes[0].index == -1 ? 0x0800A8D7u : 0x0800A8CDu, IW);

  if (s->hitboxes[0].index == -1) {
    TIME(0x0800A8D6, 0x0800A8D8, 0x0800ABDBu);
    TIME(0x0800ABDA, 0x0800ABE8, BACK);
    return result;
  }

  TIME(0x0800A8CC, 0x0800A8D4, (p->moveState & 0x80) ? 0x0800A8D7u : 0x0800A8DBu, IW);
  if (p->moveState & 0x80) {
    TIME(0x0800A8D6, 0x0800A8D8, 0x0800ABDBu);
    TIME(0x0800ABDA, 0x0800ABE8, BACK);
    return result;
  }

  result = p->moveState & 2;
  wholeBox = (struct Box *)&whole[0];
  TIME(0x0800A8DA, 0x0800A8E8, (p->moveState & SOLID_ON_TOP) ? 0x0800A8EBu : 0x0800A901u);
#ifndef MATCHING
  if (p->moveState & SOLID_ON_TOP) TIME(0x0800A8EA, 0x0800A8EE, p->unk28 == (u32)s ? 0x0800A8F1u : 0x0800A901u, IW);
#endif
  if ((p->moveState & SOLID_ON_TOP) && p->unk28 == (u32)s) {
    p->moveState &= ~SOLID_ON_TOP;
    result |= 2;
    stoodOn = TRUE;
    TIME(0x0800A8F0, 0x0800A8FE, 0x0800A901u, IW);
  }

  TIME(0x0800A900, 0x0800A914, (result & 2) ? 0x0800A919u : 0x0800A917u);
#ifndef MATCHING
  if (!(result & 2)) TIME(0x0800A916, 0x0800A916, 0x0800AAABu);
  sl = x + s->hitboxes[0].left, sr = sl + (s->hitboxes[0].right - s->hitboxes[0].left);
  st = y + s->hitboxes[0].top, sb = st + (s->hitboxes[0].bottom - s->hitboxes[0].top);
#endif
  if (result & 2) {
#ifndef MATCHING
    // the whole box's test, across and then down
    l = (p->x >> 8) + whole[0], r = l + (whole[2] - whole[0]);
    t = (p->y >> 8) + whole[1], b = t + (whole[3] - whole[1]);
    TIME(0x0800A918, 0x0800A930, sl > l ? 0x0800A949u : 0x0800A933u, IW, IW, IW);
    if (sl <= l) {
      TIME(0x0800A932, 0x0800A942, sr >= l ? 0x0800A957u : 0x0800A945u, IW);
      meet = sr >= l ? 1 : sl < l ? 0 : 2;
      if (sr < l) TIME(0x0800A944, 0x0800A946, sl < l ? 0x0800A9BBu : 0x0800A949u);
    } else {
      meet = 2;
    }
    if (meet == 2) {
      TIME(0x0800A948, 0x0800A954, r < sl ? 0x0800A9BBu : 0x0800A957u, IW);
      meet = r >= sl;
    }
    if (meet) {
      TIME(0x0800A956, 0x0800A976, st > t ? 0x0800A98Fu : 0x0800A979u, IW, IW, IW);
      if (st <= t) {
        TIME(0x0800A978, 0x0800A988, sb >= t ? 0x0800A99Du : 0x0800A98Bu, IW);
        meet = sb >= t ? 1 : st < t ? 0 : 2;
        if (sb < t) TIME(0x0800A98A, 0x0800A98C, st < t ? 0x0800A9BBu : 0x0800A98Fu);
      } else {
        meet = 2;
      }
      if (meet == 2) {
        TIME(0x0800A98E, 0x0800A99A, b < st ? 0x0800A9BBu : 0x0800A99Du, IW);
        meet = b >= st;
      }
    }
    if (meet) TIME(0x0800A99C, 0x0800A9B2, 0x0800C935u);
#endif
    if (BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, *wholeBox)) {
      if (sub_800C934(s, x, y, (struct Box *)&whole, stoodOn, p, &result)) {
        TIME(0x0800A9B4, 0x0800A9B6, 0x0800A9B9u);
        TIME(0x0800A9B8, 0x0800A9B8, 0x0800ABD9u);
        TIME(0x0800ABD8, 0x0800ABD8, 0x0800ABDBu);
        TIME(0x0800ABDA, 0x0800ABE8, BACK);
        return result;
      }
      TIME(0x0800A9B4, 0x0800A9B6, 0x0800AAABu);
    } else {
#ifndef MATCHING
      // the body's box's test, whose first way out goes on into the last test's
      l = (p->x >> 8) + body[0], r = l + (body[2] - body[0]);
      t = (p->y >> 8) + body[1], b = t + (body[3] - body[1]);
      TIME(0x0800A9BA, 0x0800A9D4, sl > l ? 0x0800A9EDu : 0x0800A9D7u, IW, IW);
      if (sl <= l) {
        TIME(0x0800A9D6, 0x0800A9E6, sr >= l ? 0x0800A9FDu : 0x0800A9E9u, IW);
        meet = sr >= l ? 1 : sl < l ? 0 : 2;
        if (sr < l) TIME(0x0800A9E8, 0x0800A9EA, sl < l ? 0x0800AACBu : 0x0800A9EDu);
        if (sr < l && sl < l) lastTest = 0x0800AACBu;
      } else {
        meet = 2;
      }
      if (meet == 2) {
        TIME(0x0800A9EC, 0x0800A9FA, r < sl ? 0x0800AAABu : 0x0800A9FDu, IW);
        meet = r >= sl;
      }
      if (meet) {
        TIME(0x0800A9FC, 0x0800AA1A, st > t ? 0x0800AA33u : 0x0800AA1Du, IW, IW, IW);
        if (st <= t) {
          TIME(0x0800AA1C, 0x0800AA2C, sb >= t ? 0x0800AA43u : 0x0800AA2Fu, IW);
          meet = sb >= t ? 1 : st < t ? 0 : 2;
          if (sb < t) TIME(0x0800AA2E, 0x0800AA30, st < t ? 0x0800AAABu : 0x0800AA33u);
        } else {
          meet = 2;
        }
        if (meet == 2) {
          TIME(0x0800AA32, 0x0800AA40, b < st ? 0x0800AAABu : 0x0800AA43u, IW);
          meet = b >= st;
        }
      }
      if (meet) TIME(0x0800AA42, 0x0800AA4C, (p->x >> 8) > x ? 0x0800AA79u : 0x0800AA4Fu, IW);
#endif
      if (BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, *(struct Box *)&body)) {
        if ((p->x >> 8) <= x) {
          TIME(0x0800AA4E, 0x0800AA54, p->speedAirX < 0 ? 0x0800AAABu : 0x0800AA57u, IW);
          if (p->speedAirX >= 0) {
            p->speedAirX = 0;
            p->x = (x + s->hitboxes[0].left - body[2]) << 8;
            result |= SOLID_AT_LEFT;
            TIME(0x0800AA56, 0x0800AA76, 0x0800AAA7u, IW, IW, IW, IW);
            TIME(0x0800AAA6, 0x0800AAA8, 0x0800AAABu);
          }
        } else {
          TIME(0x0800AA78, 0x0800AA7E, p->speedAirX > 0 ? 0x0800AAABu : 0x0800AA81u, IW);
          if (p->speedAirX <= 0) {
            p->speedAirX = 0;
            p->x = ((x + s->hitboxes[0].right - body[0]) + 1) << 8;
            result |= SOLID_AT_RIGHT;
            TIME(0x0800AA80, 0x0800AAA8, 0x0800AAABu, IW, IW, IW, IW);
          }
        }
      }
    }
  }

#ifndef MATCHING
  // the body's box's last test: across, its first way in from the test before it, and then down
  l = (p->x >> 8) + body[0], r = l + (body[2] - body[0]);
  t = (p->y >> 8) + body[1], b = t + (body[3] - body[1]);
  if (lastTest == 0x0800AAABu) {
    TIME(0x0800AAAA, 0x0800AAC8, sl > l ? 0x0800AAF9u : 0x0800AACBu, IW, IW, IW);
    meet = sl > l ? 2 : 3;
  } else {
    meet = 3;
  }
  if (meet == 3) {
    TIME(0x0800AACA, 0x0800AAF2, sr >= l ? 0x0800AB15u : 0x0800AAF5u, IW, IW, IW);
    meet = sr >= l ? 1 : sl < l ? 0 : 2;
    if (sr < l) TIME(0x0800AAF4, 0x0800AAF6, sl < l ? 0x0800ABD9u : 0x0800AAF9u);
  }
  if (meet == 2) {
    TIME(0x0800AAF8, 0x0800AB12, r < sl ? 0x0800ABD9u : 0x0800AB15u, IW, IW);
    meet = r >= sl;
  }
  if (meet) {
    TIME(0x0800AB14, 0x0800AB34, st > t ? 0x0800AB4Du : 0x0800AB37u, IW, IW, IW);
    if (st <= t) {
      TIME(0x0800AB36, 0x0800AB46, sb >= t ? 0x0800AB5Du : 0x0800AB49u, IW);
      meet = sb >= t ? 1 : st < t ? 0 : 2;
      if (sb < t) TIME(0x0800AB48, 0x0800AB4A, st < t ? 0x0800ABD9u : 0x0800AB4Du);
    } else {
      meet = 2;
    }
    if (meet == 2) {
      TIME(0x0800AB4C, 0x0800AB5A, b < st ? 0x0800ABD9u : 0x0800AB5Du, IW);
      meet = b >= st;
    }
  }
  if (meet) TIME(0x0800AB5C, 0x0800AB66, (p->x >> 8) > x ? 0x0800AB9Du : 0x0800AB69u);
#endif
  if (BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, *(struct Box *)&body)) {
    if ((p->x >> 8) <= x) {
      TIME(0x0800AB68, 0x0800AB6E, p->speedAirX < 0 ? 0x0800ABD9u : 0x0800AB71u, IW);
      if (p->speedAirX >= 0) {
        result |= SOLID_AT_LEFT;
        TIME(0x0800AB70, 0x0800AB7C, p->speedAirX > 0 ? 0x0800AB7Fu : 0x0800ABD9u);

        if (p->speedAirX > 0) {
          result |= SOLID_PUSHED;
          result &= ~1;
          p->x = (x + s->hitboxes[0].left - body[2]) << 8;
          TIME(0x0800AB7E, 0x0800AB9A, 0x0800ABD5u, IW, IW);
          TIME(0x0800ABD4, 0x0800ABD6, 0x0800ABD9u, IW);
        }
      }
    } else {
      TIME(0x0800AB9C, 0x0800ABA2, p->speedAirX > 0 ? 0x0800ABD9u : 0x0800ABA5u, IW);
      if (p->speedAirX <= 0) {
        result |= SOLID_AT_RIGHT;
        TIME(0x0800ABA4, 0x0800ABB0, p->speedAirX < 0 ? 0x0800ABB3u : 0x0800ABD9u);

        if (p->speedAirX < 0) {
          result |= SOLID_PUSHED;
          result |= 1;
          p->x = ((x + s->hitboxes[0].right - body[0]) + 1) << 8;
          TIME(0x0800ABB2, 0x0800ABD6, 0x0800ABD9u, IW, IW, IW);
        }
      }
    }
  }

  TIME(0x0800ABD8, 0x0800ABD8, 0x0800ABDBu);
  TIME(0x0800ABDA, 0x0800ABE8, BACK);
  return result;
}

#ifndef MATCHING
// (for the console's time: Coll_Player_Itembox's way through, all but its call and what comes after it)
static void itembox_time(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p, const s8 *body, const s8 *whole) {
  static const struct TimeWay ways[] = {
    { 0x0800AC80, 0x0800ACA0, 3, 0x0800ACA2, 0x0800ACB2, 1, 0x0800ACB4, 0x0800ACB6, 0, 0x0800ACB8, 0x0800ACC8, 1, 0,
      0x0800ACCA, 0x0800AD36 },
    { 0x0800ACCA, 0x0800ACEC, 3, 0x0800ACEE, 0x0800ACFE, 1, 0x0800AD00, 0x0800AD02, 0, 0x0800AD04, 0x0800AD14, 1, 0,
      0x0800AD16, 0x0800AD36 },
    { 0x0800AD40, 0x0800ADB4, 6, 0x0800ADB6, 0x0800ADC0, 0, 0x0800ADC2, 0x0800ADC4, 0x0800ADC6, 0x0800ADC8, 0x0800ADD6,
      1, 0x0800ADD8, 0x0800ADDA, 0x0800AEF8 },
    { 0x0800ADDA, 0x0800ADF6, 3, 0x0800ADF8, 0x0800AE04, 1, 0x0800AE06, 0x0800AE08, 0x0800AE0A, 0x0800AE0C, 0x0800AE18,
      1, 0, 0x0800AE1A, 0x0800AEF8 },
    { 0x0800AEF8, 0x0800AF12, 2, 0x0800AF14, 0x0800AF20, 1, 0x0800AF22, 0x0800AF24, 0, 0x0800AF26, 0x0800AF34, 1, 0,
      0x0800AF36, 0x0800AFCA },
    { 0x0800AF36, 0x0800AF50, 3, 0x0800AF52, 0x0800AF5E, 1, 0x0800AF60, 0x0800AF62, 0, 0x0800AF64, 0x0800AF72, 1, 0,
      0x0800AF74, 0x0800AFCA },
  };
  const s8 *box = (const s8 *)&s->hitboxes[0].left, *attack = (const s8 *)&p->bodySprite->s.hitboxes[1].left;
  s32 px = p->x >> 8, py = p->y >> 8;
  s32 middleX = x + ((s->hitboxes[0].left + s->hitboxes[0].right) >> 1);
  s32 middleY = y + ((s->hitboxes[0].top + s->hitboxes[0].bottom) >> 1);
  int none = s->hitboxes[0].index == -1, dead = (p->moveState & 0x80) != 0, air = (p->moveState & 2) != 0;
  int inverted = (gStageFlags & 0x80) != 0;
  s16 speedAirY = p->speedAirY;

  TIME(0x0800AC56, 0x0800AC64, none ? 0x0800AC67u : 0x0800AC69u, IW);
  if (none) {
    TIME(0x0800AC66, 0x0800AC66, 0x0800AE69u);
    TIME(0x0800AE68, 0x0800AE6A, 0x0800AFCDu);
    TIME(0x0800AFCC, 0x0800AFDA, BACK);
    return;
  }
  TIME(0x0800AC68, 0x0800AC72, dead ? 0x0800AC75u : 0x0800AC77u, IW);
  if (dead) {
    TIME(0x0800AC74, 0x0800AC74, 0x0800AE69u);
    TIME(0x0800AE68, 0x0800AE6A, 0x0800AFCDu);
    TIME(0x0800AFCC, 0x0800AFDA, BACK);
    return;
  }
  TIME(0x0800AC76, 0x0800AC7E, p->bodySprite->s.hitboxes[1].index == -1 ? 0x0800AD37u : 0x0800AC81u, IW, IW);
  if (p->bodySprite->s.hitboxes[1].index != -1
      && time_way(&ways[0], x + box[0], x + box[2], px + attack[0], px + attack[2])
      && time_way(&ways[1], y + box[1], y + box[3], py + attack[1], py + attack[3])) {
    TIME(0x0800AD16, 0x0800AD24, air ? 0x0800AD29u : 0x0800AD27u);
    if (!air) {
      TIME(0x0800AD26, 0x0800AD26, 0x0800AFCBu);
      goto end;
    }
    TIME(0x0800AD28, 0x0800AD30, speedAirY > 0 ? 0x0800AD33u : 0x0800AD37u, IW, IW);
    if (speedAirY > 0) {
      speedAirY = -speedAirY;
      TIME(0x0800AD32, 0x0800AD34, 0x0800AD37u, IW);
    }
  }
  TIME(0x0800AD36, 0x0800AD3C, air ? 0x0800AD41u : 0x0800AD3Fu);
  if (!air) {
    TIME(0x0800AD3E, 0x0800AD3E, 0x0800AFCBu);
    goto end;
  }
  if (time_way(&ways[2], x + box[0], x + box[2], px + whole[0], px + whole[2])
      && time_way(&ways[3], y + box[1], y + box[3], py + whole[1], py + whole[3])) {
    int above = inverted ? py >= middleY : py <= middleY;

    TIME(0x0800AE1A, 0x0800AE24, inverted ? 0x0800AE35u : 0x0800AE27u, IW);
    if (inverted) {
      TIME(0x0800AE34, 0x0800AE3A, above ? 0x0800AE3Du : 0x0800AE8Du);
    } else {
      TIME(0x0800AE26, 0x0800AE2C, above ? 0x0800AE3Du : 0x0800AE2Fu);
      if (!above) TIME(0x0800AE2E, 0x0800AE2E, 0x0800AE8Du);
    }
    if (above) {
      TIME(0x0800AE3C, 0x0800AE48, p->character == 1 ? 0x0800AE4Bu : 0x0800AE6Du, IW);
      if (p->character == 1) {
        TIME(0x0800AE4A, 0x0800AE56, (s8)p->unk3D != 0 ? 0x0800AE59u : 0x0800AE6Du, IW);
        if ((s8)p->unk3D != 0) {
          TIME(0x0800AE58, 0x0800AE66, 0x080096B1u);
          return;
        }
      }
      TIME(0x0800AE6C, 0x0800AE74, speedAirY >= 0 ? 0x0800AE79u : 0x0800AE77u, IW, IW);
      if (speedAirY < 0) {
        TIME(0x0800AE76, 0x0800AE76, 0x0800AFCBu);
      } else {
        TIME(0x0800AE78, 0x0800AE82, speedAirY > 0 ? 0x0800AE87u : 0x0800AE85u);
        if (speedAirY > 0) TIME(0x0800AE86, 0x0800AE8A, 0x0800AFCBu, IW);
        else TIME(0x0800AE84, 0x0800AE84, 0x0800AFCBu);
      }
    } else {
      TIME(0x0800AE8C, 0x0800AE92, speedAirY < 0 ? 0x0800AE97u : 0x0800AE95u, IW);
      if (speedAirY >= 0) {
        TIME(0x0800AE94, 0x0800AE94, 0x0800AFCBu);
      } else {
        TIME(0x0800AE96, 0x0800AEA2, inverted ? 0x0800AEC9u : 0x0800AEA5u, IW, IW);
        if (inverted) TIME(0x0800AEC8, 0x0800AEE6, 0x0800AEE9u, IW, IW, IW);
        else TIME(0x0800AEA4, 0x0800AEC2, 0x0800AEE9u, IW, IW, IW);
        TIME(0x0800AEE8, 0x0800AEF2, 0x0800AFCBu);
      }
    }
  } else if (time_way(&ways[4], x + box[0], x + box[2], px + body[0], px + body[2])
             && time_way(&ways[5], y + box[1], y + box[3], py + body[1], py + body[3])) {
    TIME(0x0800AF74, 0x0800AF7C, px > middleX ? 0x0800AFA3u : 0x0800AF7Fu);
    if (px <= middleX) {
      TIME(0x0800AF7E, 0x0800AF84, p->speedAirX > 0 ? 0x0800AF87u : 0x0800AFCBu, IW);
      if (p->speedAirX > 0) TIME(0x0800AF86, 0x0800AFA0, 0x0800AFC7u, IW, IW, IW);
    } else {
      TIME(0x0800AFA2, 0x0800AFA8, p->speedAirX < 0 ? 0x0800AFABu : 0x0800AFCBu, IW);
      if (p->speedAirX < 0) TIME(0x0800AFAA, 0x0800AFC4, 0x0800AFC7u, IW, IW, IW);
    }
    if (px <= middleX ? p->speedAirX > 0 : p->speedAirX < 0) TIME(0x0800AFC6, 0x0800AFC8, 0x0800AFCBu, IW);
  }
end:
  TIME(0x0800AFCA, 0x0800AFCA, 0x0800AFCDu);
  TIME(0x0800AFCC, 0x0800AFDA, BACK);
}
#endif

/** Coll_Player_Itembox, 0x0800ABEC: an item box's sprite at a place against a player who is alive. A player whose
 *  attack box touches it opens it, 0x20, bouncing back up if they were falling. In the air, one who comes down on
 *  it opens it too, 8, and bounces, though Tails flying stands on it instead; one who comes up under it stops
 *  there and knocks it, 0x10000; and one who meets its side stops beside it. */
u32 Coll_Player_Itembox(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p) {
  s8 body[4] = { -(p->unkE + 5), 1 - p->unkF, p->unkE + 5, p->unkF - 1 };
  s8 whole[4] = { -(p->unkE + 0), 0 - p->unkF, p->unkE + 0, p->unkF + 0 };
  struct Box *wholeBox = (struct Box *)&whole[0];
  u32 result;
  s32 middleX;

  TIME(0x0800ABEC, 0x0800AC32, 0x0809B2C5u, IW, IW, IW, IW, IW, IW);
  TIME_MEMCPY(IW, IW, 4);
  TIME(0x0800AC34, 0x0800AC54, 0x0809B2C5u, IW, IW, IW, IW, IW, IW);
  TIME_MEMCPY(IW, IW, 4);
#ifndef MATCHING
  itembox_time(s, x, y, p, body, whole);
#endif
  result = 0;
  if (s->hitboxes[0].index == -1) {
    return result;
  }

  if (p->moveState & 0x80) {
    return result;
  }

  if (p->bodySprite->s.hitboxes[1].index != -1) {
    if (BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, p->bodySprite->s.hitboxes[1])) {
      result |= 0x20;
      if (p->moveState & 2) {
        if (p->speedAirY > 0) {
          p->speedAirY = -p->speedAirY;
        }
      }
    }
  }

  if (p->moveState & 2) {
    middleX = x + ((s->hitboxes[0].left + s->hitboxes[0].right) >> 1);
    // the middle down is worked out after the middle across, in a block of its own, as the original's compiler kept it
    {
      s32 middleY = y + ((s->hitboxes[0].top + s->hitboxes[0].bottom) >> 1);

      if (BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, *wholeBox)) {
        if ((!(gStageFlags & 0x80) && (p->y >> 8) <= middleY) || ((gStageFlags & 0x80) && (p->y >> 8) >= middleY)) {
          if (p->character == 1 && (s8)p->unk3D != 0) {
            sub_80096B0(s, x, y, p);
            TIME(0x0800AE68, 0x0800AE6A, 0x0800AFCDu);
            TIME(0x0800AFCC, 0x0800AFDA, BACK);
            return 0;
          } else if (p->speedAirY >= 0) {
            result |= 8;

            if (p->speedAirY > 0) {
              p->speedAirY = -p->speedAirY;
            }
          }
        } else if (p->speedAirY < 0) {
          p->speedAirY = 0;

          if (!(gStageFlags & 0x80)) {
            p->y = p->y + ((((y + s->hitboxes[0].bottom) - whole[1]) << 8) - (0xFFFFFF00 & p->y));
          } else {
            p->y = p->y - ((((y + s->hitboxes[0].bottom) - whole[1]) << 8) - (0xFFFFFF00 & p->y));
          }

          result |= 0x10000;
        }
      } else if (BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, *(struct Box *)&body[0])) {
        if ((p->x >> 8) <= middleX) {
          if (p->speedAirX > 0) {
            p->speedAirX = 0;
            p->x = (x + s->hitboxes[0].left - body[2]) << 8;
          }
        } else {
          if (p->speedAirX < 0) {
            p->speedAirX = 0;
            p->x = ((x + s->hitboxes[0].right - body[0]) + 1) << 8;
          }
        }
      }
    }
  }

  return result;
}

/** Coll_Player_Gate, 0x0800AFDC: how the player meets a gate or a wall that breaks, its sprite at a place: nothing
 *  with no box or a dead player; with `hit` set, the gate hit, 8, when the player's attack box or body touches it,
 *  bouncing them back down if they were going down in the air; and otherwise pushed out of it as a solid object. */
u32 Coll_Player_Gate(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p, u32 hit) {
  u32 result = 0;
  s8 body[4] = { -((u8)p->unkE + 5), 1 - (u8)p->unkF, (u8)p->unkE + 5, (u8)p->unkF - 1 };

  // the box, made on the stack and copied into place by the original's memcpy, a byte at a time
  TIME(0x0800AFDC, 0x0800B022, 0x0809B2C5u, IW, IW, IW, IW, IW, IW);
  TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305u);
  TIME(0x0809B304, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B31Fu, IW, IW);
  TIME(0x0809B31E, 0x0809B320, BACK);
  TIME(0x0800B024, 0x0800B02C, s->hitboxes[0].index == -1 ? 0x0800B02Fu : 0x0800B031u, IW);
  if (s->hitboxes[0].index == -1) {
    TIME(0x0800B02E, 0x0800B02E, 0x0800B1A5u);
    TIME(0x0800B1A4, 0x0800B1A6, 0x0800B1C5u);
    TIME(0x0800B1C4, 0x0800B1D2, BACK);
    return result;
  }
  TIME(0x0800B030, 0x0800B03A, (p->moveState & 0x80) ? 0x0800B03Du : 0x0800B03Fu, IW);
  if (p->moveState & 0x80) {
    TIME(0x0800B03C, 0x0800B03C, 0x0800B1A5u);
    TIME(0x0800B1A4, 0x0800B1A6, 0x0800B1C5u);
    TIME(0x0800B1C4, 0x0800B1D2, BACK);
    return result;
  }

#ifndef MATCHING
  // the Rush boost's box breaks a wall too, without a bounce (collide.js gate)
  if (hit != 0 && sa_rush_box(s, x, y, p)) return 8;
#endif
  TIME(0x0800B03E, 0x0800B04C, hit != 0 ? 0x0800B051u : 0x0800B04Fu);
#ifndef MATCHING
  if (hit == 0) TIME(0x0800B04E, 0x0800B04E, 0x0800B1A9u);
  else TIME(0x0800B050, 0x0800B058, p->bodySprite->s.hitboxes[1].index != -1 ? 0x0800B05Du : 0x0800B05Bu, IW, IW);
  if (hit != 0 && p->bodySprite->s.hitboxes[1].index == -1) TIME(0x0800B05A, 0x0800B05A, 0x0800B1A9u);
#endif
  if (hit != 0 && p->bodySprite->s.hitboxes[1].index != -1) {
#ifndef MATCHING
    // the original's tests of the two boxes, across and then down, each its first side against the other's
    struct Box *attack = (struct Box *)&p->bodySprite->s.hitboxes[1].left;
    s32 sl = x + s->hitboxes[0].left, sr = sl + (s->hitboxes[0].right - s->hitboxes[0].left);
    s32 st = y + s->hitboxes[0].top, sb = st + (s->hitboxes[0].bottom - s->hitboxes[0].top);
    s32 l = (p->x >> 8) + attack->left, r = l + (attack->right - attack->left);
    s32 t = (p->y >> 8) + attack->top, b = t + (attack->bottom - attack->top);
    int meet;
    TIME(0x0800B05C, 0x0800B080, sl > l ? 0x0800B099u : 0x0800B083u, IW, IW, IW);
    if (sl <= l) {
      TIME(0x0800B082, 0x0800B092, sr >= l ? 0x0800B0B3u : 0x0800B095u, IW);
      meet = sr >= l ? 1 : sl < l ? 0 : 2;
      if (sr < l) TIME(0x0800B094, 0x0800B096, sl < l ? 0x0800B0FFu : 0x0800B099u);
    } else {
      meet = 2;
    }
    if (meet == 2) {
      TIME(0x0800B098, 0x0800B0B0, r < sl ? 0x0800B0FFu : 0x0800B0B3u, IW);
      meet = r >= sl;
    }
    if (meet) {
      TIME(0x0800B0B2, 0x0800B0D4, st > t ? 0x0800B0EDu : 0x0800B0D7u, IW, IW, IW);
      if (st <= t) {
        TIME(0x0800B0D6, 0x0800B0E6, sb >= t ? 0x0800B185u : 0x0800B0E9u, IW);
        meet = sb >= t ? 1 : st < t ? 0 : 2;
        if (sb < t) TIME(0x0800B0E8, 0x0800B0EA, st < t ? 0x0800B0FFu : 0x0800B0EDu);
      } else {
        meet = 2;
      }
      if (meet == 2) {
        TIME(0x0800B0EC, 0x0800B0FC, b >= st ? 0x0800B185u : 0x0800B0FFu, IW);
        meet = b >= st;
      }
    }
    if (!meet) {
      l = (p->x >> 8) + body[0], r = l + (body[2] - body[0]);
      t = (p->y >> 8) + body[1], b = t + (body[3] - body[1]);
      TIME(0x0800B0FE, 0x0800B118, sl > l ? 0x0800B131u : 0x0800B11Bu, IW, IW);
      if (sl <= l) {
        TIME(0x0800B11A, 0x0800B12A, sr >= l ? 0x0800B141u : 0x0800B12Du, IW);
        meet = sr >= l ? 1 : sl < l ? 0 : 2;
        if (sr < l) TIME(0x0800B12C, 0x0800B12E, sl < l ? 0x0800B1A9u : 0x0800B131u);
      } else {
        meet = 2;
      }
      if (meet == 2) {
        TIME(0x0800B130, 0x0800B13E, r < sl ? 0x0800B1A9u : 0x0800B141u, IW);
        meet = r >= sl;
      }
      if (meet) {
        TIME(0x0800B140, 0x0800B15C, st > t ? 0x0800B175u : 0x0800B15Fu, IW, IW, IW);
        if (st <= t) {
          TIME(0x0800B15E, 0x0800B16E, sb >= t ? 0x0800B185u : 0x0800B171u, IW);
          meet = sb >= t ? 1 : st < t ? 0 : 2;
          if (sb < t) TIME(0x0800B170, 0x0800B172, st < t ? 0x0800B1A9u : 0x0800B175u);
        } else {
          meet = 2;
        }
        if (meet == 2) {
          TIME(0x0800B174, 0x0800B182, b < st ? 0x0800B1A9u : 0x0800B185u, IW);
          meet = b >= st;
        }
      }
    }
#endif
    if (BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, p->bodySprite->s.hitboxes[1])
        || BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, *(struct Box *)body)) {
      result |= 8;
      TIME(0x0800B184, 0x0800B194, (p->moveState & 2) ? 0x0800B197u : 0x0800B1A5u);
#ifndef MATCHING
      if (p->moveState & 2) TIME(0x0800B196, 0x0800B19E, p->speedAirY > 0 ? 0x0800B1A1u : 0x0800B1A5u, IW, IW);
      if ((p->moveState & 2) && p->speedAirY > 0) TIME(0x0800B1A0, 0x0800B1A2, 0x0800B1A5u, IW);
#endif
      if ((p->moveState & 2) && p->speedAirY > 0) p->speedAirY = -p->speedAirY;
      TIME(0x0800B1A4, 0x0800B1A6, 0x0800B1C5u);
      TIME(0x0800B1C4, 0x0800B1D2, BACK);
      return result;
    }
  }

  TIME(0x0800B1A8, 0x0800B1C0, 0x0800CBBDu);
  sub_800CBBC(s, x, y, (struct Box *)body, 0, p, &result);
  TIME(0x0800B1C2, 0x0800B1D2, BACK);
  return result;
}

/** Coll_Player_SkatingStone, 0x0800B1D4: a skating stone at rest, its sprite at a place, against a player who is
 *  alive: as a solid object from above and below only, with no sides to push out of. An airborne player, or one
 *  who stood on it, is tested from above and below and then once more; one on the ground, once. One who stood on
 *  it and no longer does is in the air again, no longer pushing. */
u32 Coll_Player_SkatingStone(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p) {
  s8 body[4] = { -p->unkE, -p->unkF, +p->unkE, +p->unkF };
  u32 result = 0;
  bool32 inAir;
  bool32 stoodOn = FALSE;

  if (s->hitboxes[0].index == -1 || (p->moveState & 0x80)) {
    return result;
  }

  inAir = p->moveState & 2;
  if ((p->moveState & SOLID_ON_TOP) && p->unk28 == (u32)s) {
    p->moveState &= ~SOLID_ON_TOP;
    inAir |= 2;
    stoodOn = TRUE;
  }

  if (!inAir || !sub_800C934(s, x, y, (struct Box *)body, stoodOn, p, &result)) {
    if (!sub_800C934(s, x, y, (struct Box *)body, stoodOn, p, &result)) {
      if (stoodOn && !(p->moveState & SOLID_ON_TOP)) {
        p->moveState &= ~SOLID_PUSHED;
        p->moveState |= 2;
      }
    }
  }

  return result;
}

/** A box at a place in pixels against one at a place in 1/256 pixels, compared in 1/256 pixels: its sides. */
#define Q_BOX_LEFT(qx, box) ((qx) + ((box).left << 8))
#define Q_BOX_RIGHT(qx, box) (Q_BOX_LEFT(qx, box) + (((box).right - (box).left) << 8))
#define Q_BOX_TOP(qy, box) ((qy) + ((box).top << 8))
#define Q_BOX_BOTTOM(qy, box) (Q_BOX_TOP(qy, box) + (((box).bottom - (box).top) << 8))
/** Whether they meet: across, one's left side between the other's sides, and the same down. */
#define BOXES_MEET_Q(x0, y0, b0, qx1, qy1, b1)                                                                      \
  (((Q_BOX_LEFT((x0) << 8, b0) <= Q_BOX_LEFT(qx1, b1) && Q_BOX_RIGHT((x0) << 8, b0) >= Q_BOX_LEFT(qx1, b1))       \
    || (Q_BOX_LEFT((x0) << 8, b0) >= Q_BOX_LEFT(qx1, b1) && Q_BOX_RIGHT(qx1, b1) >= Q_BOX_LEFT((x0) << 8, b0)))   \
   && ((Q_BOX_TOP((y0) << 8, b0) <= Q_BOX_TOP(qy1, b1) && Q_BOX_BOTTOM((y0) << 8, b0) >= Q_BOX_TOP(qy1, b1))      \
       || (Q_BOX_TOP((y0) << 8, b0) >= Q_BOX_TOP(qy1, b1) && Q_BOX_BOTTOM(qy1, b1) >= Q_BOX_TOP((y0) << 8, b0))))

/** Coll_Player_PlatformCrumbling, 0x0800B2BC: a platform that crumbles, its sprite at a place, against a player who
 *  is alive. One whose box meets it, not rising, stands on it, 8: on its top, or under it with the stage upside down,
 *  their fall ended, and unless they stood on it already, landed. Knuckles gliding or climbing, and Amy in her hammer
 *  jump, stay in the air. One who stood on it and no longer does is in the air again. */
u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p) {
  s8 whole[4] = { -p->unkE, -p->unkF, +p->unkE, +p->unkF };
  u32 result = 0;
  bool32 stoodOn = FALSE;

  // the box made on the stack and copied into place by the original's memcpy, a byte at a time as it copies fewer
  // than 16
  TIME(0x0800B2BC, 0x0800B2F4, 0x0809B2C5u, IW, IW, IW, IW, IW, IW);
  TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305u);
  TIME(0x0809B304, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B31Fu, IW, IW);
  TIME(0x0809B31E, 0x0809B320, 0x0800B2F7u);

#ifndef MATCHING
  if (s->hitboxes[0].index == -1) {
    TIME(0x0800B2F6, 0x0800B304, 0x0800B311u, IW);
  } else {
    TIME(0x0800B2F6, 0x0800B30E, (p->moveState & 0x80) ? 0x0800B311u : 0x0800B315u, IW, IW);
  }
#endif
  if (s->hitboxes[0].index == -1 || (p->moveState & 0x80)) {
    TIME(0x0800B310, 0x0800B312, 0x0800B4E7u);
    TIME(0x0800B4E6, 0x0800B4F4, BACK);
    return result;
  }

#ifndef MATCHING
  if (!(p->moveState & SOLID_ON_TOP)) {
    TIME(0x0800B314, 0x0800B31A, 0x0800B32Fu);
  } else if (p->unk28 != (u32)s) {
    TIME(0x0800B314, 0x0800B320, 0x0800B32Fu, IW);
  }
#endif
  if ((p->moveState & SOLID_ON_TOP) && p->unk28 == (u32)s) {
    TIME(0x0800B314, 0x0800B32C, 0x0800B32Fu, IW, IW);
    p->moveState &= ~SOLID_ON_TOP;
    stoodOn = TRUE;
  }

#ifndef MATCHING
  {
    // the original's test of the two boxes in 256ths of a pixel, across and then down, each its first side against
    // the other's, and then whether the player isn't rising
    const struct Box *b = (const struct Box *)whole;
    s32 l0 = (x << 8) + (s->hitboxes[0].left << 8), r0 = l0 + ((s->hitboxes[0].right - s->hitboxes[0].left) << 8);
    s32 l1 = p->x + (b->left << 8), r1 = l1 + ((b->right - b->left) << 8);
    s32 t0 = (y << 8) + (s->hitboxes[0].top << 8), b0 = t0 + ((s->hitboxes[0].bottom - s->hitboxes[0].top) << 8);
    s32 t1 = p->y + (b->top << 8), b1 = t1 + ((b->bottom - b->top) << 8);
    int meet;
    TIME(0x0800B32E, 0x0800B34C, l0 > l1 ? 0x0800B369u : 0x0800B34Fu, IW, IW, IW);
    if (l0 <= l1) {
      TIME(0x0800B34E, 0x0800B360, r0 >= l1 ? 0x0800B37Du : 0x0800B363u, IW);
      meet = r0 >= l1 ? 1 : l0 < l1 ? 0 : 2;
      if (r0 < l1) TIME(0x0800B362, 0x0800B364, l0 >= l1 ? 0x0800B369u : 0x0800B367u);
      if (meet == 0) TIME(0x0800B366, 0x0800B366, 0x0800B4C9u);
    } else {
      meet = 2;
    }
    if (meet == 2) {
      TIME(0x0800B368, 0x0800B378, r1 >= l0 ? 0x0800B37Du : 0x0800B37Bu, IW);
      meet = r1 >= l0;
      if (!meet) TIME(0x0800B37A, 0x0800B37A, 0x0800B4C9u);
    }
    if (meet) {
      TIME(0x0800B37C, 0x0800B3A4, t0 > t1 ? 0x0800B3C1u : 0x0800B3A7u, IW, IW, IW);
      if (t0 <= t1) {
        TIME(0x0800B3A6, 0x0800B3B8, b0 >= t1 ? 0x0800B3D5u : 0x0800B3BBu, IW);
        meet = b0 >= t1 ? 1 : t0 < t1 ? 0 : 2;
        if (b0 < t1) TIME(0x0800B3BA, 0x0800B3BC, t0 >= t1 ? 0x0800B3C1u : 0x0800B3BFu);
        if (meet == 0) TIME(0x0800B3BE, 0x0800B3BE, 0x0800B4C9u);
      } else {
        meet = 2;
      }
      if (meet == 2) {
        TIME(0x0800B3C0, 0x0800B3D2, b1 < t0 ? 0x0800B4C9u : 0x0800B3D5u, IW);
        meet = b1 >= t0;
      }
    }
    if (meet) TIME(0x0800B3D4, 0x0800B3DA, p->speedAirY < 0 ? 0x0800B4C9u : 0x0800B3DDu, IW);
  }
#endif
  if (BOXES_MEET_Q(x, y, s->hitboxes[0], p->x, p->y, *(struct Box *)whole) && p->speedAirY >= 0) {
    // the player's new place down, in the register the original's compiler kept it in
#ifdef MATCHING
    register s32 placeY asm("r0");
#else
    s32 placeY;
#endif
    s32 wholePixels = 0xFFFFFF00;

    whole[1] = -p->unkF;
    whole[3] = +p->unkF;
    p->moveState |= SOLID_ON_TOP;
    result |= SOLID_ON_TOP;

    TIME(0x0800B3DC, 0x0800B402, p->character != 2 ? 0x0800B415u : 0x0800B405u, IW, IW, IW, IW, IW, IW);
#ifndef MATCHING
    if (p->character == 2) {
      TIME(0x0800B404, 0x0800B40E, (s8)p->unk3D == 1 ? 0x0800B43Bu : 0x0800B411u, IW);
      if ((s8)p->unk3D != 1) TIME(0x0800B410, 0x0800B412, (s8)p->unk3D == 3 ? 0x0800B43Bu : 0x0800B415u);
    }
    if (p->character != 2 || ((s8)p->unk3D != 1 && (s8)p->unk3D != 3)) {
      TIME(0x0800B414, 0x0800B416, p->character != 3 ? 0x0800B431u : 0x0800B419u);
      if (p->character == 3) {
        TIME(0x0800B418, 0x0800B420, !(p->moveState & 0x04000000) ? 0x0800B431u : 0x0800B423u);
        if (p->moveState & 0x04000000) TIME(0x0800B422, 0x0800B42E, (s8)p->unk3E != 0 ? 0x0800B43Bu : 0x0800B431u, IW);
      }
    }
#endif
    if ((p->character != 2 || ((s8)p->unk3D != 1 && (s8)p->unk3D != 3))
        && (p->character != 3 || !(p->moveState & 0x04000000) || (s8)p->unk3E == 0)) {
      TIME(0x0800B430, 0x0800B438, 0x0800B43Bu, IW, IW);
      p->moveState &= ~2;
    }

#ifndef MATCHING
    if (stoodOn) TIME(0x0800B43A, 0x0800B43E, 0x0800B46Bu);
#endif
    if (!stoodOn) {
      TIME(0x0800B43A, 0x0800B446, p->character != 2 ? 0x0800B45Bu : 0x0800B449u, IW);
#ifndef MATCHING
      if (p->character == 2) {
        TIME(0x0800B448, 0x0800B454, (s8)p->unk3D == 1 ? 0x0800B465u : 0x0800B457u, IW);
        if ((s8)p->unk3D != 1) TIME(0x0800B456, 0x0800B458, (s8)p->unk3D == 3 ? 0x0800B465u : 0x0800B45Bu);
      }
#endif
      if (p->character != 2 || ((s8)p->unk3D != 1 && (s8)p->unk3D != 3)) {
        TIME(0x0800B45A, 0x0800B45E, 0x08042815u);
        PlayerLand(p);
        p->speedGroundX = p->speedAirX;
        TIME(0x0800B460, 0x0800B462, 0x0800B465u, IW, IW);
      }
      p->unk14 = 0;
      TIME(0x0800B464, 0x0800B468, 0x0800B46Bu, IW, IW);
    }

    p->unk28 = (u32)s;
    p->speedAirY = 0;

    TIME(0x0800B46A, 0x0800B47C, (gStageFlags & 0x80) ? 0x0800B49Du : 0x0800B47Fu, IW, IW, IW);
    if (!(gStageFlags & 0x80)) {
      TIME(0x0800B47E, 0x0800B494, 0x0800B4B7u, IW, IW);
      placeY = (y + s->hitboxes[0].top - whole[3]) << 8;
    } else {
      TIME(0x0800B49C, 0x0800B4B4, 0x0800B4B7u, IW, IW);
      placeY = (y + s->hitboxes[0].bottom + whole[3]) << 8;
    }
    // the part of a pixel the player was at kept
    p->y = (p->y & ~wholePixels) + placeY;
    TIME(0x0800B4B6, 0x0800B4C0, 0x0800B4E5u, IW);
  } else if (stoodOn && !(p->moveState & SOLID_ON_TOP)) {
    TIME(0x0800B4C8, 0x0800B4E2, 0x0800B4E5u, IW, IW);
    p->moveState &= ~SOLID_PUSHED;
    p->moveState |= 2;
  }
#ifndef MATCHING
  else if (stoodOn) {
    TIME(0x0800B4C8, 0x0800B4D6, 0x0800B4E5u, IW);
  } else {
    TIME(0x0800B4C8, 0x0800B4CC, 0x0800B4E5u);
  }
#endif

  TIME(0x0800B4E4, 0x0800B4F4, BACK);
  return result;
}

/** sub_800C394, 0x0800C394: whether a player who is alive breaks a rock's sprite at a place: coming down on it rolled
 *  up in the air, with a box a little wider than their body, or touching it with their attack box when not in the
 *  air. A player coming down bounces back up. */
u32 sub_800C394(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p) {
  s8 body[4] = { -(p->unkE + 5), -(p->unkF + 1), p->unkE + 5, p->unkF + 1 };

  if (s->hitboxes[0].index == -1 || (p->moveState & 0x80)) {
    return FALSE;
  }

#ifndef MATCHING
  // the Rush boost's box breaks it too, without a bounce (collide.js breaks)
  if (sa_rush_box(s, x, y, p)) return TRUE;
#endif
  if (((p->moveState & 6) == 6 && p->speedAirY > 0
       && BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, *(struct Box *)&body[0]))
      || (p->bodySprite->s.hitboxes[1].index != -1
          && BOXES_MEET(x, y, s->hitboxes[0], p->x >> 8, p->y >> 8, p->bodySprite->s.hitboxes[1])
          && !(p->moveState & 6))) {
    if (p->speedAirY > 0) {
      p->speedAirY = -p->speedAirY;
    }
    return TRUE;
  }

  return FALSE;
}

/** A box around a point: how far each side is from it. */
struct CollisionBox {
  s8 left, top, right, bottom;
};

// a box's sides from the point it's around
#define BOX_LEFT(x, box) ((x) + (box)->left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box)->right - (box)->left))
#define BOX_TOP(y, box) ((y) + (box)->top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box)->bottom - (box)->top))
// whether two boxes touch: across, then down, each with either one first
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

// what the test answers when they touch
#define COLL_TOUCHING 0x80000

/** Coll_Player_Entity_RectIntersection, 0x0800A6A4: whether an object's sprite, with a box, touches the box given
 *  around a character who is alive. */
u32 Coll_Player_Entity_RectIntersection(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p,
                                        struct CollisionBox *box) {
  u32 result = 0;

#ifndef MATCHING
  if (s->hitboxes[0].index == -1) {
    TIME(0x0800A6A4, 0x0800A6C4, 0x0800A6D1u, IW);
  } else {
    TIME(0x0800A6A4, 0x0800A6CE, (p->moveState & 0x80) ? 0x0800A6D1u : 0x0800A6D5u, IW, IW);
  }
#endif
  if (s->hitboxes[0].index == -1 || (p->moveState & 0x80)) {
    TIME(0x0800A6D0, 0x0800A6D2, 0x0800A75Du);
    TIME(0x0800A75C, 0x0800A764, BACK);
    return result;
  }

#ifndef MATCHING
  {
    // the original's test of the two boxes, across and then down, each its first side against the other's, the
    // given box on the stack of the function that made it
    s32 l0 = sx + s->hitboxes[0].left, r0 = l0 + (s->hitboxes[0].right - s->hitboxes[0].left);
    s32 l1 = (p->x >> 8) + box->left, r1 = l1 + (box->right - box->left);
    s32 t0 = sy + s->hitboxes[0].top, b0 = t0 + (s->hitboxes[0].bottom - s->hitboxes[0].top);
    s32 t1 = (p->y >> 8) + box->top, b1 = t1 + (box->bottom - box->top);
    int meet;
    TIME(0x0800A6D4, 0x0800A6EE, l0 > l1 ? 0x0800A707u : 0x0800A6F1u, IW, IW, IW);
    if (l0 <= l1) {
      TIME(0x0800A6F0, 0x0800A700, r0 >= l1 ? 0x0800A713u : 0x0800A703u, IW);
      meet = r0 >= l1 ? 1 : l0 < l1 ? 0 : 2;
      if (r0 < l1) TIME(0x0800A702, 0x0800A704, l0 < l1 ? 0x0800A75Bu : 0x0800A707u);
    } else {
      meet = 2;
    }
    if (meet == 2) {
      TIME(0x0800A706, 0x0800A710, r1 < l0 ? 0x0800A75Bu : 0x0800A713u, IW);
      meet = r1 >= l0;
    }
    if (meet) {
      TIME(0x0800A712, 0x0800A730, t0 > t1 ? 0x0800A749u : 0x0800A733u, IW, IW, IW);
      if (t0 <= t1) {
        TIME(0x0800A732, 0x0800A742, b0 >= t1 ? 0x0800A755u : 0x0800A745u, IW);
        meet = b0 >= t1 ? 1 : t0 < t1 ? 0 : 2;
        if (b0 < t1) TIME(0x0800A744, 0x0800A746, t0 < t1 ? 0x0800A75Bu : 0x0800A749u);
      } else {
        meet = 2;
      }
      if (meet == 2) {
        TIME(0x0800A748, 0x0800A752, b1 < t0 ? 0x0800A75Bu : 0x0800A755u, IW);
        meet = b1 >= t0;
      }
    }
    if (!meet) TIME(0x0800A75A, 0x0800A764, BACK);
  }
#endif
  if (BOXES_TOUCH(sx, sy, (struct CollisionBox *)&s->hitboxes[0].left, p->x >> 8, p->y >> 8, box)) {
    result |= COLL_TOUCHING;
    TIME(0x0800A754, 0x0800A764, BACK);
  }

  return result;
}

/** Coll_Player_Entity_Intersection, 0x0800CE34: whether an object's sprite touches a character, by the box as wide
 *  and as high as they are now. */
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p) {
  s8 box[4] = { -p->unkE, -p->unkF, +p->unkE, +p->unkF };
  u32 result;

  // the box made on the stack and copied into place by the original's memcpy, a byte at a time as it copies fewer
  // than 16
  TIME(0x0800CE34, 0x0800CE6E, 0x0809B2C5u, IW, IW, IW, IW, IW, IW);
  TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305u);
  TIME(0x0809B304, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311u, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B31Fu, IW, IW);
  TIME(0x0809B31E, 0x0809B320, 0x0800CE71u);
  TIME(0x0800CE70, 0x0800CE86, 0x0800A6A5u);
  result = Coll_Player_Entity_RectIntersection(s, x, y, p, (struct CollisionBox *)&box);
  TIME(0x0800CE88, 0x0800CE94, BACK);
  return result;
}
