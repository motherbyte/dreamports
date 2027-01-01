// The checkpoints: a post that spins when the player passes it, so a lost life starts again there, with the clock as
// it was then. In Egg Rocket they can't be seen, and shake the screen or part the rocket instead.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "stage_goal.h"
#include "time_objects.h"

void TaskDestructor_EntityShared(struct Task *t);
void CreateEggRocketLaunchScreenShakeEffect(void);
void CreateEggRocketStageSeparation(s16 worldY);

// its sprite, and the tiles it takes
#define ANIM_CHECKPOINT 452
#define TILES_CHECKPOINT 18
// what UpdateSpriteAnimation says when an animation has ended
#define ANIM_ENDED 0
// Egg Rocket, the act whose checkpoints are its stages
#define LEVEL_EGG_ROCKET 10
// the story's game, where the act's clock stops as the rocket parts
#define GAME_MODE_SINGLE_PLAYER 0
#define STAGE_FLAG_CLOCK_STOPPED 0x1
// a player something else holds
#define MOVESTATE_IA_OVERRIDE 0x400000
// the number of the last checkpoint passed, and the clock as it was then
#define gLastCheckpoint gUnknown_03005148
#define gCheckpointTime gUnknown_03004FE4
// where Egg Rocket's second and third parts come off, a pixel above the 58th and the 34th rows of its blocks
#define ROCKET_SEPARATION_2 (58 * 96 - 1)
#define ROCKET_SEPARATION_3 (34 * 96 - 1)

/** The checkpoint's task: its entity and its sprite. */
struct Checkpoint {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
};

/** CreateEntity_Checkpoint, 0x080214BC: the checkpoint's task for its entity, and its sprite where it is in the
 *  stage: still, or already spun for one the player has passed, which only waits to go off the screen. */
void CreateEntity_Checkpoint(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct Checkpoint *checkpoint;
  struct Sprite *s;

  TIME(0x080214BC, 0x080214E0, (s8)me->d[0] <= gLastCheckpoint ? 0x080214E3u : 0x08021505u, EW, IW);
  if ((s8)me->d[0] <= gLastCheckpoint) {
    TIME(0x080214E2, 0x080214F2, 0x08001589u);
    t = TaskCreate(CODE(Task_Checkpoint2), sizeof(struct Checkpoint), 0x2000, 0, CODE(TaskDestructor_EntityShared));
    TIME(0x080214F4, 0x080214F4, 0x08021517u);
  } else {
    TIME(0x08021504, 0x08021514, 0x08001589u);
    t = TaskCreate(CODE(Task_CheckpointMain), sizeof(struct Checkpoint), 0x2000, 0,
                   CODE(TaskDestructor_EntityShared));
  }

  checkpoint = TASK_DATA(t);

  checkpoint->base.regionX = regionX;
  checkpoint->base.regionY = regionY;
  checkpoint->base.me = me;
  checkpoint->base.meX = me->x;
  checkpoint->base.id = id;

  s = &checkpoint->s;
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  TIME(0x08021516, 0x08021556, 0x08006B55u, IW, IW, IW, IW, EW, IW, IW, EW, IW, EW, IW, EW);
  s->graphics.dest = VramMalloc(TILES_CHECKPOINT);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_CHECKPOINT;

  TIME(0x08021558, 0x08021574, (s8)me->d[0] <= gLastCheckpoint ? 0x08021577u : 0x08021595u, IW, IW, IW, IW, EW, IW);
  if ((s8)me->d[0] <= gLastCheckpoint) {
    s->variant = 2;
    TIME(0x08021576, 0x0802157C, 0x0802159Bu);
  } else {
    s->variant = 0;
    TIME(0x08021594, 0x08021598, 0x0802159Bu);
  }

  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
  TIME(0x0802159A, 0x080215C2, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x080215C4, 0x080215D0, BACK);
}

/** Task_CheckpointMain, 0x080215D8: a frame of a checkpoint not yet passed. The player inside its box passes it, or
 *  in Egg Rocket, past it to the right for the first and above it for the others, unless something else holds
 *  them: it's now the last one passed, the player starts again there, with the clock as it was, and it spins. In
 *  Egg Rocket the first shakes the screen with the player stopped, and the second and third part the rocket, the
 *  clock stopping in the story's game. Off the screen it goes, and outside Egg Rocket it's drawn. */
