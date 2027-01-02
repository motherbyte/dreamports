// Player slope/movement physics, special move dispatch, and wall collision in C.
#include "stage_init.h"
#include "extra_hooks.h"
#include "time.h"
#include "time_told.h"

extern const s16 gSineTable[];

typedef s32 (*SensorFunc)(s32 pos, s32 other, u32 layer, u8 *outRotation);
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation, SensorFunc func);
s32 GetTileWidthAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);
s32 PlayerCastWallSensor(u8 angle, struct StagePlayer *p);
void PlayerGroundCollisionWall(struct StagePlayer *p);
void PlayerAirGravity(struct StagePlayer *p);
void PlayerAirControl(struct StagePlayer *p);
void PlayerApplyGravity(struct StagePlayer *p);
void PlayerUpdateAirRotation(struct StagePlayer *p);
void PlayerUpdateAirInput(struct StagePlayer *p);
void PlayerUpdateAirTimer(struct StagePlayer *p);
void PlayerSpecialState(struct StagePlayer *p);
s32 PlayerCheckRailJump(struct StagePlayer *p);
void PlayerRailSpeed(struct StagePlayer *p);
void PlayerAirCollision(struct StagePlayer *p);
void PlayerSpecialMove1(struct StagePlayer *p);
void PlayerSpecialMove2(struct StagePlayer *p);
void PlayerAirSpecialAction(struct StagePlayer *p);

/** PlayerApplySlopeForce, 0x08046F78: adds slope gravity to ground speed when standing on an incline. */
void PlayerApplySlopeForce(struct StagePlayer *p) {
  u8 rot = p->unk14;
  TIME(0x08046F78, 0x08046F88, ((rot + 96) & 0xFF) > 191 ? 0x08046FABu : 0x08046F8Bu, IW);
  if (((rot + 96) & 0xFF) <= 191) {
    s32 force = ((gSineTable[rot * 4] >> 6) * 3) >> 5;
    TIME(0x08046F8A, 0x08046FA4, p->speedGroundX == 0 ? 0x08046FABu : 0x08046FA7u, ROM, IW, IW);
    if (p->speedGroundX != 0) {
      p->speedGroundX += force;
      TIME(0x08046FA6, 0x08046FA8, 0x08046FABu, IW);
    }
  }
  TIME(0x08046FAA, 0x08046FAE, BACK);
}

/** PlayerRollSlopeForce, 0x08046FE4: a rolling player on a slope that isn't too steep, and moving, speeds up by 60
 *  256ths of the slope's sine down it, and slows by a quarter of that going up it. */
void PlayerRollSlopeForce(struct StagePlayer *p) {
  s32 speed = p->speedGroundX;
  u8 rot = p->unk14;

  if (((rot + 96) & 0xFF) <= 191 && speed != 0) {
    s32 force = (gSineTable[rot * 4] >> 6) * 60;
    s32 change = force >> 8;

#ifndef MATCHING
    if (speed > 0) {
      TIME(0x08046FE4, 0x08047014, 0x08047017u, IW, IW, ROM);
      if (change > 0) TIME(0x08047016, 0x08047018, 0x08047027u);
      else TIME(0x08047016, 0x0804701A, 0x08047025u);
    } else {
      TIME(0x08046FE4, 0x08047014, 0x08047021u, IW, IW, ROM);
      TIME(0x08047020, 0x08047022, change < 0 ? 0x08047027u : 0x08047025u);
    }
#endif
    if ((speed > 0 && change > 0) || (speed <= 0 && change < 0)) {
      // rolling down the slope: all of it
      TIME(0x08047026, 0x0804702E, BACK, IW);
    } else {
      change = force >> 10;
      TIME(0x08047024, 0x0804702E, BACK, IW);
    }
    speed += change;
    p->speedGroundX = speed;
  }
#ifndef MATCHING
  else {
    if (((rot + 96) & 0xFF) > 191) TIME(0x08046FE4, 0x08046FF8, 0x0804702Bu, IW, IW);
    else TIME(0x08046FE4, 0x08046FFC, 0x0804702Bu, IW, IW);
    TIME(0x0804702A, 0x0804702E, BACK);
  }
#endif
}

/** PlayerSetSpeedFromGround, 0x08047078: the player's speed along the ground split into its speeds across and down,
 *  by the ground's angle. */
void PlayerSetSpeedFromGround(struct StagePlayer *p) {
  s32 speed = p->speedGroundX;
  u8 rot = p->unk14;

  p->speedAirX = ((gSineTable[rot * 4 + 256] >> 6) * speed) >> 8;
  p->speedAirY = ((gSineTable[rot * 4] >> 6) * speed) >> 8;
  // (for the console's time: each multiply by the sine as it is, a 64th of the table's)
  TIME(0x08047078, 0x080470AC, BACK, IW, IW, ROM, (u32)(gSineTable[rot * 4 + 256] >> 6), IW, ROM,
       (u32)(gSineTable[rot * 4] >> 6), IW);
}

/** PlayerUpdatePosition, 0x080470B4: integrates air velocity into player coordinates, inverting Y on gravity flip. */
void PlayerUpdatePosition(struct StagePlayer *p) {
  p->x += p->speedAirX;
  TIME(0x080470B4, 0x080470D0, !((gStageFlags ^ gUnknown_0300502C) & 0x80) ? 0x080470D9u : 0x080470D3u, IW, IW, IW,
       IW, IW);
  if ((gStageFlags ^ gUnknown_0300502C) & 0x80) {
    p->speedAirY = -p->speedAirY;
    TIME(0x080470D2, 0x080470D6, 0x080470D9u, IW, IW);
  }
  TIME(0x080470D8, 0x080470E0, (gStageFlags & 0x80) ? 0x080470E3u : 0x080470F5u, IW);
  if (gStageFlags & 0x80) {
    p->y -= p->speedAirY;
    TIME(0x080470E2, 0x080470EA, 0x080470FDu, IW, IW);
  } else {
    p->y += p->speedAirY;
    TIME(0x080470F4, 0x080470FA, 0x080470FDu, IW, IW);
  }
  TIME(0x080470FC, 0x080470FE, BACK, IW);
}

/** PlayerCheckSlopeFall, 0x080471A0: decrements control lock or detaches the player from steep slopes when too slow. */
void PlayerCheckSlopeFall(struct StagePlayer *p) {
  TIME(0x080471A0, 0x080471AE, (p->moveState & 0x800) ? 0x080471E7u : 0x080471B1u, IW);
  if (!(p->moveState & 0x800)) {
    TIME(0x080471B0, 0x080471B8, (s16)p->unk1A == 0 ? 0x080471BFu : 0x080471BBu, IW, IW);
    if ((s16)p->unk1A != 0) {
      p->unk1A--;
      TIME(0x080471BA, 0x080471BC, 0x080471E5u);
      TIME(0x080471E4, 0x080471E4, 0x080471E7u, IW);
    } else {
      TIME(0x080471BE, 0x080471C8, ((p->unk14 + 32) & 0xC0) == 0 ? 0x080471E7u : 0x080471CBu, IW);
      if ((p->unk14 + 32) & 0xC0) {
        s32 spd = p->speedGroundX;
        TIME(0x080471CA, 0x080471D0, spd >= 0 ? 0x080471D5u : 0x080471D3u, IW);
        if (spd < 0) {
          spd = -spd;
          TIME(0x080471D2, 0x080471D2, 0x080471D5u);
        }
        TIME(0x080471D4, 0x080471D8, spd > 0x1DF ? 0x080471E7u : 0x080471DBu);
        if (spd <= 0x1DF) {
          p->speedGroundX = 0;
          p->moveState |= 2;
          p->unk1A = 30;
          TIME(0x080471DA, 0x080471E4, 0x080471E7u, IW, IW, IW);
        }
      }
    }
  }
  TIME(0x080471E6, 0x080471EA, BACK);
}

/** PlayerTrySpindash, 0x080474D4: initiates a ground special attack when the action button is pressed on flat ground. */
void PlayerTrySpindash(struct StagePlayer *p) {
  TIME(0x080474D4, 0x080474E2, (p->moveState & 0x400) ? 0x08047535u : 0x080474E5u, IW);
  if (!(p->moveState & 0x400)) {
    TIME(0x080474E4, 0x080474EC, (s8)(p->unk14 + 64) <= 0 ? 0x08047535u : 0x080474EFu, IW);
    if ((s8)(p->unk14 + 64) > 0) {
      TIME(0x080474EE, 0x080474F4, (p->moveState & 0x20) ? 0x08047535u : 0x080474F7u);
      if (!(p->moveState & 0x20))
        TIME(0x080474F6, 0x08047500, !(p->unk3A & gUnknown_030060E0[1]) ? 0x08047535u : 0x08047503u, IW, IW);
    }
  }
  if (!(p->moveState & 0x400) && (s8)(p->unk14 + 64) > 0 && !(p->moveState & 0x20) && (p->unk3A & gUnknown_030060E0[1])) {
    TIME(0x08047502, 0x08047508, (p->moveState & 1) ? 0x0804750Bu : 0x08047515u);
    if (p->moveState & 1) {
      p->speedGroundX = -0x200;
      TIME(0x0804750A, 0x0804750E, 0x08047519u);
    } else {
      p->speedGroundX = 0x200;
      TIME(0x08047514, 0x08047516, 0x08047519u);
    }
    p->speedAirX = 0;
    p->unk3E++;
    p->unk40 = 45;
    TIME(0x08047518, 0x0804752E, 0x08047535u, IW, IW, IW, IW, IW);
    m4aSongNumStart(109);
  }
  TIME(0x08047534, 0x08047536, BACK);
}

// how much a roll slows each frame, in 256ths of a pixel a frame, and how fast the somersault sends the player
#define ROLL_SLOWING 8
#define SOMERSAULT_SPEED 0x300
// the player faces left
#define MOVESTATE_FACING_LEFT 0x1
// what the player does: standing, and the somersault
#define CHARSTATE_IDLE 0
#define CHARSTATE_SOMERSAULT 46
// the somersault's sound
#define SE_SOMERSAULT 121

