// Egg Snake, Cosmic Angel Zone's boss: the swinging saucer, its bottom turret and projectiles, and the nine-segment
// bending bridge underneath it.
#include "egg_snake.h"
#include "bosses.h"
#include "bosses_shared.h"
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"

#define MOVESTATE_IN_AIR 0x02
#define MOVESTATE_STOOD_ON_OBJ 0x08
#define MOVESTATE_DEAD 0x80
#define HIT_ENEMY 1
#define HIT_PLAYER 2
#define SPRITE_FLAG_OBJ_WINDOW 0x100
#define SPRITE_FLAG_OBJ_MODE_MASK 0x180
#define SPRITE_FLAG_X_FLIP 0x400
#define SPRITE_FLAG_Y_FLIP 0x800
#define SPRITE_FLAG_ANIM_DONE 0x4000
#define DISPCNT_OBJWIN_ON 0x8000
#define WINOUT_FLASH 0x3F1F
#define BLDCNT_FLASH 0xBF
#define BLDY_FLASH 0x10
#define SE_BOSS_HIT 143
#define SE_EXPLOSION 144
#define SCORE_PER_LIFE 50000
#define BOSS_SCORE 1000
#define BRIDGE_SEGMENTS 9
#define MOVESTATE_IGNORE_INPUT 0x200000
#define KEY_RIGHT 16
#define KEY_LEFT 32
#define SCREEN_LEFT_BEHIND 360.0f

#define PseudoRandom32() (gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F)
#define TASK_PARENT(t) TASK_AT((t)->parent)

void Task_EggSnakeEscape(void);
void TaskDestructor_EggSnake(struct Task *t);
void TaskDestructor_EggSnakeBridge(struct Task *t);

extern u8 gGameMode;
extern const s16 gSineTable[];
extern const u16 gEggXDebrisAnims[8];
extern const u8 gEggXDebrisVariants[8];
extern const u8 gEggXDebrisTiles[8];
extern const u16 gEggSnakeSwingTargets[8];
extern const u16 gEggSnakeTurretDelays[8];
extern const u16 gEggSnakeWaitTimes[4];
extern struct OamData *iwram_end;

struct EggSnakeBridgePlayer {
  /* 0x00 */ s32 x;
  /* 0x04 */ s32 y;
  /* 0x08 */ s16 speedAirX;
  /* 0x0A */ s16 speedAirY;
  /* 0x0C */ u32 moveState;
};

extern struct EggSnakeBridgePlayer gUnknown_03005860;
extern s16 gUnknown_03005870[BRIDGE_SEGMENTS];
extern s16 gUnknown_03005890[BRIDGE_SEGMENTS];

void VramFree(void *addr);
u32 CreateStageResults(u32 ringCount, u32 courseTime);
struct OamData *OamMalloc(u8 order);
void m4aSongNumStart(u16 n);
s32 Div(s32 num, s32 denom);
s32 __divsi3(s32 num, s32 denom);
s16 sa2__sub_8004418(s16 x, s16 y);
s32 sa2__sub_801F100(s32 y, s32 x, u32 layer, s32 step, s32 (*func)(s32, s32, u32));
s32 sa2__sub_801EC3C(s32 y, s32 x, u32 layer);
u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);

struct EggSnake {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct PlayerSprite2 s;
  /* 0x44 */ struct Sprite s2;
  /* 0x74 */ struct Task *bridge;
  /* 0x78 */ s32 qOffsetX;
  /* 0x7C */ s32 qOffsetY;
  /* 0x80 */ s32 qSpeedX;
  /* 0x84 */ s32 qSpeedY;
  /* 0x88 */ u8 pad88[8];
  /* 0x90 */ s16 bobX;
  /* 0x92 */ s16 bobY;
  /* 0x94 */ s16 worldX;
  /* 0x96 */ s16 worldY;
  /* 0x98 */ u16 timer;
  /* 0x9A */ s8 hits;
  /* 0x9B */ s8 prevHits;
  /* 0x9C */ s8 invulnTimer;
  /* 0x9D */ u8 pad9D;
  /* 0x9E */ s16 fallSpeed;
  /* 0xA0 */ s16 swingPhase;
  /* 0xA2 */ s16 turretAngle;
  /* 0xA4 */ s16 turretSpeed;
  /* 0xA6 */ s16 turretTarget;
  /* 0xA8 */ u8 turretActive;
  /* 0xA9 */ u8 state;
  /* 0xAA */ u8 cockpitLock;
  /* 0xAB */ u8 padAB;
};

struct EggSnakeTurret {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct Sprite s2;
  /* 0x60 */ u16 timer;
  /* 0x62 */ u16 shots;
  /* 0x64 */ s32 qOffsetX;
  /* 0x68 */ s32 qOffsetY;
  /* 0x6C */ s16 speedX;
  /* 0x6E */ s16 speedY;
  /* 0x70 */ s16 baseX;
  /* 0x72 */ s16 baseY;
};

struct EggSnakeBridge {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct Task *segments[BRIDGE_SEGMENTS];
  /* 0x54 */ u8 state;
  /* 0x55 */ u8 activeSeg;
  /* 0x56 */ u8 playerSeg;
  /* 0x57 */ u8 bounced;
  /* 0x58 */ u8 destroyed;
  /* 0x5A */ s16 maxSag;
  /* 0x5C */ s16 sagSpeed;
  /* 0x5E */ u16 frame;
};

struct EggSnakeDebrisTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  /* 0x0A */ u16 padA;
};

struct EggSnakeDebrisPart {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct EggSnakeDebrisTransform transform;
  /* 0x3C */ s16 worldX;
  /* 0x3E */ s16 worldY;
  /* 0x40 */ u16 timer;
  /* 0x42 */ s16 turnSpeed;
  /* 0x44 */ s16 speedX;
  /* 0x46 */ s16 speedY;
  /* 0x48 */ s16 shrink;
};

struct EggSnakeBridgeSegment {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s16 baseX;
  /* 0x32 */ s16 baseY;
  /* 0x34 */ u32 pad34;
  /* 0x38 */ s32 qOffsetX;
  /* 0x3C */ s32 qOffsetY;
  /* 0x40 */ s32 qSpeedX;
  /* 0x44 */ s32 qSpeedY;
  /* 0x48 */ u16 unk48;
  /* 0x4A */ u8 pad4A[8];
  /* 0x52 */ u8 index;
  /* 0x53 */ u8 pad53;
};

static inline void EggSnakeSyncMainPos(s16 x, s16 y) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;
}

static inline void EggSnakeSyncCockpitPos(void) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;
  s2->x = s->x;
  s2->y = s->y;
}

