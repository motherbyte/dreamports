// Egg Wrecker: X Zone's first boss, its swinging chain and wrecking ball, jet flame, hit flash, and defeat escape.
#include "core.h"
#include "boss_collision.h"
#include "bosses.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"
#include "egg_wrecker.h"

void VramFree(void *addr);
s32 Div(s32 num, s32 denom);
void m4aSongNumStart(u16 n);

extern u8 gGameMode;
extern const s16 gSineTable[];
extern const struct Collision *const gUnknown_084A6DA4[];
extern const u16 gUnknown_080B8424[8];
extern const u8 gUnknown_080B8434[8];
extern const u8 gUnknown_080B843C[8];

#define NEXT_PSEUDO_RANDOM() (gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F)
#define MOVESTATE_DEAD 0x80
#define HIT_ENEMY 1
#define HIT_PLAYER 2

struct EggWrecker {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Sprite s2;
  /* 0x6C */ s32 qOffsetX;
  /* 0x70 */ s32 qOffsetY;
  /* 0x74 */ s32 qSpeedX;
  /* 0x78 */ s32 qSpeedY;
  /* 0x7C */ s16 baseX;
  /* 0x7E */ s16 baseY;
  /* 0x80 */ s16 worldX;
  /* 0x82 */ s16 worldY;
  /* 0x84 */ u16 timer;
  /* 0x86 */ s8 hits;
  /* 0x87 */ s8 invulnTimer;
  /* 0x88 */ s16 swingPhase;
  /* 0x8A */ s16 ballAngle;
  /* 0x8C */ u8 unk8C;
  /* 0x8D */ u8 state;
};

struct EggWreckerPart {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u16 timer;
  /* 0x32 */ u16 pad32;
  /* 0x34 */ s16 unk34;
  /* 0x36 */ s16 unk36;
  /* 0x38 */ u32 pad38;
  /* 0x3C */ s16 worldX;
  /* 0x3E */ s16 worldY;
  /* 0x40 */ u8 linkIndex;
};

/** EggWreckerCheckHit, 0x08034270: clears hit-flash blending and tests player collision against Egg Wrecker's ship. */
void EggWreckerCheckHit(s16 x, s16 y) {
  struct EggWrecker *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;

  TIME(0x08034270, 0x0803429E, !(gStagePlayer.moveState & MOVESTATE_DEAD) ? 0x080342A1 : 0x080342B5, IW, IW, IW, IW, IW);
  s->frameFlags &= ~0x180;
  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    TIME(0x080342A0, 0x080342B2, 0x080342B5, IW, IW, IW, IW, IW);
    gDispCnt &= 0x7FFF;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }

  TIME(0x080342B4, 0x080342C2, boss->invulnTimer == 0 ? 0x080342C5 : 0x08034397, IW);
  if (boss->invulnTimer == 0) {
    u32 res1, res2;
    struct Sprite *s2;
    TIME(0x080342C4, 0x080342D6, 0x0800B8B5);
    res1 = Coll_Player_Boss(s, x, y, &gStagePlayer);
    res2 = 0;
    TIME(0x080342D8, 0x080342E6, (s8)gUnknown_03005088 == 2 ? 0x080342E9 : 0x080342F7, IW);
    if ((s8)gUnknown_03005088 == 2) {
      TIME(0x080342E8, 0x080342F2, 0x0800B8B5);
      res2 = Coll_Player_Boss(s, x, y, &gStagePartner);
      TIME(0x080342F4, 0x080342F4, 0x080342F7);
    }

    s2 = &boss->s2;
    TIME(0x080342F6, 0x080342FE, res1 == HIT_ENEMY ? 0x08034305 : 0x08034301);
#ifndef MATCHING
    if (res1 != HIT_ENEMY) {
      TIME(0x08034300, 0x08034302, res2 == HIT_ENEMY ? 0x08034305 : 0x08034375);
      if (res2 != HIT_ENEMY) {
        TIME(0x08034374, 0x08034378, res1 == HIT_PLAYER ? 0x0803437F : 0x0803437B);
        if (res1 != HIT_PLAYER) TIME(0x0803437A, 0x0803437C, res2 == HIT_PLAYER ? 0x0803437F : 0x08034397);
      }
    }
#endif
    if (res1 == HIT_ENEMY || res2 == HIT_ENEMY) {
      boss->hits++;
      boss->invulnTimer = 32;
      boss->s2.variant = 2;
      boss->s2.prevVariant = 0xFF;
      s2->frameFlags &= ~0x4000;
      TIME(0x08034304, 0x08034330, 0x080977E5, IW, IW, IW, IW, IW, IW, IW);
      m4aSongNumStart(143);
      TIME(0x08034332, 0x08034332, 0x08034397);
    } else if (res1 == HIT_PLAYER || res2 == HIT_PLAYER) {
      boss->s2.variant = 1;
      boss->s2.prevVariant = 0xFF;
      s2->frameFlags &= ~0x4000;
      TIME(0x0803437E, 0x08034394, 0x08034397, IW, IW, IW, IW);
    }
  }
  TIME(0x08034396, 0x080343A0, BACK);
}

