// Mecha Knuckles: Angel Island act 2's boss, its arena lock, state machine, homing rocket, second phase, defeat
// pieces, and Eggman's Eggmobile arrival and escape.
// Sources: SAT-R/sa1 at fdd8956, src/game/enemies/boss_5_mecha_knuckles.c.
#include "core.h"
#include "boss_collision.h"
#include "bosses.h"
#include "malloc.h"
#include "save.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "mecha_knuckles.h"

struct SpriteTransform;
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
s32 GetTileHeightAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);
struct Task *CreateBrakingDustEffect(s32 x, s32 y);
void TransformSprite(struct Sprite *s, struct SpriteTransform *transform);
void VramFree(void *addr);
s32 Div(s32 num, s32 denom);
s32 __divsi3(s32 num, s32 denom);
void m4aSongNumStop(u16 n);

extern u8 gGameMode;
extern u8 gUnknown_03005088;
extern u8 gUnknown_0300504C;
extern u8 gUnknown_03005024;
extern u32 gUnknown_03005030;
extern u32 gUnknown_03005120;
extern u8 gUnknown_03005040[5];
extern struct Task *gRingsScatterTask;
extern const s16 gSineTable[];

#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)
#define gOamMatrixIndex gUnknown_0300504C
#define gStageTime gUnknown_03005120

struct SpriteTransform {
  /* 0x00 */ u16 rotation;
  /* 0x02 */ s16 width;
  /* 0x04 */ s16 height;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
};

struct MKAnimEntry {
  /* 0x00 */ s16 anim;
  /* 0x02 */ u8 variant;
  /* 0x03 */ u8 pad;
};

struct MechaKnucklesState {
  /* 0x00 */ bool32 (*update)(struct MechaKnuckles *, struct StagePlayer *);
  /* 0x04 */ void (*init)(struct MechaKnuckles *, struct StagePlayer *);
  /* 0x08 */ s16 speedX;
  /* 0x0A */ s16 speedY;
  /* 0x0C */ s16 accelX;
  /* 0x0E */ s16 accelY;
  /* 0x10 */ u16 timer;
  /* 0x12 */ u16 pad12;
  /* 0x14 */ u32 flags;
  /* 0x18 */ s8 halfWidth;
  /* 0x19 */ s8 halfHeight;
  /* 0x1A */ u8 pad1A[2];
  /* 0x1C */ struct MKAnimEntry anims[2];
};

struct MechaKnucklesPieceInfo {
  /* 0x00 */ u16 anim;
  /* 0x02 */ u8 variant;
  /* 0x03 */ u8 tiles;
};

extern const struct MechaKnucklesState gUnknown_084A70C0[25];
extern const struct MechaKnucklesPieceInfo gUnknown_084A7444[5];

struct MechaKnuckles {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct PlayerSprite2 body;
  /* 0x44 */ struct Sprite arm;
  /* 0x74 */ s32 qX;
  /* 0x78 */ s32 qY;
  /* 0x7C */ s16 speedX;
  /* 0x7E */ s16 speedY;
  /* 0x80 */ s16 accelX;
  /* 0x82 */ s16 accelY;
  /* 0x84 */ s16 timer;
  /* 0x86 */ u16 unk86;
  /* 0x88 */ u32 flags;
  /* 0x8C */ s32 originX;
  /* 0x90 */ s32 originY;
  /* 0x94 */ s8 phase;
  /* 0x95 */ s8 hp;
  /* 0x96 */ s8 phase2Hp;
  /* 0x97 */ s8 blinkTimer;
  /* 0x98 */ s8 halfWidth;
  /* 0x99 */ s8 halfHeight;
  /* 0x9A */ s8 state;
  /* 0x9B */ s8 nextState;
};

struct MKRocket {
  /* 0x00 */ s32 qX;
  /* 0x04 */ s32 qY;
  /* 0x08 */ s16 speedX;
  /* 0x0A */ s16 speedY;
  /* 0x0C */ s16 speed;
  /* 0x0E */ u16 unkE;
  /* 0x10 */ s16 timer;
  /* 0x12 */ u16 angle;
  /* 0x14 */ struct Sprite s;
  /* 0x44 */ struct SpriteTransform transform;
};

struct MKPiece {
  /* 0x00 */ s32 qX;
  /* 0x04 */ s32 qY;
  /* 0x08 */ s16 speedX;
  /* 0x0A */ s16 speedY;
  /* 0x0C */ s16 accelX;
  /* 0x0E */ s16 accelY;
  /* 0x10 */ s16 timer;
  /* 0x12 */ u16 angle;
  /* 0x14 */ s16 rotSpeed;
  /* 0x16 */ u16 unk16;
  /* 0x18 */ struct Sprite s;
  /* 0x48 */ struct SpriteTransform transform;
};

#define MK_FLAG_GROUNDED 0x1
#define MK_FLAG_CEILING 0x2
#define MK_FLAG_WALL_LEFT 0x4
#define MK_FLAG_WALL_RIGHT 0x8
#define MK_FLAG_DRAW_BODY 0x20
#define MK_FLAG_DRAW_ARM 0x40
#define MK_FLAG_RESET_ACCEL_X 0x4000
#define MK_FLAG_RESET_ACCEL_Y 0x8000
#define MK_FLAG_NO_STAGE_COLL 0x2000000
#define MK_FLAG_NO_ARENA_CLAMP 0x4000000

#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IGNORE_INPUT 0x200000
#define SPRITE_FLIP_X 0x400
#define DISPCNT_OBJWIN_ON 0x8000

#define MK_PRNG(seed) (((seed) * 0x196225) + 0x3C6EF35F)

/** CreateEntity_MechaKnuckles, 0x0804E4C8: spawns Mecha Knuckles in single-player modes and lets scattered rings
 *  bounce off ceilings. */
