// The player on the ground: its height, the floor under it, its speed along the ground, its balance at a ledge, and the
// edges of the level, in C.
#include "stage_init.h"
#include "extra_hooks.h"
#include "time.h"
#include "time_told.h"

typedef s32 (*SensorFunc)(s32 pos, s32 other, u32 layer, u8 *outRotation);
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation, SensorFunc func);
s32 GetTileWidthAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);
void PlayerFloorCollisionUp(struct StagePlayer *p);
void PlayerFloorCollisionRight(struct StagePlayer *p);
void PlayerFloorCollisionLeft(struct StagePlayer *p);
void PlayerMoveLeft(struct StagePlayer *p);
void PlayerMoveRight(struct StagePlayer *p);
void PlayerBalanceOnPlatform(struct StagePlayer *p);

extern const s16 gSineTable[];
// by level: where the camera's region wraps, and how far the player and camera move back when it does
extern const s16 gUnknown_084A6E74[][2];
extern const s16 gUnknown_084A6EBC[][2];

/** PlayerClampToStageBounds, 0x08043E8C: where the camera's region wraps, moves the player and the camera back by a
 *  region; below the bottom of the level (or above the top, upside down) the player dies; and it stays within the edges,
 *  stopping where it meets them. */
void PlayerClampToStageBounds(struct StagePlayer *p) {
  struct StageCamera *cam = &gStageCamera;
  s32 x = p->x;
  s32 y = p->y;
  s32 wrapX, wrapY;

  TIME(0x08043E8C, 0x08043EAA, p->playerId != 0 ? 0x08043F69u : 0x08043EADu, IW, IW, IW);
  if (p->playerId == 0) {
    wrapX = gUnknown_084A6E74[gCurrentLevel][0];
    TIME(0x08043EAC, 0x08043EC4, wrapX < 0 ? 0x08043F0Bu : 0x08043EC7u, IW, ROM);
    if (wrapX >= 0) {
      TIME(0x08043EC6, 0x08043ECA, x < (wrapX << 8) ? 0x08043F0Bu : 0x08043ECDu);
      if (x >= (wrapX << 8)) {
        TIME(0x08043ECC, 0x08043ED2, cam->shiftX == 0 ? 0x08043F0Bu : 0x08043ED5u, IW);
        if (cam->shiftX != 0)
          TIME(0x08043ED4, 0x08043EDC, (cam->unk26 & 1) ? 0x08043F0Bu : 0x08043EDFu, IW);
      }
    }
    if (wrapX >= 0 && x >= wrapX << 8 && cam->shiftX != 0 && !(cam->unk26 & 1)) {
      s32 moveX = gUnknown_084A6EBC[gCurrentLevel][0];
      x += moveX << 8;
      TIME(0x08043EDE, 0x08043EF4, (s8)gUnknown_03005088 != 2 ? 0x08043EFFu : 0x08043EF7u, ROM, IW);
      if ((s8)gUnknown_03005088 == 2) {
        gStagePartner.x += moveX << 8;
        TIME(0x08043EF6, 0x08043EFC, 0x08043EFFu, IW, IW);
      }
      cam->x += moveX;
      cam->unk10 += moveX;
      TIME(0x08043EFE, 0x08043F08, 0x08043F0Bu, IW, IW, IW, IW);
    }

    wrapY = gUnknown_084A6E74[gCurrentLevel][1];
    TIME(0x08043F0A, 0x08043F1E, wrapY < 0 ? 0x08043F69u : 0x08043F21u, IW, ROM);
    if (wrapY >= 0) {
      TIME(0x08043F20, 0x08043F24, y < (wrapY << 8) ? 0x08043F69u : 0x08043F27u);
      if (y >= (wrapY << 8)) {
        TIME(0x08043F26, 0x08043F2C, cam->shiftY == 0 ? 0x08043F69u : 0x08043F2Fu, IW);
        if (cam->shiftY != 0)
          TIME(0x08043F2E, 0x08043F36, (cam->unk26 & 2) ? 0x08043F69u : 0x08043F39u, IW);
      }
    }
    if (wrapY >= 0 && y >= wrapY << 8 && cam->shiftY != 0 && !(cam->unk26 & 2)) {
      s32 moveY = gUnknown_084A6EBC[gCurrentLevel][1];
      s32 regions = moveY * 256;
      y += regions << 8;
      TIME(0x08043F38, 0x08043F52, (s8)gUnknown_03005088 != 2 ? 0x08043F5Du : 0x08043F55u, ROM, IW);
      if ((s8)gUnknown_03005088 == 2) {
        gStagePartner.y += regions << 8;
        TIME(0x08043F54, 0x08043F5A, 0x08043F5Du, IW, IW);
      }
      cam->y += regions;
      cam->unk12 += regions;
      TIME(0x08043F5C, 0x08043F66, 0x08043F69u, IW, IW, IW, IW);
    }
  }

  TIME(0x08043F68, 0x08043F72, (p->moveState & 0x80000080) == 0x80 ? 0x08044063u : 0x08043F75u, IW);
  if ((p->moveState & 0x80000080) != 0x80) {
    s32 freeX, freeY;
    struct StageCamera *bounds = &gStageCamera;
    s32 playerY = p->y;

    TIME(0x08043F74, 0x08043F7A, (p->moveState & 0x80000000) ? 0x0804400Fu : 0x08043F7Du, IW);
    if (!(p->moveState & 0x80000000)) {
      s32 outOfBounds;

      TIME(0x08043F7C, 0x08043F88, (gStageFlags & 0x80) ? 0x08043FBDu : 0x08043F8Bu, IW);
      if (!(gStageFlags & 0x80)) {
        TIME(0x08043F8A, 0x08043F96, playerY >= (bounds->maxY << 8) - 1 ? 0x08043F99u : 0x08043FCBu, IW);
        if (playerY >= (bounds->maxY << 8) - 1) {
          TIME(0x08043F98, 0x08043F98, 0x08043FD1u);
          outOfBounds = 1;
          goto decided;
        }
      } else if (gStageFlags & 0x80) {
        TIME(0x08043FBC, 0x08043FC8, playerY <= bounds->minY << 8 ? 0x08043FCDu : 0x08043FCBu, IW);
        if (playerY <= bounds->minY << 8) {
          TIME(0x08043FCC, 0x08043FCE, 0x08043FD1u);
          outOfBounds = 1;
          goto decided;
        }
      }
      TIME(0x08043FCA, 0x08043FCE, 0x0804400Fu);
      outOfBounds = 0;
    decided:
      if (outOfBounds) {
        p->moveState |= 0x80;
        TIME(0x08043FD0, 0x08043FDE, (p->moveState & 0x40) ? 0x08043FE1u : 0x08043FE9u, IW);
        if (p->moveState & 0x40) {
          p->speedAirY = -0x2A0;
          TIME(0x08043FE0, 0x08043FE2, 0x08043FEBu);
        } else {
          p->speedAirY = -0x4E0;
          TIME(0x08043FE8, 0x08043FE8, 0x08043FEBu);
        }

        TIME(0x08043FEA, 0x08043FF6, (gStageFlags & 0x80) ? 0x08044009u : 0x08043FF9u, IW, IW);
        if (!(gStageFlags & 0x80)) {
          y = (cam->maxY << 8) - 1;
          TIME(0x08043FF8, 0x08044000, 0x0804400Fu, IW);
        } else {
          y = cam->minY << 8;
          TIME(0x08044008, 0x0804400C, 0x0804400Fu, IW);
        }
      }
    }

    freeX = x;
    freeY = y;

    TIME(0x0804400E, 0x0804401A, x < cam->minX << 8 ? 0x0804402Du : 0x0804401Du, IW);
    if (x >= cam->minX << 8) {
      TIME(0x0804401C, 0x08044028, x > (cam->maxX << 8) - 1 ? 0x0804402Bu : 0x0804402Du, IW);
      if (x > (cam->maxX << 8) - 1) TIME(0x0804402A, 0x0804402A, 0x0804402Du);
    }
    x = (x < cam->minX << 8) ? cam->minX << 8 : ((x > (cam->maxX << 8) - 1) ? (cam->maxX << 8) - 1 : x);
    TIME(0x0804402C, 0x08044036, y < cam->minY << 8 ? 0x08044049u : 0x08044039u, IW);
    if (y >= cam->minY << 8) {
      TIME(0x08044038, 0x08044044, y > (cam->maxY << 8) - 1 ? 0x08044047u : 0x08044049u, IW);
      if (y > (cam->maxY << 8) - 1) TIME(0x08044046, 0x08044046, 0x08044049u);
    }
    y = (y < cam->minY << 8) ? cam->minY << 8 : ((y > (cam->maxY << 8) - 1) ? (cam->maxY << 8) - 1 : y);

    TIME(0x08044048, 0x0804404C, x != freeX ? 0x0804404Fu : 0x08044055u);
    if (x != freeX) {
      p->speedAirX = 0;
      p->speedGroundX = 0;
      TIME(0x0804404E, 0x08044052, 0x08044055u, IW, IW);
    }

    TIME(0x08044054, 0x08044056, y != freeY ? 0x08044059u : 0x0804405Fu);
    if (y != freeY) {
      p->speedAirY = 0;
      p->speedGroundX = 0;
      TIME(0x08044058, 0x0804405C, 0x0804405Fu, IW, IW);
    }

    p->x = x;
    p->y = y;
    TIME(0x0804405E, 0x08044060, 0x08044063u, IW, IW);
  }
  TIME(0x08044062, 0x0804406E, BACK);
}

