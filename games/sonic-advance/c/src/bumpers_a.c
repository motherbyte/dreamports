// Casino Paradise's bumpers, the first two kinds: the big hexagon, which throws a character off one of its six sides,
// and the round one, which throws them straight away from its middle for 10 points. Either can swing to and fro
// along a line, and shakes for a moment once hit.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "bumpers_a.h"
#include "extra_hooks.h"
#include "time_bumpers_a.h"
#include "time_objects.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
s16 sa2__sub_8004418(s16 x, s16 y);
s32 Div(s32 num, s32 denom);

// the hexagon's sprite and the tiles it takes, and the round one's, whose tiles are always in the same place
#define ANIM_BUMPER_HEXAGON 484
#define TILES_BUMPER_HEXAGON 30
#define ANIM_BUMPER_ROUND 485
#define TILES_BUMPER_ROUND ((void *)(OBJ_VRAM0 + 0x2E20))
// the sound of a bumper hit
#define SE_BUMPER 183
// how fast a bumper swings, and where in its swing one that starts the other way starts
#define SWING_RATE 4
#define SWING_HALF 0x80
// the frames a bumper shakes once hit, counted up past this
#define SHAKE_FRAMES 8
// a player's state: in the air, curled up, standing on an object, turning with its run, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_100 0x100
#define MOVESTATE_IA_OVERRIDE 0x400000
// the characters that fly or glide
#define CHARACTER_TAILS 1
#define CHARACTER_KNUCKLES 2
// the pose of a character curled up
#define CHARSTATE_SPINATTACK 5
// how fast the hexagon throws a character off a side, in 256ths of a pixel a frame: straight across off its left
// and right sides, and both ways off its four slanted ones
#define HEXAGON_ACROSS 0x666
#define HEXAGON_SLANT_X 0x297
#define HEXAGON_SLANT_Y 0x5D9
// the speed the round one's throw is divided down by, and the smallest it leaves across
#define ROUND_DIVISOR 15
#define ROUND_LEAST_X 8
// the points the round one gives, and the points a life is given for
#define ROUND_SCORE 10
#define SCORE_PER_LIFE 50000
// what the music's manager is asked next: the jingle of a life
#define MUSIC_REQUEST_LIFE 0x10
// the frames in the stage so far, how many characters the player's game has, the score and the lives
#define gStageTime gUnknown_03005120
#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)
#define gLevelScore gUnknown_03005030
#define gNumLives gUnknown_03005024

extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])

/** The entity's middle two numbers, its width and height in tiles, as the original reads them: the word from its
 *  second number on, which the processor turns round by where it starts, as an entity is 7 bytes long. */
#ifdef MATCHING
#define ENTITY_WORD(me, pc) (*(u32 *)&(me)->d[1])
#else
#include "bus.h"
#define ENTITY_WORD(me, pc) gba_load32((u32)&(me)->d[1], (pc) | 1)
#endif
#define ENTITY_SIZE_MASK 0x00FFFF00

/** The character's box as small as a ball's, 6 pixels wide and 9 high from its middle. */
#define CURL_UP(p)  \
  {                 \
    (p)->unkE = 6;  \
    (p)->unkF = 9;  \
  }

/** A bumper's task: its entity, its sprite, where in its swing it starts, how far it has swung from its place each
 *  way, in 256ths of a pixel, how fast it swings each way, a halfword it clears, and the frames since it was hit. */
struct BumperA {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u16 phase;
  /* 0x40 */ s32 qOffsetX;
  /* 0x44 */ s32 qOffsetY;
  /* 0x48 */ s16 rateX;
  /* 0x4A */ s16 rateY;
  /* 0x4C */ s16 unk4C;
  /* 0x4E */ u8 shakeFrames;
};

/** CreateEntity_BumperHexagon, 0x080786CC, dp:unaligned: the hexagon's task for its entity on the map, swinging
 *  across, the other way first when the entity's first number is below 0, unless its width and height are both 0. */
void CreateEntity_BumperHexagon(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_BumperHexagon), sizeof(struct BumperA), 0x2000, 0,
                              CODE(TaskDestructor_BumperHexagon));
  struct BumperA *bumper = TASK_DATA(t);
  struct Sprite *s = &bumper->s;

  bumper->base.regionX = regionX;
  bumper->base.regionY = regionY;
  bumper->base.me = me;
  bumper->base.meX = me->x;
  bumper->base.id = id;

  bumper->qOffsetX = 0;
  bumper->qOffsetY = 0;
  bumper->unk4C = 0;
  bumper->shakeFrames = 0;

  if ((s8)me->d[0] >= 0) {
    bumper->rateX = SWING_RATE;
    bumper->phase = 0;
    bumper->rateY = 0;
  } else {
    bumper->rateX = SWING_RATE;
    bumper->phase = SWING_HALF;
    bumper->rateY = 0;
  }

  if (!(ENTITY_WORD(me, 0x08078766) & ENTITY_SIZE_MASK)) {
    bumper->rateX = 0;
  }

  // the sprite's place is where it is in the stage, until its task puts it on the screen
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_BUMPER_HEXAGON);
  s->graphics.anim = ANIM_BUMPER_HEXAGON;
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

  UpdateSpriteAnimation(s);
}

