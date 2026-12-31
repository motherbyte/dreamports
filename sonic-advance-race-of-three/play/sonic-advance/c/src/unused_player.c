// The players' functions that nothing in the game calls: the compiler kept a copy of each small function that it had
// written into the ones around it, and a few were left from the making of the game. They run only if something is
// changed to call them, so none keeps the console's time.
#include "stage_init.h"
#include "stage_player_tails.h"
#include "stage_player_amy.h"
#include "stage_player_knuckles.h"

extern const s16 gSineTable[];

void PlayerGroundCollisionWall(struct StagePlayer *p);
void PlayerUpdateAirInput(struct StagePlayer *p);
void PlayerUpdateAirTimer(struct StagePlayer *p);
void PlayerAirControl(struct StagePlayer *p);
void PlayerAirGravity(struct StagePlayer *p);
void PlayerApplyGravity(struct StagePlayer *p);
void PlayerUpdateAirRotation(struct StagePlayer *p);
void PlayerAirCollision(struct StagePlayer *p);
void PlayerAirSpecialAction(struct StagePlayer *p);
s32 PlayerSensorPairUpTurned(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairDownTurned(struct StagePlayer *p, u8 *rot, s32 *out);
void InitScatteringRings(s32 x, s32 y, u32 numRings);
void m4aSongNumStop(u16 song);

#define JUMP_BUTTON gUnknown_030060E0[0]
#define ATTACK_BUTTON gUnknown_030060E0[1]
#define UPSIDE_DOWN (gStageFlags & 0x80)
#define COLLECT_RINGS 6  // the game of one cartridge, where the characters have no moves of their own

/** What ends every frame on the ground: kept inside the act, moved, stood on the floor, and dropped if too steep. */
#define GROUND_STEP(p)          \
  {                             \
    PlayerClampToStageBounds(p); \
    PlayerUpdatePosition(p);    \
    PlayerFloorCollision(p);    \
    PlayerCheckSlopeFall(p);    \
  }

/** What ends every frame in the air: slowed by it, kept inside the act, moved, pulled down, turned and stopped. */
#define AIR_STEP(p)             \
  {                             \
    PlayerAirGravity(p);        \
    PlayerClampToStageBounds(p); \
    PlayerUpdatePosition(p);    \
    PlayerApplyGravity(p);      \
    PlayerUpdateAirRotation(p); \
    PlayerAirCollision(p);      \
  }

/** PlayerDebugFly, 0x080451E8: left from the making of the game: with the state's highest bit set, the player flies
 *  the way the pad points, faster while it's held, and B throws a ring. */
void PlayerDebugFly(struct StagePlayer *p) {
  if (p->moveState & 0x80000000) {
    s32 speed = p->speedGroundX;

    if (gInput & 0xF0) {
      speed += 32;
      speed = speed >= 0 ? (speed > 0x1000 ? 0x1000 : speed) : 0;
    } else {
      speed = 0;
    }
    p->speedGroundX = speed;

    switch (gInput & 0x30) {
      case 0x20:
        p->speedAirX = -speed;
        break;
      case 0x10:
        p->speedAirX = speed;
        break;
      default:
        p->speedAirX = 0;
    }

    switch (gInput & 0xC0) {
      case 0x40:
        p->speedAirY = -speed;
        break;
      case 0x80:
        p->speedAirY = speed;
        break;
      default:
        p->speedAirY = 0;
    }

    p->x += p->speedAirX;
    if ((gStageFlags ^ gUnknown_0300502C) & 0x80) p->speedAirY = -p->speedAirY;
    p->y = UPSIDE_DOWN ? p->y - p->speedAirY : p->y + p->speedAirY;
    PlayerClampToStageBounds(p);

    if (gPressedKeys & 2) InitScatteringRings(p->x >> 8, p->y >> 8, 1);
  }
}

/** PlayerSensorPairHead, 0x08046E4C: how far the ceiling is from the player's head, whichever way up the stage is. */
s32 PlayerSensorPairHead(struct StagePlayer *p, u8 *rot, s32 *out) {
  s32 result;

  if (UPSIDE_DOWN) {
    result = PlayerSensorPairDownTurned(p, rot, out);
  } else {
    result = PlayerSensorPairUpTurned(p, rot, out);
  }
  return result;
}

/** PlayerApplySlopeForceStrong, 0x08046FB4: PlayerApplySlopeForce with five parts of the slope's push for its three,
 *  and also for a player who stands still. */
void PlayerApplySlopeForceStrong(struct StagePlayer *p) {
  if (((p->unk14 + 96) & 0xFF) < 192) {
    s8 force = ((gSineTable[p->unk14 * 4] >> 6) * 5) >> 5;
    p->speedGroundX += force;
  }
}

/** PlayerSlowToLeft, 0x08047030: a player going right slows down, and turns to the left once stopped. */
void PlayerSlowToLeft(struct StagePlayer *p) {
  s32 speed = p->speedGroundX;

  if (speed <= 0) {
    p->moveState |= 1;
  } else if (speed - 24 < 0) {
    speed = 96;
    p->speedGroundX = -speed;
  } else {
    p->speedGroundX = speed - 24;
  }
}

/** PlayerSlowToRight, 0x08047054: a player going left slows down, and turns to the right once stopped. */
void PlayerSlowToRight(struct StagePlayer *p) {
  s32 speed = p->speedGroundX;

  if (speed >= 0) {
    p->moveState &= ~1;
  } else if (speed + 24 > 0) {
    speed = 96;
    p->speedGroundX = speed;
  } else {
    p->speedGroundX = speed + 24;
  }
}

/** PlayerBelowStage, 0x0804711C: whether the player has fallen out of the act, past the edge the camera stops at. */
bool32 PlayerBelowStage(struct StagePlayer *p) {
  struct StageCamera *cam = &gStageCamera;
  s32 y = p->y;

  if (!(p->moveState & 0x80000000)) {
    if (!UPSIDE_DOWN) {
      if (y >= (cam->maxY << 8) - 1) return TRUE;
    } else {
      if (y <= (cam->minY << 8)) return TRUE;
    }
  }
  return FALSE;
}

/** PlayerBelowScreen, 0x0804715C: whether the player has fallen 80 pixels past the edge of the screen. */
bool32 PlayerBelowScreen(struct StagePlayer *p) {
  struct StageCamera *cam = &gStageCamera;
  s32 y = p->y;

  if (!(p->moveState & 0x80000000)) {
    if (!UPSIDE_DOWN) {
      if (y >= (cam->y << 8) + ((160 + 80) << 8) - 1) return TRUE;
    } else {
      if (y <= ((cam->y - 80) << 8)) return TRUE;
    }
  }
  return FALSE;
}

/** PlayerFullBreath, 0x080472F4: the player's breath full again, 30 seconds of it, and the drowning song stopped. */
void PlayerFullBreath(struct StagePlayer *p) {
  p->unk5B = 60;
  p->unk5A = 30;
  if (p->playerId == 0) m4aSongNumStop(27);
}

/** PlayerSonicGround, 0x08047740: Sonic's frame on the ground, as PlayerSonicMove has it written into it. */
void PlayerSonicGround(struct StagePlayer *p) {
  if ((s8)p->unk3E == 0) {
    if (gGameMode == COLLECT_RINGS || PlayerSpecialMoveDispatch(p) == 0) {
      if (!PlayerCheckJump(p) && !PlayerCheckCrouchOrRoll(p)) {
        PlayerApplySlopeForce(p);
        PlayerGroundAccel(p);
        GROUND_STEP(p);
      }
    }
  } else {
    PlayerApplySlopeForce(p);
    if (gGameMode != COLLECT_RINGS) PlayerSpecialMoveDispatch(p);
    GROUND_STEP(p);
  }
}

/** PlayerSonicFall, 0x080477D8: Sonic's frame in the air without having jumped. */
void PlayerSonicFall(struct StagePlayer *p) {
  PlayerUpdateAirInput(p);
  PlayerUpdateAirTimer(p);
  PlayerAirControl(p);
  AIR_STEP(p);
}

/** PlayerSonicRoll, 0x08047818: Sonic's frame curled up on the ground. */
void PlayerSonicRoll(struct StagePlayer *p) {
  PlayerUpdateAirInput(p);
  PlayerUpdateAirTimer(p);
  if (!PlayerCheckCrouchOrRoll(p)) {
    PlayerRollSlopeForce(p);
    PlayerRollDecel(p);
    GROUND_STEP(p);
  }
}

/** PlayerSonicJump, 0x0804785C: Sonic's frame in a jump, where he can dash. */
void PlayerSonicJump(struct StagePlayer *p) {
  PlayerUpdateAirInput(p);
  PlayerUpdateAirTimer(p);
  if (gGameMode != COLLECT_RINGS) PlayerAirSpecialAction(p);
  PlayerAirControl(p);
  AIR_STEP(p);
}

/** PlayerSonicNothing, 0x08047958: nothing at all. */
void PlayerSonicNothing(void) {}

/** PlayerTailsGround, 0x08047E60: Tails's frame on the ground, as PlayerTailsMove has it written into it. */
void PlayerTailsGround(struct StagePlayer *p) {
  if ((s8)p->unk3E == 0) {
    if (gGameMode == COLLECT_RINGS || PlayerTailsSwipe(p) == 0) {
      if (!PlayerCheckJump(p) && !PlayerCheckCrouchOrRoll(p)) {
        PlayerApplySlopeForce(p);
        PlayerGroundAccel(p);
        GROUND_STEP(p);
      }
    }
  } else {
    PlayerApplySlopeForce(p);
    if (gGameMode != COLLECT_RINGS) PlayerTailsSwipe(p);
    GROUND_STEP(p);
  }
}

/** PlayerTailsFall, 0x08047EF8: Tails's frame in the air without having jumped: falling, or flying. */
void PlayerTailsFall(struct StagePlayer *p) {
  PlayerUpdateAirInput(p);
  PlayerUpdateAirTimer(p);
  if ((s8)p->unk3D == 0) {
    PlayerAirControl(p);
    PlayerAirGravity(p);
    PlayerClampToStageBounds(p);
    PlayerUpdatePosition(p);
    PlayerApplyGravity(p);
    PlayerUpdateAirRotation(p);
    PlayerAirCollision(p);
  } else {
    PlayerTailsFly(p);
    PlayerAirGravity(p);
    PlayerClampToStageBounds(p);
    PlayerUpdatePosition(p);
    PlayerUpdateAirRotation(p);
    PlayerAirCollision(p);
  }
}

/** PlayerTailsRoll, 0x08047F6C: Tails's frame curled up on the ground. */
void PlayerTailsRoll(struct StagePlayer *p) {
  PlayerUpdateAirInput(p);
  PlayerUpdateAirTimer(p);
  if (!PlayerCheckCrouchOrRoll(p)) {
    PlayerRollSlopeForce(p);
    PlayerRollDecel(p);
    GROUND_STEP(p);
  }
}

/** PlayerTailsJump, 0x08047FB0: Tails's frame in a jump. */
void PlayerTailsJump(struct StagePlayer *p) {
  PlayerUpdateAirInput(p);
  PlayerUpdateAirTimer(p);
  PlayerAirControl(p);
  AIR_STEP(p);
}

/** PlayerTailsSwipeStart, 0x08048090: Tails's swipe begun by the attack button, not while he spins up, on too steep a
 *  slope or pushing. */
void PlayerTailsSwipeStart(struct StagePlayer *p) {
  if (!(p->moveState & 0x400) && (s8)(p->unk14 + 64) > 0 && !(p->moveState & 0x20) && (p->unk3A & ATTACK_BUTTON)) {
    p->unk3E++;
    p->unk40 = 60;
    CreateTailSwipeEffect(p);
  }
}

/** PlayerTailsSwipeSlow, 0x080480DC: Tails slowing down while he swipes, by half of what he slows by on his feet. */
void PlayerTailsSwipeSlow(struct StagePlayer *p) {
  s32 speed = p->speedGroundX;

  if (speed > 0) {
    speed -= p->unk34 >> 1;
    if (speed < 0) speed = 0;
  } else {
    speed += p->unk34 >> 1;
    if (speed > 0) speed = 0;
  }
  p->speedGroundX = speed;

  PlayerSetSpeedFromGround(p);
  PlayerGroundCollisionWall(p);
}

/** PlayerKnucklesRoll, 0x08049190: Knuckles's frame curled up on the ground. */
void PlayerKnucklesRoll(struct StagePlayer *p) {
  PlayerUpdateAirInput(p);
  PlayerUpdateAirTimer(p);
  if (!PlayerCheckCrouchOrRoll(p)) {
    PlayerRollSlopeForce(p);
    PlayerRollDecel(p);
    GROUND_STEP(p);
  }
}

/** PlayerKnucklesJump, 0x080491D4: Knuckles's frame in a jump, which becomes his float if he falls in the water. */
void PlayerKnucklesJump(struct StagePlayer *p) {
  PlayerUpdateAirInput(p);
  PlayerUpdateAirTimer(p);
  PlayerAirControl(p);
  if (p->moveState & 0x1000) {
    if ((p->moveState & 0x40) && p->speedAirY >= 0) {
      p->unk3D = 9;
      p->moveState &= ~0x14;
      p->unk40 = 82;
      CreateFloatSplash(p);
    }
  }
  AIR_STEP(p);
}

/** PlayerKnucklesSlideStart, 0x08049314: Knuckles set sliding on the ground out of his glide, in a box as wide as it
 *  and as high as he stands. */
void PlayerKnucklesSlideStart(struct StagePlayer *p) {
  p->unk3D = 2;
  p->unk40 = 63;
  p->unkE = 6;
  p->unkF = 14;
#ifdef MATCHING
  {
    // a 2 of its own, as the console's compiler wrote it, where this one would keep the one stored above
    u8 *met = &p->charState.knuckles.unk80;
    u32 before = *met;
    u32 inAir;
    asm("mov %0, #2" : "=r"(inAir));
    *met = inAir | before;
  }
#else
  p->charState.knuckles.unk80 |= 2;
#endif
}

/** PlayerKnucklesNothing, 0x08049338: nothing at all. */
void PlayerKnucklesNothing(void) {}

/** PlayerAmyJump, 0x08049820: Amy's frame in a jump, where she can swing her hammer. */
void PlayerAmyJump(struct StagePlayer *p) {
  PlayerUpdateAirInput(p);
  PlayerUpdateAirTimer(p);
  PlayerAmyAirAttack(p);
  PlayerAirControl(p);
  AIR_STEP(p);
}

/** SuperSonicJump, 0x0804A244: Super Sonic off the ground when the jump button is pressed, and whether he jumped. */
bool32 SuperSonicJump(struct StagePlayer *p) {
  bool32 jumped;

  if (p->unk3A & JUMP_BUTTON) {
    p->moveState |= 2;
    p->moveState |= 0x100;
    p->speedAirY -= 0x440;
    m4aSongNumStart(116);
    jumped = TRUE;
  } else {
    jumped = FALSE;
  }
  return jumped;
}

/** SuperSonicAirControl, 0x0804A284: left and right push Super Sonic that way in the air, up to two pixels a frame. */
void SuperSonicAirControl(struct StagePlayer *p) {
  switch (p->unk38 & 0x30) {
    case 0x20:
      p->speedAirX -= 72;
      if (p->speedAirX < -0x200) p->speedAirX = -0x200;
      break;
    case 0x10:
      p->speedAirX += 72;
      if (p->speedAirX > 0x200) p->speedAirX = 0x200;
      break;
  }
}

/** SuperSonicCutJump, 0x0804A2EC: a jump whose button is let go rises at most a pixel and a half a frame. */
void SuperSonicCutJump(struct StagePlayer *p) {
  if (!(p->unk38 & JUMP_BUTTON) && (p->moveState & 0x100)) {
    p->speedAirY = p->speedAirY < -0x180 ? -0x180 : p->speedAirY;
  }
}

/** SuperSonicSetAirSpeed, 0x0804A320: Super Sonic's speed along the ground made his speed across. */
void SuperSonicSetAirSpeed(struct StagePlayer *p) { p->speedAirX = p->speedGroundX; }

/** SuperSonicLevelOut, 0x0804A328: Super Sonic's turn brought back to level, two steps of 256 at a time. */
void SuperSonicLevelOut(struct StagePlayer *p) {
  s32 rot = (s8)p->unk14;

  if (rot < 0) {
    rot += 2;
    if (rot > 0) rot = 0;
  } else if (rot > 0) {
    rot -= 2;
    if (rot < 0) rot = 0;
  }
  p->unk14 = rot;
}

/** SuperSonicClampX, 0x0804A348: Super Sonic kept in the first 480 pixels, and stopped at either end. */
void SuperSonicClampX(struct StagePlayer *p) {
  s32 x = p->x;
  s32 was = x;
  s32 kept;

  if (p->x >= 0) {
    kept = p->x;
    if (kept > 480 << 8) kept = 480 << 8;
  } else {
    kept = 0;
  }
  x = kept;

  if (x != was) {
    if (!(p->moveState & 2)) p->speedGroundX = 0;
    p->speedAirX = 0;
  }
  p->x = x;
}

/** SuperSonicGravity, 0x0804A384: Super Sonic pulled down by an eighth of a pixel a frame. */
void SuperSonicGravity(struct StagePlayer *p) { p->speedAirY += 32; }
