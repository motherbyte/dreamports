// The partner who follows the player, played by the console: its task as it follows, falls and flies back, in C.
#include "stage_init.h"
#include "time.h"

void m4aSongNumStop(u16 n);
void Task_PartnerMain(void);
void Task_PartnerReturn(void);
void Task_PartnerDied(void);
void PartnerHandleInputs(struct StagePlayer *p);
void PlayerTailsMove(struct StagePlayer *p);
void PlayerKnucklesMove(struct StagePlayer *p);
void PlayerAmyMove(struct StagePlayer *p);
s32 PlayerCastCeilingSensor(u8 angle, struct StagePlayer *p);
void sa2__sub_802486C(struct StagePlayer *p, struct PlayerSpriteInfo *psi);
void sa2__sub_8024B10(struct StagePlayer *p, struct PlayerSpriteInfo *psi);
void sa2__sub_8024F74(struct StagePlayer *p, struct PlayerSpriteInfo *psi);

// the stage's flag for everything falling upwards
#define UPSIDE_DOWN 0x80
// how far past the screen's edges the partner may go, in pixels
#define PARTNER_MARGIN 256
// how far over the player's head the partner aims for as it flies back, in pixels
#define PARTNER_OVERHEAD 48

/** PartnerFlyBack, 0x080456E8: Tails flying, or swimming, back to the player, two pixels across and one down or up a
 *  frame, never further than 256 pixels past the screen. Once over the player's head, with room there, Tails follows
 *  again. */
void PartnerFlyBack(struct StagePlayer *p) {
  u16 upsideDown = gStageFlags & UPSIDE_DOWN;

  p->unk27 = gStagePlayer.unk27;
  if (gStagePlayer.moveState & 0x1000000) p->unk27 = gStagePlayer.unk27 ^ 1;

  if (p->moveState & 0x40) {
    p->unk40 = 57;
  } else {
    p->unk40 = 53;
  }

  if ((p->x >> 8) < gStageCamera.x - PARTNER_MARGIN) p->x = (gStageCamera.x - PARTNER_MARGIN) << 8;
  if ((p->x >> 8) > gStageCamera.x + 240 + PARTNER_MARGIN) p->x = (gStageCamera.x + 240 + PARTNER_MARGIN) << 8;
  if ((p->y >> 8) < gStageCamera.y - PARTNER_MARGIN) p->y = (gStageCamera.y - PARTNER_MARGIN) << 8;
  if ((p->y >> 8) > gStageCamera.y + 160 + PARTNER_MARGIN) p->y = (gStageCamera.y + 160 + PARTNER_MARGIN) << 8;

  if ((p->x >> 8) - 32 < (gStagePlayer.x >> 8) && (p->x >> 8) + 32 > (gStagePlayer.x >> 8)
      && ((!upsideDown && (p->y >> 8) - 32 < (gStagePlayer.y >> 8) - PARTNER_OVERHEAD
           && (p->y >> 8) + 32 > (gStagePlayer.y >> 8) - PARTNER_OVERHEAD)
          || (upsideDown && (p->y >> 8) - 32 < (gStagePlayer.y >> 8) + PARTNER_OVERHEAD
              && (p->y >> 8) + 32 > (gStagePlayer.y >> 8) + PARTNER_OVERHEAD))
      && PlayerCastCeilingSensor(0, p) >= 0) {
    p->moveState &= ~0x20;
    p->moveState &= ~0x100;
    p->moveState &= ~0x400;
    p->unk3D = 0;
    p->unk3E = 0;
    p->unk3F = 0;
    p->moveState &= ~0x8000;
    if (p->character == 1) m4aSongNumStop(120);
    if (p->character == 3) p->moveState &= ~0x6000000;
    p->speedGroundX = 0;
    p->speedAirX = 0;
    p->speedAirY = 0;
    p->unk40 = 56;
    p->moveState &= ~0x4;
    p->moveState &= ~0x10;
    p->moveState &= ~0x200;
    p->moveState &= ~0x100000;
    p->moveState &= ~0x800000;
    p->moveState &= ~0x80;
    p->moveState &= ~0x200000;
    p->moveState &= ~0x400000;
    p->moveState &= ~0x8;
    p->unk28 = 0;
    gCurTask->main = CODE(Task_PartnerMain);
  } else {
    s32 at = p->x >> 8;
    s32 to = gStagePlayer.x >> 8;

    if (at + 1 < to) {
      p->x += 0x200;
      p->moveState &= ~0x1;
    } else if (to < at - 1) {
      p->x -= 0x200;
      p->moveState |= 0x1;
    }

    at = p->y >> 8;
    if (!upsideDown) {
      to = (gStagePlayer.y >> 8) - PARTNER_OVERHEAD;
    } else {
      to = (gStagePlayer.y >> 8) + PARTNER_OVERHEAD;
    }
    if (at < to) {
      p->y += 0x100;
    } else if (to < at) {
      p->y -= 0x100;
    }
  }
}

