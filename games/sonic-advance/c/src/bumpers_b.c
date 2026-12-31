// Casino Paradise's triangle bumpers that stand upright, and the big ones with a slanted face: a character touching one
// is curled up and thrown away from it, with its sound, and the bumper shakes for a moment.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "bumpers_b.h"
#include "time_bumpers_b.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
s16 sa2__sub_8004418(s16 x, s16 y);
extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])
void Task_BumperTriVertical2(void);
void Task_BumperTriBig2(void);

// the tiles each kind keeps in video memory for good, and their animations
#define TILES_BUMPER_TRI_VERTICAL ((void *)0x06012CA0)
#define TILES_BUMPER_TRI_BIG ((void *)0x060126A0)
#define ANIM_BUMPER_TRI_VERTICAL 0x1DD
#define ANIM_BUMPER_TRI_BIG 0x1DB
// which kind of triangle bumper a task is: lying down, upright or big
#define BUMPER_TRI_HORIZONTAL 1
#define BUMPER_TRI_VERTICAL 2
#define BUMPER_TRI_BIG 4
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
// which console of a multiplayer game this is
#define SIO_ID ((REG_READ32(REG_SIOCNT) << 26) >> 30)
// how far a curled up character's sprite sits from its middle
#define CURLED_OFFSET_X 6
#define CURLED_OFFSET_Y 9
// how fast an upright bumper throws a character, in 256ths of a pixel a frame: straight out, or out and a little up
// or down
#define UPRIGHT_STRAIGHT 0x666
#define UPRIGHT_OUT 0x5D9
#define UPRIGHT_ASIDE 0x297
// how fast a big bumper throws a character each way, in 256ths of a pixel a frame
#define BIG_SPEED 0x4B0

/** A triangle bumper's task: its entity, its sprite, how far it is moved from its place, in 256ths of a pixel, how many
 *  frames it has shaken, and which kind it is. */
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

/** CreateEntity_BumperTriVertical, 0x0807A000: the task of an upright triangle bumper for its entity, with its sprite
 *  where it is in the stage, facing left when its entity's first number is 0. */
void CreateEntity_BumperTriVertical(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Sprite *s = NULL;
  struct Task *t = TaskCreate(CODE(Task_BumperTriVertical), sizeof(struct TriangleBumper), 0x2000, 0, NULL);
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
  bumper->kind = BUMPER_TRI_VERTICAL;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = TILES_BUMPER_TRI_VERTICAL;
  s->graphics.anim = ANIM_BUMPER_TRI_VERTICAL;
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  if ((s8)me->d[0] == 0) {
    s->frameFlags |= SPRITE_FLAG_X_FLIP;
  }

  UpdateSpriteAnimation(s);
}

/** CreateEntity_BumperTriBig, 0x0807A12C: the task of a big triangle bumper for its entity, with its sprite where it is
 *  in the stage, facing left when its entity's first number is 0 and upside down when its second is. */
void CreateEntity_BumperTriBig(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Sprite *s = NULL;
  struct Task *t = TaskCreate(CODE(Task_BumperTriBig), sizeof(struct TriangleBumper), 0x2000, 0, NULL);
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
  bumper->kind = BUMPER_TRI_BIG;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = TILES_BUMPER_TRI_BIG;
  s->graphics.anim = ANIM_BUMPER_TRI_BIG;
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  if ((s8)me->d[0] == 0) {
    s->frameFlags |= SPRITE_FLAG_X_FLIP;
  }

  if ((s8)me->d[1] == 0) {
    s->frameFlags |= SPRITE_FLAG_Y_FLIP;
  }

  UpdateSpriteAnimation(s);
}

/** Task_BumperTriVertical, 0x0807A4D0: a frame of an upright bumper at rest: a character touching it is thrown, and it
 *  starts to shake. Off the screen it goes. */