void CreateEntity_MechaKnuckles(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  if (gGameMode > 1) {
    SET_MAP_ENTITY_INITIALIZED(me);
  } else {
    struct Task *t = TaskCreate(CODE(Task_MechaKnucklesMain), sizeof(struct MechaKnuckles), 0x2000, 0,
                                CODE(TaskDestructor_MechaKnuckles));
    struct MechaKnuckles *boss = TASK_DATA(t);

    boss->base.regionX = regionX;
    boss->base.regionY = regionY;
    boss->base.me = me;
    boss->base.meX = me->x;
    boss->base.id = id;

    SET_MAP_ENTITY_INITIALIZED(me);

    MKInit(boss, me);

    if (gRingsScatterTask != NULL) {
      struct RingsScatter *rs = TASK_DATA(gRingsScatterTask);
      rs->unk336 |= 1;
    }
  }
}

/** Task_MechaKnucklesMain, 0x0804E560: updates Mecha Knuckles' active state, physics, arena clamping, collisions with
 *  players, blink OBJ-window effect, sprite drawing, and state transitions. */
void Task_MechaKnucklesMain(void) {
  struct StagePlayer *p = &gStagePlayer;
  struct MechaKnuckles *boss = TASK_DATA(gCurTask);
  struct PlayerSprite2 *s = &boss->body;
  struct Sprite *arm = &boss->arm;
  bool32 advance;
  u32 coll;
  u32 atkP2;

  if (!(p->moveState & MOVESTATE_DEAD)) {
    gDispCnt &= 0x7FFF;
    s->frameFlags &= ~0x180;
  }

  advance = CALL(gUnknown_084A70C0[boss->state].update)(boss, p);
  MKUpdatePhysics(boss);

  if (!(boss->flags & MK_FLAG_NO_ARENA_CLAMP)) {
    MKClampArenaX(boss);
  }
  if (!(boss->flags & MK_FLAG_NO_STAGE_COLL)) {
    MKCollideStage(boss);
  }

  coll = Coll_Player_Boss_Hitbox1(s, boss->originX + (boss->qX >> 8), boss->originY + (boss->qY >> 8), p);
  if (gNumSingleplayerCharacters == 2) {
    coll |= Coll_Player_Boss_Hitbox1(s, boss->originX + (boss->qX >> 8), boss->originY + (boss->qY >> 8),
                                     &gStagePartner);
  }

  if (coll == 0 && boss->blinkTimer <= 0) {
    u32 atk = sub_800C0E0((struct Sprite *)s, boss->originX + (boss->qX >> 8), boss->originY + (boss->qY >> 8), p);
    if (gNumSingleplayerCharacters == 2) {
      atkP2 = sub_800C0E0((struct Sprite *)s, boss->originX + (boss->qX >> 8), boss->originY + (boss->qY >> 8),
                          &gStagePartner);
    } else {
      atkP2 = 0;
    }

    if (atk != 0) {
      if ((boss->state == 5 || boss->state == 10) && !(p->moveState & MOVESTATE_IN_AIR)) {
        if (boss->state != 10) {
          advance = FALSE;
          boss->nextState = 10;
          p->speedAirX = -p->speedAirX;
          p->speedGroundX = -p->speedGroundX;
        }
      } else {
        advance = FALSE;
        boss->nextState = 17;
        if (--boss->hp <= 0) {
          boss->nextState = 19;
        }
        boss->blinkTimer = 32;
      }
    } else if (atkP2 != 0) {
      if ((boss->state == 5 || boss->state == 10) && !(gStagePartner.moveState & MOVESTATE_IN_AIR)) {
        if (boss->state != 10) {
          advance = FALSE;
          boss->nextState = 10;
          gStagePartner.speedAirX = -gStagePartner.speedAirX;
          gStagePartner.speedGroundX = -gStagePartner.speedGroundX;
        }
      } else {
        advance = FALSE;
        boss->nextState = 17;
        if (--boss->hp <= 0) {
          boss->nextState = 19;
        }
        boss->blinkTimer = 32;
      }
    }
  }

  if (boss->blinkTimer != 0) {
    if (!(gStageTime & 2) && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
      s->frameFlags |= 0x100;
      gDispCnt |= DISPCNT_OBJWIN_ON;
      gWinRegs[5] = 0x3F3F;
    }
    if ((u8)(boss->nextState - 17) > 1) {
      boss->blinkTimer--;
    }
  }

  arm->x = s->x = (boss->originX + (boss->qX >> 8)) - gStageCamera.x;
  arm->y = s->y = (boss->originY + (boss->qY >> 8)) - gStageCamera.y;

  if (boss->flags & MK_FLAG_DRAW_BODY) {
    UpdateSpriteAnimation((struct Sprite *)s);
    DisplaySprite((struct Sprite *)s);
  }
  if (boss->flags & MK_FLAG_DRAW_ARM) {
    UpdateSpriteAnimation(arm);
    DisplaySprite(arm);
  }

  if (!advance) {
    boss->state = boss->nextState;
    MKEnterState(boss, boss->state);
  }
}

/** MKEnterState, 0x0804E8A0: applies a state table entry to Mecha Knuckles' speeds, flags, hitbox bounds, facing,
 *  animation, and runs the state's init callback. */