/** EggSnakeCheckHit, 0x08031D58: clears hit-flash blending and tests player collision against Egg Snake. */
void EggSnakeCheckHit(s16 x, s16 y) {
#ifdef MATCHING
  register u16 offset asm("r4") = gCurTask->data;
  struct EggSnake *boss = (struct EggSnake *)(IWRAM_START + offset);
  struct Sprite *s = (struct Sprite *)&boss->s;
#else
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
#endif
  struct StagePlayer *p;

  s->frameFlags &= ~SPRITE_FLAG_OBJ_MODE_MASK;
  p = &gStagePlayer;
  if (!(p->moveState & MOVESTATE_DEAD)) {
    gDispCnt &= ~DISPCNT_OBJWIN_ON;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }

  if (boss->invulnTimer == 0) {
    u32 res1 = Coll_Player_Bosses_2_6(s, x, y, p);
    u32 res2;
    struct Sprite *s2;
    if ((s8)gUnknown_03005088 == 2) {
      res2 = Coll_Player_Bosses_2_6(s, x, y, &gStagePartner);
    } else {
      res2 = 0;
    }

    s2 = &boss->s2;
    if (res1 == HIT_ENEMY || res2 == HIT_ENEMY) {
      boss->hits++;
      boss->invulnTimer = 32;
      if (s->variant == 2) {
        boss->s2.variant = 2;
      }
      if (s->variant == 3) {
        boss->s2.variant = 5;
      }
      s2->frameFlags &= ~SPRITE_FLAG_ANIM_DONE;
      m4aSongNumStart(SE_BOSS_HIT);
    } else if (res1 == HIT_PLAYER || res2 == HIT_PLAYER) {
      if (s->variant == 2) {
        boss->s2.variant = 1;
      }
      if (s->variant == 3) {
        boss->s2.variant = 4;
      }
      s2->frameFlags &= ~SPRITE_FLAG_ANIM_DONE;
    }
  }
}

/** EggSnakeDrawAndFlash, 0x08031EA0: ticks Egg Snake's invulnerability flash and displays its body and cockpit. */
void EggSnakeDrawAndFlash(void) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;

  if (boss->invulnTimer != 0) {
    boss->invulnTimer--;
    if (boss->invulnTimer > 16 && (boss->invulnTimer & 2) == 0 && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
      s->frameFlags |= SPRITE_FLAG_OBJ_WINDOW;
      gDispCnt |= DISPCNT_OBJWIN_ON;
      gWinRegs[5] = WINOUT_FLASH;
      gBldRegs.bldCnt = BLDCNT_FLASH;
      gBldRegs.bldY = BLDY_FLASH;
    }
  }

  DisplaySprite(s);
  if (boss->cockpitLock != 0xFF) {
    DisplaySprite(s2);
  }
}

/** EggSnakeSyncCockpitVariant, 0x08031F44: switches Eggman's cockpit animation when Egg Snake's attack animation
 *  finishes. */
void EggSnakeSyncCockpitVariant(void) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;

  if (s2->variant != 0 && s2->variant != 3 && (s2->frameFlags & SPRITE_FLAG_ANIM_DONE)) {
    if (s->variant == 2) {
      s2->variant = 0;
    }
    if (s->variant == 3) {
      s2->variant = 3;
    }
    s2->prevVariant = 0xFF;
  }
}

/** CreateEntity_EggSnake, 0x08031F98: spawns Egg Snake in single-player mode, initializes its sprites, and locks the
 *  camera around its arena. */
void CreateEntity_EggSnake(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct EggSnake *boss;
  struct Sprite *s;

  if (gGameMode > 1) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  t = TaskCreate(CODE(Task_EggSnakeIntro), sizeof(struct EggSnake), 0x2100, 0, CODE(TaskDestructor_EggSnake));
  boss = TASK_DATA(t);

  boss->base.regionX = regionX;
  boss->base.regionY = regionY;
  boss->base.me = me;
  boss->base.meX = me->x;
  boss->base.id = id;

  boss->timer = 120;
  boss->invulnTimer = 0;
  boss->state = 0;
  boss->turretActive = 0;
  boss->qOffsetX = 0x1000;
  boss->qOffsetY = 0;
  boss->qSpeedX = 0;
  boss->qSpeedY = 0;
  boss->swingPhase = 0;
  boss->turretAngle = 0x200;
  boss->turretSpeed = 0;
  boss->cockpitLock = 0;

  if (gLoadedSaveGame.difficultyLevel != 0) {
    boss->hits = 2;
  } else {
    boss->hits = 0;
  }

  s = (struct Sprite *)&boss->s;
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  s->graphics.dest = VramMalloc(48);
  s->oamFlags = 0x580;
  s->graphics.size = 0;
  s->graphics.anim = 0x296;
  s->variant = 3;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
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
  s->graphics.anim = 0x294;
  s->variant = 3;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  Bosses_SetCamBounds(boss->s.y - 128, boss->s.y + 32, boss->s.x - 144, boss->s.x + 176);
}

/** Task_EggSnakeIntro, 0x08032190: plays Egg Snake's intro sequence, creates the bending bridge and turret, and then
 *  enters the main fight loop. */
void Task_EggSnakeIntro(void) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  s16 x, y;
  s32 bob;

  if (boss->timer == 120 && boss->state == 0) {
    CreateEggSnakeBridge();
    CreateEggSnakeTurret();
  }

  bob = (gSineTable[boss->swingPhase] * 15) >> 11;
  x = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + (boss->qOffsetX >> 8) + bob;
  y = TO_WORLD_POS(me->y, boss->base.regionY) + (boss->qOffsetY >> 8) + gUnknown_03005870[(s16)(bob + 144) / 32];

  EggSnakeSyncMainPos(x, y);

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  EggSnakeSyncCockpitPos();
  EggSnakeDrawAndFlash();

  switch (boss->state) {
    case 0:
      if (--boss->timer == 0) {
        gUnknown_03005040[1] = 19;
        boss->timer = 60;
        boss->state++;
      }
      break;
    case 1:
      if (--boss->timer == 0) {
        s2->variant = 4;
        boss->state++;
      }
      break;
    case 2:
      if (s2->frameFlags & SPRITE_FLAG_ANIM_DONE) {
        s2->variant = 3;
        boss->timer = 60;
        boss->state++;
      }
      break;
    case 3:
      if (--boss->timer == 0) {
        boss->turretActive = 0xFF;
        boss->state = 0;
        gCurTask->main = CODE(Task_EggSnakeFight);
      }
      break;
  }
}

