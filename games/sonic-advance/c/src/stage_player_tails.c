// Tails's movement in an act: his flight and how he looks in it, his tail swipe on the ground, and the step that
// picks between them.
#include "stage_player_tails.h"
#include "time.h"

// the frames since the act started
#define gStageTime gUnknown_03005120
extern u32 gStageTime;

// the sound of his tails turning as he flies
#define SE_TAILS_FLYING 120

// his poses in the air, and the swipe
#define POSE_FLY 53
#define POSE_FLY_TURN 54
#define POSE_FLY_TIRED 55
#define POSE_SWIM 57
#define POSE_SWIM_TURN 58
#define POSE_TAIL_SWIPE 60

// the frames of flight he has, counted down every other frame
#define FLIGHT_FRAMES 240
// where the lift a press gives him ends, past which he only falls
#define LIFT_TOP 32
// he isn't lifted once he rises faster than this
#define RISE_MAX (-192)

void m4aSongNumStartOrChange(u16 song);
void m4aSongNumStop(u16 song);
void PlayerSpecialState(struct StagePlayer *p);
void PlayerGroundCollisionWall(struct StagePlayer *p);
void PlayerUpdateAirInput(struct StagePlayer *p);
void PlayerUpdateAirTimer(struct StagePlayer *p);
void PlayerAirControl(struct StagePlayer *p);
void PlayerAirGravity(struct StagePlayer *p);
void PlayerApplyGravity(struct StagePlayer *p);
void PlayerUpdateAirRotation(struct StagePlayer *p);
void PlayerAirCollision(struct StagePlayer *p);
struct Task *CreateAirBubble(s32 x, s32 y, s32 dx, s32 group);

// the game's next random number
#define RANDOM() (gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F)

/** CreateSwimmingBubbles, 0x0804C0F8: a bubble Tails lets out as he swims, on one eighth frame in four by the game's
 *  random numbers, near him and going the way he goes. Gives whether there was one. */
bool32 CreateSwimmingBubbles(struct StagePlayer *p) {
  bool32 made = FALSE;

  if ((gStageTime & 7) == 0 && (RANDOM() & 0x300) == 0) {
    s32 x = (RANDOM() & 0xF00) >> 8;
    s32 y = ((RANDOM() & 0xF00) >> 8) - 8;

#ifndef MATCHING
    // with the bugs fixed they come out up to 15 pixels from him, where the cartridge moves them by as many 256ths
    // (player.js swimBubbles)
    extern int sa_fixes_on(void);
    if (sa_fixes_on()) {
      x <<= 8;
      y = (s32)((u32)y << 8);
    }
#endif
    if (!(p->moveState & 1)) x = -x;
    CreateAirBubble(p->x - x, p->y - y, p->speedAirX, (RANDOM() & 0x100) >> 8);
    made = TRUE;
  }
  return made;
}

#ifdef MATCHING
#define TIME_TURN(at, turning, not)
#else
// the time of the four looks at whether he turns, the same instructions for swimming and for flying, from `at`
#define TIME_TURN(at, turning, not)                                                          \
  do {                                                                                       \
    int left_ = (p->unk38 & 0x20) != 0, right_ = (p->unk38 & 0x10) != 0;                     \
    int back_ = (p->moveState & 1) != 0;                                                     \
    TIME((at), (at) + 8, left_ ? (at) + 11 : (at) + 19, IW);                                 \
    if (left_) TIME((at) + 10, (at) + 16, back_ ? (at) + 19 : (turning));                    \
    if (!left_ || back_) {                                                                   \
      TIME((at) + 18, (at) + 24, right_ ? (at) + 27 : (not));                                \
      if (right_) TIME((at) + 26, (at) + 32, back_ ? (turning) : (not));                     \
    }                                                                                        \
  } while (0)
#endif

/** PlayerTailsFlightPose, 0x0804795C: how Tails looks in flight and what's heard: tired once his flight has run out,
 *  swimming under water with his bubbles, and flying, with the turn when left or right is held against the way he
 *  faces. Only flying in the air has the sound of his tails. */
