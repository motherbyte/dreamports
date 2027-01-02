// Casino Paradise's triangle bumpers that lie down, on a floor or under a ceiling: a character touching one is curled
// up and thrown away from it, with its sound, and the bumper shakes for a moment. The upright and the big ones are in
// bumpers_b.c.
#include "core.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "bumpers_c.h"
#include "extra_hooks.h"
#include "time_bumpers_c.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
s16 sa2__sub_8004418(s16 x, s16 y);

extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])

// the tiles a lying bumper keeps in video memory for good, and its animation
#define TILES_BUMPER_TRI_HORIZONTAL ((void *)0x06012B20)
#define ANIM_BUMPER_TRI_HORIZONTAL 0x1DC
// which kind of triangle bumper a task is: lying down
#define BUMPER_TRI_HORIZONTAL 1
// a sprite turned to face left, or upside down
#define SPRITE_FLAG_X_FLIP 0x400
#define SPRITE_FLAG_Y_FLIP 0x800
// the sound of a bumper
#define SE_BUMPER_B 184
// a player's state: in the air, curled up, standing on an object, turning with its run, dead, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IA_OVERRIDE 0x400000
// the characters who fly or glide, and the pose of a character curled up
#define CHARACTER_TAILS 1
#define CHARACTER_KNUCKLES 2
#define CHARSTATE_SPIN_ATTACK 5
// the games of two or more players, where a bumper keeps a character safe for half a second
#define GAME_MODE_MULTI_PLAYER 3
#define GAME_MODE_TEAM_PLAY 5
#define SAFE_FRAMES 30
// which console of a multiplayer game this is
#define SIO_ID ((REG_READ32(REG_SIOCNT) << 26) >> 30)
// how far a curled up character's sprite sits from its middle
#define CURLED_OFFSET_X 6
#define CURLED_OFFSET_Y 9
// how fast a lying bumper throws a character, in 256ths of a pixel a frame: straight out, or out and a little left
// or right
#define LYING_STRAIGHT 0x666
#define LYING_OUT 0x5D9
#define LYING_ASIDE 0x297
// how many frames a bumper shakes after a throw
#define SHAKE_FRAMES 8

/** A triangle bumper's task, as bumpers_b.c has it: its entity, its sprite, how far it is moved from its place, in
 *  256ths of a pixel, how many frames it has shaken, and which kind it is. */
struct TriangleBumper {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u16 unk3C;
  /* 0x40 */ s32 qOffsetX;
  /* 0x44 */ s32 qOffsetY;
  /* 0x48 */ s16 unk48;
  /* 0x4A */ s16 unk4A;
  /* 0x4C */ u8 shakeFrames;
  /* 0x4D */ u8 kind;
  /* 0x4E */ u8 unk4E;
};

/** Another console's player, as far as what it's doing. */
struct MultiplayerPlayerState {
  /* 0x00 */ u8 filler0[0x5C];
  /* 0x5C */ u32 unk5C;
};

/** CreateEntity_BumperTriHorizontal, 0x08079ED8: the task of a lying triangle bumper for its entity, with its sprite
 *  where it is in the stage, upside down when its entity's first number is 0. */
void CreateEntity_BumperTriHorizontal(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Sprite *s = NULL;
  struct Task *t = TaskCreate(CODE(Task_BumperTriHorizontal), sizeof(struct TriangleBumper), 0x2000, 0, NULL);
  struct TriangleBumper *bumper = TASK_DATA(t);
  s = &bumper->s;

  bumper->base.regionX = regionX;
  bumper->base.regionY = regionY;
  bumper->base.me = me;
  bumper->base.meX = me->x;
  bumper->base.id = id;

  bumper->qOffsetX = 0;
  bumper->qOffsetY = 0;
  bumper->unk4A = 0;
  bumper->unk48 = 0;
  bumper->shakeFrames = 0;
  bumper->kind = BUMPER_TRI_HORIZONTAL;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = TILES_BUMPER_TRI_HORIZONTAL;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_BUMPER_TRI_HORIZONTAL;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  if ((s8)me->d[0] == 0) {
    s->frameFlags |= SPRITE_FLAG_Y_FLIP;
  }

  UpdateSpriteAnimation(s);
}