void Task_BumperTriVertical(void) {
  struct TriangleBumper *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  s->x = worldX - gStageCamera.x + (bumper->qOffsetX >> 8);
  s->y = worldY - gStageCamera.y + (bumper->qOffsetY >> 8);

  TIME_WALK_FROM(at, 0x0807A4D0);
  TIME_WALK(bumperUprightTaskRuns, at, 0);
  if (BumperCheckCollAndPosC2(bumper, s, worldX, worldY) != 0) {
    gCurTask->main = CODE(Task_BumperTriVertical2);
  }

  TIME_WALK(bumperUprightTaskRuns, at,
            TIME_IF(BUMPER_UPRIGHT_TASK_HIT, gCurTask->main != CODE(Task_BumperTriVertical))
                | TIME_PLACE(worldX, worldY, s->x, s->y));
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(bumperUprightTaskRuns, at, 0);
    return;
  }

  DisplaySprite(s);
  TIME_WALK(bumperUprightTaskRuns, at, 0);
}

/** Task_BumperTriBig, 0x0807A730: a frame of a big bumper at rest: a character touching its slanted face is thrown, and
 *  it starts to shake. Off the screen it goes. */
void Task_BumperTriBig(void) {
  struct TriangleBumper *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK_FROM(at, 0x0807A730);
  TIME_WALK(bumperBigTaskRuns, at, 0);
  if (BumperCheckCollAndPosC3(bumper, s, worldX, worldY)) {
    gCurTask->main = CODE(Task_BumperTriBig2);
  }

  TIME_WALK(bumperBigTaskRuns, at,
            TIME_IF(BUMPER_BIG_TASK_HIT, gCurTask->main != CODE(Task_BumperTriBig))
                | TIME_PLACE(worldX, worldY, s->x, s->y));
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(bumperBigTaskRuns, at, 0);
    return;
  }

  DisplaySprite(s);
  TIME_WALK(bumperBigTaskRuns, at, 0);
}

// (for the console's time: what each choice came to for the character `i`: `touched` is what its check
// gave, and `rot` its angle from the bumper)
#define UPRIGHT_TIME(i, touched, rot)                                                           \
  TIME_WALK(bumperUprightRuns, at,                                                              \
            TIME_IF(TIME_FIRST, (i) == 0) | TIME_IF(TIME_MORE, (i) + 1 < (s8)gUnknown_03005088) \
             | TIME_IF(BUMPER_UPRIGHT_DEAD, PLAYER_AT(i).moveState & MOVESTATE_DEAD)            \
             | TIME_IF(BUMPER_UPRIGHT_HELD, PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE)     \
             | TIME_IF(BUMPER_UPRIGHT_HIT, touched)                                             \
             | TIME_IF(BUMPER_UPRIGHT_TAILS, PLAYER_AT(i).character == CHARACTER_TAILS)         \
             | TIME_IF(BUMPER_UPRIGHT_KNUCKLES, PLAYER_AT(i).character == CHARACTER_KNUCKLES)   \
             | TIME_IF(BUMPER_UPRIGHT_FLYING, (s8)PLAYER_AT(i).unk3D != 0)                      \
             | TIME_IF(BUMPER_UPRIGHT_LEFT, s->frameFlags & SPRITE_FLAG_X_FLIP)                 \
             | TIME_IF(BUMPER_UPRIGHT_FLAT_LEFT, (u32)(rot)-0xFD >= 0x207)                      \
             | TIME_IF(BUMPER_UPRIGHT_FLAT_RIGHT, (u32)((rot)-0x104) <= 0x1F8)                  \
             | TIME_IF(BUMPER_UPRIGHT_PAST_200, (u32)(rot) > 0x200))
