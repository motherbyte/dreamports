// Egg Drillster: X Zone's second boss, its drill car, four bouncing wheels, detachable drill projectile, and defeat.
#include "core.h"
#include "boss_collision.h"
#include "bosses.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "egg_drillster.h"

void VramFree(void *addr);
s32 Div(s32 num, s32 denom);
void m4aSongNumStart(u16 n);
s32 sa2__sub_801F100(s32 y, s32 x, u32 layer, s32 step, s32 (*func)(s32, s32, u32));
s32 sa2__sub_801EC3C(s32 y, s32 x, u32 layer);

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

struct EggDrillster {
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
  /* 0x88 */ s16 unk88;
  /* 0x8A */ s16 unk8A;
  /* 0x8C */ u8 unk8C;
  /* 0x8D */ u8 state;
};

struct EggDrillsterPart {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u16 timer;
  /* 0x32 */ u16 pad32;
  /* 0x34 */ s32 qOffsetX;
  /* 0x38 */ s32 qOffsetY;
  /* 0x3C */ s16 qSpeedX;
  /* 0x3E */ s16 qSpeedY;
  /* 0x40 */ s16 baseX;
  /* 0x42 */ s16 baseY;
  /* 0x44 */ u8 partIndex;
};

/** EggDrillsterCheckHit, 0x0803593C: clears hit-flash blending and tests player collision against Egg Drillster. */
void EggDrillsterCheckHit(s16 x, s16 y) {
  struct EggDrillster *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;

  s->frameFlags &= ~0x180;
  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gDispCnt &= 0x7FFF;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }

  if (boss->invulnTimer == 0) {
    u32 res1 = Coll_Player_Boss(s, x, y, &gStagePlayer);
    u32 res2 = 0;
    struct Sprite *s2;
    if ((s8)gUnknown_03005088 == 2) {
      res2 = Coll_Player_Boss(s, x, y, &gStagePartner);
    }

    s2 = &boss->s2;
    if (res1 == HIT_ENEMY || res2 == HIT_ENEMY) {
      boss->hits++;
      boss->invulnTimer = 32;
      boss->s2.variant = 2;
      boss->s2.prevVariant = 0xFF;
      s2->frameFlags &= ~0x4000;
      m4aSongNumStart(143);
    } else if (res1 == HIT_PLAYER || res2 == HIT_PLAYER) {
      boss->s2.variant = 1;
      boss->s2.prevVariant = 0xFF;
      s2->frameFlags &= ~0x4000;
    }
  }
}

/** EggDrillsterDrawAndFlash, 0x08035A7C: ticks invulnerability flash and displays Egg Drillster's car and cockpit. */
void EggDrillsterDrawAndFlash(void) {
  struct EggDrillster *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;

  if (boss->invulnTimer != 0) {
    boss->invulnTimer--;
    if (boss->invulnTimer > 16 && (boss->invulnTimer & 2) == 0 && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
      s->frameFlags |= 0x100;
      gDispCnt |= 0x8000;
      gWinRegs[5] = 0x3F1F;
      gBldRegs.bldCnt = 0xBF;
      gBldRegs.bldY = 0x10;
    }
  }

  DisplaySprite(s);
  DisplaySprite(s2);
}

/** CreateEntity_EggDrillster, 0x08035B14: spawns Egg Drillster's task when active in single-player mode and sets up
 *  its car and cockpit sprites. */
void CreateEntity_EggDrillster(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct EggDrillster *boss;
  struct Sprite *s;

  if (gUnknown_03005148 != 0) {
    return;
  }

  if (gGameMode > 1) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  t = TaskCreate(CODE(Task_EggDrillsterWaitCamera), sizeof(struct EggDrillster), 0x2000, 0,
                 CODE(TaskDestructor_EggDrillster));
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
  boss->qOffsetX = 0xC020;
  boss->qOffsetY = -0x2800;
  boss->qSpeedX = 0;
  boss->qSpeedY = 0;
  boss->unk88 = 0;
  boss->unk8A = 0;
  boss->baseX = TO_WORLD_POS(me->x, regionX);
  boss->baseY = TO_WORLD_POS(me->y, regionY);

  s = &boss->s;
  s->x = boss->baseX;
  s->y = boss->baseY;
  s->graphics.dest = VramMalloc(54);
  s->oamFlags = 0x580;
  s->graphics.size = 0;
  s->graphics.anim = 0x2AA;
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
  s->graphics.anim = 0x2A8;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;
}