/** Task_EggSnakeFight, 0x08032340: moves Egg Snake along the bending bridge, handles hit checks, and runs its
 *  attack cycle until defeated after 8 hits. */
void Task_EggSnakeFight(void) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  struct EggSnakeBridge *bridge = TASK_DATA(boss->bridge);
  s32 bobX, bobY;
  s16 x, y;
  s32 idx, rem;

  boss->turretAngle += boss->turretSpeed;
  boss->swingPhase = (boss->swingPhase - (boss->turretAngle >> 8)) & 0x3FF;

  bobX = (gSineTable[boss->swingPhase] * 15) >> 11;
  x = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + (boss->qOffsetX >> 8) + bobX;

  idx = (s16)(bobX + 128) / 32;
  rem = (s16)(bobX + 128) % 32;
  {
    u8 segIdx = idx;
    bobY = gUnknown_03005870[segIdx] + (((gUnknown_03005870[segIdx + 1] - gUnknown_03005870[segIdx]) * (s16)rem) / 32);
  }
  y = TO_WORLD_POS(me->y, boss->base.regionY) + (boss->qOffsetY >> 8) + bobY;

  boss->bobX = bobX;
  boss->bobY = bobY;

  EggSnakeCheckHit(x, y);
  if (boss->hits > 7) {
    EggSnakeStartDefeat();
    return;
  }

  EggSnakeSyncMainPos(x, y);
  EggSnakeSyncCockpitVariant();
  UpdateSpriteAnimation(s);
  if (boss->cockpitLock == 0) {
    UpdateSpriteAnimation(s2);
  }
  EggSnakeSyncCockpitPos();
  EggSnakeDrawAndFlash();

  switch (boss->state) {
    case 0: {
      u8 seg;
      if (boss->turretAngle <= 0x1FF) {
        boss->turretAngle = 0x200;
        boss->turretSpeed = 0;
      }
      seg = (u8)((bobX + 144) / 32);
      if (seg != 0 && seg != 8 && bridge->activeSeg != 0 && bridge->activeSeg != 8
          && (s8)seg >= (s8)(bridge->activeSeg - 2) && (s8)seg <= (s8)(bridge->activeSeg + 2)
          && bridge->bounced != 0) {
        boss->turretAngle = 0x200;
        boss->turretSpeed = 0;
        boss->state++;
      }
      break;
    }
    case 1:
      if (s->variant != 1) {
        if (bridge->sagSpeed < 0) {
          s->variant = 1;
          s->prevVariant = 0xFF;
          boss->cockpitLock = 0xFF;
        }
      } else if (s->frameFlags & SPRITE_FLAG_ANIM_DONE) {
        s->variant = 2;
        s2->variant = 0;
        s->prevVariant = 0xFF;
        boss->cockpitLock = 0;
        boss->timer = gEggSnakeWaitTimes[(PseudoRandom32() + gUnknown_03005120) & 3];
        boss->prevHits = boss->hits;
        boss->state++;
      }
      break;
    case 2:
      if (boss->invulnTimer != 0) {
        if (boss->invulnTimer <= 16) {
          s->variant = 0;
          s->prevVariant = 0xFF;
          boss->cockpitLock = 0xFF;
          boss->state++;
        }
      } else if (--boss->timer == 0) {
        s->variant = 0;
        s->prevVariant = 0xFF;
        boss->cockpitLock = 0xFF;
        boss->state++;
      }
      break;
    case 3:
      if (s->frameFlags & SPRITE_FLAG_ANIM_DONE) {
        s->variant = 3;
        s2->variant = 3;
        s->prevVariant = 0xFF;
        boss->cockpitLock = 0;
        boss->turretSpeed = 64;
        boss->turretTarget = gEggSnakeSwingTargets[boss->hits];
        boss->timer = 120;
        if (boss->hits == boss->prevHits) {
          boss->state += 2;
        } else {
          boss->state++;
        }
      }
      break;
    case 4:
      if (boss->turretAngle >= boss->turretTarget) {
        boss->turretAngle = boss->turretTarget;
        boss->turretSpeed = 0;
      }
      if (--boss->timer == 0) {
        boss->turretSpeed = -64;
        boss->state = 0;
      }
      break;
    case 5:
      if (boss->turretAngle > 0x1FF) {
        boss->turretAngle = 0x200;
        boss->turretSpeed = 0;
        boss->state = 0;
      }
      break;
  }
}

/** EggSnakeStartDefeat, 0x08032794: spawns the four falling shell pieces, awards 1,000 points, unlocks camera panning,
 *  and begins Egg Snake's defeat fall. */
void EggSnakeStartDefeat(void) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct MapEntity *me = boss->base.me;
  struct Task *t;
  struct EggSnakeDebrisPart *part;
  s16 x, y;
  u32 prevScore;

  boss->qOffsetX += boss->bobX << 8;
  boss->qOffsetY += boss->bobY << 8;
  x = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + (boss->qOffsetX >> 8);
  y = TO_WORLD_POS(me->y, boss->base.regionY) + (boss->qOffsetY >> 8);

  boss->s2.variant = 2;
  boss->fallSpeed = -0x80;
  m4aSongNumStart(SE_EXPLOSION);

  t = sub_80168F0(x, y, 4, 0x295, 0);
  part = TASK_DATA(t);
  part->speedY = -0x200;
  part->shrink = 0;
  part->turnSpeed = 0x100;
  if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
    part->transform.scaleX = -0x100;
    part->speedX = 0x100;
  } else {
    part->speedX = -0x100;
  }
  part->timer = 60;

  t = sub_80168F0(x + 16, y + 16, 4, 0x295, 0);
  part = TASK_DATA(t);
  part->speedY = -0x200;
  part->shrink = 0;
  part->turnSpeed = 0x200;
  if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
    part->transform.scaleX = -0x100;
    part->speedX = 0x400;
  } else {
    part->speedX = -0x400;
  }
  part->timer = 60;

  t = sub_80168F0(x - 16, y + 16, 4, 0x295, 0);
  part = TASK_DATA(t);
  part->speedY = -0x200;
  part->shrink = 0;
  part->turnSpeed = 0x300;
  part->s.frameFlags |= SPRITE_FLAG_X_FLIP;
  if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
    part->transform.scaleX = -0x100;
    part->speedX = -0x200;
  } else {
    part->speedX = 0x200;
  }
  part->timer = 60;

  t = sub_80168F0(x - 16, y + 16, 4, 0x295, 0);
  part = TASK_DATA(t);
  part->speedY = -0x200;
  part->shrink = 0;
  part->turnSpeed = 0x380;
  part->s.frameFlags |= SPRITE_FLAG_X_FLIP;
  if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
    part->transform.scaleX = -0x100;
    part->speedX = -0x80;
  } else {
    part->speedX = 0x80;
  }
  part->timer = 60;

  gStageCamera.minX = gStageCamera.x;
  gStageCamera.maxX = gStageCamera.x + 240;
  CreatePreBossCameraPan(gStageCamera.maxY - 160, gStageCamera.maxY + 160);
  gStageFlags |= 3;

  prevScore = gUnknown_03005030;
  gUnknown_03005030 = prevScore + BOSS_SCORE;
  if (Div(gUnknown_03005030, SCORE_PER_LIFE) != Div(prevScore, SCORE_PER_LIFE) && gGameMode == 0) {
    gUnknown_03005024++;
  }

  Task_EggSnakeDefeatFall();
  gCurTask->main = CODE(Task_EggSnakeDefeatFall);
}