/** EggWreckerDrawAndFlash, 0x080343B0: ticks Egg Wrecker's invulnerability flash and displays ship and cockpit sprites. */
void EggWreckerDrawAndFlash(void) {
  struct EggWrecker *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;

  TIME(0x080343B0, 0x080343CC, boss->invulnTimer != 0 ? 0x080343CFu : 0x08034415u, IW, IW, IW, IW);
  if (boss->invulnTimer != 0) {
    boss->invulnTimer--;
#ifndef MATCHING
    TIME(0x080343CE, 0x080343D8, boss->invulnTimer > 16 ? 0x080343DBu : 0x08034415u, IW);
    if (boss->invulnTimer > 16) {
      TIME(0x080343DA, 0x080343E0, (boss->invulnTimer & 2) == 0 ? 0x080343E3u : 0x08034415u);
      if ((boss->invulnTimer & 2) == 0) {
        TIME(0x080343E2, 0x080343EC, !(gStagePlayer.moveState & MOVESTATE_DEAD) ? 0x080343EFu : 0x08034415u, IW);
        if (!(gStagePlayer.moveState & MOVESTATE_DEAD))
          TIME(0x080343EE, 0x08034412, 0x08034415u, IW, IW, IW, IW, IW, IW, IW);
      }
    }
#endif
    if (boss->invulnTimer > 16 && (boss->invulnTimer & 2) == 0 && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
      s->frameFlags |= 0x100;
      gDispCnt |= 0x8000;
      gWinRegs[5] = 0x3F1F;
      gBldRegs.bldCnt = 0xBF;
      gBldRegs.bldY = 0x10;
    }
  }

  TIME(0x08034414, 0x08034418, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0803441A, 0x0803441E, 0x08004159u);
  DisplaySprite(s2);
  TIME(0x08034420, 0x08034424, BACK);
}

/** CreateEntity_EggWrecker, 0x08034448: spawns the Egg Wrecker boss task in single-player mode and sets up its ship
 *  and Eggman cockpit sprites. */
void CreateEntity_EggWrecker(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct EggWrecker *boss;
  struct Sprite *s;

  if (gGameMode > 1) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  t = TaskCreate(CODE(Task_EggWreckerWaitCamera), sizeof(struct EggWrecker), 0x2000, 0,
                 CODE(TaskDestructor_EggWrecker));
  boss = TASK_DATA(t);

  boss->base.regionX = regionX;
  boss->base.regionY = regionY;
  boss->base.me = me;
  boss->base.meX = me->x;
  boss->base.id = id;

  boss->timer = 120;
  boss->hits = 0;
  boss->invulnTimer = 0;
  boss->state = 0;
  boss->unk8C = 0;
  boss->qOffsetX = 0x4000;
  boss->qOffsetY = -0x6000;
  boss->qSpeedX = 0;
  boss->qSpeedY = 0;
  boss->swingPhase = 0;
  boss->ballAngle = 0;
  boss->baseX = TO_WORLD_POS(me->x, regionX);
  boss->baseY = TO_WORLD_POS(me->y, regionY);

  s = &boss->s;
  s->x = boss->baseX;
  s->y = boss->baseY;
  s->graphics.dest = VramMalloc(30);
  s->oamFlags = 0x580;
  s->graphics.size = 0;
  s->graphics.anim = 0x2AC;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  s = &boss->s2;
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);
  s->graphics.dest = VramMalloc(8);
  s->oamFlags = 0x540;
  s->graphics.size = 0;
  s->graphics.anim = 0x2AE;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;
}

/** Task_EggWreckerWaitCamera, 0x08034614: locks horizontal and vertical camera bounds as Sonic enters Egg Wrecker's
 *  arena, then starts the boss intro descent. */
void Task_EggWreckerWaitCamera(void) {
  struct EggWrecker *boss = TASK_DATA(gCurTask);

  switch (boss->state) {
    case 0:
      if (boss->baseX - 120 <= gStageCamera.x) {
        gStageCamera.minX = boss->baseX - 120;
        gStageCamera.maxX = boss->baseX + 120;
#ifndef MATCHING
        {
          extern void sa_ach_arena_enter(void);
          sa_ach_arena_enter();
        }
#endif
        boss->state = 1;
      }
      break;
    case 1:
      if (boss->baseY - 64 <= gStageCamera.y) {
        CreatePreBossCameraPan(boss->baseY, boss->baseY + 160);
        boss->state = 2;
      }
      break;
  }

  if (gStageCamera.minX == boss->baseX - 120 && gStageCamera.maxY == boss->baseY + 160) {
    boss->state = 0;
    boss->qSpeedY = 0x100;
    gCurTask->main = CODE(Task_EggWreckerIntro);
    gUnknown_03005040[1] = 20;
  }
}