void MKEnterState(struct MechaKnuckles *boss, s32 state) {
  const struct MechaKnucklesState *st = &gUnknown_084A70C0[state];
  struct PlayerSprite2 *s = &boss->body;
  s32 phase = boss->phase;
  s16 speedX = st->speedX;
  s16 accelX = st->accelX;
  u32 flags = boss->flags;
  u32 stFlags = st->flags;
  u32 keepFacing = stFlags & 0x400;
  u32 keepVel = stFlags & 0x2000;
  s16 anim;

  if (!keepFacing) {
    flags &= 0xFFFFF8FF;
    flags |= (stFlags & 0x300);
  }
  if (!keepVel) {
    flags &= 0xFFFFC7FF;
    flags |= (stFlags & 0x1800);
  }
  flags |= keepFacing | keepVel;
  flags &= ~0x10;
  flags |= (stFlags & 0x10);
  flags &= 0xFFFF3FFF;
  flags |= (stFlags & 0xC000);
  flags &= ~MK_FLAG_NO_ARENA_CLAMP;
  flags |= (stFlags & MK_FLAG_NO_ARENA_CLAMP);
  flags &= ~MK_FLAG_NO_STAGE_COLL;
  flags |= (stFlags & MK_FLAG_NO_STAGE_COLL);

  if (flags & 0x10) {
    flags &= ~MK_FLAG_GROUNDED;
  }
  boss->flags = flags;
  boss->timer = st->timer;

  if (st->halfWidth != boss->halfWidth) {
    boss->halfWidth = st->halfWidth;
  }
  if (st->halfHeight != boss->halfHeight) {
    boss->qY -= (boss->halfHeight - st->halfHeight) << 8;
    boss->halfHeight = st->halfHeight;
  }

  switch (flags & 0x1800) {
    case 0x800:
      if ((boss->qX >> 8) > 119) {
        speedX = -speedX;
        accelX = -accelX;
      }
      break;
    case 0x1000:
      if ((boss->originX + (boss->qX >> 8)) >= (gStagePlayer.x >> 8)) {
        speedX = -speedX;
        accelX = -accelX;
      }
      break;
  }

  boss->speedX = speedX;
  boss->speedY = st->speedY;
  boss->accelX = accelX;
  boss->accelY = st->accelY;

  switch (flags & 0x300) {
    case 0x100:
      if ((boss->qX >> 8) > 119) {
        s->frameFlags &= ~SPRITE_FLIP_X;
      } else {
        s->frameFlags |= SPRITE_FLIP_X;
      }
      break;
    case 0x200:
      if ((boss->originX + (boss->qX >> 8)) >= (gStagePlayer.x >> 8)) {
        s->frameFlags &= ~SPRITE_FLIP_X;
      } else {
        s->frameFlags |= SPRITE_FLIP_X;
      }
      break;
  }

  anim = st->anims[phase].anim;
  if (anim >= 0 && (s->graphics.anim != anim || s->variant != st->anims[phase].variant)) {
    s->graphics.anim = anim;
    s->variant = st->anims[phase].variant;
    s->prevVariant = 0xFF;
    s->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    s->hitboxes[0].index = -1;
    s->hitboxes[1].index = -1;
  }

  CALL(st->init)(boss, &gStagePlayer);
}

/** MKUpdatePhysics, 0x0804EAD0: integrates position and velocity, stopping acceleration on sign reversal when
 *  requested by flags. */
void MKUpdatePhysics(struct MechaKnuckles *boss) {
  s32 speedX = boss->speedX;
  s32 speedY = boss->speedY;
  u32 signX;
  u32 signY;

  boss->qX += speedX;
  boss->qY += speedY;

  signX = speedX & 0x80000000;
  speedX += boss->accelX;
  if ((boss->flags & MK_FLAG_RESET_ACCEL_X) && (signX != (speedX & 0x80000000))) {
    boss->accelX = 0;
    speedX = 0;
  }
  boss->speedX = speedX;

  signY = speedY & 0x80000000;
  speedY += boss->accelY;
  if ((boss->flags & MK_FLAG_RESET_ACCEL_Y) && (signY != (speedY & 0x80000000))) {
    boss->accelY = 0;
    speedY = 0;
  }
  boss->speedY = speedY;
}

/** MKCollideStage, 0x0804EB5C: resolves floor and ceiling tile collisions for Mecha Knuckles. */
void MKCollideStage(struct MechaKnuckles *boss) {
  s32 worldX = boss->originX + (boss->qX >> 8);
  s32 worldY = boss->originY + (boss->qY >> 8);
  s32 res;

  boss->flags &= ~MK_FLAG_GROUNDED;

  res = PlayerSensorCast(worldY + boss->halfHeight, worldX, 1, 8, NULL, CODE(GetTileHeightAndRotation));
  if ((boss->flags & 0x10) ? (res < 0) : (res <= 10)) {
    boss->qY += res << 8;
    boss->flags |= MK_FLAG_GROUNDED;
  }

  boss->flags &= ~MK_FLAG_CEILING;
  if (boss->speedY < 0) {
    res = PlayerSensorCast(worldY - boss->halfHeight, worldX, 1, -8, NULL, CODE(GetTileHeightAndRotation));
    if (res < 0) {
      boss->qY -= res << 8;
      boss->flags |= MK_FLAG_CEILING;
    }
  }
}

/** MKInit, 0x0804EC2C: initializes Mecha Knuckles' position, health by difficulty, body and arm sprites, and enters
 *  state 0. */
void MKInit(struct MechaKnuckles *boss, struct MapEntity *me) {
  struct PlayerSprite2 *s = &boss->body;
  struct Sprite *arm = &boss->arm;

  boss->originX = TO_WORLD_POS(boss->base.meX, boss->base.regionX);
  boss->originY = TO_WORLD_POS(me->y, boss->base.regionY);
  boss->qX = 208 << 8;
  boss->qY = -32 << 8;
  boss->speedX = 0;
  boss->speedY = 0;
  boss->accelX = 0;
  boss->accelY = 0;
  boss->timer = 0;
  boss->flags = 0;
  boss->phase = 0;
  boss->hp = 8 - (gLoadedSaveGame.difficultyLevel * 2);
  boss->phase2Hp = 4 - gLoadedSaveGame.difficultyLevel;
  boss->blinkTimer = 0;
  boss->halfWidth = 0;
  boss->halfHeight = 0;
  boss->state = 0;
  boss->nextState = 0;

  s->graphics.dest = VramMalloc(64);
  s->oamFlags = SPRITE_OAM_ORDER(20);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->hitboxes[1].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  arm->graphics.dest = VramMalloc(30);
  arm->oamFlags = SPRITE_OAM_ORDER(20);
  arm->graphics.size = 0;
  arm->animCursor = 0;
  arm->qAnimDelay = 0;
  arm->prevVariant = -1;
  arm->animSpeed = SPRITE_ANIM_SPEED_1;
  arm->palId = 0;
  arm->frameFlags = SPRITE_PRIORITY(2);

  MKEnterState(boss, boss->state);
}

/** MKChooseAttack, 0x0804ED4C: selects Mecha Knuckles' next attack state from player distance, air state, phase, and
 *  the PRNG. */
