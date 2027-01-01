// The trampolines: a platform that throws a character landing on it back up, higher the faster they fell.
#include "core.h"
#include "bouncers.h"
#include "stage_objects.h"
#include "task.h"
#include "time_trampoline.h"
#include "time.h"
#include "time_told.h"

/** The trampoline's task: its entity and its sprite. */
struct Trampoline {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
};

u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void VramFree(void *addr);

// their sprites: Secret Base's and Egg Rocket's, and everywhere else's, with their sizes in tiles
#define ANIM_TRAMPOLINE 461
#define ANIM_TRAMPOLINE_2 505
#define TILES_TRAMPOLINE 24
#define TILES_TRAMPOLINE_2 30
// the zones and Chao hunts with the second trampoline
#define ZONE_SECRET_BASE 1
#define ZONE_EGG_ROCKET 5
#define LEVEL_CHAO_HUNT_B 15
#define LEVEL_CHAO_HUNT_D 17
// what the animation says once it has played to its end
#define ANIM_ENDED 0
// the sound of a bounce
#define SE_TRAMPOLINE 176
// what the solid check says of a player standing on it
#define ON_TOP 0x8
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_100 0x100
// the character thrown up, as by a spring
#define CHARSTATE_SPRING_B 21
// the games of two or more players, where a bounce keeps a character safe for half a second
#define GAME_MODE_MULTI_PLAYER 3
#define GAME_MODE_TEAM_PLAY 5
// the fastest and the slowest it throws up, in 256ths of a pixel a frame
#define BOUNCE_FASTEST (-0xAFE)
#define BOUNCE_SLOWEST (-0x3C0)

/** CreateEntity_Trampoline, 0x08074A04: the trampoline's task for its entity, with its sprite where it is in the
 *  stage, Secret Base's and Egg Rocket's in those zones and their Chao hunts. */
void CreateEntity_Trampoline(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Trampoline), sizeof(struct Trampoline), 0x2000, 0,
                              CODE(TaskDestructor_Trampoline));
  struct Trampoline *trampoline = TASK_DATA(t);
  struct Sprite *s = &trampoline->s;

  trampoline->base.regionX = regionX;
  trampoline->base.regionY = regionY;
  trampoline->base.me = me;
  trampoline->base.meX = me->x;
  trampoline->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;

  if ((gCurrentLevel >> 1) == ZONE_SECRET_BASE || gCurrentLevel == LEVEL_CHAO_HUNT_B) {
    s->graphics.dest = VramMalloc(TILES_TRAMPOLINE_2);
    s->graphics.anim = ANIM_TRAMPOLINE_2;
  } else if ((gCurrentLevel >> 1) == ZONE_EGG_ROCKET || gCurrentLevel == LEVEL_CHAO_HUNT_D) {
    s->graphics.dest = VramMalloc(TILES_TRAMPOLINE_2);
    s->graphics.anim = ANIM_TRAMPOLINE_2;
  } else {
    s->graphics.dest = VramMalloc(TILES_TRAMPOLINE);
    s->graphics.anim = ANIM_TRAMPOLINE;
  }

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

/** Task_Trampoline, 0x08074B18: a frame of the trampoline at rest: a character landing on it bounces, with its sound,
 *  and it starts to spring. Off the screen it goes. */
void Task_Trampoline(void) {
  struct Trampoline *trampoline = TASK_DATA(gCurTask);
  struct Sprite *s = &trampoline->s;
  struct MapEntity *me = trampoline->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(trampoline->base.meX, trampoline->base.regionX);
  worldY = TO_WORLD_POS(me->y, trampoline->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK_FROM(at, 0x08074B18);
  TIME_WALK(trampolineRuns, at, 0);
  if (sub_8074FB0(s, worldX, worldY)) {
    TIME_WALK(trampolineRuns, at, TIME_IF(TRAMPOLINE_BOUNCED, TRUE));
    m4aSongNumStart(SE_TRAMPOLINE);
    s->variant = 1;
    gCurTask->main = CODE(Task_Trampoline1);
  }

  TIME_WALK(trampolineRuns, at, TIME_PLACE(worldX, worldY, s->x, s->y));
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, trampoline->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(trampolineRuns, at, 0);
    return;
  } else {
    DisplaySprite(s);
    TIME_WALK(trampolineRuns, at, 0);
  }
}

/** Task_Trampoline1, 0x08074BD4: a frame of the trampoline springing: another bounce starts its spring over, and once
 *  its spring is over it is at rest again. Off the screen it goes. */