static inline void EggWreckerSyncMainPos(s16 x, s16 y) {
  struct EggWrecker *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;
}

static inline void EggWreckerResetCockpitAnim(void) {
  struct EggWrecker *boss = TASK_DATA(gCurTask);
  struct Sprite *s2 = &boss->s2;
  if (s2->variant != 0 && (s2->frameFlags & 0x4000)) {
    s2->variant = 0;
    s2->prevVariant = 0xFF;
  }
}

static inline void EggWreckerSyncCockpitPos(void) {
  struct EggWrecker *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  s2->x = s->x;
  s2->y = s->y;
  if (s2->graphics.anim == 0x2B6) {
    s2->y -= 3;
  }
}

/** Task_EggWreckerIntro, 0x080346E8: flies Egg Wrecker into position, deploys its anchor, chain, ball, and jet, then
 *  begins the swinging attack loop. */
void Task_EggWreckerIntro(void) {
  struct EggWrecker *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  s16 x, y;

  boss->qOffsetX += boss->qSpeedX;
  boss->qOffsetY += boss->qSpeedY;

  x = boss->baseX + (boss->qOffsetX >> 8);
  y = boss->baseY + (boss->qOffsetY >> 8);
  boss->worldX = x;
  boss->worldY = y;

  EggWreckerSyncMainPos(x, y);

  TIME(0x080346E8, 0x08034768, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x0803476A, 0x0803476E, 0x080034CDu);
  UpdateSpriteAnimation(s2);

  EggWreckerSyncCockpitPos();
#ifndef MATCHING
  TIME(0x08034770, 0x0803478C, s2->graphics.anim == 0x2B6 ? 0x0803478Fu : 0x08034793u, IW, IW, IW, IW, IW, IW, IW);
  if (s2->graphics.anim == 0x2B6) TIME(0x0803478E, 0x08034794, 0x080343B1u, IW);
  else TIME(0x08034792, 0x08034794, 0x080343B1u);
#endif

  EggWreckerDrawAndFlash();

  switch (boss->state) {
    case 0:
#ifndef MATCHING
      TIME(0x08034796, 0x080347A6, 0x080347D7u, IW);
      TIME(0x080347D6, 0x080347DC, boss->qOffsetY > 0x1FFF ? 0x080347DFu : 0x080348CDu, IW);
#endif
      if (boss->qOffsetY > 0x1FFF) {
        TIME(0x080347DE, 0x080347EA, 0x0803480Bu, IW, IW, IW);
        boss->qOffsetY = 0x2000;
        boss->qSpeedX = -0x100;
        boss->qSpeedY = -0x10;
        boss->state++;
        TIME(0x0803480A, 0x08034810, 0x080348CDu, IW, IW);
      }
      break;
    case 1:
#ifndef MATCHING
      TIME(0x08034796, 0x0803479E, 0x080347F5u, IW);
      TIME(0x080347F4, 0x080347F8, boss->qOffsetX <= 0 ? 0x080347FBu : 0x080348CDu, IW);
#endif
      if (boss->qOffsetX <= 0) {
        TIME(0x080347FA, 0x08034808, 0x0803480Bu, IW, IW, IW, IW);
        boss->qOffsetX = 0;
        boss->qSpeedX = 0;
        boss->qSpeedY = 0;
        boss->timer = 4;
        boss->state++;
        TIME(0x0803480A, 0x08034810, 0x080348CDu, IW, IW);
      }
      break;
    case 2:
#ifndef MATCHING
      TIME(0x08034796, 0x080347A2, 0x080347CDu, IW);
      TIME(0x080347CC, 0x080347CE, 0x08034819u);
#endif
      if (--boss->timer == 0) {
        TIME(0x08034818, 0x08034826, 0x08034829u, IW, IW);
        boss->s2.variant = 1;
        boss->s2.prevVariant = 0xFF;
        boss->swingPhase = 256;
        boss->ballAngle = 256;
        TIME(0x08034828, 0x08034846, 0x08034849u, IW, IW, IW, IW);
        boss->timer = 64;
        boss->state++;
        TIME(0x08034848, 0x08034854, 0x08034FE1u, IW, IW, IW);
        EggWreckerCreateParts();
        TIME(0x08034856, 0x08034856, 0x080348CDu);
      }
#ifndef MATCHING
      else TIME(0x08034818, 0x08034826, 0x080348CDu, IW, IW);
#endif
      break;
    case 3:
#ifndef MATCHING
      TIME(0x08034796, 0x080347A2, 0x080347CDu, IW);
      TIME(0x080347CC, 0x080347D2, 0x08034869u);
      TIME(0x08034868, 0x08034870, boss->timer != 0 ? 0x08034873u : 0x08034877u, IW);
#endif
      if (boss->timer != 0) {
        TIME(0x08034872, 0x08034874, 0x08034877u, IW);
        boss->timer--;
      }
      TIME(0x08034876, 0x08034886, (s2->frameFlags & 0x4000) ? 0x08034889u : 0x08034895u, IW);
      if (s2->frameFlags & 0x4000) {
        TIME(0x08034888, 0x08034892, 0x08034895u, IW, IW);
        boss->s2.variant = 0;
        boss->s2.prevVariant = 0xFF;
      }
#ifndef MATCHING
      TIME(0x08034894, 0x08034898, boss->s2.variant == 0 ? 0x0803489Bu : 0x080348CDu, IW);
      if (boss->s2.variant == 0) TIME(0x0803489A, 0x0803489E, boss->timer == 0 ? 0x080348A1u : 0x080348CDu, IW);
#endif
      if (boss->s2.variant == 0 && boss->timer == 0) {
        TIME(0x080348A0, 0x080348CA, 0x08017491u, IW, IW, IW, IW, IW, IW, IW);
        boss->qSpeedX = -0x30;
        boss->unk8C = 0xFF;
        boss->state = 0;
        gCurTask->main = CODE(Task_EggWreckerFight);
        CreatePreBossCameraPan(gStageCamera.minY - 80, gStageCamera.maxY);
      }
      break;
#ifndef MATCHING
    default:
      TIME(0x08034796, 0x080347A2, 0x080347CDu, IW);
      TIME(0x080347CC, 0x080347D4, 0x080348CDu);
      break;
#endif
  }
  TIME(0x080348CC, 0x080348D8, BACK);
}