s32 MKChooseAttack(struct MechaKnuckles *boss, struct StagePlayer *p) {
  s32 dist = (p->x >> 8) - (boss->originX + (boss->qX >> 8));
  u32 rnd;
  s32 state;

  if (dist < 0) {
    dist = -dist;
  }

  rnd = gPseudoRandom = MK_PRNG(gPseudoRandom);

  if (boss->phase == 0) {
    if (dist < 80) {
      if (dist < 32) {
        if (!(p->moveState & MOVESTATE_IN_AIR)) {
          return 13;
        } else {
          return 6;
        }
      } else if (rnd & 0x1000) {
        return 5;
      }
    }
  } else {
    if (dist > 79) {
      if (rnd & 0x3000) {
        return 15;
      }
    } else if (p->moveState & MOVESTATE_IN_AIR) {
      return 6;
    }
  }

  state = 6;
  if (rnd & 0x100) {
    state = 11;
  }
  return state;
}

/** MKExplode, 0x0804EDEC: spawns a boss explosion sprite every 8 frames at a random offset around Mecha Knuckles. */
bool32 MKExplode(struct MechaKnuckles *boss) {
  bool32 spawned = FALSE;
  if (!(gStageTime & 7)) {
    u32 rnd = MK_PRNG(gPseudoRandom);
    s32 offX = ((rnd & 0x1FFF00) >> 8) - 0x1000;
    s32 offY;
    struct Task *t;
    struct Sprite *s;

    rnd = MK_PRNG(rnd);
    gPseudoRandom = rnd;
    offY = ((rnd & 0x1FFF00) >> 8) - 0x1000;

    t = sub_8017540((boss->originX << 8) + boss->qX + offX, (boss->originY << 8) + boss->qY + offY);
    s = TASK_DATA(t);
    s->oamFlags = SPRITE_OAM_ORDER(19);
    spawned = TRUE;
  }
  return spawned;
}

/** MKState0Update, 0x0804EE74: pans the arena's vertical camera bounds in and waits until the player walks into the
 *  arena. */
bool32 MKState0Update(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;

  gStageCamera.minX = gStageCamera.x;
  if (gStageCamera.maxY > boss->originY) {
    gStageCamera.maxY--;
  } else if (gStageCamera.maxY < boss->originY) {
    gStageCamera.maxY++;
  }

  if (gStageCamera.minY > boss->originY - 160) {
    gStageCamera.minY--;
  } else if (gStageCamera.minY < boss->originY - 160) {
    gStageCamera.minY++;
  }

  if ((p->x >> 8) >= boss->originX + 32) {
    boss->nextState = 1;
    stay = FALSE;
  }
  return stay;
}

/** MKState1Update, 0x0804EEE4: finishes panning the camera bounds to the arena edges before Mecha Knuckles rises. */
bool32 MKState1Update(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;

  if (gStageCamera.minX < boss->originX) {
    gStageCamera.minX++;
  }
  if (gStageCamera.maxY > boss->originY) {
    gStageCamera.maxY--;
  } else if (gStageCamera.maxY < boss->originY) {
    gStageCamera.maxY++;
  }

  if (gStageCamera.minY > boss->originY - 160) {
    gStageCamera.minY--;
  } else if (gStageCamera.minY < boss->originY - 160) {
    gStageCamera.minY++;
  }

  if (boss->originX <= gStageCamera.minX && boss->originY >= gStageCamera.maxY) {
    boss->nextState = 2;
    stay = FALSE;
  }
  return stay;
}

/** MKGlideUpdate, 0x0804EF6C: glides across the arena toward the player's side, easing fall speed and ending near a
 *  wall or past the player. */
bool32 MKGlideUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;

  if (boss->speedY <= 127) {
    boss->speedY += 24;
  } else {
    boss->speedY -= 24;
  }

  if ((boss->flags & (MK_FLAG_WALL_LEFT | MK_FLAG_WALL_RIGHT))
      || (boss->speedX < 0 && (p->x >> 8) - (boss->originX + (boss->qX >> 8)) > 32)
      || (boss->speedX > 0 && (p->x >> 8) - (boss->originX + (boss->qX >> 8)) < -32)) {
    boss->nextState = 8;
    stay = FALSE;
  }
  return stay;
}

/** MKState22Update, 0x0804EFEC: opens the arena left bound and spawns the goal capsule once Eggman finishes
 *  laughing. */
bool32 MKState22Update(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;

  if (gStageCamera.minX < gStageCamera.maxX - 240) {
    gStageCamera.minX++;
  }
  if (gStageCamera.minX < gStageCamera.x) {
    gStageCamera.minX = gStageCamera.x;
  }

  if (boss->body.frameFlags & SPRITE_FLAG_ANIM_OVER) {
    boss->nextState = 24;
    stay = FALSE;
    CreateBossCapsule((s16)(boss->originX + (boss->qX >> 8)), (s16)(boss->originY + (boss->qY >> 8)));
    gUnknown_03005040[1] = 50;
  }
  return stay;
}

/** MKSpawnRocket, 0x0804F068: creates a homing rocket task launched from Mecha Knuckles' arm. */
void MKSpawnRocket(struct MechaKnuckles *boss) {
  struct Task *t = TaskCreate(CODE(Task_MKRocket), sizeof(struct MKRocket), 0x2001, 0, CODE(TaskDestructor_MKRocket));
  struct MKRocket *rocket = TASK_DATA(t);
  struct Sprite *s = &rocket->s;
  struct SpriteTransform *tf = &rocket->transform;
  u32 facingRight = boss->body.frameFlags & SPRITE_FLIP_X;

  rocket->qX = (boss->originX << 8) + boss->qX;
  rocket->qY = (boss->originY << 8) + boss->qY - 0x600;
  rocket->speedX = -64;
  if (facingRight) {
    rocket->speedX = 64;
  }
  rocket->speedY = 0;
  rocket->speed = 64;

  gPseudoRandom = MK_PRNG(gPseudoRandom);
  if (gPseudoRandom & 0x1000) {
    rocket->speed = 32;
  }

  rocket->timer = 0;
  rocket->angle = 0;
  if (!facingRight) {
    rocket->angle = 128;
  }

  s->graphics.dest = VramMalloc(64);
  s->graphics.size = 0;
  s->graphics.anim = 656;
  s->variant = 0;
  s->prevVariant = 0xFF;
  s->oamFlags = SPRITE_OAM_ORDER(21);
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);

  tf->rotation = 0;
  tf->width = 256;
  if (facingRight) {
    tf->width = -256;
  }
  tf->height = 256;
  tf->x = 0;
  tf->y = 0;
}

