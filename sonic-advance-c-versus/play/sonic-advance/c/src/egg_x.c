// Egg X, the third boss of X Zone (and its Moon Zone transition outro).
#include "egg_x.h"
#include "boss_collision.h"
#include "boss_transform.h"
#include "bosses.h"
#include "bosses_shared.h"
#include "core.h"
#include "dma.h"
#include "save.h"
void m4aSongNumStart(u16 n);
#include "stage.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "x_zone_common.h"
#include "time.h"

#define SAVE_CHAOS_EMERALDS (gLoadedSaveGame.btnConfig)
#define MOVESTATE_IN_AIR 0x02
#define MOVESTATE_DEAD 0x80
#define MAP_ENTITY_STATE_MINUS_TWO ((u8)-2)

extern const s16 gSineTable[];
extern const struct Collision *const gUnknown_084A6DA4[];
extern const s16 gEggXAttackWeightsGroundNear[4];
extern const s16 gEggXAttackWeightsAirNear[4];
extern const s16 gEggXAttackWeightsGroundFar[4];
extern const s16 gEggXAttackWeightsAirFar[4];
extern const u16 gEggXDebrisAnims[8];
extern const u8 gEggXDebrisVariants[8];
extern const u8 gEggXDebrisTiles[8];

extern s8 gMultiplayerCurrentLevel;
extern u16 gStageFlags;

void VramFree(void *addr);
void TransformSprite(struct Sprite *s, struct SpriteTransformData *transform);
u16 sa2__sub_8004418(s16 y, s16 x);
s32 sa2__sub_801F100(s32 y, s32 x, u8 layer, u8 arg3, s32 (*fn)(s32, s32, s32));
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer);
u32 Coll_DamagePlayer(struct StagePlayer *p);
u32 Coll_Player_Box(struct Hitbox hb, s16 x, s16 y, struct StagePlayer *p);
void InitScatteringRings(s32 x, s32 y, u32 numRings);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void Player_UpdatePartnerPose(struct StagePlayer *p);
void GoToNextLevel(void);
u16 CreateStageResults(u16 rings, u32 courseTime);
s32 Div(s32 num, s32 denom);
u32 __umodsi3(u32 num, u32 denom);
s32 __modsi3(s32 num, s32 denom);

void EggXStartDrillAttack(void);
void EggXReleaseGrabbedPlayer(u32 flipped);
void Task_EggXArmDefeat(void);
void CreateEggXNormalClear(void);

struct EggX {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct PlayerSprite2 s;
  /* 0x44 */ struct Sprite s2;
  /* 0x74 */ s32 qOffsetX;
  /* 0x78 */ s32 qOffsetY;
  /* 0x7C */ s32 qSpeedX;
  /* 0x80 */ s32 qSpeedY;
  /* 0x84 */ s32 qAccelX;
  /* 0x88 */ s16 originX;
  /* 0x8A */ s16 originY;
  /* 0x8C */ s16 worldX;
  /* 0x8E */ s16 worldY;
  /* 0x90 */ u16 bobAngle;
  /* 0x92 */ u16 timer;
  /* 0x94 */ s8 hits;
  /* 0x95 */ s8 invulnTimer;
  /* 0x96 */ u16 unk96;
  /* 0x98 */ u8 active;
  /* 0x99 */ u8 state;
  /* 0x9A */ u8 attackType;
  /* 0x9C */ struct Task *headTask;
};

struct EggXHead {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct Sprite s2;
  /* 0x60 */ u16 timer;
  /* 0x62 */ u16 unk62;
  /* 0x64 */ s32 qOffsetX;
  /* 0x68 */ s32 qOffsetY;
  /* 0x6C */ s32 qSpeedX;
  /* 0x70 */ s32 qSpeedY;
  /* 0x74 */ s16 baseX;
  /* 0x76 */ s16 baseY;
  /* 0x78 */ u8 targetVariant;
  /* 0x79 */ u8 state;
  /* 0x7A */ u8 flags;
  /* 0x7B */ u8 pad7B;
};

struct EggXArm {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct SpriteTransformData transform;
  /* 0x3C */ u16 timer;
  /* 0x40 */ s32 qLength;
  /* 0x44 */ s32 qTargetLength;
  /* 0x48 */ s16 qLengthSpeed;
  /* 0x4A */ s16 angle;
  /* 0x4C */ s16 angleSpeed;
  /* 0x4E */ s16 prevAngle;
  /* 0x50 */ s16 baseX;
  /* 0x52 */ s16 baseY;
  /* 0x54 */ s32 qOffsetX;
  /* 0x58 */ s32 qOffsetY;
  /* 0x5C */ s16 qVelX;
  /* 0x5E */ s16 qVelY;
  /* 0x60 */ u8 linkIndex;
  /* 0x61 */ u8 state;
  /* 0x62 */ u8 grabbed;
  /* 0x63 */ u8 pad63;
};

struct EggXOutro {
  /* 0x00 */ u8 unk0[6];
  /* 0x06 */ u16 timer;
  /* 0x08 */ u8 state;
  /* 0x09 */ u8 partnerState;
  /* 0x0A */ s16 baseY;
  /* 0x0C */ s16 qVel;
  /* 0x0E */ s16 bobAngle;
};

struct EggXTransformSpark {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u16 timer;
  /* 0x32 */ u8 unk32[0x16];
};

/** EggXCheckHit, 0x08036DF0: checks player and partner collisions against Egg X's main body and hurtbox. */
void EggXCheckHit(s16 x, s16 y) {
  struct EggX *boss = TASK_DATA(gCurTask);
  struct PlayerSprite2 *s = &boss->s;
  struct Sprite *s2;
  struct EggXHead *head;
  u32 collP1, collP2;

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    boss->s.palId = 0;
  }

  if (boss->invulnTimer != 0) {
    return;
  }

  collP1 = 0;
  collP2 = 0;
  s2 = &boss->s2;
  head = TASK_DATA(boss->headTask);

  if (!(head->flags & 4)) {
    collP1 = Coll_Player_Boss((struct Sprite *)s, x, y, &gStagePlayer);
  }
  if (collP1 == 0) {
    collP1 = Coll_Player_Boss_Hitbox1(s, x, y, &gStagePlayer);
  }

  if ((s8)gUnknown_03005088 == 2) {
    if (!(head->flags & 4)) {
      collP2 = Coll_Player_Boss((struct Sprite *)s, x, y, &gStagePartner);
    }
    if (collP2 == 0) {
      collP2 = Coll_Player_Boss_Hitbox1(s, x, y, &gStagePartner);
    }
  }

  if (collP1 == 1 || collP2 == 1) {
    boss->hits++;
    boss->invulnTimer = 32;
    s2->variant = 2;
    s2->prevVariant = 0xFF;
    s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    m4aSongNumStart(143);
  } else if (collP1 == 2 || collP2 == 2) {
    s2->variant = 3;
    s2->prevVariant = 0xFF;
    s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
  }
}

/** EggXCheckArmHit, 0x08036F6C: checks player and partner collisions against Egg X's arm, optionally grabbing P1. */
u32 EggXCheckArmHit(s16 x, s16 y, u8 grab) {
  struct EggXArm *arm = TASK_DATA(gCurTask);
  struct Sprite *s = &arm->s;
  u32 collP1, collP2;

  if (grab == 0) {
    collP1 = sub_800BF10(&arm->s, x, y, &gStagePlayer);
    if ((s8)gUnknown_03005088 == 2) {
      collP2 = sub_800BF10(&arm->s, x, y, &gStagePartner);
    } else {
      collP2 = 0;
    }
  } else {
    collP1 = sub_800C2B8(s, x, y, &gStagePlayer);
    if ((s8)gUnknown_03005088 == 2) {
      collP2 = sub_800BF10(s, x, y, &gStagePartner);
    } else {
      collP2 = 0;
    }
  }

  if (collP1 == 2 || collP2 == 2) {
    struct EggX *boss = TASK_DATA(TASK_AT(gCurTask->parent));
    struct Sprite *s2 = &boss->s2;
    s2->variant = 3;
    s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    s2->prevVariant = 0xFF;
  }

  if (grab != 0 && collP1 == 2 && gUnknown_03004FEC == 0) {
    Coll_DamagePlayer(&gStagePlayer);
    collP1 = 0;
  }

  return collP1;
}