/** Task_BumperTriHorizontal, 0x0807A26C: a frame of a lying bumper at rest: a character touching it is thrown, and it
 *  starts to shake. Off the screen it goes. */
void Task_BumperTriHorizontal(void) {
  struct TriangleBumper *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  s->x = worldX - gStageCamera.x + (bumper->qOffsetX >> 8);
  s->y = worldY - gStageCamera.y + (bumper->qOffsetY >> 8);

  TIME_WALK_FROM(at, 0x0807A26C);
  TIME_WALK(bumperLyingTaskRuns, at, 0);
  if (BumperCheckCollAndPosC1(bumper, s, worldX, worldY)) {
    gCurTask->main = CODE(Task_BumperTriHorizontal2);
  }

  TIME_WALK(bumperLyingTaskRuns, at,
            TIME_IF(BUMPER_LYING_TASK_HIT, gCurTask->main != CODE(Task_BumperTriHorizontal))
                | TIME_PLACE(worldX, worldY, s->x, s->y));
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(bumperLyingTaskRuns, at, 0);
    return;
  }

  DisplaySprite(s);
  TIME_WALK(bumperLyingTaskRuns, at, 0);
}

/** Task_BumperTriHorizontal2, 0x0807A368: a frame of a lying bumper shaking, for 8 frames after a throw: still
 *  throwing, and drawn off its place, going round it 4 pixels away, an eighth of the turn a frame, the other way
 *  round when it faces left. Off the screen it goes. */
void Task_BumperTriHorizontal2(void) {
  struct TriangleBumper *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  if (++bumper->shakeFrames > SHAKE_FRAMES) {
    gCurTask->main = CODE(Task_BumperTriHorizontal);
  }

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

#ifndef MATCHING
  // with the bugs fixed the shake's last frame moves it across as its angle, gone once round, means: the cartridge
  // reads its cosine past the end of the sine table (bumpers.js)
  if (sa_fixes_on()) {
    if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
      s->x = worldX - gStageCamera.x + (COS((bumper->shakeFrames * 128) & 0x3FF) >> 12);
    } else {
      s->x = worldX - gStageCamera.x - (COS((bumper->shakeFrames * 128) & 0x3FF) >> 12);
    }
  } else
#endif
  if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
    s->x = worldX - gStageCamera.x + (COS(bumper->shakeFrames * 128) >> 12);
  } else {
    s->x = worldX - gStageCamera.x - (COS(bumper->shakeFrames * 128) >> 12);
  }

  s->y = worldY - gStageCamera.y + (SIN(bumper->shakeFrames * 128) >> 12);

  BumperCheckCollAndPosC1(bumper, s, worldX, worldY);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