void PlayerTailsFlightPose(struct StagePlayer *p) {
  TIME(0x0804795C, 0x08047966, p->charState.tails.unk84 == 0 ? 0x08047969u : 0x08047973u, IW);
  if (p->charState.tails.unk84 == 0) {
    p->unk40 = POSE_FLY_TIRED;
    TIME(0x08047968, 0x08047970, 0x080479BDu, IW);
    TIME(0x080479BC, 0x080479C0, 0x080978B1u);
    m4aSongNumStop(SE_TAILS_FLYING);
    TIME(0x080479C2, 0x080479C2, 0x08047A05u);
  } else if (p->moveState & 0x40) {
    TIME(0x08047972, 0x0804797A, 0x0804797Du, IW);
    TIME_TURN(0x0804797C, 0x0804799F, 0x080479A7);
    if (((p->unk38 & 0x20) && !(p->moveState & 1)) || ((p->unk38 & 0x10) && (p->moveState & 1))) {
      p->unk40 = POSE_SWIM_TURN;
      TIME(0x0804799E, 0x080479A4, 0x080479B5u);
      TIME(0x080479B4, 0x080479BA, 0x0804C0F9u, IW);
    } else {
      TIME(0x080479A6, 0x080479B0, (s8)p->unk40 == POSE_FLY_TURN ? 0x080479B7u : 0x080479B3u, IW);
      if ((s8)p->unk40 != POSE_FLY_TURN) {
        p->unk40 = POSE_SWIM;
        TIME(0x080479B2, 0x080479BA, 0x0804C0F9u, IW);
      }
#ifndef MATCHING
      else {
        TIME(0x080479B6, 0x080479BA, 0x0804C0F9u);
      }
#endif
    }
    CreateSwimmingBubbles(p);
    TIME(0x080479BC, 0x080479C0, 0x080978B1u);
    m4aSongNumStop(SE_TAILS_FLYING);
    TIME(0x080479C2, 0x080479C2, 0x08047A05u);
  } else {
    TIME(0x08047972, 0x0804797A, 0x080479C5u, IW);
    TIME_TURN(0x080479C4, 0x080479E7, 0x080479EF);
    if (((p->unk38 & 0x20) && !(p->moveState & 1)) || ((p->unk38 & 0x10) && (p->moveState & 1))) {
      p->unk40 = POSE_FLY_TURN;
      TIME(0x080479E6, 0x080479EC, 0x080479FDu);
      TIME(0x080479FC, 0x08047A02, 0x08097811u, IW);
    } else {
      TIME(0x080479EE, 0x080479F8, (s8)p->unk40 == POSE_FLY_TURN ? 0x080479FFu : 0x080479FBu, IW);
      if ((s8)p->unk40 != POSE_FLY_TURN) {
        p->unk40 = POSE_FLY;
        TIME(0x080479FA, 0x08047A02, 0x08097811u, IW);
      }
#ifndef MATCHING
      else {
        TIME(0x080479FE, 0x08047A02, 0x08097811u);
      }
#endif
    }
    m4aSongNumStartOrChange(SE_TAILS_FLYING);
  }
  TIME(0x08047A04, 0x08047A06, BACK);
}

/** PlayerTailsFly, 0x08047A08: a frame of flight: the time left counted down every other frame, the lift a press of
 *  jump starts, 32 frames at most, and otherwise the slow fall, twice as quick for one the state's bit 16 marks. The
 *  camera's top stops him. */
