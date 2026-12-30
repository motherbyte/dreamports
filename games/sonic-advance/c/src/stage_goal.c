// The goal: the sign at an act's end that spins when the player runs past it, then the run off the screen and the
// act's results. In a multiplayer game it's where the race ends, and in Egg Rocket an unseen line.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"
#include "stage_goal.h"

void TaskDestructor_EntityShared(struct Task *t);
void *CreateRoomEvent(void);
void CreateMultiplayerFinishResult(u8 sioId, u8 count);
void CreateMultiplayerFinishHandler(void);
u32 CreateStageResults(u32 rings, u32 time);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void PlayerLand(struct StagePlayer *p);
void m4aSongNumStop(u16 n);

// its sprite, and the tiles it takes
#define ANIM_GOAL 453
#define TILES_GOAL 36
// the goal's sound, and the sound of Tails flying, which stops at Egg Rocket's
#define SE_GOAL 135
#define SE_TAILS_PROPELLER_FLYING 120
// the acts whose goal is different: Ice Mountain's second, reached only from above, and Egg Rocket's, which is unseen
#define LEVEL_ICE_MOUNTAIN_2 7
#define LEVEL_EGG_ROCKET 10
// the games
#define GAME_MODE_SINGLE_PLAYER 0
#define GAME_MODE_TIME_ATTACK 1
#define GAME_MODE_RACE 2
#define GAME_MODE_MULTI_PLAYER 3
#define GAME_MODE_TEAM_PLAY 5
#define IS_SINGLE_PLAYER (gGameMode == GAME_MODE_SINGLE_PLAYER || gGameMode == GAME_MODE_TIME_ATTACK)
#define IS_MULTI_PLAYER (!IS_SINGLE_PLAYER)
// which console of a multiplayer game this is, and which team a console is on: the console's compiler reads the
// number from the serial port's control register by its bits, which the Dreamport's build reads as a halfword
#ifdef MATCHING
struct GoalSioBits {
  u16 baudRate : 2;
  u16 si : 1;
  u16 sd : 1;
  u16 id : 2;
  u16 error : 1;
  u16 enable : 1;
  u16 unused : 4;
  u16 mode : 2;
  u16 intrEnable : 1;
  u16 unused15 : 1;
  u16 data;
};
#define SIO_ID (((volatile struct GoalSioBits *)(0x04000000 + REG_SIOCNT))->id)
#else
#define SIO_ID ((u32)((REG_READ16(REG_SIOCNT) >> 4) & 3))
#endif
#define TEAM_OF(id) ((gMultiplayerConnections & (0x10 << (id))) >> ((id) + 4))
// what a player is doing
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_20 0x20
#define MOVESTATE_100 0x100
#define MOVESTATE_SPINDASH 0x400
#define MOVESTATE_IGNORE_INPUT 0x200000
#define MOVESTATE_IA_OVERRIDE 0x400000
#define MOVESTATE_800000 0x800000
// how a player looks: knocked into the air, done with the act, and running off after the goal
#define CHARSTATE_HIT_AIR 15
#define CHARSTATE_RUN_OFF 28
#define CHARSTATE_ACT_CLEAR_B 29
// a player's confusion, from a multiplayer item
#define ITEM_EFFECT_CONFUSION 0x40
// the buttons the goal holds for a player
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
// how fast a player runs off after the goal at most, and from how fast the run off starts
#define POST_GOAL_RUN_SPEED 0x480
#define RUN_OFF_SPEED 0x240
// the stage's flags: the clock stopped, no more objects made from the map, and the clock counting down
#define STAGE_FLAG_CLOCK_STOPPED 0x1
#define STAGE_FLAG_NO_NEW_OBJECTS 0x2
#define STAGE_FLAG_TIMER_REVERSED 0x4
// the camera kept from moving on as for a player who watches
#define CAMERA_SPECTATOR 0x4
// what a console tells the others when it reaches the goal
#define ROOMEVENT_TYPE_REACHED_STAGE_GOAL 7
// a minute of the clock, in frames
#define ONE_MINUTE (60 * 60)
// the rings and the clock
#define gRingCount gUnknown_03004FEC
#define gCourseTime gUnknown_03005034

/** The goal's task: its entity and sprite, the frames since it was passed, and whether the results are on their
 *  way. */
