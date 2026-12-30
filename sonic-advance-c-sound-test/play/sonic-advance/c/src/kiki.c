// The Kiki: a monkey that climbs up and down its tree, faces the player, and every second time it reaches the top
// stops to throw a bomb, which bounces once, waits and blows up.
#include "core.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "malloc.h"
#include "task.h"
#include "kiki.h"

u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);
u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
u32 Coll_DamagePlayer(struct StagePlayer *p);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
int Div(int num, int denom);

// the player's own sprite, with the hitbox a blast hurts them by
extern struct PlayerSpriteInfo gUnknown_03005BE0;

// its sprite and the tiles it takes
#define ANIM_KIKI 401
#define TILES_KIKI 20
// its sprite's animations: climbing, and throwing
#define KIKI_CLIMBING 1
#define KIKI_THROWING 2
// its sprite mirrored across, for facing right, and how far that moves it left
#define KIKI_X_FLIP 0x400
#define KIKI_FACING_RIGHT_SHIFT 8
// the frames it stops for to throw, the bomb leaving its hand at the last
#define KIKI_THROW_FRAMES 14
// the bomb's sprite and its tiles, which every bomb shares, the blast's and its tiles, and a dust cloud's
#define ANIM_KIKI_BOMB 408
#define VRAM_KIKI_BOMB ((void *)0x06012580)
#define ANIM_KIKI_BLAST 402
#define TILES_KIKI_BLAST 16
#define ANIM_DUST_CLOUD 407
// the bomb's speeds, in 1/256 pixels a frame: up as it's thrown, and gained as it falls
#define BOMB_THROWN_UP -512
#define BOMB_FALLS 40
// how fast it can go across, in 1/40 pixels a frame
#define BOMB_FASTEST 60
#define BOMB_SPEED_UNIT 40
// the frames it lies on the ground before it blows up
#define BOMB_WAITS 96
// a hitbox that isn't there
#define HITBOX_INACTIVE -1

/** The Kiki's task: its entity and sprite, which way it climbs, a pixel a frame up or down, how far below its place it
 *  is, how many times it has reached the top, and the frames of its throw. */
struct Kiki {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s8 climb;
  /* 0x3D */ s8 below;
  /* 0x3E */ u8 tops;
  /* 0x3F */ u8 throwFrames;
};

/** A thrown bomb's task, and its blast's: its sprite, placed in the stage between frames, how many times it has bounced
 *  and then how long it has waited, its speeds down and across, how far across it has gone, and where from. */
struct KikiBomb {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u16 count;
  /* 0x32 */ s16 speedY;
  /* 0x34 */ s16 speedX;
  /* 0x36 */ s16 across;
  /* 0x38 */ s16 startX;
};

void Task_KikiMain(void);

/** CreateEntity_Kiki, 0x0801D3AC: the Kiki's task for its entity, climbing down from its place, and its sprite where
 *  it is in the stage. */
void CreateEntity_Kiki(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_KikiMain), sizeof(struct Kiki), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  struct Kiki *kiki = TASK_DATA(t);
  struct Sprite *s = &kiki->s;

  kiki->base.regionX = regionX;
  kiki->base.regionY = regionY;
  kiki->base.me = me;
  kiki->base.meX = me->x;
  kiki->base.id = id;

  kiki->climb = 1;
  kiki->below = 0;
  kiki->tops = 0;
  kiki->throwFrames = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_KIKI);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_KIKI;
  s->variant = KIKI_CLIMBING;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_KikiMain, 0x0801D4CC: the Kiki climbing between the top and the bottom of its stretch of tree. Every second
 *  time it reaches the top it stops to throw. It faces the player, and goes when the player beats it or its sprite is
 *  off the screen. */