/** PlayerSpecialMove1, 0x08047538: a frame of Sonic's roll along the ground: it slows by 8 a frame to a stop, when he
 *  stands again, and attack pressed turns it into a somersault the way he faces, with its sound. Then the walls. */
void PlayerSpecialMove1(struct StagePlayer *p) {
  s32 speed = p->speedGroundX;

#ifndef MATCHING
  TIME(0x08047538, 0x08047542, speed <= 0 ? 0x0804754Du : 0x08047545u, IW);
  if (speed > 0) {
    TIME(0x08047544, 0x08047548, speed - ROLL_SLOWING >= 0 ? 0x08047559u : 0x0804754Bu);
    if (speed - ROLL_SLOWING < 0) {
      TIME(0x0804754A, 0x0804754A, 0x08047557u);
      TIME(0x08047556, 0x08047556, 0x08047559u);
    }
    TIME(0x08047558, 0x08047558, 0x0804755Bu, IW);
  } else {
    TIME(0x0804754C, 0x0804754E, speed >= 0 ? 0x0804755Bu : 0x08047551u);
    if (speed < 0) {
      TIME(0x08047550, 0x08047554, speed + ROLL_SLOWING <= 0 ? 0x08047559u : 0x08047557u);
      if (speed + ROLL_SLOWING > 0) TIME(0x08047556, 0x08047556, 0x08047559u);
      TIME(0x08047558, 0x08047558, 0x0804755Bu, IW);
    }
  }
#endif
  if (speed > 0) {
    if (speed - ROLL_SLOWING < 0) {
      speed = 0;
    } else {
      speed -= ROLL_SLOWING;
    }
    p->speedGroundX = speed;
  } else if (speed < 0) {
    if (speed + ROLL_SLOWING > 0) {
      speed = 0;
    } else {
      speed += ROLL_SLOWING;
    }
    p->speedGroundX = speed;
  }

  TIME(0x0804755A, 0x0804755E, 0x08047079u);
  PlayerSetSpeedFromGround(p);

  TIME(0x08047560, 0x08047566, p->speedGroundX != 0 ? 0x08047573u : 0x08047569u, IW);
  if (p->speedGroundX == 0) {
    TIME(0x08047568, 0x08047570, 0x08047573u, IW, IW);
    p->unk40 = CHARSTATE_IDLE;
    p->unk3E = 0;
  }

  // the buttons pressed this frame
  TIME(0x08047572, 0x0804757C, !(p->unk3A & gUnknown_030060E0[1]) ? 0x080475BBu : 0x0804757Fu, IW, IW);
  if (p->unk3A & gUnknown_030060E0[1]) {
#ifndef MATCHING
    TIME(0x0804757E, 0x08047586, !(p->moveState & MOVESTATE_FACING_LEFT) ? 0x08047595u : 0x08047589u, IW);
    if (p->moveState & MOVESTATE_FACING_LEFT) TIME(0x08047588, 0x0804758C, 0x08047599u);
    else TIME(0x08047594, 0x08047596, 0x08047599u);
#endif
    if (p->moveState & MOVESTATE_FACING_LEFT) {
      p->speedGroundX = -SOMERSAULT_SPEED;
    } else {
      p->speedGroundX = SOMERSAULT_SPEED;
    }

    p->unk3E++;
    p->unk3F = 0;
    p->unk40 = CHARSTATE_SOMERSAULT;

    TIME(0x08047598, 0x080475B8, 0x080977E5u, IW, IW, IW, IW, IW);
    m4aSongNumStart(SE_SOMERSAULT);
  }

  TIME(0x080475BA, 0x080475BE, 0x08043D0Du);
  PlayerGroundCollisionWall(p);
  TIME(0x080475C0, 0x080475C4, BACK);
}

// what follows the somersault, by the button pressed first during it: attack's, or jump's
#define SOMERSAULT_THEN_ATTACK 1
#define SOMERSAULT_THEN_JUMP 2

/** PlayerSpecialMove2, 0x080475C8: a frame of Sonic's somersault: it slows as the roll does, and the first of attack
 *  and jump pressed during it is kept for when it ends. Then the walls. */
void PlayerSpecialMove2(struct StagePlayer *p) {
  s32 speed = p->speedGroundX;

  if (speed > 0) {
    if (speed - ROLL_SLOWING < 0) {
      speed = 0;
    } else {
      speed -= ROLL_SLOWING;
    }
    p->speedGroundX = speed;
  } else if (speed < 0) {
    if (speed + ROLL_SLOWING > 0) {
      speed = 0;
    } else {
      speed += ROLL_SLOWING;
    }
    p->speedGroundX = speed;
  }

  PlayerSetSpeedFromGround(p);

  if ((s8)p->unk3F == 0 && (p->unk3A & gUnknown_030060E0[1])) {
    p->unk3F = SOMERSAULT_THEN_ATTACK;
  }
  if ((s8)p->unk3F == 0 && (p->unk3A & gUnknown_030060E0[0])) {
    p->unk3F = SOMERSAULT_THEN_JUMP;
  }

  PlayerGroundCollisionWall(p);
}

/** PlayerSpecialMoveDispatch, 0x08047634: steps the player's ground attack state machine. */
s32 PlayerSpecialMoveDispatch(struct StagePlayer *p) {
  TIME(0x08047634, 0x08047642, (u8)p->unk3E > 4 ? 0x080476D7u : 0x08047645u, IW);
  if ((u8)p->unk3E <= 4) {
    static const u32 targets_[5] = { 0x08047669u, 0x08047671u, 0x08047679u, 0x08047681u, 0x080476CBu };
    TIME(0x08047644, 0x0804764C, targets_[(u8)p->unk3E], ROM);
  }
  switch ((s8)p->unk3E) {
    case 0:
      TIME(0x08047668, 0x0804766C, 0x080474D5u);
      PlayerTrySpindash(p);
      TIME(0x0804766E, 0x0804766E, 0x080476CBu);
      TIME(0x080476CA, 0x080476D4, 0x080476D9u, IW);
      TIME(0x080476D8, 0x080476DC, BACK);
      return (s8)p->unk3E;
    case 1:
      PlayerSpecialMove1(p);
      return (s8)p->unk3E;
    case 2:
      PlayerSpecialMove2(p);
      return (s8)p->unk3E;
    case 3: {
      s32 spd = p->speedGroundX;
      if (spd > 0) {
        spd -= 32;
        if (spd < 0) spd = 0;
        p->speedGroundX = spd;
      } else if (spd < 0) {
        spd += 32;
        if (spd > 0) spd = 0;
        p->speedGroundX = spd;
      }
      PlayerSetSpeedFromGround(p);
      if (p->speedGroundX == 0) {
        p->unk40 = 48;
        p->unk3E++;
      }
      PlayerGroundCollisionWall(p);
      return (s8)p->unk3E;
    }
    case 4:
      TIME(0x080476CA, 0x080476D4, 0x080476D9u, IW);
      TIME(0x080476D8, 0x080476DC, BACK);
      return (s8)p->unk3E;
    default:
      TIME(0x080476D6, 0x080476DC, BACK);
      return 0;
  }
}

// the slowest a player grinds, how much a rail slows them each frame, and what they look like on it
#define GRIND_SPEED_MIN 0xC0
#define GRIND_SLOWING 8
#define CHARSTATE_GRINDING 16
// the buttons: left, and right or down
#define DPAD_LEFT 0x20
#define DPAD_RIGHT_DOWN 0x90

/** PlayerRailSpeed, 0x080449A4: a frame of a grind's speed: with right or down held, what the rail's slope adds, then 8
 *  less, and 8 less again with left held, but never too slow to go on. */
void PlayerRailSpeed(struct StagePlayer *p) {
  s32 speed;
  s32 rot;
  s32 slowest;

  if (p->unk38 & DPAD_RIGHT_DOWN) {
    if (((p->unk14 + 96) & 0xFF) < 192) {
      p->speedGroundX += ((gSineTable[p->unk14 * 4] >> 6) * 5) >> 5;
    }
  }

  speed = p->speedGroundX;

  if (p->unk38 & DPAD_LEFT) {
    speed -= GRIND_SLOWING;
    slowest = GRIND_SPEED_MIN;
    if (speed < slowest) speed = slowest;
  }

  speed -= GRIND_SLOWING;
  slowest = GRIND_SPEED_MIN;
  if (speed < slowest) speed = slowest;

  p->speedGroundX = speed;

  p->unk40 = CHARSTATE_GRINDING;

  speed = p->speedGroundX;
  rot = p->unk14;
  p->speedAirX = ((gSineTable[rot * 4 + 256] >> 6) * speed) >> 8;
  p->speedAirY = ((gSineTable[rot * 4] >> 6) * speed) >> 8;
}

/** PlayerSpecialState, 0x08047284: a frame of grinding on a rail: unless the player jumps off, their speed along it,
 *  the stage's edges, where that takes them, and the floor. */
void PlayerSpecialState(struct StagePlayer *p) {
  if (!PlayerCheckRailJump(p)) {
    PlayerRailSpeed(p);
    PlayerClampToStageBounds(p);

    p->x += p->speedAirX;
    if ((gStageFlags ^ gUnknown_0300502C) & 0x80) {
      p->speedAirY = -p->speedAirY;
    }
    if (gStageFlags & 0x80) {
      p->y -= p->speedAirY;
    } else {
      p->y += p->speedAirY;
    }

    PlayerFloorCollision(p);
  }
}