/** Task_EggWreckerFight, 0x080348EC: patrols back and forth while oscillating vertically and updating the pendulum
 *  ball angle, transitioning to defeat once hit 4 times. */
void Task_EggWreckerFight(void) {
  struct EggWrecker *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  s16 x, y;
  s16 angle;

  boss->qOffsetX += boss->qSpeedX;
  boss->qOffsetY += boss->qSpeedY;

  boss->swingPhase -= 4;
  boss->swingPhase &= 0x3FF;
  TIME(0x080348EC, 0x08034938, (boss->swingPhase & 0x1FF) == 256 ? 0x0803493B : 0x08034951, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
  if ((boss->swingPhase & 0x1FF) == 256) {
    s->frameFlags ^= 0x400;
    s2->frameFlags ^= 0x400;
    TIME(0x0803493A, 0x0803494E, 0x08034951, IW, IW, IW, IW);
  }

  {
    s16 idx = ((boss->swingPhase + 256) * 2) & 0x3FF;
    s32 bob = (s32)((u16)gSineTable[idx + 256] << 16);
    s32 ty;
    x = (u16)boss->baseX + (boss->qOffsetX >> 8);
    ty = (u16)boss->baseY + (boss->qOffsetY >> 8);
    bob >>= 29;
    y = bob + ty;
  }
  boss->worldX = x;
  boss->worldY = y;

  angle = gSineTable[boss->swingPhase + 256];
  angle >>= 6;
  TIME(0x08034950, 0x080349B2, angle > 255 ? 0x080349B5 : 0x080349B7, IW, ROM, IW, IW, IW, IW, IW, IW, IW, ROM);
  if (angle > 255) {
    angle = 255;
    TIME(0x080349B4, 0x080349B4, 0x080349B7);
  }
  angle += 0x300;
  boss->ballAngle = angle;

  TIME(0x080349B6, 0x080349D6, 0x08034271, IW);
  EggWreckerCheckHit(x, y);
  TIME(0x080349D8, 0x080349E4, boss->hits > 3 ? 0x080349E7 : 0x08034A1D, IW);
  if (boss->hits > 3) {
    TIME(0x080349E6, 0x080349E8, 0x08034B4D);
    EggWreckerStartDefeat();
    TIME(0x080349EA, 0x080349EA, 0x08034B3D);
    TIME(0x08034B3C, 0x08034B48, BACK);
    return;
  }

  EggWreckerSyncMainPos(x, y);
#ifndef MATCHING
  // (before the cockpit's animation goes back to its first, which changes what is asked here)
  TIME(0x08034A1C, 0x08034A42, s2->variant != 0 ? 0x08034A45 : 0x08034A5D, IW, IW, IW, IW, IW, IW, IW, IW);
  if (s2->variant != 0) {
    TIME(0x08034A44, 0x08034A4E, (s2->frameFlags & 0x4000) ? 0x08034A51 : 0x08034A5D, IW);
    if (s2->frameFlags & 0x4000) TIME(0x08034A50, 0x08034A5A, 0x08034A5D, IW, IW);
  }
#endif
  EggWreckerResetCockpitAnim();

  TIME(0x08034A5C, 0x08034A60, 0x080034CD);
  UpdateSpriteAnimation(s);
  TIME(0x08034A62, 0x08034A66, 0x080034CD);
  UpdateSpriteAnimation(s2);

  EggWreckerSyncCockpitPos();
#ifndef MATCHING
  TIME(0x08034A68, 0x08034A86, s2->graphics.anim == 0x2B6 ? 0x08034A89 : 0x08034A8D, IW, IW, IW, IW, IW, IW, IW);
  if (s2->graphics.anim == 0x2B6) TIME(0x08034A88, 0x08034A8A, 0x08034A8D, IW);
#endif

  TIME(0x08034A8C, 0x08034A8E, 0x080343B1);
  EggWreckerDrawAndFlash();

#ifndef MATCHING
  TIME(0x08034A90, 0x08034A98, boss->state == 1 ? 0x08034AED : 0x08034A9B, IW);
  if (boss->state != 1) {
    TIME(0x08034A9A, 0x08034A9C, boss->state > 1 ? 0x08034ABD : 0x08034A9F);
    if (boss->state < 1) TIME(0x08034A9E, 0x08034AA0, 0x08034AC7);
    else {
      TIME(0x08034ABC, 0x08034ABE, boss->state == 2 ? 0x08034B07 : 0x08034AC1);
      if (boss->state != 2) TIME(0x08034AC0, 0x08034AC2, boss->state == 3 ? 0x08034B1F : 0x08034AC5);
      if (boss->state > 3) TIME(0x08034AC4, 0x08034AC4, 0x08034B3D);
    }
  }
#endif
  switch (boss->state) {
    case 0:
      TIME(0x08034AC6, 0x08034AD8, (u16)(boss->swingPhase - 257) <= 511 ? 0x08034ADB : 0x08034B3D, IW);
      if ((u16)(boss->swingPhase - 257) <= 511) {
        boss->qSpeedX = 0;
        boss->state++;
        TIME(0x08034ADA, 0x08034AE0, 0x08034B3B, IW, IW);
        TIME(0x08034B3A, 0x08034B3A, 0x08034B3D, IW);
      }
      break;
    case 1:
      TIME(0x08034AEC, 0x08034AFA, boss->swingPhase <= 512 ? 0x08034AFD : 0x08034B3D, IW);
      if (boss->swingPhase <= 512) {
        boss->qSpeedX = 0xC0;
        boss->state++;
        TIME(0x08034AFC, 0x08034B04, 0x08034B3B, IW, IW);
        TIME(0x08034B3A, 0x08034B3A, 0x08034B3D, IW);
      }
      break;
    case 2:
      TIME(0x08034B06, 0x08034B14, boss->swingPhase <= 256 ? 0x08034B17 : 0x08034B3D, IW);
      if (boss->swingPhase <= 256) {
        boss->qSpeedX = 0;
        boss->state++;
        TIME(0x08034B16, 0x08034B1C, 0x08034B3B, IW, IW);
        TIME(0x08034B3A, 0x08034B3A, 0x08034B3D, IW);
      }
      break;
    case 3:
      TIME(0x08034B1E, 0x08034B28, boss->swingPhase == 0 ? 0x08034B33 : 0x08034B2B, IW);
#ifndef MATCHING
      if (boss->swingPhase != 0) TIME(0x08034B2A, 0x08034B30, boss->swingPhase > 256 ? 0x08034B33 : 0x08034B3D);
#endif
      if (boss->swingPhase == 0 || boss->swingPhase > 256) {
        boss->qSpeedX = -0xC0;
        boss->state = 0;
        TIME(0x08034B32, 0x08034B38, 0x08034B3B, IW);
        TIME(0x08034B3A, 0x08034B3A, 0x08034B3D, IW);
      }
      break;
  }
  TIME(0x08034B3C, 0x08034B48, BACK);
}

/** EggWreckerStartDefeat, 0x08034B4C: awards 1,000 points, clears hit flash, plays the explosion sound, and switches
 *  Egg Wrecker into its defeat sequence. */
void EggWreckerStartDefeat(void) {
  struct EggWrecker *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  u32 prevScore;

  boss->state = 0;
  boss->timer = 60;
  boss->qSpeedX = 0;
  boss->qSpeedY = 0;
  boss->qOffsetY += (gSineTable[(((boss->swingPhase + 256) * 2) & 0x3FF) + 256] >> 13) << 8;
  boss->s2.variant = 2;
  boss->s2.prevVariant = 0xFF;
  m4aSongNumStart(144);

  s->frameFlags &= ~0x180;
  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gDispCnt &= 0x7FFF;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }

  prevScore = gUnknown_03005030;
  gUnknown_03005030 = prevScore + 1000;
  if (Div(gUnknown_03005030, 50000) != Div(prevScore, 50000) && gGameMode == 0) {
#ifndef MATCHING
    // with the bugs fixed the lives stop at 255, where the cartridge's go round to 0 (fixes.js lifeMore)
    extern int sa_fixes_life_more(int lives);
    gUnknown_03005024 = sa_fixes_life_more(gUnknown_03005024);
#else
    gUnknown_03005024++;
#endif
  }

  Task_EggWreckerDefeat();
  gCurTask->main = CODE(Task_EggWreckerDefeat);
}