/** EggXDrawAndFlash, 0x08037084: ticks Egg X's hit invulnerability flash and displays both boss sprites. */
void EggXDrawAndFlash(void) {
  struct EggX *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;

  if (boss->invulnTimer != 0) {
    if (--boss->invulnTimer > 16 && !(boss->invulnTimer & 2)
        && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
      boss->s.palId = 0xFD;
    }
  }

  DisplaySprite(s);
  DisplaySprite(s2);
}

/** EggXChooseAttack, 0x080370EC: selects Egg X's next attack (1-4) from a distance and air-state weighted table. */
u8 EggXChooseAttack(s16 bossX) {
  s16 dx = (gStagePlayer.x >> 8) - bossX;
  const s16 *weights;
  s32 roll;
  u8 i;

  if (dx < 0) {
    dx = -dx;
  }

  if (gStagePlayer.moveState & MOVESTATE_IN_AIR) {
    if (dx > 120) {
      weights = gEggXAttackWeightsAirFar;
    } else {
      weights = gEggXAttackWeightsAirNear;
    }
  } else {
    if (dx > 120) {
      weights = gEggXAttackWeightsGroundFar;
    } else {
      weights = gEggXAttackWeightsGroundNear;
    }
  }

  gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
  roll = __umodsi3(gPseudoRandom, 100);

  for (i = 0; i < 4 && (roll -= weights[i]) > 0; i++) {
  }

  return ++i;
}

/** CreateEntity_EggX, 0x08037198: spawns Egg X's main task, body and Eggman sprites, laser window, and white flash palette. */
void CreateEntity_EggX(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct EggX *boss;
  struct Sprite *s;

  if (gGameMode > 1) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  t = TaskCreate(CODE(Task_EggXWaitCamera), sizeof(struct EggX), 0x2000, 0, CODE(TaskDestructor_EggX));
  boss = TASK_DATA(t);
  boss->base.regionX = regionX;
  boss->base.regionY = regionY;
  boss->base.me = me;
  boss->base.meX = me->x;
  boss->base.id = id;

  boss->timer = 120;
  boss->invulnTimer = 0;
  boss->state = 0;
  boss->active = 0;
  boss->qOffsetX = 0x7400;
  boss->qOffsetY = 0xE800;
  boss->qSpeedX = 0;
  boss->qSpeedY = 0;
  boss->qAccelX = 0;
  boss->unk96 = 0;

  if (gLoadedSaveGame.difficultyLevel != 0) {
    boss->hits = 2;
  } else {
    boss->hits = 0;
  }

  boss->originX = TO_WORLD_POS(me->x, regionX);
  boss->originY = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s = (struct Sprite *)&boss->s;
  s->x = boss->originX;
  s->y = boss->originY;
  s->graphics.dest = VramMalloc(42);
  s->oamFlags = SPRITE_OAM_ORDER(22);
  s->graphics.size = 0;
  s->graphics.anim = 0x2AF;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  s = &boss->s2;
  s->x = boss->originX;
  s->y = boss->originY;
  s->graphics.dest = VramMalloc(12);
  s->oamFlags = SPRITE_OAM_ORDER(21);
  s->graphics.size = 0;
  s->graphics.anim = 0x2B3;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gWinRegs[0] = 240;
    gWinRegs[2] = 160;
    gWinRegs[4] = 0x1F1F;
    gWinRegs[5] = 0x1F1F;
    gBldRegs.bldCnt = 0xBF;
    gBldRegs.bldY = 12;
    gDispCnt |= 0x2000;
  }

  DMA3_FILL16(0x7FFF, &gObjPalette[12 * 16], 32);
  gFlags |= 2;
}

/** Task_EggXWaitCamera, 0x080373CC: waits for the camera to enter Egg X's arena, locks bounds, spawns its head, and begins the intro. */
void Task_EggXWaitCamera(void) {
  struct EggX *boss = TASK_DATA(gCurTask);

  switch (boss->state) {
    case 0:
      if (boss->originX - 120 <= gStageCamera.x) {
        gStageCamera.minX = boss->originX - 144;
        gStageCamera.maxX = boss->originX + 144;
        boss->state = 1;
      }
      break;
    case 1:
      if (boss->originY - 40 <= gStageCamera.y) {
        CreatePreBossCameraPan(boss->originY - 40, boss->originY + 160);
        boss->state = 2;
      }
      break;
    case 2:
      if (gStageCamera.minY == boss->originY - 40 && gStageCamera.maxY == boss->originY + 160) {
        boss->state = 3;
      }
      break;
    case 3:
      boss->state = 0;
      boss->qSpeedY = -0x100;
      boss->worldX = boss->originX + (boss->qOffsetX >> 8);
      boss->worldY = boss->originY + (boss->qOffsetY >> 8);
      CreateEggXHead();
      gCurTask->main = CODE(Task_EggXIntro);
      CreateScreenShake(0x400, 4, 0x100, 122, 0x80);
      gUnknown_03005040[1] = 22;
      break;
  }
}

static inline void EggXSyncMainPos(s16 worldX, s16 worldY) {
  struct EggX *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
}

static inline void EggXSyncCockpitPos(void) {
  struct EggX *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;
  s2->x = s->x;
  s2->y = s->y;
}