/** Task_EggSnakeDefeatFall, 0x08032AC8: drops Egg Snake under gravity while spawning debris and explosions until it
 *  hits ground. */
void Task_EggSnakeDefeatFall(void) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  s16 x, y;

  boss->fallSpeed += 5;
  boss->qOffsetY += boss->fallSpeed;
  x = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + (boss->qOffsetX >> 8);
  y = TO_WORLD_POS(me->y, boss->base.regionY) + (boss->qOffsetY >> 8);

  if (sa2__sub_801F100(y, x, 1, 8, sa2__sub_801EC3C) < 0) {
    boss->timer = 60;
    gCurTask->main = CODE(Task_EggSnakeDefeatWait);
    return;
  }

  s->frameFlags &= ~SPRITE_FLAG_OBJ_MODE_MASK;
  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gDispCnt &= ~DISPCNT_OBJWIN_ON;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }

  boss->timer++;
  if ((boss->timer & 7) == 0) {
    u32 kind = PseudoRandom32() & 7;
    struct Task *t = CreateNutsAndBoltsTask(0x2000, VramMalloc(gEggXDebrisTiles[kind]), gEggXDebrisAnims[kind],
                                            gEggXDebrisVariants[kind], CODE(TaskDestructor_NutsAndBolts));
    struct NutsAndBolts *nb = TASK_DATA(t);
    u32 rnd;
    s32 angle;

    nb->qUnk30 = x << 8;
    nb->qUnk34 = (y + 32) << 8;
    nb->s.frameFlags = 0x2000;
    nb->s.oamFlags = 0x440;
    nb->qUnk3E = 5;
    nb->qUnk40 = 32;

    rnd = PseudoRandom32();
    angle = rnd & 0x1FF;
    nb->qUnk3A = -((gSineTable[angle] * 3) << 9) >> 14;
    nb->qUnk38 = -((gSineTable[angle + 256] * 3) << 9) >> 14;

    rnd = PseudoRandom32();
    sub_8017540((x + (s32)(rnd & 0x3F) - 32) << 8, (y - (((s32)(rnd & 0x3F0000) >> 16) - 32)) << 8);
  }

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);
}

/** Task_EggSnakeDefeatWait, 0x08032D14: pauses 60 frames on the ground, then destroys the bridge, switches to the
 *  post-boss Eggmobile sprites, and restores stage music. */
void Task_EggSnakeDefeatWait(void) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  s16 x, y;

  if (--boss->timer == 0) {
    struct EggSnakeBridge *bridge = TASK_DATA(boss->bridge);
    bridge->destroyed = 0xFF;
    gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    gStageCamera.maxY = 0x940;
    gUnknown_03005040[1] = 51;

    boss->worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + (boss->qOffsetX >> 8);
    boss->worldY = TO_WORLD_POS(me->y, boss->base.regionY) + (boss->qOffsetY >> 8);
    boss->qOffsetX = 0;
    boss->qOffsetY = 0;
    boss->qSpeedX = 0;
    boss->qSpeedY = -0x80;
    boss->state = 0;

    VramFree(boss->s.graphics.dest);
    VramFree(boss->s2.graphics.dest);

    s->graphics.dest = VramMalloc(30);
    s->oamFlags = 0x4C0;
    s->graphics.size = 0;
    s->graphics.anim = 0x2B5;
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x2000;

    s2->graphics.dest = VramMalloc(12);
    s2->oamFlags = 0x480;
    s2->graphics.size = 0;
    s2->graphics.anim = 0x2B6;
    s2->variant = 4;
    s2->animCursor = 0;
    s2->qAnimDelay = 0;
    s2->prevVariant = 0xFF;
    s2->animSpeed = SPRITE_ANIM_SPEED_1;
    s2->palId = 0;
    s2->hitboxes[0].index = -1;
    s2->frameFlags = 0x2000;

#ifndef MATCHING
    {
      extern void sa_ach_boss_beaten(const char *boss);
      sa_ach_boss_beaten("egg-snake");
    }
#endif
    gCurTask->main = CODE(Task_EggSnakeEscape);
    return;
  }

  x = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + (boss->qOffsetX >> 8);
  y = TO_WORLD_POS(me->y, boss->base.regionY) + (boss->qOffsetY >> 8);
  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);
}

/** Puts the boss's main sprite at a place of the stage, as the camera shows it. */
static inline void SyncMainPos(s16 x, s16 y) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;
}

/** Puts the cockpit's sprite where the boss's main one is. */
static inline void SyncCockpitPos(void) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;
  s2->x = s->x;
  s2->y = s->y;
}

/** Task_EggSnakeEscape, 0x08032F28: Eggman rises in his car, turns to the right and flies off, with the player held
 *  still and then running after him, until both have left the screen and the act's results have started. */
