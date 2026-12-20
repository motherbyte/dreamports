// The Buzzer: a wasp that flies to and fro along its stretch of the stage, turning at each end, and aims at a player
// below it. Neo Green Hill has it only when the game is set to Normal.
#include "core.h"
#include "save.h"
#include "stage_objects.h"
#include "task.h"

u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
u32 Coll_Player_Projectile(struct Sprite *s, s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);
s16 sa2__sub_8004418(s16 x, s16 y);
int Div(int num, int denom);
extern const s16 gSineTable[];

// its sprite and the tiles it takes
#define ANIM_BUZZER 403
#define TILES_BUZZER 20
// the zone that has it only on Normal
#define ZONE_NEO_GREEN_HILL 0
#define DIFFICULTY_NORMAL 0
// how far it flies a frame, in 256ths of a pixel
#define BUZZER_SPEED 0x100
// its sprite mirrored across, for flying right
#define BUZZER_X_FLIP 0x400
// how far below it it sees a player, in pixels
#define BUZZER_SIGHT 96
// its sprite's animations: flying, aiming, and turning
#define BUZZER_FLYING 0
#define BUZZER_AIMING 1
#define BUZZER_TURNING 2
// the frame of its aim it shoots on, and the frame it flies on again
#define BUZZER_SHOOTS 10
#define BUZZER_AIM_ENDS 30
// how far below its place the shot starts, in pixels
#define SHOT_BELOW 6
// the shot's sprite, at its own place in the sprites' video memory, and the share of the sine table's length it
// flies a frame
#define ANIM_BUZZER_SHOT 409
#define VRAM_BUZZER_SHOT ((void *)0x06012600)
#define SHOT_SLOWNESS 38
// how far past the screen's sides and top, and below its bottom, a shot goes before it's gone, in pixels
#define SHOT_MARGIN 40
#define SHOT_MARGIN_BELOW 40

/** The Buzzer's task: its entity and sprite, how far it has flown from its place, in 256ths of a pixel, whether it
 *  has aimed since it last turned, its speed, and how long it has aimed. */
struct Buzzer {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 flown;
  /* 0x40 */ u8 unused;
  /* 0x41 */ u8 aimed;
  /* 0x42 */ s16 speed;
  /* 0x44 */ s16 aiming;
};

/** The Buzzer's shot: its sprite, its place in the stage and its speed, in 256ths of a pixel. */
struct BuzzerShot {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 x;
  /* 0x34 */ s32 y;
  /* 0x38 */ s16 speedX;
  /* 0x3A */ s16 speedY;
  /* 0x3C */ u8 unused[4];
};

void Task_BuzzerInit(void);
void Task_801E034(void);
void Task_Buzzer_801E190(void);
void CreateBuzzerProjectile(s16 worldX, s16 worldY);
void Task_BuzzerProjectileMain(void);

/** CreateEntity_Buzzer, 0x0801DC54: the Buzzer's task for its entity, and its sprite where it is in the stage, flying
 *  left, or right when the player is already past it. In Neo Green Hill it's made only when the game is set to
 *  Normal. */
void CreateEntity_Buzzer(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  if ((gCurrentLevel >> 1) != ZONE_NEO_GREEN_HILL || gLoadedSaveGame.difficultyLevel == DIFFICULTY_NORMAL) {
    struct Task *t = TaskCreate(CODE(Task_BuzzerInit), sizeof(struct Buzzer), 0x2000, 0,
                                CODE(TaskDestructor_EntityShared));
    struct Buzzer *buzzer = TASK_DATA(t);
    struct Sprite *s = &buzzer->s;

    buzzer->base.regionX = regionX;
    buzzer->base.regionY = regionY;
    buzzer->base.me = me;
    buzzer->base.meX = me->x;
    buzzer->base.id = id;

    buzzer->unused = 0;
    buzzer->aimed = 0;
    buzzer->speed = -BUZZER_SPEED;
    buzzer->flown = 0;
    buzzer->unused = 0;

    s->x = TO_WORLD_POS(me->x, regionX);
    s->y = TO_WORLD_POS(me->y, regionY);

    SET_MAP_ENTITY_INITIALIZED(me);

    s->graphics.dest = VramMalloc(TILES_BUZZER);
    s->oamFlags = SPRITE_OAM_ORDER(18);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_BUZZER;
    s->variant = BUZZER_FLYING;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = SPRITE_PRIORITY(2);

    if ((gStagePlayer.x >> 8) >= TO_WORLD_POS(buzzer->base.meX, buzzer->base.regionX)) {
      buzzer->speed = BUZZER_SPEED;
      s->frameFlags |= BUZZER_X_FLIP;
    }

    UpdateSpriteAnimation(s);
  }
}

/** Task_BuzzerInit, 0x0801DDBC: the Buzzer flying along its stretch. At either end it turns, and while it hasn't aimed
 *  since it last turned, a player within its sight below and ahead of it, in a cone as wide as it is deep, makes it
 *  aim. Its check of which way it faces keeps only that flag of its sprite's, as the original's does. It goes once
 *  its place and its sprite are both off the screen, and when the player beats it. */
