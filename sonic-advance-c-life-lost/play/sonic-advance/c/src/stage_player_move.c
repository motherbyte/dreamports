// Player jump initiation, look-up/crouch handling, and underwater physics in C.
#include "stage_init.h"
#include "time.h"
#include "time_told.h"

void m4aSongNumStop(u16 n);

extern const s16 gSineTable[];

typedef s32 (*SensorFunc)(s32 pos, s32 other, u32 layer, u8 *outRotation);
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation, SensorFunc func);
s32 GetTileWidthAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);
s32 PlayerSensorPairDown(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairLeft(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairUp(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairRight(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerCastCeilingSensor(u8 angle, struct StagePlayer *p);
struct Task *CreateWaterSplash(s32 x, s32 y);
struct Task *CreateDrowningCountdown(struct StagePlayer *p, s32 num);
struct Task *CreateAirBubble(s32 x, s32 y, s32 a, s32 b);
struct Task *PlayerDrown(struct StagePlayer *p);

/** PlayerCheckCrouchOrRoll, 0x0804421C: checks ceiling clearance and launches a ground jump or Amy hammer jump. */
s32 PlayerCheckCrouchOrRoll(struct StagePlayer *p) {
  u8 rot = p->unk14;
  s32 jumpForce = 0;

  TIME(0x0804421C, 0x0804422E, !(p->unk3A & gUnknown_030060E0[0]) ? 0x08044263u : 0x08044231u, IW, IW, IW);
  if (!(p->unk3A & gUnknown_030060E0[0])) {
    TIME(0x08044262, 0x08044264, 0x080443F9u);
    TIME(0x080443F8, 0x080443FC, BACK);
    return 0;
  }

  TIME(0x08044230, 0x0804423C, !(gStageFlags & 0x80) ? 0x08044251u : 0x0804423Fu, IW);
  if (gStageFlags & 0x80) {
    TIME(0x0804423E, 0x0804424E, 0x08044251u);
    rot += 64;
    rot = -rot;
    rot -= 64;
  }

  TIME(0x08044250, 0x0804425C, 0x08043AA5u);
  if (TOLD(PlayerCastCeilingSensor((u8)(rot + 128), p), TIME(0x0804425E, 0x08044260, (s32)told > 3 ? 0x08044271u :
                                                             0x08044263u);) <= 3) {
    TIME(0x08044262, 0x08044264, 0x080443F9u);
    TIME(0x080443F8, 0x080443FC, BACK);
    return 0;
  }

  p->moveState |= 2;
  p->moveState &= ~0x1000020;
  p->moveState |= 0x100;
  p->moveState &= ~0x800;

#ifndef MATCHING
  TIME(0x08044270, 0x08044294, 0x08044297u, IW, IW, IW);
  TIME(0x08044296, 0x08044298, p->character <= 2 ? 0x080442ADu : 0x0804429Bu);
  if (p->character > 2) TIME(0x0804429A, 0x0804429C, p->character == 3 ? 0x080442B5u : 0x0804429Fu);
  if (p->character > 3) TIME(0x0804429E, 0x0804429E, 0x08044387u);
#endif
  switch (p->character) {
    case 0:
    case 1:
    case 2:
#ifndef MATCHING
      TIME(0x080442AC, 0x080442B2, 0x080442C5u);
      TIME(0x080442C4, 0x080442D2, !(p->moveState & 0x40) ? 0x08044387u : 0x080442D5u, IW, IW);
      if (p->moveState & 0x40) TIME(0x080442D4, 0x080442D8, 0x08044387u);
#endif
      p->unk40 = 5;
      jumpForce = (p->moveState & 0x40) ? 0x2A0 : 0x4E0;
      break;
    case 3:
      TIME(0x080442B4, 0x080442BC, p->unk38 & 0x80 ? 0x080442DBu : 0x080442BFu, IW);
      if (!(p->unk38 & 0x80)) {
#ifndef MATCHING
        TIME(0x080442BE, 0x080442C2, 0x080442C5u);
        TIME(0x080442C4, 0x080442D2, !(p->moveState & 0x40) ? 0x08044387u : 0x080442D5u, IW, IW);
        if (p->moveState & 0x40) TIME(0x080442D4, 0x080442D8, 0x08044387u);
#endif
        p->unk40 = 85;
        jumpForce = (p->moveState & 0x40) ? 0x2A0 : 0x4E0;
      } else {
        s32 horiz;
        p->unk40 = 91;
        p->moveState &= ~0x2000000;
        p->moveState |= 0x4000000;
        p->moveState &= ~0x100;
        p->charState.amy.unk80 = 2;
        TIME(0x080442DA, 0x08044302, !(p->moveState & 0x40) ? 0x08044315u : 0x08044305u, IW, IW, IW, IW, IW);
        if (p->moveState & 0x40) {
          TIME(0x08044304, 0x0804430A, 0x0804431Du);
          horiz = 0x280;
          jumpForce = 0xC0;
        } else {
          TIME(0x08044314, 0x0804431A, 0x0804431Du);
          horiz = 0x400;
          jumpForce = 0x140;
        }
        TIME(0x0804431C, 0x08044324, !(p->moveState & 1) ? 0x08044359u : 0x08044327u, IW);
        if (p->moveState & 1) {
          TIME(0x08044326, 0x08044352, 0x08044381u, IW, ROM, (u32)(gSineTable[p->unk14 * 4 + 256] >> 6), IW, IW, ROM,
               (u32)(gSineTable[p->unk14 * 4] >> 6));
          p->speedAirX = (-((gSineTable[p->unk14 * 4 + 256] >> 6) * horiz)) >> 8;
          p->speedAirY = (-((gSineTable[p->unk14 * 4] >> 6) * horiz)) >> 8;
        } else {
          TIME(0x08044358, 0x0804437E, 0x08044381u, IW, ROM, (u32)(gSineTable[p->unk14 * 4 + 256] >> 6), IW, IW, ROM,
               (u32)(gSineTable[p->unk14 * 4] >> 6));
          p->speedAirX = ((gSineTable[p->unk14 * 4 + 256] >> 6) * horiz) >> 8;
          p->speedAirY = ((gSineTable[p->unk14 * 4] >> 6) * horiz) >> 8;
        }
        TIME(0x08044380, 0x08044384, 0x08044387u, IW);
      }
      break;
  }

  rot = p->unk14 - 64;
  p->speedAirX += ((gSineTable[rot * 4 + 256] >> 6) * jumpForce) >> 8;
  p->speedAirY += ((gSineTable[rot * 4] >> 6) * jumpForce) >> 8;

  TIME(0x08044386, 0x080443C0, 0x080977E5u, IW, ROM, (u32)(gSineTable[rot * 4 + 256] >> 6), IW, IW, ROM,
       (u32)(gSineTable[rot * 4] >> 6), IW, IW);
  m4aSongNumStart(116);

  TIME(0x080443C2, 0x080443C8, p->character == 3 ? 0x080443F7u : 0x080443CBu, IW);
  if (p->character != 3) {
    TIME(0x080443CA, 0x080443D4, p->moveState & 4 ? 0x080443F1u : 0x080443D7u, IW);
    if (!(p->moveState & 4)) {
      p->moveState |= 4;
      TIME(0x080443D6, 0x080443E0, 0x08045139u, IW);
      PlayerSetHeight(p, 9);
      p->unkE = 6;
      p->unkF = 9;
      TIME(0x080443E2, 0x080443EA, 0x080443F7u, IW, IW);
    } else {
      TIME(0x080443F0, 0x080443F4, 0x080443F7u, IW);
      p->moveState |= 0x10;
    }
  }

#ifndef MATCHING
  if (p->character != 3) TIME(0x080443F6, 0x080443F6, 0x080443F9u);
  TIME(0x080443F8, 0x080443FC, BACK);
#endif
  return 1;
}

// the sounds of grinding on a rail, as Amy and as the others, and of a jump
#define SE_GRINDING 114
#define SE_AMY_GRINDING 134
#define SE_JUMP 116
#define CHARACTER_AMY 3
// the player's bits: in the air, curled up, jumped with the way kept, grinding, and a jump's
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_KEEPS_ITS_WAY 0x10
#define MOVESTATE_IN_WATER 0x40
#define MOVESTATE_JUMPED 0x100
// what the player does: curled up, and Amy's jump
#define CHARSTATE_SPIN 5
#define CHARSTATE_AMY_JUMP 85
// how fast a jump off a rail goes up, in the air and under water
#define RAIL_JUMP 0x4E0
#define RAIL_JUMP_IN_WATER 0x2A0

/** PlayerCheckRailJump, 0x08044400: jump pressed while grinding: the player leaves the rail for the other layer, if
 *  there's room above there, with the grinding's sound stopped and the jump's started, curled up unless it's Amy, and
 *  keeping their speed across. It says whether they jumped. */
s32 PlayerCheckRailJump(struct StagePlayer *p) {
  u8 rot = p->unk14;
  s32 jumpForce = 0;

  if (!(p->unk3A & gUnknown_030060E0[0])) return 0;

  if (gStageFlags & 0x80) {
    rot += 64;
    rot = -rot;
    rot -= 64;
  }

  p->unk27 ^= 1;

  if (PlayerCastCeilingSensor((u8)(rot + 128), p) <= 3) {
    p->unk27 ^= 1;
    return 0;
  }

  if (gStagePlayer.character == CHARACTER_AMY) {
    m4aSongNumStop(SE_AMY_GRINDING);
  } else {
    m4aSongNumStop(SE_GRINDING);
  }

  p->moveState |= MOVESTATE_IN_AIR;
  p->moveState &= ~0x1000020;
  p->moveState |= MOVESTATE_JUMPED;
  p->moveState &= ~0x800;

  gStagePlayer.itemEffect &= ~0x80;

  switch (p->character) {
    case 0:
    case 1:
    case 2:
      p->unk40 = CHARSTATE_SPIN;
      break;
    case CHARACTER_AMY:
      p->unk40 = CHARSTATE_AMY_JUMP;
      break;
  }

  if (p->moveState & MOVESTATE_IN_WATER) {
    jumpForce = RAIL_JUMP_IN_WATER;
  } else {
    jumpForce = RAIL_JUMP;
  }

  rot = p->unk14 - 64;
  p->speedAirY = ((gSineTable[rot * 4] >> 6) * jumpForce) >> 8;

  m4aSongNumStart(SE_JUMP);

  p->bodySprite->s.frameFlags &= ~SPRITE_PRIORITY(3);
  p->bodySprite->s.frameFlags |= SPRITE_PRIORITY(2);
  p->tailSprite->s.frameFlags &= ~SPRITE_PRIORITY(3);
  p->tailSprite->s.frameFlags |= SPRITE_PRIORITY(2);

  if (p->character != CHARACTER_AMY) {
    if (!(p->moveState & MOVESTATE_SPIN_ATTACK)) {
      p->moveState |= MOVESTATE_SPIN_ATTACK;
      PlayerSetHeight(p, 9);
      p->unkE = 6;
      p->unkF = 9;
    } else {
      p->moveState |= MOVESTATE_KEEPS_ITS_WAY;
    }
  }

  return 1;
}

/** PlayerLookUp, 0x0804471C: the first player looking up: once its wait has run out, the camera rises by 2 a frame
 *  until it shows 72 pixels more above, or below with the stage upside down; while it waits, the camera goes back by 2
 *  a frame. */
void PlayerLookUp(struct StagePlayer *p) {
  struct StageCamera *cam = &gStageCamera;

  if (p->unk15 == 0 || --p->unk15 == 0) {
    if (p->playerId == 0) {
      if (!(gStageFlags & 0x80)) {
        if (cam->unk22 + cam->unkE > -72) {
          cam->unk22 -= 2;
        }
      } else {
        if (cam->unk22 + cam->unkE < 72) {
          cam->unk22 += 2;
        }
      }
    }
  } else if (p->playerId == 0) {
    if (cam->unk22 > 0) {
      cam->unk22 -= 2;
    } else if (cam->unk22 < 0) {
      cam->unk22 += 2;
    }
  }
}

/** PlayerCrouchOrRoll, 0x080447A4: down held on the ground. Standing still, the player crouches, and once the first
 *  player's wait has run out the camera lowers by 2 a frame until it shows 60 pixels more below, or above with the stage
 *  upside down; while it waits, the camera goes back by 2 a frame. Moving, anyone but Amy curls into a roll with its
 *  sound, at a roll's height, and for the first player the wait starts again at 120 frames and the camera goes back by 2. */
void PlayerCrouchOrRoll(struct StagePlayer *p) {
  struct StageCamera *cam = &gStageCamera;

  p->unk40 = 2;

  TIME(0x080447A4, 0x080447B8, p->speedGroundX != 0 ? 0x08044835u : 0x080447BBu, IW, IW);
  if (p->speedGroundX == 0) {
#ifndef MATCHING
    TIME(0x080447BA, 0x080447BE, p->unk15 == 0 ? 0x080447CBu : 0x080447C1u, IW);
    if (p->unk15 != 0) TIME(0x080447C0, 0x080447C8, p->unk15 != 1 ? 0x08044819u : 0x080447CBu, IW);
#endif
    if (p->unk15 == 0 || --p->unk15 == 0) {
      TIME(0x080447CA, 0x080447D6, p->playerId != 0 ? 0x08044897u : 0x080447D9u, IW);
      if (p->playerId == 0) {
        TIME(0x080447D8, 0x080447E2, gStageFlags & 0x80 ? 0x08044801u : 0x080447E5u, IW);
        if (!(gStageFlags & 0x80)) {
          TIME(0x080447E4, 0x080447F0, cam->unk22 + cam->unkE >= 60 ? 0x08044897u : 0x080447F3u, IW, IW);
          if (cam->unk22 + cam->unkE < 60) {
            TIME(0x080447F2, 0x080447F4, 0x08044893u, IW);
            TIME(0x08044892, 0x08044892, 0x08044895u);
            TIME(0x08044894, 0x08044894, 0x08044897u, IW);
            cam->unk22 += 2;
          }
        } else {
          TIME(0x08044800, 0x08044810, cam->unk22 + cam->unkE <= -60 ? 0x08044897u : 0x08044813u, IW, IW);
          if (cam->unk22 + cam->unkE > -60) {
            TIME(0x08044812, 0x08044816, 0x08044895u, IW);
            TIME(0x08044894, 0x08044894, 0x08044897u, IW);
            cam->unk22 -= 2;
          }
        }
      }
    } else if (p->playerId == 0) {
#ifndef MATCHING
      TIME(0x08044818, 0x08044824, 0x08044827u, IW);
      TIME(0x08044826, 0x0804482E, cam->unk22 <= 0 ? 0x0804488Fu : 0x08044831u, IW, IW);
      if (cam->unk22 > 0) TIME(0x08044830, 0x08044832, 0x08044895u);
      else TIME(0x0804488E, 0x08044890, cam->unk22 >= 0 ? 0x08044897u : 0x08044893u);
      if (cam->unk22 < 0) TIME(0x08044892, 0x08044892, 0x08044895u);
      if (cam->unk22 != 0) TIME(0x08044894, 0x08044894, 0x08044897u, IW);
#endif
      if (cam->unk22 > 0) {
        cam->unk22 -= 2;
      } else if (cam->unk22 < 0) {
        cam->unk22 += 2;
      }
#ifndef MATCHING
    } else {
      TIME(0x08044818, 0x08044824, 0x08044897u, IW);
#endif
    }
  } else if (p->character != 3) {
    TIME(0x08044834, 0x08044840, 0x08044843u, IW);
    TIME(0x08044842, 0x08044846, 0x080977E5u);
    m4aSongNumStart(109);
    p->moveState |= 4;
    TIME(0x08044848, 0x08044856, 0x08045139u, IW, IW);
    PlayerSetHeight(p, 9);
    p->unkE = 6;
    p->unkF = 9;
    p->unk40 = 5;

    TIME(0x08044858, 0x0804486E, p->playerId != 0 ? 0x08044897u : 0x08044871u, IW, IW, IW, IW);
    if (p->playerId == 0) {
      p->unk15 = 120;
      TIME(0x08044870, 0x0804487A, p->playerId != 0 ? 0x08044897u : 0x0804487Du, IW, IW);
      if (p->playerId == 0) {
#ifndef MATCHING
        TIME(0x0804487C, 0x08044886, cam->unk22 <= 0 ? 0x0804488Fu : 0x08044889u, IW, IW);
        if (cam->unk22 > 0) TIME(0x08044888, 0x0804488C, 0x08044897u, IW);
        else TIME(0x0804488E, 0x08044890, cam->unk22 >= 0 ? 0x08044897u : 0x08044893u);
        if (cam->unk22 < 0) {
          TIME(0x08044892, 0x08044892, 0x08044895u);
          TIME(0x08044894, 0x08044894, 0x08044897u, IW);
        }
#endif
        if (cam->unk22 > 0) {
          cam->unk22 -= 2;
        } else if (cam->unk22 < 0) {
          cam->unk22 += 2;
        }
      }
    }
#ifndef MATCHING
  } else {
    TIME(0x08044834, 0x08044840, 0x08044897u, IW);
#endif
  }
  TIME(0x08044896, 0x0804489A, BACK);
}

/** PlayerLookUpDown, 0x0804489C: handles standing look-up, crouching, and vertical camera shift return. */
void PlayerLookUpDown(struct StagePlayer *p) {
  TIME(0x0804489C, 0x080448AE, (u8)(p->unk40 - 12) <= 1 ? 0x080448B1u : 0x080448DDu, IW);
  if ((u8)(p->unk40 - 12) <= 1) {
    TIME(0x080448B0, 0x080448BA, p->playerId != 0 ? 0x0804499Du : 0x080448BDu, IW);
    if (p->playerId == 0) {
      p->unk15 = 120;
      TIME(0x080448BC, 0x080448C6, 0x080448C9u, IW, IW);
      if (p->playerId == 0) {
        TIME(0x080448C8, 0x080448D2, gStageCamera.unk22 > 0 ? 0x08044981u : 0x080448D5u, IW, IW);
        if (gStageCamera.unk22 > 0) {
          gStageCamera.unk22 -= 2;
          TIME(0x08044980, 0x08044984, 0x0804499Du, IW);
        } else {
          TIME(0x080448D4, 0x080448D4, 0x0804498Du);
          TIME(0x0804498C, 0x0804498E, gStageCamera.unk22 < 0 ? 0x08044991u : 0x0804499Du);
          if (gStageCamera.unk22 < 0) {
            gStageCamera.unk22 += 2;
            TIME(0x08044990, 0x08044994, 0x0804499Du, IW);
          }
        }
      }
    }
    TIME(0x0804499C, 0x080449A0, BACK);
    return;
  }

  TIME(0x080448DC, 0x080448E4, (p->unk38 & 0xC0) == 64 ? 0x08044949u : 0x080448E7u, IW);
  if ((p->unk38 & 0xC0) == 0) {
    TIME(0x080448E6, 0x080448EC, 0x080448F7u);
  } else if ((p->unk38 & 0xC0) == 128) {
    TIME(0x080448E6, 0x080448E8, 0x080448F1u);
    TIME(0x080448F0, 0x080448F2, 0x08044997u);
  } else if ((p->unk38 & 0xC0) != 64) {
    TIME(0x080448E6, 0x080448E8, 0x080448F1u);
    TIME(0x080448F0, 0x080448F4, 0x0804499Du);
  }
  switch (p->unk38 & 0xC0) {
    case 0:
      TIME(0x080448F6, 0x08044900, p->playerId != 0 ? 0x0804492Du : 0x08044903u, IW);
      if (p->playerId == 0) {
        p->unk15 = 120;
        TIME(0x08044902, 0x0804490C, 0x0804490Fu, IW, IW);
        if (p->playerId == 0) {
          TIME(0x0804490E, 0x08044918, gStageCamera.unk22 > 0 ? 0x0804491Bu : 0x08044925u, IW, IW);
          if (gStageCamera.unk22 > 0) {
            gStageCamera.unk22 -= 2;
            TIME(0x0804491A, 0x0804491C, 0x0804492Bu);
            TIME(0x0804492A, 0x0804492A, 0x0804492Du, IW);
          } else {
            TIME(0x08044924, 0x08044926, gStageCamera.unk22 < 0 ? 0x08044929u : 0x0804492Du);
            if (gStageCamera.unk22 < 0) {
              gStageCamera.unk22 += 2;
              TIME(0x08044928, 0x0804492A, 0x0804492Du, IW);
            }
          }
        }
      }
      TIME(0x0804492C, 0x08044936, (s8)p->unk40 == 2 ? 0x08044939u : 0x0804493Fu, IW);
      if ((s8)p->unk40 == 2) {
        p->unk40 = 3;
        TIME(0x08044938, 0x0804493C, 0x0804499Du, IW);
      } else {
        TIME(0x0804493E, 0x08044940, (s8)p->unk40 == 10 ? 0x08044943u : 0x0804499Du);
        if ((s8)p->unk40 == 10) {
          p->unk40 = 11;
          TIME(0x08044942, 0x08044946, 0x0804499Du, IW);
        }
      }
      break;
    case 0x40:
      TIME(0x08044948, 0x0804494E, p->speedGroundX == 0 ? 0x08044951u : 0x0804495Du, IW);
      if (p->speedGroundX == 0) {
        p->unk40 = 10;
        TIME(0x08044950, 0x08044954, 0x0804495Bu, IW);
        PlayerLookUp(p);
        TIME(0x0804495A, 0x0804495A, 0x0804499Du);
      } else {
        TIME(0x0804495C, 0x08044966, p->playerId != 0 ? 0x0804499Du : 0x08044969u, IW);
        if (p->playerId == 0) {
          p->unk15 = 120;
          TIME(0x08044968, 0x08044972, 0x08044975u, IW, IW);
          if (p->playerId == 0) {
            TIME(0x08044974, 0x0804497E, gStageCamera.unk22 > 0 ? 0x08044981u : 0x0804498Du, IW, IW);
            if (gStageCamera.unk22 > 0) {
              gStageCamera.unk22 -= 2;
              TIME(0x08044980, 0x08044984, 0x0804499Du, IW);
            } else {
              TIME(0x0804498C, 0x0804498E, gStageCamera.unk22 < 0 ? 0x08044991u : 0x0804499Du);
              if (gStageCamera.unk22 < 0) {
                gStageCamera.unk22 += 2;
                TIME(0x08044990, 0x08044994, 0x0804499Du, IW);
              }
            }
          }
        }
      }
      break;
    case 0x80:
      TIME(0x08044996, 0x08044996, 0x0804499Du);
      PlayerCrouchOrRoll(p);
      break;
  }
  TIME(0x0804499C, 0x080449A0, BACK);
}

/** PlayerWaterUpdate, 0x08044A38: updates player underwater state, physics constants, drowning countdown, and bubbles. */
void PlayerWaterUpdate(struct StagePlayer *p) {
  p->moveState &= ~0x1000;

  TIME(0x08044A38, 0x08044A4E, gStageWater.currentWaterLevel >= 0 ? 0x08044A53u : 0x08044A51u, IW, IW, IW);
  if (gStageWater.currentWaterLevel >= 0) {
    TIME(0x08044A52, 0x08044A5E, (p->y >> 8) - 4 >= gStageWater.currentWaterLevel ? 0x08044A63u : 0x08044A61u, IW, IW);
    if ((p->y >> 8) - 4 < gStageWater.currentWaterLevel) TIME(0x08044A60, 0x08044A60, 0x08044C45u);
  } else {
    TIME(0x08044A50, 0x08044A50, 0x08044C45u);
  }
  if (gStageWater.currentWaterLevel >= 0 && (p->y >> 8) - 4 >= gStageWater.currentWaterLevel) {
    TIME(0x08044A62, 0x08044A6E, (p->moveState & 0x40) ? 0x08044ACBu : 0x08044A71u);
    if (!(p->moveState & 0x40)) {
      p->moveState |= 0x40;
      p->moveState |= 0x1000;
      p->speedAirX >>= 1;
      p->speedAirY >>= 2;
      TIME(0x08044A70, 0x08044A96, p->character != 2 ? 0x08044AA7u : 0x08044A99u, IW, IW, IW, IW, IW, IW);
      if (p->character == 2)
        TIME(0x08044A98, 0x08044AA4, (s8)p->unk3D == 9 ? 0x08044ACBu : 0x08044AA7u, IW);
      if (p->character != 2 || (s8)p->unk3D != 9) {
        TIME(0x08044AA6, 0x08044AB2, (s8)p->unk5C > 0 ? 0x08044ACBu : 0x08044AB5u, IW);
        if ((s8)p->unk5C <= 0) {
          p->unk5C = 10;
          TIME(0x08044AB4, 0x08044AC2, 0x0804C879u, IW, IW, IW);
          CreateWaterSplash(p->x >> 8, gStageWater.currentWaterLevel);
          TIME(0x08044AC4, 0x08044AC8, 0x080977E5u);
          m4aSongNumStart(190);
        }
      }
    }

    TIME(0x08044ACA, 0x08044AD4, (p->moveState & 0x2000) ? 0x08044AEDu : 0x08044AD7u, IW);
    if (!(p->moveState & 0x2000)) {
      p->unk2C = 0x240;
      p->unk30 = 4;
      p->unk34 = 48;
      TIME(0x08044AD6, 0x08044AE2, 0x08044AF9u, IW, IW);
    } else {
      p->unk2C = 0x3C0;
      p->unk30 = 18;
      p->unk34 = 96;
      TIME(0x08044AEC, 0x08044AF6, 0x08044AF9u, IW, IW);
    }

    p->unk5B--;
    TIME(0x08044AF8, 0x08044B0A, (s8)p->unk5B > 0 ? 0x08044BE1u : 0x08044B0Du, IW, IW, IW);
    if ((s8)p->unk5B <= 0) {
      u8 air = p->unk5A;
      p->unk5A = air - 1;
      TIME(0x08044B0C, 0x08044B20, (u8)(air - 2) > 10 ? 0x08044BB3u : 0x08044B23u, IW, IW);
      if ((u8)(air - 2) <= 10) {
        static const u32 airTargets_[11] = {
          0x08044BABu, 0x08044BB3u, 0x08044BA1u, 0x08044BB3u, 0x08044B97u, 0x08044BB3u,
          0x08044B8Du, 0x08044BB3u, 0x08044B83u, 0x08044B5Du, 0x08044B79u
        };
        TIME(0x08044B22, 0x08044B2A, airTargets_[(u8)(air - 2)], ROM);
      }
      switch ((s8)(air - 2)) {
        case 9:
          TIME(0x08044B5C, 0x08044B68, p->playerId != 0 ? 0x08044BB3u : 0x08044B6Bu, IW);
          if (p->playerId == 0) {
            gUnknown_03005040[4] = 16;
            TIME(0x08044B6A, 0x08044B70, 0x08044BB3u, IW);
          }
          break;
        case 10:
          TIME(0x08044B78, 0x08044B7E, 0x0804BF3Du);
          CreateDrowningCountdown(p, 5);
          TIME(0x08044B80, 0x08044B80, 0x08044BB3u);
          break;
        case 8:
          TIME(0x08044B82, 0x08044B88, 0x0804BF3Du);
          CreateDrowningCountdown(p, 4);
          TIME(0x08044B8A, 0x08044B8A, 0x08044BB3u);
          break;
        case 6:
          TIME(0x08044B8C, 0x08044B92, 0x0804BF3Du);
          CreateDrowningCountdown(p, 3);
          TIME(0x08044B94, 0x08044B94, 0x08044BB3u);
          break;
        case 4:
          TIME(0x08044B96, 0x08044B9C, 0x0804BF3Du);
          CreateDrowningCountdown(p, 2);
          TIME(0x08044B9E, 0x08044B9E, 0x08044BB3u);
          break;
        case 2:
          TIME(0x08044BA0, 0x08044BA6, 0x0804BF3Du);
          CreateDrowningCountdown(p, 1);
          TIME(0x08044BA8, 0x08044BA8, 0x08044BB3u);
          break;
        case 0:
          TIME(0x08044BAA, 0x08044BB0, 0x0804BF3Du);
          CreateDrowningCountdown(p, 0);
          break;
      }

      TIME(0x08044BB2, 0x08044BB8, (s8)p->unk5A >= 0 ? 0x08044BDDu : 0x08044BBBu, IW);
      if ((s8)p->unk5A < 0) {
        p->moveState |= 0x80;
        p->speedAirY = 0;
        TIME(0x08044BBA, 0x08044BD4, 0x0804BFF9u, IW, IW, IW, IW, IW);
        CreateAirBubble(p->x, p->y - 0xC00, 0, 1);
        TIME(0x08044BD6, 0x08044BDA, 0x0804C399u);
        PlayerDrown(p);
      }
      p->unk5B = 60;
      TIME(0x08044BDC, 0x08044BDE, 0x08044BE1u, IW);
    }

    TIME(0x08044BE0, 0x08044BEA, (gUnknown_03005120 & 0xF) == 0 ? 0x08044BEFu : 0x08044BEDu, IW);
    if ((gUnknown_03005120 & 0xF) != 0) {
      TIME(0x08044BEC, 0x08044BEC, 0x08044CF1u);
    } else {
      u32 oldRng = gPseudoRandom;
      gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
      TIME(0x08044BEE, 0x08044C04, (gPseudoRandom & 0x300) != 0 ? 0x08044CF1u : 0x08044C07u, IW, oldRng, IW);
      if ((gPseudoRandom & 0x300) == 0) {
        s32 bx = (p->moveState & 1) ? -0x400 : 0x400;
        TIME(0x08044C06, 0x08044C12, (p->moveState & 1) ? 0x08044C15u : 0x08044C17u, IW);
        if (p->moveState & 1) TIME(0x08044C14, 0x08044C14, 0x08044C17u);
        TIME(0x08044C16, 0x08044C26, 0x0804BFF9u, IW, IW);
        CreateAirBubble(p->x + bx, p->y - 0x400, 0, 0);
        TIME(0x08044C28, 0x08044C28, 0x08044CF1u);
      }
    }
  } else {
    TIME(0x08044C44, 0x08044C50, (p->moveState & 0x40) ? 0x08044C53u : 0x08044CA7u, IW);
    if (p->moveState & 0x40) {
      p->moveState &= ~0x40;
      p->moveState |= 0x1000;
      p->speedAirY <<= 1;
      TIME(0x08044C52, 0x08044C72, p->character != 2 ? 0x08044C83u : 0x08044C75u, IW, IW, IW, IW);
      if (p->character == 2)
        TIME(0x08044C74, 0x08044C80, (s8)p->unk3D == 9 ? 0x08044CA7u : 0x08044C83u, IW);
      if (p->character != 2 || (s8)p->unk3D != 9) {
        TIME(0x08044C82, 0x08044C8E, (s8)p->unk5C > 0 ? 0x08044CA7u : 0x08044C91u, IW);
        if ((s8)p->unk5C <= 0) {
          p->unk5C = 10;
          TIME(0x08044C90, 0x08044C9E, 0x0804C879u, IW, IW, IW);
          CreateWaterSplash(p->x >> 8, gStageWater.currentWaterLevel);
          TIME(0x08044CA0, 0x08044CA4, 0x080977E5u);
          m4aSongNumStart(190);
        }
      }
    }

    TIME(0x08044CA6, 0x08044CB0, (p->moveState & 0x2000) ? 0x08044CC1u : 0x08044CB3u, IW);
    if (!(p->moveState & 0x2000)) {
      p->unk2C = 0x480;
      p->unk30 = 8;
      p->unk34 = 96;
      TIME(0x08044CB2, 0x08044CBE, 0x08044CCDu, IW, IW);
    } else {
      p->unk2C = 0x780;
      p->unk30 = 36;
      p->unk34 = 192;
      TIME(0x08044CC0, 0x08044CCA, 0x08044CCDu, IW, IW);
    }

    p->unk5B = 60;
    p->unk5A = 30;
    TIME(0x08044CCC, 0x08044CE8, p->playerId != 0 ? 0x08044CF1u : 0x08044CEBu, IW, IW, IW, IW);
    if (p->playerId == 0) {
      TIME(0x08044CEA, 0x08044CEE, 0x080978B1u);
      m4aSongNumStop(27);
    }
  }

  TIME(0x08044CF0, 0x08044CFC, (p->itemEffect & 4) ? 0x08044CFFu : 0x08044D11u, IW);
  if (p->itemEffect & 4) {
    p->unk2C <<= 1;
    p->unk30 <<= 1;
    p->unk34 <<= 1;
    TIME(0x08044CFE, 0x08044D0E, 0x08044D29u, IW, IW, IW, IW, IW);
    TIME(0x08044D28, 0x08044D28, 0x08044D2Bu, IW);
  } else {
    TIME(0x08044D10, 0x08044D16, (p->itemEffect & 0x10) ? 0x08044D19u : 0x08044D2Bu);
    if (p->itemEffect & 0x10) {
      p->unk2C >>= 2;
      p->unk30 >>= 2;
      p->unk34 >>= 2;
      TIME(0x08044D18, 0x08044D28, 0x08044D2Bu, IW, IW, IW, IW, IW, IW);
    }
  }

  TIME(0x08044D2A, 0x08044D32, (s8)p->unk5C == 0 ? 0x08044D39u : 0x08044D35u, IW, IW);
  if ((s8)p->unk5C != 0) {
    p->unk5C--;
    TIME(0x08044D34, 0x08044D36, 0x08044D39u, IW);
  }
  TIME(0x08044D38, 0x08044D3C, BACK);
}


/** PlayerSensorPairDown, 0x08046EAC: how far the ground is under the player's two feet, the nearer of the two, which
 *  way it turns there and the farther in `out`; going up, the platforms one passes through are left out. */
s32 PlayerSensorPairDown(struct StagePlayer *p, u8 *rot, s32 *out) {
  u8 rotLocal;
  s32 outLocal;
  u8 firstRot, secondRot;
  s32 pos, other;
  s32 pos2, other2;
  u32 layer;
  s32 first, second;
  s32 result;

  TIME(0x08046EAC, 0x08046EC0, rot == NULL ? 0x08046EC3u : 0x08046EC5u);
  if (rot == NULL) {
    rot = &rotLocal;
    TIME(0x08046EC2, 0x08046EC2, 0x08046EC5u);
  }
  TIME(0x08046EC4, 0x08046EC6, out == NULL ? 0x08046EC9u : 0x08046ECBu);
  if (out == NULL) {
    out = &outLocal;
    TIME(0x08046EC8, 0x08046EC8, 0x08046ECBu);
  }
#ifndef MATCHING
  // the console's work memory where the Dreamport keeps it, and otherwise a local, which the original keeps on its
  // stack: a computer can give a local an address past the work memory's, between it and the cartridge's
  u32 rotAt = (uintptr_t)rot - EW < 0x40000u || (uintptr_t)rot - IW < 0x8000u ? (u32)(uintptr_t)rot : IW;
  u32 outAt = (uintptr_t)out - EW < 0x40000u || (uintptr_t)out - IW < 0x8000u ? (u32)(uintptr_t)out : IW;
#endif

  pos = (p->y >> 8) + p->unkF;
  other = (p->x >> 8) - (2 + p->unkE);
  layer = p->unk27;
  TIME(0x08046ECA, 0x08046EEE, p->speedAirY < 0 ? 0x08046EF1u : 0x08046EF5u, IW, IW, IW, IW, IW, IW);
  if (p->speedAirY < 0) {
    layer |= 0x80;
    TIME(0x08046EF0, 0x08046EF2, 0x08046EF5u);
  }
  TIME(0x08046EF4, 0x08046F08, 0x0803FA41u);
  first = PlayerSensorCast(pos, other, layer, 8, &firstRot, CODE(GetTileHeightAndRotation));
  pos2 = (p->y >> 8) + p->unkF;
  other2 = (p->x >> 8) + (2 + p->unkE);
  layer = p->unk27;
  TIME(0x08046F0A, 0x08046F2E, p->speedAirY < 0 ? 0x08046F31u : 0x08046F35u, IW, IW, IW, IW, IW, IW);
  if (p->speedAirY < 0) {
    layer |= 0x80;
    TIME(0x08046F30, 0x08046F32, 0x08046F35u);
  }
  TIME(0x08046F34, 0x08046F44, 0x0803FA41u);
  second = PlayerSensorCast(pos2, other2, layer, 8, &secondRot, CODE(GetTileHeightAndRotation));
  TIME(0x08046F46, 0x08046F4A, first < second ? 0x08046F4Du : 0x08046F5Du);
  if (first < second) {
    result = first;
    *rot = firstRot;
    *out = second;
    TIME(0x08046F4C, 0x08046F56, 0x08046F65u, IW, rotAt, outAt);
  } else {
    result = second;
    *rot = secondRot;
    *out = first;
    TIME(0x08046F5C, 0x08046F62, 0x08046F65u, IW, rotAt, outAt);
  }
  TIME(0x08046F64, 0x08046F74, BACK);
  return result;
}

/** PlayerSensorPairLeft, 0x08042590: how far a wall is to the player's left at its head and its feet, the nearer of
 *  the two, which way it turns there and the farther in `out`; rising fast, the platforms one passes through count. */
s32 PlayerSensorPairLeft(struct StagePlayer *p, u8 *rot, s32 *out) {
  u8 rotLocal;
  s32 outLocal;
  u8 firstRot, secondRot;
  s32 pos, other;
  s32 pos2, other2;
  u32 layer;
  s32 first, second;
  s32 result;

#ifndef MATCHING
  TIME(0x08042590, 0x080425A4, rot != NULL ? 0x080425A9u : 0x080425A7u);
  if (rot == NULL) TIME(0x080425A6, 0x080425A6, 0x080425A9u);
  TIME(0x080425A8, 0x080425AA, out != NULL ? 0x080425AFu : 0x080425ADu);
  if (out == NULL) TIME(0x080425AC, 0x080425AC, 0x080425AFu);
#endif
  if (rot == NULL) rot = &rotLocal;
  if (out == NULL) out = &outLocal;

  pos = (p->x >> 8) - (2 + p->unkE);
  other = (p->y >> 8) - p->unkF;
  layer = p->unk27;
#ifndef MATCHING
  TIME(0x080425AE, 0x080425D4, p->speedAirY >= 0x300 ? 0x080425DBu : 0x080425D7u, IW, IW, IW, IW, IW, IW);
  if (p->speedAirY < 0x300) TIME(0x080425D6, 0x080425D8, 0x080425DBu);
#endif
  if (p->speedAirY < 0x300) layer |= 0x80;
  TIME(0x080425DA, 0x080425F0, 0x0803FA41u);
  first = PlayerSensorCast(pos, other, layer, -8, &firstRot, CODE(GetTileWidthAndRotation));
  pos2 = (p->x >> 8) - (2 + p->unkE);
  other2 = (p->y >> 8) + p->unkF;
  layer = p->unk27;
#ifndef MATCHING
  TIME(0x080425F2, 0x08042618, p->speedAirY >= 0x300 ? 0x0804261Fu : 0x0804261Bu, IW, IW, IW, IW, IW, IW);
  if (p->speedAirY < 0x300) TIME(0x0804261A, 0x0804261C, 0x0804261Fu);
#endif
  if (p->speedAirY < 0x300) layer |= 0x80;
  TIME(0x0804261E, 0x08042630, 0x0803FA41u);
  second = PlayerSensorCast(pos2, other2, layer, -8, &secondRot, CODE(GetTileWidthAndRotation));
  TIME(0x08042632, 0x08042636, first >= second ? 0x0804264Du : 0x08042639u);
  if (first < second) {
    TIME(0x08042638, 0x08042642, 0x08042655u, IW, IW, IW);
    result = first;
    *rot = firstRot;
    *out = second;
  } else {
    TIME(0x0804264C, 0x08042652, 0x08042655u, IW, IW, IW);
    result = second;
    *rot = secondRot;
    *out = first;
  }
  TIME(0x08042654, 0x08042664, BACK);
  return result;
}

/** PlayerSensorPairUp, 0x0804273C: how far the ceiling is over the player's two sides, the nearer of the two, which
 *  way it turns there and the farther in `out`; rising fast, the platforms one passes through count. */
s32 PlayerSensorPairUp(struct StagePlayer *p, u8 *rot, s32 *out) {
  u8 rotLocal;
  s32 outLocal;
  u8 firstRot, secondRot;
  s32 pos, other;
  s32 pos2, other2;
  u32 layer;
  s32 first, second;
  s32 result;

  TIME(0x0804273C, 0x08042750, rot == NULL ? 0x08042753u : 0x08042755u);
  if (rot == NULL) {
    rot = &rotLocal;
    TIME(0x08042752, 0x08042752, 0x08042755u);
  }
  TIME(0x08042754, 0x08042756, out == NULL ? 0x08042759u : 0x0804275Bu);
  if (out == NULL) {
    out = &outLocal;
    TIME(0x08042758, 0x08042758, 0x0804275Bu);
  }

  pos = (p->y >> 8) - p->unkF;
  other = (p->x >> 8) - (2 + p->unkE);
  layer = p->unk27;
  TIME(0x0804275A, 0x08042780, p->speedAirY < 0x300 ? 0x08042783u : 0x08042787u, IW, IW, IW, IW, IW, IW);
  if (p->speedAirY < 0x300) {
    layer |= 0x80;
    TIME(0x08042782, 0x08042784, 0x08042787u);
  }
  TIME(0x08042786, 0x0804279C, 0x0803FA41u);
  first = PlayerSensorCast(pos, other, layer, -8, &firstRot, CODE(GetTileHeightAndRotation));
  pos2 = (p->y >> 8) - p->unkF;
  other2 = (p->x >> 8) + (2 + p->unkE);
  layer = p->unk27;
  TIME(0x0804279E, 0x080427C4, p->speedAirY < 0x300 ? 0x080427C7u : 0x080427CBu, IW, IW, IW, IW, IW, IW);
  if (p->speedAirY < 0x300) {
    layer |= 0x80;
    TIME(0x080427C6, 0x080427C8, 0x080427CBu);
  }
  TIME(0x080427CA, 0x080427DC, 0x0803FA41u);
  second = PlayerSensorCast(pos2, other2, layer, -8, &secondRot, CODE(GetTileHeightAndRotation));
  TIME(0x080427DE, 0x080427E2, first < second ? 0x080427E5u : 0x080427F9u);
  if (first < second) {
    result = first;
    *rot = firstRot;
    *out = second;
    TIME(0x080427E4, 0x080427EE, 0x08042801u, IW, (u32)rot, (u32)out);
  } else {
    result = second;
    *rot = secondRot;
    *out = first;
    TIME(0x080427F8, 0x080427FE, 0x08042801u, IW, (u32)rot, (u32)out);
  }
  TIME(0x08042800, 0x08042810, BACK);
  return result;
}

/** PlayerSensorPairRight, 0x08042668: how far a wall is to the player's right at its head and its feet, the nearer
 *  of the two, which way it turns there and the farther in `out`; rising fast, the platforms one passes through count. */
s32 PlayerSensorPairRight(struct StagePlayer *p, u8 *rot, s32 *out) {
  u8 rotLocal;
  s32 outLocal;
  u8 firstRot, secondRot;
  s32 pos, other;
  s32 pos2, other2;
  u32 layer;
  s32 first, second;
  s32 result;

#ifndef MATCHING
  TIME(0x08042668, 0x0804267C, rot != NULL ? 0x08042681u : 0x0804267Fu);
  if (rot == NULL) TIME(0x0804267E, 0x0804267E, 0x08042681u);
  TIME(0x08042680, 0x08042682, out != NULL ? 0x08042687u : 0x08042685u);
  if (out == NULL) TIME(0x08042684, 0x08042684, 0x08042687u);
#endif
  if (rot == NULL) rot = &rotLocal;
  if (out == NULL) out = &outLocal;

  pos = (p->x >> 8) + (2 + p->unkE);
  other = (p->y >> 8) - p->unkF;
  layer = p->unk27;
#ifndef MATCHING
  TIME(0x08042686, 0x080426AC, p->speedAirY >= 0x300 ? 0x080426B3u : 0x080426AFu, IW, IW, IW, IW, IW, IW);
  if (p->speedAirY < 0x300) TIME(0x080426AE, 0x080426B0, 0x080426B3u);
#endif
  if (p->speedAirY < 0x300) layer |= 0x80;
  TIME(0x080426B2, 0x080426C6, 0x0803FA41u);
  first = PlayerSensorCast(pos, other, layer, 8, &firstRot, CODE(GetTileWidthAndRotation));
  pos2 = (p->x >> 8) + (2 + p->unkE);
  other2 = (p->y >> 8) + p->unkF;
  layer = p->unk27;
#ifndef MATCHING
  TIME(0x080426C8, 0x080426EE, p->speedAirY >= 0x300 ? 0x080426F5u : 0x080426F1u, IW, IW, IW, IW, IW, IW);
  if (p->speedAirY < 0x300) TIME(0x080426F0, 0x080426F2, 0x080426F5u);
#endif
  if (p->speedAirY < 0x300) layer |= 0x80;
  TIME(0x080426F4, 0x08042704, 0x0803FA41u);
  second = PlayerSensorCast(pos2, other2, layer, 8, &secondRot, CODE(GetTileWidthAndRotation));
  TIME(0x08042706, 0x0804270A, first >= second ? 0x08042721u : 0x0804270Du);
  if (first < second) {
    TIME(0x0804270C, 0x08042716, 0x08042729u, IW, IW, IW);
    result = first;
    *rot = firstRot;
    *out = second;
  } else {
    TIME(0x08042720, 0x08042726, 0x08042729u, IW, IW, IW);
    result = second;
    *rot = secondRot;
    *out = first;
  }
  TIME(0x08042728, 0x08042738, BACK);
  return result;
}

/** PlayerCastCeilingSensor, 0x08043AA4: how far the ceiling is from the player in the direction given, rounded to
 *  its quarter of a turn, through the pair of sensors that faces that way. */
s32 PlayerCastCeilingSensor(u8 angle, struct StagePlayer *p) {
  u8 rot[4];
  s32 outs[4];
  s32 result = 0;
  s32 quarter, side;
#ifdef MATCHING
  // the original's compiler kept what the sensor found in r3
  register s32 found asm("r3");
#else
  s32 found;
#endif

  p->unk19 = angle;
  p->unk18 = angle;

  quarter = (angle + 0x20) & 0xC0;
#ifdef MATCHING
  // and shifted the quarter as a signed number
  asm("asr %0, %1, #6" : "=r"(side) : "r"(quarter));
#else
  side = quarter >> 6;
#endif

  switch (side) {
    case 0: {
      u8 *at = rot;
      u8 turn;
      TIME(0x08043AA4, 0x08043ABE, 0x08043AC1u, IW, IW);
      TIME(0x08043AC0, 0x08043AC2, 0x08043AC5u);
      TIME(0x08043AC4, 0x08043AC6, 0x08043AD5u);
      TIME(0x08043AD4, 0x08043ADE, 0x08046EADu);
      found = PlayerSensorPairDown(p, at, &outs[0]);
      turn = *at;
#ifndef MATCHING
      TIME(0x08043AE0, 0x08043AEA, turn & 1 ? 0x08043B4Bu : 0x08043AEDu, IW);
      if (turn & 1) TIME(0x08043B4A, 0x08043B4C, 0x08043B63u, IW);
      if (!(turn & 1)) TIME(0x08043AEC, 0x08043AEC, 0x08043B4Fu);
      if (!(turn & 1)) TIME(0x08043B4E, 0x08043B58, !(gStageFlags & 0x80) ? 0x08043B63u : 0x08043B5Bu, IW);
      if (!(turn & 1) && (gStageFlags & 0x80)) TIME(0x08043B5A, 0x08043B60, 0x08043B63u, IW);
      TIME(0x08043B62, 0x08043B62, 0x08043B65u);
#endif
      // the way the ceiling turns there, which nothing after reads
      if (rot[0] & 1) {
        *at = result;
      } else if (gStageFlags & 0x80) {
        s32 upside = -0x80 - turn;
        *at = upside;
      }
      result = found;
    } break;
    case 1: {
      u8 *at = rot;
      u8 turn;
      TIME(0x08043AA4, 0x08043ABE, 0x08043AEFu, IW, IW);
      TIME(0x08043AEE, 0x08043AF8, 0x08042591u);
      found = PlayerSensorPairLeft(p, at, &outs[1]);
      turn = *at;
#ifndef MATCHING
      TIME(0x08043AFA, 0x08043B02, !(turn & 1) ? 0x08043B09u : 0x08043B05u, IW);
      if (turn & 1) TIME(0x08043B04, 0x08043B06, 0x08043B63u, IW);
      if (!(turn & 1)) TIME(0x08043B08, 0x08043B12, !(gStageFlags & 0x80) ? 0x08043B63u : 0x08043B15u, IW);
      if (!(turn & 1) && (gStageFlags & 0x80)) TIME(0x08043B14, 0x08043B1C, 0x08043B63u, IW);
      TIME(0x08043B62, 0x08043B62, 0x08043B65u);
#endif
      // the way the ceiling turns there, which nothing after reads
      if (turn & 1) {
        *at = result;
      } else if (gStageFlags & 0x80) {
        s32 upside = -0x80 - turn;
        *at = upside;
      }
      result = found;
    } break;
    case 2: {
      u8 *at = rot;
      u8 turn;
      TIME(0x08043AA4, 0x08043ABE, 0x08043AC1u, IW, IW);
      TIME(0x08043AC0, 0x08043AC2, 0x08043ACBu);
      TIME(0x08043ACA, 0x08043ACC, 0x08043B25u);
      TIME(0x08043B24, 0x08043B2E, 0x0804273Du);
      found = PlayerSensorPairUp(p, at, &outs[2]);
      turn = *at;
#ifndef MATCHING
      TIME(0x08043B30, 0x08043B30, 0x08043AE1u);
      TIME(0x08043AE0, 0x08043AEA, turn & 1 ? 0x08043B4Bu : 0x08043AEDu, IW);
      if (turn & 1) TIME(0x08043B4A, 0x08043B4C, 0x08043B63u, IW);
      if (!(turn & 1)) TIME(0x08043AEC, 0x08043AEC, 0x08043B4Fu);
      if (!(turn & 1)) TIME(0x08043B4E, 0x08043B58, !(gStageFlags & 0x80) ? 0x08043B63u : 0x08043B5Bu, IW);
      if (!(turn & 1) && (gStageFlags & 0x80)) TIME(0x08043B5A, 0x08043B60, 0x08043B63u, IW);
      TIME(0x08043B62, 0x08043B62, 0x08043B65u);
#endif
      // the way the ceiling turns there, which nothing after reads
      if (turn & 1) {
        *at = result;
      } else if (gStageFlags & 0x80) {
        s32 upside = -0x80 - turn;
        *at = upside;
      }
      result = found;
    } break;
    case 3: {
      u8 *at = rot;
      u8 turn;
      TIME(0x08043AA4, 0x08043ABE, 0x08043AC1u, IW, IW);
      TIME(0x08043AC0, 0x08043AC2, 0x08043ACBu);
      TIME(0x08043ACA, 0x08043ACC, 0x08043ACFu);
      TIME(0x08043ACE, 0x08043AD0, 0x08043B33u);
      TIME(0x08043B32, 0x08043B3C, 0x08042669u);
      found = PlayerSensorPairRight(p, at, &outs[3]);
      turn = *at;
#ifndef MATCHING
      TIME(0x08043B3E, 0x08043B48, !(turn & 1) ? 0x08043B4Fu : 0x08043B4Bu, IW);
      if (turn & 1) TIME(0x08043B4A, 0x08043B4C, 0x08043B63u, IW);
      if (!(turn & 1)) TIME(0x08043B4E, 0x08043B58, !(gStageFlags & 0x80) ? 0x08043B63u : 0x08043B5Bu, IW);
      if (!(turn & 1) && (gStageFlags & 0x80)) TIME(0x08043B5A, 0x08043B60, 0x08043B63u, IW);
      TIME(0x08043B62, 0x08043B62, 0x08043B65u);
#endif
      // the way the ceiling turns there, which nothing after reads
      if (turn & 1) {
        *at = result;
      } else if (gStageFlags & 0x80) {
        s32 upside = -0x80 - turn;
        *at = upside;
      }
      result = found;
    } break;
  }

  TIME(0x08043B64, 0x08043B6C, BACK);
  return result;
}

void PlayerUpdateAirInput(struct StagePlayer *p);

/** PlayerSensorPairUpTurned, 0x08046DB4: the ceiling over the player as PlayerSensorPairUp finds it, with the way it
 *  turns put right: none on a flat tile, and turned over when the stage is upside down. */
s32 PlayerSensorPairUpTurned(struct StagePlayer *p, u8 *rot, s32 *out) {
  s32 result;
  u8 rotLocal;
  s32 outLocal;
  s32 turn;

  TIME(0x08046DB4, 0x08046DBC, rot == NULL ? 0x08046DBFu : 0x08046DC1u);
  if (rot == NULL) {
    rot = &rotLocal;
    TIME(0x08046DBE, 0x08046DBE, 0x08046DC1u);
  }
  TIME(0x08046DC0, 0x08046DC2, out == NULL ? 0x08046DC5u : 0x08046DC7u);
  if (out == NULL) {
    out = &outLocal;
    TIME(0x08046DC4, 0x08046DC4, 0x08046DC7u);
  }

  TIME(0x08046DC6, 0x08046DCA, 0x0804273Du);
  result = PlayerSensorPairUp(p, rot, out);
  turn = *rot;
  TIME(0x08046DCC, 0x08046DD6, (turn & 1) ? 0x08046DD9u : 0x08046DDDu, IW);
  if (turn & 1) {
    *rot = 0;
    TIME(0x08046DD8, 0x08046DDA, 0x08046DEFu);
    TIME(0x08046DEE, 0x08046DEE, 0x08046DF1u, IW);
  } else {
    TIME(0x08046DDC, 0x08046DE6, (gStageFlags & 0x80) ? 0x08046DE9u : 0x08046DF1u, IW);
    if (gStageFlags & 0x80) {
      s32 upside = -0x80;
      upside -= turn;
      *rot = upside;
      TIME(0x08046DE8, 0x08046DEE, 0x08046DF1u, IW);
    }
  }
  TIME(0x08046DF0, 0x08046DF8, BACK);
  return result;
}

/** PlayerSensorPairDownTurned, 0x08046E00: the ground under the player as PlayerSensorPairDown finds it, with the way
 *  it turns put right: none on a flat tile, and turned over when the stage is upside down. */
s32 PlayerSensorPairDownTurned(struct StagePlayer *p, u8 *rot, s32 *out) {
  s32 result;
  u8 rotLocal;
  s32 outLocal;
  s32 turn;

  TIME(0x08046E00, 0x08046E08, rot == NULL ? 0x08046E0Bu : 0x08046E0Du);
  if (rot == NULL) {
    rot = &rotLocal;
    TIME(0x08046E0A, 0x08046E0A, 0x08046E0Du);
  }
  TIME(0x08046E0C, 0x08046E0E, out == NULL ? 0x08046E11u : 0x08046E13u);
  if (out == NULL) {
    out = &outLocal;
    TIME(0x08046E10, 0x08046E10, 0x08046E13u);
  }

  TIME(0x08046E12, 0x08046E16, 0x08046EADu);
  result = PlayerSensorPairDown(p, rot, out);
  turn = *rot;
  TIME(0x08046E18, 0x08046E22, (turn & 1) ? 0x08046E25u : 0x08046E29u, IW);
  if (turn & 1) {
    *rot = 0;
    TIME(0x08046E24, 0x08046E26, 0x08046E3Bu);
    TIME(0x08046E3A, 0x08046E3A, 0x08046E3Du, IW);
  } else {
    TIME(0x08046E28, 0x08046E32, (gStageFlags & 0x80) ? 0x08046E35u : 0x08046E3Du, IW);
    if (gStageFlags & 0x80) {
      s32 upside = -0x80;
      upside -= turn;
      *rot = upside;
      TIME(0x08046E34, 0x08046E3A, 0x08046E3Du, IW);
    }
  }
  TIME(0x08046E3C, 0x08046E44, BACK);
  return result;
}

/** PlayerLand, 0x08042814: the player touches the ground: its standing pose and height unless it's on a spring's
 *  run, out of its roll, and the jump's, the air dash's and the characters' own air moves over. */
void PlayerLand(struct StagePlayer *p) {
  TIME(0x08042814, 0x08042822, (p->moveState & 0x200) ? 0x08042859u : 0x08042825u, IW);
  if (!(p->moveState & 0x200)) {
    TIME(0x08042824, 0x0804282C, (p->moveState & 0x800000) ? 0x08042837u : 0x0804282Fu);
    if (!(p->moveState & 0x800000)) {
      p->unk40 = 4;
      TIME(0x0804282E, 0x08042834, 0x08042837u, IW);
    }
    TIME(0x08042836, 0x0804283E, (p->moveState & 4) ? 0x08042841u : 0x08042851u, IW);
    if (p->moveState & 4) {
      p->moveState &= ~4;
      TIME(0x08042840, 0x0804284E, 0x08045139u, IW);
      PlayerSetHeight(p, 14);
    }
    p->unkE = 6;
    p->unkF = 14;
    TIME(0x08042850, 0x08042856, 0x08042859u, IW, IW);
  }

  p->moveState &= ~0x20;
  p->moveState &= ~0x100;
  p->moveState &= ~0x400;
  p->unk3D = 0;
  p->unk3E = 0;
  p->unk3F = 0;
  p->moveState &= ~0x8000;

  TIME(0x08042858, 0x0804288C, p->character == 1 ? 0x0804288Fu : 0x08042895u, IW, IW, IW, IW, IW, IW, IW, IW);
  if (p->character == 1) {
    TIME(0x0804288E, 0x08042892, 0x080978B1u);
    m4aSongNumStop(120);
  }
  TIME(0x08042894, 0x0804289A, p->character == 3 ? 0x0804289Du : 0x080428A5u, IW);
  if (p->character == 3) {
    p->moveState &= ~0x6000000;
    TIME(0x0804289C, 0x080428A2, 0x080428A5u, IW, IW);
  }

  p->unk58 = 0;
  TIME(0x080428A4, 0x080428AE, 0x08047239u, IW);
  PlayerUpdateAirInput(p);
  p->moveState &= ~0x12;
  TIME(0x080428B0, 0x080428BE, BACK, IW, IW);
}