#ifndef MATCHING
// (for the console's time: whether the console `j` has its player held by an object)
static int time_other_held(u32 j) {
  if (gMultiplayerPlayerTasks[j] == NULL) return 0;
  return (((struct MultiplayerPlayerState *)TASK_DATA(gMultiplayerPlayerTasks[j]))->unk5C & 0x4) != 0;
}
#endif
// (for the console's time: what each choice came to for the character `i`: `touched` is what its check
// gave, `meets` whether it's on the slanted face, `j` the console it looks at, and `more` whether there's one after it)
#define BIG_TIME(i, touched, meets, j, more)                                                            \
  TIME_WALK(bumperBigRuns, at,                                                                          \
            TIME_IF(TIME_FIRST, (i) == 0) | TIME_IF(TIME_MORE, (i) + 1 < (s8)gUnknown_03005088)         \
             | TIME_IF(BUMPER_BIG_HELD, PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE)                 \
             | TIME_IF(BUMPER_BIG_HIT, touched) | TIME_IF(BUMPER_BIG_MEETS, meets)                      \
             | TIME_IF(BUMPER_BIG_MULTI, gGameMode == GAME_MODE_MULTI_PLAYER)                           \
             | TIME_IF(BUMPER_BIG_TEAM, gGameMode == GAME_MODE_TEAM_PLAY)                               \
             | TIME_IF(BUMPER_BIG_OTHERS, gMultiplayerPlayerTasks[0] != NULL)                           \
             | TIME_IF(BUMPER_BIG_SELF, (j) == SIO_ID) | TIME_IF(BUMPER_BIG_THEIRS, time_other_held(j)) \
             | TIME_IF(BUMPER_BIG_LAST_SLOT, (j) >= 3) | TIME_IF(BUMPER_BIG_MORE_SLOTS, (more))         \
             | TIME_IF(BUMPER_BIG_OTHER, otherSeen)                                                     \
             | TIME_IF(BUMPER_BIG_TAILS, PLAYER_AT(i).character == CHARACTER_TAILS)                     \
             | TIME_IF(BUMPER_BIG_KNUCKLES, PLAYER_AT(i).character == CHARACTER_KNUCKLES)               \
             | TIME_IF(BUMPER_BIG_FLYING, (s8)PLAYER_AT(i).unk3D != 0)                                  \
             | TIME_IF(BUMPER_BIG_UPSIDE, s->frameFlags & SPRITE_FLAG_Y_FLIP)                           \
             | TIME_IF(BUMPER_BIG_LEFT, s->frameFlags & SPRITE_FLAG_X_FLIP))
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
#define CURL_UP(i)                                         \
  {                                                        \
    PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;     \
    PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;            \
    PLAYER_AT(i).moveState &= ~MOVESTATE_100;              \
    PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;       \
    PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR; \
                                                           \
    (&PLAYER_AT(i))->unkE = CURLED_OFFSET_X;               \
    (&PLAYER_AT(i))->unkF = CURLED_OFFSET_Y;               \
  }

#define BUMPER_TRANSITION_TIME(i) UPRIGHT_TIME(i, TRUE, 0)
/** BumperCheckCollAndPosC2, 0x0807ADA8: each character alive touching an upright bumper, where it is moved to, and not
 *  held by an object, is curled up and thrown away from it by the angle from its middle: straight out from its flat
 *  side, or out and up or down from its point, with the bumper's sound. It says whether anyone was thrown. */
bool32 BumperCheckCollAndPosC2(struct TriangleBumper *bumper, struct Sprite *s, s32 worldX, s32 worldY) {
  s32 i;
  bool32 result = FALSE;
  s32 rot;

  TIME_WALK_FROM(at, 0x0807ADA8);
  i = 0;
  do {
    // the character's place, put back after the check, as the original does
    s32 qTempPlayerX = PLAYER_AT(i).x;

    UPRIGHT_TIME(i, FALSE, 0);
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (Coll_Player_Entity_Intersection(s, worldX + (bumper->qOffsetX >> 8), worldY + (bumper->qOffsetY >> 8),
                                          &PLAYER_AT(i))) {
        UPRIGHT_TIME(i, TRUE, 0);
        if (!(PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE)) {
          BUMP_CHARACTER(i);
          CURL_UP(i);

          rot = sa2__sub_8004418((PLAYER_AT(i).y >> 8) - worldY - (bumper->qOffsetY >> 8),
                                 (PLAYER_AT(i).x >> 8) - worldX - (bumper->qOffsetX >> 8));

          UPRIGHT_TIME(i, TRUE, rot);
          if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
            // facing left: thrown right from its flat side, or left and up or down from its point
            if ((u32)rot - 0xFD >= 0x207) {
              PLAYER_AT(i).speedAirX = +UPRIGHT_STRAIGHT;
            } else if ((u32)rot > 0x200) {
              PLAYER_AT(i).speedAirX = -UPRIGHT_OUT;
              PLAYER_AT(i).speedAirY = -UPRIGHT_ASIDE;
            } else {
              PLAYER_AT(i).speedAirX = -UPRIGHT_OUT;
              PLAYER_AT(i).speedAirY = +UPRIGHT_ASIDE;
            }
          } else {
            // facing right: thrown left from its flat side, or right and up or down from its point
            if ((u32)(rot - 0x104) <= 0x1F8) {
              PLAYER_AT(i).speedAirX = -UPRIGHT_STRAIGHT;
            } else if ((u32)rot > 0x200) {
              PLAYER_AT(i).speedAirX = +UPRIGHT_OUT;
              PLAYER_AT(i).speedAirY = -UPRIGHT_ASIDE;
            } else {
              PLAYER_AT(i).speedAirX = +UPRIGHT_OUT;
              PLAYER_AT(i).speedAirY = +UPRIGHT_ASIDE;
            }
          }

          m4aSongNumStart(SE_BUMPER_B);
          UPRIGHT_TIME(i, TRUE, rot);

          bumper->shakeFrames = 0;
          result = TRUE;
        }
      }
#ifndef MATCHING
      else {
        UPRIGHT_TIME(i, FALSE, 0);
      }
#endif
    }

    PLAYER_AT(i).x = qTempPlayerX;
  } while (++i < (s8)gUnknown_03005088);

  return result;
}

