// Yukimaru on a wall: a snowman climbing a wall on Ice Mountain, throwing snowballs across at the player.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "yukimaru.h"
#include "yukimaru_wall.h"

u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));

// its sprites' tiles, each half of it, and the animations: throwing, and walking
#define TILES_YUKIMARU 8
#define ANIM_YUKIMARU_WALL 423
#define YUKIMARU_THROWING 0
#define YUKIMARU_WALKING 1
// how far it climbs a frame, in 256ths of a pixel, and the frames before it can throw again
#define YUKIMARU_SPEED 0xA0
// its sprite drawn the other way round, as it climbs one way rather than the other
#define SPRITE_FLIP_X 0x400

s32 GetTileWidthAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);
void Task_YukimaruWallThrow(void);
void Task_YukimaruWallLeft(void);

// its sprite drawn turned upside down, over the plain one
#define SPRITE_FLIP_Y 0x800
#define ANIM_YUKIMARU_WALL 423
// where its snowball leaves from, in pixels from it, and the frames before it can throw again
#define SNOWBALL_RIGHT 10
#define YUKIMARU_WALL_RELOAD 60

/** Yukimaru on a wall: its entity twice over, for its sprite and the copy it is drawn with turned upside
 *  down, how fast it climbs, where the wall has moved it across, how far it has climbed, the frames of its
 *  throw, and the frames before it can throw again. */
struct YukimaruWall {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct SpriteBase base2;
  /* 0x48 */ struct Sprite s2;
  /* 0x78 */ s16 speed;
  /* 0x7A */ s16 wallX;
  /* 0x7C */ s16 walked;
  /* 0x7E */ s16 throwTimer;
  /* 0x80 */ s16 reload;
  /* 0x82 */ u8 side;
};

/** CreateEntity_YukimaruWall, 0x08071C4C: Yukimaru on a wall's task for its entity, climbing left, and its
 *  two sprites where it is in the stage, each with its own tiles: the plain one, and the copy drawn over it
 *  turned upside down. Its first number turned by its side's way decides which way it climbs and throws. */
void CreateEntity_YukimaruWall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct YukimaruWall *yukimaru = NULL;
  struct Sprite *s;
  struct Sprite *s2;

  if ((s8)me->d[0] == 0) {
    t = TaskCreate(CODE(Task_YukimaruWall), sizeof(struct YukimaruWall), 0x2000, 0, CODE(TaskDestructor_YukimaruWall));
  } else {
    t = TaskCreate(CODE(Task_YukimaruWallLeft), sizeof(struct YukimaruWall), 0x2000, 0, CODE(TaskDestructor_YukimaruWall));
  }
  yukimaru = TASK_DATA(t);
  s = &yukimaru->s;

  yukimaru->s.graphics.dest = VramMalloc(TILES_YUKIMARU);

  yukimaru->base.regionX = regionX;
  yukimaru->base.regionY = regionY;
  yukimaru->base.me = me;
  yukimaru->base.meX = me->x;
  yukimaru->base.id = id;

  yukimaru->speed = -YUKIMARU_SPEED;
  yukimaru->wallX = 0;
  yukimaru->walked = 0;
  yukimaru->throwTimer = 0;
  yukimaru->reload = 0;
  yukimaru->side = me->d[0];

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->oamFlags = 0;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_YUKIMARU_WALL;
  s->variant = YUKIMARU_WALKING;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
  if ((s8)me->d[0] != 1) s->frameFlags |= SPRITE_FLIP_X;

  yukimaru->base2.regionX = regionX;
  yukimaru->base2.regionY = regionY;
  yukimaru->base2.me = me;
  yukimaru->base2.meX = me->x;
  yukimaru->base2.id = id;

  yukimaru->speed = -YUKIMARU_SPEED;
  yukimaru->wallX = 0;
  yukimaru->walked = 0;
  yukimaru->throwTimer = 0;

  s2 = &yukimaru->s2;
  s2->graphics.dest = VramMalloc(TILES_YUKIMARU);
  s2->x = TO_WORLD_POS(me->x, regionX);
  s2->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s2->oamFlags = 0;
  s2->graphics.size = 0;
  s2->graphics.anim = ANIM_YUKIMARU_WALL;
  s2->variant = YUKIMARU_WALKING;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant |= 0xFF;
  s2->animSpeed = SPRITE_ANIM_SPEED_1;
  s2->palId = 0;
  s2->hitboxes[0].index = -1;
  s2->frameFlags = SPRITE_PRIORITY(2);
  if ((s8)me->d[0] != 1) s2->frameFlags |= SPRITE_FLIP_X;
  UpdateSpriteAnimation(s2);
}

/** Task_YukimaruWall, 0x08072280: Yukimaru climbing a wall on its right side, kept against the wall. At
 *  either end it turns, and in between, once it can throw again, the player over it within 8 pixels across
 *  makes it stop to throw a snowball across. It goes once its place and its sprite are both off the screen,
 *  and when the player beats it. */
void Task_YukimaruWall(void) {
  struct YukimaruWall *yukimaru = TASK_DATA(gCurTask);
  struct Sprite *s = &yukimaru->s;
  struct Sprite *s2 = &yukimaru->s2;
  struct MapEntity *me = yukimaru->base.me;
  s16 placeX, placeY;
  s16 worldX, worldY;

  placeX = TO_WORLD_POS(yukimaru->base.meX, yukimaru->base.regionX);
  placeY = TO_WORLD_POS(me->y, yukimaru->base.regionY);

  yukimaru->walked += yukimaru->speed;

  worldX = placeX + yukimaru->wallX;
  worldY = placeY + (yukimaru->walked >> 8);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  if (IS_OUT_OF_DISPLAY_RANGE(placeX, placeY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, yukimaru->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  yukimaru->wallX -= EntitySensorCast(worldX, worldY, 1, -8, NULL, CODE(GetTileWidthAndRotation));

  if ((yukimaru->walked >> 8) <= (s8)me->d[1] * 8) {
    yukimaru->speed = YUKIMARU_SPEED;
  } else if ((yukimaru->walked >> 8) >= ((s8)me->d[1] + me->d[3]) * 8) {
    yukimaru->speed = -YUKIMARU_SPEED;
  } else if (yukimaru->reload != 0) {
    yukimaru->reload--;
  } else if ((gStagePlayer.x >> 8) >= worldX && (gStagePlayer.y >> 8) <= worldY + 8
             && worldY - 8 <= (gStagePlayer.y >> 8)) {
    yukimaru->reload = YUKIMARU_WALL_RELOAD;
    yukimaru->throwTimer = 0;
    s->variant = YUKIMARU_THROWING;
    s2->variant = YUKIMARU_THROWING;
    gCurTask->main = CODE(Task_YukimaruWallThrow);
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  s2->frameFlags |= SPRITE_FLIP_Y;
  DisplaySprite(s2);
  s2->frameFlags &= ~SPRITE_FLIP_Y;
}

/** TaskDestructor_YukimaruWall, 0x080727BC: Yukimaru on a wall gone, both halves' tiles given back. */
void TaskDestructor_YukimaruWall(struct Task *t) {
  struct YukimaruWall *yukimaru = TASK_DATA(t);

  VramFree(yukimaru->s.graphics.dest);
  VramFree(yukimaru->s2.graphics.dest);
}
