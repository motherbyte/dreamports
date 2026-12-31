// Amy's movement in an act: her ground hammer attack and hammer jump, ground movement, and movement dispatch.
#include "stage_player_amy.h"
#include "time.h"

extern const s16 gSineTable[];

s32 PlayerCastCeilingSensor(u8 angle, struct StagePlayer *p);
void PlayerSpecialState(struct StagePlayer *p);
void PlayerGroundCollisionWall(struct StagePlayer *p);
void PlayerUpdateAirInput(struct StagePlayer *p);
void PlayerUpdateAirTimer(struct StagePlayer *p);
void PlayerAirControl(struct StagePlayer *p);
void PlayerAirGravity(struct StagePlayer *p);
void PlayerApplyGravity(struct StagePlayer *p);
void PlayerUpdateAirRotation(struct StagePlayer *p);
void PlayerAirCollision(struct StagePlayer *p);
void PlayerGlideCollision(struct StagePlayer *p);
void PlayerGlideLand(struct StagePlayer *p);
s32 PlayerSensorPairFeet(struct StagePlayer *p, u8 *rot, s32 *out);
struct Task *CreateBrakingDustEffect(s32 x, s32 y);

// the frames since the act started
#define gStageTime gUnknown_03005120

#define UPSIDE_DOWN (gStageFlags & 0x80)
#define GLIDE_IN_AIR 0x02

/** PlayerAmyCheckAttack, 0x0804933C: B pressed on the ground as Amy swings her hammer, or with Down held launches her
 *  hammer jump if there is ceiling room. */
s32 PlayerAmyCheckAttack(struct StagePlayer *p) {
  u8 rot;

  TIME(0x0804933C, 0x0804934A, (p->unk3A & gUnknown_030060E0[1]) ? 0x0804934Du : 0x080493C1u, IW, IW);
  if (!(p->unk3A & gUnknown_030060E0[1])) {
    TIME(0x080493C0, 0x080493C2, 0x08049443u);
    TIME(0x08049442, 0x08049446, BACK);
    return 0;
  }
  TIME(0x0804934C, 0x08049356, (p->moveState & 0x8000) ? 0x080493C1u : 0x08049359u, IW);
  if (p->moveState & 0x8000) {
    TIME(0x080493C0, 0x080493C2, 0x08049443u);
    TIME(0x08049442, 0x08049446, BACK);
    return 0;
  }

  rot = p->unk14;
  TIME(0x08049358, 0x08049364, (p->unk38 & 0x80) ? 0x08049391u : 0x08049367u, IW, IW);
  if (!(p->unk38 & 0x80)) {
    TIME(0x08049366, 0x0804936E, (s8)(rot + 64) <= 0 ? 0x080493C1u : 0x08049371u);
    if ((s8)(rot + 64) <= 0) {
      TIME(0x080493C0, 0x080493C2, 0x08049443u);
      TIME(0x08049442, 0x08049446, BACK);
      return 0;
    }
    TIME(0x08049370, 0x08049376, (p->moveState & 0x20) ? 0x080493C1u : 0x08049379u);
    if (p->moveState & 0x20) {
      TIME(0x080493C0, 0x080493C2, 0x08049443u);
      TIME(0x08049442, 0x08049446, BACK);
      return 0;
    }

    p->unk3E = 1;
    p->unk40 = 87;
    TIME(0x08049378, 0x08049388, 0x0803C579u, IW, IW);
    CreateAmyAttackHeartEffect();
    TIME(0x0804938A, 0x0804938A, 0x08049441u);
    TIME(0x08049440, 0x08049440, 0x08049443u);
    TIME(0x08049442, 0x08049446, BACK);
    return 1;
  } else {
    s32 jumpForce;

    TIME(0x08049390, 0x0804939A, (gStageFlags & 0x80) ? 0x0804939Du : 0x080493AFu, IW);
    if (gStageFlags & 0x80) {
      rot += 64;
      rot = -rot;
      rot -= 64;
      TIME(0x0804939C, 0x080493AC, 0x080493AFu);
    }

    TIME(0x080493AE, 0x080493BA, 0x08043AA5u);
    if (PlayerCastCeilingSensor((u8)(rot + 128), p) <= 3) {
      TIME(0x080493BC, 0x080493BE, 0x080493C1u);
      TIME(0x080493C0, 0x080493C2, 0x08049443u);
      TIME(0x08049442, 0x08049446, BACK);
      return 0;
    }
    TIME(0x080493BC, 0x080493BE, 0x080493C9u);

    p->unk40 = 86;
    TIME(0x080493C8, 0x080493DC, (p->moveState & 0x40) ? 0x080493DFu : 0x080493E3u, IW, IW);
#ifndef MATCHING
    if (p->moveState & 0x40) TIME(0x080493DE, 0x080493E0, 0x080493E3u);
#endif
    jumpForce = (p->moveState & 0x40) ? 0x360 : 0x600;
    rot = p->unk14 - 64;
    p->speedAirX += ((gSineTable[rot * 4 + 256] >> 6) * jumpForce) >> 8;
    p->speedAirY += ((gSineTable[rot * 4] >> 6) * jumpForce) >> 8;

    p->moveState |= 2;
    p->moveState &= ~0x1000020;
    p->moveState |= 0x100;
    p->moveState &= ~0x800;

    TIME(0x080493E2, 0x08049430, 0x080977E5u, IW, ROM, gSineTable[rot * 4 + 256] >> 6, IW, IW, ROM,
         gSineTable[rot * 4] >> 6, IW, IW, IW);
    m4aSongNumStart(116);
    p->moveState &= ~0x4000000;
    p->moveState |= 0x2000000;
    TIME(0x08049432, 0x0804943E, 0x08049441u, IW, IW);
    TIME(0x08049440, 0x08049440, 0x08049443u);
    TIME(0x08049442, 0x08049446, BACK);
    return 1;
  }
}