// the player teetering at an edge, with its back to it and facing it
#define CHARSTATE_BALANCE_BACK 12
#define CHARSTATE_BALANCE_FRONT 13

/** PlayerBalanceOnPlatform, 0x08044D40: standing still on an object, the player teeters once it's past the object's
 *  left or right edge, facing it or with its back to it, and stops teetering once it's back over the object by a
 *  pixel more. */
void PlayerBalanceOnPlatform(struct StagePlayer *p) {
  struct Sprite *s = (struct Sprite *)p->unk28;
  s16 worldX = gStageCamera.x + s->x;

#ifndef MATCHING
  // (for the console's time: the original's tests one at a time, past the left edge, then the right, then near
  // either, with which way the player faces)
  {
    s32 left = s->hitboxes[0].left, right = s->hitboxes[0].right;
    int pastLeft = p->x < ((worldX + left - p->unkE) + 1) << 8;
    int pastRight = p->x > ((worldX + right + p->unkE) - 2) << 8;
    int facing = p->moveState & 1;

    TIME(0x08044D40, 0x08044D6E, pastLeft ? 0x08044D71u : 0x08044D89u, IW, IW, IW, IW, IW, IW);
    if (pastLeft) TIME(0x08044D70, 0x08044D76, left != 0 ? 0x08044D79u : 0x08044D89u, IW);
    if (pastLeft && left != 0) {
      TIME(0x08044D78, 0x08044D80, facing ? 0x08044DC5u : 0x08044D83u, IW);
      if (facing) {
        TIME(0x08044DC4, 0x08044DCC, 0x08044E0Fu, IW);
      } else {
        TIME(0x08044D82, 0x08044D82, 0x08044DBBu);
        TIME(0x08044DBA, 0x08044DC2, 0x08044E0Fu, IW);
      }
    } else {
      TIME(0x08044D88, 0x08044DA6, pastRight ? 0x08044DA9u : 0x08044DCFu, IW, IW, IW);
      if (pastRight) TIME(0x08044DA8, 0x08044DAE, right != 0 ? 0x08044DB1u : 0x08044DCFu, IW);
      if (pastRight && right != 0) {
        TIME(0x08044DB0, 0x08044DB8, facing ? 0x08044DBBu : 0x08044DC5u, IW);
        if (facing) TIME(0x08044DBA, 0x08044DC2, 0x08044E0Fu, IW);
        else TIME(0x08044DC4, 0x08044DCC, 0x08044E0Fu, IW);
      } else {
        int near = p->x < ((worldX + left - p->unkE) + 2) << 8;

        TIME(0x08044DCE, 0x08044DE4, near ? 0x08044DF7u : 0x08044DE7u, IW);
        if (!near) {
          near = p->x > ((worldX + right + p->unkE) - 3) << 8;
          TIME(0x08044DE6, 0x08044DF4, near ? 0x08044DF7u : 0x08044E0Fu, IW);
        }
        if (near) {
          int teetering = p->unk41 == CHARSTATE_BALANCE_BACK || p->unk41 == CHARSTATE_BALANCE_FRONT;

          TIME(0x08044DF6, 0x08044E06, teetering ? 0x08044E09u : 0x08044E0Fu, IW);
          if (teetering) TIME(0x08044E08, 0x08044E0C, 0x08044E0Fu, IW);
        }
      }
    }
    TIME(0x08044E0E, 0x08044E12, BACK);
  }
#endif

  if (p->x < ((worldX + s->hitboxes[0].left - p->unkE) + 1) << 8 && s->hitboxes[0].left != 0) {
    if (p->moveState & 1) {
      p->unk40 = CHARSTATE_BALANCE_BACK;
    } else {
      p->unk40 = CHARSTATE_BALANCE_FRONT;
    }
  } else if (p->x > ((worldX + s->hitboxes[0].right + p->unkE) - 2) << 8 && s->hitboxes[0].right != 0) {
    if (p->moveState & 1) {
      p->unk40 = CHARSTATE_BALANCE_FRONT;
    } else {
      p->unk40 = CHARSTATE_BALANCE_BACK;
    }
  } else if (p->x < ((worldX + s->hitboxes[0].left - p->unkE) + 2) << 8
             || p->x > ((worldX + s->hitboxes[0].right + p->unkE) - 3) << 8) {
    if (p->unk41 == CHARSTATE_BALANCE_BACK || p->unk41 == CHARSTATE_BALANCE_FRONT) {
      p->unk40 = p->unk41;
    }
  }
}

/** PlayerCheckLedgeBalance, 0x08044E14: standing still with nothing under its middle, the player teeters at the ledge,
 *  facing it or with its back to it, as one foot finds the ground and the other doesn't. */
void PlayerCheckLedgeBalance(struct StagePlayer *p) {
  s32 worldX = p->x >> 8;
  s32 worldY = p->y >> 8;
  s32 res;

  TIME(0x08044E14, 0x08044E4A, 0x0803FA41u, IW, IW, IW, IW);
  res = PlayerSensorCast(worldY + p->unkF, worldX, p->unk27, 8, NULL, CODE(GetTileHeightAndRotation));
  TIME(0x08044E4C, 0x08044E4E, res > 8 ? 0x08044E51u : 0x08044F37u);
  if (res > 8) {
    s32 left;

    TIME(0x08044E50, 0x08044E5E, (gStageFlags & 0x80) ? 0x08044E61u : 0x08044EB5u, IW);
    if (gStageFlags & 0x80) {
      s32 x, y, x2, y2;
      y = p->unkF;
      y = worldY - y;
      x = worldX - 2;
      TIME(0x08044E60, 0x08044E84, 0x0803FA41u, IW, IW, IW);
      left = PlayerSensorCast(y, x - p->unkE, p->unk27, -8, NULL, CODE(GetTileHeightAndRotation));

      y2 = p->unkF;
      y2 = worldY - y2;
      x2 = worldX + 2;
      TIME(0x08044E86, 0x08044EA8, 0x0803FA41u, IW, IW, IW);
      res = PlayerSensorCast(y2, x2 + p->unkE, p->unk27, -8, NULL, CODE(GetTileHeightAndRotation));
      TIME(0x08044EAA, 0x08044EAA, 0x08044EF7u);
    } else {
      s32 x, y, x2, y2;
      y = worldY + p->unkF;
      x = worldX - 2;
      TIME(0x08044EB4, 0x08044ED2, 0x0803FA41u, IW, IW, IW);
      left = PlayerSensorCast(y, x - p->unkE, p->unk27, 8, NULL, CODE(GetTileHeightAndRotation));

      y2 = worldY + p->unkF;
      x2 = worldX + 2;
      TIME(0x08044ED4, 0x08044EF4, 0x0803FA41u, IW, IW, IW);
      res = PlayerSensorCast(y2, x2 + p->unkE, p->unk27, 8, NULL, CODE(GetTileHeightAndRotation));
    }

#ifndef MATCHING
    // (for the console's time: the original's tests one at a time, the left foot off and the right on, then the
    // other way round)
    TIME(0x08044EF6, 0x08044EF8, left > 8 ? 0x08044EFBu : 0x08044F15u);
    if (left > 8) TIME(0x08044EFA, 0x08044EFC, res != 0 ? 0x08044F15u : 0x08044EFFu);
    if (!(left > 8 && res == 0)) {
      TIME(0x08044F14, 0x08044F16, left != 0 ? 0x08044F37u : 0x08044F19u);
      if (left == 0) TIME(0x08044F18, 0x08044F1A, res > 8 ? 0x08044F1Du : 0x08044F37u);
    }
#endif
    if (left > 8 && res == 0) {
      if (!(p->moveState & 1)) {
        p->unk40 = 13;
        TIME(0x08044EFE, 0x08044F0E, 0x08044F35u, IW);
        TIME(0x08044F34, 0x08044F34, 0x08044F37u, IW);
      } else {
        p->unk40 = 12;
        TIME(0x08044EFE, 0x08044F06, 0x08044F2Fu, IW);
        TIME(0x08044F2E, 0x08044F34, 0x08044F37u, IW);
      }
    } else if (left == 0 && res > 8) {
      if (p->moveState & 1) {
        p->unk40 = 13;
        TIME(0x08044F1C, 0x08044F2C, 0x08044F35u, IW);
        TIME(0x08044F34, 0x08044F34, 0x08044F37u, IW);
      } else {
        p->unk40 = 12;
        TIME(0x08044F1C, 0x08044F24, 0x08044F2Fu, IW);
        TIME(0x08044F2E, 0x08044F34, 0x08044F37u, IW);
      }
    }
  }
  TIME(0x08044F36, 0x08044F44, BACK);
}

