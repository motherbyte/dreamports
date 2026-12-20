// Super Sonic player logic used at the end of X Zone and in The Moon Zone (0x08049864..0x0804A814).
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_player_death.h"
#include "task.h"
#include "super_sonic.h"

struct SpriteTransform;
void TransformSprite(struct Sprite *s, struct SpriteTransform *transform);
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
s32 Mod(s32 num, s32 denom);
void m4aSongNumStart(u16 n);
void m4aSongNumStop(u16 n);

void SuperSonicAirUpdate(struct StagePlayer *p);
void SuperSonicDashUpdate(struct StagePlayer *p);
void CreateSuperSonicSparkle(s32 x, s32 y, u32 kind);
void CreateSuperSonicBoostAura(struct StagePlayer *p);

extern u8 gGameMode;
extern u16 gStageFlags;
extern u32 gUnknown_03005C74;

struct MoonBossState {
  /* 0x00 */ u8 filler0[0x58];
  /* 0x58 */ u32 flags;
};

extern struct MoonBossState *gUnknown_030061F0;

struct SuperSonicAnimEntry {
  /* 0x00 */ u16 anim;
  /* 0x02 */ u8 variant;
  /* 0x03 */ u8 pad;
};

extern const struct SuperSonicAnimEntry gUnknown_084A70AC[];

struct SuperSonicTrail {
  /* 0x00 */ u32 unk0;
  /* 0x04 */ u32 unk4;
  /* 0x08 */ u32 index;
  /* 0x0C */ s32 x[16];
  /* 0x4C */ s32 y[16];
};

#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_100000 0x100000
#define MOVESTATE_200000 0x200000
#define MOVESTATE_400000 0x400000
#define MOVESTATE_8000000 0x8000000

/** Task_SuperSonicMain, 0x08049864: per-frame Super Sonic task update: locks camera bounds, reads input, handles
 *  death transition, updates position and trail history, draws sprites, ticks timers, and drains rings. */
void Task_SuperSonicMain(void) {
  struct StagePlayer *p = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;
  struct SuperSonicTrail *trail;
  u32 idx;

  cam->minY = gRefCollision->pxHeight - 200;
  cam->maxX = 480;
  cam->unkC = 64;
  cam->unkE = 0;

  SuperSonicReadInput(p);

  if (p->moveState & MOVESTATE_DEAD) {
    gCurTask->main = CODE(Task_PlayerDied);
    p->unk40 = 1;
    p->speedAirX = 0;
    p->unk1C = 2;
    p->itemEffect = 0;
    cam->unk26 |= 3;
    if (gGameMode <= 1) {
      gStageFlags |= 1;
    }
    p->bodySprite->s.frameFlags = (p->bodySprite->s.frameFlags & ~0x3000) | 0x1000;
    p->unk54 = 256;
    p->unk56 = 256;
    m4aSongNumStop(28);
    m4aSongNumStop(27);
    m4aSongNumStop(120);
  } else if (!(p->moveState & MOVESTATE_400000)) {
    SuperSonicUpdate(p);
  }

  SuperSonicApplyAnim(p);

  trail = TASK_DATA(p->spriteTask);
  idx = (trail->index + 1) & 15;
  trail->x[idx] = p->x;
  trail->y[idx] = p->y;
  trail->index = idx;

  SuperSonicDraw(p);

  if ((s16)p->unk1A != 0) {
    p->unk1A--;
  } else if ((s16)p->unk1C > 0) {
    p->unk1C--;
  }

  SuperSonicDrainRings(p);
}

/** SuperSonicDrainRings, 0x08049998: drains one ring every 60 frames while active, plays the low-ring warning below
 *  11 rings, and marks Super Sonic dead at zero rings. */