/** PlayerAmyAirAttack, 0x08049458: B pressed in the air as Amy starts her midair hammer swing or hammer swirl. */
void PlayerAmyAirAttack(struct StagePlayer *p) {
  TIME(0x08049458, 0x08049466, (s8)p->unk3E != 0 ? 0x080494AFu : 0x08049469u, IW);
  if ((s8)p->unk3E != 0) {
    TIME(0x080494AE, 0x080494B2, BACK);
    return;
  }
  TIME(0x08049468, 0x08049472, (p->unk3A & gUnknown_030060E0[1]) ? 0x08049475u : 0x080494AFu, IW, IW);
  if (!(p->unk3A & gUnknown_030060E0[1])) {
    TIME(0x080494AE, 0x080494B2, BACK);
    return;
  }
  TIME(0x08049474, 0x0804947E, (s8)p->unk40 == 15 ? 0x080494AFu : 0x08049481u, IW);
  if ((s8)p->unk40 == 15) {
    TIME(0x080494AE, 0x080494B2, BACK);
    return;
  }

  p->unk3E = 1;
  TIME(0x08049480, 0x0804948C, (p->unk38 & 0x80) ? 0x0804948Fu : 0x080494A1u, IW, IW);
  if (p->unk38 & 0x80) {
    TIME(0x0804948E, 0x08049492, 0x080977E5u);
    m4aSongNumStart(131);
    p->unk40 = 90;
    p->speedAirX = 0;
    TIME(0x08049494, 0x0804949A, 0x080494ABu, IW, IW);
  } else {
    TIME(0x080494A0, 0x080494A4, 0x080977E5u);
    m4aSongNumStart(130);
    p->unk40 = 89;
    TIME(0x080494A6, 0x080494A8, 0x080494ABu, IW);
  }
  TIME(0x080494AA, 0x080494AC, 0x0803C579u);
  CreateAmyAttackHeartEffect();
  TIME(0x080494AE, 0x080494B2, BACK);
}

/** PlayerAmyGroundMove, 0x080494B4: Amy's ground step: normal running and attack or jump checks, or decelerating while
 *  swinging her hammer and queuing a follow-up press. */