struct StageGoal {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u16 frames;
  /* 0x3E */ s8 resultsStarted;
};

/** Another console's player, as far as the goal reads it: what it's doing, and whether it has finished. */
struct GoalMultiplayerPlayer {
  /* 0x00 */ u8 filler0[0x54];
  /* 0x54 */ u16 unk54;
  /* 0x56 */ u8 filler56[6];
  /* 0x5C */ u32 unk5C;
};

/** What a console tells the others when it reaches the goal. */
struct RoomEvent_ReachedGoal {
  /* 0x00 */ u8 type;
};

/** CreateEntity_StageGoal, 0x0801F150: the goal's task for its entity, and its sprite where it is in the stage. The
 *  entity whose second number is 0 is only for a multiplayer game, and Egg Rocket's only for one player. */
void CreateEntity_StageGoal(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  if ((s8)me->d[1] == 0) {
    if (IS_SINGLE_PLAYER) {
      return;
    }
  } else if (gCurrentLevel == LEVEL_EGG_ROCKET) {
    if (IS_MULTI_PLAYER) {
      return;
    }
  }

  {
    struct Task *t = TaskCreate(CODE(Task_StageGoal), sizeof(struct StageGoal), 0x2000, 0,
                                CODE(TaskDestructor_EntityShared));
    struct StageGoal *goal = TASK_DATA(t);
    struct Sprite *s = &goal->s;

    goal->base.regionX = regionX;
    goal->base.regionY = regionY;
    goal->base.me = me;
    goal->base.meX = me->x;
    goal->base.id = id;

    s->x = TO_WORLD_POS(me->x, regionX);
    s->y = TO_WORLD_POS(me->y, regionY);

    SET_MAP_ENTITY_INITIALIZED(me);

    s->graphics.dest = VramMalloc(TILES_GOAL);
    s->oamFlags = SPRITE_OAM_ORDER(18);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_GOAL;
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->frameFlags = SPRITE_PRIORITY(2);

    UpdateSpriteAnimation(s);
  }
}

/** Whether the player past the goal has reached it: in Ice Mountain's second act from above it, in Egg Rocket over
 *  its line in a multiplayer game or with the goal inside the player's body alone, and anywhere else at once. */
#define GOAL_REACHED(worldX, worldY)                                                                                   \
  ((gCurrentLevel == LEVEL_ICE_MOUNTAIN_2 && (gStagePlayer.y >> 8) > (worldY) - 80)                                  \
   || ((IS_MULTI_PLAYER && (gCurrentLevel == LEVEL_EGG_ROCKET && (gStagePlayer.y >> 8) < (worldY)))                  \
       || (IS_SINGLE_PLAYER                                                                                            \
           && (gCurrentLevel == LEVEL_EGG_ROCKET                                                                       \
               && ((gStagePlayer.x >> 8) + gStagePlayer.bodySprite->s.hitboxes[0].left <= (worldX)                     \
                   && (gStagePlayer.x >> 8) + gStagePlayer.bodySprite->s.hitboxes[0].left                              \
                              + (gStagePlayer.bodySprite->s.hitboxes[0].right                                          \
                                 - gStagePlayer.bodySprite->s.hitboxes[0].left)                                        \
                          >= (worldX)                                                                                  \
                   && (gStagePlayer.y >> 8) + gStagePlayer.bodySprite->s.hitboxes[0].top <= (worldY)                   \
                   && (gStagePlayer.y >> 8) + gStagePlayer.bodySprite->s.hitboxes[0].top                               \
                              + (gStagePlayer.bodySprite->s.hitboxes[0].bottom                                         \
                                 - gStagePlayer.bodySprite->s.hitboxes[0].top)                                         \
                          >= (worldY)))))                                                                              \
   || !(gCurrentLevel == LEVEL_ICE_MOUNTAIN_2 || gCurrentLevel == LEVEL_EGG_ROCKET))