/** Whether a dead partner has fallen past the screen's edge: 80 pixels below it, or above it when gravity is upside
 *  down. One held where it is never has. */
static inline bool32 PartnerLeftScreen(struct StagePlayer *p, struct StageCamera *cam, s32 y) {
  if (p->moveState & 0x80000000) return FALSE;
  if (!(gStageFlags & UPSIDE_DOWN)) {
    if (y >= (cam->y << 8) + ((160 + 80) << 8) - 1) return TRUE;
  } else {
    if (y <= ((cam->y - 80) << 8)) return TRUE;
  }
  return FALSE;
}

/** Task_PartnerDied, 0x08045948: a frame of the dead partner falling, faster each frame. Once off the screen, it comes
 *  flying from above, with all its breath. */
void Task_PartnerDied(void) {
  struct StagePlayer *p = &gStagePartner;
  struct PlayerSpriteInfo *body = gStagePartner.bodySprite;
  struct PlayerSpriteInfo *tails = gStagePartner.tailSprite;

  if (PartnerLeftScreen(&gStagePartner, &gStageCamera, gStagePartner.y)) {
    p->x = (gStageCamera.x - PARTNER_MARGIN) << 8;
    p->y = (gStageCamera.y - PARTNER_MARGIN) << 8;
    p->bodySprite->s.frameFlags &= ~0x3000;
    p->bodySprite->s.frameFlags |= 0x2000;
    p->moveState &= ~0x20;
    p->moveState &= ~0x80;
    if (p->moveState & 0x40) {
      p->unk40 = 57;
    } else {
      p->unk40 = 53;
    }
    p->unk5B = 60;
    p->unk5A = 30;
    if (p->playerId == 0) m4aSongNumStop(27);
    gCurTask->main = CODE(Task_PartnerReturn);
    return;
  }

  p->x += p->speedAirX;
  if ((gStageFlags ^ gUnknown_0300502C) & UPSIDE_DOWN) p->speedAirY = -p->speedAirY;
  p->y = (gStageFlags & UPSIDE_DOWN) ? p->y - p->speedAirY : p->y + p->speedAirY;
  if (!(p->moveState & 0x40)) {
    p->speedAirY += 42;
  } else {
    p->speedAirY += 12;
  }
  sa2__sub_802486C(p, body);
  sa2__sub_8024B10(p, body);
  sa2__sub_8024F74(p, tails);
}

/** Task_PartnerReturn, 0x08045AA4: a frame of the partner on its way back to the player. */
void Task_PartnerReturn(void) {
  struct StagePlayer *p = &gStagePartner;

  PlayerWaterUpdate(p);
  if (p->character == 1) PartnerFlyBack(p);
  sa2__sub_802486C(p, p->bodySprite);
  sa2__sub_8024B10(p, p->bodySprite);
  sa2__sub_8024F74(p, p->tailSprite);
  if ((s8)p->unk40 != 15 && (s16)p->unk1C > 0) p->unk1C--;
  p->unk15 = 120;
}

/** Task_PartnerMain, 0x08045B04: the partner's own task each frame: its death, or the buttons the console presses for
 *  it, the water and its moves. One too far past the screen flies back instead. */