void PlayerAmyGroundMove(struct StagePlayer *p) {
  TIME(0x080494B4, 0x080494C2, (s8)p->unk3E != 0 ? 0x0804951Fu : 0x080494C5u, IW);
  if ((s8)p->unk3E == 0) {
    TIME(0x080494C4, 0x080494CA, gGameMode == 6 ? 0x080494D7u : 0x080494CDu, IW);
    if (gGameMode != 6) {
      TIME(0x080494CC, 0x080494D0, 0x0804933Du);
      if (PlayerAmyCheckAttack(p)) {
        TIME(0x080494D2, 0x080494D4, 0x080495B7u);
        TIME(0x080495B6, 0x080495BA, BACK);
        return;
      }
      TIME(0x080494D2, 0x080494D4, 0x080494D7u);
    }

    TIME(0x080494D6, 0x080494DA, 0x0804421Du);
    if (PlayerCheckCrouchOrRoll(p)) {
      TIME(0x080494DC, 0x080494DE, 0x080495B7u);
      TIME(0x080495B6, 0x080495BA, BACK);
      return;
    }
    TIME(0x080494DC, 0x080494DE, 0x080494E1u);

    TIME(0x080494E0, 0x080494EA, (p->moveState & 0x200) ? 0x080494F9u : 0x080494EDu, IW);
    if (!(p->moveState & 0x200)) {
      TIME(0x080494EC, 0x080494F0, 0x08046F79u);
      PlayerApplySlopeForce(p);
      TIME(0x080494F2, 0x080494F2, 0x080494FFu);
    } else {
      TIME(0x080494F8, 0x080494FC, 0x08046FE5u);
      PlayerRollSlopeForce(p);
    }

    TIME(0x080494FE, 0x08049502, 0x08044F49u);
    PlayerGroundAccel(p);
    TIME(0x08049504, 0x08049508, 0x08043E8Du);
    PlayerClampToStageBounds(p);
    TIME(0x0804950A, 0x0804950E, 0x080470B5u);
    PlayerUpdatePosition(p);
    TIME(0x08049510, 0x08049514, 0x0804386Du);
    PlayerFloorCollision(p);
    TIME(0x08049516, 0x0804951A, 0x080471A1u);
    PlayerCheckSlopeFall(p);
    TIME(0x0804951C, 0x0804951C, 0x080495B7u);
  } else {
    s32 speed;

    TIME(0x0804951E, 0x08049524, gGameMode == 6 ? 0x08049567u : 0x08049527u, IW);
    if (gGameMode != 6) {
#ifdef MATCHING
      asm("" ::: "memory");
#else
      TIME(0x08049526, 0x0804952C, (s8)p->unk3E != 1 ? 0x08049567u : 0x0804952Fu, IW);
      if ((s8)p->unk3E == 1) {
        TIME(0x0804952E, 0x08049538, (p->moveState & 0x400) ? 0x08049567u : 0x0804953Bu, IW);
        if (!(p->moveState & 0x400)) {
          TIME(0x0804953A, 0x08049542, (s8)(p->unk14 + 64) <= 0 ? 0x08049567u : 0x08049545u, IW);
          if ((s8)(p->unk14 + 64) > 0) {
            TIME(0x08049544, 0x0804954A, (p->moveState & 0x20) ? 0x08049567u : 0x0804954Du);
            if (!(p->moveState & 0x20)) {
              TIME(0x0804954C, 0x08049556, (s8)p->unk3F != 0 ? 0x08049567u : 0x08049559u, IW);
              if ((s8)p->unk3F == 0) {
                TIME(0x08049558, 0x08049562, (p->unk3A & gUnknown_030060E0[1]) ? 0x08049565u : 0x08049567u, IW, IW);
              }
            }
          }
        }
      }
#endif
      if ((s8)p->unk3E == 1 && !(p->moveState & 0x400) && (s8)(p->unk14 + 64) > 0
          && !(p->moveState & 0x20) && (s8)p->unk3F == 0 && (p->unk3A & gUnknown_030060E0[1])) {
        p->unk3F = 1;
        TIME(0x08049564, 0x08049564, 0x08049567u, IW);
      }
    }

    TIME(0x08049566, 0x0804956A, 0x08046F79u);
    PlayerApplySlopeForce(p);

    speed = p->speedGroundX;
    TIME(0x0804956C, 0x08049572, speed > 0 ? 0x08049575u : 0x08049585u, IW);
    if (speed > 0) {
      speed -= 96;
      TIME(0x08049574, 0x08049578, speed < 0 ? 0x0804957Bu : 0x08049591u);
#ifndef MATCHING
      if (speed < 0) TIME(0x0804957A, 0x0804957A, 0x0804958Fu);
      if (speed < 0) TIME(0x0804958E, 0x0804958E, 0x08049591u);
#endif
      if (speed < 0) speed = 0;
      p->speedGroundX = speed;
      TIME(0x08049590, 0x08049590, 0x08049593u, IW);
    } else if (speed < 0) {
      speed += 96;
      TIME(0x08049584, 0x08049586, 0x08049589u);
      TIME(0x08049588, 0x0804958C, speed > 0 ? 0x0804958Fu : 0x08049591u);
#ifndef MATCHING
      if (speed > 0) TIME(0x0804958E, 0x0804958E, 0x08049591u);
#endif
      if (speed > 0) speed = 0;
      p->speedGroundX = speed;
      TIME(0x08049590, 0x08049590, 0x08049593u, IW);
    }
#ifndef MATCHING
    else {
      TIME(0x08049584, 0x08049586, 0x08049593u);
    }
#endif

    TIME(0x08049592, 0x08049596, 0x08047079u);
    PlayerSetSpeedFromGround(p);
    TIME(0x08049598, 0x0804959C, 0x08043D0Du);
    PlayerGroundCollisionWall(p);
    TIME(0x0804959E, 0x080495A2, 0x08043E8Du);
    PlayerClampToStageBounds(p);
    TIME(0x080495A4, 0x080495A8, 0x080470B5u);
    PlayerUpdatePosition(p);
    TIME(0x080495AA, 0x080495AE, 0x0804386Du);
    PlayerFloorCollision(p);
    TIME(0x080495B0, 0x080495B4, 0x080471A1u);
    PlayerCheckSlopeFall(p);
  }
  TIME(0x080495B6, 0x080495BA, BACK);
}

