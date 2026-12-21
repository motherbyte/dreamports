// The checkpoints: a post that spins when the player passes it, so a lost life starts again there, with the clock as
// it was then. In Egg Rocket they can't be seen, and shake the screen or part the rocket instead.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "stage_goal.h"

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

  if ((s8)me->d[0] <= gLastCheckpoint) {
    t = TaskCreate(CODE(Task_Checkpoint2), sizeof(struct Checkpoint), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  } else {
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

  s->graphics.dest = VramMalloc(TILES_CHECKPOINT);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_CHECKPOINT;

  if ((s8)me->d[0] <= gLastCheckpoint) {
    s->variant = 2;
  } else {
    s->variant = 0;
  }

  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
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
    if (!(gStagePlayer.moveState & MOVESTATE_IA_OVERRIDE)) {
      gLastCheckpoint = me->d[0];
      gStagePlayer.spawnX = worldX;
      gStagePlayer.spawnY = worldY - gStagePlayer.unkF;
      gStagePlayer.unk4C = gCheckpointTime;

      s->variant = 1;

      gCurTask->main = CODE(Task_Checkpoint1);
      CALL(gCurTask->main)();

      if (gCurrentLevel == LEVEL_EGG_ROCKET) {
        if (gLastCheckpoint == 1) {
          gStagePlayer.speedAirX = 0;
          gStagePlayer.speedGroundX = 0;
          CreateEggRocketLaunchScreenShakeEffect();
        }

        if (gLastCheckpoint == 2) {
          if (gGameMode == GAME_MODE_SINGLE_PLAYER) {
            gStageFlags |= STAGE_FLAG_CLOCK_STOPPED;
          }

          CreateEggRocketStageSeparation(ROCKET_SEPARATION_2);
        }

        if (gLastCheckpoint == 3) {
          if (gGameMode == GAME_MODE_SINGLE_PLAYER) {
            gStageFlags |= STAGE_FLAG_CLOCK_STOPPED;
          }

          CreateEggRocketStageSeparation(ROCKET_SEPARATION_3);
        }
      }
    }
  }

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