void Task_CheckpointMain(void) {
  struct Checkpoint *checkpoint = TASK_DATA(gCurTask);
  struct Sprite *s = &checkpoint->s;
  struct MapEntity *me = checkpoint->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(checkpoint->base.meX, checkpoint->base.regionX);
  worldY = TO_WORLD_POS(me->y, checkpoint->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

#ifndef MATCHING
  {
    // (its place across again, as the console's stack can't move a local that a macro names)
    s32 x = gStagePlayer.x >> 8, y = gStagePlayer.y >> 8, across = worldX;

    TIME(0x080215D8, 0x0802163C, gCurrentLevel == LEVEL_EGG_ROCKET ? 0x08021693u : 0x0802163Fu, IW, IW, IW, IW, IW,
         EW, IW, IW, IW, IW, IW, IW);
    if (gCurrentLevel != LEVEL_EGG_ROCKET) {
      int in = 0;

      TIME(0x0802163E, 0x0802164E, across + s->hitboxes[0].left > x ? 0x08021689u : 0x08021651u, IW, IW);
      if (worldX + s->hitboxes[0].left <= x) {
        TIME(0x08021650, 0x08021660, across + s->hitboxes[0].right < x ? 0x08021689u : 0x08021663u, IW);
        if (worldX + s->hitboxes[0].right >= x) {
          TIME(0x08021662, 0x08021674, worldY + s->hitboxes[0].top > y ? 0x08021689u : 0x08021677u, IW, IW);
          if (worldY + s->hitboxes[0].top <= y) {
            in = worldY + s->hitboxes[0].bottom >= y;
            TIME(0x08021676, 0x08021686, in ? 0x080216DFu : 0x08021689u, IW);
          }
        }
      }
      if (!in) TIME(0x08021688, 0x08021690, 0x08021781u, IW);
    } else {
      TIME(0x08021692, 0x0802169A, (s8)me->d[0] != 1 ? 0x080216C9u : 0x0802169Du, EW);
      if ((s8)me->d[0] == 1) {
        TIME(0x0802169C, 0x080216A8, x > across ? 0x080216DFu : 0x080216ABu, IW);
        if (x <= worldX) TIME(0x080216AA, 0x080216AA, 0x08021781u);
      } else {
        TIME(0x080216C8, 0x080216DC, y + gStagePlayer.unkF < worldY + 4 ? 0x080216DFu : 0x08021781u, IW, IW);
      }
    }
  }
#endif
  if ((gCurrentLevel != LEVEL_EGG_ROCKET && worldX + checkpoint->s.hitboxes[0].left <= gStagePlayer.x >> 8
       && worldX + checkpoint->s.hitboxes[0].left
                + (checkpoint->s.hitboxes[0].right - checkpoint->s.hitboxes[0].left)
              >= gStagePlayer.x >> 8
       && worldY + checkpoint->s.hitboxes[0].top <= gStagePlayer.y >> 8
       && worldY + checkpoint->s.hitboxes[0].top
                + (checkpoint->s.hitboxes[0].bottom - checkpoint->s.hitboxes[0].top)
              >= gStagePlayer.y >> 8)
      || (gCurrentLevel == LEVEL_EGG_ROCKET
          && (((s8)me->d[0] == 1 && gStagePlayer.x >> 8 > worldX)
              || ((s8)me->d[0] != 1 && (gStagePlayer.y >> 8) + gStagePlayer.unkF < worldY + 4)))) {
    TIME(0x080216DE, 0x080216E8, (gStagePlayer.moveState & MOVESTATE_IA_OVERRIDE) ? 0x08021781u : 0x080216EBu, IW);
    if (!(gStagePlayer.moveState & MOVESTATE_IA_OVERRIDE)) {
      gLastCheckpoint = me->d[0];
      gStagePlayer.spawnX = worldX;
      gStagePlayer.spawnY = worldY - gStagePlayer.unkF;
      gStagePlayer.unk4C = gCheckpointTime;

      s->variant = 1;

      gCurTask->main = CODE(Task_Checkpoint1);
      TIME(0x080216EA, 0x08021726, 0x08099845u, EW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
      TIME(0x08099844, 0x08099844, 0x08021809u);
      CALL(gCurTask->main)();
      TIME(0x08021728, 0x08021732, gCurrentLevel != LEVEL_EGG_ROCKET ? 0x08021781u : 0x08021735u, IW);

      if (gCurrentLevel == LEVEL_EGG_ROCKET) {
        TIME(0x08021734, 0x08021738, gLastCheckpoint != 1 ? 0x08021743u : 0x0802173Bu, IW);
        if (gLastCheckpoint == 1) {
          gStagePlayer.speedAirX = 0;
          gStagePlayer.speedGroundX = 0;
          TIME(0x0802173A, 0x08021740, 0x08029831u, IW, IW);
          CreateEggRocketLaunchScreenShakeEffect();
        }

        TIME(0x08021742, 0x08021746, gLastCheckpoint != 2 ? 0x08021761u : 0x08021749u, IW);
        if (gLastCheckpoint == 2) {
          TIME(0x08021748, 0x0802174E, gGameMode != GAME_MODE_SINGLE_PLAYER ? 0x0802175Bu : 0x08021751u, IW);
          if (gGameMode == GAME_MODE_SINGLE_PLAYER) {
            gStageFlags |= STAGE_FLAG_CLOCK_STOPPED;
            TIME(0x08021750, 0x08021758, 0x0802175Bu, IW, IW);
          }

          TIME(0x0802175A, 0x0802175E, 0x08028C55u);
          CreateEggRocketStageSeparation(ROCKET_SEPARATION_2);
        }

        TIME(0x08021760, 0x08021766, gLastCheckpoint != 3 ? 0x08021781u : 0x08021769u, IW);
        if (gLastCheckpoint == 3) {
          TIME(0x08021768, 0x0802176E, gGameMode != GAME_MODE_SINGLE_PLAYER ? 0x0802177Bu : 0x08021771u, IW);
          if (gGameMode == GAME_MODE_SINGLE_PLAYER) {
            gStageFlags |= STAGE_FLAG_CLOCK_STOPPED;
            TIME(0x08021770, 0x08021778, 0x0802177Bu, IW, IW);
          }

          TIME(0x0802177A, 0x0802177E, 0x08028C55u);
          CreateEggRocketStageSeparation(ROCKET_SEPARATION_3);
        }
      }
    }
  }

  TIME(0x08021780, 0x0802178C, (u16)(s->x + 128) > 240 + 256 ? 0x080217A5u : 0x0802178Fu, IW);
  TIME_RANGE(s->x, s->y, 0x0802178E, 0x08021796, 1, 0x08021798, 0x080217A2, 1, 0x080217A5u, 0x080217DDu);
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, checkpoint->base.meX);
    TIME(0x080217A4, 0x080217B2, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x080217B4, 0x080217B4, 0x080217F5u);
    TIME(0x080217F4, 0x08021802, BACK);
    return;
  }

  TIME(0x080217DC, 0x080217E6, gCurrentLevel == LEVEL_EGG_ROCKET ? 0x080217F5u : 0x080217E9u, IW);
  if (gCurrentLevel != LEVEL_EGG_ROCKET) {
    TIME(0x080217E8, 0x080217EC, 0x080034CDu);
    UpdateSpriteAnimation(s);
    TIME(0x080217EE, 0x080217F2, 0x08004159u);
    DisplaySprite(s);
  }
  TIME(0x080217F4, 0x08021802, BACK);
}