void PlayerTailsFly(struct StagePlayer *p) {
#ifndef MATCHING
  TIME(0x08047A08, 0x08047A16, (gStageTime & 1) ? 0x08047A19u : 0x08047A27u, IW);
  if (gStageTime & 1) {
    TIME(0x08047A18, 0x08047A20, p->charState.tails.unk84 != 0 ? 0x08047A23u : 0x08047A27u, IW);
    if (p->charState.tails.unk84 != 0) TIME(0x08047A22, 0x08047A24, 0x08047A27u, IW);
  }
#endif
  if ((gStageTime & 1) && p->charState.tails.unk84 != 0) {
    p->charState.tails.unk84--;
  }

  TIME(0x08047A26, 0x08047A30, (s8)p->unk3D == 1 ? 0x08047A61u : 0x08047A33u, IW);
  if ((s8)p->unk3D != 1) {
    TIME(0x08047A32, 0x08047A3E, p->speedAirY < RISE_MAX ? 0x08047A55u : 0x08047A41u, IW, IW);
    if (p->speedAirY >= RISE_MAX) {
      p->speedAirY -= 24;
      TIME(0x08047A40, 0x08047A52, (s8)(p->unk3D + 1) != LIFT_TOP ? 0x08047AA3u : 0x08047A55u, IW, IW, IW);
      if ((s8)++p->unk3D == LIFT_TOP) {
        p->unk3D = 1;
        TIME(0x08047A54, 0x08047A58, 0x08047AA3u, IW);
      }
    } else {
      p->unk3D = 1;
      TIME(0x08047A54, 0x08047A58, 0x08047AA3u, IW);
    }
  } else {
#ifndef MATCHING
    TIME(0x08047A60, 0x08047A6A, (p->unk3A & gUnknown_030060E0[0]) ? 0x08047A6Du : 0x08047A87u, IW, IW);
    if (p->unk3A & gUnknown_030060E0[0]) {
      TIME(0x08047A6C, 0x08047A76, p->speedAirY < RISE_MAX ? 0x08047A87u : 0x08047A79u, IW);
      if (p->speedAirY >= RISE_MAX) {
        TIME(0x08047A78, 0x08047A80, p->charState.tails.unk84 == 0 ? 0x08047A87u : 0x08047A83u, IW);
        if (p->charState.tails.unk84 != 0) TIME(0x08047A82, 0x08047A84, 0x08047A87u, IW);
      }
    }
#endif
    if ((p->unk3A & gUnknown_030060E0[0]) && p->speedAirY >= RISE_MAX && p->charState.tails.unk84 != 0) {
      p->unk3D = 2;
    }
    TIME(0x08047A86, 0x08047A90, (p->moveState & 0x10000) ? 0x08047A93u : 0x08047A9Du, IW);
    if (p->moveState & 0x10000) {
      p->speedAirY += 16;
      TIME(0x08047A92, 0x08047A96, 0x08047AA1u, IW);
      TIME(0x08047AA0, 0x08047AA0, 0x08047AA3u, IW);
    } else {
      p->speedAirY += 8;
      TIME(0x08047A9C, 0x08047AA0, 0x08047AA3u, IW, IW);
    }
  }

  TIME(0x08047AA2, 0x08047AAE, p->y >= gStageCamera.minY << 8 ? 0x08047ABFu : 0x08047AB1u, IW, IW);
  if (p->y < gStageCamera.minY << 8) {
    p->y = gStageCamera.minY << 8;
    TIME(0x08047AB0, 0x08047AB8, p->speedAirY >= 0 ? 0x08047ABFu : 0x08047ABBu, IW, IW);
    if (p->speedAirY < 0) {
      p->speedAirY = 0;
      TIME(0x08047ABA, 0x08047ABC, 0x08047ABFu, IW);
    }
  }

  TIME(0x08047ABE, 0x08047AC2, 0x0804795Du);
  PlayerTailsFlightPose(p);
  TIME(0x08047AC4, 0x08047AC8, BACK);
}

/** PlayerTailsSwipe, 0x08047AD0: the tail swipe: the attack button starts it, unless he revs a spin dash, pushes or
 *  stands on a wall or a ceiling, and in it his run eases off by half his braking and the walls stop him. Gives how
 *  far into it he is, 0 when he isn't. */