/** Task_StageGoal, 0x0801F268: a frame of the goal before anyone passes it. A player past it to the right who has
 *  reached it spins it. One already placed only sets it turning (Task_StageGoal3); otherwise it plays its sound, but
 *  in Egg Rocket, and the run off starts (Task_StageGoal2), for one player with the clock stopped and no more
 *  objects made from the map. In a multiplayer or team game the camera stops at it for a player who reached it, who
 *  is marked finished, and it spins once every other player of their team has finished too; a player who hasn't
 *  reached it has the camera back to the stage's end. Off the screen it goes, and an entity whose first number isn't
 *  0 is drawn. */
void Task_StageGoal(void) {
  struct StageGoal *goal;
  struct Sprite *s;
  struct GoalMultiplayerPlayer *mpp;
  s16 worldX, worldY;
  struct MapEntity *me;
  u8 i;

  TIME(0x0801F268, 0x0801F27A, IS_MULTI_PLAYER ? 0x0801F27Du : 0x0801F297u, IW);
  if (IS_MULTI_PLAYER) {
    mpp = TASK_DATA(gMultiplayerPlayerTasks[SIO_ID]);
  }

  goal = TASK_DATA(gCurTask);
  s = &goal->s;
  me = goal->base.me;

  worldX = TO_WORLD_POS(goal->base.meX, goal->base.regionX);
  worldY = TO_WORLD_POS(me->y, goal->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

#ifndef MATCHING
  if (!IS_MULTI_PLAYER) {
    TIME(0x0801F296, 0x0801F2F2, 0x0801F4A9u, IW, IW, IW, IW, IW, EW, IW, IW, IW, IW, IW, IW);
  }
#endif
  if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
    bool32 teamFinished = TRUE;

    if ((gStagePlayer.x >> 8) > worldX && GOAL_REACHED(worldX, worldY)) {
      mpp->unk5C |= 1;
      gStageCamera.maxX = worldX + 120;

      i = 0;
      if (gMultiplayerPlayerTasks[i] != NULL) {
        for (i = 0; i < 4 && gMultiplayerPlayerTasks[i] != NULL; i++) {
          struct GoalMultiplayerPlayer *other;
          if (i != SIO_ID) {
            s32 team, ownTeam;
            other = TASK_DATA(gMultiplayerPlayerTasks[i]);

            team = TEAM_OF(i);
            ownTeam = TEAM_OF(SIO_ID);

            if (team == ownTeam) {
              if (!(other->unk54 & 0x100)) {
                teamFinished = FALSE;
              }
            }
          }
        }
      }

      if (teamFinished) {
        if ((s8)gMultiplayerRanks[SIO_ID] != -1) {
          s->variant = 1;
          gCurTask->main = CODE(Task_StageGoal3);
          CALL(gCurTask->main)();
          return;
        } else {
          goto passed;
        }
      }
    } else {
      gStageCamera.maxX = gRefCollision->pxWidth;
      mpp->unk5C &= ~1;
    }
  } else if ((gStagePlayer.x >> 8) > worldX && GOAL_REACHED(worldX, worldY)) {
    if (IS_MULTI_PLAYER) {
      if ((s8)gMultiplayerRanks[SIO_ID] != -1) {
        goto spun;
      }
    } else {
      if ((s8)gMultiplayerRanks[0] != -1) {
      spun:
        s->variant = 1;
        gCurTask->main = CODE(Task_StageGoal3);
        CALL(gCurTask->main)();
        return;
      } else {
        gStageFlags |= STAGE_FLAG_CLOCK_STOPPED | STAGE_FLAG_NO_NEW_OBJECTS;
      }
    }

  passed:
    if (gCurrentLevel != LEVEL_EGG_ROCKET) {
      m4aSongNumStart(SE_GOAL);
    }

    goal->frames = 0;
    goal->resultsStarted = 0;

    s->variant = 1;
    gCurTask->main = CODE(Task_StageGoal2);
    CALL(gCurTask->main)();
    return;
  }

#ifndef MATCHING
  if (!IS_MULTI_PLAYER && (gStagePlayer.x >> 8) <= worldX) {
    TIME(0x0801F4A8, 0x0801F4B4, 0x0801F5F1u, IW);
  } else if (!IS_MULTI_PLAYER) {
    s32 px = gStagePlayer.x >> 8;
    s32 py = gStagePlayer.y >> 8;
    struct Hitbox *body = &gStagePlayer.bodySprite->s.hitboxes[0];
    TIME(0x0801F4A8, 0x0801F4B2, 0x0801F4B7u, IW);
    TIME(0x0801F4B6, 0x0801F4BE, gCurrentLevel == LEVEL_ICE_MOUNTAIN_2 ? 0x0801F4C1u : 0x0801F4CDu, IW);
    if (gCurrentLevel == LEVEL_ICE_MOUNTAIN_2) TIME(0x0801F4C0, 0x0801F4CA, 0x0801F4CDu, IW);
    TIME(0x0801F4CC, 0x0801F4CE, 0x0801F4E9u);
    TIME(0x0801F4E8, 0x0801F4EA, gCurrentLevel == LEVEL_EGG_ROCKET ? 0x0801F4EDu : 0x0801F535u);
    if (gCurrentLevel == LEVEL_EGG_ROCKET) {
      TIME(0x0801F4EC, 0x0801F4FC, px + body->left > worldX ? 0x0801F535u : 0x0801F4FFu, IW, IW);
      if (px + body->left <= worldX) {
        TIME(0x0801F4FE, 0x0801F50C, px + body->right < worldX ? 0x0801F535u : 0x0801F50Fu, IW);
        if (px + body->right >= worldX) {
          TIME(0x0801F50E, 0x0801F520, py + body->top > worldY ? 0x0801F535u : 0x0801F523u, IW, IW);
          if (py + body->top <= worldY) TIME(0x0801F522, 0x0801F532, 0x0801F535u, IW);
        }
      }
    }
    TIME(0x0801F534, 0x0801F53C, gCurrentLevel == LEVEL_ICE_MOUNTAIN_2 ? 0x0801F5F1u : 0x0801F53Fu, IW);
    if (gCurrentLevel != LEVEL_ICE_MOUNTAIN_2) TIME(0x0801F53E, 0x0801F540, 0x0801F5F1u);
  }
  TIME(0x0801F5F0, 0x0801F5FE, (u16)(s->x + 128) > 496 ? 0x0801F619u : 0x0801F601u, IW);
  if ((u16)(s->x + 128) <= 496) {
    TIME(0x0801F600, 0x0801F60A, s->y + 128 < 0 ? 0x0801F619u : 0x0801F60Du, IW);
    if (s->y + 128 >= 0) {
      TIME(0x0801F60C, 0x0801F616, s->y <= 288 ? 0x0801F631u : 0x0801F619u, IW);
    }
  }
#endif
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, goal->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else if ((s8)me->d[0] != 0) {
    TIME(0x0801F630, 0x0801F63E, 0x08004159u, EW);
    DisplaySprite(s);
  }
#ifndef MATCHING
  else {
    TIME(0x0801F630, 0x0801F638, 0x0801F641u, EW);
  }
#endif
  TIME(0x0801F640, 0x0801F64E, BACK);
}

