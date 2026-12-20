// Amy's movement in an act: her ground hammer attack and hammer jump, ground movement, and movement dispatch.
#include "stage_player_amy.h"

extern const s16 gSineTable[];

void CreateAmyAttackHeartEffect(void);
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
void sub_80495BC(struct StagePlayer *p);

/** PlayerAmyCheckAttack, 0x0804933C: B pressed on the ground as Amy swings her hammer, or with Down held launches her
 *  hammer jump if there is ceiling room. */
s32 PlayerAmyCheckAttack(struct StagePlayer *p) {
  u8 rot;

  if (!(p->unk3A & gUnknown_030060E0[1])) return 0;
  if (p->moveState & 0x8000) return 0;

  rot = p->unk14;
  if (!(p->unk38 & 0x80)) {
    if ((s8)(rot + 64) <= 0) return 0;
    if (p->moveState & 0x20) return 0;

    p->unk3E = 1;
    p->unk40 = 87;
    CreateAmyAttackHeartEffect();
    return 1;
  } else {
    s32 jumpForce;

    if (gStageFlags & 0x80) {
      rot += 64;
      rot = -rot;
      rot -= 64;
    }

    if (PlayerCastCeilingSensor((u8)(rot + 128), p) <= 3) return 0;

    p->unk40 = 86;
    jumpForce = (p->moveState & 0x40) ? 0x360 : 0x600;
    rot = p->unk14 - 64;
    p->speedAirX += ((gSineTable[rot * 4 + 256] >> 6) * jumpForce) >> 8;
    p->speedAirY += ((gSineTable[rot * 4] >> 6) * jumpForce) >> 8;

    p->moveState |= 2;
    p->moveState &= ~0x1000020;
    p->moveState |= 0x100;
    p->moveState &= ~0x800;

    m4aSongNumStart(116);
    p->moveState &= ~0x4000000;
    p->moveState |= 0x2000000;
    return 1;
  }
}

/** PlayerAmyAirAttack, 0x08049458: B pressed in the air as Amy starts her midair hammer swing or hammer swirl. */
void PlayerAmyAirAttack(struct StagePlayer *p) {
  if ((s8)p->unk3E != 0) return;
  if (!(p->unk3A & gUnknown_030060E0[1])) return;
  if ((s8)p->unk40 == 15) return;

  p->unk3E = 1;
  if (p->unk38 & 0x80) {
    m4aSongNumStart(131);
    p->unk40 = 90;
    p->speedAirX = 0;
  } else {
    m4aSongNumStart(130);
    p->unk40 = 89;
  }
  CreateAmyAttackHeartEffect();
}

/** PlayerAmyGroundMove, 0x080494B4: Amy's ground step: normal running and attack or jump checks, or decelerating while
 *  swinging her hammer and queuing a follow-up press. */
void PlayerAmyGroundMove(struct StagePlayer *p) {
  if ((s8)p->unk3E == 0) {
    if (gGameMode != 6) {
      if (PlayerAmyCheckAttack(p)) return;
    }

    if (PlayerCheckCrouchOrRoll(p)) return;

    if (!(p->moveState & 0x200)) {
      PlayerApplySlopeForce(p);
    } else {
      PlayerRollSlopeForce(p);
    }

    PlayerGroundAccel(p);
    PlayerClampToStageBounds(p);
    PlayerUpdatePosition(p);
    PlayerFloorCollision(p);
    PlayerCheckSlopeFall(p);
  } else {
    s32 speed;

    if (gGameMode != 6) {
#ifdef MATCHING
      asm("" ::: "memory");
#endif
      if ((s8)p->unk3E == 1 && !(p->moveState & 0x400) && (s8)(p->unk14 + 64) > 0
          && !(p->moveState & 0x20) && (s8)p->unk3F == 0 && (p->unk3A & gUnknown_030060E0[1])) {
        p->unk3F = 1;
      }
    }

    PlayerApplySlopeForce(p);

    speed = p->speedGroundX;
    if (speed > 0) {
      speed -= 96;
      if (speed < 0) speed = 0;
      p->speedGroundX = speed;
    } else if (speed < 0) {
      speed += 96;
      if (speed > 0) speed = 0;
      p->speedGroundX = speed;
    }

    PlayerSetSpeedFromGround(p);
    PlayerGroundCollisionWall(p);
    PlayerClampToStageBounds(p);
    PlayerUpdatePosition(p);
    PlayerFloorCollision(p);
    PlayerCheckSlopeFall(p);
  }
}

/** PlayerAmyMove, 0x08049778: dispatches Amy's ground, rail-grinding, airborne, hammer-jump, and hammer-spin physics. */
void PlayerAmyMove(struct StagePlayer *p) {
  switch (p->moveState & 2) {
    case 0:
      if (p->moveState & 0x1000000) {
        PlayerSpecialState(p);
      } else {
        PlayerAmyGroundMove(p);
      }
      break;
    case 2:
      switch (p->moveState & 0x6000000) {
        case 0:
          PlayerUpdateAirInput(p);
          PlayerUpdateAirTimer(p);
          PlayerAmyAirAttack(p);
          PlayerAirControl(p);
          PlayerAirGravity(p);
          PlayerClampToStageBounds(p);
          PlayerUpdatePosition(p);
          PlayerApplyGravity(p);
          PlayerUpdateAirRotation(p);
          PlayerAirCollision(p);
          break;
        case 0x2000000:
          PlayerUpdateAirInput(p);
          PlayerUpdateAirTimer(p);
          PlayerAirGravity(p);
          PlayerClampToStageBounds(p);
          PlayerUpdatePosition(p);
          PlayerApplyGravity(p);
          PlayerUpdateAirRotation(p);
          PlayerAirCollision(p);
          break;
        case 0x4000000:
          sub_80495BC(p);
          break;
      }
      break;
  }
}