/** Task_EggXIntro, 0x0803750C: rises Egg X into the arena, coordinates its head reveal and Eggman laugh, then enters the fight. */
void Task_EggXIntro(void) {
  struct EggX *boss = TASK_DATA(gCurTask);
  struct EggXHead *head = TASK_DATA(boss->headTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;
  s16 worldX, worldY;

  boss->qOffsetX += boss->qSpeedX;
  boss->qOffsetY += boss->qSpeedY;
  worldX = (boss->qOffsetX >> 8) + boss->originX;
  worldY = (boss->qOffsetY >> 8) + boss->originY;

  if (boss->qSpeedY == 0) {
    boss->bobAngle += 8;
    boss->bobAngle &= 0x3FF;
    worldY += gSineTable[boss->bobAngle + 0x100] >> 12;
  } else {
    boss->bobAngle = 0;
  }

  boss->worldX = worldX;
  boss->worldY = worldY;

  EggXSyncMainPos(worldX, worldY);
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  EggXSyncCockpitPos();
  EggXDrawAndFlash();

  switch (boss->state) {
    case 0:
      if (boss->qOffsetY <= 0x6E00) {
        boss->qOffsetY = 0x6E00;
        boss->qSpeedX = 0;
        boss->qSpeedY = 0;
        boss->timer = 15;
        boss->state++;
      }
      break;
    case 1:
      if (--boss->timer == 0) {
        head->state = 1;
        boss->state++;
      }
      break;
    case 2:
      if (head->state == 4) {
        s2->variant = 1;
        s2->prevVariant = 0xFF;
        boss->state++;
      }
      break;
    case 3:
      if (s2->frameFlags & SPRITE_FLAG_ANIM_OVER) {
        head->state = 5;
        s2->variant = 0;
        s2->prevVariant = 0xFF;
        boss->state++;
      }
      break;
    case 4:
      if (head->state == 7) {
        boss->timer = 15;
        boss->state++;
      }
      break;
    case 5:
      if (--boss->timer == 0) {
        boss->active = 0xFF;
        boss->state = 0;
        gCurTask->main = CODE(Task_EggXFight);
      }
      break;
  }
}

static inline void EggXResetCockpitAnim(void) {
  struct EggX *boss = TASK_DATA(gCurTask);
  struct Sprite *s2 = &boss->s2;
  if (s2->variant != 0 && (s2->frameFlags & SPRITE_FLAG_ANIM_OVER)) {
    s2->variant = 0;
    s2->prevVariant = 0xFF;
  }
}

static inline void EggXSetLaughAnim(void) {
  struct EggX *boss = TASK_DATA(gCurTask);
  struct Sprite *s2 = &boss->s2;
  s2->variant = 3;
  s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
  s2->prevVariant = 0xFF;
}

static inline void EggXCheckLaserHit(s16 cx, s16 cy, s16 left, s16 right, s16 top, s16 bottom) {
  u32 collP1, collP2;
  struct Hitbox hb;
  hb.index = 0;
  hb.left = left;
  hb.right = right;
  hb.top = top;
  hb.bottom = bottom;
  collP1 = Coll_Player_Box(hb, cx, cy, &gStagePlayer);
  if ((s8)gUnknown_03005088 == 2) {
    collP2 = Coll_Player_Box(hb, cx, cy, &gStagePartner);
  } else {
    collP2 = 0;
  }
  if ((collP1 | collP2) == 2) {
    EggXSetLaughAnim();
  }
}

/** Task_EggXFight, 0x0803772C: runs Egg X's main fight state machine: hover, drill lunge, laser beam, grab arm, and side switch. */
void Task_EggXFight(void) {
  struct EggX *boss;
  struct EggXHead *head;
  struct Sprite *s;
  struct Sprite *s2;
  u8 done;
  s32 targetX = 0;
  s16 worldX, worldY;

  boss = TASK_DATA(gCurTask);
  head = TASK_DATA(boss->headTask);
  s = (struct Sprite *)&boss->s;
  s2 = &boss->s2;

  if (s->frameFlags & 0x400) {
    boss->qSpeedX += boss->qAccelX;
    boss->qOffsetX -= boss->qSpeedX;
  } else {
    boss->qSpeedX += boss->qAccelX;
    boss->qOffsetX += boss->qSpeedX;
  }

  boss->qOffsetY += boss->qSpeedY;
  worldX = boss->originX + (boss->qOffsetX >> 8);
  worldY = boss->originY + (boss->qOffsetY >> 8);

  if (boss->qSpeedY == 0) {
    boss->bobAngle += 8;
    boss->bobAngle &= 0x3FF;
    worldY += gSineTable[boss->bobAngle + 0x100] >> 12;
  } else {
    boss->bobAngle = 0;
  }

  boss->worldX = worldX;
  boss->worldY = worldY;

  EggXCheckHit(worldX, worldY);
  if (boss->hits > 7) {
    EggXStartDefeat();
    return;
  }

  EggXSyncMainPos(worldX, worldY);
  EggXResetCockpitAnim();
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  EggXSyncCockpitPos();
  EggXDrawAndFlash();

  switch (boss->state) {
    case 0:
      boss->attackType = 0;
      head->state = 8;
      boss->state++;
      gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
      switch ((s32)((gPseudoRandom & 0x30) >> 4)) {
        case 0:
        case 3:
          boss->timer = 90;
          break;
        case 1:
          boss->timer = 180;
          break;
        case 2:
          boss->timer = 240;
          break;
      }
      /* fall through */
    case 1:
      if (--boss->timer == 0) {
        boss->attackType = EggXChooseAttack(worldX);
        if (boss->attackType != 4) {
          boss->timer = 10;
          boss->state++;
        } else {
          head->state = 10;
          boss->timer = 20;
          boss->state = 64;
        }
      }
      break;
    case 2:
      head->flags &= 1;
      if (head->flags != 0) {
        if (--boss->timer == 0) {
          boss->timer = 10;
          boss->state++;
          head->state = 10;
        }
      }
      break;
    case 3:
      if (head->flags & 2) {
        if (--boss->timer == 0) {
          head->state = 13;
          boss->state = boss->attackType << 4;
          if (boss->attackType == 2) {
            boss->timer = 30;
            m4aSongNumStart(172);
          } else if (boss->attackType == 1) {
            boss->timer = 0;
          }
        }
      }
      break;
    case 4:
      head->state = 15;
      boss->attackType = 0;
      boss->state++;
      break;
    case 5:
      if (head->flags & 4) {
        boss->state = 0;
      }
      break;
    case 16:
      EggXStartDrillAttack();
      boss->timer++;
      boss->qSpeedX = 0x200;
      boss->qAccelX = -64;
      boss->state++;
      break;
    case 17: {
      done = 0;
      if (boss->qSpeedX <= 0) {
        boss->qAccelX -= boss->qAccelX / 4;
      }
      if (s->frameFlags & 0x400) {
        if (boss->qOffsetX >= -0x7400) {
          boss->qOffsetX = -0x7400;
          done = 0xFF;
        }
      } else {
        if (boss->qOffsetX <= 0x7400) {
          boss->qOffsetX = 0x7400;
          done = 0xFF;
        }
      }
      if (done != 0) {
        boss->qSpeedX = 0;
        boss->qAccelX = 0;
        if (boss->timer != 0) {
          boss->state = 4;
        } else {
          boss->state = 16;
        }
      }
      break;
    }
    case 32:
      if (--boss->timer == 0) {
        boss->state = 4;
        if (!(gStagePlayer.moveState & MOVESTATE_DEAD) || gUnknown_03005024 != 0) {
          gWinRegs[4] = 0x1F1F;
          gWinRegs[0] = 240;
          gWinRegs[2] = 160;
        }
      } else {
        s16 d, winHalfH, boxHalfH, top, bottom;
        if (!(gStagePlayer.moveState & MOVESTATE_DEAD) || gUnknown_03005024 != 0) {
          gWinRegs[4] = 0x3F3F;
        }
        d = *(s16 *)&boss->timer;
        d -= 15;
        if (d < 0) {
          d = -d;
        }
        winHalfH = 15 - d;
        boxHalfH = winHalfH;
        if (winHalfH > 11) {
          winHalfH = 12;
          boxHalfH = 11;
        }
        top = s->y - winHalfH;
        bottom = s->y + winHalfH;
        if (bottom > 160) {
          bottom = 160;
        }
        if (s->frameFlags & 0x400) {
          if (!(gStagePlayer.moveState & MOVESTATE_DEAD) || gUnknown_03005024 != 0) {
            gWinRegs[0] = ((s->x + 32) << 8) | 240;
            gWinRegs[2] = (top << 8) | bottom;
          }
          EggXCheckLaserHit(gStageCamera.x + 120, worldY, s->x - 88, 120, -boxHalfH, boxHalfH);
        } else {
          if (!(gStagePlayer.moveState & MOVESTATE_DEAD) || gUnknown_03005024 != 0) {
            gWinRegs[0] = (u16)(s->x - 32);
            gWinRegs[2] = (top << 8) | bottom;
          }
          EggXCheckLaserHit(gStageCamera.x + 120, worldY, -120, s->x - 152, -boxHalfH, boxHalfH);
        }
      }
      break;
    case 48:
      CreateEggXArm();
      boss->state++;
      break;
    case 50:
      boss->state = 4;
      break;
    case 51:
      boss->qSpeedX = -0x200;
      boss->timer = 0;
      boss->state++;
      break;
    case 52: {
      if (boss->timer != 0) {
        head->state = 15;
        boss->timer = 0;
      }
      done = 0;
      if (s->frameFlags & 0x400) {
        if (boss->qOffsetX > 0xCFFF) {
          targetX = 0xD000;
          done = 0xFF;
        }
      } else {
        if (boss->qOffsetX <= -0xD000) {
          targetX = -0xD000;
          done = 0xFF;
        }
      }
      if (done != 0) {
        boss->qOffsetX = targetX;
        s->frameFlags ^= 0x400;
        s2->frameFlags ^= 0x400;
        boss->state++;
      }
      break;
    }
    case 53: {
      done = 0;
      if (s->frameFlags & 0x400) {
        if (boss->qOffsetX >= -0x7400) {
          targetX = -0x7400;
          done = 0xFF;
        }
      } else {
        if (boss->qOffsetX <= 0x7400) {
          targetX = 0x7400;
          done = 0xFF;
        }
      }
      if (done != 0) {
        boss->qOffsetX = targetX;
        boss->qSpeedX = 0;
        boss->state = 0;
      }
      break;
    }
    case 64:
      if (head->flags & 2) {
        if (--boss->timer == 0) {
          boss->qSpeedX = -0x300;
          boss->state++;
        }
      }
      break;
    case 65: {
      done = 0;
      if (s->frameFlags & 0x400) {
        if (boss->qOffsetX > 0xCFFF) {
          targetX = 0xD000;
          done = 0xFF;
        }
      } else {
        if (boss->qOffsetX <= -0xD000) {
          targetX = -0xD000;
          done = 0xFF;
        }
      }
      if (done != 0) {
        boss->qSpeedX = -0x200;
        head->state = 19;
        boss->qOffsetX = targetX;
        s->frameFlags ^= 0x400;
        s2->frameFlags ^= 0x400;
        boss->state++;
      }
      break;
    }
    case 66: {
      done = 0;
      if (s->frameFlags & 0x400) {
        if (boss->qOffsetX >= -0x7400) {
          boss->qOffsetX = -0x7400;
          boss->qSpeedX = 0;
          done = 0xFF;
        }
      } else {
        if (boss->qOffsetX <= 0x7400) {
          boss->qOffsetX = 0x7400;
          boss->qSpeedX = 0;
          done = 0xFF;
        }
      }
      if (done != 0 && (head->flags & 4)) {
        boss->state = 0;
      }
      break;
    }
  }
}

/** EggXStartDefeat, 0x0803800C: initializes Egg X's defeat sequence, clears blend/window state, awards 1000 points, and switches to Task_EggXDefeat. */
void EggXStartDefeat(void) {
  struct EggX *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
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
    gDispCnt &= 0x1FFF;
  }

  gStagePlayer.speedGroundX = 0;
  gStagePlayer.moveState |= 0x200000;
  gStagePlayer.unk38 = 0;
  gStagePlayer.unk3A = 0;
  gStageFlags |= 3;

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

  Task_EggXDefeat();
  gCurTask->main = CODE(Task_EggXDefeat);
}