void Task_BuzzerInit(void) {
  struct Buzzer *buzzer = TASK_DATA(gCurTask);
  struct Sprite *s = &buzzer->s;
  struct MapEntity *me = buzzer->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(buzzer->base.meX, buzzer->base.regionX);
  worldY = TO_WORLD_POS(me->y, buzzer->base.regionY);

  buzzer->flown += buzzer->speed;

  worldX += buzzer->flown >> 8;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, buzzer->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  if ((buzzer->flown >> 8) <= (s8)me->d[0] * 8) {
    buzzer->speed = BUZZER_SPEED;
    s->prevVariant = 0xFF;
    s->variant = BUZZER_TURNING;
    gCurTask->main = CODE(Task_Buzzer_801E190);
    s->frameFlags |= BUZZER_X_FLIP;
  } else if ((buzzer->flown >> 8) >= ((s8)me->d[0] + me->d[2]) * 8) {
    buzzer->speed = -BUZZER_SPEED;
    s->prevVariant = 0xFF;
    s->variant = BUZZER_TURNING;
    gCurTask->main = CODE(Task_Buzzer_801E190);
    s->frameFlags &= ~BUZZER_X_FLIP;
  } else if (buzzer->aimed == 0) {
    if ((worldY <= (gStagePlayer.y >> 8)) && (worldY + BUZZER_SIGHT >= (gStagePlayer.y >> 8))) {
      s16 below = (gStagePlayer.y >> 8) - worldY;
      s32 ahead = gStagePlayer.x >> 8;
      s16 nearest;
      s16 farthest;
      ahead = worldX - ahead;
      farthest = ahead * 17 / 10;
      nearest = ahead * 10 / 17;

      if (s->frameFlags &= BUZZER_X_FLIP) {
        nearest = -nearest;
        farthest = -farthest;
      }

      if ((farthest >= below) && (nearest <= below)) {
        s->prevVariant = 0xFF;
        s->variant = BUZZER_AIMING;

        buzzer->aiming = 0;
        gCurTask->main = CODE(Task_801E034);
      }
    }
  }
}

/** Task_801E034, 0x0801E004: the Buzzer aiming where it stopped, shooting at the player on its tenth frame and flying
 *  on after its thirtieth, not to aim again until it turns. It goes as when flying, off the screen or beaten. */
void Task_801E034(void) {
  struct Buzzer *buzzer = TASK_DATA(gCurTask);
  struct Sprite *s = &buzzer->s;
  struct MapEntity *me = buzzer->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(buzzer->base.meX, buzzer->base.regionX);
  worldY = TO_WORLD_POS(me->y, buzzer->base.regionY);

  worldX += buzzer->flown >> 8;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (++buzzer->aiming == BUZZER_SHOOTS) {
    CreateBuzzerProjectile(worldX, worldY + SHOT_BELOW);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, buzzer->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (buzzer->aiming >= BUZZER_AIM_ENDS) {
    s->prevVariant = 0xFF;
    s->variant = BUZZER_FLYING;
    gCurTask->main = CODE(Task_BuzzerInit);
    buzzer->aimed = 1;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_Buzzer_801E190, 0x0801E160: the Buzzer turning at an end of its stretch, ready to aim again, and back to flying
 *  once its turn's animation ends. */
void Task_Buzzer_801E190(void) {
  struct Buzzer *buzzer = TASK_DATA(gCurTask);
  struct Sprite *s = &buzzer->s;
  struct MapEntity *me = buzzer->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(buzzer->base.meX, buzzer->base.regionX);
  worldY = TO_WORLD_POS(me->y, buzzer->base.regionY);

  worldX += buzzer->flown >> 8;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, buzzer->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  buzzer->aimed = 0;
  buzzer->unused = 0;

  if (UpdateSpriteAnimation(s) == 0) {
    s->variant = BUZZER_FLYING;
    gCurTask->main = CODE(Task_BuzzerInit);
  }

  DisplaySprite(s);
}

/** CreateBuzzerProjectile, 0x0801E290: the Buzzer's shot from its place in the stage, flying straight at where the
 *  player is, a 38th of the sine table's length across and down a frame. */
void CreateBuzzerProjectile(s16 worldX, s16 worldY) {
  struct Task *t = TaskCreate(CODE(Task_BuzzerProjectileMain), sizeof(struct BuzzerShot), 0x9000, 0, NULL);
  struct BuzzerShot *shot = TASK_DATA(t);
  struct Sprite *s = &shot->s;
  s16 angle;

  angle = sa2__sub_8004418((gStagePlayer.y >> 8) - worldY, (gStagePlayer.x >> 8) - worldX);
  shot->speedX = Div(gSineTable[angle + 256], SHOT_SLOWNESS);
  shot->speedY = Div(gSineTable[angle], SHOT_SLOWNESS);

  shot->x = worldX << 8;
  shot->y = worldY << 8;
  s->x = worldX;
  s->y = worldY;

  s->graphics.dest = VRAM_BUZZER_SHOT;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_BUZZER_SHOT;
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

/** Task_BuzzerProjectileMain, 0x0801E3AC: the Buzzer's shot flying on, hurting a player it touches, and gone once it's
 *  well off the screen. Its sprite keeps where it is on the screen, and its place in the stage is its own. */
void Task_BuzzerProjectileMain(void) {
  struct BuzzerShot *shot = TASK_DATA(gCurTask);
  struct Sprite *s = &shot->s;

  shot->x += shot->speedX;
  shot->y += shot->speedY;

  s->x = shot->x >> 8;
  s->y = shot->y >> 8;

  Coll_Player_Projectile(s, shot->s.x, shot->s.y);

  shot->s.x -= gStageCamera.x;
  shot->s.y -= gStageCamera.y;

  if ((u16)(s->x + SHOT_MARGIN) > 240 + SHOT_MARGIN * 2 || s->y + SHOT_MARGIN < 0 || s->y > 160 + SHOT_MARGIN_BELOW) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}
