// The wall poles: a bar on a wall, a bouncy one in Neo Green Hill, that a character running into it grabs. It bends
// with them, down and back up, and throws them up into the air as a spring does, then springs back into place. They share
// their task's end with the red flag's.
#include "core.h"
#include "bouncers.h"
#include "stage_objects.h"
#include "task.h"
#include "time_red_flag_and_pole.h"

/** A wall pole's task: its entity, its sprite, the entity's second number, how far through the bend it is, how the
 *  character it holds looked as it grabbed it, and which character that is. */
struct RedFlagPole {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 data1;
  /* 0x3D */ u8 step;
  /* 0x3E */ u8 charState;
  /* 0x3F */ u8 tuggingPlayerIndex;
};

void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void VramFree(void *addr);
void *memcpy(void *, const void *, unsigned int);

/** How far the held character goes each frame of the bend, in pixels: down for the first seven, then up. */
extern const s16 gUnknown_086C8C68[15];

// the level that's Neo Green Hill's first act, as a zone, and the Chao hunt held there
#define LEVEL_TO_ZONE(level) ((level) >> 1)
#define ZONE_1 0
#define ACT_CHAO_HUNT_A 14
// the bar in Neo Green Hill and the flag elsewhere, and the tiles either takes
#define ANIM_BOUNCY_BAR 468
#define ANIM_RED_FLAG_H 470
#define TILES_WALL_POLE 12
// the sprite drawn the other way round, for a pole on a wall to the right
#define SPRITE_FLIP_X 0x400
// the sound of a pole grabbed
#define SE_POLE 175
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IA_OVERRIDE 0x400000
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
// how the character looks thrown up, and held by the pole
#define CHARSTATE_SPRING_B 21
#define CHARSTATE_POLE 31
// the two characters a pole lets past while their byte at 0x3D isn't 0
#define CHARACTER_TAILS 1
#define CHARACTER_KNUCKLES 2
// what Coll_Player_Entity_Intersection says when a character touches the sprite's box
#define COLL_TOUCHING 0x80000
// the speed up a character is thrown with, in 256ths of a pixel a frame
#define POLE_THROW_SPEED 0x780
// the steps of the bend, and the last
#define POLE_STEPS_DOWN 6
#define POLE_LAST_STEP 13

#define PLAYER_IS_ALIVE (!(gStagePlayer.moveState & MOVESTATE_DEAD))

/** CreateEntity_WallPole_Left, 0x080776F4: a pole on a wall to the left. */
void CreateEntity_WallPole_Left(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  u32 zone = (u8)LEVEL_TO_ZONE(gCurrentLevel);
  struct Task *t = TaskCreate(CODE(Task_8077C5C), sizeof(struct RedFlagPole), 0x2000, 0,
                              CODE(TaskDestructor_RedFlag));
  struct RedFlagPole *pole = TASK_DATA(t);
  struct Sprite *s = &pole->s;

  pole->base.regionX = regionX;
  pole->base.regionY = regionY;
  pole->base.me = me;
  pole->base.meX = me->x;
  pole->base.id = id;

  pole->data1 = me->d[1];
  pole->step = 0;
  pole->charState = 0;
  pole->tuggingPlayerIndex = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  if ((zone == ZONE_1) || (gCurrentLevel == ACT_CHAO_HUNT_A)) {
    s->graphics.dest = VramMalloc(TILES_WALL_POLE);
    s->graphics.anim = ANIM_BOUNCY_BAR;
    s->variant = 0;
  } else {
    s->graphics.dest = VramMalloc(TILES_WALL_POLE);
    s->graphics.anim = ANIM_RED_FLAG_H;
    s->variant = 0;
  }
  (void)zone;

  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** CreateEntity_WallPole_Right, 0x0807782C: a pole on a wall to the right, drawn the other way round. */
void CreateEntity_WallPole_Right(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  u32 zone = (u8)LEVEL_TO_ZONE(gCurrentLevel);
  struct Task *t = TaskCreate(CODE(Task_8077C5C), sizeof(struct RedFlagPole), 0x2000, 0,
                              CODE(TaskDestructor_RedFlag));
  struct RedFlagPole *pole = TASK_DATA(t);
  struct Sprite *s = &pole->s;

  pole->base.regionX = regionX;
  pole->base.regionY = regionY;
  pole->base.me = me;
  pole->base.meX = me->x;
  pole->base.id = id;

  pole->data1 = me->d[1];
  pole->step = 0;
  pole->charState = 0;
  pole->tuggingPlayerIndex = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  if ((zone == ZONE_1) || (gCurrentLevel == ACT_CHAO_HUNT_A)) {
    s->graphics.dest = VramMalloc(TILES_WALL_POLE);
    s->graphics.anim = ANIM_BOUNCY_BAR;
    s->variant = 0;
  } else {
    s->graphics.dest = VramMalloc(TILES_WALL_POLE);
    s->graphics.anim = ANIM_RED_FLAG_H;
    s->variant = 0;
  }
  (void)zone;

  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2) | SPRITE_FLIP_X;
}