/** PlayerGroundAccel, 0x08044F48: the player's run along the ground: the pad's left and right, the pose when it stops or
 *  starts, Amy's hammer run, slowing down with nothing held, and its speed along the slope it's on. */
void PlayerGroundAccel(struct StagePlayer *p) {
  s32 speed;
  u8 rot;

#ifndef MATCHING
  TIME(0x08044F48, 0x08044F52, (s16)p->unk1A == 0 ? 0x08044F57u : 0x08044F55u, IW);
  if ((s16)p->unk1A != 0) {
    TIME(0x08044F54, 0x08044F54, 0x080450CDu);
  } else {
    TIME(0x08044F56, 0x08044F64, (s8)p->unk40 != 64 ? 0x08044F69u : 0x08044F67u, IW, IW);
    if ((s8)p->unk40 == 64) {
      TIME(0x08044F66, 0x08044F66, 0x080450CDu);
    } else {
      TIME(0x08044F68, 0x08044F6A, (s8)p->unk40 != 27 ? 0x08044F6Fu : 0x08044F6Du);
      if ((s8)p->unk40 == 27) TIME(0x08044F6C, 0x08044F6C, 0x080450CDu);
    }
  }
#endif
  if ((s16)p->unk1A == 0 && (s8)p->unk40 != 64 && (s8)p->unk40 != 27) {
#ifndef MATCHING
    TIME(0x08044F6E, 0x08044F76, (p->unk38 & 0x30) == 0x10 ? 0x08045047u : 0x08044F79u, IW);
    if ((p->unk38 & 0x30) == 0x20) {
      TIME(0x08044F78, 0x08044F7A, 0x08044F83u);
      TIME(0x08044F82, 0x08044F84, 0x0804503Fu);
    } else if ((p->unk38 & 0x30) == 0) {
      TIME(0x08044F78, 0x08044F7E, 0x08044F89u);
    } else if ((p->unk38 & 0x30) != 0x10) {
      TIME(0x08044F78, 0x08044F7A, 0x08044F83u);
      TIME(0x08044F82, 0x08044F86, 0x0804504Du);
    }
#endif
    switch (p->unk38 & 0x30) {
      case 0:
        TIME(0x08044F88, 0x08044F8E, p->speedGroundX == 0 ? 0x08044FBFu : 0x08044F91u, IW);
        if (p->speedGroundX != 0) {
#ifndef MATCHING
          TIME(0x08044F90, 0x08044F9A, ((u8)(p->unk40 - 8) <= 1) ? 0x08044FA5u : 0x08044F9Du);
          if ((u8)(p->unk40 - 8) > 1)
            TIME(0x08044F9C, 0x08044FA2, (s8)p->unk40 == 0 ? 0x08044FA5u : 0x0804500Fu);
#endif
          if ((s8)p->unk40 == 8 || (s8)p->unk40 == 9 || (s8)p->unk40 == 0) {
            p->unk40 = 4;
            TIME(0x08044FA4, 0x08044FAE, 0x08045139u, IW);
            PlayerSetHeight(p, 14);
            p->unkE = 6;
            p->unkF = 14;
            TIME(0x08044FB0, 0x08044FBC, 0x0804500Fu, IW, IW);
          }
        } else {
#ifdef MATCHING
          if (!(p->moveState & 0x800000)) {
            if (p->character != 3 || !(p->moveState & 0x200)) {
              if ((s8)p->unk40 == 2) {
                p->unk40 = 3;
              } else if ((s8)p->unk40 == 10) {
                p->unk40 = 11;
              } else if ((s8)p->unk40 != 3 && (s8)p->unk40 != 11) {
                p->unk40 = 0;
              }
              PlayerSetHeight(p, 14);
              p->unkE = 6;
              p->unkF = 14;
            }
          }
#else
          TIME(0x08044FBE, 0x08044FCC, (p->moveState & 0x800000) ? 0x0804500Fu : 0x08044FCFu, IW);
          if (!(p->moveState & 0x800000)) {
            TIME(0x08044FCE, 0x08044FD4, p->character == 3 ? 0x08044FD7u : 0x08044FE1u, IW);
            if (p->character == 3)
              TIME(0x08044FD6, 0x08044FDE, (p->moveState & 0x200) ? 0x0804500Fu : 0x08044FE1u);
          }
          if (!(p->moveState & 0x800000) && (p->character != 3 || !(p->moveState & 0x200))) {
            TIME(0x08044FE0, 0x08044FE2, (s8)p->unk40 == 2 ? 0x08044FE5u : 0x08044FEBu);
            if ((s8)p->unk40 == 2) {
              p->unk40 = 3;
              TIME(0x08044FE4, 0x08044FE8, 0x08044FFFu, IW);
            } else {
              TIME(0x08044FEA, 0x08044FEC, (s8)p->unk40 == 10 ? 0x08044FEFu : 0x08044FF5u);
              if ((s8)p->unk40 == 10) {
                p->unk40 = 11;
                TIME(0x08044FEE, 0x08044FF2, 0x08044FFFu, IW);
              } else {
                TIME(0x08044FF4, 0x08044FF6, (s8)p->unk40 == 3 ? 0x08044FFFu : 0x08044FF9u);
                if ((s8)p->unk40 != 3) {
                  TIME(0x08044FF8, 0x08044FFA, (s8)p->unk40 == 11 ? 0x08044FFFu : 0x08044FFDu);
                  if ((s8)p->unk40 != 11) {
                    p->unk40 = 0;
                    TIME(0x08044FFC, 0x08044FFC, 0x08044FFFu, IW);
                  }
                }
              }
            }
            TIME(0x08044FFE, 0x08045004, 0x08045139u);
            PlayerSetHeight(p, 14);
            p->unkE = 6;
            p->unkF = 14;
            TIME(0x08045006, 0x0804500C, 0x0804500Fu, IW, IW);
          }
#endif
        }

        TIME(0x0804500E, 0x08045014, p->character != 3 ? 0x0804507Fu : 0x08045017u, IW);
        if (p->character == 3) {
          TIME(0x08045016, 0x0804501C, (s8)p->unk40 != 2 ? 0x08045051u : 0x0804501Fu, IW);
          if ((s8)p->unk40 == 2) {
            speed = p->speedGroundX;
            if (speed > 0) {
              speed -= p->unk34;
              if (speed < 0) {
                speed = 0;
              }
            } else {
              speed += p->unk34;
              if (speed > 0) {
                speed = 0;
              }
            }
            p->speedGroundX = speed;
          }
        }
        break;
      case 0x20:
        TIME(0x0804503E, 0x08045042, 0x0804393Du);
        PlayerMoveLeft(p);
        TIME(0x08045044, 0x08045044, 0x0804504Du);
        TIME(0x0804504C, 0x0804504E, 0x08045051u);
        break;
      case 0x10:
        TIME(0x08045046, 0x0804504A, 0x080439F9u);
        PlayerMoveRight(p);
        TIME(0x0804504C, 0x0804504E, 0x08045051u);
        break;
    }

#ifndef MATCHING
    if ((p->unk38 & 0x30) != 0 || p->character == 3) {
      TIME(0x08045050, 0x08045056, p->character != 3 ? 0x0804507Fu : 0x08045059u, IW);
      if (p->character == 3)
        TIME(0x08045058, 0x08045062, (p->moveState & 0x200) ? 0x08045065u : 0x0804507Fu, IW);
    }
#endif
    if (p->character == 3 && (p->moveState & 0x200)) {
      speed = p->speedGroundX;
      if (speed == 0) {
        speed = 0x300;
        if (p->moveState & 1) {
          speed = -speed;
        }
        p->speedGroundX = speed;
      }
    } else {
#ifndef MATCHING
      TIME(0x0804507E, 0x08045088, ((p->unk14 + 32) & 0xC0) != 0 ? 0x080450CDu : 0x0804508Bu, IW);
      if (!((p->unk14 + 32) & 0xC0))
        TIME(0x0804508A, 0x08045090, p->speedGroundX != 0 ? 0x080450CDu : 0x08045093u, IW);
#endif
      if (!((p->unk14 + 32) & 0xC0) && p->speedGroundX == 0) {
        p->moveState &= ~0x20;
        TIME(0x08045092, 0x080450A4, (p->moveState & 0x800000) ? 0x080450CDu : 0x080450A7u, IW, IW);
        if (!(p->moveState & 0x800000)) {
          TIME(0x080450A6, 0x080450AC, (s8)p->unk40 == 3 ? 0x080450B5u : 0x080450AFu, IW);
          if ((s8)p->unk40 != 3) {
            TIME(0x080450AE, 0x080450B0, (s8)p->unk40 == 11 ? 0x080450B5u : 0x080450B3u);
            if ((s8)p->unk40 != 11) {
              p->unk40 = 0;
              TIME(0x080450B2, 0x080450B2, 0x080450B5u, IW);
            }
          }
          TIME(0x080450B4, 0x080450BC, (p->moveState & 8) ? 0x080450BFu : 0x080450C7u, IW);
          if (p->moveState & 8) {
            TIME(0x080450BE, 0x080450C2, 0x08044D41u);
            PlayerBalanceOnPlatform(p);
            TIME(0x080450C4, 0x080450C4, 0x080450CDu);
          } else {
            TIME(0x080450C6, 0x080450CA, 0x08044E15u);
            PlayerCheckLedgeBalance(p);
          }
        }
      }
    }
  }

  TIME(0x080450CC, 0x080450D0, 0x0804489Du);
  PlayerLookUpDown(p);

  TIME(0x080450D2, 0x080450DA, (p->unk38 & 0x30) != 0 ? 0x080450FBu : 0x080450DDu, IW);
  if (!(p->unk38 & 0x30)) {
    speed = p->speedGroundX;
    TIME(0x080450DC, 0x080450E2, speed <= 0 ? 0x080450EDu : 0x080450E5u, IW);
    if (speed > 0) {
      speed -= 8;
      TIME(0x080450E4, 0x080450E8, speed >= 0 ? 0x080450F9u : 0x080450EBu);
      if (speed < 0) {
        speed = 0;
        TIME(0x080450EA, 0x080450EA, 0x080450F7u);
        TIME(0x080450F6, 0x080450F6, 0x080450F9u);
      }
      p->speedGroundX = speed;
      TIME(0x080450F8, 0x080450F8, 0x080450FBu, IW);
    } else {
      TIME(0x080450EC, 0x080450EE, speed >= 0 ? 0x080450FBu : 0x080450F1u);
      if (speed < 0) {
        speed += 8;
        TIME(0x080450F0, 0x080450F4, speed <= 0 ? 0x080450F9u : 0x080450F7u);
        if (speed > 0) {
          speed = 0;
          TIME(0x080450F6, 0x080450F6, 0x080450F9u);
        }
        p->speedGroundX = speed;
        TIME(0x080450F8, 0x080450F8, 0x080450FBu, IW);
      }
    }
  }

#ifndef MATCHING
  sa_boost_cap(p);
#endif
  speed = p->speedGroundX;
  p->speedAirX = (speed * (gSineTable[(rot = p->unk14) * 4 + 256] >> 6)) >> 8;
  p->speedAirY = (speed * (gSineTable[rot * 4] >> 6)) >> 8;

  TIME(0x080450FA, 0x0804512C, 0x08043C65u, IW, IW, ROM, speed, IW, ROM, speed, IW);
  PlayerWallCollision(p);
  TIME(0x0804512E, 0x08045132, BACK);
}