s32 PlayerTailsSwipe(struct StagePlayer *p) {
#ifndef MATCHING
  TIME(0x08047AD0, 0x08047ADE, (s8)p->unk3E == 0 ? 0x08047AE9u : 0x08047AE1u, IW);
  if ((s8)p->unk3E == 0) {
    TIME(0x08047AE8, 0x08047AF2, (p->moveState & 0x400) ? 0x08047B5Bu : 0x08047AF5u, IW);
    if (!(p->moveState & 0x400)) {
      TIME(0x08047AF4, 0x08047AFC, (s8)(p->unk14 + 64) <= 0 ? 0x08047B5Bu : 0x08047AFFu, IW);
      if ((s8)(p->unk14 + 64) > 0) {
        TIME(0x08047AFE, 0x08047B04, (p->moveState & 0x20) ? 0x08047B5Bu : 0x08047B07u);
        if (!(p->moveState & 0x20))
          TIME(0x08047B06, 0x08047B10, (p->unk3A & gUnknown_030060E0[1]) ? 0x08047B13u : 0x08047B5Bu, IW, IW);
      }
    }
  } else {
    TIME(0x08047AE0, 0x08047AE2, (s8)p->unk3E == 1 ? 0x08047B2Du : 0x08047AE5u);
  }
#endif
  switch ((s8)p->unk3E) {
    case 0:
      if (!(p->moveState & 0x400) && (s8)(p->unk14 + 64) > 0 && !(p->moveState & 0x20)
          && (p->unk3A & gUnknown_030060E0[1])) {
        p->unk3E++;
        p->unk40 = POSE_TAIL_SWIPE;
        TIME(0x08047B12, 0x08047B24, 0x0804802Du, IW, IW, IW);
        CreateTailSwipeEffect(p);
        TIME(0x08047B26, 0x08047B26, 0x08047B5Bu);
      }
      break;
    case 1: {
      s32 speed = p->speedGroundX;

      TIME(0x08047B2C, 0x08047B32, speed <= 0 ? 0x08047B41u : 0x08047B35u, IW);
      if (speed > 0) {
        speed -= p->unk34 >> 1;
        TIME(0x08047B34, 0x08047B3C, speed >= 0 ? 0x08047B4Du : 0x08047B3Fu, IW);
        if (speed < 0) {
          speed = 0;
          TIME(0x08047B3E, 0x08047B3E, 0x08047B4Bu);
          TIME(0x08047B4A, 0x08047B4A, 0x08047B4Du);
        }
      } else {
        speed += p->unk34 >> 1;
        TIME(0x08047B40, 0x08047B48, speed <= 0 ? 0x08047B4Du : 0x08047B4Bu, IW);
        if (speed > 0) {
          speed = 0;
          TIME(0x08047B4A, 0x08047B4A, 0x08047B4Du);
        }
      }
      p->speedGroundX = speed;
      TIME(0x08047B4C, 0x08047B52, 0x08047079u, IW);
      PlayerSetSpeedFromGround(p);
      TIME(0x08047B54, 0x08047B58, 0x08043D0Du);
      PlayerGroundCollisionWall(p);
      break;
    }
    default:
      TIME(0x08047AE4, 0x08047AE6, 0x08047B65u);
      TIME(0x08047B64, 0x08047B68, BACK);
      return 0;
  }
  TIME(0x08047B5A, 0x08047B68, BACK, IW);
  return (s8)p->unk3E;
}

/** PlayerTailsMove, 0x08047B6C: a frame of Tails's movement by whether he's in the air and whether he's curled up:
 *  running or swiping, falling or flying, rolling, and jumping. In a game of mode 6 he has no swipe. */