/** PlayerUpdateMovementState, 0x08047378: dispatches ground, airborne, rolling, and jumping player physics. */
void PlayerUpdateMovementState(struct StagePlayer *p) {
  TIME(0x08047378, 0x08047384, (p->moveState & 6) == 2 ? 0x08047411u : 0x08047387u, IW);
  if ((p->moveState & 6) == 0) {
    TIME(0x08047386, 0x0804738C, 0x0804739Bu);
  } else if ((p->moveState & 6) == 4) {
    TIME(0x08047386, 0x08047388, 0x08047391u);
    TIME(0x08047390, 0x08047392, 0x08047449u);
  } else if ((p->moveState & 6) == 6) {
    TIME(0x08047386, 0x08047388, 0x08047391u);
    TIME(0x08047390, 0x08047396, 0x08047485u);
  }
  switch (p->moveState & 6) {
    case 0:
      TIME(0x0804739A, 0x080473A2, (p->moveState & 0x1000000) ? 0x080473A5u : 0x080473ADu);
      if (p->moveState & 0x1000000) {
        TIME(0x080473A4, 0x080473A4, 0x080473ABu);
        PlayerSpecialState(p);
        TIME(0x080473AA, 0x080473AA, 0x080474C9u);
      } else {
        TIME(0x080473AC, 0x080473B8, (s8)p->unk3E != 0 ? 0x080473F5u : 0x080473BBu, IW);
        if ((s8)p->unk3E == 0) {
#ifndef MATCHING
          {
            int boosting = sa_rush_ground(p);
            if (boosting == 2) break;
            if (boosting == 1) goto ground_move;
          }
#endif
          TIME(0x080473BA, 0x080473C0, gGameMode == 6 ? 0x080473CFu : 0x080473C3u, IW);
          if (gGameMode != 6) {
            TIME(0x080473C2, 0x080473C6, 0x08047635u);
            if (PlayerSpecialMoveDispatch(p) != 0) {
              TIME(0x080473C8, 0x080473CA, 0x080473CDu);
              TIME(0x080473CC, 0x080473CC, 0x080474C9u);
              break;
            }
            TIME(0x080473C8, 0x080473CA, 0x080473CFu);
          }
          TIME(0x080473CE, 0x080473D2, 0x08044071u);
          if (PlayerCheckJump(p) != 0) {
            TIME(0x080473D4, 0x080473D6, 0x080474C9u);
            break;
          }
          TIME(0x080473D4, 0x080473DC, 0x0804421Du);
          if (PlayerCheckCrouchOrRoll(p) != 0) {
            TIME(0x080473DE, 0x080473E0, 0x080474C9u);
            break;
          }
          TIME(0x080473DE, 0x080473E6, 0x08046F79u);
          PlayerApplySlopeForce(p);
          TIME(0x080473E8, 0x080473EC, 0x08044F49u);
          PlayerGroundAccel(p);
          TIME(0x080473EE, 0x080473EE, 0x0804746Bu);
          goto ground_move;
        } else {
          TIME(0x080473F4, 0x080473F8, 0x08046F79u);
          PlayerApplySlopeForce(p);
          TIME(0x080473FA, 0x08047400, gGameMode == 6 ? 0x0804746Bu : 0x08047403u, IW);
          if (gGameMode != 6) {
            TIME(0x08047402, 0x08047406, 0x08047635u);
            PlayerSpecialMoveDispatch(p);
            TIME(0x08047408, 0x08047408, 0x0804746Bu);
          }
          goto ground_move;
        }
      }
      break;
    case 2:
      TIME(0x08047410, 0x08047414, 0x08047239u);
      PlayerUpdateAirInput(p);
      TIME(0x08047416, 0x0804741A, 0x0804724Du);
      PlayerUpdateAirTimer(p);
      TIME(0x0804741C, 0x08047420, 0x0804463Du);
      PlayerAirControl(p);
      TIME(0x08047422, 0x08047426, 0x0804456Du);
      PlayerAirGravity(p);
      TIME(0x08047428, 0x0804742C, 0x08043E8Du);
      PlayerClampToStageBounds(p);
      TIME(0x0804742E, 0x08047432, 0x080470B5u);
      PlayerUpdatePosition(p);
      TIME(0x08047434, 0x08047438, 0x08047101u);
      PlayerApplyGravity(p);
      TIME(0x0804743A, 0x0804743E, 0x080471F1u);
      PlayerUpdateAirRotation(p);
      TIME(0x08047440, 0x08047444, 0x08042E09u);
      PlayerAirCollision(p);
      TIME(0x08047446, 0x08047446, 0x080474C9u);
      break;
    case 4:
      TIME(0x08047448, 0x0804744C, 0x08047239u);
      PlayerUpdateAirInput(p);
      TIME(0x0804744E, 0x08047452, 0x0804724Du);
      PlayerUpdateAirTimer(p);
      TIME(0x08047454, 0x08047458, 0x0804421Du);
      if (PlayerCheckCrouchOrRoll(p) != 0) {
        TIME(0x0804745A, 0x0804745C, 0x080474C9u);
        break;
      }
      TIME(0x0804745A, 0x08047462, 0x08046FE5u);
      PlayerRollSlopeForce(p);
      TIME(0x08047464, 0x08047468, 0x08043DA9u);
      PlayerRollDecel(p);
    ground_move:
      TIME(0x0804746A, 0x0804746E, 0x08043E8Du);
      PlayerClampToStageBounds(p);
      TIME(0x08047470, 0x08047474, 0x080470B5u);
      PlayerUpdatePosition(p);
      TIME(0x08047476, 0x0804747A, 0x0804386Du);
      PlayerFloorCollision(p);
      TIME(0x0804747C, 0x08047480, 0x080471A1u);
      PlayerCheckSlopeFall(p);
      TIME(0x08047482, 0x08047482, 0x080474C9u);
      break;
    case 6:
      TIME(0x08047484, 0x08047488, 0x08047239u);
      PlayerUpdateAirInput(p);
      TIME(0x0804748A, 0x0804748E, 0x0804724Du);
      PlayerUpdateAirTimer(p);
      TIME(0x08047490, 0x08047496, gGameMode == 6 ? 0x0804749Fu : 0x08047499u, IW);
      if (gGameMode != 6) {
        TIME(0x08047498, 0x0804749C, 0x080476E1u);
        PlayerAirSpecialAction(p);
      }
      TIME(0x0804749E, 0x080474A2, 0x0804463Du);
      PlayerAirControl(p);
      TIME(0x080474A4, 0x080474A8, 0x0804456Du);
      PlayerAirGravity(p);
      TIME(0x080474AA, 0x080474AE, 0x08043E8Du);
      PlayerClampToStageBounds(p);
      TIME(0x080474B0, 0x080474B4, 0x080470B5u);
      PlayerUpdatePosition(p);
      TIME(0x080474B6, 0x080474BA, 0x08047101u);
      PlayerApplyGravity(p);
      TIME(0x080474BC, 0x080474C0, 0x080471F1u);
      PlayerUpdateAirRotation(p);
      TIME(0x080474C2, 0x080474C6, 0x08042E09u);
      PlayerAirCollision(p);
      break;
  }
  TIME(0x080474C8, 0x080474CC, BACK);
}

/** PlayerWallCollision, 0x08043C64: casts a forward wall sensor and halts the player against solid surfaces. */
void PlayerWallCollision(struct StagePlayer *p) {
  u8 angle;
  s32 dist;

  TIME(0x08043C64, 0x08043C6E, p->speedGroundX == 0 ? 0x08043D07u : 0x08043C71u, IW);
  if (p->speedGroundX == 0) {
    TIME(0x08043D06, 0x08043D0A, BACK);
    return;
  }

  {
    u8 offset = 64;
    TIME(0x08043C70, 0x08043C74, p->speedGroundX < 0 ? 0x08043C79u : 0x08043C77u);
    if (p->speedGroundX >= 0) {
      offset = 192;
      TIME(0x08043C76, 0x08043C76, 0x08043C79u);
    }
    angle = p->unk14;
    angle += offset;
  }
  TIME(0x08043C78, 0x08043C86, 0x08043B75u, IW);
  dist = PlayerCastWallSensor(angle, p) << 8;
  TIME(0x08043C88, 0x08043C8C, dist > 0 ? 0x08043D07u : 0x08043C8Fu);
  if (dist > 0) {
    TIME(0x08043D06, 0x08043D0A, BACK);
    return;
  }

#ifndef MATCHING
  TIME(0x08043C8E, 0x08043C9A, ((angle + 32) & 0xC0) == 64 ? 0x08043CBBu : 0x08043C9Du);
  if (((angle + 32) & 0xC0) == 0) {
    TIME(0x08043C9C, 0x08043CA2, 0x08043CB1u);
  } else if (((angle + 32) & 0xC0) == 128) {
    TIME(0x08043C9C, 0x08043C9E, 0x08043CA7u);
    TIME(0x08043CA6, 0x08043CA8, 0x08043CC1u);
  } else if (((angle + 32) & 0xC0) == 192) {
    TIME(0x08043C9C, 0x08043C9E, 0x08043CA7u);
    TIME(0x08043CA6, 0x08043CAC, 0x08043CD3u);
  }
#endif
  switch ((s32)((angle + 32) & 0xC0) >> 6) {
    case 0:
      p->y += dist;
      p->speedAirY = 0;
      TIME(0x08043CB0, 0x08043CB8, 0x08043CFBu, IW, IW, IW);
      break;
    case 1:
      p->x -= dist;
      TIME(0x08043CBA, 0x08043CBE, 0x08043CD7u, IW);
      goto hit_wall;
    case 2:
      p->y -= dist;
      p->speedAirY = 0;
      p->moveState |= 2;
      TIME(0x08043CC0, 0x08043CD0, 0x08043CFBu, IW, IW, IW, IW, IW);
      break;
    case 3:
      p->x += dist;
      TIME(0x08043CD2, 0x08043CD4, 0x08043CD7u, IW);
    hit_wall:
      p->speedAirX = 0;
      p->moveState = (p->moveState | 0x20) & ~4;
      TIME(0x08043CD6, 0x08043CEA, 0x08043CF1u, IW, IW, IW, IW);
      PlayerSetHeight(p, 14);
      p->unkE = 6;
      p->unkF = 14;
      p->speedGroundX = 0;
      TIME(0x08043CF0, 0x08043CF8, 0x08043CFBu, IW, IW, IW);
      break;
  }

  p->unk3E = 0;
  p->unk3F = 0;
  TIME(0x08043CFA, 0x08043D0A, BACK, IW, IW);
}

/** PlayerGroundCollisionWall, 0x08043D0C: a player moving along the ground in a special move casts the wall sensor the
 *  way it moves, and against a wall is put back out of it: on a floor or a ceiling its speed down stops, a ceiling
 *  putting it in the air, and on a wall to either side its speed across and along the ground stop, its spin with
 *  them, and it stands up again. */