/** PlayerFloorCollisionDown, 0x0804342C: finds the floor under the player's two feet, stands it on the nearer turned as
 *  the floor is there, or lets it fall off when the floor drops away further than it runs in a frame. */
void PlayerFloorCollisionDown(struct StagePlayer *p) {
  s32 x = p->x;
  s32 y = p->y;
  s32 rot = p->unk14;
  u32 layer = p->unk27;
  s32 py = y >> 8;
  s32 left, right, nearest;
  u32 found;

  TIME(0x0804342C, 0x0804346E, 0x0803FA41u, IW, IW, IW, IW, IW, IW);
  left = PlayerSensorCast(py + p->unkF, (x >>= 8) - (2 + p->unkE), layer, 8, &p->unk18, CODE(GetTileHeightAndRotation));

  py += p->unkF;
  x += 2;
  x += p->unkE;
  TIME(0x08043470, 0x08043494, 0x0803FA41u, IW, IW);
  right = PlayerSensorCast(py, x, layer, 8, &p->unk19, CODE(GetTileHeightAndRotation));

  nearest = right;
  TIME(0x08043496, 0x0804349C, right <= left ? 0x080434A1u : 0x0804349Fu);
  if (right > left) {
    nearest = left;
    TIME(0x0804349E, 0x0804349E, 0x080434A1u);
  }

  TIME(0x080434A0, 0x080434A2, nearest == 0 ? 0x080434F7u : 0x080434A5u);
  if (nearest != 0) {
    TIME(0x080434A4, 0x080434A6, nearest >= 0 ? 0x080434C1u : 0x080434A9u);
    if (nearest < 0) {
      TIME(0x080434A8, 0x080434AE, nearest < -11 ? 0x0804352Fu : 0x080434B1u);
      if (nearest < -11) {
        TIME(0x0804352E, 0x0804353C, BACK);
        return;
      }
      y += nearest << 8;
      TIME(0x080434B0, 0x080434B6, left < right ? 0x080434FBu : 0x080434B9u);
      if (left >= right) TIME(0x080434B8, 0x080434B8, 0x080434FFu);
      if (left < right) {
        found = p->unk18;
        TIME(0x080434FA, 0x080434FC, 0x08043501u, IW);
      } else {
        found = p->unk19;
        TIME(0x080434FE, 0x080434FE, 0x08043501u, IW);
      }
      TIME(0x08043500, 0x08043500, 0x08043503u);
      rot = found;
    } else {
      s32 speed = p->speedAirX;
      TIME(0x080434C0, 0x080434C6, speed >= 0 ? 0x080434CBu : 0x080434C9u, IW);
      if (speed < 0) {
        speed = -speed;
        TIME(0x080434C8, 0x080434C8, 0x080434CBu);
      }
      speed = (speed >> 8) + 3;
      TIME(0x080434CA, 0x080434D0, speed <= 11 ? 0x080434D5u : 0x080434D3u);
      if (speed > 11) {
        speed = 11;
        TIME(0x080434D2, 0x080434D2, 0x080434D5u);
      }

      TIME(0x080434D4, 0x080434D6, nearest <= speed ? 0x080434B1u : 0x080434D9u);
      if (nearest <= speed) {
        y += nearest << 8;
        TIME(0x080434B0, 0x080434B6, left < right ? 0x080434FBu : 0x080434B9u);
        if (left >= right) TIME(0x080434B8, 0x080434B8, 0x080434FFu);
        if (left < right) {
          found = p->unk18;
          TIME(0x080434FA, 0x080434FC, 0x08043501u, IW);
        } else {
          found = p->unk19;
          TIME(0x080434FE, 0x080434FE, 0x08043501u, IW);
        }
        TIME(0x08043500, 0x08043500, 0x08043503u);
        rot = found;
      } else {
        TIME(0x080434D8, 0x080434E2, (p->moveState & 0x800) ? 0x080434E5u : 0x080434EBu, IW);
        if (p->moveState & 0x800) {
          y += nearest << 8;
          TIME(0x080434E4, 0x080434E8, 0x08043503u);
        } else {
          p->moveState |= 2;
          p->moveState &= ~0x20;
          TIME(0x080434EA, 0x080434F4, 0x0804352Fu, IW);
          TIME(0x0804352E, 0x0804353C, BACK);
          return;
        }
      }
    }
  } else {
    TIME(0x080434F6, 0x080434F8, left < right ? 0x080434FBu : 0x080434FFu);
    if (left < right) {
      found = p->unk18;
      TIME(0x080434FA, 0x080434FC, 0x08043501u, IW);
    } else {
      found = p->unk19;
      TIME(0x080434FE, 0x080434FE, 0x08043501u, IW);
    }
    TIME(0x08043500, 0x08043500, 0x08043503u);
    rot = found;
  }

  p->y = y;
  TIME(0x08043502, 0x0804350C, (rot & 1) ? 0x0804352Fu : 0x0804350Fu, IW);
  if (!(rot & 1)) {
    p->unk14 = rot;
    TIME(0x0804350E, 0x0804351A, (gStageFlags & 0x80) ? 0x0804351Du : 0x0804352Fu, IW, IW);
    if (gStageFlags & 0x80) {
      u32 turned;
      rot = p->unk14;
      turned = (rot + 64) << 24;
      turned = -turned;
      rot = turned >> 24;
      p->unk14 = rot - 64;
      TIME(0x0804351C, 0x0804352C, 0x0804352Fu, IW, IW);
    }
  }
  TIME(0x0804352E, 0x0804353C, BACK);
}