void SuperSonicDrainRings(struct StagePlayer *p) {
  if (!(gStageFlags & 1) && !(gUnknown_030061F0->flags & 0x80)) {
    p->unk20++;
    if ((s16)p->unk20 > 59) {
      p->unk20 -= 60;
      gUnknown_03004FEC--;
      if (gUnknown_03004FEC <= 10) {
        m4aSongNumStart(139);
      }
      if (gUnknown_03004FEC == 0) {
        gUnknown_03004FEC = 0;
        p->moveState |= MOVESTATE_DEAD;
      }
    }
  }
}

/** SuperSonicGroundAccel, 0x08049A00: updates Super Sonic's horizontal ground speed from left/right input or applies
 *  friction when neither is held, then copies it to `speedAirX`. */
void SuperSonicGroundAccel(struct StagePlayer *p) {
  switch (p->unk38 & 0x30) {
    case 0:
      if (p->speedGroundX != 0) {
        if (p->speedGroundX > 0) {
          p->speedGroundX -= 96;
          if (p->speedGroundX < 0) {
            p->speedGroundX = 0;
          }
        } else if (p->speedGroundX < 0) {
          p->speedGroundX += 96;
          if (p->speedGroundX > 0) {
            p->speedGroundX = 0;
          }
        }
      }
      break;
    case 0x20:
      p->speedGroundX -= 36;
      if (p->speedGroundX < -0x200) {
        p->speedGroundX = -0x200;
      }
      break;
    case 0x10:
      p->speedGroundX += 36;
      if (p->speedGroundX > 0x200) {
        p->speedGroundX = 0x200;
      }
      break;
  }

  p->speedAirX = p->speedGroundX;
}

#define SUPER_CLAMP(value, min, max)                \
  ({                                                \
    s32 clamped;                                    \
    if ((value) >= (min)) {                         \
      clamped = (value) > (max) ? (max) : (value);  \
    } else {                                        \
      clamped = (min);                              \
    }                                               \
    clamped;                                        \
  })

/** SuperSonicGroundUpdate, 0x08049A84: handles Super Sonic's grounded state: checks dash and jump input, updates
 *  ground speed, clamps horizontal position to screen bounds, integrates position twice, and runs floor collision. */
void SuperSonicGroundUpdate(struct StagePlayer *p) {
  s32 x, prevX;

  if ((s8)p->unk3E == 0) {
    if (SuperSonicCheckDash(p)) {
      return;
    }

    if (p->unk3A & gUnknown_030060E0[0]) {
      p->moveState |= MOVESTATE_IN_AIR;
      p->moveState |= MOVESTATE_100;
      p->speedAirY += -0x440;
      m4aSongNumStart(116);
      return;
    }

    SuperSonicGroundAccel(p);

    prevX = x = p->x;
    x = SUPER_CLAMP(x, 0, 240 * 512);
    if (x != prevX) {
      if (!(p->moveState & MOVESTATE_IN_AIR)) {
        p->speedGroundX = 0;
      }
      p->speedAirX = 0;
    }
    p->x = x;

    PlayerUpdatePosition(p);
    PlayerUpdatePosition(p);
    SuperSonicFloorCollision(p);
    p->unk40 = 2;
  } else {
    SuperSonicDashUpdate(p);

    prevX = x = p->x;
    x = SUPER_CLAMP(x, 0, 240 * 512);
    if (x != prevX) {
      if (!(p->moveState & MOVESTATE_IN_AIR)) {
        p->speedGroundX = 0;
      }
      p->speedAirX = 0;
    }
    p->x = x;

    PlayerUpdatePosition(p);
    PlayerUpdatePosition(p);
    SuperSonicFloorCollision(p);
    p->unk40 = 3;
  }
}

/** SuperSonicCheckDash, 0x08049B78: ticks dash cooldown and starts a Super Sonic dash burst when B is pressed. */
bool32 SuperSonicCheckDash(struct StagePlayer *p) {
  if ((s8)p->unk3D != 0) {
    p->unk3D--;
    if ((s8)p->unk3D != 0) {
      return FALSE;
    }
  }

  if ((p->unk3A & gUnknown_030060E0[1]) == 0) {
    return FALSE;
  }

  p->unk3D = 8;
  p->unk3E = 1;
  p->speedGroundX = 0x400;
  p->speedAirX = 0;
  p->speedAirY = 0;
  CreateSuperSonicBoostAura(p);
  m4aSongNumStart(112);
  return TRUE;
}