void PlayerGroundCollisionWall(struct StagePlayer *p) {
  u8 turn;
  u32 sum;
  u8 angle;
  s32 dist;

  TIME(0x08043D0C, 0x08043D16, p->speedGroundX == 0 ? 0x08043DA1u : 0x08043D19u, IW);
  if (p->speedGroundX == 0) {
    TIME(0x08043DA0, 0x08043DA4, BACK);
    return;
  }

  turn = 64;
#ifndef MATCHING
  TIME(0x08043D18, 0x08043D1C, p->speedGroundX < 0 ? 0x08043D21u : 0x08043D1Fu);
  if (p->speedGroundX >= 0) TIME(0x08043D1E, 0x08043D1E, 0x08043D21u);
#endif
  if (p->speedGroundX >= 0) {
    turn = 192;
  }

  // the turn added to the ground's angle the way the original adds them
  sum = p->unk14 + turn;
  angle = sum;

  TIME(0x08043D20, 0x08043D2E, 0x08043B75u, IW);
  dist = PlayerCastWallSensor(angle, p) << 8;

  TIME(0x08043D30, 0x08043D34, dist > 0 ? 0x08043DA1u : 0x08043D37u);
  if (dist <= 0) {
    switch (((angle + 32) & 0xC0) >> 6) {
      case 0:
        TIME(0x08043D36, 0x08043D42, 0x08043D45u);
        TIME(0x08043D44, 0x08043D46, 0x08043D49u);
        TIME(0x08043D48, 0x08043D4A, 0x08043D59u);
        TIME(0x08043D58, 0x08043D60, 0x08043DA1u, IW, IW, IW);
        p->y += dist;
        p->speedAirY = 0;
        break;
      case 1:
        TIME(0x08043D36, 0x08043D42, 0x08043D63u);
        TIME(0x08043D62, 0x08043D66, 0x08043D7Fu, IW);
        p->x -= dist;
        p->speedAirX = 0;
        p->moveState &= ~4;
        TIME(0x08043D7E, 0x08043D94, 0x08045139u, IW, IW, IW, IW);
        STAND_UP(p);
        TIME(0x08043D96, 0x08043D9E, 0x08043DA1u, IW, IW, IW);
        p->speedGroundX = 0;
        break;
      case 2:
        TIME(0x08043D36, 0x08043D42, 0x08043D45u);
        TIME(0x08043D44, 0x08043D46, 0x08043D4Fu);
        TIME(0x08043D4E, 0x08043D50, 0x08043D69u);
        TIME(0x08043D68, 0x08043D78, 0x08043DA1u, IW, IW, IW, IW, IW);
        p->y -= dist;
        p->speedAirY = 0;
        p->moveState |= 2;
        break;
      case 3:
        TIME(0x08043D36, 0x08043D42, 0x08043D45u);
        TIME(0x08043D44, 0x08043D46, 0x08043D4Fu);
        TIME(0x08043D4E, 0x08043D50, 0x08043D53u);
        TIME(0x08043D52, 0x08043D54, 0x08043D7Bu);
        TIME(0x08043D7A, 0x08043D7C, 0x08043D7Fu, IW);
        p->x += dist;
        p->speedAirX = 0;
        p->moveState &= ~4;
        TIME(0x08043D7E, 0x08043D94, 0x08045139u, IW, IW, IW, IW);
        STAND_UP(p);
        TIME(0x08043D96, 0x08043D9E, 0x08043DA1u, IW, IW, IW);
        p->speedGroundX = 0;
        break;
    }
  }
  TIME(0x08043DA0, 0x08043DA4, BACK);
}

/** PlayerRollDecel, 0x08043DA8: a rolling player, when its controls aren't locked, brakes by 24 a frame holding against
 *  its roll, to 96 the other way once it passes 0, or faces the way it holds; it slows by half its acceleration, never
 *  past 0, and stopped it stands, or crouches with down held, at a standing height, unless it's made to roll, when it
 *  rolls on at 0x300 the way it faces, with the roll's sound. Then its speed is split into its axes and walls stop it. */
void PlayerRollDecel(struct StagePlayer *p) {
  s32 speed;
#ifndef MATCHING
  u32 at = 0x08043E20;
#endif

  TIME(0x08043DA8, 0x08043DB2, (s16)p->unk1A != 0 ? 0x08043DFFu : 0x08043DB5u, IW);
  if ((s16)p->unk1A == 0) {
    switch (p->unk38 & 0x30) {
      case 0x20: {
        s32 left = p->speedGroundX;

        TIME(0x08043DB4, 0x08043DC8, left > 0 ? 0x08043DD5u : 0x08043DCBu, IW, IW);
        if (left <= 0) {
          p->moveState |= 1;
          TIME(0x08043DCA, 0x08043DD2, 0x08043DFFu, IW, IW);
        } else {
          left -= 24;
          TIME(0x08043DD4, left >= 0 ? 0x08043DD8 : 0x08043DDE, 0x08043DFDu);
          if (left < 0) {
            left = -96;
          }
          p->speedGroundX = left;
          TIME(0x08043DFC, 0x08043DFC, 0x08043DFFu, IW);
        }
        break;
      }
      case 0x10: {
        s32 right = p->speedGroundX;

        TIME(0x08043DB4, 0x08043DBC, 0x08043DE1u, IW);
        TIME(0x08043DE0, 0x08043DE6, right < 0 ? 0x08043DF5u : 0x08043DE9u, IW);
        if (right >= 0) {
          p->moveState &= ~1;
          TIME(0x08043DE8, 0x08043DF2, 0x08043DFFu, IW, IW);
        } else {
          right += 24;
          TIME(0x08043DF4, right <= 0 ? 0x08043DF8 : 0x08043DFA, 0x08043DFDu);
          if (right > 0) {
            right = 96;
          }
          p->speedGroundX = right;
          TIME(0x08043DFC, 0x08043DFC, 0x08043DFFu, IW);
        }
        break;
      }
#ifndef MATCHING
      default:
        TIME(0x08043DB4, 0x08043DC0, 0x08043DFFu, IW);
        break;
#endif
    }
  }

  {
    s32 decel = p->unk30 >> 1;

    speed = p->speedGroundX;
    TIME(0x08043DFE, 0x08043E08, speed >= 0 ? 0x08043E13u : 0x08043E0Bu, IW, IW);
    if (speed < 0) {
      speed += decel;
#ifndef MATCHING
      if (speed <= 0) TIME(0x08043E0A, 0x08043E0E, 0x08043E1Fu);
      else TIME(0x08043E0A, 0x08043E10, 0x08043E1Du);
      at = speed > 0 ? 0x08043E1C : 0x08043E1E;
#endif
      if (speed > 0) {
        speed = 0;
      }
      p->speedGroundX = speed;
    } else if (speed > 0) {
      speed -= decel;
#ifndef MATCHING
      TIME(0x08043E12, 0x08043E1A, speed >= 0 ? 0x08043E1Fu : 0x08043E1Du);
      at = speed < 0 ? 0x08043E1C : 0x08043E1E;
#endif
      if (speed < 0) {
        speed = 0;
      }
      p->speedGroundX = speed;
    }
#ifndef MATCHING
    else {
      TIME(0x08043E12, 0x08043E14, 0x08043E21u);
    }
    // (for the console's time: the speed kept, unless it was 0 already, and whether it's 0)
    if (at == 0x08043E20) TIME(0x08043E20, 0x08043E22, speed != 0 ? 0x08043E7Bu : 0x08043E25u);
    else TIME(at, 0x08043E22, speed != 0 ? 0x08043E7Bu : 0x08043E25u, IW);
#endif
  }

  if (speed == 0) {
    if (!(p->moveState & 0x200)) {
      TIME(0x08043E24, 0x08043E2E, 0x08043E31u, IW);
      p->moveState &= ~4;
      if (p->unk38 & 0x80) {
        p->unk40 = 2;
        TIME(0x08043E30, 0x08043E48, 0x08043E51u, IW, IW);
        TIME(0x08043E50, 0x08043E58, 0x08045139u, IW);
      } else {
        p->unk40 = 4;
        TIME(0x08043E30, 0x08043E40, 0x08043E4Bu, IW, IW);
        TIME(0x08043E4A, 0x08043E58, 0x08045139u, IW);
      }
      PlayerSetHeight(p, 14);
      p->unkE = 6;
      p->unkF = 14;
      TIME(0x08043E5A, 0x08043E62, 0x08043E7Bu, IW, IW);
    } else {
      TIME(0x08043E24, 0x08043E2E, 0x08043E65u, IW);
      speed = 0x300;
      if (p->moveState & 1) {
        speed = -speed;
        TIME(0x08043E64, 0x08043E78, 0x080977E5u, IW);
      } else {
        TIME(0x08043E64, 0x08043E6E, 0x08043E73u);
        TIME(0x08043E72, 0x08043E78, 0x080977E5u, IW);
      }
      p->speedGroundX = speed;
      m4aSongNumStart(109);
    }
  }

  TIME(0x08043E7A, 0x08043E7E, 0x08047079u);
  PlayerSetSpeedFromGround(p);
  TIME(0x08043E80, 0x08043E84, 0x08043C65u);
  PlayerWallCollision(p);
  TIME(0x08043E86, 0x08043E8A, BACK);
}

/** PlayerCastWallSensor, 0x08043B74: how far a wall is from the player in the direction given, rounded to its quarter
 *  of a turn, looking along the ground's columns or rows from just past the player's side. */