/** Task_8077C5C, 0x08077964: a frame of the pole waiting, while the player is alive: a character that grabs it starts
 *  the bend. Off the screen it goes. */
void Task_8077C5C(void) {
  struct RedFlagPole *pole = TASK_DATA(gCurTask);
  struct Sprite *s = &pole->s;
  struct MapEntity *me = pole->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(pole->base.meX, pole->base.regionX);
  worldY = TO_WORLD_POS(me->y, pole->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK_FROM(at, 0x08077964);
  TIME_WALK(poleWaitRuns, at,
            TIME_IF(POLE_WAIT_DEAD, !(PLAYER_IS_ALIVE)) | TIME_PLACE(worldX, worldY, s->x, s->y));
  if (PLAYER_IS_ALIVE) {
    bool32 grabbed = sub_80781E4(pole, s, worldX, worldY);

    TIME_WALK(poleWaitRuns, at,
              TIME_IF(POLE_WAIT_GRABBED, grabbed) | TIME_PLACE(worldX, worldY, s->x, s->y));
    if (grabbed) {
      gCurTask->main = CODE(Task_8077D1C);
    }
  }

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, pole->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(poleWaitRuns, at, 0);
    return;
  }

  UpdateSpriteAnimation(s);
  TIME_WALK(poleWaitRuns, at, 0);
  DisplaySprite(s);
  TIME_WALK(poleWaitRuns, at, 0);
}

/** Task_8077D1C, 0x08077A24: a frame of the bend: the character held goes down for seven frames and back up for
 *  seven, then is let go, thrown up as by a spring at 7.5 pixels a frame, and the pole springs back. A player no longer alive
 *  lets go of it. Off the screen it goes. */