/** Task_Checkpoint1, 0x08021808: a frame of a checkpoint spinning, until its animation ends, or at once in Egg
 *  Rocket, when it stays spun. Off the screen it goes, and outside Egg Rocket it's drawn. */
void Task_Checkpoint1(void) {
  struct Checkpoint *checkpoint = TASK_DATA(gCurTask);
  struct Sprite *s = &checkpoint->s;
  struct MapEntity *me = checkpoint->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(checkpoint->base.meX, checkpoint->base.regionX);
  worldY = TO_WORLD_POS(me->y, checkpoint->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, checkpoint->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (gCurrentLevel == LEVEL_EGG_ROCKET || UpdateSpriteAnimation(s) == ANIM_ENDED) {
    s->variant = 2;
    gCurTask->main = CODE(Task_Checkpoint2);
  }

  if (gCurrentLevel != LEVEL_EGG_ROCKET) {
    DisplaySprite(s);
  }
}

/** Task_Checkpoint2, 0x080218D8: a frame of a checkpoint passed: off the screen it goes, and outside Egg Rocket
 *  it's drawn. */
void Task_Checkpoint2(void) {
  struct Checkpoint *checkpoint = TASK_DATA(gCurTask);
  struct Sprite *s = &checkpoint->s;
  struct MapEntity *me = checkpoint->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(checkpoint->base.meX, checkpoint->base.regionX);
  worldY = TO_WORLD_POS(me->y, checkpoint->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, checkpoint->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (gCurrentLevel != LEVEL_EGG_ROCKET) {
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}