/** PlayerFloorCollisionUp, 0x08043544: the same with the player turned upside down, on a ceiling: the ceiling over
 *  its two feet, stood on, turned as it is there, or let go of when it rises away further than the player runs in a
 *  frame. */
void PlayerFloorCollisionUp(struct StagePlayer *p) {
  s32 x = p->x;
  s32 y = p->y;
  u32 layer = p->unk27;
  s32 py = y >> 8;
  s32 first, second, nearest;
  // the floor's turn found, and then the player's, in the registers the original's compiler kept them in
#ifdef MATCHING
  register u32 found asm("r0");
  register u32 rot asm("r1");
#else
  u32 found;
  u32 rot;
#endif

  TIME(0x08043544, 0x08043588, 0x0803FA41u, IW, IW, IW, IW, IW);
  first = PlayerSensorCast(py - p->unkF, (x >>= 8) + (2 + p->unkE), layer, -8, &p->unk18, CODE(GetTileHeightAndRotation));

  py -= p->unkF;
  x -= 2;
  x -= p->unkE;
  TIME(0x0804358A, 0x080435B0, 0x0803FA41u, IW, IW);
  second = PlayerSensorCast(py, x, layer, -8, &p->unk19, CODE(GetTileHeightAndRotation));

  nearest = second;
  TIME(0x080435B2, 0x080435B8, second <= first ? 0x080435BDu : 0x080435BBu);
  if (second > first) {
    TIME(0x080435BA, 0x080435BA, 0x080435BDu);
    nearest = first;
  }

  TIME(0x080435BC, 0x080435BE, nearest == 0 ? 0x08043607u : 0x080435C1u);
  if (nearest != 0) {
    TIME(0x080435C0, 0x080435C2, nearest >= 0 ? 0x080435E1u : 0x080435C5u);
    if (nearest < 0) {
      TIME(0x080435C4, 0x080435CA, nearest < -11 ? 0x0804363Fu : 0x080435CDu);
      if (nearest < -11) {
        TIME(0x0804363E, 0x0804364C, BACK);
        return;
      }
      y -= nearest << 8;
#ifndef MATCHING
      TIME(0x080435CC, 0x080435D6, first < second ? 0x0804360Bu : 0x080435D9u);
      if (first >= second) TIME(0x080435D8, 0x080435D8, 0x0804360Fu);
#endif
      if (first < second) {
        found = p->unk18;
      } else {
        found = p->unk19;
      }
    } else {
      s32 speed = p->speedAirX;
      TIME(0x080435E0, 0x080435E6, speed >= 0 ? 0x080435EBu : 0x080435E9u, IW);
      if (speed < 0) {
        TIME(0x080435E8, 0x080435E8, 0x080435EBu);
        speed = -speed;
      }
      speed = (speed >> 8) + 3;
      TIME(0x080435EA, 0x080435F0, speed <= 11 ? 0x080435F5u : 0x080435F3u);
      if (speed > 11) {
        TIME(0x080435F2, 0x080435F2, 0x080435F5u);
        speed = 11;
      }

      TIME(0x080435F4, 0x080435F6, nearest <= speed ? 0x080435CDu : 0x080435F9u);
      if (nearest <= speed) {
#ifndef MATCHING
        TIME(0x080435CC, 0x080435D6, first < second ? 0x0804360Bu : 0x080435D9u);
        if (first >= second) TIME(0x080435D8, 0x080435D8, 0x0804360Fu);
#endif
        y -= nearest << 8;
        if (first < second) {
          found = p->unk18;
        } else {
          found = p->unk19;
        }
      } else {
        TIME(0x080435F8, 0x08043604, 0x0804363Fu, IW, IW);
        TIME(0x0804363E, 0x0804364C, BACK);
        p->moveState |= 2;
        p->moveState &= ~0x20;
        return;
      }
    }
  } else {
    TIME(0x08043606, 0x08043608, first >= second ? 0x0804360Fu : 0x0804360Bu);
    if (first < second) {
      found = p->unk18;
    } else {
      found = p->unk19;
    }
  }

#ifndef MATCHING
  if (first < second) TIME(0x0804360A, 0x0804360C, 0x08043611u, IW);
  else TIME(0x0804360E, 0x0804360E, 0x08043611u, IW);
#endif
  rot = found;
  TIME(0x08043610, 0x0804361C, rot & 1 ? 0x0804363Fu : 0x0804361Fu, IW);
  p->y = y;
  if (!(rot & 1)) {
    p->unk14 = rot;
    TIME(0x0804361E, 0x0804362A, !(gStageFlags & 0x80) ? 0x0804363Fu : 0x0804362Du, IW, IW);
    if (gStageFlags & 0x80) {
      TIME(0x0804362C, 0x0804363C, 0x0804363Fu, IW, IW);
      rot = p->unk14;
      found = (rot + 64) << 24;
      found = -found;
      rot = found >> 24;
      found = rot - 64;
      p->unk14 = found;
    }
  }
  TIME(0x0804363E, 0x0804364C, BACK);
}

/** PlayerFloorCollisionRight, 0x08043654: the same with the player turned onto a wall to its left: the wall at its
 *  two feet across, stood on, or let go of when it falls away further than the player falls in a frame. */