s32 PlayerCastWallSensor(u8 angle, struct StagePlayer *p) {
  s32 turn;
  s32 result;
  s32 x = p->x >> 8;
  s32 y = p->y >> 8;

  p->unk19 = angle;
  turn = (s8)angle;
  p->unk18 = ((u32)angle << 24) >> 24;
  TIME(0x08043B74, 0x08043B98, (s8)(angle + 0x20) <= 0 ? 0x08043BA1u : 0x08043B9Bu, IW, IW, IW, IW);

  // to the nearest quarter of a turn, an eighth either way of it
  if (((angle + 0x20) << 24) > 0) {
    if (turn <= 0) {
#ifdef MATCHING
      // the original's compiler kept this way apart from the other +0x20
      asm("");
#endif
      angle += 0x20;
      TIME(0x08043B9A, 0x08043B9E, 0x08043BABu);
    } else {
      angle += 0x1F;
      TIME(0x08043B9A, 0x08043B9C, 0x08043BA5u);
      TIME(0x08043BA4, 0x08043BA8, 0x08043BABu);
    }
  } else {
    if (turn <= 0) {
      angle += 0x1F;
      TIME(0x08043BA0, 0x08043BA2, 0x08043BA5u);
      TIME(0x08043BA4, 0x08043BA8, 0x08043BABu);
    } else {
      angle += 0x20;
      TIME(0x08043BA0, 0x08043BA2, 0x08043BABu);
    }
  }

  TIME(0x08043BAA, 0x08043BB0, (angle >> 6) == 1 ? 0x08043C0Du : 0x08043BB3u);
  if ((angle >> 6) == 0) {
    TIME(0x08043BB2, 0x08043BB8, 0x08043BC7u);
  } else if ((angle >> 6) == 2) {
    TIME(0x08043BB2, 0x08043BB4, 0x08043BBDu);
    TIME(0x08043BBC, 0x08043BBE, 0x08043BE5u);
  } else if ((angle >> 6) == 3) {
    TIME(0x08043BB2, 0x08043BB4, 0x08043BBDu);
    TIME(0x08043BBC, 0x08043BC2, 0x08043C35u);
  }
  switch (angle >> 6) {
    case 0: {
      s32 at = y + 2;
      TIME(0x08043BC6, 0x08043BDC, 0x08043C4Du, IW, IW);
      TIME(0x08043C4C, 0x08043C50, 0x0803FA41u);
      result = PlayerSensorCast(at + p->unkE, x, p->unk27, 8, NULL, CODE(GetTileHeightAndRotation));
      TIME(0x08043C52, 0x08043C52, 0x08043C5Bu);
    } break;
    case 2: {
      s32 at = y - 2;
      TIME(0x08043BE4, 0x08043C02, 0x0803FA41u, IW, IW);
      result = PlayerSensorCast(at - p->unkE, x, p->unk27, -8, NULL, CODE(GetTileHeightAndRotation));
      TIME(0x08043C04, 0x08043C04, 0x08043C5Bu);
    } break;
    case 1: {
      s32 at = x - 2;
      TIME(0x08043C0C, 0x08043C2A, 0x0803FA41u, IW, IW);
      result = PlayerSensorCast(at - p->unkE, y, p->unk27, -8, NULL, CODE(GetTileWidthAndRotation));
      TIME(0x08043C2C, 0x08043C2C, 0x08043C5Bu);
    } break;
    case 3: {
      s32 at = x + 2;
      TIME(0x08043C34, 0x08043C50, 0x0803FA41u, IW, IW);
      result = PlayerSensorCast(at + p->unkE, y, p->unk27, 8, NULL, CODE(GetTileWidthAndRotation));
      TIME(0x08043C52, 0x08043C52, 0x08043C5Bu);
    } break;
    default:
      result = 0;
  }

  TIME(0x08043C5A, 0x08043C60, BACK);
  return result;
}

s32 PlayerDoubleTapDirection(s32 frames);

/** PlayerAirSpecialAction, 0x080476E0: in the air, once a jump, a double tap of left or right within ten frames is
 *  the air dash: its pose and sound, and a push that way of a quarter of the top speed, with the fall stopped. */
void PlayerAirSpecialAction(struct StagePlayer *p) {
  s32 dir;

  TIME(0x080476E0, 0x080476EE, (s8)p->unk3D != 0 ? 0x0804773Bu : 0x080476F1u, IW);
  if ((s8)p->unk3D != 0) {
    TIME(0x0804773A, 0x0804773E, BACK);
    return;
  }
  TIME(0x080476F0, 0x080476FA, !(p->moveState & 0x100) ? 0x0804773Bu : 0x080476FDu, IW);
  if (!(p->moveState & 0x100)) {
    TIME(0x0804773A, 0x0804773E, BACK);
    return;
  }

  TIME(0x080476FC, 0x08047700, 0x0804D02Du);
  dir = PlayerDoubleTapDirection(10);
  TIME(0x08047702, 0x08047706, dir == 0 ? 0x0804773Bu : 0x08047709u);
  if (dir == 0) {
    TIME(0x0804773A, 0x0804773E, BACK);
    return;
  }

  p->unk3D = 2;
  p->unk40 = 44;
  TIME(0x08047708, 0x08047718, 0x080977E5u, IW, IW);
  m4aSongNumStart(112);
  if (dir > 0) {
    p->speedAirX += p->unk2C >> 2;
    TIME(0x0804771A, 0x08047726, 0x08047735u, IW, IW);
    TIME(0x08047734, 0x08047738, 0x0804773Bu, IW, IW);
  } else if (dir < 0) {
    p->speedAirX -= p->unk2C >> 2;
    TIME(0x0804771A, 0x0804771C, 0x08047729u);
    TIME(0x08047728, 0x08047738, 0x0804773Bu, IW, IW, IW, IW);
  }
  p->speedAirY = 0;
  TIME(0x0804773A, 0x0804773E, BACK);
}

void PlayerSonicAirAction(struct StagePlayer *p);
void PlayerTailsAirAction(struct StagePlayer *p);
void PlayerKnucklesAirAction(struct StagePlayer *p);

/** PlayerAirGravity, 0x0804456C: left and right in the air, twice as quick as on the ground and up to the top speed,
 *  turning the player to face that way unless it's springing, and while it rises, the air slowing it a little. */
void PlayerAirGravity(struct StagePlayer *p) {
  s32 accel = p->unk30 * 2;
  s32 top = p->unk2C;

  TIME(0x0804456C, 0x08044580, (s8)p->unk40 == 15 ? 0x08044637u : 0x08044583u, IW, IW, IW);
  if ((s8)p->unk40 == 15) {
    TIME(0x08044636, 0x0804463A, BACK);
    return;
  }
#ifndef MATCHING
  if (sa_rush_air(p)) return;
#endif

  TIME(0x08044582, 0x08044590, (p->moveState & 0x10) ? 0x08044601u : 0x08044593u, IW);
  if (!(p->moveState & 0x10)) {
    // the speed as the original's compiler kept it: a halfword, and the signed number it reads as
    s16 signedSpeed;
    u16 speed = p->speedAirX;

    TIME(0x08044592, 0x0804459C, (p->unk38 & 0x20) ? 0x0804459Fu : 0x080445CBu, IW, IW);
    if (p->unk38 & 0x20) {
#ifdef MATCHING
      signedSpeed = speed;
#endif
      TIME(0x0804459E, 0x080445A0, (s8)p->unk40 == 23 ? 0x080445A9u : 0x080445A3u);
      if ((s8)p->unk40 != 23) {
        p->moveState |= 1;
        TIME(0x080445A2, 0x080445A6, 0x080445A9u, IW);
      }
      signedSpeed = speed;
      speed = signedSpeed - accel;
      signedSpeed = speed;
      TIME(0x080445A8, 0x080445B8, signedSpeed >= -top ? 0x080445FFu : 0x080445BBu);
      if (signedSpeed < -top) {
        speed = signedSpeed + accel;
        signedSpeed = speed;
        TIME(0x080445BA, 0x080445C4, signedSpeed <= -top ? 0x080445FFu : 0x080445C7u);
        if (signedSpeed > -top) {
          speed = -top;
          TIME(0x080445C6, 0x080445C8, 0x080445FDu);
          TIME(0x080445FC, 0x080445FC, 0x080445FFu);
        }
      }
    } else if (p->unk38 & 0x10) {
      TIME(0x080445CA, 0x080445D0, 0x080445D3u);
      TIME(0x080445D2, 0x080445D4, (s8)p->unk40 != 23 ? 0x080445D7u : 0x080445DFu);
      if ((s8)p->unk40 != 23) {
        p->moveState &= ~1;
        TIME(0x080445D6, 0x080445DC, 0x080445DFu, IW);
      }
      signedSpeed = speed;
      speed = signedSpeed + accel;
      signedSpeed = speed;
      TIME(0x080445DE, 0x080445EC, signedSpeed > top ? 0x080445EFu : 0x080445FFu);
      if (signedSpeed > top) {
        speed = signedSpeed - accel;
        signedSpeed = speed;
        TIME(0x080445EE, 0x080445F8, signedSpeed < top ? 0x080445FBu : 0x080445FFu);
        if (signedSpeed < top) {
          speed = top;
          TIME(0x080445FA, 0x080445FC, 0x080445FFu);
        }
      }
    }
#ifndef MATCHING
    else {
      TIME(0x080445CA, 0x080445D0, 0x080445FFu);
    }
#endif
#ifdef MATCHING
    p->speedAirX = (accel = speed);
#else
    p->speedAirX = speed;
#endif
    TIME(0x080445FE, 0x080445FE, 0x08044601u, IW);
  }

  // the air's drag, a thirty-second of the speed, while rising
  TIME(0x08044600, 0x08044606, (u16)p->speedAirY > 0xBCFF ? 0x08044609u : 0x08044637u, IW);
  if ((u16)p->speedAirY > 0xBCFF) {
    s16 speed = p->speedAirX;
    s16 drag = p->speedAirX >> 5;
    TIME(0x08044608, 0x08044612, drag < 0 ? 0x08044615u : 0x08044625u, IW);
    if (drag < 0) {
      speed -= drag;
      TIME(0x08044614, 0x0804461C, speed > 0 ? 0x0804461Fu : 0x08044635u);
      if (speed > 0) {
        speed = 0;
        TIME(0x0804461E, 0x0804461E, 0x08044633u);
        TIME(0x08044632, 0x08044632, 0x08044635u);
      }
      p->speedAirX = speed;
      TIME(0x08044634, 0x08044634, 0x08044637u, IW);
    } else if (drag > 0) {
      TIME(0x08044624, 0x08044626, 0x08044629u);
      speed -= drag;
      TIME(0x08044628, 0x08044630, speed < 0 ? 0x08044633u : 0x08044635u);
      if (speed < 0) {
        speed = 0;
        TIME(0x08044632, 0x08044632, 0x08044635u);
      }
      p->speedAirX = speed;
      TIME(0x08044634, 0x08044634, 0x08044637u, IW);
    }
#ifndef MATCHING
    else {
      TIME(0x08044624, 0x08044626, 0x08044637u);
    }
#endif
  }
  TIME(0x08044636, 0x0804463A, BACK);
}