void Task_PartnerMain(void) {
  struct StagePlayer *p = &gStagePartner;

  if (p->moveState & 0x80) {
    gCurTask->main = CODE(Task_PartnerDied);
    p->unk40 = 1;
    p->speedAirX = 0;
    p->unk1C = 2;
    p->itemEffect = 0;
    p->moveState &= ~0x20;
    p->moveState &= ~0x8;
    p->unk28 = 0;
    p->bodySprite->s.frameFlags &= ~0x3000;
    p->bodySprite->s.frameFlags |= 0x1000;
    p->unk54 = 0x100;
    p->unk56 = 0x100;
    m4aSongNumStop(120);
    if ((s8)p->unk5A < 0) {
      m4aSongNumStart(192);
    } else {
      m4aSongNumStart(119);
    }
  } else {
    PartnerHandleInputs(p);
    PlayerWaterUpdate(p);
    if ((p->x >> 8) < gStageCamera.x - PARTNER_MARGIN || (p->x >> 8) > gStageCamera.x + 240 + PARTNER_MARGIN
        || (p->y >> 8) < gStageCamera.y - PARTNER_MARGIN || (p->y >> 8) > gStageCamera.y + 160 + PARTNER_MARGIN) {
      if (p->character == 1) {
        if (p->moveState & 0x40) {
          p->unk40 = 57;
        } else {
          p->unk40 = 53;
        }
      }
      p->moveState |= 0x80;
      p->moveState &= ~0x20;
      p->unk5B = 60;
      p->unk5A = 30;
      if (p->playerId == 0) m4aSongNumStop(27);
      gCurTask->main = CODE(Task_PartnerReturn);
    } else if (!(p->moveState & 0x400000)) {
      switch (p->character) {
        case 0:
          PlayerUpdateMovementState(p);
          break;
        case 1:
          PlayerTailsMove(p);
          break;
        case 2:
          PlayerKnucklesMove(p);
          break;
        case 3:
          PlayerAmyMove(p);
          break;
      }
    }
  }

  sa2__sub_802486C(p, p->bodySprite);
  sa2__sub_8024B10(p, p->bodySprite);
  sa2__sub_8024F74(p, p->tailSprite);
  if ((s8)p->unk40 != 15 && (s16)p->unk1C > 0) p->unk1C--;
  p->unk15 = 120;
}

/** PartnerHandleInputs, 0x08045DBC: the buttons the console holds and presses for the partner: the player's own of 20
 *  frames before, towards the player when more than 16 pixels away, turned the player's way when stood beside them, and
 *  a jump when the player is over it. */
void PartnerHandleInputs(struct StagePlayer *p) {
  u16 held = p->unk38;
  u16 before = held;
  u16 pressed;

  if (!(p->moveState & 0x200000)) {
    held = gUnknown_030060F0[20];
    if (!((p->unk14 + 32) & 0xC0)) {
      if (p->x + 0x1000 < gStagePlayer.x) {
        if (!(held & 0x80)) {
          held |= 0x10;
          held &= ~0x20;
        }
      } else if (p->x - 0x1000 > gStagePlayer.x) {
        if (!(held & 0x80)) {
          held |= 0x20;
          held &= ~0x10;
        }
      } else {
        held &= ~0x30;
      }
      if (!(held & 0x30) && p->speedGroundX == 0 && !(p->moveState & 0x2) && (s8)p->unk3E == 0
          && ((s8)p->unk40 == 4 || (s8)p->unk40 == 0) && !(p->moveState & 0x808608)) {
        if (gStagePlayer.moveState & 0x1) {
          if (!(p->moveState & 0x1)) {
            p->moveState |= 0x1;
            p->unk40 = 8;
          }
        } else if (p->moveState & 0x1) {
          p->moveState &= ~0x1;
          p->unk40 = 8;
        }
      }
    }
  }

  pressed = held & ~before;
  if (!(p->moveState & 0x200000)) {
    switch (p->moveState & 0x2) {
      case 0:
        if (!(gStageFlags & UPSIDE_DOWN)) {
          if (p->y - 0x5000 > gStagePlayer.y) goto jump;
        } else {
          if (p->y + 0x5000 < gStagePlayer.y) pressed |= gUnknown_030060E0[0];
        }
        break;
      case 2:
        if (!(gStageFlags & UPSIDE_DOWN) ? p->y > gStagePlayer.y - 0x1000 : p->y < gStagePlayer.y + 0x1000) {
          if ((s8)p->unk3D != 0 || p->speedAirY > 0) {
            if (!(gStageFlags & UPSIDE_DOWN) ? p->y > gStagePlayer.y : p->y < gStagePlayer.y) {
            jump:
              pressed |= gUnknown_030060E0[0];
            }
          } else {
            held |= gUnknown_030060E0[0];
          }
        }
        break;
    }
  }

  if (held & 0x30) held &= ~0xC0;
  if (pressed & 0x30) pressed &= ~0xC0;
  p->unk38 = held;
  p->unk3A = pressed;
}