#define CAN_TRIGGER_MOON_ZONE()                                                                \
  (gSelectedCharacter == 0                                                                     \
   && (s8)gCurrentLevel > 11                                                                   \
   && SAVE_CHAOS_EMERALDS == 0x7F                                                              \
   && gLoadedSaveGame.unlockedLevels[0] > 12                                                   \
   && gLoadedSaveGame.unlockedLevels[1] > 12                                                   \
   && gLoadedSaveGame.unlockedLevels[2] > 12                                                   \
   && gLoadedSaveGame.unlockedLevels[3] > 12                                                   \
   && !(gLoadedSaveGame.unlockedLevels[0] == 15 && gMultiplayerCurrentLevel == 12))

/** Task_EggXDefeat, 0x08038124: bounces Egg X to the floor while spawning debris, then triggers either the Moon Zone outro or normal stage clear. */
void Task_EggXDefeat(void) {
  s16 worldX = 0, worldY = 0;
  struct EggX *boss = TASK_DATA(gCurTask);
  struct Sprite *s = (struct Sprite *)&boss->s;
  struct Sprite *s2 = &boss->s2;

  if (boss->state <= 1) {
    if (boss->state == 0) {
      boss->qSpeedY += 16;
    }

    boss->qOffsetX += boss->qSpeedX;
    boss->qOffsetY += boss->qSpeedY;
    worldX = (boss->qOffsetX >> 8) + boss->originX;
    worldY = (boss->qOffsetY >> 8) + boss->originY;
    boss->worldX = worldX;
    boss->worldY = worldY;

    if ((boss->timer & 7) == 0) {
      EggXSpawnDebris(worldX, worldY);
    }

    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);
    EggXSyncMainPos(worldX, worldY);
    EggXSyncCockpitPos();
    DisplaySprite(s);
    DisplaySprite(s2);
  }

  switch (boss->state) {
    case 0: {
      s32 ground;
      boss->timer--;
      ground = sa2__sub_801F100(worldY + 20, worldX, 1, 8, CODE(sa2__sub_801EC3C));
      if (ground < 0) {
        boss->qOffsetY += ground << 8;
        boss->qSpeedY = (boss->qSpeedY >> 2) - boss->qSpeedY;
        if (boss->qSpeedY > -0x100) {
          boss->qSpeedY = 0;
          boss->timer = 240;
          boss->state++;
          if (CAN_TRIGGER_MOON_ZONE()) {
            CreateEggXOutro();
          } else {
            CreateEggXNormalClear();
          }
        }
      }
      break;
    }
    case 1:
      if (--boss->timer == 0) {
        if (CAN_TRIGGER_MOON_ZONE()) {
          CreatePostBossEggMobile(worldX, worldY - 8);
        }
        gUnknown_03005040[1] = 54;
        sub_8017540(worldX << 8, (worldY - 24) << 8);
        sub_8017540((worldX - 16) << 8, worldY << 8);
        sub_8017540((worldX + 16) << 8, worldY << 8);
        sub_8017540(worldX << 8, (worldY + 24) << 8);
        boss->state++;
      }
      break;
    case 2:
      TaskDestroy(gCurTask);
      break;
  }
}

/** EggXSpawnDebris, 0x080383F0: spawns a random piece of flying Egg X debris and a nearby explosion effect. */
void EggXSpawnDebris(s16 x, s16 y) {
  u32 rnd;
  u32 idx;
  struct Task *t;
  struct NutsAndBolts *nb;
  s32 angle;

  gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
  idx = gPseudoRandom & 7;
  t = CreateNutsAndBoltsTask(0x2000, VramMalloc(gEggXDebrisTiles[idx]), gEggXDebrisAnims[idx],
                             gEggXDebrisVariants[idx], CODE(TaskDestructor_NutsAndBolts));
  nb = TASK_DATA(t);
  nb->qUnk30 = x << 8;
  nb->qUnk34 = (y + 16) << 8;
  nb->s.frameFlags = 0x2000;
  nb->s.oamFlags = SPRITE_OAM_ORDER(23);
  nb->qUnk3E = 5;
  nb->qUnk40 = 32;

  gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
  rnd = gPseudoRandom;
  nb->qUnk3A = -((gSineTable[rnd & 0x1FF] * 3) << 9) >> 14;
  nb->qUnk38 = -((gSineTable[(rnd & 0x1FF) + 0x100] * 3) << 9) >> 14;

  gPseudoRandom = rnd * 0x196225 + 0x3C6EF35F;
  rnd = gPseudoRandom;
  {
    s32 px = (x + (s32)(rnd & 63) - 32) << 8;
    s32 dy = ((s32)(rnd & 0x3F0000) >> 16) - 32;
    sub_8017540(px, (y - dy) << 8);
  }
}