void Task_Trampoline1(void) {
  struct Trampoline *trampoline = TASK_DATA(gCurTask);
  struct Sprite *s = &trampoline->s;
  struct MapEntity *me = trampoline->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(trampoline->base.meX, trampoline->base.regionX);
  worldY = TO_WORLD_POS(me->y, trampoline->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME(0x08074BD4, 0x08074C1C, 0x08074CB9u, IW, IW, IW, IW, IW, EW, IW, IW, IW, IW, IW);
  if (TOLD(sub_8074FB0(s, worldX, worldY), TIME(0x08074C1E, 0x08074C20, !told ? 0x08074C39u : 0x08074C23u);)) {
    TIME(0x08074C22, 0x08074C26, 0x080977E5u);
    m4aSongNumStart(SE_TRAMPOLINE);
    s->variant = 1;
    s->prevVariant = 0xFF;
    TIME(0x08074C28, 0x08074C36, 0x08074C39u, IW, IW);
  }

#ifndef MATCHING
  TIME(0x08074C38, 0x08074C44, (u16)(s->x + 128) > 240 + 256 ? 0x08074C5Du : 0x08074C47u, IW);
  if ((u16)(s->x + 128) <= 240 + 256) {
    TIME(0x08074C46, 0x08074C4E, s->y + 128 < 0 ? 0x08074C5Du : 0x08074C51u, IW);
    if (s->y + 128 >= 0) TIME(0x08074C50, 0x08074C5A, s->y <= 160 + 128 ? 0x08074C81u : 0x08074C5Du, IW);
  }
#endif
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, trampoline->base.meX);
    TIME(0x08074C5C, 0x08074C66, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x08074C68, 0x08074C68, 0x08074CA7u);
    TIME(0x08074CA6, 0x08074CAE, BACK);
    return;
  } else if (TOLD(({
      TIME(0x08074C80, 0x08074C84, 0x080034CDu);
      UpdateSpriteAnimation(s);
    }), TIME(0x08074C86, 0x08074C88, told != ANIM_ENDED ? 0x08074CA1u : 0x08074C8Bu);) == ANIM_ENDED) {
    s->variant = 0;
    TIME(0x08074C8A, 0x08074C96, 0x080034CDu, IW);
    UpdateSpriteAnimation(s);

    TIME(0x08074C98, 0x08074C9E, 0x08074CA1u, IW, IW);
    gCurTask->main = CODE(Task_Trampoline);
  }

  TIME(0x08074CA0, 0x08074CA4, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08074CA6, 0x08074CAE, BACK);
}

/** sub_8074FB0, 0x08074CB8: each character landing on the trampoline thrown up in the air, uncurled, at a quarter
 *  more than the speed it fell at, but never slower than 3.75 pixels a frame nor faster than about 11, and 8 pixels up
 *  first when it wasn't falling. It says whether anyone bounced. */
bool32 sub_8074FB0(struct Sprite *s, s16 worldX, s16 worldY) {
  bool32 result = FALSE;
  s32 i;

  i = 0;
  TIME_WALK_FROM(at, 0x08074CB8);
  do {
    struct StagePlayer *p = PLAYER(i);
    s32 speedAirY = p->speedAirY;
    u32 res;

    TIME_WALK(trampolineTouchRuns, at, TIME_IF(TIME_FIRST, i == 0));
    res = sub_80096B0(s, worldX, worldY, p);

    TIME_WALK(trampolineTouchRuns, at,
              TIME_IF(TRAMPOLINE_TOUCH_ON_TOP, res & ON_TOP) | TIME_IF(TIME_MORE, i + 1 < (s8)gUnknown_03005088));
    if (res & ON_TOP) {
      s32 a;
      Player_TransitionCancelFlyingAndBoost(p);

      p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      p->moveState |= MOVESTATE_IN_AIR;
      p->moveState &= ~MOVESTATE_100;
      p->moveState &= ~MOVESTATE_SPIN_ATTACK;
      p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
      p->unkE = 6;
      p->unkF = 14;

      if (speedAirY == 0) {
        p->y -= 8 << 8;
      }

      a = (speedAirY >> 5) - (speedAirY + (speedAirY >> 2));
      p->speedAirY = a;
      TIME_WALK(trampolineTouchRuns, at,
                TIME_IF(TRAMPOLINE_TOUCH_MOVING, speedAirY != 0) | TIME_IF(TRAMPOLINE_TOUCH_TOO_FAST, p->speedAirY < BOUNCE_FASTEST)
                    | TIME_IF(TRAMPOLINE_TOUCH_TOO_SLOW, p->speedAirY > BOUNCE_SLOWEST)
                    | TIME_IF(TRAMPOLINE_TOUCH_MULTI, gGameMode == GAME_MODE_MULTI_PLAYER)
                    | TIME_IF(TRAMPOLINE_TOUCH_TEAM_PLAY, gGameMode == GAME_MODE_TEAM_PLAY)
                    | TIME_IF(TIME_MORE, i + 1 < (s8)gUnknown_03005088));

      if (p->speedAirY < BOUNCE_FASTEST) {
        p->speedAirY = BOUNCE_FASTEST;
      }

      if (p->speedAirY > BOUNCE_SLOWEST) {
        p->speedAirY = BOUNCE_SLOWEST;
      }

      p->unk40 = CHARSTATE_SPRING_B;

      if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
        p->unk1C = 30;
      }

      result = TRUE;
    }
  } while (++i < (s8)gUnknown_03005088);

  return result;
}

/** TaskDestructor_Trampoline, 0x08074DB4: the trampoline gone, its tiles given back. */
void TaskDestructor_Trampoline(struct Task *t) {
  struct Trampoline *trampoline = TASK_DATA(t);
  VramFree(trampoline->s.graphics.dest);
}