/** Task_MKRocket, 0x0804F1A0: steers the homing rocket toward the player, accelerates it, checks collision, leaves
 *  braking dust, and draws it rotated. */
void Task_MKRocket(void) {
  struct MKRocket *rocket = TASK_DATA(gCurTask);
  struct Sprite *s = &rocket->s;
  struct SpriteTransform *tf = &rocket->transform;
  s32 qX = rocket->qX;
  s32 qY = rocket->qY;
  u8 angle = rocket->angle;
  s16 screenX;
  s16 screenY;
  u32 coll;

  if (rocket->timer > 24) {
    s32 distY = gStagePlayer.y - qY;
    s16 speedX = rocket->speedX;
    s16 speedY = rocket->speedY;
    s32 dX = gStagePlayer.x - qX;
    s32 num;
    s32 denom;
    s32 targetY;

    if (dX < 0) {
      dX = -dX;
    }
    num = (speedY + ((gSineTable[angle << 2] >> 6) << 3)) * dX;
    denom = speedX + ((gSineTable[(angle << 2) + 256] >> 6) << 3);
    if (denom < 0) {
      denom = -denom;
    }
    targetY = __divsi3(num, denom);

    if (targetY < distY - 0x800) {
      if (speedX > 0) {
        angle += 3;
      } else {
        angle -= 3;
      }
    } else if (targetY > distY) {
      if (speedX > 0) {
        angle -= 3;
      } else {
        angle += 3;
      }
    }
    rocket->angle = angle;
  }

  qX += rocket->speedX;
  qY += rocket->speedY;

  if (rocket->timer > 16) {
    s16 speed = rocket->speed;
    rocket->speedX += (speed * (gSineTable[(angle << 2) + 256] >> 6)) >> 8;
    rocket->speedY += (speed * (gSineTable[angle << 2] >> 6)) >> 8;
  }

  rocket->qX = qX;
  rocket->qY = qY;

  screenX = qX >> 8;
  screenY = qY >> 8;

  coll = sub_800BF10(s, screenX, screenY, &gStagePlayer);
  if (gNumSingleplayerCharacters == 2) {
    coll |= sub_800BF10(s, screenX, screenY, &gStagePartner);
  }
  if (coll != 0) {
    sub_8017540(qX + (((gSineTable[(angle << 2) + 256] >> 6) * 0x1500) >> 8),
                qY + (((gSineTable[angle << 2] >> 6) * 0x1500) >> 8));
    TaskDestroy(gCurTask);
    return;
  }

  screenX -= gStageCamera.x;
  screenY -= gStageCamera.y;

  {
    u32 rnd = gPseudoRandom = MK_PRNG(gPseudoRandom);
    s32 thrust = (rnd & 0x3FF) - 0x1A00;
    CreateBrakingDustEffect((qX + (((gSineTable[(angle << 2) + 256] >> 6) * thrust) >> 8)) >> 8,
                            (qY + (((gSineTable[angle << 2] >> 6) * thrust) >> 8)) >> 8);
  }

  if ((u16)(screenX + 32) > 0x12F || (u16)(screenY + 64) > 0x11F) {
    TaskDestroy(gCurTask);
    return;
  }

  rocket->timer++;
  tf->x = screenX;
  tf->y = screenY;
  tf->rotation = (((u8)(angle + 128 + (tf->width < 0 ? 128 : 0))) << 2) & 0x3FF;

  s->frameFlags = SPRITE_PRIORITY(2);
  s->frameFlags |= (u8)(gOamMatrixIndex++ | 0x20);

  UpdateSpriteAnimation(s);
  TransformSprite(s, tf);
  DisplaySprite(s);
}

/** MKSpawnPiece, 0x0804F488: spawns one of the five spinning wreck pieces when Mecha Knuckles breaks apart. */
struct Task *MKSpawnPiece(struct MechaKnuckles *boss, s32 pieceId) {
  struct Task *t = TaskCreate(CODE(Task_MKPiece), sizeof(struct MKPiece), 0x4001, 0, CODE(TaskDestructor_MKPiece));
  struct MKPiece *piece = TASK_DATA(t);
  struct Sprite *s = &piece->s;
  struct SpriteTransform *tf = &piece->transform;
  const struct MechaKnucklesPieceInfo *info = &gUnknown_084A7444[pieceId];
  u32 rnd;

  s->graphics.dest = VramMalloc(info->tiles);
  s->graphics.anim = info->anim;
  s->variant = info->variant;
  s->oamFlags = SPRITE_OAM_ORDER(19);
  s->frameFlags = SPRITE_PRIORITY(2);

  piece->qX = (boss->originX << 8) + boss->qX;
  piece->qY = (boss->originY << 8) + boss->qY;

  rnd = gPseudoRandom = MK_PRNG(gPseudoRandom);
  piece->speedX = ((rnd & 0x7FF00) >> 8) - 0x400;

  rnd = gPseudoRandom = MK_PRNG(rnd);
  piece->speedY = -0x200 - ((rnd & 0x1FF00) >> 8);
  piece->accelX = 0;

  rnd = gPseudoRandom = MK_PRNG(rnd);
  piece->accelY = 42 - ((rnd & 0x1F00) >> 8);
  piece->timer = 0;

  rnd = gPseudoRandom = MK_PRNG(rnd);
  piece->angle = rnd >> 8;

  rnd = gPseudoRandom = MK_PRNG(rnd);
  piece->rotSpeed = ((rnd & 0xFFF00) >> 8) - 0x800;

  s->graphics.size = 0;
  s->prevVariant = 0xFF;
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;

  tf->rotation = 0;
  tf->width = 256;
  tf->height = 256;
  tf->x = 0;
  tf->y = 0;

  return t;
}