#define NEXT_PSEUDO_RANDOM() (gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F)

/** SuperSonicUpdate, 0x08049D48: steps Super Sonic's spin-hurt timer or dispatches air/ground movement, and
 *  periodically spawns trailing sparkle particles. */
void SuperSonicUpdate(struct StagePlayer *p) {
  if ((s16)p->unk1A != 0) {
    p->unk14 -= 12;
    PlayerUpdatePosition(p);
    PlayerUpdatePosition(p);
    SuperSonicFloorCollision(p);
    return;
  }

  if (p->moveState & MOVESTATE_IN_AIR) {
    SuperSonicAirUpdate(p);
  } else {
    SuperSonicGroundUpdate(p);
  }

  if ((gUnknown_03005120 & 3) == 0) {
    if (NEXT_PSEUDO_RANDOM() & 0x10000) {
      s32 x = p->x + ((NEXT_PSEUDO_RANDOM() & 0xF0000) >> 8);
      s32 y = p->y + ((NEXT_PSEUDO_RANDOM() & 0xF0000) >> 8) - 0x800;
      u32 kind = (NEXT_PSEUDO_RANDOM() & 0x10000) >> 16;
      CreateSuperSonicSparkle(x, y, kind);
    }
  }
}

/** SuperSonicDraw, 0x08049E08: updates and displays Super Sonic's sprite and, on alternating frames, three
 *  afterimage copies along his recent trail. */
void SuperSonicDraw(struct StagePlayer *p) {
  struct Sprite *s = (struct Sprite *)&p->bodySprite->s;
  struct PlayerSpriteInfo *psi = p->bodySprite;
  struct StageCamera *cam = &gStageCamera;
  struct SuperSonicTrail *trail;
  u32 idx;
  s32 i;

  s->frameFlags &= ~0x20;
  s->frameFlags &= ~0x1F;
  s->frameFlags |= 0x400;
  UpdateSpriteAnimation(s);

  if (!(p->moveState & MOVESTATE_DEAD)) {
    if (p->moveState & MOVESTATE_100000) {
      return;
    }
    if ((s16)p->unk1A == 0 && (s16)p->unk1C != 0 && (gUnknown_03005120 & 2)) {
      return;
    }
  }

  trail = TASK_DATA(p->spriteTask);
  idx = trail->index;

  psi->x = s->x = (p->x >> 8) - cam->x;
  psi->y = s->y = (p->y >> 8) - cam->y;

  if ((s8)p->unk40 == 4) {
    s->frameFlags &= ~0x400;
    s->frameFlags &= ~0x1F;
    s->frameFlags |= 0x20;
    psi->rotation = p->unk14 << 2;
    psi->scaleX = -256;
    TransformSprite(s, (struct SpriteTransform *)psi);
  }
  DisplaySprite(s);

  s->frameFlags |= 0xC0000;
  if ((gUnknown_03005120 & 2) == 0) {
    i = 1;
    do {
      u32 slot = (idx - i * 2) & 15;
      psi->x = s->x = (trail->x[slot] >> 8) - (i << 3) - cam->x;
      psi->y = s->y = (trail->y[slot] >> 8) - cam->y;

      if ((s8)p->unk40 == 4) {
        s->frameFlags &= ~0x400;
        s->frameFlags &= ~0x1F;
        s->frameFlags |= 0x20 | i;
        psi->rotation = p->unk14 << 2;
        psi->scaleX = -256;
        TransformSprite(s, (struct SpriteTransform *)psi);
      }
      DisplaySprite(s);
    } while (++i <= 3);
  }
  s->frameFlags &= ~0xC0000;
}