/** Task_EggXOutro, 0x08038524: runs the post-Egg-X cutscene where Sonic looks up at the Moon, transforms into Super Sonic, and flies to The Moon Zone. */
void Task_EggXOutro(void) {
  struct EggXOutro *outro = TASK_DATA(gCurTask);

  // (the frame that saves says its time, as the save keeps DISPSTAT, whose H-blank bit the time decides)
#ifndef MATCHING
  if (outro->state == 8) {
    TIME(0x08038524, 0x08038536, 0x0803853B, IW, IW, IW);
    TIME(0x0803853A, 0x08038542, 0x080387F1, ROM);
  }
#endif
  switch (outro->state) {
    case 0:
      if (outro->timer != 0) {
        outro->timer--;
      } else if (!(gStagePlayer.moveState & MOVESTATE_IN_AIR)) {
        gStagePlayer.unk38 = 0x10;
        gRefCollision = gUnknown_084A6DA4[(s8)gCurrentLevel];
        gStageCamera.maxX = gRefCollision->pxWidth;
        outro->state++;
      }
      break;
    case 1:
      if (gStagePlayer.x > 0xE5FFF) {
        gStagePlayer.unk38 = 0x20;
        outro->timer = 12;
        CreateEggXMoonObj1();
        outro->state++;
        Bosses_SetCamBounds(gStageCamera.minY, gStageCamera.maxY, (gStagePlayer.x >> 8) - 96, gStageCamera.maxX);
      }
      break;
    case 2:
      if (--outro->timer == 0) {
        gStagePlayer.unk38 = 0;
        gStagePlayer.unk40 = 52;
        gStagePlayer.moveState |= 0x400000;
        outro->timer = 60;
        outro->state++;
      }
      break;
    case 3:
      if (--outro->timer == 0) {
        outro->timer = CreateStageResults(gUnknown_03004FEC, gUnknown_03005034);
        outro->state++;
      }
      break;
    case 4:
      gStagePlayer.unk46 = 60;
      if (--outro->timer == 0) {
        gStagePlayer.unk40 = 50;
        gStagePlayer.moveState |= 0x400000;
        gStagePlayer.y -= 0x1000;
        outro->bobAngle = 0;
        outro->qVel = 0;
        outro->timer = 0;
        outro->state++;
      }
      break;
    case 5:
      if (++outro->timer == 34) {
        CreateEggXTransformSpark();
      }
      if (outro->timer > 153) {
        gStagePlayer.unk40 = 51;
        outro->qVel = 0x100;
        outro->timer = 120;
        outro->state++;
      } else if (outro->timer > 33) {
        s32 s;
        outro->bobAngle += 16;
        outro->bobAngle &= 0x3FF;
        s = (s32)((u16)gSineTable[outro->bobAngle] << 16);
        gStagePlayer.y = (outro->baseY + (s >> 27)) << 8;
      } else if (outro->timer > 31) {
        outro->qVel += 0x400;
        gStagePlayer.y += outro->qVel;
        outro->baseY = gStagePlayer.y >> 8;
      } else if (outro->timer > 25) {
        outro->qVel -= 0x180;
        gStagePlayer.y += outro->qVel;
      }
      break;
    case 6:
      if (gStagePlayer.x <= 0xF2000) {
        outro->qVel += 0x80;
        gStagePlayer.x += outro->qVel;
      } else {
        gStagePlayer.moveState |= 0x100000;
      }
      if (--outro->timer == 0) {
        CreateEggXMoonObj2();
        outro->timer = 180;
        outro->state++;
      }
      break;
    case 7:
      if (--outro->timer == 0) {
        gWinRegs[4] = 0x3F3F;
        gWinRegs[0] = 240;
        gWinRegs[2] = 160;
        gBldRegs.bldCnt = 0xBF;
        gBldRegs.bldY = 0;
        gDispCnt |= 0x2000;
        gDispCnt &= ~0x4000;
        outro->timer = 0;
        outro->state++;
      }
      break;
    case 8:
      if (++outro->timer > 128) {
        TIME(0x080387F0, 0x08038806, 0x08001955, IW, IW);
        TasksDestroyInPriorityRange(0x2000, 0x2FFF);
        TIME(0x08038808, 0x0803880E, 0x08001621, IW);
        TaskDestroy(gCurTask);
        TIME(0x08038810, 0x08038812, 0x0803D6F1);
        GoToNextLevel();
        TIME(0x08038814, 0x08038814, 0x08038829);
      } else {
        gBldRegs.bldY = outro->timer >> 3;
      }
      break;
  }

  if ((s8)gUnknown_03005088 == 2) {
    s32 st = outro->state;
    if (st >= 0) {
      if (st <= 4) {
        switch (outro->partnerState) {
          case 0:
            if (gStagePartner.x > 0xE2FFF) {
              gStagePartner.moveState |= 0x200000;
              gStagePartner.unk3A = 0;
              gStagePartner.unk38 = 0x20;
              outro->partnerState++;
            }
            break;
          case 1:
            if (gStagePartner.speedGroundX <= 128) {
              gStagePartner.unk38 = 0;
              outro->partnerState++;
            }
            break;
          case 2:
            if ((s8)gStagePartner.unk40 == 0) {
              gStagePartner.moveState |= 0x400000;
              outro->partnerState++;
            }
            /* fall through */
          case 3:
            Player_UpdatePartnerPose(&gStagePartner);
            break;
        }
        return;
      }
    }
    if ((s8)gStagePartner.unk40 != 61) {
      gStagePartner.unk40 = 61;
    }
  }
}

/** CreateEggXTransformSpark, 0x08038B08: spawns the brief transformation flash over Sonic during the X Zone outro. */
void CreateEggXTransformSpark(void) {
  struct EggXTransformSpark *spark = TASK_DATA(
      TaskCreate(CODE(Task_EggXTransformSpark), sizeof(struct EggXTransformSpark), 0x2100, 0,
                 CODE(TaskDestructor_EggXTransformSpark)));
  struct Sprite *s = &spark->s;

  spark->timer = 15;
  s->graphics.dest = VramMalloc(56);
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->graphics.size = 0;
  s->graphics.anim = 398;
  s->variant = 1;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = 0x2000;
}

/** Task_EggXTransformSpark, 0x08038B98: keeps the transformation flash centered on Sonic until its timer expires. */
void Task_EggXTransformSpark(void) {
  struct EggXTransformSpark *spark = TASK_DATA(gCurTask);
  struct Sprite *s = &spark->s;

  s->x = (gStagePlayer.x >> 8) - gStageCamera.x;
  s->y = (gStagePlayer.y >> 8) - gStageCamera.y;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  if (--spark->timer == 0) {
    TaskDestroy(gCurTask);
  }
}

/** CreateEggXMoonObj1, 0x08038BF0: spawns Eggman's ship flying toward the moon in the X Zone outro. */
void CreateEggXMoonObj1(void) {
  struct Task *t = TaskCreate(CODE(Task_EggXMoonObj), sizeof(struct EggXArm), 0x2100, 0, CODE(TaskDestructor_EggXPart));
  struct EggXArm *obj = TASK_DATA(t);
  struct Sprite *s = &obj->s;
  struct SpriteTransformData *tr;

  obj->baseX = 0xEF4;
  obj->baseY = 288;
  obj->qOffsetX = 0;
  obj->qOffsetY = 0;
  obj->qVelX = -8;
  obj->qVelY = 4;
  obj->angle = 0x1000;
  obj->angleSpeed = -1;
  obj->timer = 600;

  s->graphics.dest = VramMalloc(4);
  s->oamFlags = SPRITE_OAM_ORDER(23);
  s->graphics.size = 0;
  s->graphics.anim = 0x2DB;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2030;

  tr = &obj->transform;
  tr->rotation = 0;
  tr->width = 256;
  tr->height = 256;
}

/** CreateEggXMoonObj2, 0x08038CFC: spawns Super Sonic flying toward the moon in the X Zone outro. */
void CreateEggXMoonObj2(void) {
  struct Task *t = TaskCreate(CODE(Task_EggXMoonObj), sizeof(struct EggXArm), 0x2100, 0, CODE(TaskDestructor_EggXPart));
  struct EggXArm *obj = TASK_DATA(t);
  struct Sprite *s = &obj->s;
  struct SpriteTransformData *tr;

  obj->baseX = 0xEF4;
  obj->baseY = 288;
  obj->qOffsetX = 0;
  obj->qOffsetY = 0;
  obj->qVelX = -12;
  obj->qVelY = 6;
  obj->angle = 0x1000;
  obj->angleSpeed = -1;
  obj->timer = 600;

  s->graphics.dest = VramMalloc(16);
  s->oamFlags = SPRITE_OAM_ORDER(23);
  s->graphics.size = 0;
  s->graphics.anim = 0x2DC;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2030;

  tr = &obj->transform;
  tr->rotation = 0;
  tr->width = 256;
  tr->height = 256;
}

/** Task_EggXMoonObj, 0x08038E04: moves and shrinks a receding outro object across the sky until its timer expires. */
void Task_EggXMoonObj(void) {
  struct EggXArm *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;
  struct SpriteTransformData *tr = &obj->transform;
  s16 x, y;

  obj->qOffsetX += obj->qVelX;
  obj->qOffsetY += obj->qVelY;
  x = (obj->qOffsetX >> 8) + obj->baseX;
  y = (obj->qOffsetY >> 8) + obj->baseY;
  tr->x = x - gStageCamera.x;
  tr->y = y - gStageCamera.y;

  obj->angle += obj->angleSpeed;
  if (obj->angle <= 0x800) {
    obj->angle = 0x800;
  }
  tr->width = obj->angle >> 4;
  tr->height = obj->angle >> 4;

  UpdateSpriteAnimation(s);
  TransformSprite(s, tr);
  DisplaySprite(s);

  if (--obj->timer == 0) {
    TaskDestroy(gCurTask);
  }
}