/** Task_EggWreckerDefeat, 0x08034C70: explodes Egg Wrecker, drops and raises Eggman's ship, flies off to the right,
 *  and unlocks the stage camera bounds. */
void Task_EggWreckerDefeat(void) {
  struct EggWrecker *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  s16 x, y;

  boss->qOffsetX += boss->qSpeedX;
  boss->qOffsetY += boss->qSpeedY;

  x = boss->baseX + (boss->qOffsetX >> 8);
  y = boss->baseY + (boss->qOffsetY >> 8);
  boss->worldX = x;
  boss->worldY = y;

  if ((boss->timer & 7) == 0) {
    EggWreckerSpawnDebris(x, y);
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  EggWreckerSyncMainPos(x, y);
  EggWreckerSyncCockpitPos();

  DisplaySprite(s);
  DisplaySprite(s2);

  switch (boss->state) {
    case 0:
      if (--boss->timer == 0) {
        boss->timer = 90;
        boss->state++;
        VramFree(boss->s2.graphics.dest);
        s2->graphics.dest = VramMalloc(12);
        s2->graphics.anim = 0x2B6;
        s2->variant = 4;
        s2->prevVariant = 0xFF;
        s2->oamFlags = 0x5C0;
      }
      break;
    case 1:
      boss->qSpeedY += 3;
      if (--boss->timer == 0) {
        boss->timer = 30;
        boss->state++;
      }
      break;
    case 2:
      boss->qSpeedY -= 24;
      if (--boss->timer == 0) {
        boss->qSpeedX = 0x200;
        boss->qSpeedY = -0x40;
        boss->timer = 1;
        boss->state++;
        s2->variant = 6;
        s2->prevVariant = 0xFF;
        s->frameFlags |= 0x400;
        s2->frameFlags |= 0x400;
      }
      break;
    case 3:
      if (boss->qOffsetX > 0x13000) {
        gRefCollision = gUnknown_084A6DA4[gCurrentLevel];
        gStageCamera.minY = 0;
        gStageCamera.maxY = gRefCollision->pxHeight;
        gStageCamera.maxX = gRefCollision->pxWidth;
        gUnknown_03005040[1] = 52;
#ifndef MATCHING
        {
          extern void sa_ach_boss_beaten(const char *boss);
          extern void sa_ach_arena_clear(void);
          sa_ach_boss_beaten("egg-wrecker");
          sa_ach_arena_clear();
        }
#endif
        TaskDestroy(gCurTask);
      }
      break;
  }
}

/** EggWreckerSpawnDebris, 0x08034EB0: spawns a flying nut/bolt piece and an explosion puff at Egg Wrecker's position. */
void EggWreckerSpawnDebris(s16 x, s16 y) {
  u32 kind = NEXT_PSEUDO_RANDOM() & 7;
  struct Task *t = CreateNutsAndBoltsTask(0x2000, VramMalloc(gUnknown_080B843C[kind]), gUnknown_080B8424[kind],
                                          gUnknown_080B8434[kind], CODE(TaskDestructor_NutsAndBolts));
  struct NutsAndBolts *nb = TASK_DATA(t);
  u32 rnd;
  s32 angle;

  nb->qUnk30 = x << 8;
  nb->qUnk34 = y << 8;
  nb->s.frameFlags = 0x2000;
  nb->s.oamFlags = 0x5C0;
  nb->qUnk3E = 5;
  nb->qUnk40 = 32;

  rnd = NEXT_PSEUDO_RANDOM();
  angle = rnd & 0x1FF;
  nb->qUnk3A = -((gSineTable[angle] * 3) << 9) >> 14;
  nb->qUnk38 = -((gSineTable[angle + 256] * 3) << 9) >> 14;

  rnd = NEXT_PSEUDO_RANDOM();
  sub_8017540((x + (s32)(rnd & 0x3F) - 32) << 8, (y - ((s32)(rnd & 0x3F0000) >> 16)) << 8);
}

/** EggWreckerCreateParts, 0x08034FE0: spawns the anchor, four chain links, the wrecking ball, and the jet exhaust
 *  child tasks for Egg Wrecker. */
void EggWreckerCreateParts(void) {
  struct EggWrecker *boss = TASK_DATA(gCurTask);
  struct Task *t;
  struct EggWreckerPart *part;
  struct Sprite *s;
  u8 i;

  t = TaskCreate(CODE(Task_EggWreckerAnchor), sizeof(struct EggWreckerPart), 0x2100, 0,
                 CODE(TaskDestructor_EggWreckerPart));
  part = TASK_DATA(t);
  part->worldX = (boss->qOffsetX >> 8) + boss->baseX;
  part->worldY = (boss->qOffsetY >> 8) + boss->baseY;
  part->timer = 64;

  s = &part->s;
  s->graphics.dest = VramMalloc(2);
  s->oamFlags = 0x600;
  s->graphics.size = 0;
  s->graphics.anim = 0x2AB;
  s->variant = 1;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  for (i = 0; i < 4; i++) {
    t = TaskCreate(CODE(Task_EggWreckerChainDeploy), sizeof(struct EggWreckerPart), 0x2100 | i, 0,
                   CODE(TaskDestructor_EggWreckerPart));
    part = TASK_DATA(t);
    part->worldX = (boss->qOffsetX >> 8) + boss->baseX;
    part->worldY = (boss->qOffsetY >> 8) + boss->baseY;
    part->unk34 = 0;
    part->unk36 = 0;
    part->linkIndex = i;
    part->timer = 64;

    s = &part->s;
    s->graphics.dest = VramMalloc(4);
    s->oamFlags = 0x640;
    s->graphics.size = 0;
    s->graphics.anim = 0x2AB;
    s->variant = 2;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x2000;
  }

  t = TaskCreate(CODE(Task_EggWreckerBallDeploy), sizeof(struct EggWreckerPart), 0x2104, 0,
                 CODE(TaskDestructor_EggWreckerPart));
  part = TASK_DATA(t);
  part->worldX = (boss->qOffsetX >> 8) + boss->baseX;
  part->worldY = (boss->qOffsetY >> 8) + boss->baseY;
  part->unk34 = 0;
  part->unk36 = 0;
  part->timer = 64;

  s = &part->s;
  s->graphics.dest = VramMalloc(16);
  s->oamFlags = 0x5C0;
  s->graphics.size = 0;
  s->graphics.anim = 0x2AD;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant |= 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  t = TaskCreate(CODE(Task_EggWreckerJet), sizeof(struct EggWreckerPart), 0x2105, 0,
                 CODE(TaskDestructor_EggWreckerPart));
  part = TASK_DATA(t);
  part->worldX = (boss->qOffsetX >> 8) + boss->baseX;
  part->worldY = (boss->qOffsetY >> 8) + boss->baseY;
  part->timer = 64;

  s = &part->s;
  s->graphics.dest = VramMalloc(4);
  s->oamFlags = 0x600;
  s->graphics.size = 0;
  s->graphics.anim = 0x2AB;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant |= 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;
}

/** Task_EggWreckerAnchor, 0x08035290: lowers the chain anchor under Egg Wrecker's ship and explodes it on defeat. */
void Task_EggWreckerAnchor(void) {
  s16 dy = 0;
  struct EggWreckerPart *part = TASK_DATA(gCurTask);
  struct EggWrecker *boss = TASK_DATA(TASK_AT(gCurTask->parent));
  struct Sprite *s = &part->s;
  s16 x, y;

  if (part->timer != 0) {
    part->timer--;
    dy = (part->timer << 8) >> 11;
  }

  part->worldX = boss->worldX;
  part->worldY = boss->worldY;
  x = part->worldX;
  y = part->worldY - dy;

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  if (boss->hits > 3) {
    sub_8017540(x << 8, (y + 20) << 8);
    TaskDestroy(gCurTask);
  }
}

/** Task_EggWreckerChainDeploy, 0x08035324: extends each of the four chain links downward over 64 frames before
 *  switching to the pendulum swing task. */
void Task_EggWreckerChainDeploy(void) {
  struct EggWreckerPart *part = TASK_DATA(gCurTask);
  struct EggWrecker *boss = TASK_DATA(TASK_AT(gCurTask->parent));
  struct Sprite *s = &part->s;
  s16 dy;
  s16 y;

  if (--part->timer != 0) {
    s32 base = part->linkIndex * 14;
    s32 len = base + 21;
    dy = base - ((((part->timer << 8) >> 6) * len) >> 8) + 35;
  } else {
    dy = part->linkIndex * 14 + 35;
    part->timer = part->linkIndex * 8 + 8;
    gCurTask->main = CODE(Task_EggWreckerChainSwing);
  }

  part->worldX = boss->worldX;
  part->worldY = boss->worldY;
  y = part->worldY + dy;

  s->x = part->worldX - gStageCamera.x;
  s->y = y - gStageCamera.y;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_EggWreckerChainSwing, 0x080353DC: positions a chain link along the swinging pendulum angle and destroys it
 *  in sequence when Egg Wrecker is defeated. */
void Task_EggWreckerChainSwing(void) {
  struct EggWreckerPart *part = TASK_DATA(gCurTask);
  struct EggWrecker *boss = TASK_DATA(TASK_AT(gCurTask->parent));
  s16 radius = part->linkIndex * 14 + 13;
  s32 ox = (gSineTable[boss->ballAngle + 256] * radius) << 2;
  s32 oy = (gSineTable[boss->ballAngle & 0x1FF] * radius) << 2;
  s16 x, y;

  part->worldX = boss->worldX;
  part->worldY = boss->worldY;
  x = (ox >> 16) + part->worldX;
  y = (oy >> 16) + 22 + part->worldY;

  part->s.x = x - gStageCamera.x;
  part->s.y = y - gStageCamera.y;
  UpdateSpriteAnimation(&part->s);
  DisplaySprite(&part->s);

  if (boss->hits > 3) {
    if (--part->timer == 0) {
      sub_8017540(x << 8, y << 8);
      TaskDestroy(gCurTask);
    }
  }
}

/** Task_EggWreckerBallDeploy, 0x080354C4: lowers the spiked wrecking ball over 64 frames before switching to the
 *  swinging hazard task. */
void Task_EggWreckerBallDeploy(void) {
  struct EggWreckerPart *part = TASK_DATA(gCurTask);
  struct EggWrecker *boss = TASK_DATA(TASK_AT(gCurTask->parent));
  struct Sprite *s = &part->s;
  s16 dy;
  s16 y;

  if (--part->timer != 0) {
    dy = 99 - ((((part->timer << 8) >> 6) * 93) >> 8);
  } else {
    dy = 99;
    part->timer = 60;
    gCurTask->main = CODE(Task_EggWreckerBallSwing);
  }

  part->worldX = boss->worldX;
  part->worldY = boss->worldY;
  y = part->worldY + dy;

  s->x = part->worldX - gStageCamera.x;
  s->y = y - gStageCamera.y;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_EggWreckerBallSwing, 0x08035558: swings the wrecking ball at radius 77, damages colliding players, and plays
 *  random explosions for 60 frames when Egg Wrecker is defeated. */
void Task_EggWreckerBallSwing(void) {
  struct EggWreckerPart *part = TASK_DATA(gCurTask);
  struct EggWrecker *boss = TASK_DATA(TASK_AT(gCurTask->parent));
  struct Sprite *s = &part->s;
  s32 radius = 77;
  s32 ox = gSineTable[boss->ballAngle + 256] * radius;
  s32 oy = gSineTable[boss->ballAngle & 0x1FF] * radius;
  s16 x, y;

  part->worldX = boss->worldX;
  part->worldY = boss->worldY;
  x = (ox >> 14) + part->worldX;
  y = part->worldY + ((oy >> 14) + 22);

  if (boss->hits <= 3) {
    struct Sprite *hitSpr = &((struct EggWreckerPart *)TASK_DATA(gCurTask))->s;
    u32 res1 = sub_800BF10(hitSpr, x, y, &gStagePlayer);
    u32 res2 = 0;
    if ((s8)gUnknown_03005088 == 2) {
      res2 = sub_800BF10(hitSpr, x, y, &gStagePartner);
    }
    if (res1 == HIT_PLAYER || res2 == HIT_PLAYER) {
      struct EggWrecker *parent = TASK_DATA(TASK_AT(gCurTask->parent));
      parent->s2.variant = 1;
      parent->s2.prevVariant = 0xFF;
      parent->s2.frameFlags &= ~0x4000;
    }
  }

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  if (boss->hits > 3) {
    if ((part->timer & 7) == 0) {
      u32 rnd = NEXT_PSEUDO_RANDOM();
      sub_8017540((x + (s32)(rnd & 0x1F) - 15) << 8, (y + ((s32)(rnd & 0x1F0000) >> 16) - 15) << 8);
    }
    if (--part->timer == 0) {
      TaskDestroy(gCurTask);
    }
  }
}

/** Task_EggWreckerJet, 0x08035738: displays the thruster flame behind Egg Wrecker whenever the ship is moving
 *  horizontally. */
void Task_EggWreckerJet(void) {
  struct EggWreckerPart *part = TASK_DATA(gCurTask);
  struct EggWrecker *boss = TASK_DATA(TASK_AT(gCurTask->parent));
  struct Sprite *s = &part->s;

  if (boss->unk8C != 0 && boss->qSpeedX != 0) {
    if (boss->qOffsetX > 0x12C00) {
      TaskDestroy(gCurTask);
      return;
    }

    s->frameFlags &= ~0x400;
    s->frameFlags |= boss->s.frameFlags & 0x400;
    s->x = boss->worldX - gStageCamera.x;
    s->y = boss->worldY - gStageCamera.y;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** TaskDestructor_EggWrecker, 0x080357CC: frees Egg Wrecker's ship and cockpit VRAM tiles. */
void TaskDestructor_EggWrecker(struct Task *t) {
  struct EggWrecker *boss = TASK_DATA(t);
  VramFree(boss->s.graphics.dest);
  VramFree(boss->s2.graphics.dest);
}

/** TaskDestructor_EggWreckerPart, 0x080357E8: frees an Egg Wrecker child part's VRAM tiles. */
void TaskDestructor_EggWreckerPart(struct Task *t) {
  struct EggWreckerPart *part = TASK_DATA(t);
  VramFree(part->s.graphics.dest);
}