/** Task_MKPiece, 0x0804F5FC: moves and spins a wreck piece off the screen, slowing its spin to a stop. */
void Task_MKPiece(void) {
  struct MKPiece *piece = TASK_DATA(gCurTask);
  struct Sprite *s = &piece->s;
  struct SpriteTransform *tf = &piece->transform;
  s32 screenX;
  s32 screenY;

  piece->qX += piece->speedX;
  piece->qY += piece->speedY;
  piece->speedX += piece->accelX;
  piece->speedY += piece->accelY;
  piece->angle += piece->rotSpeed;

  if (piece->rotSpeed != 0) {
    if (piece->rotSpeed > 0) {
      piece->rotSpeed -= 8;
      if (piece->rotSpeed < 0) {
        piece->rotSpeed = 0;
      }
    }
    if (piece->rotSpeed < 0) {
      piece->rotSpeed += 8;
      if (piece->rotSpeed > 0) {
        piece->rotSpeed = 0;
      }
    }
  }

  screenX = (piece->qX >> 8) - gStageCamera.x;
  screenY = (piece->qY >> 8) - gStageCamera.y;

  if ((u32)(screenX + 32) > 0x12F || screenY > 223) {
    TaskDestroy(gCurTask);
    return;
  }

  tf->x = screenX;
  tf->y = screenY;
  tf->rotation = piece->angle >> 6;

  s->frameFlags &= ~0x1F;
  s->frameFlags |= (u8)(gOamMatrixIndex++ | 0x20);

  UpdateSpriteAnimation(s);
  TransformSprite(s, tf);
  DisplaySprite(s);
}

/** MKState0Init, 0x0804F708: locks the camera bounds to the arena and makes Mecha Knuckles visible. */
void MKState0Init(struct MechaKnuckles *boss, struct StagePlayer *p) {
  gStageCamera.maxX = boss->originX + 240;
  gStageCamera.minY = gStageCamera.y;
  gStageCamera.maxY = gStageCamera.y + 160;
#ifndef MATCHING
  extern void sa_ach_arena_enter(void);
  sa_ach_arena_enter();
#endif
  boss->flags |= MK_FLAG_DRAW_BODY;
}

/** MKState1Init, 0x0804F72C: stops the player and locks their controls once they enter the arena. */
void MKState1Init(struct MechaKnuckles *boss, struct StagePlayer *p) {
  gStageCamera.minX = gStageCamera.x;
  p->speedGroundX = 0;
  p->speedAirX = 0;
  p->speedAirY = 0;
  p->moveState |= MOVESTATE_IGNORE_INPUT;
  p->moveState &= ~1;
  p->unk38 = 0;
  p->unk3A = 0;
}