/** CreateEggXHead, 0x08038ED4: spawns Egg X's retractable head turret task and both of its sprites. */
void CreateEggXHead(void) {
  struct EggX *boss = TASK_DATA(gCurTask);
  struct Task *t = TaskCreate(CODE(Task_EggXHead), sizeof(struct EggXHead), 0x2001, 0, CODE(TaskDestructor_EggXHead));
  struct EggXHead *head;
  struct Sprite *s;

  boss->headTask = t;
  head = TASK_DATA(t);
  head->baseX = boss->originX + (boss->qOffsetX >> 8);
  head->baseY = boss->originY + (boss->qOffsetY >> 8);
  head->qOffsetX = 0;
  head->qOffsetY = -0x1700;
  head->qSpeedX = 0;
  head->qSpeedY = 0;
  head->targetVariant = 0;
  head->state = 0;
  head->flags = 0;

  s = &head->s;
  s->graphics.dest = VramMalloc(12);
  s->oamFlags = SPRITE_OAM_ORDER(20);
  s->graphics.size = 0;
  s->graphics.anim = 0x2B0;
  s->variant = 8;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  s = &head->s2;
  s->graphics.dest = VramMalloc(12);
  s->oamFlags = SPRITE_OAM_ORDER(20);
  s->graphics.size = 0;
  s->graphics.anim = 0x2B0;
  s->variant = 11;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;
}

/** EggXHeadStartAttackAnim, 0x08039044: switches Egg X's head sprites to the opening animation for the chosen attack type. */
void EggXHeadStartAttackAnim(u8 attackType) {
  struct EggXHead *head = TASK_DATA(gCurTask);

  switch (attackType) {
    case 1:
      head->s.variant = 4;
      head->s2.variant = 5;
      head->s.prevVariant = 0xFF;
      head->s2.prevVariant = 0xFF;
      head->targetVariant = 4;
      break;
    case 2:
      head->s.variant = 2;
      head->s2.variant = 3;
      head->s.prevVariant = 0xFF;
      head->s2.prevVariant = 0xFF;
      head->targetVariant = 2;
      break;
    case 3:
      head->s.variant = 6;
      head->s2.variant = 7;
      head->s.prevVariant = 0xFF;
      head->s2.prevVariant = 0xFF;
      head->targetVariant = 6;
      break;
  }
}

/** EggXHeadEndAttackAnim, 0x080390D8: switches Egg X's head sprites to the closing animation matching its open weapon. */
void EggXHeadEndAttackAnim(void) {
  struct EggXHead *head = TASK_DATA(gCurTask);

  switch (head->s.variant) {
    case 4:
      head->s.variant = 14;
      head->s2.variant = 17;
      head->s.prevVariant = 0xFF;
      head->s2.prevVariant = 0xFF;
      head->targetVariant = 14;
      break;
    case 2:
      head->s.variant = 15;
      head->s2.variant = 18;
      head->s.prevVariant = 0xFF;
      head->s2.prevVariant = 0xFF;
      head->targetVariant = 15;
      break;
    case 6:
      head->s.variant = 16;
      head->s2.variant = 19;
      head->s.prevVariant = 0xFF;
      head->s2.prevVariant = 0xFF;
      head->targetVariant = 16;
      break;
  }
}

/** EggXHeadCycleVariant, 0x0803915C: advances Egg X's rotating turret animations until the target weapon variant is facing forward. */
void EggXHeadCycleVariant(u8 targetVariant) {
  struct EggXHead *head = TASK_DATA(gCurTask);
  struct Sprite *s = &head->s;
  struct Sprite *s2 = &head->s2;

  if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
    if (s->variant == targetVariant) {
      head->flags |= 1;
      return;
    }

    switch (s->variant) {
      case 8:
      case 14:
        s->variant = 10;
        s2->variant = 13;
        break;
      case 9:
      case 15:
        s->variant = 8;
        s2->variant = 11;
        break;
      case 10:
      case 16:
        s->variant = 9;
        s2->variant = 12;
        break;
    }

    s->prevVariant = 0xFF;
    s2->prevVariant = 0xFF;
  }

  head->flags &= ~1;
}

static inline void EggXHeadSelectAttack(u8 attackType) {
  struct EggXHead *head = TASK_DATA(gCurTask);
  switch (attackType) {
    case 1:
      head->targetVariant = 8;
      break;
    case 2:
      head->targetVariant = 9;
      break;
    case 3:
      head->targetVariant = 10;
      break;
  }
}

static inline void EggXHeadCheckHit(s16 worldX, s16 worldY) {
  struct EggXHead *head = TASK_DATA(gCurTask);
  u32 collP1 = sub_800BF10(&head->s, worldX, worldY, &gStagePlayer);
  u32 collP2;
  if ((s8)gUnknown_03005088 == 2) {
    collP2 = sub_800BF10(&head->s, worldX, worldY, &gStagePartner);
  } else {
    collP2 = 0;
  }
  if (collP1 == 2 || collP2 == 2) {
    struct EggX *boss = TASK_DATA(TASK_AT(gCurTask->parent));
    struct Sprite *s2 = &boss->s2;
    s2->variant = 3;
    s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    s2->prevVariant = 0xFF;
  }
}

/** Task_EggXHead, 0x08039234: updates Egg X's head turret motion, weapon selection, hitbox collision, and rendering. */
void Task_EggXHead(void) {
  struct EggXHead *head = TASK_DATA(gCurTask);
  struct EggX *boss = TASK_DATA(TASK_AT(gCurTask->parent));
  struct Sprite *s = &head->s;
  struct Sprite *s2 = &head->s2;
  s16 worldX, worldY;
  u32 flip;

  s->frameFlags &= ~0x400;
  s2->frameFlags &= ~0x400;
  flip = boss->s.frameFlags & 0x400;
  s->frameFlags |= flip;
  s2->frameFlags |= flip;

  if (boss->s.palId != 0) {
    s->palId = 0xFE;
    s2->palId = 0xFE;
  } else {
    s->palId = 0;
    s2->palId = 0;
  }

  head->baseX = boss->worldX;
  head->baseY = boss->worldY;

  if (boss->hits > 7) {
    if (head->state != 0) {
      if (s->variant != 6) {
        EggXHeadEndAttackAnim();
      }
      head->state = 0;
    }
    head->qSpeedX = 0;
    head->qSpeedY = 0;
    if (boss->state > 1) {
      TaskDestroy(gCurTask);
      return;
    }
  } else {
    switch (head->state) {
      case 0:
        break;
      case 1:
        EggXHeadSelectAttack(1);
        if (head->flags & 1) {
          head->timer = 30;
          head->state++;
        }
        break;
      case 2:
        if (--head->timer == 0) {
          head->qSpeedY = 0x100;
          head->state++;
        }
        break;
      case 3:
        if (head->qOffsetY + head->qSpeedY >= 0) {
          head->qOffsetY = 0;
          head->qSpeedY = 0;
          head->state++;
        }
        break;
      case 4:
        break;
      case 5:
        head->qSpeedY = -0x100;
        head->state++;
        break;
      case 7:
        break;
      case 8:
        head->qOffsetY = -0x1700;
        head->targetVariant = 0;
        head->state++;
        /* fall through */
      case 9:
        if (boss->attackType != 0) {
          EggXHeadSelectAttack(boss->attackType);
        }
        break;
      case 10:
        head->qSpeedY = 0x200;
        head->state++;
        /* fall through */
      case 11:
        if (head->qOffsetY + head->qSpeedY >= 0) {
          head->qOffsetY = 0;
          head->qSpeedY = 0;
          head->state++;
        }
        break;
      case 12:
        break;
      case 13:
        EggXHeadStartAttackAnim(boss->attackType);
        head->state++;
        break;
      case 14:
        break;
      case 15:
        EggXHeadEndAttackAnim();
        head->timer = 10;
        head->state++;
        /* fall through */
      case 16:
        if (--head->timer == 0) {
          head->qSpeedY = -0x200;
          head->state++;
        }
        break;
      case 18:
        break;
      case 19:
        head->state++;
        head->qSpeedY = -0x200;
        head->state++;
        break;
      case 20:
        break;
      case 6:
      case 17:
      case 21:
        if (head->qOffsetY + head->qSpeedY <= -0x1700) {
          head->qOffsetY = -0x1700;
          head->qSpeedY = 0;
          head->state++;
        }
        break;
      case 22:
        break;
    }
  }

  head->qOffsetX += head->qSpeedX;
  head->qOffsetY += head->qSpeedY;

  if (head->qOffsetY <= -0x1700) {
    head->flags |= 4;
  } else {
    head->flags &= ~4;
  }

  if (head->qOffsetY >= 0) {
    head->flags |= 2;
  } else {
    head->flags &= ~2;
  }

  worldX = (head->qOffsetX >> 8) + head->baseX;
  worldY = (head->qOffsetY >> 8) + head->baseY;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  EggXHeadCycleVariant(head->targetVariant);

  if (boss->active != 0 && boss->invulnTimer == 0 && boss->hits <= 7) {
    EggXHeadCheckHit(worldX, worldY);
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);
}