/** PlayerAmyHammerDive, 0x080495BC: Amy in the air with 0x4000000 set: B throws her forward, she slides on where she
 *  lands, slower by 24 a frame with dust behind her, and gets up once she has stopped or falls again off an edge. */
void PlayerAmyHammerDive(struct StagePlayer *p) {
  PlayerUpdateAirInput(p);
  PlayerUpdateAirTimer(p);
  PlayerClampToStageBounds(p);
  PlayerUpdatePosition(p);
  PlayerApplyGravity(p);
  PlayerUpdateAirRotation(p);

  switch ((s8)p->unk3E) {
    case 0:
      if ((p->unk3A & gUnknown_030060E0[1]) && (s8)p->unk40 != 15) {
        p->unk40 = 92;
        p->unk3E = 1;
      }
      PlayerAirCollision(p);
      break;
    case 1:
      PlayerGlideCollision(p);
      if (!(p->charState.amy.unk80 & GLIDE_IN_AIR)) {
        s32 speed = (p->moveState & 0x40) ? 0x140 : 0x200;

        if (p->moveState & 1) {
          s32 now = -p->speedAirX;
          s32 most = speed;

          if (most < now) most = now;
          p->speedAirX = -most;
        } else {
          s32 now = p->speedAirX;
          s32 most = speed;

          if (most < now) most = now;
          p->speedAirX = most;
        }
        p->speedGroundX = p->speedAirX;
        p->unk3E = 2;
        m4aSongNumStart(111);
      }
      break;
    case 2: {
      u8 rot;
      s32 dist;

      PlayerGlideCollision(p);
      if (!(p->charState.amy.unk80 & GLIDE_IN_AIR)) {
        if (p->speedAirX <= 0) {
          p->speedAirX += 24;
          if (p->speedAirX < 0) goto slide;
        } else {
          p->speedAirX -= 24;
          if (p->speedAirX > 0) goto slide;
        }

        p->speedGroundX = 0;
        p->speedAirX = 0;
        p->speedAirY = 0;
        PlayerGlideLand(p);
        p->moveState &= ~0x4000000;
        p->unk1A = 15;
        p->unk40 = 93;
        break;
      }

    slide:
      if ((gStageTime & 3) == 0) {
        s32 feet = p->unkF;

        if (UPSIDE_DOWN) feet = -feet;
        CreateBrakingDustEffect(p->x >> 8, (p->y >> 8) + feet);
      }
      PlayerGlideCollision(p);
      dist = PlayerSensorPairFeet(p, &rot, NULL);
      if (dist <= 6) {
        if (UPSIDE_DOWN) dist = -dist;
        p->y += dist << 8;
        p->unk14 = rot;
      } else if (!(p->moveState & 8)) {
        p->unk3E = 1;
        p->charState.amy.unk80 |= GLIDE_IN_AIR;
      }
      break;
    }
  }
}