#ifndef MATCHING
// (for the console's time: whether the character `i`, `x` across, is on the slanted face)
static int big_meets(const struct Sprite *s, s32 i, s32 x, s32 worldX, s32 worldY) {
  s32 along = s->frameFlags & SPRITE_FLAG_X_FLIP ? worldX - x : x - worldX, down = (PLAYER_AT(i).y >> 8) - worldY;

  return s->frameFlags & SPRITE_FLAG_Y_FLIP ? down < 65 - along : down > along - 60;
}
#endif

#undef BUMPER_TRANSITION_TIME
#define BUMPER_TRANSITION_TIME(i) BIG_TIME(i, TRUE, TRUE, 0, FALSE)
/** BumperCheckCollAndPosC3, 0x0807B13C to 0x0807B96C: each character touching a big bumper's slanted face, not held by
 *  an object unless another console's player is, is curled up and thrown away from the face, along the slant, with
 *  the bumper's sound, kept safe for half a second in a game of several players. It says whether anyone was thrown. */
bool32 BumperCheckCollAndPosC3(struct TriangleBumper *bumper, struct Sprite *s, s32 worldX, s32 worldY) {
  s32 i;
  bool32 result = FALSE;
  bool32 otherHeld = FALSE;
#ifndef MATCHING
  // (the same for the macro of the console's time, as the console's stack can't move a local that a macro names)
  bool32 otherSeen = FALSE;
#endif

  TIME_WALK_FROM(at, 0x0807B13C);
  i = 0;
  do {
    // the character's place, put back after the check, as the original does
    s32 qTempPlayerX = PLAYER_AT(i).x;

    BIG_TIME(i, FALSE, FALSE, 0, FALSE);
    if (Coll_Player_Entity_Intersection(s, worldX, worldY, &PLAYER_AT(i))) {
      BIG_TIME(i, TRUE, big_meets(s, i, qTempPlayerX >> 8, worldX, worldY), 0, FALSE);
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
          BIG_TIME(i, TRUE, big_meets(s, i, qTempPlayerX >> 8, worldX, worldY), j, j < 3 && gMultiplayerPlayerTasks[j + 1] != NULL);
        }
#endif
      }

      if (!(PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE) || otherHeld) {
        if (s->frameFlags & SPRITE_FLAG_Y_FLIP) {
          if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
            // upside down, facing left: its face looks down and left
            if ((PLAYER_AT(i).y >> 8) - worldY < 65 - (worldX - (qTempPlayerX >> 8))) {
              BUMP_CHARACTER(i);

              if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
                PLAYER_AT(i).unk1C = 30;
              }

              CURL_UP(i);

              PLAYER_AT(i).speedAirX = -BIG_SPEED;
              PLAYER_AT(i).speedAirY = +BIG_SPEED;

              m4aSongNumStart(SE_BUMPER_B);
              BIG_TIME(i, TRUE, TRUE, 0, FALSE);

              bumper->shakeFrames = 0;
              result = TRUE;
            }
          } else {
            // upside down, facing right: its face looks down and right
            if ((PLAYER_AT(i).y >> 8) - worldY < 65 - ((qTempPlayerX >> 8) - worldX)) {
              BUMP_CHARACTER(i);

              if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
                PLAYER_AT(i).unk1C = 30;
              }

              CURL_UP(i);

              PLAYER_AT(i).speedAirX = +BIG_SPEED;
              PLAYER_AT(i).speedAirY = +BIG_SPEED;

              m4aSongNumStart(SE_BUMPER_B);
              BIG_TIME(i, TRUE, TRUE, 0, FALSE);

              bumper->shakeFrames = 0;
              result = TRUE;
            }
          }
        } else {
          if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
            // facing left: its face looks up and left
            if ((PLAYER_AT(i).y >> 8) - worldY > worldX - (qTempPlayerX >> 8) - 60) {
              BUMP_CHARACTER(i);

              if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
                PLAYER_AT(i).unk1C = 30;
              }

              CURL_UP(i);

              PLAYER_AT(i).speedAirX = -BIG_SPEED;
              PLAYER_AT(i).speedAirY = -BIG_SPEED;

              m4aSongNumStart(SE_BUMPER_B);
              BIG_TIME(i, TRUE, TRUE, 0, FALSE);

              bumper->shakeFrames = 0;
              result = TRUE;
            }
          } else {
            // facing right: its face looks up and right
            if ((PLAYER_AT(i).y >> 8) - worldY > (qTempPlayerX >> 8) - worldX - 60) {
              BUMP_CHARACTER(i);

              if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
                PLAYER_AT(i).unk1C = 30;
              }

              CURL_UP(i);

              PLAYER_AT(i).speedAirX = +BIG_SPEED;
              PLAYER_AT(i).speedAirY = -BIG_SPEED;

              m4aSongNumStart(SE_BUMPER_B);
              BIG_TIME(i, TRUE, TRUE, 0, FALSE);

              bumper->shakeFrames = 0;
              result = TRUE;
            }
          }
        }
      }
    }