/** CreateEggXArm, 0x08039910: spawns Egg X's extending grab claw arm task and transform sprite. */
void CreateEggXArm(void) {
  struct EggX *boss = TASK_DATA(gCurTask);
  struct Task *t = TaskCreate(CODE(Task_EggXArm), sizeof(struct EggXArm), 0x2100, 0, CODE(TaskDestructor_EggXPart));
  struct EggXArm *arm = TASK_DATA(t);
  struct Sprite *s;
  struct SpriteTransformData *tr;

  arm->baseX = boss->originX + (boss->qOffsetX >> 8);
  arm->baseY = boss->originY + (boss->qOffsetY >> 8);
  arm->qLength = 0xE00;
  arm->qLengthSpeed = -0x200;
  arm->angle = 0;

  if (boss->s.frameFlags & 0x400) {
    arm->baseX += 26;
  } else {
    arm->baseX -= 26;
  }

  arm->timer = 17;
  arm->state = 0;
  arm->grabbed = 0;

  s = &arm->s;
  s->graphics.dest = VramMalloc(64);
  s->oamFlags = SPRITE_OAM_ORDER(23);
  s->graphics.size = 0;
  s->graphics.anim = 0x2B1;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = (boss->s.frameFlags & 0x400) | 0x2030;

  tr = &arm->transform;
  tr->rotation = 0;
  if (s->frameFlags & 0x400) {
    tr->width = -256;
  } else {
    tr->width = 256;
  }
  tr->height = 256;
}

/** Task_EggXArm, 0x08039A34: aims, extends, grabs and shakes Sonic if caught, and retracts Egg X's mechanical claw arm. */
void Task_EggXArm(void) {
  struct EggXArm *arm;
  struct EggX *boss;
  struct Sprite *s;
  struct SpriteTransformData *tr;
  u32 hit = 0;
  s16 moveAngle, drawAngle;
  s32 worldX, worldY;

  arm = TASK_DATA(gCurTask);
  boss = TASK_DATA(TASK_AT(gCurTask->parent));
  s = &arm->s;
  tr = &arm->transform;

  if (boss->hits <= 7) {
    arm->baseX = boss->worldX;
    arm->baseY = boss->worldY;
    if (s->frameFlags & 0x400) {
      arm->baseX += 26;
    } else {
      arm->baseX -= 26;
    }
  }

  arm->qLength += arm->qLengthSpeed;
  arm->prevAngle = arm->angle;
  moveAngle = drawAngle = arm->angle;

  if (s->frameFlags & 0x400) {
    moveAngle = -moveAngle - 0x200;
    moveAngle &= 0x3FF;
    drawAngle = -drawAngle;
    drawAngle &= 0x3FF;
  }

  worldX = gSineTable[moveAngle + 0x100];
  worldX >>= 6;
  worldX *= arm->qLength;
  worldX >>= 16;
  worldY = gSineTable[moveAngle];
  worldY >>= 6;
  worldY *= arm->qLength;
  worldY >>= 16;
  worldX += arm->baseX;
  worldY += arm->baseY;

  tr->x = worldX - gStageCamera.x;
  tr->y = worldY - gStageCamera.y;
  tr->rotation = drawAngle;

  UpdateSpriteAnimation(s);
  TransformSprite(s, tr);
  DisplaySprite(s);

  if (boss->hits > 7) {
    arm->qLengthSpeed = 0;
    arm->qOffsetX = worldX << 8;
    arm->qOffsetY = worldY << 8;
    s->oamFlags = SPRITE_OAM_ORDER(23);
    arm->timer = 80;
    gCurTask->main = CODE(Task_EggXArmDefeat);
    return;
  }

  switch (arm->state) {
    case 0:
    case 1:
      hit = EggXCheckArmHit(worldX, worldY, 0);
      break;
    case 2:
      hit = EggXCheckArmHit(worldX, worldY, 1);
      break;
  }

  switch (arm->state) {
    case 0:
      if (--arm->timer == 0) {
        s32 roll, d;
        gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
        d = (s32)gPseudoRandom;
        arm->qLengthSpeed = 0;
        arm->state++;
        roll = __modsi3(d, 100);
        if ((d = roll - 35) <= 0) {
          arm->timer = 180;
        } else if ((d = roll - 70) <= 0) {
          arm->timer = 60;
        } else if ((d = roll - 90) <= 0) {
          arm->timer = 18;
        } else {
          arm->timer = 300;
        }
      }
      break;
    case 1: {
      s16 curSigned, targetSigned;
      worldX = arm->baseX - (gStagePlayer.x >> 8);
      worldY = arm->baseY - (gStagePlayer.y >> 8);

      if (worldX < 0) {
        worldX = -worldX;
      }
      moveAngle = sa2__sub_8004418(worldY, worldX);
      if (moveAngle > 224 && moveAngle < 512) {
        moveAngle = 224;
      }
      if (moveAngle > 512 && moveAngle < 800) {
        moveAngle = 800;
      }

      curSigned = (s16)(arm->angle << 6);
      targetSigned = (s16)(moveAngle << 6);
      if (curSigned > targetSigned) {
        if (curSigned < targetSigned + 384) {
          arm->angle = moveAngle;
        } else {
          arm->angle -= 6;
        }
      } else if (curSigned < targetSigned) {
        if (curSigned > targetSigned - 384) {
          arm->angle = moveAngle;
        } else {
          arm->angle += 6;
        }
      }
      arm->angle &= 0x3FF;

      if (--arm->timer == 0) {
        s32 rx = arm->baseX - (gStagePlayer.x >> 8);
        s32 ry = arm->baseY - (gStagePlayer.y >> 8);
        u32 dist;
        rx *= rx;
        ry *= ry;
        rx <<= 8;
        ry <<= 8;
        dist = Sqrt(rx + ry);
        arm->qTargetLength = -0x1000 - (s32)((u16)dist << 4);
        arm->qLengthSpeed = -0x600;
        arm->linkIndex = 0;
        arm->state++;
        s->oamFlags = SPRITE_OAM_ORDER(15);
        s->variant = 1;
        s->prevVariant = 0xFF;
        m4aSongNumStart(179);
      }
      break;
    }
    case 2: {
      u8 linkNeed = (u8)((((-(arm->qLength) >> 8) - 20) >> 4) + 1);
      if (arm->linkIndex < linkNeed) {
        arm->linkIndex = linkNeed;
        CreateEggXArmLink();
      }
      if (hit == 2) {
        arm->grabbed = 0xFF;
        arm->qLengthSpeed = 0;
        arm->state = 7;
        s->variant = (u8)hit;
        s->prevVariant = 0xFF;
        Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
        gStagePlayer.x = worldX << 8;
        gStagePlayer.y = worldY << 8;
        gStagePlayer.speedAirX = 0;
        gStagePlayer.speedAirY = 0;
        gStagePlayer.speedGroundX = 0;
        gStagePlayer.moveState |= 0x00E00100;
        if (s->frameFlags & 0x400) {
          gStagePlayer.unk14 = (u8)((-arm->angle) >> 2);
        } else {
          gStagePlayer.unk14 = (u8)((u16)arm->angle >> 2);
        }
        gStagePlayer.unk40 = 40;
        gStagePlayer.unk38 = 0;
        gStagePlayer.unk3A = 0;
      } else if (arm->qLength <= arm->qTargetLength) {
        arm->qLengthSpeed = 0;
        arm->state++;
        s->variant = 2;
        s->prevVariant = 0xFF;
      }
      break;
    }
    case 3:
      if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
        arm->qLengthSpeed = 0x200;
        arm->state++;
      }
      break;
    case 4:
      if (arm->qLength >= -0x1400) {
        arm->qLength = -0x1400;
        arm->qLengthSpeed = 0;
        s->oamFlags = SPRITE_OAM_ORDER(23);
        s->variant = 0;
        s->prevVariant = 0xFF;
        arm->state++;
      }
      break;
    case 5:
      if (arm->angle == 0) {
        s->oamFlags = SPRITE_OAM_ORDER(23);
        arm->qLengthSpeed = 0x100;
        arm->state++;
      } else if (arm->angle > 512) {
        arm->angle = (arm->angle + 6) & 0x3FF;
        if (arm->angle <= 6) {
          arm->angle = 0;
        }
      } else {
        arm->angle = (arm->angle - 6) & 0x3FF;
        if (arm->angle > 512) {
          arm->angle = 0;
        }
      }
      break;
    case 6:
      if (arm->qLength > 0xDFF) {
        if (arm->grabbed == 0) {
          boss->state++;
        } else {
          boss->timer = 1;
        }
        TaskDestroy(gCurTask);
      }
      break;
    case 7:
      gStagePlayer.x = worldX << 8;
      gStagePlayer.y = worldY << 8;
      if (s->frameFlags & 0x400) {
        gStagePlayer.unk14 = (u8)((-arm->angle) >> 2);
      } else {
        gStagePlayer.unk14 = (u8)((u16)arm->angle >> 2);
      }
      if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
        arm->qLengthSpeed = 0x600;
        arm->state++;
      }
      break;
    case 8:
      gStagePlayer.x = worldX << 8;
      gStagePlayer.y = worldY << 8;
      if (s->frameFlags & 0x400) {
        gStagePlayer.unk14 = (u8)((-arm->angle) >> 2);
      } else {
        gStagePlayer.unk14 = (u8)((u16)arm->angle >> 2);
      }
      if (arm->qLength >= -0x2400) {
        arm->qLength = -0x2400;
        arm->qLengthSpeed = 0;
        arm->angleSpeed = 16;
        arm->timer = 0;
        arm->state++;
      }
      break;
    case 9:
      gStagePlayer.x = worldX << 8;
      gStagePlayer.y = worldY << 8;
      if (s->frameFlags & 0x400) {
        gStagePlayer.unk14 = (u8)((-arm->angle) >> 2);
      } else {
        gStagePlayer.unk14 = (u8)((u16)arm->angle >> 2);
      }
      arm->angle += arm->angleSpeed;
      arm->angle &= 0x3FF;
      if (arm->angle > 511) {
        u16 drop = gUnknown_03004FEC;
        if (drop != 0 && arm->angleSpeed < 0) {
          if (drop > 5) {
            drop = 5;
          }
          InitScatteringRings(gStagePlayer.x >> 8, gStagePlayer.y >> 8, drop);
          gUnknown_03004FEC -= drop;
        }
        arm->angleSpeed = 16;
      }
      if ((u16)(arm->angle - 256) <= 255) {
        arm->angleSpeed = -16;
        if (++arm->timer == 4) {
          boss->state = 51;
        }
        if (arm->timer == 5) {
          EggXReleaseGrabbedPlayer(s->frameFlags & 0x400);
          arm->state = 5;
        }
      }
      break;
  }
}