/** MKStub01, 0x0804F754: unused state init callback. */
void MKStub01(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKStub02, 0x0804F758: unused state update callback. */
void MKStub02(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKState2Init, 0x0804F75C: plays the boss music and puts the player in their startled pose. */
void MKState2Init(struct MechaKnuckles *boss, struct StagePlayer *p) {
  p->unk40 = 39;
  p->moveState |= 0x800000;
  gUnknown_03005040[1] = 17;
}

/** MKStub03, 0x0804F77C: unused state init callback. */
void MKStub03(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKPlayJumpSfx, 0x0804F780: plays Mecha Knuckles' jump sound effect. */
void MKPlayJumpSfx(struct MechaKnuckles *boss, struct StagePlayer *p) {
  m4aSongNumStart(116);
}

/** MKStub04, 0x0804F78C: unused state init callback. */
void MKStub04(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKStub05, 0x0804F790: unused state init callback. */
void MKStub05(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKStub06, 0x0804F794: unused state init callback. */
void MKStub06(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKStub06b, 0x0804F798: unused state init callback. */
void MKStub06b(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKPlaySpinChargeSfx, 0x0804F79C: plays the spin dash charge sound effect. */
void MKPlaySpinChargeSfx(struct MechaKnuckles *boss, struct StagePlayer *p) {
  m4aSongNumStart(109);
}

/** MKPlaySpinReleaseSfx, 0x0804F7A8: plays the spin dash release sound effect. */
void MKPlaySpinReleaseSfx(struct MechaKnuckles *boss, struct StagePlayer *p) {
  m4aSongNumStart(110);
}

/** MKStub07, 0x0804F7B4: unused state init callback. */
void MKStub07(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKStub08, 0x0804F7B8: unused state init callback. */
void MKStub08(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKStub09, 0x0804F7BC: unused state init callback. */
void MKStub09(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKRocketFireInit, 0x0804F7C0: spawns the rocket, plays its launch sound, and shakes the screen. */
void MKRocketFireInit(struct MechaKnuckles *boss, struct StagePlayer *p) {
  MKSpawnRocket(boss);
  m4aSongNumStart(200);
  CreateScreenShake(0x200, 16, 0x100, -1, 0x80);
  CreateScreenShake(0x400, 16, 0x80, -1, 0x40);
}

/** MKState17Init, 0x0804F800: halves knockback acceleration when the hit brings Mecha Knuckles to phase 2. */
void MKState17Init(struct MechaKnuckles *boss, struct StagePlayer *p) {
  if (boss->hp == boss->phase2Hp) {
    boss->accelX >>= 1;
    boss->accelY >>= 1;
  }
}

/** MKState18Init, 0x0804F82C: switches to phase 2 and starts phase 2's music when at the phase 2 threshold. */
void MKState18Init(struct MechaKnuckles *boss, struct StagePlayer *p) {
  if (boss->hp == boss->phase2Hp) {
    boss->phase = 1;
    gUnknown_03005040[1] = 18;
  }
}

/** MKState19Init, 0x0804F854: awards 1000 points and grants a 1-UP if a 50,000-point boundary is crossed. */
void MKState19Init(struct MechaKnuckles *boss, struct StagePlayer *p) {
  u32 prevScore = gUnknown_03005030;
  gUnknown_03005030 = prevScore + 1000;
  if (Div((s32)(prevScore + 1000), 50000) != Div((s32)prevScore, 50000) && gGameMode == 0) {
#ifndef MATCHING
    // with the bugs fixed the lives stop at 255, where the cartridge's go round to 0 (fixes.js lifeMore)
    extern int sa_fixes_life_more(int lives);
    gUnknown_03005024 = sa_fixes_life_more(gUnknown_03005024);
#else
    gUnknown_03005024++;
#endif
  }
}

/** MKStub10, 0x0804F8A0: unused state init callback. */
void MKStub10(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKStub11, 0x0804F8A4: unused state init callback. */
void MKStub11(struct MechaKnuckles *boss, struct StagePlayer *p) {
}

/** MKState21Init, 0x0804F8A8: opens the arena right bound and brings Eggman in from the right in the Eggmobile. */
void MKState21Init(struct MechaKnuckles *boss, struct StagePlayer *p) {
  struct StageCamera *cam = &gStageCamera;
  boss->qX = 136 << 9;
  boss->qY = -100 << 8;
  cam->maxX = gRefCollision->pxWidth;
  boss->body.frameFlags &= ~SPRITE_FLIP_X;
  boss->arm.frameFlags &= ~SPRITE_FLIP_X;
  boss->arm.graphics.anim = 694;
  boss->arm.variant = 3;
  boss->arm.prevVariant = 0xFF;
  boss->flags |= MK_FLAG_DRAW_ARM;
}

/** MKState23Init, 0x0804F900: switches Eggman to his turning animation in the Eggmobile. */
void MKState23Init(struct MechaKnuckles *boss, struct StagePlayer *p) {
  boss->body.frameFlags &= ~SPRITE_FLIP_X;
  boss->arm.graphics.anim = 694;
  boss->arm.variant = 9;
  boss->arm.prevVariant = 0xFF;
}

/** MKState24Init, 0x0804F928: flips the Eggmobile right and starts Eggman's escape animation. */
void MKState24Init(struct MechaKnuckles *boss, struct StagePlayer *p) {
  boss->body.frameFlags |= SPRITE_FLIP_X;
  boss->arm.graphics.anim = 694;
  boss->arm.variant = 6;
  boss->arm.prevVariant = 0xFF;
}

/** MKState2Update, 0x0804F950: transitions from state 2 into state 3 after one frame. */
bool32 MKState2Update(struct MechaKnuckles *boss, struct StagePlayer *p) {
  boss->nextState = 3;
  return FALSE;
}

/** MKState3Update, 0x0804F95C: waits for Mecha Knuckles' rising animation to finish, then enters state 4. */
bool32 MKState3Update(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->body.frameFlags & SPRITE_FLAG_ANIM_OVER) {
    boss->nextState = 4;
    stay = FALSE;
  }
  return stay;
}

/** MKState4Update, 0x0804F97C: waits for the player's startled pose to finish, restores control, and starts the
 *  fight. */
bool32 MKState4Update(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (p->bodySprite->s.frameFlags & SPRITE_FLAG_ANIM_OVER) {
    boss->nextState = 5;
    stay = FALSE;
    p->moveState &= ~MOVESTATE_IGNORE_INPUT;
    p->unk38 |= gUnknown_030060E0[0] | gUnknown_030060E0[1];
    p->moveState &= ~0x800000;
    p->unk40 = 0;
  }
  return stay;
}

/** MKTimerAttackUpdate, 0x0804F9D4: counts down the timer and picks the next attack when it expires. */
bool32 MKTimerAttackUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->timer-- <= 0) {
    boss->nextState = MKChooseAttack(boss, p);
    stay = FALSE;
  }
  return stay;
}

/** MKJumpApexUpdate, 0x0804FA04: transitions from rising jump to gliding once vertical speed reaches zero. */
bool32 MKJumpApexUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->speedY >= 0) {
    boss->nextState = 7;
    stay = FALSE;
  }
  return stay;
}

/** MKLandUpdate, 0x0804FA20: waits until Mecha Knuckles lands on the floor, then enters the landing state. */
bool32 MKLandUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->flags & MK_FLAG_GROUNDED) {
    boss->nextState = 9;
    stay = FALSE;
  }
  return stay;
}

/** MKAnimOverAttackUpdate, 0x0804FA3C: waits for the current animation to finish, then picks the next attack. */
bool32 MKAnimOverAttackUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->body.frameFlags & SPRITE_FLAG_ANIM_OVER) {
    boss->nextState = MKChooseAttack(boss, p);
    stay = FALSE;
  }
  return stay;
}

/** MKState10Update, 0x0804FA68: picks the next attack once Mecha Knuckles' deflect animation finishes. */
bool32 MKState10Update(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->body.frameFlags & SPRITE_FLAG_ANIM_OVER) {
    boss->nextState = MKChooseAttack(boss, p);
    stay = FALSE;
  }
  return stay;
}

/** MKSpinChargeUpdate, 0x0804FA94: counts down the spin dash charge timer before releasing. */
bool32 MKSpinChargeUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->timer-- <= 0) {
    boss->nextState = 12;
    stay = FALSE;
  }
  return stay;
}

/** MKSpinDashUpdate, 0x0804FABC: dashes across the arena until hitting either wall. */
bool32 MKSpinDashUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->flags & (MK_FLAG_WALL_LEFT | MK_FLAG_WALL_RIGHT)) {
    boss->nextState = 5;
    stay = FALSE;
  }
  return stay;
}

/** MKPunchWindupUpdate, 0x0804FADC: waits for the punch wind-up animation, then swings. */
bool32 MKPunchWindupUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->body.frameFlags & SPRITE_FLAG_ANIM_OVER) {
    boss->nextState = 14;
    stay = FALSE;
  }
  return stay;
}

/** MKPunchUpdate, 0x0804FAFC: waits for the punch animation, then picks the next attack. */
bool32 MKPunchUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->body.frameFlags & SPRITE_FLAG_ANIM_OVER) {
    boss->nextState = MKChooseAttack(boss, p);
    stay = FALSE;
  }
  return stay;
}

/** MKRocketWindupUpdate, 0x0804FB28: waits for the rocket wind-up animation, then fires. */
bool32 MKRocketWindupUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->body.frameFlags & SPRITE_FLAG_ANIM_OVER) {
    boss->nextState = 16;
    stay = FALSE;
  }
  return stay;
}