/** PlayerAirControl, 0x0804463C: a jump cut short when its button is let go, the character's own move when it's
 *  pressed again in the air, and a fall's speed kept under its limit. */
void PlayerAirControl(struct StagePlayer *p) {
  u32 state = p->moveState;
  u32 underwater = state & 0x40;
  s16 cap = -0x180;

  TIME(0x0804463C, 0x0804464A, underwater ? 0x08044651u : 0x0804464Du, IW);
  if (!underwater) {
    cap = -0x300;
    TIME(0x0804464C, 0x0804464E, 0x08044651u);
  }
  TIME(0x08044650, 0x08044658, (state & 0x100) ? 0x0804465Bu : 0x080446FBu);

  if (state & 0x100) {
    TIME(0x0804465A, 0x08044664, p->speedAirY < cap ? 0x08044667u : 0x08044681u, IW);
    if (p->speedAirY < cap) {
      TIME(0x08044666, 0x08044670, (p->unk38 & gUnknown_030060E0[0]) ? 0x08044711u : 0x08044673u, IW, IW);
      if (!(p->unk38 & gUnknown_030060E0[0])) {
        p->speedAirY = cap;
        TIME(0x08044672, 0x08044674, 0x08044711u, IW);
      }
    } else {
#ifndef MATCHING
      TIME(0x08044680, 0x08044686, gGameMode == 6 ? 0x08044711u : 0x08044689u, IW);
      if (gGameMode != 6) {
        TIME(0x08044688, 0x08044692, (s8)p->unk3D != 0 ? 0x08044711u : 0x08044695u, IW);
        if ((s8)p->unk3D == 0) {
          TIME(0x08044694, 0x0804469E, (p->unk3A & gUnknown_030060E0[0]) ? 0x080446A1u : 0x08044711u, IW, IW);
          if (p->unk3A & gUnknown_030060E0[0])
            TIME(0x080446A0, 0x080446AC, (s8)p->unk40 == 15 ? 0x08044711u : 0x080446AFu, IW);
        }
      }
#endif
      if (gGameMode != 6 && (s8)p->unk3D == 0 && (p->unk3A & gUnknown_030060E0[0]) && (s8)p->unk40 != 15) {
        p->moveState = state & ~0x10;
        p->unk3D = 1;
        TIME(0x080446AE, 0x080446C6, p->character == 1 ? 0x080446EBu : 0x080446C9u, IW, IW, IW);
#ifndef MATCHING
        if (p->character != 1) {
          TIME(0x080446C8, 0x080446CA, p->character > 1 ? 0x080446DDu : 0x080446CDu);
          if (p->character > 1) {
            TIME(0x080446DC, 0x080446DE, p->character == 2 ? 0x080446F3u : 0x080446E1u);
            if (p->character != 2) TIME(0x080446E0, 0x080446E0, 0x08044711u);
          } else {
            TIME(0x080446CC, 0x080446CE, p->character == 0 ? 0x080446E3u : 0x080446D1u);
            if (p->character != 0) TIME(0x080446D0, 0x080446D0, 0x08044711u);
          }
        }
#endif
        switch (p->character) {
          case 0:
            TIME(0x080446E2, 0x080446E6, 0x080478ADu);
            PlayerSonicAirAction(p);
            TIME(0x080446E8, 0x080446E8, 0x08044711u);
            break;
          case 1:
            TIME(0x080446EA, 0x080446EE, 0x08047FF1u);
            PlayerTailsAirAction(p);
            TIME(0x080446F0, 0x080446F0, 0x08044711u);
            break;
          case 2:
            TIME(0x080446F2, 0x080446F6, 0x08048115u);
            PlayerKnucklesAirAction(p);
            TIME(0x080446F8, 0x080446F8, 0x08044711u);
            break;
        }
      }
    }
  } else {
    TIME(0x080446FA, 0x08044702, (state & 0x200) ? 0x08044711u : 0x08044705u);
    if (!(state & 0x200)) {
      TIME(0x08044704, 0x0804470C, p->speedAirY < -0xBD0 ? 0x0804470Fu : 0x08044711u, IW);
      if (p->speedAirY < -0xBD0) {
        p->speedAirY = -0xBD0;
        TIME(0x0804470E, 0x0804470E, 0x08044711u, IW);
      }
    }
  }
  TIME(0x08044710, 0x08044714, BACK);
}

/** PlayerApplyGravity, 0x08047100: the fall a frame faster, less under water. */
void PlayerApplyGravity(struct StagePlayer *p) {
  TIME(0x08047100, 0x0804710A, (p->moveState & 0x40) ? 0x08047113u : 0x0804710Du, IW);
  if (!(p->moveState & 0x40)) {
    p->speedAirY += 42;
    TIME(0x0804710C, 0x08047110, 0x08047117u, IW);
  } else {
    p->speedAirY += 12;
    TIME(0x08047112, 0x08047114, 0x08047117u, IW);
  }
  TIME(0x08047116, 0x08047118, BACK, IW);
}

/** PlayerUpdateAirRotation, 0x080471F0: in the air the player turns back upright two steps a frame, or spins four
 *  a frame the way it faces in its tumbling pose. */
void PlayerUpdateAirRotation(struct StagePlayer *p) {
  s32 rot = (s8)p->unk14;

  TIME(0x080471F0, 0x08047200, (s8)p->unk40 == 23 ? 0x08047203u : 0x0804721Du, IW, IW);
  if ((s8)p->unk40 == 23) {
    if (p->moveState & 1) {
      p->unk14 -= 4;
    } else {
      p->unk14 += 4;
    }
    return;
  }

  TIME(0x0804721C, 0x0804721E, rot < 0 ? 0x08047221u : 0x08047229u);
  if (rot < 0) {
    rot += 2;
    TIME(0x08047220, 0x08047224, rot > 0 ? 0x08047227u : 0x08047235u);
    if (rot > 0) {
      rot = 0;
      TIME(0x08047226, 0x08047226, 0x08047233u);
      TIME(0x08047232, 0x08047232, 0x08047235u);
    }
  } else if (rot > 0) {
    rot -= 2;
    TIME(0x08047228, 0x08047230, rot < 0 ? 0x08047233u : 0x08047235u);
    if (rot < 0) {
      rot = 0;
      TIME(0x08047232, 0x08047232, 0x08047235u);
    }
  }
#ifndef MATCHING
  else {
    TIME(0x08047228, 0x0804722A, 0x08047235u);
  }
#endif
  p->unk14 = rot;
  TIME(0x08047234, 0x08047236, BACK, IW);
}