void Task_EggSnakeEscape(void) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;
  s16 x, y;

  boss->qOffsetX += boss->qSpeedX;
  boss->qOffsetY += boss->qSpeedY;
  x = (boss->qOffsetX >> 8) + boss->worldX;
  y = (boss->qOffsetY >> 8) + boss->worldY;

  if (boss->state <= 4) {
    SyncMainPos(x, y);
    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);
    SyncCockpitPos();
    DisplaySprite(s);
    DisplaySprite(s2);
  }

  switch (boss->state) {
    case 0:
      if (!(gStagePlayer.moveState & (MOVESTATE_IN_AIR | MOVESTATE_STOOD_ON_OBJ))) {
        if (!(gStagePlayer.moveState & MOVESTATE_IGNORE_INPUT)) {
          gStagePlayer.speedAirX = 0;
          gStagePlayer.speedAirY = 0;
          gStagePlayer.speedGroundX = 0;
          gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
          gStagePlayer.unk38 = 0;
          if (x > (gStagePlayer.x >> 8)) {
            gStagePlayer.unk38 = KEY_RIGHT;
          } else {
            gStagePlayer.unk38 = KEY_LEFT;
          }
          gStageCamera.shiftX = 0;
          gStageCamera.maxX = gStageCamera.x + 480;
        } else {
          gStagePlayer.unk38 = 0;
        }
      }

      if (boss->qOffsetY < -(90 << 8)) {
        boss->qOffsetY = -(90 << 8);
        boss->qSpeedY = 0;
      }

      if (boss->qSpeedY == 0 && (gStagePlayer.moveState & MOVESTATE_IGNORE_INPUT)) {
        if (x > (gStagePlayer.x >> 8)) {
          boss->state += 2;
          s2->variant = 7;
          s2->prevVariant = 0xFF;
        } else {
          boss->state++;
          s->variant = 1;
          s2->variant = 9;
          s->prevVariant = -1;
          s2->prevVariant = -1;
        }
      }
      break;
    case 1:
      if (s2->frameFlags & SPRITE_FLAG_ANIM_DONE) {
        boss->state++;
        s->variant = 0;
        s2->variant = 7;
        s->frameFlags |= SPRITE_FLAG_X_FLIP;
        s2->frameFlags |= SPRITE_FLAG_X_FLIP;
        s->prevVariant = -1;
        s2->prevVariant = -1;
      }
      break;
    case 2:
      if (s2->frameFlags & SPRITE_FLAG_ANIM_DONE) {
        if (s2->frameFlags & SPRITE_FLAG_X_FLIP) {
          boss->state += 2;
          s2->variant = 6;
          s2->prevVariant = -1;
          boss->qSpeedX = 0x280;
        } else {
          boss->state++;
          s->variant = 1;
          s2->variant = 9;
          s->prevVariant = -1;
          s2->prevVariant = -1;
        }
      }
      break;
    case 3:
      if (s2->frameFlags & SPRITE_FLAG_ANIM_DONE) {
        boss->state++;
        s->variant = 0;
        s2->variant = 6;
        s->frameFlags |= SPRITE_FLAG_X_FLIP;
        s2->frameFlags |= SPRITE_FLAG_X_FLIP;
        s->prevVariant = -1;
        s2->prevVariant = -1;
        boss->qSpeedX = 0x280;
      }
      break;
    case 4:
      if ((gStagePlayer.x >> 8) < x - 96) {
        gStagePlayer.unk38 = KEY_RIGHT;
      }
      if ((float)(gStagePlayer.x >> 8) > (float)gStageCamera.x + SCREEN_LEFT_BEHIND) {
        gStagePlayer.speedAirX = 0;
        gStagePlayer.speedAirY = 0;
        gStagePlayer.speedGroundX = 0;
        gStagePlayer.unk38 = 0;
      }
      if ((float)(x - gStageCamera.x) > SCREEN_LEFT_BEHIND) {
        boss->state++;
        boss->timer = 180;
        CreateStageResults(gUnknown_03004FEC, gUnknown_03005034);
      }
      break;
    case 5:
      if ((gStagePlayer.x >> 8) < x - 96) {
        gStagePlayer.unk38 = KEY_RIGHT;
      }
      if ((float)(gStagePlayer.x >> 8) > (float)gStageCamera.x + SCREEN_LEFT_BEHIND) {
        gStagePlayer.speedAirX = 0;
        gStagePlayer.speedAirY = 0;
        gStagePlayer.speedGroundX = 0;
        gStagePlayer.unk38 = 0;
      }
      if (--boss->timer == 0) {
        TaskDestroy(gCurTask);
      }
      break;
  }
}

/** CreateEggSnakeTurret, 0x080332DC: creates the turret child task attached beneath Egg Snake. */
void CreateEggSnakeTurret(void) {
  struct Task *t = TaskCreate(CODE(Task_EggSnakeTurret), sizeof(struct EggSnakeTurret), 0x2200, 0,
                              CODE(TaskDestructor_EggSnakePart));
  struct EggSnakeTurret *turret = TASK_DATA(t);
  struct Sprite *s;

  turret->timer = 600;
  turret->shots = 0;

  s = &turret->s;
  s->x = 0;
  s->y = 0;
  s->graphics.dest = VramMalloc(6);
  s->oamFlags = 0x540;
  s->graphics.size = 0;
  s->graphics.anim = 0x297;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  s = &turret->s2;
  s->x = 0;
  s->y = 0;
  s->graphics.dest = turret->s.graphics.dest;
  s->oamFlags = 0x540;
  s->graphics.size = 0;
  s->graphics.anim = 0x297;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0xC2000;
}

/** EggSnakeTurretDraw, 0x080333EC: draws both mirrored halves of Egg Snake's turret aligned to its parent boss. */
void EggSnakeTurretDraw(void) {
  struct EggSnakeTurret *turret = TASK_DATA(gCurTask);
  struct EggSnake *boss = TASK_DATA(TASK_PARENT(gCurTask));
  struct Sprite *s = &turret->s;
  struct Sprite *s2;
  s16 x = boss->s.x;
  s16 y = boss->s.y;

  s->x = x;
  s->y = y;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s2 = &turret->s2;
  s2->x = x;
  s2->y = y;
  s2->frameFlags |= SPRITE_FLAG_X_FLIP;
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);
}

/** Task_EggSnakeTurret, 0x08033450: controls Egg Snake's turret opening animation and firing cadence. */
void Task_EggSnakeTurret(void) {
  struct EggSnakeTurret *turret = TASK_DATA(gCurTask);
  struct EggSnake *boss = TASK_DATA(TASK_PARENT(gCurTask));
  struct Sprite *s = &turret->s;
  struct Sprite *s2 = &turret->s2;

  if (boss->hits > 7) {
    TaskDestroy(gCurTask);
    return;
  }

  if (boss->turretActive == 0) {
    return;
  }

  if (turret->timer != 0) {
    if (--turret->timer == 0) {
      s->frameFlags &= ~SPRITE_FLAG_Y_FLIP;
      s2->frameFlags &= ~SPRITE_FLAG_Y_FLIP;
      if (boss->s.variant == 2) {
        s->prevVariant = 0xFF;
        s2->prevVariant = 0xFF;
        s->frameFlags &= ~SPRITE_FLAG_ANIM_DONE;
        s2->frameFlags &= ~SPRITE_FLAG_ANIM_DONE;
        turret->shots++;
        CreateEggSnakeProjectile();
      } else if (boss->s.variant == 3) {
        s->frameFlags |= SPRITE_FLAG_Y_FLIP;
        s2->frameFlags |= SPRITE_FLAG_Y_FLIP;
        s->prevVariant = 0xFF;
        s2->prevVariant = 0xFF;
        s->frameFlags &= ~SPRITE_FLAG_ANIM_DONE;
        s2->frameFlags &= ~SPRITE_FLAG_ANIM_DONE;
        turret->shots++;
        CreateEggSnakeProjectile();
      } else {
        turret->timer = 1;
      }
    }
    return;
  }

  if ((s->frameFlags & SPRITE_FLAG_ANIM_DONE) || (boss->s.variant != 2 && boss->s.variant != 3)) {
    if (turret->shots != 3) {
      turret->timer = 60;
    } else {
      turret->timer = gEggSnakeTurretDelays[boss->hits];
      turret->shots = 0;
    }
  } else {
    EggSnakeTurretDraw();
  }
}