/** Task_EggDrillsterWaitCamera, 0x08035CE8: locks the arena camera bounds and spawns Egg Drillster's drill and wheels
 *  before beginning its entrance drive. */
void Task_EggDrillsterWaitCamera(void) {
  struct EggDrillster *boss = TASK_DATA(gCurTask);

  switch (boss->state) {
    case 0:
      if (boss->baseX - 120 <= gStageCamera.x) {
        gStageCamera.minX = boss->baseX - 152;
        gStageCamera.maxX = boss->baseX + 152;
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
      if (boss->baseY - 224 <= gStageCamera.y) {
        CreatePreBossCameraPan(boss->baseY - 160, boss->baseY);
        boss->state = 2;
      }
      break;
  }

  if (boss->state == 2) {
    boss->state = 0;
    boss->qSpeedX = -0x180;
    EggDrillsterCreateParts();
    gCurTask->main = CODE(Task_EggDrillsterIntro);
    gUnknown_03005040[1] = 21;
  }
}

static inline void EggDrillsterSyncMainPos(s16 x, s16 y) {
  struct EggDrillster *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;
}

static inline void EggDrillsterResetCockpitAnim(void) {
  struct EggDrillster *boss = TASK_DATA(gCurTask);
  struct Sprite *s2 = &boss->s2;
  if (s2->variant != 0 && (s2->frameFlags & 0x4000)) {
    s2->variant = 0;
    s2->prevVariant = 0xFF;
  }
}

static inline void EggDrillsterSyncCockpitPos(void) {
  struct EggDrillster *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  s2->x = s->x;
  s2->y = s->y;
}

/** Task_EggDrillsterIntro, 0x08035DA4: drives Egg Drillster into the center of the arena, laughs, and starts the
 *  fight patrol. */
void Task_EggDrillsterIntro(void) {
  struct EggDrillster *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  s16 x, y;

  boss->qOffsetX += boss->qSpeedX;
  boss->qOffsetY += boss->qSpeedY;

  x = (boss->qOffsetX >> 8) + boss->baseX;
  y = (boss->qOffsetY >> 8) + boss->baseY;
  boss->worldX = x;
  boss->worldY = y;

  EggDrillsterSyncMainPos(x, y);

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  EggDrillsterSyncCockpitPos();

  EggDrillsterDrawAndFlash();

  switch (boss->state) {
    case 0:
      if (boss->qOffsetX <= 0) {
        boss->qOffsetX = 0;
        boss->qSpeedX = 0;
        boss->qSpeedY = 0;
        boss->timer = 15;
        boss->state++;
      }
      break;
    case 1:
      if (--boss->timer == 0) {
        boss->s2.variant = 1;
        boss->s2.prevVariant = 0xFF;
        boss->state++;
      }
      break;
    case 2:
      if (s2->frameFlags & 0x4000) {
        boss->s2.variant = 0;
        boss->s2.prevVariant = 0xFF;
        boss->timer = 15;
        boss->state++;
      }
      break;
    case 3:
      if (--boss->timer == 0) {
        boss->qSpeedX = -0x200;
        boss->unk8C = 0xFF;
        boss->state = 0;
        gCurTask->main = CODE(Task_EggDrillsterFight);
      }
      break;
  }
}

/** Task_EggDrillsterFight, 0x08035F40: drives back and forth across the arena turning at each side, switching to
 *  defeat after 4 hits. */
void Task_EggDrillsterFight(void) {
  struct EggDrillster *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  s16 x, y;

  boss->qOffsetX += boss->qSpeedX;
  boss->qOffsetY += boss->qSpeedY;

  x = (boss->qOffsetX >> 8) + boss->baseX;
  y = (boss->qOffsetY >> 8) + boss->baseY;
  boss->worldX = x;
  boss->worldY = y;

  EggDrillsterCheckHit(x, y);
  if (boss->hits > 3) {
    EggDrillsterStartDefeat();
    return;
  }

  {
    struct Sprite *spr = &((struct EggDrillster *)TASK_DATA(gCurTask))->s;
    struct Sprite *spr2;
    spr->x = x - gStageCamera.x;
    spr->y = y - gStageCamera.y;
    spr2 = &((struct EggDrillster *)TASK_DATA(gCurTask))->s2;
    if (spr2->variant != 0 && (spr2->frameFlags & 0x4000)) {
      spr2->variant = 0;
      spr2->prevVariant = 0xFF;
    }
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  {
    struct Sprite *spr = &((struct EggDrillster *)TASK_DATA(gCurTask))->s;
    struct Sprite *spr2 = &((struct EggDrillster *)TASK_DATA(gCurTask))->s2;
    spr2->x = spr->x;
    spr2->y = spr->y;
  }

  EggDrillsterDrawAndFlash();

  switch (boss->state) {
    case 0:
      if (boss->qOffsetX <= -0xC000) {
        boss->qSpeedX = 0;
        boss->timer = 30;
        boss->state++;
      }
      break;
    case 1:
      if (--boss->timer == 0) {
        boss->qSpeedX = 0x200;
        s->frameFlags |= 0x400;
        s2->frameFlags |= 0x400;
        boss->state++;
      }
      break;
    case 2:
      if (boss->qOffsetX > 0xBFFF) {
        boss->qSpeedX = 0;
        boss->timer = 30;
        boss->state++;
      }
      break;
    case 3:
      if (--boss->timer == 0) {
        boss->qSpeedX = -0x200;
        s->frameFlags &= ~0x400;
        s2->frameFlags &= ~0x400;
        boss->state = 0;
      }
      break;
  }
}

/** EggDrillsterStartDefeat, 0x08036120: awards 1,000 points, locks camera to current screen, plays the explosion
 *  sound, and begins the defeat sequence. */
void EggDrillsterStartDefeat(void) {
  struct EggDrillster *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  u32 prevScore;

  boss->state = 0;
  boss->qSpeedX = 0;
  boss->qSpeedY = 0;
  boss->s2.variant = 2;
  boss->s2.prevVariant = 0xFF;
  gStageCamera.minX = gStageCamera.x;
  gStageCamera.maxX = gStageCamera.x + 240;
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

  Task_EggDrillsterDefeat();
  gCurTask->main = CODE(Task_EggDrillsterDefeat);
}

/** Task_EggDrillsterDefeat, 0x0803620C: drops the wrecked car to the ground, spawns the post-boss Eggmobile and four
 *  explosions, and unlocks the camera after the timer expires. */
void Task_EggDrillsterDefeat(void) {
  struct EggDrillster *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  s16 x, y;

  if (boss->state <= 1) {
    if (boss->state == 0) {
      boss->qSpeedY += 16;
    }

    boss->qOffsetX += boss->qSpeedX;
    boss->qOffsetY += boss->qSpeedY;

    x = (boss->qOffsetX >> 8) + boss->baseX;
    y = (boss->qOffsetY >> 8) + boss->baseY;
    boss->worldX = x;
    boss->worldY = y;

    if ((boss->timer & 7) == 0) {
      EggDrillsterSpawnDebris(x, y);
    }

    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);

    EggDrillsterSyncMainPos(x, y);
    EggDrillsterSyncCockpitPos();

    DisplaySprite(s);
    DisplaySprite(s2);
  }

  switch (boss->state) {
    case 0: {
      s32 dist;
      boss->timer--;
      dist = sa2__sub_801F100(y + 20, x, 1, 8, CODE(sa2__sub_801EC3C));
      if (dist < 0) {
        boss->qOffsetY += dist << 8;
        boss->qSpeedY = 0;
        boss->timer = 240;
        boss->state++;
      }
      break;
    }
    case 1:
      if (--boss->timer == 0) {
        CreatePostBossEggMobile(x, y);
        gUnknown_03005040[1] = 53;
#ifndef MATCHING
        {
          extern void sa_ach_boss_beaten(const char *boss);
          sa_ach_boss_beaten("egg-drillster");
        }
#endif
        sub_8017540((x + 16) << 8, (y - 16) << 8);
        sub_8017540((x - 16) << 8, (y - 16) << 8);
        sub_8017540((x + 20) << 8, (y + 16) << 8);
        sub_8017540((x - 20) << 8, (y + 16) << 8);
        boss->timer = 240;
        boss->state++;
      }
      break;
    case 2:
      if (--boss->timer == 0) {
        gRefCollision = gUnknown_084A6DA4[gCurrentLevel];
        gStageCamera.minY = 0;
        gStageCamera.maxY = gRefCollision->pxHeight;
        gStageCamera.maxX = gRefCollision->pxWidth;
#ifndef MATCHING
        {
          extern void sa_ach_arena_clear(void);
          sa_ach_arena_clear();
        }
#endif
        TaskDestroy(gCurTask);
      }
      break;
  }
}

/** EggDrillsterSpawnDebris, 0x08036448: spawns a flying nut/bolt piece and an explosion puff at Egg Drillster's pos. */
void EggDrillsterSpawnDebris(s16 x, s16 y) {
  u32 kind = NEXT_PSEUDO_RANDOM() & 7;
  struct Task *t = CreateNutsAndBoltsTask(0x2000, VramMalloc(gUnknown_080B843C[kind]), gUnknown_080B8424[kind],
                                          gUnknown_080B8434[kind], CODE(TaskDestructor_NutsAndBolts));
  struct NutsAndBolts *nb = TASK_DATA(t);
  u32 rnd;
  s32 angle;

  nb->qUnk30 = x << 8;
  nb->qUnk34 = (y + 16) << 8;
  nb->s.frameFlags = 0x2000;
  nb->s.oamFlags = 0x5C0;
  nb->qUnk3E = 5;
  nb->qUnk40 = 32;

  rnd = NEXT_PSEUDO_RANDOM();
  angle = rnd & 0x1FF;
  nb->qUnk3A = -((gSineTable[angle] * 3) << 9) >> 14;
  nb->qUnk38 = -((gSineTable[angle + 256] * 3) << 9) >> 14;

  rnd = NEXT_PSEUDO_RANDOM();
  sub_8017540((x + (s32)(rnd & 0x3F) - 32) << 8, (y - (((s32)(rnd & 0x3F0000) >> 16) - 32)) << 8);
}

/** EggDrillsterCreateParts, 0x0803657C: spawns the front drill task and the four wheel tasks for Egg Drillster. */
void EggDrillsterCreateParts(void) {
  struct EggDrillster *boss = TASK_DATA(gCurTask);
  struct Task *t;
  struct EggDrillsterPart *part;
  struct Sprite *s;
  u8 i;

  t = TaskCreate(CODE(Task_EggDrillsterDrill), sizeof(struct EggDrillsterPart), 0x2100, 0,
                 CODE(TaskDestructor_EggDrillsterPart));
  part = TASK_DATA(t);
  part->baseX = (boss->qOffsetX >> 8) + boss->baseX;
  part->baseY = (boss->qOffsetY >> 8) + boss->baseY;
  part->timer = 60;

  s = &part->s;
  s->graphics.dest = VramMalloc(16);
  s->oamFlags = 0x500;
  s->graphics.size = 0;
  s->graphics.anim = 0x2A7;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  for (i = 0; i < 4; i++) {
    t = TaskCreate(CODE(Task_EggDrillsterWheel), sizeof(struct EggDrillsterPart), 0x2100 | i, 0,
                   CODE(TaskDestructor_EggDrillsterPart));
    part = TASK_DATA(t);
    part->baseX = (boss->qOffsetX >> 8) + boss->baseX;
    part->baseY = (boss->qOffsetY >> 8) + boss->baseY;
    part->qOffsetX = 0;
    part->qOffsetY = 0;
    part->partIndex = i;

    s = &part->s;
    s->graphics.dest = VramMalloc(16);
    if (i & 1) {
      s->oamFlags = 0x5C0;
    } else {
      s->oamFlags = 0x4C0;
    }
    s->graphics.size = 0;
    s->graphics.anim = 0x2A9;
    s->variant = i;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x2000;
  }
}

/** Task_EggDrillsterWheel, 0x0803670C: mirrors Egg Drillster's facing and position for each wheel, detaching into a
 *  bouncing task when Egg Drillster is beaten. */
void Task_EggDrillsterWheel(void) {
  struct EggDrillsterPart *part = TASK_DATA(gCurTask);
  struct EggDrillster *boss = TASK_DATA(TASK_AT(gCurTask->parent));
  struct Sprite *s = &part->s;

  s->frameFlags &= ~0x580;
  s->frameFlags |= boss->s.frameFlags & 0x580;

  s->x = boss->worldX - gStageCamera.x;
  s->y = boss->worldY - gStageCamera.y;

  if (boss->qSpeedX != 0) {
    UpdateSpriteAnimation(s);
  }
  DisplaySprite(s);

  if (boss->hits > 3) {
    part->baseX = boss->worldX;
    part->baseY = boss->worldY;
    part->qOffsetX = 0;
    part->qOffsetY = 0;
    part->qSpeedX = 0;
    part->qSpeedY = 0;
    gCurTask->main = CODE(Task_EggDrillsterWheelBounce);
  }
}

/** Task_EggDrillsterWheelBounce, 0x080367E0: bounces a detached wheel away across the ground after Egg Drillster hits
 *  the floor, destroying it once off-screen. */
void Task_EggDrillsterWheelBounce(void) {
  struct EggDrillsterPart *part = TASK_DATA(gCurTask);
  struct EggDrillster *boss = TASK_DATA(TASK_AT(gCurTask->parent));
  struct Sprite *s = &part->s;
  s16 x, y;

  if (boss->state != 0) {
    s32 dist;

    if (part->qSpeedX == 0) {
      part->qSpeedY = -0x100;
      switch (part->partIndex) {
        case 0:
          part->qSpeedX = -0xC0;
          part->qSpeedY = -0x1B0;
          break;
        case 1:
          part->qSpeedX = -0x100;
          part->qSpeedY = -0x180;
          break;
        case 2:
          part->qSpeedX = 0x100;
          part->qSpeedY = -0x190;
          break;
        case 3:
          part->qSpeedX = 0xE0;
          part->qSpeedY = -0x1A0;
          break;
      }
      if (boss->s.frameFlags & 0x400) {
        part->qSpeedX = -part->qSpeedX;
      }
    }

    part->qSpeedY += 24;
    part->qOffsetX += part->qSpeedX;
    part->qOffsetY += part->qSpeedY;

    x = (part->qOffsetX >> 8) + part->baseX;
    y = (part->qOffsetY >> 8) + part->baseY;

    dist = sa2__sub_801F100(y + 30, x, 1, 8, CODE(sa2__sub_801EC3C));
    if (dist < 0) {
      part->qOffsetY += dist << 8;
      part->qSpeedY = -part->qSpeedY + 4;
      if (x < gStageCamera.x - 32 || x > gStageCamera.x + 272) {
        TaskDestroy(gCurTask);
        return;
      }
    }
  } else {
    x = part->baseX;
    y = part->baseY;
  }

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

static inline void EggDrillsterPartCheckHit(s16 x, s16 y) {
  struct Sprite *hitSpr = &((struct EggDrillsterPart *)TASK_DATA(gCurTask))->s;
  u32 res1 = sub_800BF10(hitSpr, x, y, &gStagePlayer);
  u32 res2;
  if ((s8)gUnknown_03005088 == 2) {
    res2 = sub_800BF10(hitSpr, x, y, &gStagePartner);
  } else {
    res2 = 0;
  }
  if (res1 == HIT_PLAYER || res2 == HIT_PLAYER) {
    struct EggDrillster *parent = TASK_DATA(TASK_AT(gCurTask->parent));
    struct Sprite *ps = &parent->s2;
    parent->s2.variant = 1;
    ps->frameFlags &= ~0x4000;
    parent->s2.prevVariant = 0xFF;
  }
}

/** Task_EggDrillsterDrill, 0x08036964: attaches the drill nose to Egg Drillster, damages players on contact, and
 *  launches the drill forward once Egg Drillster has taken 3 hits. */
void Task_EggDrillsterDrill(void) {
  struct EggDrillsterPart *part;
  struct EggDrillster *boss;
  struct Sprite *s;
  s16 x, y;
  bool32 launch = FALSE;

  part = TASK_DATA(gCurTask);
  boss = TASK_DATA(TASK_AT(gCurTask->parent));
  s = &part->s;

  s->frameFlags &= ~0x580;
  s->frameFlags |= boss->s.frameFlags & 0x580;

  x = boss->worldX;
  y = boss->worldY;
  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;

  if (boss->unk8C != 0 && boss->hits <= 3) {
    EggDrillsterPartCheckHit(x, y);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  if (boss->hits > 2) {
    if (part->timer != 0) {
      part->timer--;
    } else if (s->frameFlags & 0x400) {
      if (x + 16 < (gStagePlayer.x >> 8)) {
        launch = TRUE;
      }
    } else {
      if (x - 16 > (gStagePlayer.x >> 8)) {
        launch = TRUE;
      }
    }

    if (boss->hits > 3) {
      launch = TRUE;
    }

    if (launch) {
      part->qOffsetX = boss->qOffsetX;
      part->qOffsetY = boss->qOffsetY;
      part->baseX = boss->baseX;
      part->baseY = boss->baseY;
      part->qSpeedY = 0;
      if (s->frameFlags & 0x400) {
        part->qSpeedX = 0x300;
      } else {
        part->qSpeedX = -0x300;
      }
      gCurTask->main = CODE(Task_EggDrillsterDrillLaunch);
    }
  }
}

/** Task_EggDrillsterDrillLaunch, 0x08036B64: flies the launched drill across the arena until out of range, hurting
 *  colliding players while Egg Drillster is still alive. */
void Task_EggDrillsterDrillLaunch(void) {
  struct EggDrillsterPart *part = TASK_DATA(gCurTask);
  struct EggDrillster *boss = TASK_DATA(TASK_AT(gCurTask->parent));
  struct Sprite *s = &part->s;
  s16 x, y;

  part->qOffsetX += part->qSpeedX;
  part->qOffsetY += part->qSpeedY;

  x = (part->qOffsetX >> 8) + part->baseX;
  y = (part->qOffsetY >> 8) + part->baseY;

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;

  if (boss->hits <= 3) {
    EggDrillsterPartCheckHit(x, y);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  if ((u32)(part->qOffsetX + 0xC000) > 0x18000) {
    TaskDestroy(gCurTask);
  }
}

/** TaskDestructor_EggDrillster, 0x08036C94: frees Egg Drillster's car and cockpit VRAM tiles. */
void TaskDestructor_EggDrillster(struct Task *t) {
  struct EggDrillster *boss = TASK_DATA(t);
  VramFree(boss->s.graphics.dest);
  VramFree(boss->s2.graphics.dest);
}

/** TaskDestructor_EggDrillsterPart, 0x08036CB0: frees an Egg Drillster child part's VRAM tiles. */
void TaskDestructor_EggDrillsterPart(struct Task *t) {
  struct EggDrillsterPart *part = TASK_DATA(t);
  VramFree(part->s.graphics.dest);
}