void PlayerFloorCollisionRight(struct StagePlayer *p) {
  s32 x = p->x;
  s32 y = p->y;
  u32 layer = p->unk27;
  s32 px = x >> 8;
  s32 first, second, nearest;
  // the floor's turn found, and then the player's, in the registers the original's compiler kept them in
#ifdef MATCHING
  register u32 found asm("r0");
  register u32 rot asm("r1");
#else
  u32 found;
  u32 rot;
#endif

  TIME(0x08043654, 0x08043698, 0x0803FA41u, IW, IW, IW, IW, IW);
  first = PlayerSensorCast(px - p->unkF, (y >>= 8) - (2 + p->unkE), layer, -8, &p->unk18, CODE(GetTileWidthAndRotation));

  px -= p->unkF;
  y += 2;
  y += p->unkE;
  TIME(0x0804369A, 0x080436C0, 0x0803FA41u, IW, IW);
  second = PlayerSensorCast(px, y, layer, -8, &p->unk19, CODE(GetTileWidthAndRotation));

  nearest = second;
  TIME(0x080436C2, 0x080436C8, second <= first ? 0x080436CDu : 0x080436CBu);
  if (second > first) {
    TIME(0x080436CA, 0x080436CA, 0x080436CDu);
    nearest = first;
  }

  TIME(0x080436CC, 0x080436CE, nearest == 0 ? 0x08043717u : 0x080436D1u);
  if (nearest != 0) {
    TIME(0x080436D0, 0x080436D2, nearest >= 0 ? 0x080436F1u : 0x080436D5u);
    if (nearest < 0) {
      TIME(0x080436D4, 0x080436DA, nearest < -11 ? 0x0804374Fu : 0x080436DDu);
      if (nearest < -11) {
        TIME(0x0804374E, 0x0804375C, BACK);
        return;
      }
      x -= nearest << 8;
#ifndef MATCHING
      TIME(0x080436DC, 0x080436E6, first < second ? 0x0804371Bu : 0x080436E9u);
      if (first >= second) TIME(0x080436E8, 0x080436E8, 0x0804371Fu);
#endif
      if (first < second) {
        found = p->unk18;
      } else {
        found = p->unk19;
      }
    } else {
      s32 speed = p->speedAirY;
      TIME(0x080436F0, 0x080436F6, speed >= 0 ? 0x080436FBu : 0x080436F9u, IW);
      if (speed < 0) {
        TIME(0x080436F8, 0x080436F8, 0x080436FBu);
        speed = -speed;
      }
      speed = (speed >> 8) + 3;
      TIME(0x080436FA, 0x08043700, speed <= 11 ? 0x08043705u : 0x08043703u);
      if (speed > 11) {
        TIME(0x08043702, 0x08043702, 0x08043705u);
        speed = 11;
      }

      TIME(0x08043704, 0x08043706, nearest <= speed ? 0x080436DDu : 0x08043709u);
      if (nearest <= speed) {
#ifndef MATCHING
        TIME(0x080436DC, 0x080436E6, first < second ? 0x0804371Bu : 0x080436E9u);
        if (first >= second) TIME(0x080436E8, 0x080436E8, 0x0804371Fu);
#endif
        x -= nearest << 8;
        if (first < second) {
          found = p->unk18;
        } else {
          found = p->unk19;
        }
      } else {
        TIME(0x08043708, 0x08043714, 0x0804374Fu, IW, IW);
        TIME(0x0804374E, 0x0804375C, BACK);
        p->moveState |= 2;
        p->moveState &= ~0x20;
        return;
      }
    }
  } else {
    TIME(0x08043716, 0x08043718, first >= second ? 0x0804371Fu : 0x0804371Bu);
    if (first < second) {
      found = p->unk18;
    } else {
      found = p->unk19;
    }
  }

#ifndef MATCHING
  if (first < second) TIME(0x0804371A, 0x0804371C, 0x08043721u, IW);
  else TIME(0x0804371E, 0x0804371E, 0x08043721u, IW);
#endif
  rot = found;
  TIME(0x08043720, 0x0804372C, rot & 1 ? 0x0804374Fu : 0x0804372Fu, IW);
  p->x = x;
  if (!(rot & 1)) {
    p->unk14 = rot;
    TIME(0x0804372E, 0x0804373A, !(gStageFlags & 0x80) ? 0x0804374Fu : 0x0804373Du, IW, IW);
    if (gStageFlags & 0x80) {
      TIME(0x0804373C, 0x0804374C, 0x0804374Fu, IW, IW);
      rot = p->unk14;
      found = (rot + 64) << 24;
      found = -found;
      rot = found >> 24;
      found = rot - 64;
      p->unk14 = found;
    }
  }
  TIME(0x0804374E, 0x0804375C, BACK);
}

/** PlayerFloorCollisionLeft, 0x08043764: the same with the player turned onto a wall to its right: the
 *  wall at its two feet across, stood on, or let go of when it falls away further than the player falls in a frame. */
void PlayerFloorCollisionLeft(struct StagePlayer *p) {
  s32 x = p->x;
  s32 y = p->y;
  u32 layer = p->unk27;
  s32 px = x >> 8;
  s32 first, second, nearest;
  // the floor's turn found, and then the player's, in the registers the original's compiler kept them in
#ifdef MATCHING
  register u32 found asm("r0");
  register u32 rot asm("r1");
#else
  u32 found;
  u32 rot;
#endif

  TIME(0x08043764, 0x080437A6, 0x0803FA41u, IW, IW, IW, IW, IW);
  first = PlayerSensorCast(px + p->unkF, (y >>= 8) + (2 + p->unkE), layer, 8, &p->unk18, CODE(GetTileWidthAndRotation));

  px += p->unkF;
  y -= 2;
  y -= p->unkE;
  TIME(0x080437A8, 0x080437CC, 0x0803FA41u, IW, IW);
  second = PlayerSensorCast(px, y, layer, 8, &p->unk19, CODE(GetTileWidthAndRotation));

  nearest = second;
  TIME(0x080437CE, 0x080437D4, second <= first ? 0x080437D9u : 0x080437D7u);
  if (second > first) {
    TIME(0x080437D6, 0x080437D6, 0x080437D9u);
    nearest = first;
  }

  TIME(0x080437D8, 0x080437DA, nearest == 0 ? 0x0804381Fu : 0x080437DDu);
  if (nearest != 0) {
    TIME(0x080437DC, 0x080437DE, nearest >= 0 ? 0x080437F9u : 0x080437E1u);
    if (nearest < 0) {
      TIME(0x080437E0, 0x080437E6, nearest < -11 ? 0x08043857u : 0x080437E9u);
      if (nearest < -11) {
        TIME(0x08043856, 0x08043864, BACK);
        return;
      }
      x += nearest << 8;
#ifndef MATCHING
      TIME(0x080437E8, 0x080437EE, first < second ? 0x08043823u : 0x080437F1u);
      if (first >= second) TIME(0x080437F0, 0x080437F0, 0x08043827u);
#endif
      if (first < second) {
        found = p->unk18;
      } else {
        found = p->unk19;
      }
    } else {
      s32 speed = p->speedAirY;
      TIME(0x080437F8, 0x080437FE, speed >= 0 ? 0x08043803u : 0x08043801u, IW);
      if (speed < 0) {
        TIME(0x08043800, 0x08043800, 0x08043803u);
        speed = -speed;
      }
      speed = (speed >> 8) + 3;
      TIME(0x08043802, 0x08043808, speed <= 11 ? 0x0804380Du : 0x0804380Bu);
      if (speed > 11) {
        TIME(0x0804380A, 0x0804380A, 0x0804380Du);
        speed = 11;
      }

      TIME(0x0804380C, 0x0804380E, nearest <= speed ? 0x080437E9u : 0x08043811u);
      if (nearest <= speed) {
#ifndef MATCHING
        TIME(0x080437E8, 0x080437EE, first < second ? 0x08043823u : 0x080437F1u);
        if (first >= second) TIME(0x080437F0, 0x080437F0, 0x08043827u);
#endif
        x += nearest << 8;
        if (first < second) {
          found = p->unk18;
        } else {
          found = p->unk19;
        }
      } else {
        TIME(0x08043810, 0x0804381C, 0x08043857u, IW, IW);
        TIME(0x08043856, 0x08043864, BACK);
        p->moveState |= 2;
        p->moveState &= ~0x20;
        return;
      }
    }
  } else {
    TIME(0x0804381E, 0x08043820, first >= second ? 0x08043827u : 0x08043823u);
    if (first < second) {
      found = p->unk18;
    } else {
      found = p->unk19;
    }
  }

#ifndef MATCHING
  if (first < second) TIME(0x08043822, 0x08043824, 0x08043829u, IW);
  else TIME(0x08043826, 0x08043826, 0x08043829u, IW);
#endif
  rot = found;
  TIME(0x08043828, 0x08043834, rot & 1 ? 0x08043857u : 0x08043837u, IW);
  p->x = x;
  if (!(rot & 1)) {
    p->unk14 = rot;
    TIME(0x08043836, 0x08043842, !(gStageFlags & 0x80) ? 0x08043857u : 0x08043845u, IW, IW);
    if (gStageFlags & 0x80) {
      TIME(0x08043844, 0x08043854, 0x08043857u, IW, IW);
      rot = p->unk14;
      found = (rot + 64) << 24;
      found = -found;
      rot = found >> 24;
      found = rot - 64;
      p->unk14 = found;
    }
  }
  TIME(0x08043856, 0x08043864, BACK);
}