/** SuperSonicFloorCollision, 0x0804A084: casts two downward floor sensors in the wrapping Moon Zone track and snaps
 *  Super Sonic to the floor or puts him in the air. */
void SuperSonicFloorCollision(struct StagePlayer *p) {
  s32 camX = gStageCamera.x;
  s32 scrollX = camX + (gUnknown_03005120 << 3);
  s32 x, y;
  s32 layer;
  s32 leftDist, rightDist, dist;

  if (scrollX - 72 > 0xA7F) {
    scrollX -= 72;
    scrollX = Mod(scrollX, 0xA80) + 72;
  }

  x = p->x - ((camX - scrollX) << 8);
  y = p->y;
  layer = p->unk27;

  {
    s32 py = y >> 8;
    s32 lx;
    leftDist = PlayerSensorCast(py + p->unkF, (lx = (x >>= 8) - 2, lx - p->unkE), layer, 8, NULL, GetTileHeightAndRotation);
    py += p->unkF;
    x += 2;
    x += p->unkE;
    rightDist = PlayerSensorCast(py, x, layer, 8, NULL, GetTileHeightAndRotation);
  }

  dist = rightDist;
  if (dist > leftDist) {
    dist = leftDist;
  }

  if (dist != 0) {
    if (dist < 0) {
      if (dist < -11) {
        return;
      }
      y += dist << 8;
    } else {
      s32 absSpeed = p->speedAirX;
      s32 limit;
      if (absSpeed < 0) {
        absSpeed = -absSpeed;
      }
      limit = (absSpeed >> 8) + 11;
      if (limit > 11) {
        limit = 11;
      }
      if (dist > limit) {
        if (!(p->moveState & MOVESTATE_8000000)) {
          p->moveState |= MOVESTATE_IN_AIR;
          return;
        }
      } else {
        y += dist << 8;
      }
    }
  }

  p->y = y;
}

/** SuperSonicInit, 0x0804A184: fills Super Sonic's 16-entry trail buffer with his starting coordinates, sets ring
 *  count to 50, updates sprite priority, and initializes the background scroll speed. */
void SuperSonicInit(struct StagePlayer *p) {
  struct SuperSonicTrail *trail = TASK_DATA(p->spriteTask);
  s32 i;

  trail->index = 0;
  for (i = 0; i < 16; i++) {
    trail->x[i] = p->x;
    trail->y[i] = p->y;
  }

  gUnknown_03004FEC = 50;
  p->bodySprite->s.frameFlags = (p->bodySprite->s.frameFlags & ~0x3000) | 0x1000;
  SuperSonicSetBgScrollSpeed();
}

/** SuperSonicApplyAnim, 0x0804A1D8: selects Super Sonic's sprite animation and variant for his current state (`unk40`). */
void SuperSonicApplyAnim(struct StagePlayer *p) {
  struct PlayerSpriteInfo *psi = p->bodySprite;
  struct PlayerSprite2 *s = &psi->s;
  const struct SuperSonicAnimEntry *entry = &gUnknown_084A70AC[(s8)p->unk40];

  if (s->graphics.anim != entry->anim || s->variant != entry->variant) {
    s->graphics.anim = entry->anim;
    s->variant = entry->variant;
    s->prevVariant = 0xFF;
  }
}

/** SuperSonicReadInput, 0x0804A220: updates Super Sonic's held and newly pressed buttons unless input is locked. */
void SuperSonicReadInput(struct StagePlayer *p) {
  u16 prev = p->unk38;

  if (!(p->moveState & MOVESTATE_200000)) {
    p->unk38 = gInput;
  }

  p->unk3A = (prev ^ p->unk38) & p->unk38;
}

/** SuperSonicSetBgScrollSpeed, 0x0804A814: sets the Moon Zone background scroll speed to 4. */
void SuperSonicSetBgScrollSpeed(void) {
  gUnknown_03005C74 = 4;
}