#ifndef MATCHING
// (for the console's time: whether the console `j` has its player held by an object)
static int time_other_held(u32 j) {
  if (gMultiplayerPlayerTasks[j] == NULL) return 0;
  return (((struct MultiplayerPlayerState *)TASK_DATA(gMultiplayerPlayerTasks[j]))->unk5C & 0x4) != 0;
}
#endif
// (for the console's time: what each choice came to for the character `i`: `touched` is what its check
// gave, `rot` its angle from the bumper, `j` the console it looks at, and `more` whether there's one after it)
#define BUMPER_TIME(i, touched, rot, j, more)                                                                  \
  TIME_WALK(bumperLyingRuns, at,                                                                               \
            TIME_IF(TIME_FIRST, (i) == 0) | TIME_IF(TIME_MORE, (i) + 1 < (s8)gUnknown_03005088)                \
             | TIME_IF(BUMPER_LYING_DEAD, PLAYER_AT(i).moveState & MOVESTATE_DEAD)                             \
             | TIME_IF(BUMPER_LYING_HELD, PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE)                      \
             | TIME_IF(BUMPER_LYING_HIT, touched)                                                              \
             | TIME_IF(BUMPER_LYING_MULTI, gGameMode == GAME_MODE_MULTI_PLAYER)                                \
             | TIME_IF(BUMPER_LYING_TEAM, gGameMode == GAME_MODE_TEAM_PLAY)                                    \
             | TIME_IF(BUMPER_LYING_OTHERS, gMultiplayerPlayerTasks[0] != NULL)                                \
             | TIME_IF(BUMPER_LYING_SELF, (j) == SIO_ID) | TIME_IF(BUMPER_LYING_THEIRS, time_other_held(j))    \
             | TIME_IF(BUMPER_LYING_LAST_SLOT, (j) >= 3) | TIME_IF(BUMPER_LYING_MORE_SLOTS, (more))            \
             | TIME_IF(BUMPER_LYING_OTHER, otherSeen)                                                          \
             | TIME_IF(BUMPER_LYING_TAILS, PLAYER_AT(i).character == CHARACTER_TAILS)                          \
             | TIME_IF(BUMPER_LYING_KNUCKLES, PLAYER_AT(i).character == CHARACTER_KNUCKLES)                    \
             | TIME_IF(BUMPER_LYING_FLYING, (s8)PLAYER_AT(i).unk3D != 0)                                       \
             | TIME_IF(BUMPER_LYING_UPSIDE, s->frameFlags & SPRITE_FLAG_Y_FLIP)                                \
             | TIME_IF(BUMPER_LYING_FLAT, (u32)(rot) >= 0x200) | TIME_IF(BUMPER_LYING_LOW, (u32)(rot) < 0x100) \
             | TIME_IF(BUMPER_LYING_PAST_1EE, (u32)(rot) > 0x1EE)                                              \
             | TIME_IF(BUMPER_LYING_PAST_300, (u32)(rot) > 0x300)                                              \
             | TIME_IF(BUMPER_LYING_PAST_14, (u32)(rot) >= 0x15))
#define BUMPER_TRANSITION_TIME(i) BUMPER_TIME(i, TRUE, 0, 0, FALSE)
/** A character a bumper hits: no longer flying or gliding, and curled up, in the air and off any object. */
#define BUMP_CHARACTER(i)                                                                                    \
  {                                                                                                          \
    if ((PLAYER_AT(i).character == CHARACTER_TAILS || PLAYER_AT(i).character == CHARACTER_KNUCKLES)          \
        && (s8)PLAYER_AT(i).unk3D != 0) {                                                                    \
      Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));                                                  \
      BUMPER_TRANSITION_TIME(i);                                                                             \
      PLAYER_AT(i).unk40 = CHARSTATE_SPIN_ATTACK;                                                            \
    }                                                                                                        \
  }
#define CURL_UP(i)                                           \
  {                                                          \
    PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;       \
    PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;              \
    PLAYER_AT(i).moveState &= ~MOVESTATE_100;                \
    PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;         \
    PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR; \
                                                             \
    (&PLAYER_AT(i))->unkE = CURLED_OFFSET_X;                 \
    (&PLAYER_AT(i))->unkF = CURLED_OFFSET_Y;                 \
  }

/** BumperCheckCollAndPosC1, 0x0807A984: each character alive touching a lying bumper, where it is moved to, and not
 *  held by an object unless another console's player is, is curled up and thrown away from it by the angle from its
 *  middle: straight out from its flat side, or out and left or right from its point, with the bumper's sound, kept
 *  safe for half a second in a game of several players. It says whether anyone was thrown. */