void Task_KikiMain(void) {
  struct Kiki *kiki = TASK_DATA(gCurTask);
  struct Sprite *s = &kiki->s;
  struct MapEntity *me = kiki->base.me;
  s16 x, y;

  x = TO_WORLD_POS(kiki->base.meX, kiki->base.regionX);
  y = TO_WORLD_POS(me->y, kiki->base.regionY);

  kiki->below += kiki->climb;
  y += kiki->below;

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;

  if (kiki->below <= (s8)me->d[1] * 8) {
    kiki->tops++;
    kiki->climb = 1;
    if (!(kiki->tops & 1)) {
      kiki->throwFrames = 0;
      s->variant = KIKI_THROWING;
      gCurTask->main = CODE(sa2__Task_8053A38);
    }
  } else if (kiki->below >= ((s8)me->d[1] * 8 + me->d[3] * 8)) {
    kiki->climb = -1;
  }

  if (Coll_Player_Enemy_Attack(s, x, y)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, kiki->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if ((gStagePlayer.x >> 8) < x) {
    s->frameFlags &= ~KIKI_X_FLIP;
  } else {
    s->frameFlags |= KIKI_X_FLIP;
    s->x -= KIKI_FACING_RIGHT_SHIFT;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** sa2__Task_8053A38, 0x0801D650: the Kiki stopped at the top to throw. Its bomb leaves its hand at the 15th frame, and
 *  it climbs on. The player can beat it, and it goes off the screen, as while it climbs. */
void sa2__Task_8053A38(void) {
  struct Kiki *kiki = TASK_DATA(gCurTask);
  struct Sprite *s = &kiki->s;
  struct MapEntity *me = kiki->base.me;
  s16 x, y;

  x = TO_WORLD_POS(kiki->base.meX, kiki->base.regionX);
  y = TO_WORLD_POS(me->y, kiki->base.regionY);

  y += kiki->below;

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;

  if (Coll_Player_Enemy_Attack(s, x, y)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, kiki->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if ((gStagePlayer.x >> 8) < x) {
    s->frameFlags &= ~KIKI_X_FLIP;
  } else {
    s->frameFlags |= KIKI_X_FLIP;
    s->x -= KIKI_FACING_RIGHT_SHIFT;
  }

  kiki->throwFrames++;

  if (kiki->throwFrames > KIKI_THROW_FRAMES) {
    gCurTask->main = CODE(Task_KikiMain);
    s->variant = KIKI_CLIMBING;

    if (s->frameFlags & KIKI_X_FLIP) {
      CreateKikiProjectile(x - 18, y - 8);
    } else {
      CreateKikiProjectile(x + 8, y - 8);
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** CreateKikiProjectile, 0x0801D7C8: the task of a bomb thrown up from a place, across towards the player, faster the
 *  further they are. */
void CreateKikiProjectile(s16 x, s16 y) {
  struct Task *t = TaskCreate(CODE(Task_KikiProjMain), sizeof(struct KikiBomb), 0x2000, 0, NULL);
  struct KikiBomb *bomb = TASK_DATA(t);
  struct Sprite *s = &bomb->s;

  bomb->speedY = BOMB_THROWN_UP;
  bomb->count = 0;
  bomb->across = 0;
  bomb->startX = x;
  if ((gStagePlayer.x >> 8) < x) {
    bomb->speedX = -Div((x - (gStagePlayer.x >> 8)) * 400, 800);
    if (bomb->speedX < -BOMB_FASTEST) {
      bomb->speedX = -BOMB_FASTEST;
    }
  } else {
    bomb->speedX = Div(((gStagePlayer.x >> 8) - x) * 400, 800);

    if (bomb->speedX >= BOMB_FASTEST + 1) {
      bomb->speedX = BOMB_FASTEST;
    }
  }

  s->x = x;
  s->y = y;

  s->graphics.dest = VRAM_KIKI_BOMB;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_KIKI_BOMB;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
}

/** Task_KikiProjMain, 0x0801D8B4: a frame of the bomb in the air. It bounces off the ground the first time, lower, and
 *  lies there the second. It blows up where it touches the player. */
void Task_KikiProjMain(void) {
  struct KikiBomb *bomb = TASK_DATA(gCurTask);
  struct Sprite *s = &bomb->s;
  s16 x, y;

  bomb->speedY += BOMB_FALLS;
  bomb->across += bomb->speedX;

  s->x = bomb->startX + Div(bomb->across, BOMB_SPEED_UNIT);
  s->y += bomb->speedY >> 8;

  if (bomb->speedY && bomb->speedY > -1) {
    s32 delta = EntitySensorCast(s->y, s->x, 1, 8, NULL, CODE(GetTileHeightAndRotation));
    if (delta < 0) {
      s->y += delta;
      if (bomb->count == 0) {
        bomb->speedY = -(bomb->speedY >> 2);
        bomb->count += 1;
      } else {
        gCurTask->main = CODE(Task_KikiProjSplit);
        bomb->count = 0;
        bomb->speedY = 0;
      }
    }
  }

  x = s->x;
  y = s->y;
  if (Coll_Player_Projectile(s, x, y) != 0) {
    s->prevVariant = 0xFF;
    s->graphics.anim = ANIM_DUST_CLOUD;
    s->variant = 0;
    CreateKikiProjectilePiece(x, y);
    TaskDestroy(gCurTask);
    return;
  }
  s->x -= gStageCamera.x;
  s->y -= gStageCamera.y;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->x = x;
  s->y = y;
}

/** Task_KikiProjSplit, 0x0801D9C0: a frame of the bomb lying on the ground, which blows up after 96, or sooner where it
 *  touches the player. */
void Task_KikiProjSplit(void) {
  struct KikiBomb *bomb = TASK_DATA(gCurTask);
  struct Sprite *s = &bomb->s;
  s16 x, y;

  x = s->x;
  y = s->y;
  if (bomb->count++ >= BOMB_WAITS) {
    CreateKikiProjectilePiece(x, y);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Projectile(s, x, y) != 0) {
    CreateKikiProjectilePiece(x, y);
    TaskDestroy(gCurTask);
    return;
  }

  s->x -= gStageCamera.x;
  s->y -= gStageCamera.y;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  s->x = x;
  s->y = y;
}

/** CreateKikiProjectilePiece, 0x0801DA58: the task of the blast where a bomb was. */
void CreateKikiProjectilePiece(s16 x, s16 y) {
  struct Task *t = TaskCreate(CODE(Task_ProjPieceMain), sizeof(struct KikiBomb), 0x2000, 0, CODE(TaskDestructor_KikiProj));
  struct KikiBomb *blast = TASK_DATA(t);
  struct Sprite *s = &blast->s;

  blast->speedY = BOMB_THROWN_UP;
  blast->count = 0;

  if ((gStagePlayer.x >> 8) < x) {
    blast->speedX = -1;
  } else {
    blast->speedX = 1;
  }

  s->x = x;
  s->y = y;
  s->graphics.dest = VramMalloc(TILES_KIKI_BLAST);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_KIKI_BLAST;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_ProjPieceMain, 0x0801DB10: a frame of the blast, which hurts the player where it touches them and goes once its
 *  animation has ended. */
void Task_ProjPieceMain(void) {
  struct PlayerSprite2 *body = &gUnknown_03005BE0.s;
  struct KikiBomb *blast = TASK_DATA(gCurTask);
  struct Sprite *s = &blast->s;
  s16 x, y;

  x = s->x;
  y = s->y;
  if (s->hitboxes[0].index != HITBOX_INACTIVE && body->hitboxes[0].index != HITBOX_INACTIVE) {
    s32 x1, x2;
    x1 = x + s->hitboxes[0].left;
    x2 = (gStagePlayer.x >> 8) + body->hitboxes[0].left;
    if ((x1 <= x2 && x1 + (s->hitboxes[0].right - s->hitboxes[0].left) >= x2)
        || (x1 >= x2 && x2 + (body->hitboxes[0].right - body->hitboxes[0].left) >= x1)) {
      s32 y1, y2;
      y1 = y + s->hitboxes[0].top;
      y2 = (gStagePlayer.y >> 8) + body->hitboxes[0].top;
      if ((y1 <= y2 && y1 + (s->hitboxes[0].bottom - s->hitboxes[0].top) >= y2)
          || (y1 >= y2 && y2 + (body->hitboxes[0].bottom - body->hitboxes[0].top) >= y1)) {
        Coll_DamagePlayer(&gStagePlayer);
      }
    }
  }
  s->x -= gStageCamera.x;
  s->y -= gStageCamera.y;
  if (UpdateSpriteAnimation(s) == 0) {
    TaskDestroy(gCurTask);
    return;
  }
  DisplaySprite(s);
  s->x = x;
  s->y = y;
}

/** TaskDestructor_KikiProj, 0x0801DC40: a blast gone, its tiles given back. */
void TaskDestructor_KikiProj(struct Task *t) {
  struct KikiBomb *blast = TASK_DATA(t);
  VramFree(blast->s.graphics.dest);
}