/** PlayerAmyMove, 0x08049778: dispatches Amy's ground, rail-grinding, airborne, hammer-jump, and hammer-spin physics. */
void PlayerAmyMove(struct StagePlayer *p) {
  TIME(0x08049778, 0x08049784, (p->moveState & 2) ? 0x08049787u : 0x0804978Du, IW);
  switch (p->moveState & 2) {
    case 0:
      TIME(0x0804978C, 0x08049794, (p->moveState & 0x1000000) ? 0x08049797u : 0x0804979Fu);
      if (p->moveState & 0x1000000) {
        TIME(0x08049796, 0x0804979A, 0x08047285u);
        PlayerSpecialState(p);
        TIME(0x0804979C, 0x0804979C, 0x0804981Bu);
      } else {
        TIME(0x0804979E, 0x080497A2, 0x080494B5u);
        PlayerAmyGroundMove(p);
        TIME(0x080497A4, 0x080497A4, 0x0804981Bu);
      }
      break;
    case 2:
      TIME(0x08049786, 0x08049788, 0x080497A7u);
      TIME(0x080497A6, 0x080497B2, (p->moveState & 0x6000000) == 0x2000000 ? 0x080497E3u : 0x080497B5u);
#ifndef MATCHING
      if ((p->moveState & 0x6000000) == 0) {
        TIME(0x080497B4, 0x080497B6, 0x080497B9u);
        TIME(0x080497B8, 0x080497BA, 0x080497C9u);
      } else if (p->moveState & 0x4000000) {
        TIME(0x080497B4, 0x080497B6, 0x080497BFu);
        TIME(0x080497BE, 0x080497C4, (p->moveState & 0x2000000) ? 0x080497C7u : 0x08049815u);
        if (p->moveState & 0x2000000) TIME(0x080497C6, 0x080497C6, 0x0804981Bu);
      }
#endif
      switch (p->moveState & 0x6000000) {
        case 0:
          TIME(0x080497C8, 0x080497CC, 0x08047239u);
          PlayerUpdateAirInput(p);
          TIME(0x080497CE, 0x080497D2, 0x0804724Du);
          PlayerUpdateAirTimer(p);
          TIME(0x080497D4, 0x080497D8, 0x08049459u);
          PlayerAmyAirAttack(p);
          TIME(0x080497DA, 0x080497DE, 0x0804463Du);
          PlayerAirControl(p);
          TIME(0x080497E0, 0x080497E0, 0x080497EFu);
          TIME(0x080497EE, 0x080497F2, 0x0804456Du);
          PlayerAirGravity(p);
          TIME(0x080497F4, 0x080497F8, 0x08043E8Du);
          PlayerClampToStageBounds(p);
          TIME(0x080497FA, 0x080497FE, 0x080470B5u);
          PlayerUpdatePosition(p);
          TIME(0x08049800, 0x08049804, 0x08047101u);
          PlayerApplyGravity(p);
          TIME(0x08049806, 0x0804980A, 0x080471F1u);
          PlayerUpdateAirRotation(p);
          TIME(0x0804980C, 0x08049810, 0x08042E09u);
          PlayerAirCollision(p);
          TIME(0x08049812, 0x08049812, 0x0804981Bu);
          break;
        case 0x2000000:
          TIME(0x080497E2, 0x080497E6, 0x08047239u);
          PlayerUpdateAirInput(p);
          TIME(0x080497E8, 0x080497EC, 0x0804724Du);
          PlayerUpdateAirTimer(p);
          TIME(0x080497EE, 0x080497F2, 0x0804456Du);
          PlayerAirGravity(p);
          TIME(0x080497F4, 0x080497F8, 0x08043E8Du);
          PlayerClampToStageBounds(p);
          TIME(0x080497FA, 0x080497FE, 0x080470B5u);
          PlayerUpdatePosition(p);
          TIME(0x08049800, 0x08049804, 0x08047101u);
          PlayerApplyGravity(p);
          TIME(0x08049806, 0x0804980A, 0x080471F1u);
          PlayerUpdateAirRotation(p);
          TIME(0x0804980C, 0x08049810, 0x08042E09u);
          PlayerAirCollision(p);
          TIME(0x08049812, 0x08049812, 0x0804981Bu);
          break;
        case 0x4000000:
          TIME(0x08049814, 0x08049818, 0x080495BDu);
          PlayerAmyHammerDive(p);
          break;
      }
      break;
  }
  TIME(0x0804981A, 0x0804981E, BACK);
}