/** MKRocketRecoverUpdate, 0x0804FB48: waits for the rocket recoil animation, then picks the next attack. */
bool32 MKRocketRecoverUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->body.frameFlags & SPRITE_FLAG_ANIM_OVER) {
    boss->nextState = MKChooseAttack(boss, p);
    stay = FALSE;
  }
  return stay;
}

/** MKHitAirUpdate, 0x0804FB74: falls back after taking a hit, exploding at the phase 2 threshold until landing. */
bool32 MKHitAirUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->hp == boss->phase2Hp) {
    MKExplode(boss);
  }
  if (boss->flags & MK_FLAG_GROUNDED) {
    boss->nextState = 18;
    stay = FALSE;
  }
  return stay;
}

/** MKPhase2StartUpdate, 0x0804FBB0: plays the phase-transition animation with explosions, then picks an attack. */
bool32 MKPhase2StartUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (boss->hp == boss->phase2Hp) {
    MKExplode(boss);
  }
  if (boss->body.frameFlags & SPRITE_FLAG_ANIM_OVER) {
    boss->nextState = MKChooseAttack(boss, p);
    stay = FALSE;
  }
  return stay;
}

/** MKDefeatFallUpdate, 0x0804FBF4: falls smoking after the final hit, bouncing off arena walls until landing. */
bool32 MKDefeatFallUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  MKExplode(boss);
  if (boss->flags & MK_FLAG_WALL_LEFT) {
    boss->speedX = -boss->speedX;
  }
  if (boss->flags & MK_FLAG_WALL_RIGHT) {
    boss->speedX = -boss->speedX;
  }
  if (boss->flags & MK_FLAG_GROUNDED) {
    boss->nextState = 20;
    stay = FALSE;
  }
  return stay;
}

/** MKDefeatLieUpdate, 0x0804FC44: lies smoking on the arena floor while its timer counts down. */
bool32 MKDefeatLieUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  MKExplode(boss);
  if (boss->timer-- <= 0) {
    boss->nextState = 21;
    stay = FALSE;
  }
  return stay;
}

/** MKDefeatBreakUpdate, 0x0804FC70: waits for the next explosion, then shatters Mecha Knuckles into five pieces. */
bool32 MKDefeatBreakUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;
  if (MKExplode(boss)) {
    boss->nextState = 22;
    stay = FALSE;
    MKSpawnPiece(boss, 0);
    MKSpawnPiece(boss, 1);
    MKSpawnPiece(boss, 2);
    MKSpawnPiece(boss, 3);
    MKSpawnPiece(boss, 4);
#ifndef MATCHING
    // with the bugs fixed the sixth piece flies off too, which the table has and the cartridge never makes
    // (mechaknuckles.js)
    extern int sa_fixes_on(void);
    if (sa_fixes_on()) MKSpawnPiece(boss, 5);
#endif
  }
  return stay;
}

/** MKEggMobileArriveUpdate, 0x0804FCB8: opens the arena left bound and flies Eggman in until fully onscreen. */
bool32 MKEggMobileArriveUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  bool32 stay = TRUE;

  if (gStageCamera.minX < gStageCamera.maxX - 240) {
    gStageCamera.minX++;
  }
  if (gStageCamera.minX < gStageCamera.x) {
    gStageCamera.minX = gStageCamera.x;
  }

  if ((boss->originX + (boss->qX >> 8) + 32) <= (gStageCamera.x + 240)
      && gStageCamera.minX >= (gStageCamera.maxX - 240)) {
    boss->nextState = 23;
    stay = FALSE;
  }
  return stay;
}

/** MKEggMobileLeaveUpdate, 0x0804FD20: opens the arena left bound while Eggman flies off right and frees the task. */
bool32 MKEggMobileLeaveUpdate(struct MechaKnuckles *boss, struct StagePlayer *p) {
  if (gStageCamera.minX < gStageCamera.maxX - 240) {
    gStageCamera.minX++;
  }
  if (gStageCamera.minX < gStageCamera.x) {
    gStageCamera.minX = gStageCamera.x;
  }

  if ((boss->originX + (boss->qX >> 8)) >= (gStageCamera.maxX + 32)) {
    boss->flags &= ~(MK_FLAG_DRAW_BODY | MK_FLAG_DRAW_ARM);
    TaskDestroy(gCurTask);
  }
  return TRUE;
}

/** TaskDestructor_MechaKnuckles, 0x0804FD84: frees Mecha Knuckles' body and arm sprite tiles. */
void TaskDestructor_MechaKnuckles(struct Task *t) {
  struct MechaKnuckles *boss = TASK_DATA(t);
  VramFree(boss->body.graphics.dest);
  VramFree(boss->arm.graphics.dest);
}

/** MKClampArenaX, 0x0804FDA0: keeps Mecha Knuckles within 6 pixels inside the 240-pixel arena and flags wall
 *  hits. */
void MKClampArenaX(struct MechaKnuckles *boss) {
  s32 qX = boss->qX;
  u32 flags = boss->flags;
  s32 over;

  flags &= ~(MK_FLAG_WALL_LEFT | MK_FLAG_WALL_RIGHT);

  over = (qX >> 8) - boss->halfWidth - 6;
  if (over < 0) {
    qX -= over << 8;
    flags |= MK_FLAG_WALL_LEFT;
  }

  over = (qX >> 8) + boss->halfWidth - 234;
  if (over > 0) {
    qX -= over << 8;
    flags |= MK_FLAG_WALL_RIGHT;
  }

  boss->qX = qX;
  boss->flags = flags;
}

/** TaskDestructor_MKRocket, 0x0804FDEC: frees the rocket's sprite tiles and stops its launch sound. */
void TaskDestructor_MKRocket(struct Task *t) {
  struct Sprite *s = &((struct MKRocket *)TASK_DATA(t))->s;
  VramFree(s->graphics.dest);
  m4aSongNumStop(200);
}

/** TaskDestructor_MKPiece, 0x0804FE08: frees a wreck piece's sprite tiles. */
void TaskDestructor_MKPiece(struct Task *t) {
  struct Sprite *s = &((struct MKPiece *)TASK_DATA(t))->s;
  VramFree(s->graphics.dest);
}