/** Task_StageGoal2, 0x0801F650: a frame of the goal just passed. For one player: the player runs right on their own
 *  with the camera looking a little lower, no faster than the run off's speed, and after 30 frames the run off
 *  waits for them (Task_ShowResults); after 120, once they run off, the act's results. In Egg Rocket the player is
 *  held instead, Tails stops flying, and the results come after 120 frames. In a race the player is placed by how
 *  many finished first, the first one starting a minute's countdown for the others; in a multiplayer game every
 *  player not yet placed is, by whether their team won; either way the player runs right on their own, the others
 *  are told, the camera stops following, and the goal waits (Task_StageGoal4). */
void Task_StageGoal2(void) {
  struct StageGoal *goal = TASK_DATA(gCurTask);
  struct Sprite *s = &goal->s;
  struct MapEntity *me = goal->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(goal->base.meX, goal->base.regionX);
  worldY = TO_WORLD_POS(me->y, goal->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_SINGLE_PLAYER) {
    if (gCurrentLevel != LEVEL_EGG_ROCKET) {
      gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
      gStagePlayer.unk38 = DPAD_RIGHT;

      if (gStageCamera.unkE > -56) {
        gStageCamera.unkE--;
      }

      if (gStagePlayer.speedGroundX > POST_GOAL_RUN_SPEED) {
        gStagePlayer.speedGroundX = POST_GOAL_RUN_SPEED;
      }
    } else {
      gStagePlayer.moveState |= MOVESTATE_IA_OVERRIDE;
      m4aSongNumStop(SE_TAILS_PROPELLER_FLYING);
    }

    if (gCurrentLevel != LEVEL_EGG_ROCKET && goal->frames > 30 && goal->resultsStarted == 0) {
      goal->resultsStarted = 1;
      TaskCreate(CODE(Task_ShowResults), 0, 0x2000, 0, NULL);
    }

    gMultiplayerRanks[0] = 0;

    if (goal->frames++ > 120) {
      if ((s8)gStagePlayer.unk40 == CHARSTATE_RUN_OFF || gCurrentLevel == LEVEL_EGG_ROCKET) {
        TaskDestroy(gCurTask);

        CreateStageResults(gRingCount, gCourseTime);
        return;
      }
    }
  } else if (gGameMode == GAME_MODE_RACE) {
    s32 count = 0;
    u32 i;
    struct GoalMultiplayerPlayer *mpp = TASK_DATA(gMultiplayerPlayerTasks[SIO_ID]);
    gStagePlayer.itemEffect &= ~ITEM_EFFECT_CONFUSION;
    gStagePlayer.unk22 = count;

    for (i = 0; i < 4 && gMultiplayerPlayerTasks[i]; i++) {
      struct GoalMultiplayerPlayer *other = TASK_DATA(gMultiplayerPlayerTasks[i]);

      if (other->unk5C & 1) {
        ++count;
      }
    }

    CreateMultiplayerFinishResult(SIO_ID, count);
    mpp->unk5C |= 1;

    if (count == 0) {
      gStageFlags |= STAGE_FLAG_TIMER_REVERSED;
      gCourseTime = ONE_MINUTE;
    }

    gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
    gStagePlayer.unk38 = DPAD_RIGHT;

    {
      struct RoomEvent_ReachedGoal *roomEvent;
      roomEvent = CreateRoomEvent();
      roomEvent->type = ROOMEVENT_TYPE_REACHED_STAGE_GOAL;
    }

    gCurTask->main = CODE(Task_StageGoal4);

    gStageCamera.unk26 |= CAMERA_SPECTATOR;
    return;
  } else {
    s32 lost = 0;
    u32 i;
    s32 team, ownTeam;
    struct GoalMultiplayerPlayer *mpp = TASK_DATA(gMultiplayerPlayerTasks[SIO_ID]);

    gStagePlayer.itemEffect &= ~ITEM_EFFECT_CONFUSION;
    gStagePlayer.unk22 = lost;

    // the other team lost if one of its players came first
    for (i = 0; i < 4 && gMultiplayerPlayerTasks[i] != NULL; i++) {
      mpp = TASK_DATA(gMultiplayerPlayerTasks[i]);

      team = TEAM_OF(i);
      ownTeam = TEAM_OF(SIO_ID);

      if (team != ownTeam) {
        if ((s8)gMultiplayerRanks[i] == 0) {
          lost = 1;
          break;
        }
      }
    }

    for (i = 0; i < 4; i++) {
      struct Task *t = gMultiplayerPlayerTasks[i];
      if (t == NULL) {
        break;
      }

      if ((s8)gMultiplayerRanks[i] == -1) {
        mpp = TASK_DATA(gMultiplayerPlayerTasks[i]);

        team = TEAM_OF(i);
        ownTeam = TEAM_OF(SIO_ID);

        if (team == ownTeam) {
          CreateMultiplayerFinishResult(i, lost);
        } else {
          CreateMultiplayerFinishResult(i, lost ^ 1);
        }
      }
    }

    gStageFlags |= STAGE_FLAG_TIMER_REVERSED;
    gCourseTime = ONE_MINUTE;

    gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
    gStagePlayer.unk38 = DPAD_RIGHT;

    {
      struct RoomEvent_ReachedGoal *roomEvent;
      roomEvent = CreateRoomEvent();
      roomEvent->type = ROOMEVENT_TYPE_REACHED_STAGE_GOAL;
    }

    gCurTask->main = CODE(Task_StageGoal4);

    gStageCamera.unk26 |= CAMERA_SPECTATOR;
    return;
  }

  if ((s8)me->d[0] != 0) {
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** Task_StageGoal3, 0x0801F9F8: a frame of the goal once a multiplayer game's player has been placed: an entity
 *  whose first number isn't 0 turns, showing its other side once the player is 32 pixels past it in a multiplayer
 *  game, and is drawn. */
void Task_StageGoal3(void) {
  struct StageGoal *goal = TASK_DATA(gCurTask);
  struct Sprite *s = &goal->s;
  struct MapEntity *me = goal->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(goal->base.meX, goal->base.regionX);
  worldY = TO_WORLD_POS(me->y, goal->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME(0x0801F9F8, 0x0801FA3C, (s8)me->d[0] == 0 ? 0x0801FA69 : 0x0801FA3F, IW, IW, IW, IW, IW, (u32)me, IW, IW, IW, IW, IW, (u32)me);
  if ((s8)me->d[0] != 0) {
#ifndef MATCHING
    TIME(0x0801FA3E, 0x0801FA44, IS_MULTI_PLAYER ? 0x0801FA47 : 0x0801FA5D, IW);
    if (IS_MULTI_PLAYER) {
      TIME(0x0801FA46, 0x0801FA52, worldX + 32 <= (gStagePlayer.x >> 8) ? 0x0801FA55 : 0x0801FA5D, IW);
      if (worldX + 32 <= (gStagePlayer.x >> 8)) TIME(0x0801FA54, 0x0801FA5A, 0x0801FA5D, IW);
    }
    TIME(0x0801FA5C, 0x0801FA60, 0x080034CD);
#endif
    if (IS_MULTI_PLAYER && worldX + 32 <= (gStagePlayer.x >> 8)) {
      s->variant = 2;
    }

    UpdateSpriteAnimation(s);
    TIME(0x0801FA62, 0x0801FA66, 0x08004159);
    DisplaySprite(s);
  }
  TIME(0x0801FA68, 0x0801FA6C, BACK);
}

/** Task_StageGoal4, 0x0801FA88: a frame of a multiplayer game's goal, waiting until the player is placed. The
 *  player then walks to their place past it, 32 pixels for each place and each finished player of their team. Once
 *  there they stop, facing back, done with the act. When every other player has finished, or in a multiplayer or
 *  team game, those not yet placed are placed last, and the game's end starts (Task_StageGoal6); otherwise the goal
 *  waits for them (Task_StageGoal5). */
void Task_StageGoal4(void) {
  s32 sioId;
  struct StageGoal *goal;
  s32 finished;
  s8 unused;
  struct Sprite *s;
  struct MapEntity *me;
  s16 worldX, worldY;
  s16 place;
  s32 rank;
  u32 i;

  sioId = SIO_ID;
  finished = 0;
  goal = TASK_DATA(gCurTask);
  s = &goal->s;
  me = goal->base.me;

  worldX = TO_WORLD_POS(goal->base.meX, goal->base.regionX);
  worldY = TO_WORLD_POS(me->y, goal->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if ((s8)gMultiplayerRanks[sioId] == -1) {
    return;
  }

  rank = (s8)gMultiplayerRanks[sioId];

  if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
    u32 i;
    s32 team, ownTeam;

    for (i = 0; i < 4 && gMultiplayerPlayerTasks[i] && i != (u32)sioId; i++) {
      team = TEAM_OF(i);
      ownTeam = TEAM_OF(SIO_ID);

      if (team == ownTeam) {
        rank++;
      }
    }
  }

  place = (rank + 1) * 32;

  if ((s8)me->d[0] != 0) {
    if (worldX + 32 <= (gStagePlayer.x >> 8)) {
      s->variant = 2;
    }

    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }

  if (gStagePlayer.speedAirX > 0) {
    struct GoalMultiplayerPlayer *mpp;
    s32 zero;
    gStagePlayer.unk38 = DPAD_RIGHT;

    if (worldX + place < (gStagePlayer.x >> 8)) {
      gStagePlayer.x = (worldX + place) << 8;
      Player_TransitionCancelFlyingAndBoost(&gStagePlayer);

      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      gStagePlayer.moveState &= ~MOVESTATE_20;
      gStagePlayer.moveState &= ~MOVESTATE_SPIN_ATTACK;
      gStagePlayer.moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
      gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      gStagePlayer.moveState &= ~MOVESTATE_SPINDASH;
      gStagePlayer.moveState &= ~MOVESTATE_100;

      gStagePlayer.unk40 = CHARSTATE_HIT_AIR;

      PlayerSetHeight(&gStagePlayer, 14);
      gStagePlayer.unkE = 6;
      gStagePlayer.unkF = 14;

#ifdef MATCHING
      // the console's compiler had the place of the field in a register before the zero
      asm("mov %0, #0" : "=r"(zero) : "r"(&gStagePlayer.unk3D));
#else
      zero = 0;
#endif
      gStagePlayer.unk3D = zero;
      gStagePlayer.unk3E = gStagePlayer.unk3D;

      gStagePlayer.speedGroundX = zero;
      gStagePlayer.speedAirX = zero;

      gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
      gStagePlayer.unk38 = zero;
      gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;

      gStagePlayer.unk40 = CHARSTATE_ACT_CLEAR_B;
      gStagePlayer.moveState |= MOVESTATE_800000;

      for (i = 0; i < 4 && gMultiplayerPlayerTasks[i]; i++) {
        struct Task *t = gMultiplayerPlayerTasks[i];
        if (t == NULL) {
          break;
        }

        mpp = TASK_DATA(gMultiplayerPlayerTasks[i]);

        if (mpp->unk54 & 0x100) {
          finished++;
        }
      }

      if ((u32)finished >= i - 1 || gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
        u32 j;
        for (j = 0; j < 4 && gMultiplayerPlayerTasks[j]; j++) {
          struct Task *t = gMultiplayerPlayerTasks[j];
          if (t == NULL) {
            break;
          }

          mpp = TASK_DATA(gMultiplayerPlayerTasks[j]);

          if (!(mpp->unk5C & 1) && gGameMode != GAME_MODE_MULTI_PLAYER && gGameMode != GAME_MODE_TEAM_PLAY) {
            CreateMultiplayerFinishResult(j, i - 1);
            mpp->unk5C |= 1;

            gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
            gStagePlayer.unk38 = 0;
          }
        }

        goal->frames = 0;
        gCurTask->main = CODE(Task_StageGoal6);
        CreateMultiplayerFinishHandler();
      } else {
        gCurTask->main = CODE(Task_StageGoal5);
      }
    }
  } else {
    gStagePlayer.unk38 = DPAD_LEFT;

    if (worldX + place > (gStagePlayer.x >> 8)) {
      gStagePlayer.unk38 = DPAD_RIGHT;
    }
  }
}

/** Task_StageGoal5, 0x0801FD70: a frame of the goal waiting for the other players: an entity whose first number
 *  isn't 0 is drawn. */
void Task_StageGoal5(void) {
  struct StageGoal *goal = TASK_DATA(gCurTask);
  struct Sprite *s = &goal->s;
  struct MapEntity *me = goal->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(goal->base.meX, goal->base.regionX);
  worldY = TO_WORLD_POS(me->y, goal->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if ((s8)me->d[0] != 0) {
    DisplaySprite(s);
  }
}

/** Task_StageGoal6, 0x0801FDD0: a frame of the goal at a multiplayer game's end: an entity whose first number isn't
 *  0 turns, showing its other side once the player is 32 pixels past it, and is drawn. */
void Task_StageGoal6(void) {
  struct StageGoal *goal = TASK_DATA(gCurTask);
  struct Sprite *s = &goal->s;
  struct MapEntity *me = goal->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(goal->base.meX, goal->base.regionX);
  worldY = TO_WORLD_POS(me->y, goal->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if ((s8)me->d[0] != 0) {
    if (worldX + 32 <= (gStagePlayer.x >> 8)) {
      s->variant = 2;
    }

    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** Task_ShowResults, 0x0801FE54: waits for the player past the goal to be on the ground and fast enough, then has
 *  them land and run off, which the results wait for. */
void Task_ShowResults(void) {
  if (!(gStagePlayer.moveState & MOVESTATE_IN_AIR) && gStagePlayer.speedGroundX >= RUN_OFF_SPEED) {
    PlayerLand(&gStagePlayer);
    gStagePlayer.unk40 = CHARSTATE_RUN_OFF;
    gStagePlayer.moveState |= MOVESTATE_800000;
    TaskDestroy(gCurTask);
    return;
  }
}