/** CreateEggSnakeProjectile, 0x08033590: fires an aimed projectile from Egg Snake's turret toward the player. */
void CreateEggSnakeProjectile(void) {
  struct Task *t = TaskCreate(CODE(Task_EggSnakeProjectile), sizeof(struct EggSnakeTurret), 0x2300, 0,
                              CODE(TaskDestructor_EggSnakePart));
  struct EggSnakeTurret *proj = TASK_DATA(t);
  struct EggSnake *boss = TASK_DATA(TASK_PARENT(gCurTask));
  struct MapEntity *me = boss->base.me;
  struct Sprite *s = &proj->s;
  s32 dx, dy;
  s16 angle;

  proj->baseX = TO_WORLD_POS(boss->base.meX, boss->base.regionX);
  proj->baseY = TO_WORLD_POS(me->y, boss->base.regionY);
  proj->qOffsetX = (boss->bobX + 16) << 8;
  proj->qOffsetY = boss->bobY << 8;

  dx = (gStagePlayer.x >> 8) - ((proj->qOffsetX >> 8) + proj->baseX);
  dy = (gStagePlayer.y >> 8) - ((proj->qOffsetY >> 8) + proj->baseY);
  angle = sa2__sub_8004418(((s16)dy) / 2, ((s16)dx) / 2);
#ifndef MATCHING
  {
    // with the bugs fixed a shot fired from right where the player is keeps the last one's aim, where the cartridge
    // reads its sine from before the table (eggsnake.js)
    extern int sa_fixes_egg_snake(int angle, const s8 *hits);
    angle = sa_fixes_egg_snake(angle, &boss->hits);
  }
#endif

  proj->speedX = gSineTable[angle + 256] >> 6;
  proj->speedY = gSineTable[angle] >> 6;

  s->x = 0;
  s->y = 0;
  s->graphics.dest = VramMalloc(4);
  s->oamFlags = 0x3C0;
  s->graphics.size = 0;
  s->graphics.anim = 0x298;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;
}

/** Task_EggSnakeProjectile, 0x08033700: advances an Egg Snake projectile, destroys it off-screen or on boss defeat,
 *  and checks player collision. */