bool32 BumperCheckCollAndPosC1(struct TriangleBumper *bumper, struct Sprite *s, s32 worldX, s32 worldY) {
  s32 i;
  bool32 result = FALSE;
  bool32 otherHeld = FALSE;
#ifndef MATCHING
  // (the same for the macro of the console's time, as the console's stack can't move a local that a macro names)
  bool32 otherSeen = FALSE;
#endif
  s32 rot;

  TIME_WALK_FROM(at, 0x0807A984);
  i = 0;
  do {
    // the character's place, put back after the check, as the original does
    s32 qTempPlayerX = PLAYER_AT(i).x;

    BUMPER_TIME(i, FALSE, 0, 0, FALSE);
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
#ifdef MATCHING
        // the same loop as below, written as a do-while that leaves by a goto: the console's compiler keeps the table
        // of players in one register only with the table taken once before the loop, and moves a loop's exit test to
        // its top when the exit is a break
        u8 j = 0;
        if (gMultiplayerPlayerTasks[0] != NULL) {
          struct Task **tasks = gMultiplayerPlayerTasks;
          do {
            if (j != SIO_ID) {
              struct MultiplayerPlayerState *mpp = TASK_DATA(tasks[j]);
              if (mpp->unk5C & 0x4) {
                otherHeld = TRUE;
              }
            }
            j++;
            if (j >= 4) goto scanned;
          } while (tasks[j] != NULL);
        }
      scanned:;
#else
        u8 j;
        for (j = 0; j < 4 && gMultiplayerPlayerTasks[j] != NULL; j++) {
          if (j != SIO_ID) {
            struct MultiplayerPlayerState *mpp = TASK_DATA(gMultiplayerPlayerTasks[j]);
            if (mpp->unk5C & 0x4) {
              otherHeld = otherSeen = TRUE;
            }
          }
          BUMPER_TIME(i, FALSE, 0, j, j < 3 && gMultiplayerPlayerTasks[j + 1] != NULL);
        }
#endif
      }

      if (!(PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE) || otherHeld) {
        if (Coll_Player_Entity_Intersection(s, worldX + (bumper->qOffsetX >> 8), worldY + (bumper->qOffsetY >> 8),
                                            &PLAYER_AT(i))) {
          BUMPER_TIME(i, TRUE, 0, 0, FALSE);
          BUMP_CHARACTER(i);

          if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
            PLAYER_AT(i).unk1C = SAFE_FRAMES;
          }

          CURL_UP(i);

          rot = sa2__sub_8004418((PLAYER_AT(i).y >> 8) - worldY - (bumper->qOffsetY >> 8),
                                 (PLAYER_AT(i).x >> 8) - worldX - (bumper->qOffsetX >> 8));

          BUMPER_TIME(i, TRUE, rot, 0, FALSE);
          if (s->frameFlags & SPRITE_FLAG_Y_FLIP) {
            // upside down: thrown up from its flat side, or down and left or right from its point
            if ((u32)rot >= 0x200) {
              PLAYER_AT(i).speedAirY = -LYING_STRAIGHT;
            } else if ((u32)rot < 0x100) {
              PLAYER_AT(i).speedAirX = +LYING_ASIDE;
              PLAYER_AT(i).speedAirY = +LYING_OUT;
            } else {
              PLAYER_AT(i).speedAirX = -LYING_ASIDE;
              PLAYER_AT(i).speedAirY = +LYING_OUT;
            }
          } else {
            // the right way up: thrown down from its flat side, or up and left or right from its point
            if ((u32)rot > 0x1EE) {
              if ((u32)rot > 0x300) {
                PLAYER_AT(i).speedAirX = +LYING_ASIDE;
                PLAYER_AT(i).speedAirY = -LYING_OUT;
              } else {
                PLAYER_AT(i).speedAirX = -LYING_ASIDE;
                PLAYER_AT(i).speedAirY = -LYING_OUT;
              }
            } else {
              if ((u32)rot < 0x15) {
                PLAYER_AT(i).speedAirX = +LYING_ASIDE;
                PLAYER_AT(i).speedAirY = -LYING_OUT;
              } else {
                PLAYER_AT(i).speedAirY = +LYING_STRAIGHT;
              }
            }
          }

          m4aSongNumStart(SE_BUMPER_B);
          BUMPER_TIME(i, TRUE, rot, 0, FALSE);

          bumper->shakeFrames = 0;
          result = TRUE;
        }
#ifndef MATCHING
        else {
          BUMPER_TIME(i, FALSE, 0, 0, FALSE);
        }
#endif
      }
    }

    PLAYER_AT(i).x = qTempPlayerX;
  } while (++i < (s8)gUnknown_03005088);

  return result;
}