/** PlayerFloorCollision, 0x0804386C: the floor's check by which way the player is turned, down, up or either side, and
 *  none on an object it stands on. */
void PlayerFloorCollision(struct StagePlayer *p) {
  u8 quadrant;

  TIME(0x0804386C, 0x08043878, (p->moveState & 8) ? 0x0804387Bu : 0x08043883u, IW);
  if (p->moveState & 8) {
    p->unk19 = 0;
    p->unk18 = 0;
    TIME(0x0804387A, 0x08043880, 0x08043937u, IW, IW);
    TIME(0x08043936, 0x08043938, BACK);
    return;
  }

  TIME(0x08043882, 0x0804388C, (gStageFlags & 0x80) ? 0x0804388Fu : 0x080438DDu, IW);
  if (gStageFlags & 0x80) {
    s8 rot = p->unk14;
    rot += 64;
    rot = -rot;
    rot -= 64;

    if (rot + 32 > 0) {
      if (rot <= 0) {
        quadrant = rot + 32;
        TIME(0x0804388E, 0x080438AE, 0x080438C1u, IW);
      } else {
        quadrant = rot + 31;
        TIME(0x0804388E, 0x080438AA, 0x080438BDu, IW);
        TIME(0x080438BC, 0x080438BE, 0x080438C1u);
      }
    } else {
      if (rot > 0) {
        quadrant = rot + 32;
        TIME(0x0804388E, 0x080438A6, 0x080438B5u, IW);
        TIME(0x080438B4, 0x080438BA, 0x080438C1u);
      } else {
        quadrant = rot + 31;
        TIME(0x0804388E, 0x080438A6, 0x080438B5u, IW);
        TIME(0x080438B4, 0x080438B6, 0x080438BDu);
        TIME(0x080438BC, 0x080438BE, 0x080438C1u);
      }
    }

    TIME(0x080438C0, 0x080438C6, (quadrant >> 6) == 1 ? 0x08043929u : 0x080438C9u);
    if ((quadrant >> 6) == 0) {
      TIME(0x080438C8, 0x080438CA, 0x08043909u);
      TIME(0x08043908, 0x0804390A, 0x08043919u);
    } else if ((quadrant >> 6) == 2) {
      TIME(0x080438C8, 0x080438CE, 0x08043921u);
    } else if ((quadrant >> 6) == 3) {
      TIME(0x080438C8, 0x080438D2, 0x080438D5u);
    }
    switch (quadrant >> 6) {
      case 0:
        TIME(0x08043918, 0x0804391C, 0x0804342Du);
        PlayerFloorCollisionDown(p);
        TIME(0x0804391E, 0x0804391E, 0x08043937u);
        break;
      case 2:
        TIME(0x08043920, 0x08043920, 0x08043927u);
        PlayerFloorCollisionUp(p);
        TIME(0x08043926, 0x08043926, 0x08043937u);
        break;
      case 1:
        TIME(0x08043928, 0x08043928, 0x0804392Fu);
        PlayerFloorCollisionRight(p);
        TIME(0x0804392E, 0x0804392E, 0x08043937u);
        break;
      case 3:
        TIME(0x080438D4, 0x080438D4, 0x080438DBu);
        PlayerFloorCollisionLeft(p);
        TIME(0x080438DA, 0x080438DA, 0x08043937u);
        break;
    }
  } else {
    s8 rot = p->unk14;

    if (rot + 32 > 0) {
      if (rot <= 0) {
        quadrant = rot + 32;
        TIME(0x080438DC, 0x080438EE, 0x080438FDu, IW);
      } else {
        quadrant = rot + 31;
        TIME(0x080438DC, 0x080438EA, 0x080438F9u, IW);
        TIME(0x080438F8, 0x080438FA, 0x080438FDu);
      }
    } else {
      if (rot > 0) {
        quadrant = rot + 32;
        TIME(0x080438DC, 0x080438E6, 0x080438F1u, IW);
        TIME(0x080438F0, 0x080438F6, 0x080438FDu);
      } else {
        quadrant = rot + 31;
        TIME(0x080438DC, 0x080438E6, 0x080438F1u, IW);
        TIME(0x080438F0, 0x080438F2, 0x080438F9u);
        TIME(0x080438F8, 0x080438FA, 0x080438FDu);
      }
    }

    TIME(0x080438FC, 0x08043902, (quadrant >> 6) == 1 ? 0x08043929u : 0x08043905u);
    if ((quadrant >> 6) == 0) {
      TIME(0x08043904, 0x0804390A, 0x08043919u);
    } else if ((quadrant >> 6) == 2) {
      TIME(0x08043904, 0x08043906, 0x0804390Fu);
      TIME(0x0804390E, 0x08043910, 0x08043921u);
    } else if ((quadrant >> 6) == 3) {
      TIME(0x08043904, 0x08043906, 0x0804390Fu);
      TIME(0x0804390E, 0x08043914, 0x08043931u);
    }
    switch (quadrant >> 6) {
      case 0:
        TIME(0x08043918, 0x0804391C, 0x0804342Du);
        PlayerFloorCollisionDown(p);
        TIME(0x0804391E, 0x0804391E, 0x08043937u);
        break;
      case 2:
        TIME(0x08043920, 0x08043920, 0x08043927u);
        PlayerFloorCollisionUp(p);
        TIME(0x08043926, 0x08043926, 0x08043937u);
        break;
      case 1:
        TIME(0x08043928, 0x08043928, 0x0804392Fu);
        PlayerFloorCollisionRight(p);
        TIME(0x0804392E, 0x0804392E, 0x08043937u);
        break;
      case 3:
        TIME(0x08043930, 0x08043930, 0x08043937u);
        PlayerFloorCollisionLeft(p);
        break;
    }
  }
  TIME(0x08043936, 0x08043938, BACK);
}

/** PlayerSetHeight, 0x08045138: when the player's height changes, as it curls up or stands, moves it by the difference,
 *  along the way it's turned, so that its feet stay where they were. */
void PlayerSetHeight(struct StagePlayer *p, s32 height) {
  u8 rot;

  TIME(0x08045138, 0x08045144, p->unkF == height ? 0x080451E3u : 0x08045147u, IW);
  if (p->unkF == height) {
    TIME(0x080451E2, 0x080451E6, BACK);
    return;
  }

  rot = p->unk14;
  TIME(0x08045146, 0x08045152, (gStageFlags & 0x80) ? 0x08045155u : 0x08045167u, IW, IW);
  if (gStageFlags & 0x80) {
    rot += 64;
    rot = -rot;
    rot -= 64;
    TIME(0x08045154, 0x08045164, 0x08045167u);
  }

  TIME(0x08045166, 0x0804516C, 0x0804516Fu);
  TIME(0x0804516E, 0x08045170, rot == 0 ? 0x0804517Du : 0x08045173u);
  if ((s32)(rot + 32) > 0) {
    if (rot != 0) {
      rot = (rot + 32) - 1;
      TIME(0x08045172, 0x08045174, 0x08045185u);
      TIME(0x08045184, 0x08045188, 0x0804518Du);
    } else {
      rot = 32;
      TIME(0x0804517C, 0x0804517E, 0x0804518Du);
    }
  } else {
    if (rot != 0) {
      rot = rot + 32;
    } else {
      rot = 31;
    }
  }

#ifndef MATCHING
  {
    int turn = rot >> 6;

    TIME(0x0804518C, 0x08045190, turn == 1 ? 0x080451C7u : 0x08045193u);
    if (turn != 1) TIME(0x08045192, 0x08045194, turn > 1 ? 0x0804519Du : 0x08045197u);
    if (turn == 0) TIME(0x08045196, 0x08045198, 0x080451A7u);
    if (turn > 1) TIME(0x0804519C, 0x0804519E, turn == 2 ? 0x080451B7u : 0x080451A1u);
    if (turn == 3) TIME(0x080451A0, 0x080451A2, 0x080451D5u);
    if (turn == 0) TIME(0x080451A6, 0x080451B4, 0x080451E3u, IW, IW, IW);
    if (turn == 2) TIME(0x080451B6, 0x080451C4, 0x080451E3u, IW, IW, IW);
    if (turn == 1) TIME(0x080451C6, 0x080451D2, 0x080451E1u, IW, IW);
    if (turn == 3) TIME(0x080451D4, 0x080451DE, 0x080451E1u, IW, IW);
    if (turn & 1) TIME(0x080451E0, 0x080451E0, 0x080451E3u, IW);
    TIME(0x080451E2, 0x080451E6, BACK);
  }
#endif
  switch (rot >> 6) {
    case 0:
      p->y -= (height - p->unkF) << 8;
      break;
    case 2:
      p->y += (height - p->unkF) << 8;
      break;
    case 1:
      p->x += (height - p->unkF) << 8;
      break;
    case 3:
      p->x -= (height - p->unkF) << 8;
      break;
  }
}