#ifndef MATCHING
    else {
      BIG_TIME(i, FALSE, FALSE, 0, FALSE);
    }
#endif

    PLAYER_AT(i).x = qTempPlayerX;
  } while (++i < (s8)gUnknown_03005088);

  return result;
}

/** Task_BumperTriVertical2, 0x0807A5CC: an upright bumper that was hit, which shakes over 8 frames and still throws
 *  whoever touches it. */
void Task_BumperTriVertical2(void) {
  struct TriangleBumper *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  if (++bumper->shakeFrames > 8) {
    gCurTask->main = CODE(Task_BumperTriVertical);
  }

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  BumperCheckCollAndPosC2(bumper, s, worldX, worldY);

  if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
    s->x = worldX - gStageCamera.x + (COS(bumper->shakeFrames * 128) >> 12);
  } else {
    s->x = worldX - gStageCamera.x - (COS(bumper->shakeFrames * 128) >> 12);
  }

  s->y = worldY - gStageCamera.y + (SIN(bumper->shakeFrames * 128) >> 12);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** Task_BumperTriBig2, 0x0807A81C: a big bumper that was hit, which shakes over 8 frames and still throws whoever
 *  touches it. */
void Task_BumperTriBig2(void) {
  struct TriangleBumper *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  if (++bumper->shakeFrames > 8) {
    gCurTask->main = CODE(Task_BumperTriBig);
  }

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
    s->x = worldX - gStageCamera.x + (COS(bumper->shakeFrames * 128) >> 12);
  } else {
    s->x = worldX - gStageCamera.x - (COS(bumper->shakeFrames * 128) >> 12);
  }

  s->y = worldY - gStageCamera.y + (SIN(bumper->shakeFrames * 128) >> 12);

  BumperCheckCollAndPosC3(bumper, s, worldX, worldY);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}