void Task_EggSnakeProjectile(void) {
#ifdef MATCHING
  // the register the original's compiler gave it
  register struct Task *cur asm("r5") = gCurTask;
#else
  struct Task *cur = gCurTask;
#endif
  struct EggSnakeTurret *proj = TASK_DATA(cur);
  struct EggSnake *boss = TASK_DATA(TASK_PARENT(TASK_AT(cur->parent)));
  struct Sprite *s = &proj->s;
  s16 wx, wy;

  proj->qOffsetX += proj->speedX;
  proj->qOffsetY += proj->speedY;
  wx = (proj->qOffsetX >> 8) + proj->baseX;
  wy = (proj->qOffsetY >> 8) + proj->baseY;

  s->x = wx - gStageCamera.x;
  s->y = wy - gStageCamera.y;

#ifndef MATCHING
  // with the bugs fixed a shot goes once it's past any side of the screen, and it finds the boss after the laser that
  // fired it is gone, where the cartridge looks for it through the laser's memory (eggsnake.js)
  extern int sa_fixes_on(void);
  extern int sa_fixes_egg_snake(int angle, const s8 *hits);
  if (sa_fixes_on()) {
    if ((u16)(s->y + 32) > 208 || s->x > 256 || s->x < -32) {
      TaskDestroy(cur);
      return;
    }
    if (sa_fixes_egg_snake(0, NULL)) {
      sub_8017540(wx << 8, wy << 8);
      TaskDestroy(gCurTask);
      return;
    }
  }
#endif
  if ((u16)(s->y + 32) > 208) {
    if (proj->speedX >= 0 ? s->x <= 256 : s->x >= -32) {
      goto body;
    }
    TaskDestroy(cur);
    return;
  }

body:
  if (boss->hits <= 7) {
    if (Coll_Player_Projectile(s, wx, wy) != 0) {
      if (boss->s.graphics.anim == 0x296 && boss->s.variant == 2) {
        boss->s2.variant = 1;
      }
      if (boss->s.graphics.anim == 0x296 && boss->s.variant == 3) {
        boss->s2.variant = 4;
      }
    }
    goto draw;
  }
  sub_8017540(wx << 8, wy << 8);
  TaskDestroy(gCurTask);
  return;

draw:
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** CreateEggSnakeBridge, 0x08033848: creates the bending bridge task belonging to Egg Snake. */
void CreateEggSnakeBridge(void) {
  struct EggSnake *boss = TASK_DATA(gCurTask);
  struct Task *t = TaskCreate(CODE(Task_EggSnakeBridgeInit), sizeof(struct EggSnakeBridge), 0x2000, 0,
                              CODE(TaskDestructor_EggSnakeBridge));
  struct EggSnakeBridge *bridge;
  struct Sprite *s;

  boss->bridge = t;
  bridge = TASK_DATA(t);
  s = &bridge->s;
  s->x = 0;
  s->y = 0;
  s->graphics.dest = VramMalloc(16);
  s->oamFlags = 0x5C0;
  s->graphics.size = 0;
  s->graphics.anim = 0x293;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;
}

/** Task_EggSnakeBridgeInit, 0x080338F4: zeroes the bridge sag table, snapshots player state, and spawns all nine
 *  bridge segments. */
void Task_EggSnakeBridgeInit(void) {
  struct EggSnakeBridge *bridge = TASK_DATA(gCurTask);

  bridge->state = 0;
  bridge->bounced = 0;
  bridge->activeSeg = 0;
  bridge->playerSeg = 0;
  bridge->destroyed = 0;

  gUnknown_03005860.x = gStagePlayer.x;
  gUnknown_03005860.y = gStagePlayer.y;
  gUnknown_03005860.speedAirX = gStagePlayer.speedAirX;
  gUnknown_03005860.speedAirY = gStagePlayer.speedAirY;
  gUnknown_03005860.moveState = gStagePlayer.moveState;

  DMA3_FILL16(0, gUnknown_03005870, sizeof(gUnknown_03005870));
  UpdateSpriteAnimation(&bridge->s);
  gCurTask->main = CODE(Task_EggSnakeBridge);
  EggSnakeBridgeCreateSegments(bridge);
}

/** EggSnakeBridgeCreateSegments, 0x0803398C: creates the nine evenly spaced bridge segment tasks under the boss
 *  arena. */
void EggSnakeBridgeCreateSegments(struct EggSnakeBridge *bridge) {
  struct EggSnake *boss = TASK_DATA(TASK_PARENT(gCurTask));
  struct MapEntity *me = boss->base.me;
  u8 i;

  for (i = 0; i < BRIDGE_SEGMENTS; i++) {
    struct Task *t = TaskCreate(CODE(Task_EggSnakeBridgeSegment), sizeof(struct EggSnakeBridgeSegment), 0x2001 + i, 0,
                                NULL);
    struct EggSnakeBridgeSegment *seg = TASK_DATA(t);

    bridge->segments[i] = t;
    seg->baseX = TO_WORLD_POS(boss->base.meX, boss->base.regionX);
    seg->baseY = TO_WORLD_POS(me->y, boss->base.regionY);
    seg->qOffsetX = (i << 13) - 0x7000;
    seg->qOffsetY = 0;
    seg->qSpeedX = 0;
    seg->qSpeedY = 0;
    seg->unk48 = 0;
    seg->index = i;
    seg->s.hitboxes[0].index = bridge->s.hitboxes[0].index;
    seg->s.hitboxes[0].left = bridge->s.hitboxes[0].left;
    seg->s.hitboxes[0].top = bridge->s.hitboxes[0].top;
    seg->s.hitboxes[0].right = bridge->s.hitboxes[0].right;
    seg->s.hitboxes[0].bottom = bridge->s.hitboxes[0].bottom;
  }
}

/** Task_EggSnakeBridge, 0x08033A70: updates player collision and elastic sag physics across all nine bridge
 *  segments. */
void Task_EggSnakeBridge(void) {
  u8 seg = 0;
  struct EggSnakeBridge *bridge = TASK_DATA(gCurTask);
  s32 onBridge = 0;
  u8 i;

  DMA3_COPY16(gUnknown_03005870, gUnknown_03005890, sizeof(gUnknown_03005870));
  bridge->frame++;

  if (bridge->destroyed == 0) {
    for (i = 0; i < BRIDGE_SEGMENTS; i++) {
      struct EggSnakeBridgeSegment *s = TASK_DATA(bridge->segments[i]);
      s16 wx = (s->qOffsetX >> 8) + s->baseX;
      s16 wy = (s->qOffsetY >> 8) + s->baseY + gUnknown_03005870[i];

      s->s.x = wx - gStageCamera.x;
      s->s.y = wy - gStageCamera.y;
      if (Coll_Player_PlatformCrumbling(&s->s, wx, wy, &gStagePlayer) != 0) {
        onBridge = 0xFF;
        seg = i;
        break;
      }
    }
  } else if (!(gStagePlayer.moveState & (MOVESTATE_IN_AIR | MOVESTATE_STOOD_ON_OBJ))) {
    TaskDestroy(gCurTask);
  }

  if (onBridge != 0) {
    s16 maxSag;
    bridge->playerSeg = seg;
    maxSag = (seg == 0 || seg == 8) ? 8 : 16;

    if ((gUnknown_03005860.moveState & MOVESTATE_IN_AIR) && gUnknown_03005860.speedAirY > 1024) {
      bridge->state = 2;
      bridge->activeSeg = seg;
      bridge->bounced = 0xFF;
      if (maxSag != 8) {
        maxSag *= 2;
      }
      bridge->maxSag = maxSag;

      for (i = 0; i < BRIDGE_SEGMENTS; i++) {
        if (i == seg) {
          s16 step = (s8)((u16)gUnknown_03005860.speedAirY >> 8);
          bridge->sagSpeed = step;
          gUnknown_03005870[i] += step;
          if (gUnknown_03005870[i] > maxSag) {
            gUnknown_03005870[i] = maxSag;
          }
        } else {
          gUnknown_03005870[i] = 0;
        }
      }
    } else if (bridge->state == 2) {
      gUnknown_03005870[seg] += bridge->sagSpeed;
      if (gUnknown_03005870[seg] >= bridge->maxSag) {
        gUnknown_03005870[seg] = bridge->maxSag;
        bridge->sagSpeed = 1 - bridge->sagSpeed;
        bridge->bounced = 0;
      }
      if (gUnknown_03005870[seg] <= -(bridge->maxSag / 2)) {
        gUnknown_03005870[seg] = -(bridge->maxSag / 2);
        bridge->state = 1;
      }

      for (i = 0; i < BRIDGE_SEGMENTS; i++) {
        if (i != seg) {
          s8 dist = seg - i;
          if (dist < 0) {
            dist = -dist;
          }
          if (dist <= 2) {
            gUnknown_03005870[i] = gUnknown_03005870[seg] - __divsi3(gUnknown_03005870[seg] * dist, 3);
          }
        }
      }

      if (gUnknown_03005870[0] > 8) {
        gUnknown_03005870[0] = 8;
      }
      if (gUnknown_03005870[8] > 8) {
        gUnknown_03005870[8] = 8;
      }
    } else {
      bridge->state = 1;
      if (gUnknown_03005870[seg] < 0) {
        gUnknown_03005870[seg] += 2;
      } else {
        gUnknown_03005870[seg] += 1;
      }
      if (gUnknown_03005870[seg] > maxSag) {
        gUnknown_03005870[seg] = maxSag;
      }

      for (i = 0; i < BRIDGE_SEGMENTS; i++) {
        if (i != seg) {
          s8 dist = seg - i;
          s8 denom = seg;
          s16 target;
          if (dist < 0) {
            dist = -dist;
            denom = 8 - seg;
          }
          target = gUnknown_03005870[seg] - __divsi3(gUnknown_03005870[seg] * dist, (s8)(denom + 1));
          if (target > gUnknown_03005870[i]) {
            gUnknown_03005870[i]++;
          }
          if (target < gUnknown_03005870[i]) {
            gUnknown_03005870[i]--;
          }
        }
      }

      if (gUnknown_03005870[0] > 8) {
        gUnknown_03005870[0] = 8;
      }
      if (gUnknown_03005870[8] > 8) {
        gUnknown_03005870[8] = 8;
      }
    }

    gStagePlayer.y += 256 + ((gUnknown_03005870[seg] - gUnknown_03005890[seg]) << 8);
  } else if (bridge->state == 2) {
    u8 active = bridge->activeSeg;
    gUnknown_03005870[active] += bridge->sagSpeed;
    if (gUnknown_03005870[active] >= bridge->maxSag) {
      gUnknown_03005870[active] = bridge->maxSag;
      bridge->sagSpeed = 1 - bridge->sagSpeed;
      bridge->bounced = 0;
    }
    if (gUnknown_03005870[active] <= -(bridge->maxSag / 2)) {
      gUnknown_03005870[active] = -(bridge->maxSag / 2);
      bridge->sagSpeed = 0;
      bridge->state = 0;
    }

    for (i = 0; i < BRIDGE_SEGMENTS; i++) {
      if (i != active) {
        s8 dist = active - i;
        if (dist < 0) {
          dist = -dist;
        }
        if (dist <= 2) {
          gUnknown_03005870[i] = gUnknown_03005870[active] - __divsi3(gUnknown_03005870[active] * dist, 3);
        }
      }
    }

    if (gUnknown_03005870[0] > 8) {
      gUnknown_03005870[0] = 8;
    }
    if (gUnknown_03005870[8] > 8) {
      gUnknown_03005870[8] = 8;
    }
  } else {
    u8 pseg = bridge->playerSeg;
    bridge->state = 0;
    if (gUnknown_03005870[pseg] > 0) {
      gUnknown_03005870[pseg]--;
    }
    if (gUnknown_03005870[pseg] < 0) {
      gUnknown_03005870[pseg] += 2;
      if (gUnknown_03005870[pseg] > 0) {
        gUnknown_03005870[pseg] = 0;
      }
    }

    for (i = 0; i < BRIDGE_SEGMENTS; i++) {
      if (i != pseg) {
        s8 dist = pseg - i;
        s8 denom = pseg;
        s16 target;
        if (dist < 0) {
          dist = -dist;
          denom = 8 - pseg;
        }
        target = gUnknown_03005870[pseg] - __divsi3(gUnknown_03005870[pseg] * dist, (s8)(denom + 1));
        if (target > gUnknown_03005870[i]) {
          gUnknown_03005870[i]++;
        }
        if (target < gUnknown_03005870[i]) {
          gUnknown_03005870[i]--;
        }
        if (gUnknown_03005870[0] > 8) {
          gUnknown_03005870[0] = 8;
        }
        if (gUnknown_03005870[8] > 8) {
          gUnknown_03005870[8] = 8;
        }
      }
    }
  }

  gUnknown_03005860.x = gStagePlayer.x;
  gUnknown_03005860.y = gStagePlayer.y;
  gUnknown_03005860.speedAirX = gStagePlayer.speedAirX;
  gUnknown_03005860.speedAirY = gStagePlayer.speedAirY;
  gUnknown_03005860.moveState = gStagePlayer.moveState;

  if ((s8)gUnknown_03005088 == 2 && bridge->destroyed == 0) {
    for (i = 0; i < BRIDGE_SEGMENTS; i++) {
      struct EggSnakeBridgeSegment *s = TASK_DATA(bridge->segments[i]);
      s16 wx = (s->qOffsetX >> 8) + s->baseX;
      s16 wy = (s->qOffsetY >> 8) + s->baseY + gUnknown_03005870[i];
      if (Coll_Player_PlatformCrumbling(&s->s, wx, wy, &gStagePartner) != 0) {
        break;
      }
    }
  }
}

/** Task_EggSnakeBridgeSegment, 0x08034068: draws one bridge segment, cloning OAM entries from the parent sprite for
 *  segments after the first. */
void Task_EggSnakeBridgeSegment(void) {
  struct EggSnakeBridgeSegment *seg = TASK_DATA(gCurTask);
  struct EggSnakeBridge *bridge = TASK_DATA(TASK_PARENT(gCurTask));
  const struct SpriteDimensions *dims = bridge->s.dimensions;
  s16 wx = (seg->qOffsetX >> 8) + seg->baseX;
  s16 wy = (seg->qOffsetY >> 8) + seg->baseY + gUnknown_03005870[seg->index];

  if ((float)(wy - gStageCamera.y) < -240.0f) {
    TaskDestroy(gCurTask);
    return;
  }

  if (bridge->destroyed != 0 && (bridge->frame & 1) != 0) {
    return;
  }

  if (seg->index == 0 || bridge->s.oamBaseIndex == 0xFF) {
    bridge->s.oamBaseIndex = 0xFF;
    bridge->s.x = wx - gStageCamera.x;
    bridge->s.y = wy - gStageCamera.y;
    DisplaySprite(&bridge->s);
  } else {
    struct OamData *src = &gOamMallocBuffer[bridge->s.oamBaseIndex];
    struct OamData *oam = OamMalloc((bridge->s.oamFlags & 0x7C0) >> 6);
    if (iwram_end != oam) {
      DMA3_COPY16(src, oam, 6);
      oam->attr1 &= 0xFE00;
      oam->attr0 &= 0xFF00;
      oam->attr0 += (wy - gStageCamera.y - dims->offsetY) & 0xFF;
      oam->attr1 += (wx - gStageCamera.x - dims->offsetX) & 0x1FF;
    }
  }
}

/** TaskDestructor_EggSnake, 0x080341D8: frees the VRAM allocated for the boss and for its cockpit. */
void TaskDestructor_EggSnake(struct Task *t) {
  struct EggSnake *boss = TASK_DATA(t);
  VramFree(((struct Sprite *)&boss->s)->graphics.dest);
  VramFree(boss->s2.graphics.dest);
}

/** TaskDestructor_EggSnakePart, 0x080341F4: frees the VRAM allocated for a turret or projectile sprite. */
void TaskDestructor_EggSnakePart(struct Task *t) {
  struct EggSnakeTurret *part = TASK_DATA(t);
  VramFree(part->s.graphics.dest);
}

/** TaskDestructor_EggSnakeBridge, 0x08034208: frees the VRAM allocated for the bridge's segments. */
void TaskDestructor_EggSnakeBridge(struct Task *t) {
  struct EggSnakeBridge *bridge = TASK_DATA(t);
  VramFree(bridge->s.graphics.dest);
}