/** PlayerMoveLeft, 0x0804393C: left held on the ground: a turn to face left, speeding up to the top speed or braking
 *  out of a run to the right, with the skid's sound when it was fast. */
void PlayerMoveLeft(struct StagePlayer *p) {
  s32 speed = p->speedGroundX;
  s32 top = p->unk2C;
  s32 accel = p->unk30;
  s32 decel = p->unk34;

  TIME(0x0804393C, 0x08043952, speed > 0 ? 0x080439B9u : 0x08043955u, IW, IW, IW, IW);
  if (speed <= 0) {
    TIME(0x08043954, 0x0804395E, (p->moveState & 1) ? 0x08043981u : 0x08043961u, IW);
    if (!(p->moveState & 1)) {
      p->moveState &= ~0x20;
      p->unk40 = 22;
      TIME(0x08043960, 0x08043976, 0x08045139u, IW, IW);
      PlayerSetHeight(p, 14);
      p->unkE = 6;
      p->unkF = 14;
      TIME(0x08043978, 0x0804397E, 0x08043981u, IW, IW);
    }
    p->moveState |= 1;
#ifndef MATCHING
    sa_boost_fill(p, -speed >= top);
#endif

    speed -= accel;
    TIME(0x08043980, 0x0804398E, speed >= -top ? 0x08043999u : 0x08043991u, IW, IW);
    if (speed < -top) {
      speed += accel;
      TIME(0x08043990, 0x08043994, speed <= -top ? 0x08043999u : 0x08043997u);
      if (speed > -top) {
        speed = -top;
        TIME(0x08043996, 0x08043996, 0x08043999u);
      }
    }
    p->speedGroundX = speed;

    TIME(0x08043998, 0x080439A2, (p->moveState & 0x808000) ? 0x080439E9u : 0x080439A5u, IW, IW);
    if (!(p->moveState & 0x808000)) {
      TIME(0x080439A4, 0x080439AE, (s8)p->unk40 == 22 ? 0x080439E9u : 0x080439B1u, IW);
      if ((s8)p->unk40 != 22) {
        p->unk40 = 4;
        TIME(0x080439B0, 0x080439B2, 0x080439D7u);
        TIME(0x080439D6, 0x080439DE, 0x08045139u, IW);
        PlayerSetHeight(p, 14);
        p->unkE = 6;
        p->unkF = 14;
        TIME(0x080439E0, 0x080439E6, 0x080439E9u, IW, IW);
      }
    }
  } else {
    speed -= decel;
    TIME(0x080439B8, 0x080439BC, speed >= 0 ? 0x080439C3u : 0x080439BFu);
    if (speed < 0) {
      speed = -96;
      TIME(0x080439BE, 0x080439C0, 0x080439C3u);
    }
    p->speedGroundX = speed;

    TIME(0x080439C2, 0x080439C8, speed <= 0x2FF ? 0x080439E9u : 0x080439CBu, IW);
    if (speed > 0x2FF) {
      TIME(0x080439CA, 0x080439CE, 0x080977E5u);
      m4aSongNumStart(115);
      p->unk40 = 9;
      TIME(0x080439D0, 0x080439DE, 0x08045139u, IW);
      PlayerSetHeight(p, 14);
      p->unkE = 6;
      p->unkF = 14;
      TIME(0x080439E0, 0x080439E6, 0x080439E9u, IW, IW);
    }
  }
  TIME(0x080439E8, 0x080439F0, BACK);
}

/** PlayerMoveRight, 0x080439F8: right held on the ground: a turn to face right, speeding up to the top speed or
 *  braking out of a run to the left, with the skid's sound when it was fast. */
void PlayerMoveRight(struct StagePlayer *p) {
  s32 speed = p->speedGroundX;
  s32 top = p->unk2C;
  s32 accel = p->unk30;
  s32 decel = p->unk34;

  TIME(0x080439F8, 0x08043A08, speed < 0 ? 0x08043A6Du : 0x08043A0Bu, IW, IW, IW, IW);
  if (speed >= 0) {
    TIME(0x08043A0A, 0x08043A12, (p->moveState & 1) ? 0x08043A15u : 0x08043A35u, IW);
    if (p->moveState & 1) {
      p->moveState &= ~0x20;
      p->unk40 = 22;
      TIME(0x08043A14, 0x08043A2A, 0x08045139u, IW, IW);
      PlayerSetHeight(p, 14);
      p->unkE = 6;
      p->unkF = 14;
      TIME(0x08043A2C, 0x08043A32, 0x08043A35u, IW, IW);
    }
    p->moveState &= ~1;
#ifndef MATCHING
    sa_boost_fill(p, speed >= top);
#endif

    speed += accel;
    TIME(0x08043A34, 0x08043A42, speed > top ? 0x08043A45u : 0x08043A4Du, IW, IW);
    if (speed > top) {
      speed -= accel;
      TIME(0x08043A44, 0x08043A48, speed >= top ? 0x08043A4Du : 0x08043A4Bu);
      if (speed < top) {
        speed = top;
        TIME(0x08043A4A, 0x08043A4A, 0x08043A4Du);
      }
    }
    p->speedGroundX = speed;

    TIME(0x08043A4C, 0x08043A56, (p->moveState & 0x808000) ? 0x08043A9Bu : 0x08043A59u, IW, IW);
    if (!(p->moveState & 0x808000)) {
      TIME(0x08043A58, 0x08043A62, (s8)p->unk40 == 22 ? 0x08043A9Bu : 0x08043A65u, IW);
      if ((s8)p->unk40 != 22) {
        p->unk40 = 4;
        TIME(0x08043A64, 0x08043A66, 0x08043A89u);
        TIME(0x08043A88, 0x08043A90, 0x08045139u, IW);
        PlayerSetHeight(p, 14);
        p->unkE = 6;
        p->unkF = 14;
        TIME(0x08043A92, 0x08043A98, 0x08043A9Bu, IW, IW);
      }
    }
  } else {
    speed += decel;
    TIME(0x08043A6C, 0x08043A70, speed <= 0 ? 0x08043A75u : 0x08043A73u);
    if (speed > 0) {
      speed = 96;
      TIME(0x08043A72, 0x08043A72, 0x08043A75u);
    }
    p->speedGroundX = speed;

    TIME(0x08043A74, 0x08043A7A, speed > -0x300 ? 0x08043A9Bu : 0x08043A7Du, IW);
    if (speed <= -0x300) {
      TIME(0x08043A7C, 0x08043A80, 0x080977E5u);
      m4aSongNumStart(115);
      p->unk40 = 9;
      TIME(0x08043A82, 0x08043A90, 0x08045139u, IW);
      PlayerSetHeight(p, 14);
      p->unkE = 6;
      p->unkF = 14;
      TIME(0x08043A92, 0x08043A98, 0x08043A9Bu, IW, IW);
    }
  }
  TIME(0x08043A9A, 0x08043A9E, BACK);
}