u16 ArcTan2(s32 x, s32 y);
s32 PlayerSensorPairUpTurned(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairDownTurned(struct StagePlayer *p, u8 *rot, s32 *out);
void PlayerLand(struct StagePlayer *p);

/** PlayerAirCollideDown, 0x080428CC: falling, the walls at the player's sides stop it, and the ground under its feet,
 *  if it's near enough for the fall's speed, lands it: on a wall-steep slope its speed is the fall's, at most
 *  0xBD0, on a flat one its run is the air's, and between, half the fall's. */
void PlayerAirCollideDown(struct StagePlayer *p) {
  u8 rotation;
  s32 fnOut;
  s32 result;
  s32 playerX, playerY;
  s32 playerX2, playerY2;
  s32 *ptr;
  u32 mask;
  u32 mask2 = p->unk27;

  playerX = (p->x >> 8) - (3 + p->unkE);
  playerY = p->y >> 8;
  mask = mask2;
  TIME(0x080428CC, 0x080428F8, p->speedAirY < 0x300 ? 0x080428FBu : 0x080428FFu, IW, IW, IW, IW, IW);
  if (p->speedAirY < 0x300) {
    mask = 0x80;
    mask |= mask2;
    TIME(0x080428FA, 0x080428FC, 0x080428FFu);
  }
  TIME(0x080428FE, 0x08042910, 0x0803FA41u);
  result = PlayerSensorCast(playerX, playerY, mask, -8, NULL, CODE(GetTileWidthAndRotation));
  TIME(0x08042912, 0x08042916, result <= 0 ? 0x08042919u : 0x08042923u);
  if (result <= 0) {
    p->x -= result << 8;
    p->speedAirX = 0;
    TIME(0x08042918, 0x08042920, 0x08042923u, IW, IW, IW);
  }

  playerX2 = (p->x >> 8) + (3 + p->unkE);
  playerY2 = p->y >> 8;
  mask = mask2;
  TIME(0x08042922, 0x0804293A, p->speedAirY < 0x300 ? 0x0804293Du : 0x08042941u, IW, IW, IW, IW);
  if (p->speedAirY < 0x300) {
    mask |= 0x80;
    TIME(0x0804293C, 0x0804293E, 0x08042941u);
  }
  TIME(0x08042940, 0x0804294C, 0x0803FA41u);
  result = PlayerSensorCast(playerX2, playerY2, mask, 8, NULL, CODE(GetTileWidthAndRotation));
  TIME(0x0804294E, 0x08042952, result <= 0 ? 0x08042955u : 0x0804295Fu);
  if (result <= 0) {
    p->x += result << 8;
    p->speedAirX = 0;
    TIME(0x08042954, 0x0804295C, 0x0804295Fu, IW, IW, IW);
  }

  ptr = &fnOut;
  TIME(0x0804295E, 0x0804296A, (gStageFlags & 0x80) ? 0x0804296Du : 0x08042985u, IW);
  if (gStageFlags & 0x80) {
    TIME(0x0804296C, 0x08042972, 0x08046DB5u);
    result = PlayerSensorPairUpTurned(p, &rotation, ptr);
    TIME(0x08042974, 0x08042974, 0x0804298Du);
  } else {
    TIME(0x08042984, 0x0804298A, 0x08046E01u);
    result = PlayerSensorPairDownTurned(p, &rotation, ptr);
  }

  TIME(0x0804298C, 0x08042990, result < 0 ? 0x08042993u : 0x08042A27u);
  if (result < 0) {
    s8 rotCopy;
    s32 near = p->speedAirY >> 8;
    near += 6;
    near = -near;

    TIME(0x08042992, 0x0804299E, result >= near ? 0x080429A7u : 0x080429A1u, IW);
#ifndef MATCHING
    if (result < near) TIME(0x080429A0, 0x080429A4, fnOut >= near ? 0x080429A7u : 0x08042A27u);
#endif
    if (result >= near || fnOut >= near) {
      s32 airY;
      p->unk14 = rotation;
      TIME(0x080429A6, 0x080429B6, (gStageFlags & 0x80) ? 0x080429B9u : 0x080429BBu, IW, IW, IW);
      if (gStageFlags & 0x80) {
        result = -result;
        TIME(0x080429B8, 0x080429B8, 0x080429BBu);
      }
      p->y += result << 8;
      TIME(0x080429BA, 0x080429C6, 0x08042815u, IW, IW);
      PlayerLand(p);

      TIME(0x080429C8, 0x080429D6, ((rotation + 32) & 0x40) ? 0x080429D9u : 0x080429F1u, IW);
      if ((rotation + 32) & 0x40) {
        p->speedAirX = 0;
        TIME(0x080429D8, 0x080429E6, p->speedAirY > 0xBD0 ? 0x080429E9u : 0x08042A0Bu, IW, IW);
        if (p->speedAirY > 0xBD0) {
          p->speedAirY = 0xBD0;
          TIME(0x080429E8, 0x080429EA, 0x08042A0Bu, IW);
        }
      } else {
        TIME(0x080429F0, 0x080429FA, ((rotation + 16) & 0x20) ? 0x08042A03u : 0x080429FDu);
        if (!((rotation + 16) & 0x20)) {
          p->speedAirY = 0;
          p->speedGroundX = p->speedAirX;
          TIME(0x080429FC, 0x08042A00, 0x08042A25u, IW, IW);
          TIME(0x08042A24, 0x08042A32, BACK, IW);
          return;
        } else {
          p->speedAirY >>= 1;
          TIME(0x08042A02, 0x08042A08, 0x08042A0Bu, IW, IW);
        }
      }

      airY = p->speedAirY;
      TIME(0x08042A0A, 0x08042A10, airY < 0 ? 0x08042A13u : 0x08042A15u, IW);
      if (airY < 0) {
        airY = -airY;
        TIME(0x08042A12, 0x08042A12, 0x08042A15u);
      }
      p->speedGroundX = airY;
      rotCopy = rotation;
      TIME(0x08042A14, 0x08042A20, rotCopy < 0 ? 0x08042A23u : 0x08042A27u, IW, IW);
      if (rotCopy < 0) {
        p->speedGroundX = -airY;
        TIME(0x08042A22, 0x08042A24, 0x08042A27u, IW);
      }
    }
  }
  TIME(0x08042A26, 0x08042A32, BACK);
}

/** PlayerAirCollideUp, 0x08042A34: rising, the walls at the player's sides stop it, and a ceiling over it stops the
 *  rise, or, steep enough to run on, takes the player onto it at the rise's speed. */
void PlayerAirCollideUp(struct StagePlayer *p) {
  u8 rotation;
  s32 fnOut;
  s32 result;
  s32 playerX, playerY;
  s32 playerX2, playerY2;
  s32 *ptr;
  u32 mask;
  u32 mask2 = p->unk27;

  playerX = (p->x >> 8) - (3 + p->unkE);
  playerY = p->y >> 8;
  mask = mask2;
  TIME(0x08042A34, 0x08042A60, p->speedAirY < 0x300 ? 0x08042A63u : 0x08042A67u, IW, IW, IW, IW, IW);
  if (p->speedAirY < 0x300) {
    mask = 0x80;
    mask |= mask2;
    TIME(0x08042A62, 0x08042A64, 0x08042A67u);
  }
  TIME(0x08042A66, 0x08042A78, 0x0803FA41u);
  result = PlayerSensorCast(playerX, playerY, mask, -8, NULL, CODE(GetTileWidthAndRotation));
  TIME(0x08042A7A, 0x08042A7E, result <= 0 ? 0x08042A81u : 0x08042A8Bu);
  if (result <= 0) {
    p->x -= result << 8;
    p->speedAirX = 0;
    TIME(0x08042A80, 0x08042A88, 0x08042A8Bu, IW, IW, IW);
  }

  playerX2 = (p->x >> 8) + (3 + p->unkE);
  playerY2 = p->y >> 8;
  mask = mask2;
  TIME(0x08042A8A, 0x08042AA2, p->speedAirY < 0x300 ? 0x08042AA5u : 0x08042AA9u, IW, IW, IW, IW);
  if (p->speedAirY < 0x300) {
    mask |= 0x80;
    TIME(0x08042AA4, 0x08042AA6, 0x08042AA9u);
  }
  TIME(0x08042AA8, 0x08042AB4, 0x0803FA41u);
  result = PlayerSensorCast(playerX2, playerY2, mask, 8, NULL, CODE(GetTileWidthAndRotation));
  TIME(0x08042AB6, 0x08042ABA, result <= 0 ? 0x08042ABDu : 0x08042AC7u);
  if (result <= 0) {
    p->x += result << 8;
    p->speedAirX = 0;
    TIME(0x08042ABC, 0x08042AC4, 0x08042AC7u, IW, IW, IW);
  }

  ptr = &fnOut;
  TIME(0x08042AC6, 0x08042AD2, (gStageFlags & 0x80) ? 0x08042AD5u : 0x08042AEDu, IW);
  if (gStageFlags & 0x80) {
    TIME(0x08042AD4, 0x08042ADA, 0x08046E01u);
    result = PlayerSensorPairDownTurned(p, &rotation, ptr);
    TIME(0x08042ADC, 0x08042ADC, 0x08042AF5u);
  } else {
    TIME(0x08042AEC, 0x08042AF2, 0x08046DB5u);
    result = PlayerSensorPairUpTurned(p, &rotation, ptr);
  }

  TIME(0x08042AF4, 0x08042AF8, result <= 0 ? 0x08042AFBu : 0x08042B4Du);
  if (result <= 0) {
    if (gStageFlags & 0x80) result = -result;
    p->y -= result << 8;

    if ((rotation + 32) & 0x40) {
      s8 *pt = (s8 *)&rotation;
      if ((*pt - 0x40) > 0) {
        s32 speed;
        p->unk14 = rotation;
        PlayerLand(p);
        speed = p->speedAirY;
        if (speed < 0) speed = -speed;
        p->speedGroundX = speed;
        return;
      }
    }
    p->speedAirY = 0;
  }
  TIME(0x08042B4C, 0x08042B58, BACK);
}

/** PlayerAirCollideLeft, 0x08042B5C: going left, a wall there stops the player, keeping the fall as its run; a
 *  ceiling stops a rise, and the ground under its feet lands it, its run the air's. */
void PlayerAirCollideLeft(struct StagePlayer *p) {
  u8 rotation;
  s32 fnOut;
  s32 result;
  s32 *ptr;
  u16 gravity;
  u32 mask;
  u32 mask2 = p->unk27;

  gravity = gStageFlags & 0x80;
  TIME(0x08042B5C, 0x08042B76, gravity ? 0x08042BB9u : 0x08042B79u, IW, IW);
  if (!gravity) {
    s32 playerX = (p->x >> 8) - (3 + p->unkE);
    s32 playerY = p->y >> 8;
    mask = mask2;
    TIME(0x08042B78, 0x08042B94, p->speedAirY > 0x2FF ? 0x08042B9Bu : 0x08042B97u, IW, IW, IW, IW);
    if (p->speedAirY < 0x300) {
      mask |= 0x80;
      TIME(0x08042B96, 0x08042B98, 0x08042B9Bu);
    }
    TIME(0x08042B9A, 0x08042BA8, 0x08042BD7u);
    TIME(0x08042BD6, 0x08042BD8, 0x0803FA41u);
    result = PlayerSensorCast(playerX, playerY, mask, -8, NULL, CODE(GetTileWidthAndRotation));
  } else {
    s32 playerX = (p->x >> 8) - (3 + p->unkE);
    s32 playerY = p->y >> 8;
    TIME(0x08042BB8, 0x08042BD8, 0x0803FA41u, IW, IW, IW);
    result = PlayerSensorCast(playerX, playerY, mask2, -8, NULL, CODE(GetTileWidthAndRotation));
  }

  TIME(0x08042BDA, 0x08042BDE, result <= 0 ? 0x08042BE1u : 0x08042BF1u);
  if (result <= 0) {
    p->x -= result << 8;
    p->speedAirX = 0;
    p->speedGroundX = p->speedAirY;
    TIME(0x08042BE0, 0x08042BEE, 0x08042BF1u, IW, IW, IW, IW, IW);
  }

  ptr = &fnOut;
  TIME(0x08042BF0, 0x08042BFC, (gStageFlags & 0x80) ? 0x08042BFFu : 0x08042C15u, IW);
  if (gStageFlags & 0x80) {
    TIME(0x08042BFE, 0x08042C06, 0x08046E01u);
    result = PlayerSensorPairDownTurned(p, &rotation, ptr);
    TIME(0x08042C08, 0x08042C08, 0x08042C1Fu);
  } else {
    TIME(0x08042C14, 0x08042C1C, 0x08046DB5u);
    result = PlayerSensorPairUpTurned(p, &rotation, ptr);
  }

  TIME(0x08042C1E, 0x08042C22, result <= 0 ? 0x08042C25u : 0x08042C4Du);
  if (result <= 0) {
    TIME(0x08042C24, 0x08042C2E, (gStageFlags & 0x80) ? 0x08042C31u : 0x08042C33u, IW);
    if (gStageFlags & 0x80) {
      result = -result;
      TIME(0x08042C30, 0x08042C30, 0x08042C33u);
    }
    p->y -= result << 8;
    TIME(0x08042C32, 0x08042C40, p->speedAirY < 0 ? 0x08042C43u : 0x08042CABu, IW, IW, IW);
    if (p->speedAirY < 0) {
      p->speedAirY = 0;
      TIME(0x08042C42, 0x08042C46, 0x08042CABu, IW);
    }
  } else {
    TIME(0x08042C4C, 0x08042C52, p->speedAirY < 0 ? 0x08042CABu : 0x08042C55u, IW);
    if (p->speedAirY >= 0) {
      TIME(0x08042C54, 0x08042C5E, (gStageFlags & 0x80) ? 0x08042C61u : 0x08042C71u, IW);
      if (gStageFlags & 0x80) {
        TIME(0x08042C60, 0x08042C68, 0x08046DB5u);
        result = PlayerSensorPairUpTurned(p, &rotation, &fnOut);
        TIME(0x08042C6A, 0x08042C6A, 0x08042C7Bu);
      } else {
        TIME(0x08042C70, 0x08042C78, 0x08046E01u);
        result = PlayerSensorPairDownTurned(p, &rotation, &fnOut);
      }
      TIME(0x08042C7A, 0x08042C7E, result <= 0 ? 0x08042C81u : 0x08042CABu);
      if (result <= 0) {
        TIME(0x08042C80, 0x08042C8A, (gStageFlags & 0x80) ? 0x08042C8Du : 0x08042C8Fu, IW);
        if (gStageFlags & 0x80) {
          result = -result;
          TIME(0x08042C8C, 0x08042C8C, 0x08042C8Fu);
        }
        p->y += result << 8;
        p->unk14 = rotation;
        TIME(0x08042C8E, 0x08042CA2, 0x08042815u, IW, IW, IW, IW);
        PlayerLand(p);
        p->speedAirY = 0;
        p->speedGroundX = p->speedAirX;
        TIME(0x08042CA4, 0x08042CA8, 0x08042CABu, IW, IW, IW);
      }
    }
  }
  TIME(0x08042CAA, 0x08042CB0, BACK);
}

/** PlayerAirCollideRight, 0x08042CB8: going right, the same as PlayerAirCollideLeft going left. */
void PlayerAirCollideRight(struct StagePlayer *p) {
  u8 rotation;
  s32 fnOut;
  s32 result;
  s32 *ptr;
  u16 gravity;
  u32 mask;
  u32 mask2 = p->unk27;

  gravity = gStageFlags & 0x80;
  TIME(0x08042CB8, 0x08042CD2, gravity ? 0x08042D0Du : 0x08042CD5u, IW, IW);
  if (!gravity) {
    s32 playerX = (p->x >> 8) + (3 + p->unkE);
    s32 playerY = p->y >> 8;
    mask = mask2;
    TIME(0x08042CD4, 0x08042CEE, p->speedAirY > 0x2FF ? 0x08042CF5u : 0x08042CF1u, IW, IW, IW, IW);
    if (p->speedAirY < 0x300) {
      mask |= 0x80;
      TIME(0x08042CF0, 0x08042CF2, 0x08042CF5u);
    }
    TIME(0x08042CF4, 0x08042CFE, 0x08042D27u);
    TIME(0x08042D26, 0x08042D2A, 0x0803FA41u);
    result = PlayerSensorCast(playerX, playerY, mask, 8, NULL, CODE(GetTileWidthAndRotation));
  } else {
    s32 playerX = (p->x >> 8) + (3 + p->unkE);
    s32 playerY = p->y >> 8;
    TIME(0x08042D0C, 0x08042D2A, 0x0803FA41u, IW, IW, IW);
    result = PlayerSensorCast(playerX, playerY, mask2, 8, NULL, CODE(GetTileWidthAndRotation));
  }

  TIME(0x08042D2C, 0x08042D30, result <= 0 ? 0x08042D33u : 0x08042D43u);
  if (result <= 0) {
    p->x += result << 8;
    p->speedAirX = 0;
    p->speedGroundX = p->speedAirY;
    TIME(0x08042D32, 0x08042D40, 0x08042D43u, IW, IW, IW, IW, IW);
  }

  ptr = &fnOut;
  TIME(0x08042D42, 0x08042D4E, (gStageFlags & 0x80) ? 0x08042D51u : 0x08042D65u, IW);
  if (gStageFlags & 0x80) {
    TIME(0x08042D50, 0x08042D58, 0x08046E01u);
    result = PlayerSensorPairDownTurned(p, &rotation, ptr);
    TIME(0x08042D5A, 0x08042D5A, 0x08042D6Fu);
  } else {
    TIME(0x08042D64, 0x08042D6C, 0x08046DB5u);
    result = PlayerSensorPairUpTurned(p, &rotation, ptr);
  }

  TIME(0x08042D6E, 0x08042D72, result <= 0 ? 0x08042D75u : 0x08042D9Du);
  if (result <= 0) {
    TIME(0x08042D74, 0x08042D7E, (gStageFlags & 0x80) ? 0x08042D81u : 0x08042D83u, IW);
    if (gStageFlags & 0x80) {
      result = -result;
      TIME(0x08042D80, 0x08042D80, 0x08042D83u);
    }
    p->y -= result << 8;
    TIME(0x08042D82, 0x08042D90, p->speedAirY < 0 ? 0x08042D93u : 0x08042DFBu, IW, IW, IW);
    if (p->speedAirY < 0) {
      p->speedAirY = 0;
      TIME(0x08042D92, 0x08042D96, 0x08042DFBu, IW);
    }
  } else {
    TIME(0x08042D9C, 0x08042DA2, p->speedAirY < 0 ? 0x08042DFBu : 0x08042DA5u, IW);
    if (p->speedAirY >= 0) {
      TIME(0x08042DA4, 0x08042DAE, (gStageFlags & 0x80) ? 0x08042DB1u : 0x08042DC1u, IW);
      if (gStageFlags & 0x80) {
        TIME(0x08042DB0, 0x08042DB8, 0x08046DB5u);
        result = PlayerSensorPairUpTurned(p, &rotation, &fnOut);
        TIME(0x08042DBA, 0x08042DBA, 0x08042DCBu);
      } else {
        TIME(0x08042DC0, 0x08042DC8, 0x08046E01u);
        result = PlayerSensorPairDownTurned(p, &rotation, &fnOut);
      }
      TIME(0x08042DCA, 0x08042DCE, result <= 0 ? 0x08042DD1u : 0x08042DFBu);
      if (result <= 0) {
        TIME(0x08042DD0, 0x08042DDA, (gStageFlags & 0x80) ? 0x08042DDDu : 0x08042DDFu, IW);
        if (gStageFlags & 0x80) {
          result = -result;
          TIME(0x08042DDC, 0x08042DDC, 0x08042DDFu);
        }
        p->y += result << 8;
        p->unk14 = rotation;
        TIME(0x08042DDE, 0x08042DF2, 0x08042815u, IW, IW, IW, IW);
        PlayerLand(p);
        p->speedAirY = 0;
        p->speedGroundX = p->speedAirX;
        TIME(0x08042DF4, 0x08042DF8, 0x08042DFBu, IW, IW, IW);
      }
    }
  }
  TIME(0x08042DFA, 0x08042E00, BACK);
}

/** PlayerAirCollision, 0x08042E08: the player's collision in the air, by which way it's moving, a quarter of a turn
 *  each, the way being straight down when it's still. */
void PlayerAirCollision(struct StagePlayer *p) {
  s16 airY = p->speedAirY;
  u8 arcResult = (gStageFlags & 0x80) ? 0x80 : 0;
  s16 airX = p->speedAirX;

  TIME(0x08042E08, 0x08042E2A, airX ? 0x08042E31u : 0x08042E2Du, IW, IW, IW);
  if (airX || airY) {
#ifndef MATCHING
    if (!airX) TIME(0x08042E2C, 0x08042E2E, 0x08042E31u);
#endif
    TIME(0x08042E30, 0x08042E38, 0x080997D9u);
    // the BIOS's ArcTan2, from its stub's swi, which the console's clock times as the emulator stalls for it, and the
    // stub's way back
#ifndef MATCHING
    gba_clock_swi(0x080997D8, 0x0A, (u32)(s32)airX, (u32)(s32)airY, 0, NULL);
#endif
    TIME(0x080997DA, 0x080997DA, BACK);
    arcResult = ArcTan2(airX, airY) >> 8;
    TIME(0x08042E3A, 0x08042E3C, 0x08042E3Fu);
  }
#ifndef MATCHING
  else {
    TIME(0x08042E2C, 0x08042E2E, 0x08042E3Fu);
  }
#endif
  arcResult = (arcResult - 0x20) & 0xC0;

  TIME(0x08042E3E, 0x08042E4E, (arcResult >> 6) == 1 ? 0x08042E7Bu : 0x08042E51u);
#ifndef MATCHING
  if ((arcResult >> 6) == 2) {
    TIME(0x08042E50, 0x08042E52, 0x08042E61u);
    TIME(0x08042E60, 0x08042E62, 0x08042E73u);
  } else if ((arcResult >> 6) == 3) {
    TIME(0x08042E50, 0x08042E52, 0x08042E61u);
    TIME(0x08042E60, 0x08042E66, 0x08042E83u);
  } else if ((arcResult >> 6) == 0) {
    TIME(0x08042E50, 0x08042E56, 0x08042E6Bu);
  }
#endif
  switch (arcResult >> 6) {
    case 0:
      TIME(0x08042E6A, 0x08042E6E, 0x080428CDu);
      PlayerAirCollideDown(p);
      TIME(0x08042E70, 0x08042E70, 0x08042E89u);
      break;
    case 2:
      TIME(0x08042E72, 0x08042E76, 0x08042A35u);
      PlayerAirCollideUp(p);
      TIME(0x08042E78, 0x08042E78, 0x08042E89u);
      break;
    case 1:
      TIME(0x08042E7A, 0x08042E7E, 0x08042B5Du);
      PlayerAirCollideLeft(p);
      TIME(0x08042E80, 0x08042E80, 0x08042E89u);
      break;
    case 3:
      TIME(0x08042E82, 0x08042E86, 0x08042CB9u);
      PlayerAirCollideRight(p);
      break;
  }
  TIME(0x08042E88, 0x08042E8C, BACK);
}