/** CreateEggXArmLink, 0x0803A1A8: spawns one chain link segment trailing Egg X's extending claw arm. */
void CreateEggXArmLink(void) {
  struct EggXArm *parent = TASK_DATA(gCurTask);
  struct Task *t = TaskCreate(CODE(Task_EggXArmLink), sizeof(struct EggXArm), 0x2101, 0, CODE(TaskDestructor_EggXPart));
  struct EggXArm *link = TASK_DATA(t);
  struct Sprite *s = &link->s;
  struct SpriteTransformData *tr;

  link->baseX = parent->baseX;
  link->baseY = parent->baseY;
  link->angle = parent->prevAngle;
  link->linkIndex = parent->linkIndex;

  s->graphics.dest = VramMalloc(4);
  s->oamFlags = SPRITE_OAM_ORDER(24);
  s->graphics.size = 0;
  s->graphics.anim = 0x2B2;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = (parent->s.frameFlags & 0x400) | 0x2030;

  tr = &link->transform;
  tr->rotation = 0;
  if (s->frameFlags & 0x400) {
    tr->width = -256;
  } else {
    tr->width = 256;
  }
  tr->height = 256;
}

/** Task_EggXArmLink, 0x0803A2C8: positions and draws an Egg X claw arm link along the parent arm's angle and length. */
void Task_EggXArmLink(void) {
  struct EggXArm *link = TASK_DATA(gCurTask);
  struct Task *parentTask = TASK_AT(gCurTask->parent);
  struct EggXArm *arm = TASK_DATA(parentTask);
  struct EggX *boss = TASK_DATA(TASK_AT(parentTask->parent));
  struct Sprite *s = &link->s;
  struct SpriteTransformData *tr = &link->transform;
  u16 moveAngle;
  u16 drawAngle;
  s32 worldX, worldY;

  link->baseX = arm->baseX;
  link->baseY = arm->baseY;
  moveAngle = drawAngle = arm->prevAngle;

  if (s->frameFlags & 0x400) {
    s32 negAng = -(s16)drawAngle;
    moveAngle = negAng - 0x200;
    moveAngle &= 0x3FF;
    drawAngle = negAng & 0x3FF;
  }

  link->qLength = arm->qLength + (((link->linkIndex << 4) + 8) << 8);
  worldX = gSineTable[(s16)moveAngle + 0x100];
  worldX >>= 6;
  worldX *= link->qLength;
  worldX >>= 16;
  worldY = gSineTable[(s16)moveAngle];
  worldY >>= 6;
  worldY *= link->qLength;
  worldY >>= 16;
  worldX += link->baseX;
  worldY += link->baseY;

  tr->x = worldX - gStageCamera.x;
  tr->y = worldY - gStageCamera.y;
  tr->rotation = drawAngle;

  UpdateSpriteAnimation(s);
  TransformSprite(s, tr);
  DisplaySprite(s);

  if (link->qLength > 0x800 || arm->state == 6) {
    TaskDestroy(gCurTask);
  }

  if (boss->hits > 7) {
    link->qLengthSpeed = 0;
    link->qOffsetX = worldX << 8;
    link->qOffsetY = worldY << 8;
    gCurTask->main = CODE(Task_EggXArmDefeat);
    link->timer = 80 - (link->linkIndex << 2);
  }
}

/** TaskDestructor_EggX, 0x0803A500: frees Egg X's body and Eggman sprite VRAM. */
void TaskDestructor_EggX(struct Task *t) {
  struct EggX *boss = TASK_DATA(t);
  VramFree(boss->s.graphics.dest);
  VramFree(boss->s2.graphics.dest);
}

/** CreateEggXOutro, 0x0803A51C: unlocks Moon Zone if needed and spawns the post-Egg-X Super Sonic outro task. */
void CreateEggXOutro(void) {
  struct Task *t;
  struct EggXOutro *outro;
  u16 unlocked = gLoadedSaveGame.unlockedLevels[0];

  if (unlocked <= 13) {
    unlocked = 14;
  }
  gLoadedSaveGame.unlockedLevels[0] = unlocked;

  t = TaskCreate(CODE(Task_EggXOutro), sizeof(struct EggXOutro), 0x1FFF, 0, NULL);
  outro = TASK_DATA(t);
  outro->timer = 420;
  outro->partnerState = 0;
  outro->state = 0;
}

/** TaskDestructor_EggXHead, 0x0803A5A0: frees both of Egg X's head turret sprites from VRAM. */
void TaskDestructor_EggXHead(struct Task *t) {
  struct EggXHead *head = TASK_DATA(t);
  VramFree(head->s.graphics.dest);
  VramFree(head->s2.graphics.dest);
}

/** TaskDestructor_EggXTransformSpark, 0x0803A5BC: frees the outro transformation flash sprite from VRAM. */
void TaskDestructor_EggXTransformSpark(struct Task *t) {
  struct EggXTransformSpark *spark = TASK_DATA(t);
  VramFree(spark->s.graphics.dest);
}

/** TaskDestructor_EggXPart, 0x0803A5D0: frees an Egg X arm, link, or outro moon object sprite from VRAM. */
void TaskDestructor_EggXPart(struct Task *t) {
  struct EggXArm *part = TASK_DATA(t);
  TIME(0x0803A5D0, 0x0803A5DE, 0x08006C35, (u32)t, (u32)part);
  VramFree(part->s.graphics.dest);
  TIME(0x0803A5E0, 0x0803A5E2, BACK);
}