/** Task_BumperHexagon, 0x080787FC: a frame of the hexagon: swung along its sine as the stage's time goes on, and
 *  shaking from the next frame once it throws a character. It goes when far off, and is drawn otherwise. */
void Task_BumperHexagon(void) {
  struct BumperA *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  if (bumper->rateX != 0) {
    bumper->qOffsetX
        = ((me->d[2] << 11) * SIN(bumper->rateX * ((gStageTime + bumper->phase) & 0xFF) & 0x3FF)) >> 14;
  }

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  s->x = worldX - gStageCamera.x + (bumper->qOffsetX >> 8);
  s->y = worldY - gStageCamera.y + (bumper->qOffsetY >> 8);

  if (BumperCheckCollAndPosA1(bumper, s, worldX, worldY)) {
    gCurTask->main = CODE(Task_BumperHexagon2);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** Task_BumperHexagon2, 0x0807893C: a frame of the hexagon shaking, for 8 frames after a throw: still swung and
 *  throwing, and drawn off its place, going round it 4 pixels away, an eighth of the turn a frame. It
 *  goes when far off, and is drawn otherwise. */
void Task_BumperHexagon2(void) {
  struct BumperA *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  if (++bumper->shakeFrames > SHAKE_FRAMES) {
    gCurTask->main = CODE(Task_BumperHexagon);
  }

  if (bumper->rateX != 0) {
    bumper->qOffsetX
        = ((me->d[2] << 11) * SIN(bumper->rateX * ((gStageTime + bumper->phase) & 0xFF) & 0x3FF)) >> 14;
  }

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  BumperCheckCollAndPosA1(bumper, s, worldX, worldY);

#ifndef MATCHING
  // with the bugs fixed the shake's last frame moves it across as its angle, gone once round, means: the cartridge
  // reads its cosine past the end of the sine table (bumpers.js)
  if (sa_fixes_on()) {
    s->x = worldX - gStageCamera.x + (bumper->qOffsetX >> 8) - (COS((bumper->shakeFrames * 128) & 0x3FF) >> 12);
  } else
#endif
  s->x = worldX - gStageCamera.x + (bumper->qOffsetX >> 8) - (COS(bumper->shakeFrames * 128) >> 12);
  s->y = worldY - gStageCamera.y + (bumper->qOffsetY >> 8) + (SIN(bumper->shakeFrames * 128) >> 12);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** BumperCheckCollAndPosA1, 0x08078AAC: each character touching the hexagon where it is, unless held by an object,
 *  thrown off the side they hit, by their angle from its middle: straight across off its left and right sides, and up
 *  or down and across off its four slanted ones. Tails or Knuckles flying or gliding stops and curls up; every one is
 *  in the air, curled up as small as a ball, and no longer on an object or turning with its run, with the bumper's
 *  sound. Each one's place across is as it was before the check. Gives back whether any was thrown. */
bool32 BumperCheckCollAndPosA1(struct BumperA *bumper, struct Sprite *s, s32 worldX, s32 worldY) {
  s32 i;
  bool32 result = FALSE;
  s32 rot;

  i = 0;
  do {
    s32 qTempPlayerX = PLAYER_AT(i).x;

    if (Coll_Player_Entity_Intersection(s, worldX + (bumper->qOffsetX >> 8), worldY + (bumper->qOffsetY >> 8),
                                        &PLAYER_AT(i))
        && !(PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE)) {
      if ((PLAYER_AT(i).character == CHARACTER_TAILS || PLAYER_AT(i).character == CHARACTER_KNUCKLES)
          && (s8)PLAYER_AT(i).unk3D != 0) {
        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
        PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
      }

      PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
      PLAYER_AT(i).moveState &= ~MOVESTATE_100;
      PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
      PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;

      CURL_UP(&PLAYER_AT(i));

      rot = sa2__sub_8004418((PLAYER_AT(i).y >> 8) - worldY - (bumper->qOffsetY >> 8),
                             (PLAYER_AT(i).x >> 8) - worldX - (bumper->qOffsetX >> 8));

      if ((u32)(rot - 0x40) > 0x380) {
        // off its right side
        PLAYER_AT(i).speedAirX = +HEXAGON_ACROSS;
      } else if ((u32)(rot - 0x1C0 - 1) <= 0x88) {
        // off its left side
        PLAYER_AT(i).speedAirX = -HEXAGON_ACROSS;
      } else {
        if ((u32)rot > 0x249) {
          if ((u32)rot > 0x300) {
            // off its upper right side
            PLAYER_AT(i).speedAirX = +HEXAGON_SLANT_X;
            PLAYER_AT(i).speedAirY = -HEXAGON_SLANT_Y;
          } else {
            // off its upper left side
            PLAYER_AT(i).speedAirX = -HEXAGON_SLANT_X;
            PLAYER_AT(i).speedAirY = -HEXAGON_SLANT_Y;
          }
        } else if ((u32)rot > 0x100) {
          // off its lower left side
          PLAYER_AT(i).speedAirX = -HEXAGON_SLANT_X;
          PLAYER_AT(i).speedAirY = +HEXAGON_SLANT_Y;
        } else {
          // off its lower right side
          PLAYER_AT(i).speedAirX = +HEXAGON_SLANT_X;
          PLAYER_AT(i).speedAirY = +HEXAGON_SLANT_Y;
        }
      }

      m4aSongNumStart(SE_BUMPER);

      bumper->shakeFrames = 0;
      result = TRUE;
    }

    PLAYER_AT(i).x = qTempPlayerX;
  } while (++i < gNumSingleplayerCharacters);

  return result;
}

/** TaskDestructor_BumperHexagon, 0x08078E18: the hexagon gone, its tiles given back. */
void TaskDestructor_BumperHexagon(struct Task *t) {
  struct BumperA *bumper = TASK_DATA(t);
  VramFree(bumper->s.graphics.dest);
}

/** CreateEntity_BumperRound_LinearMov, 0x08078E2C, dp:unaligned: the round bumper's task for its entity on the map,
 *  swinging along its width or, when that's not the larger, its height, the other way first when the entity's number
 *  for that way is below 0, and across not at all when its width and height are both 0. Its tiles are always in the
 *  same place. */
void CreateEntity_BumperRound_LinearMov(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_BumperRound_LinearMov), sizeof(struct BumperA), 0x2000, 0, NULL);
  struct BumperA *bumper = TASK_DATA(t);
  struct Sprite *s = &bumper->s;

  bumper->base.regionX = regionX;
  bumper->base.regionY = regionY;
  bumper->base.me = me;
  bumper->base.meX = me->x;
  bumper->base.id = id;

  bumper->qOffsetX = 0;
  bumper->qOffsetY = 0;
  bumper->shakeFrames = 0;
  bumper->unk4C = 0;

  if (me->d[2] > me->d[3]) {
    if ((s8)me->d[0] >= 0) {
      bumper->rateX = SWING_RATE;
      bumper->phase = 0;
      bumper->rateY = 0;
    } else {
      bumper->rateX = SWING_RATE;
      bumper->phase = SWING_HALF;
      bumper->rateY = 0;
    }
  } else {
    if ((s8)me->d[1] >= 0) {
      bumper->rateX = 0;
      bumper->rateY = SWING_RATE;
      bumper->phase = 0;
    } else {
      bumper->rateX = 0;
      bumper->rateY = SWING_RATE;
      bumper->phase = SWING_HALF;
    }
  }

  if (!(ENTITY_WORD(me, 0x08078F0A) & ENTITY_SIZE_MASK)) {
    bumper->rateX = 0;
  }

  // the sprite's place is where it is in the stage, until its task puts it on the screen
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = TILES_BUMPER_ROUND;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_BUMPER_ROUND;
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

/** Task_BumperRound_LinearMov, 0x08078FA0: a frame of the round bumper: swung along its sines as the stage's time
 *  goes on, and shaking from the next frame once it throws a character. It goes when far off, and is drawn
 *  otherwise. */
void Task_BumperRound_LinearMov(void) {
  struct BumperA *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  if (bumper->rateX != 0) {
    bumper->qOffsetX
        = ((me->d[2] << 11) * SIN(bumper->rateX * ((gStageTime + bumper->phase) & 0xFF) & 0x3FF)) >> 14;
  }

  if (bumper->rateY != 0) {
    bumper->qOffsetY
        = ((me->d[3] << 11) * SIN(bumper->rateY * ((gStageTime + bumper->phase) & 0xFF) & 0x3FF)) >> 14;
  }

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  s->x = worldX - gStageCamera.x + (bumper->qOffsetX >> 8);
  s->y = worldY - gStageCamera.y + (bumper->qOffsetY >> 8);

  TIME_WALK_FROM(at, 0x08078FA0);
#ifndef MATCHING
  {
    // what each swing multiplies, across and then down, or down alone when it doesn't swing across
    u32 turn = (gStageTime + bumper->phase) & 0xFF;
    u32 across = SIN(bumper->rateX * turn & 0x3FF), down = SIN(bumper->rateY * turn & 0x3FF);

    TIME_WALK(bumperRoundTaskRuns, at,
              TIME_IF(BUMPER_ROUND_TASK_SWINGS_X, bumper->rateX != 0)
                  | TIME_IF(BUMPER_ROUND_TASK_SWINGS_Y, bumper->rateY != 0),
              turn, bumper->rateX != 0 ? across : down, turn, down);
  }
#endif
  if (BumperCheckCollAndPosA2(bumper, s, worldX, worldY)) {
    gCurTask->main = CODE(Task_BumperRound_LinearMov2);
  }

  TIME_WALK(bumperRoundTaskRuns, at,
            TIME_IF(BUMPER_ROUND_TASK_HIT, gCurTask->main != CODE(Task_BumperRound_LinearMov))
                | TIME_PLACE(worldX, worldY, s->x, s->y));
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(bumperRoundTaskRuns, at, 0);
    return;
  }

  DisplaySprite(s);
  TIME_WALK(bumperRoundTaskRuns, at, 0);
}

/** Task_BumperRound_LinearMov2, 0x0807911C: a frame of the round bumper shaking, for 8 frames after a throw: still
 *  swung and throwing, and drawn off its place, going round it 4 pixels away, an eighth of the turn a
 *  frame. It goes when far off, and is drawn otherwise. */
void Task_BumperRound_LinearMov2(void) {
  struct BumperA *bumper = TASK_DATA(gCurTask);
  struct Sprite *s = &bumper->s;
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;

  if (++bumper->shakeFrames > SHAKE_FRAMES) {
    gCurTask->main = CODE(Task_BumperRound_LinearMov);
  }

  if (bumper->rateX != 0) {
    bumper->qOffsetX
        = ((me->d[2] << 11) * SIN(bumper->rateX * ((gStageTime + bumper->phase) & 0xFF) & 0x3FF)) >> 14;
  }

  if (bumper->rateY != 0) {
    bumper->qOffsetY
        = ((me->d[3] << 11) * SIN(bumper->rateY * ((gStageTime + bumper->phase) & 0xFF) & 0x3FF)) >> 14;
  }

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  BumperCheckCollAndPosA2(bumper, s, worldX, worldY);

#ifndef MATCHING
  // with the bugs fixed the shake's last frame moves it across as its angle, gone once round, means: the cartridge
  // reads its cosine past the end of the sine table (bumpers.js)
  if (sa_fixes_on()) {
    s->x = worldX - gStageCamera.x + (bumper->qOffsetX >> 8) - (COS((bumper->shakeFrames * 128) & 0x3FF) >> 12);
  } else
#endif
  s->x = worldX - gStageCamera.x + (bumper->qOffsetX >> 8) - (COS(bumper->shakeFrames * 128) >> 12);
  s->y = worldY - gStageCamera.y + (bumper->qOffsetY >> 8) + (SIN(bumper->shakeFrames * 128) >> 12);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

// (for the console's time: what each choice came to for the character `i`: `touched` is what its check
// gave, and `life` whether its points are worth a life)
#define ROUND_TIME(i, touched, life)                                                                       \
  TIME_WALK(bumperRoundRuns, at,                                                                           \
            TIME_IF(TIME_FIRST, (i) == 0) | TIME_IF(TIME_MORE, (i) + 1 < gNumSingleplayerCharacters)       \
             | TIME_IF(BUMPER_ROUND_HELD, PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE)                  \
             | TIME_IF(BUMPER_ROUND_HIT, touched)                                                          \
             | TIME_IF(BUMPER_ROUND_TAILS, PLAYER_AT(i).character == CHARACTER_TAILS)                      \
             | TIME_IF(BUMPER_ROUND_KNUCKLES, PLAYER_AT(i).character == CHARACTER_KNUCKLES)                \
             | TIME_IF(BUMPER_ROUND_FLYING, (s8)PLAYER_AT(i).unk3D != 0)                                   \
             | TIME_IF(BUMPER_ROUND_STILL, PLAYER_AT(i).speedAirX == 0) | TIME_IF(BUMPER_ROUND_LIFE, life) \
             | TIME_IF(BUMPER_ROUND_SINGLE, gGameMode == 0))
// (and that one touches, kept for it once the check has said so)
#ifdef MATCHING
#define ROUND_TOUCHED 1
#else
#define ROUND_TOUCHED (touched = TRUE)
#endif

/** BumperCheckCollAndPosA2, 0x080792CC: each character touching the round bumper where it is, unless held by an
 *  object, thrown straight away from its middle, a fifteenth of the sine table's highest, about 4.3 pixels a frame,
 *  with its speed on the ground the same as across, and never quite 0 across. Tails or Knuckles flying or gliding
 *  stops and curls up; every one is in the air, curled up as small as a ball, and no longer on an object or turning
 *  with its run, and scores 10 points, with a life for each 50,000 passed in the single-player game, and the bumper's
 *  sound. Each one's place across is as it was before the check. Gives back whether any was thrown. */
bool32 BumperCheckCollAndPosA2(struct BumperA *bumper, struct Sprite *s, s32 worldX, s32 worldY) {
  s32 i;
  bool32 result = FALSE;
  s32 rot;
#ifndef MATCHING
  bool32 touched;
#endif

  TIME_WALK_FROM(at, 0x080792CC);
  i = 0;
  do {
    s32 qTempPlayerX = PLAYER_AT(i).x;

    ROUND_TIME(i, FALSE, FALSE);
#ifndef MATCHING
    touched = FALSE;
#endif
    if (Coll_Player_Entity_Intersection(s, worldX + (bumper->qOffsetX >> 8), worldY + (bumper->qOffsetY >> 8),
                                        &PLAYER_AT(i))
        && ROUND_TOUCHED && !(PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE)) {
      ROUND_TIME(i, TRUE, FALSE);
      if ((PLAYER_AT(i).character == CHARACTER_TAILS || PLAYER_AT(i).character == CHARACTER_KNUCKLES)
          && (s8)PLAYER_AT(i).unk3D != 0) {
        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
        ROUND_TIME(i, TRUE, FALSE);
        PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
      }

      PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
      PLAYER_AT(i).moveState &= ~MOVESTATE_100;
      PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
      PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;

      CURL_UP(&PLAYER_AT(i));

      rot = sa2__sub_8004418((PLAYER_AT(i).y >> 8) - worldY - (bumper->qOffsetY >> 8),
                             (PLAYER_AT(i).x >> 8) - worldX - (bumper->qOffsetX >> 8));

      ROUND_TIME(i, TRUE, FALSE);
      TIME_DIV(COS(rot), ROUND_DIVISOR);
      PLAYER_AT(i).speedAirX = Div(COS(rot), ROUND_DIVISOR);
      ROUND_TIME(i, TRUE, FALSE);
      TIME_DIV(COS(rot), ROUND_DIVISOR);
      PLAYER_AT(i).speedGroundX = Div(COS(rot), ROUND_DIVISOR);
      ROUND_TIME(i, TRUE, FALSE);
      TIME_DIV(SIN(rot), ROUND_DIVISOR);
      PLAYER_AT(i).speedAirY = Div(SIN(rot), ROUND_DIVISOR);
      ROUND_TIME(i, TRUE, FALSE);

      if (PLAYER_AT(i).speedAirX == 0) {
        PLAYER_AT(i).speedAirX = ROUND_LEAST_X;
      }

      {
        s32 before = gLevelScore;
        gLevelScore += ROUND_SCORE;
        TIME_DIV(gLevelScore, SCORE_PER_LIFE);
        ROUND_TIME(i, TRUE, FALSE);
        TIME_DIV(before, SCORE_PER_LIFE);
        ROUND_TIME(i, TRUE, Div(gLevelScore, SCORE_PER_LIFE) != Div(before, SCORE_PER_LIFE));
        if (Div(gLevelScore, SCORE_PER_LIFE) != Div(before, SCORE_PER_LIFE) && gGameMode == 0) {
#ifndef MATCHING
          // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js addScore)
          if (sa_fixes_on()) gNumLives = sa_fixes_life_more(gNumLives); else
#endif
          gNumLives++;
          gUnknown_03005040[3] = MUSIC_REQUEST_LIFE;
        }
      }

      m4aSongNumStart(SE_BUMPER);
      ROUND_TIME(i, TRUE, FALSE);

      bumper->shakeFrames = 0;
      result = TRUE;
    }
#ifndef MATCHING
    else {
      ROUND_TIME(i, touched, FALSE);
    }
#endif

    PLAYER_AT(i).x = qTempPlayerX;
  } while (++i < gNumSingleplayerCharacters);

  return result;
}