void PlayerTailsMove(struct StagePlayer *p) {
#ifndef MATCHING
  TIME(0x08047B6C, 0x08047B78, (p->moveState & 6) == 2 ? 0x08047BF9u : 0x08047B7Bu, IW);
  if ((p->moveState & 6) == 0) {
    TIME(0x08047B7A, 0x08047B7C, 0x08047B7Fu);
    TIME(0x08047B7E, 0x08047B80, 0x08047B91u);
  } else if ((p->moveState & 6) != 2) {
    TIME(0x08047B7A, 0x08047B7C, 0x08047B85u);
    TIME(0x08047B84, 0x08047B86, (p->moveState & 6) == 4 ? 0x08047C59u : 0x08047B89u);
    if ((p->moveState & 6) == 6) {
      TIME(0x08047B88, 0x08047B8A, 0x08047B8Du);
      TIME(0x08047B8C, 0x08047B8C, 0x08047C95u);
    }
  }
#endif
  switch (p->moveState & 6) {
    case 0:
      TIME(0x08047B90, 0x08047B9C, (s8)p->unk3E != 0 ? 0x08047BDDu : 0x08047B9Fu, IW);
      if ((s8)p->unk3E == 0) {
        TIME(0x08047B9E, 0x08047BA4, gGameMode == 6 ? 0x08047BB3u : 0x08047BA7u, IW);
        if (gGameMode != 6) {
          TIME(0x08047BA6, 0x08047BAA, 0x08047AD1u);
          if (PlayerTailsSwipe(p)) {
            TIME(0x08047BAC, 0x08047BAE, 0x08047BB1u);
            TIME(0x08047BB0, 0x08047BB0, 0x08047CCBu);
            break;
          }
          TIME(0x08047BAC, 0x08047BAE, 0x08047BB3u);
        }
        TIME(0x08047BB2, 0x08047BB6, 0x08044071u);
        if (PlayerCheckJump(p)) {
          TIME(0x08047BB8, 0x08047BBA, 0x08047BBDu);
          TIME(0x08047BBC, 0x08047BBC, 0x08047CCBu);
          break;
        }
        TIME(0x08047BB8, 0x08047BBA, 0x08047BBFu);
        TIME(0x08047BBE, 0x08047BC2, 0x0804421Du);
        if (PlayerCheckCrouchOrRoll(p)) {
          TIME(0x08047BC4, 0x08047BC6, 0x08047BC9u);
          TIME(0x08047BC8, 0x08047BC8, 0x08047CCBu);
          break;
        }
        TIME(0x08047BC4, 0x08047BC6, 0x08047BCBu);
        TIME(0x08047BCA, 0x08047BCE, 0x08046F79u);
        PlayerApplySlopeForce(p);
        TIME(0x08047BD0, 0x08047BD4, 0x08044F49u);
        PlayerGroundAccel(p);
        TIME(0x08047BD6, 0x08047BD6, 0x08047C7Bu);
      } else {
        TIME(0x08047BDC, 0x08047BE0, 0x08046F79u);
        PlayerApplySlopeForce(p);
        TIME(0x08047BE2, 0x08047BE8, gGameMode == 6 ? 0x08047C7Bu : 0x08047BEBu, IW);
        if (gGameMode != 6) {
          TIME(0x08047BEA, 0x08047BEE, 0x08047AD1u);
          PlayerTailsSwipe(p);
          TIME(0x08047BF0, 0x08047BF0, 0x08047C7Bu);
        }
      }
      TIME(0x08047C7A, 0x08047C7E, 0x08043E8Du);
      PlayerClampToStageBounds(p);
      TIME(0x08047C80, 0x08047C84, 0x080470B5u);
      PlayerUpdatePosition(p);
      TIME(0x08047C86, 0x08047C8A, 0x0804386Du);
      PlayerFloorCollision(p);
      TIME(0x08047C8C, 0x08047C90, 0x080471A1u);
      PlayerCheckSlopeFall(p);
      TIME(0x08047C92, 0x08047C92, 0x08047CCBu);
      break;
    case 2:
      TIME(0x08047BF8, 0x08047BFC, 0x08047239u);
      PlayerUpdateAirInput(p);
      TIME(0x08047BFE, 0x08047C02, 0x0804724Du);
      PlayerUpdateAirTimer(p);
      TIME(0x08047C04, 0x08047C10, (s8)p->unk3D != 0 ? 0x08047C33u : 0x08047C13u, IW);
      if ((s8)p->unk3D == 0) {
        TIME(0x08047C12, 0x08047C16, 0x0804463Du);
        PlayerAirControl(p);
        TIME(0x08047C18, 0x08047C1C, 0x0804456Du);
        PlayerAirGravity(p);
        TIME(0x08047C1E, 0x08047C22, 0x08043E8Du);
        PlayerClampToStageBounds(p);
        TIME(0x08047C24, 0x08047C28, 0x080470B5u);
        PlayerUpdatePosition(p);
        TIME(0x08047C2A, 0x08047C2E, 0x08047101u);
        PlayerApplyGravity(p);
        TIME(0x08047C30, 0x08047C30, 0x08047C4Bu);
      } else {
        TIME(0x08047C32, 0x08047C36, 0x08047A09u);
        PlayerTailsFly(p);
        TIME(0x08047C38, 0x08047C3C, 0x0804456Du);
        PlayerAirGravity(p);
        TIME(0x08047C3E, 0x08047C42, 0x08043E8Du);
        PlayerClampToStageBounds(p);
        TIME(0x08047C44, 0x08047C48, 0x080470B5u);
        PlayerUpdatePosition(p);
      }
      TIME(0x08047C4A, 0x08047C4E, 0x080471F1u);
      PlayerUpdateAirRotation(p);
      TIME(0x08047C50, 0x08047C54, 0x08042E09u);
      PlayerAirCollision(p);
      TIME(0x08047C56, 0x08047C56, 0x08047CCBu);
      break;
    case 4:
      TIME(0x08047C58, 0x08047C5C, 0x08047239u);
      PlayerUpdateAirInput(p);
      TIME(0x08047C5E, 0x08047C62, 0x0804724Du);
      PlayerUpdateAirTimer(p);
      TIME(0x08047C64, 0x08047C68, 0x0804421Du);
      if (PlayerCheckCrouchOrRoll(p)) {
        TIME(0x08047C6A, 0x08047C6C, 0x08047CCBu);
        break;
      }
      TIME(0x08047C6A, 0x08047C6C, 0x08047C6Fu);
      TIME(0x08047C6E, 0x08047C72, 0x08046FE5u);
      PlayerRollSlopeForce(p);
      TIME(0x08047C74, 0x08047C78, 0x08043DA9u);
      PlayerRollDecel(p);
      TIME(0x08047C7A, 0x08047C7E, 0x08043E8Du);
      PlayerClampToStageBounds(p);
      TIME(0x08047C80, 0x08047C84, 0x080470B5u);
      PlayerUpdatePosition(p);
      TIME(0x08047C86, 0x08047C8A, 0x0804386Du);
      PlayerFloorCollision(p);
      TIME(0x08047C8C, 0x08047C90, 0x080471A1u);
      PlayerCheckSlopeFall(p);
      TIME(0x08047C92, 0x08047C92, 0x08047CCBu);
      break;
    case 6:
      TIME(0x08047C94, 0x08047C98, 0x08047239u);
      PlayerUpdateAirInput(p);
      TIME(0x08047C9A, 0x08047C9E, 0x0804724Du);
      PlayerUpdateAirTimer(p);
      TIME(0x08047CA0, 0x08047CA4, 0x0804463Du);
      PlayerAirControl(p);
      TIME(0x08047CA6, 0x08047CAA, 0x0804456Du);
      PlayerAirGravity(p);
      TIME(0x08047CAC, 0x08047CB0, 0x08043E8Du);
      PlayerClampToStageBounds(p);
      TIME(0x08047CB2, 0x08047CB6, 0x080470B5u);
      PlayerUpdatePosition(p);
      TIME(0x08047CB8, 0x08047CBC, 0x08047101u);
      PlayerApplyGravity(p);
      TIME(0x08047CBE, 0x08047CC2, 0x080471F1u);
      PlayerUpdateAirRotation(p);
      TIME(0x08047CC4, 0x08047CC8, 0x08042E09u);
      PlayerAirCollision(p);
      break;
  }
  TIME(0x08047CCA, 0x08047CCE, BACK);
}

/** PlayerTailsAirAction, 0x08047FF0: Tails takes off as jump is pressed again in the air: uncurled, with his full
 *  time of flight. */
void PlayerTailsAirAction(struct StagePlayer *p) {
  TIME(0x08047FF0, 0x08047FFC, (p->moveState & 4) ? 0x08047FFFu : 0x08048017u, IW);
  if (p->moveState & 4) {
    p->moveState &= ~4;
    TIME(0x08047FFE, 0x0804800C, 0x08045139u, IW);
    STAND_UP(p);
    TIME(0x0804800E, 0x08048014, 0x08048017u, IW, IW);
  }
  p->charState.tails.unk84 = FLIGHT_FRAMES;
  TIME(0x08048016, 0x08048022, 0x0804795Du, IW);
  PlayerTailsFlightPose(p);
  TIME(0x08048024, 0x08048028, BACK);
}