void Task_8077D1C(void) {
  s16 steps[15];
  struct RedFlagPole *pole;
  struct Sprite *s;
  struct MapEntity *me;
  s16 worldX, worldY;

  memcpy(steps, gUnknown_086C8C68, sizeof(steps));
  pole = TASK_DATA(gCurTask);
  s = &pole->s;
  me = pole->base.me;

  worldX = TO_WORLD_POS(pole->base.meX, pole->base.regionX);
  worldY = TO_WORLD_POS(me->y, pole->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, pole->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  {
    struct StagePlayer *p = PLAYER(pole->tuggingPlayerIndex);
    if (PLAYER_IS_ALIVE) {
      if (pole->step > POLE_STEPS_DOWN) {
        p->y -= steps[pole->step] << 8;
      } else {
        p->y += steps[pole->step] << 8;
      }

      if (++pole->step > POLE_LAST_STEP) {
        p->moveState |= MOVESTATE_IN_AIR;
        p->moveState &= ~MOVESTATE_100;
        p->moveState &= ~MOVESTATE_4;
        p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
        PlayerSetHeight(p, 14);
        p->unkE = 6;
        p->unkF = 14;
        p->unk40 = CHARSTATE_SPRING_B;
        p->speedAirY = -POLE_THROW_SPEED;
        p->moveState &= ~MOVESTATE_IA_OVERRIDE;

        gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;
        gCurTask->main = CODE(Task_8077E9C);
      }
    } else {
      p->moveState &= ~MOVESTATE_IA_OVERRIDE;
      gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_8077E9C, 0x08077BA4: a frame of the pole springing back, until its animation ends, when it waits again. Off
 *  the screen it goes. */
void Task_8077E9C(void) {
  u8 zone = LEVEL_TO_ZONE(gCurrentLevel);
  struct RedFlagPole *pole = TASK_DATA(gCurTask);
  struct Sprite *s = &pole->s;
  struct MapEntity *me = pole->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(pole->base.meX, pole->base.regionX);
  worldY = TO_WORLD_POS(me->y, pole->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, pole->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (UpdateSpriteAnimation(s) == 0) {
    pole->step = 0;
    s->prevVariant = 0xFF;
    if ((zone == ZONE_1) || (gCurrentLevel == ACT_CHAO_HUNT_A)) {
      s->graphics.anim = ANIM_BOUNCY_BAR;
      s->variant = 0;
    } else {
      s->graphics.anim = ANIM_RED_FLAG_H;
      s->variant = 0;
    }

    gCurTask->main = CODE(Task_8077C5C);
  }

  DisplaySprite(s);
}

// (for the console's time: what each choice came to for the character `p`, `more` whether there's one)
#define GRAB_TIME(p, more, touching)                                                                               \
  TIME_WALK(poleGrabRuns, at,                                                                                      \
            TIME_IF(TIME_FIRST, i == 0) | TIME_IF(TIME_MORE, more)                                                 \
             | TIME_IF(POLE_GRAB_TOUCHING, (touching) & COLL_TOUCHING)                                             \
             | TIME_IF(POLE_GRAB_FLIER, (p)->character == CHARACTER_TAILS || (p)->character == CHARACTER_KNUCKLES) \
             | TIME_IF(POLE_GRAB_FLYING, (s8)(p)->unk3D != 0)                                                      \
             | TIME_IF(POLE_GRAB_TURNED, s->frameFlags & SPRITE_FLIP_X)                                            \
             | TIME_IF(POLE_GRAB_NOT_ZONE_1, (u8)LEVEL_TO_ZONE(gCurrentLevel) != ZONE_1)                                                       \
             | TIME_IF(POLE_GRAB_HUNT, gCurrentLevel == ACT_CHAO_HUNT_A))

/** sub_80781E4, 0x08077EEC: whether a character grabs the pole: each one touching it, but Tails or Knuckles with their
 *  byte at 0x3D set, stops flying or boosting, with the pole's sound, and is held by it, beside the pole, facing it,
 *  as the pole starts to bend. The first one to grab it is the one it holds, and no character after it is looked at. */
bool32 sub_80781E4(struct RedFlagPole *pole, struct Sprite *s, s32 worldX, s32 worldY) {
  bool32 result = FALSE;
  u8 zone;
  s32 i;
  u8 *itemEffect;

  i = 0;
  zone = LEVEL_TO_ZONE(gCurrentLevel);
  itemEffect = &gStagePlayer.itemEffect;
  TIME_WALK_FROM(at, 0x08077EEC);
  do {
    struct StagePlayer *p = PLAYER(i);
    u32 touching;
    u8 held;

    GRAB_TIME(p, TRUE, 0);
    touching = Coll_Player_Entity_Intersection(s, worldX, worldY, p);

    GRAB_TIME(p, TRUE, touching);
    if (!(touching & COLL_TOUCHING)
        || ((p->character == CHARACTER_TAILS || p->character == CHARACTER_KNUCKLES) && ((s8)p->unk3D != 0))) {
      continue;
    }

    Player_TransitionCancelFlyingAndBoost(p);
    GRAB_TIME(p, TRUE, touching);
    m4aSongNumStart(SE_POLE);
    GRAB_TIME(p, TRUE, touching);
    p->moveState |= MOVESTATE_IA_OVERRIDE;

    held = *itemEffect | ITEM_EFFECT_HELD;
    *itemEffect = held;
    p->y = (worldY + 16) << 8;

    if (s->frameFlags & SPRITE_FLIP_X) {
      p->x = (worldX - 8) << 8;
      p->moveState &= ~MOVESTATE_FACING_LEFT;
    } else {
      p->x = (worldX + 8) << 8;
      p->moveState |= MOVESTATE_FACING_LEFT;
    }

    s->prevVariant = 0xFF;
    if ((zone == ZONE_1) || (gCurrentLevel == ACT_CHAO_HUNT_A)) {
      s->graphics.anim = ANIM_BOUNCY_BAR;
      s->variant = 1;
    } else {
      s->graphics.anim = ANIM_RED_FLAG_H;
      s->variant = 1;
    }

    pole->tuggingPlayerIndex = p->playerId;
    pole->charState = p->unk40;

    p->unk40 = CHARSTATE_POLE;

    result = TRUE;
    break;
  } while (++i < (s8)gUnknown_03005088);

  GRAB_TIME(&gStagePlayer, FALSE, 0);
  return result;
}

/** TaskDestructor_RedFlag, 0x08078040: a red flag or wall pole gone, its tiles given back. */
void TaskDestructor_RedFlag(struct Task *t) {
  struct RedFlagPole *pole = TASK_DATA(t);
  VramFree(pole->s.graphics.dest);
}
