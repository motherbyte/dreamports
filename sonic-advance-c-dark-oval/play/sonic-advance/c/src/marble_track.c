// Casino Paradise's marble track: the hole a character drops into, the turns that carry them along a straight line,
// and the end that throws them back out into the stage. The pieces of a run carry a number each, which a character
// keeps while a piece of it has them, and a later piece takes them from an earlier one. The drop pipes, pieces of
// such runs too, are in marble_track_pipe.c.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "marble_track.h"
#include "time_marble_track.h"
#include "time_objects.h"

s32 Div(s32 num, s32 denom);
void VramFree(void *addr);
void PlayerSetHeight(struct StagePlayer *p, s32 height);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
struct Task *Player_Tails_InitGfxMarbleTrack(struct StagePlayer *p);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);

// the hole's and the end's sprite: its tiles and its animation
#define TILES_MARBLE_TRACK 16
#define ANIM_MARBLE_TRACK_EXIT 488
// how much faster a falling character falls each frame, in 256ths of a pixel
#define MARBLE_GRAVITY 42
// how far from a turn, in pixels, across and up or down, it catches a character
#define DIR_REACH_X 8
#define DIR_REACH_Y 10
// how far from the end, in pixels, it catches a character: a box this wide beside it, and this far above and below
#define EXIT_REACH 24
// how fast the end throws a character up, 5 pixels a frame, in 256ths of a pixel
#define EXIT_SPEED -0x500
// how big a character in the track is drawn, in 256ths of their size, and how much they grow or shrink a frame
#define SCALE_IN_TRACK 0xB0
#define SCALE_FULL 0x100
#define SCALE_STEP 4
// the frame of its fall in the hole when a character's look in the track is made
#define FRAME_TRACK_LOOK 25
// how far below the hole, in pixels, Knuckles climbing up to it from below is held
#define HOLE_BELOW 12
#define HOLE_HELD_BELOW 23
// the number a character carries when no piece of a run has them
#define MARBLE_NONE 0x7F
#define SE_SPRING 170
// a character's state: in the air, curled up, standing on an object, turning with their run, alive or not, held
// still, controls ignored, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IGNORE_INPUT 0x200000
#define MOVESTATE_IA_OVERRIDE 0x400000
// how a character looks: curled up, rolling in the track, and one of Knuckles' looks on a wall, 73, which the
// hole leaves alone
#define CHARSTATE_SPINATTACK 5
#define CHARSTATE_IN_TRACK 32
#define CHARSTATE_73 73
// a character a piece carries, which nothing else can then take
#define ITEM_EFFECT_TELEPORT 0x80
// what sub_80096B0 says of a character: standing on it, or hitting it from below
#define COLL_STOOD_ON 0x8
#define COLL_HIT_BELOW 0x10000
// the jump and attack buttons, as the player has set them
#define BUTTON_JUMP gUnknown_030060E0[0]
#define BUTTON_ATTACK gUnknown_030060E0[1]

// whether a piece has a character, each a bit of its number
#define GET_BIT(x, n) (((x) >> (n)) & 1)
#define SET_BIT(x, n) ((x) |= (1 << (n)))
#define CLEAR_BIT(x, n) ((x) &= ~(1 << (n)))

/** The character as wide and as high from its middle as said. It's a loop that runs once, as the original's was,
 *  which the console's compiler needs to make the same code after it. */
#define SET_HEIGHT(p, width, height) \
  do {                               \
    PlayerSetHeight((p), (height));  \
    (p)->unkE = (width);             \
    (p)->unkF = (height);            \
  } while (0)

/** A turn's task: its entity, a sprite it never shows, its number in its run, the frames it takes to carry a
 *  character and how far each is, where it caught each, in pixels, how far it carries them across and down, where
 *  each was the frame before, in 256ths of a pixel, and which characters it has, each a bit. */
struct MarbleTrackDir {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 number;
  /* 0x3D */ u8 frames;
  /* 0x3E */ u8 frame[2];
  /* 0x40 */ s32 startX[2];
  /* 0x48 */ s32 startY[2];
  /* 0x50 */ s32 distance[2];
  /* 0x58 */ s32 lastX[2];
  /* 0x60 */ s32 lastY[2];
  /* 0x68 */ u8 carrying;
};

/** The hole's task: its entity, its sprite, how many frames each character has fallen, which it has, each a bit, the
 *  frames of its fall, how far each has fallen, in 256ths of a pixel, the most it lets them fall, in pixels, and how
 *  far across it moves them over its frames. */
struct MarbleTrackEntrance {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 frame[2];
  /* 0x3E */ u8 carrying;
  /* 0x3F */ u8 frames;
  /* 0x40 */ s32 fallen[2];
  /* 0x48 */ s16 maxFall;
  /* 0x4A */ s16 distanceX;
};

/** The end's task: its entity, its sprite, its entity's first number in pixels, which it never reads, which
 *  characters it has, each a bit, whether it catches to its left, and where each character it throws is, in 256ths
 *  of a pixel. */
struct MarbleTrackExit {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 unk3C;
  /* 0x40 */ u8 carrying;
  /* 0x41 */ u8 left;
  /* 0x44 */ s32 thrownX[2];
  /* 0x4C */ s32 thrownY[2];
};

/** CreateEntity_MarbleTrack_Dir, 0x08081EB4: a turn's task for its entity on the map, run after the tasks before it
 *  by its number in its run, with nobody in it: from its entity, how far across and down it carries a character, in
 *  frames as many as its third number, and its number in its run. */
void CreateEntity_MarbleTrack_Dir(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_MarbleTrack_Dir), sizeof(struct MarbleTrackDir), 0x2000 | me->d[3], 0, NULL);
  struct MarbleTrackDir *dir = TASK_DATA(t);
  s32 i;

  dir->base.regionX = regionX;
  dir->base.regionY = regionY;
  dir->base.me = me;
  dir->base.meX = me->x;
  dir->base.id = id;

  dir->frames = me->d[2];
  for (i = 0; i < 2; i++) {
    dir->frame[i] = 0;
    dir->startX[i] = 0;
    dir->startY[i] = 0;
    dir->lastX[i] = 0;
    dir->lastY[i] = 0;
  }

  dir->distance[0] = (s8)me->d[0] * 8;
  dir->distance[1] = (s8)me->d[1] * 8;

  dir->carrying = 0;
  dir->number = me->d[3];

  SET_MAP_ENTITY_INITIALIZED(me);
}

// (for the console's time: what each choice of a turn's task came to for the character `i`, and what it multiplies)
#define TURN_TIME(i, ...)                                                                                            \
  TIME_WALK(marbleTurnRuns, at,                                                                                      \
            TIME_IF(TIME_FIRST, (i) == 0) | TIME_IF(TIME_MORE, (i) + 1 < (s8)gUnknown_03005088)                      \
             | TIME_IF(MARBLE_TURN_DEAD, PLAYER_AT(i).moveState & MOVESTATE_DEAD)                                    \
             | TIME_IF(MARBLE_TURN_CARRIED, GET_BIT(dir->carrying, i))                                               \
             | TIME_IF(MARBLE_TURN_SAME, (s8)PLAYER_AT(i).unk6D[0] == dir->number)                                   \
             | TIME_IF(MARBLE_TURN_ENDED, dir->frame[i] >= dir->frames)                                              \
             | TIME_IF(MARBLE_TURN_LATER, (s8)PLAYER_AT(i).unk6D[0] > dir->number)                                   \
             | TIME_IF(MARBLE_TURN_HELD, PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE)                             \
             | TIME_IF(MARBLE_TURN_EARLIER, (s8)PLAYER_AT(i).unk6D[0] < dir->number)                                 \
             | TIME_IF(MARBLE_TURN_NUMBERED, dir->number != 0)                                                       \
             | TIME_IF(MARBLE_TURN_IN_LEFT, atX - DIR_REACH_X <= (PLAYER_AT(i).x >> 8))                           \
             | TIME_IF(MARBLE_TURN_IN_RIGHT, atX + DIR_REACH_X >= (PLAYER_AT(i).x >> 8))                          \
             | TIME_IF(MARBLE_TURN_IN_TOP, atY - DIR_REACH_Y <= (PLAYER_AT(i).y >> 8))                            \
             | TIME_IF(MARBLE_TURN_IN_BOTTOM, atY + DIR_REACH_Y >= (PLAYER_AT(i).y >> 8))                         \
             | TIME_IF(MARBLE_TURN_BUSY, dir->carrying & 0x3)                                                        \
             | TIME_IF(TIME_OFF_ACROSS, (u16)(screenX + 128) > 240 + 256)                                            \
             | TIME_IF(TIME_OFF_UP, screenY + 128 < 0) | TIME_IF(TIME_OFF_DOWN, screenY > 160 + 128), ##__VA_ARGS__)

/** Task_MarbleTrack_Dir, 0x08081F60: the turn carrying each character alive it has, still in its run's piece, along
 *  its line from where it caught them, a step each frame, until its frames are over, when it gives them their
 *  controls back, stopped, and lets them go; one a later piece has taken it lets go of. It catches a character an
 *  earlier piece of its run carries, or anyone when its number is 0, who comes within 8 pixels across and 10 up or
 *  down of it, curled up and held still, with a spring's sound. It goes once it's off the screen with nobody in it. */
void Task_MarbleTrack_Dir(void) {
  s16 worldX, worldY;
  s16 screenX, screenY;
  struct MapEntity *me;
  struct MarbleTrackDir *dir = TASK_DATA(gCurTask);
  s32 i;
  me = dir->base.me;

  worldX = TO_WORLD_POS(dir->base.meX, dir->base.regionX);
  worldY = TO_WORLD_POS(me->y, dir->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;

#ifndef MATCHING
  // (for the macro of the console's time, as the console's stack can't move a local that a macro names)
  s32 atX = worldX, atY = worldY;
#endif
  TIME_WALK_FROM(at, 0x08081F60);
  i = 0;
  do {
    TURN_TIME(i, dir->distance[0]);
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (GET_BIT(dir->carrying, i)) {
        if ((s8)PLAYER_AT(i).unk6D[0] == dir->number) {
          s32 x, y;

          TIME_DIV(dir->distance[0] * dir->frame[i], dir->frames);
          x = Div(dir->distance[0] * dir->frame[i], dir->frames);
          TURN_TIME(i, dir->distance[1]);
          TIME_DIV(dir->distance[1] * dir->frame[i], dir->frames);
          y = Div(dir->distance[1] * dir->frame[i], dir->frames);

          PLAYER_AT(i).x = (dir->startX[i] + x) << 8;
          PLAYER_AT(i).y = (dir->startY[i] + y) << 8;

          PLAYER_AT(i).speedAirX = PLAYER_AT(i).x - dir->lastX[i];
          PLAYER_AT(i).speedAirY = PLAYER_AT(i).y - dir->lastY[i];

          if ((++dir->frame[i] >= dir->frames) || ((s8)PLAYER_AT(i).unk6D[0] > dir->number)) {
            TURN_TIME(i);
            if ((s8)PLAYER_AT(i).unk6D[0] == dir->number) {
              PLAYER_AT(i).moveState &= ~MOVESTATE_IGNORE_INPUT;
              PLAYER_AT(i).unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);
              PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
              PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_TELEPORT;
              PLAYER_AT(i).speedAirY = 0;
              PLAYER_AT(i).speedAirX = 0;
              PLAYER_AT(i).speedGroundX = 0;
            }
            CLEAR_BIT(dir->carrying, i);
          } else {
            TURN_TIME(i);
            PLAYER_AT(i).moveState |= MOVESTATE_IGNORE_INPUT;
            PLAYER_AT(i).unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);
            PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;

            PLAYER_AT(i).speedGroundX = 0;
            PLAYER_AT(i).unk38 = 0;
            PLAYER_AT(i).unk3A = 0;
            SET_HEIGHT(&PLAYER_AT(i), 6, 14);
            TURN_TIME(i);
            SET_BIT(dir->carrying, i);
          }

          dir->lastX[i] = PLAYER_AT(i).x;
          dir->lastY[i] = PLAYER_AT(i).y;
        } else {
          CLEAR_BIT(dir->carrying, i);
        }
      } else {
        if (((PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE) && ((s8)PLAYER_AT(i).unk6D[0] < dir->number))
            || !dir->number) {
          if ((worldX - DIR_REACH_X <= (PLAYER_AT(i).x >> 8)) && (worldX + DIR_REACH_X >= (PLAYER_AT(i).x >> 8))
              && (worldY - DIR_REACH_Y <= (PLAYER_AT(i).y >> 8)) && (worldY + DIR_REACH_Y >= (PLAYER_AT(i).y >> 8))) {
            dir->frame[i] = 0;

            PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
            PLAYER_AT(i).moveState |= MOVESTATE_IGNORE_INPUT;
            PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;

            dir->startX[i] = PLAYER_AT(i).x >> 8;
            dir->startY[i] = PLAYER_AT(i).y >> 8;

            PLAYER_AT(i).speedAirY = 0;
            PLAYER_AT(i).speedAirX = 0;
            PLAYER_AT(i).speedGroundX = 0;
            PLAYER_AT(i).unk38 = 0;
            PLAYER_AT(i).unk3A = 0;

            SET_HEIGHT(&PLAYER_AT(i), 6, 14);
            TURN_TIME(i);

            m4aSongNumStart(SE_SPRING);
            TURN_TIME(i);

            SET_BIT(dir->carrying, i);

            PLAYER_AT(i).unk6D[0] = dir->number;
            PLAYER_AT(i).itemEffect |= ITEM_EFFECT_TELEPORT;
          }
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  TURN_TIME(0);
  if (!(dir->carrying & 0x3)) {
    if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, dir->base.meX);
      TaskDestroy(gCurTask);
      TURN_TIME(0);
      return;
    }
  }
}

/** CreateEntity_MarbleTrack_Entrance, 0x08082BE0: the hole's task for its entity on the map, run after the tasks
 *  before it by its entity's fourth number, its run's, with nobody in it: from its entity, the frames of its fall,
 *  how far across it moves a character over them, and the most it lets them fall. Its sprite starts at the entity's
 *  taken mark in tiles across, as the original's did, until its task puts it on the screen. */
void CreateEntity_MarbleTrack_Entrance(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_MarbleTrack_Entrance), sizeof(struct MarbleTrackEntrance), 0x1900 + me->d[3],
                              0, CODE(TaskDestructor_MarbleTrack_Entrance));
  struct MarbleTrackEntrance *entrance = TASK_DATA(t);
  struct Sprite *s = &entrance->s;

  entrance->base.regionX = regionX;
  entrance->base.regionY = regionY;
  entrance->base.me = me;
  entrance->base.meX = me->x;
  entrance->base.id = id;

  entrance->frames = me->d[0];
  entrance->frame[0] = 0;
  entrance->fallen[0] = 0;
  entrance->frame[1] = 0;
  entrance->fallen[1] = 0;
  entrance->maxFall = me->d[2];
  entrance->carrying = 0;
  entrance->distanceX = (s8)me->d[1];

  SET_MAP_ENTITY_INITIALIZED(me);

  s->x = regionX * 256 + 0xFE * 8;
  s->y = TO_WORLD_POS(me->y, regionY);

  s->graphics.dest = VramMalloc(TILES_MARBLE_TRACK);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_MARBLE_TRACK_EXIT;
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

/** Task_MarbleTrack_Entrance, 0x08082D28: the hole letting each character alive it has fall ever faster, moved
 *  across along its line as the frames go, drawn in the track's look, growing back from 176/256 of their size, with
 *  the look in the track made 25 frames in, until the frames or the fall it allows are over, or a later piece of its
 *  run has them, when it lets them go. A character no piece has who stands on it falls in, curled up and held still,
 *  with a spring's sound. Knuckles on a wall, but not in its look 73, who hits it from more than 12 pixels below
 *  is held 23 pixels below it. Off the screen with nobody in it, it lets go of anyone it had and goes. */
void Task_MarbleTrack_Entrance(void) {
  s16 worldX, worldY;
  s16 screenY, screenX;
  struct MarbleTrackEntrance *entrance = TASK_DATA(gCurTask);
  struct Sprite *s = &entrance->s;
  struct MapEntity *me = entrance->base.me;
  s32 i;

  worldX = TO_WORLD_POS(entrance->base.meX, entrance->base.regionX);
  worldY = TO_WORLD_POS(me->y, entrance->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      s32 x;
      if (GET_BIT(entrance->carrying, i)) {
        PLAYER_AT(i).speedAirY += MARBLE_GRAVITY;

        x = (worldX + Div(entrance->distanceX * entrance->frame[i], entrance->frames)) << 8;

        PLAYER_AT(i).y += PLAYER_AT(i).speedAirY;
        entrance->fallen[i] = entrance->fallen[i] + PLAYER_AT(i).speedAirY;
        PLAYER_AT(i).x = x;
        PLAYER_AT(i).unk54 += SCALE_STEP;

        if ((s16)PLAYER_AT(i).unk54 > SCALE_FULL) {
          PLAYER_AT(i).unk54 = SCALE_FULL;
        }

        PLAYER_AT(i).unk56 = (s16)PLAYER_AT(i).unk54;

        if (entrance->frame[i] == FRAME_TRACK_LOOK) {
          Player_Tails_InitGfxMarbleTrack(&PLAYER_AT(i));
        }

        if ((++entrance->frame[i] >= entrance->frames) || ((entrance->fallen[i] >> 8) > entrance->maxFall)
            || (((s8)PLAYER_AT(i).unk6D[0] != MARBLE_NONE) && (s8)PLAYER_AT(i).unk6D[0] > me->d[3])) {
          CLEAR_BIT(entrance->carrying, i);
        } else {
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
          PLAYER_AT(i).speedAirX = 0;
          PLAYER_AT(i).speedGroundX = 0;
          PLAYER_AT(i).unk40 = CHARSTATE_IN_TRACK;
          SET_HEIGHT(&PLAYER_AT(i), 6, 14);
          SET_BIT(entrance->carrying, i);
        }
      } else {
        x = PLAYER_AT(i).x;

        if (sub_80549FC() && ((s8)PLAYER_AT(i).unk40 != CHARSTATE_73)) {
          if (PLAYER_AT(i).y > (worldY << 8) + (HOLE_BELOW << 8)) {
            if (sub_80096B0(s, worldX, worldY, &PLAYER_AT(i)) & COLL_HIT_BELOW) {
              PLAYER_AT(i).y = (worldY + HOLE_HELD_BELOW) << 8;
            }
          }
        } else if (((s8)PLAYER_AT(i).unk6D[0] == MARBLE_NONE)
                   && sub_80096B0(s, worldX, worldY, &PLAYER_AT(i)) & COLL_STOOD_ON) {
          entrance->frame[i] = 0;
          entrance->fallen[i] = 0;
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
          PLAYER_AT(i).unk6D[0] = me->d[3];

          PLAYER_AT(i).speedAirY = 0;
          PLAYER_AT(i).speedAirX = 0;
          PLAYER_AT(i).speedGroundX = 0;
          PLAYER_AT(i).unk3A = 0;
          PLAYER_AT(i).unk38 = 0;
          PLAYER_AT(i).unk40 = CHARSTATE_IN_TRACK;
          PLAYER_AT(i).unk54 = SCALE_IN_TRACK;
          PLAYER_AT(i).unk56 = SCALE_IN_TRACK;

          SET_HEIGHT(&PLAYER_AT(i), 6, 14);

          m4aSongNumStart(SE_SPRING);

          SET_BIT(entrance->carrying, i);

          PLAYER_AT(i).x = x;
          PLAYER_AT(i).itemEffect |= ITEM_EFFECT_TELEPORT;
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (!(entrance->carrying & 0x3)) {
    if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
      s32 i = 0;
      do {
        if (GET_BIT(entrance->carrying, i)) {
          if (me->d[3] == (s8)PLAYER_AT(i).unk6D[0]) {
            PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
            PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_TELEPORT;
          }
        }
      } while (++i < (s8)gUnknown_03005088);

      SET_MAP_ENTITY_NOT_INITIALIZED(me, entrance->base.meX);
      TaskDestroy(gCurTask);
      return;
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** TaskDestructor_MarbleTrack_Entrance, 0x080833BC: the hole gone, its sprite's tiles given back. */
void TaskDestructor_MarbleTrack_Entrance(struct Task *t) {
  struct MarbleTrackEntrance *entrance = TASK_DATA(t);
  VramFree(entrance->s.graphics.dest);
}

/** CreateEntity_MarbleTrack_Exit, 0x080833D0: the end's task for its entity on the map, run after the tasks before it
 *  by its entity's second number, with nobody in it, catching to its left when its entity's third number is set.
 *  Its sprite starts at the entity's taken mark in tiles across, as the original's did, until its task puts it on
 *  the screen. */
void CreateEntity_MarbleTrack_Exit(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_MarbleTrack_Exit), sizeof(struct MarbleTrackExit), 0x2100 + (s8)me->d[1], 0,
                              CODE(TaskDestructor_MarbleTrack_Exit));
  struct MarbleTrackExit *end = TASK_DATA(t);
  struct Sprite *s = &end->s;

  end->base.regionX = regionX;
  end->base.regionY = regionY;
  end->base.me = me;
  end->base.meX = me->x;
  end->base.id = id;

  end->carrying = 0;
  end->thrownX[0] = 0;
  end->thrownY[0] = 0;
  end->thrownX[1] = 0;
  end->thrownY[1] = 0;
  end->unk3C = (s8)me->d[0] * 8;
  end->left = me->d[2];

  SET_MAP_ENTITY_INITIALIZED(me);

  s->x = regionX * 256 + 0xFE * 8;
  s->y = TO_WORLD_POS(me->y, regionY);

  s->graphics.dest = VramMalloc(TILES_MARBLE_TRACK);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_MARBLE_TRACK_EXIT;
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

// (for the console's time: what each choice of an end's task came to for the character `i`, `small` whether they'd shrink too far)
#define EXIT_TIME(i, small)                                                                                \
  TIME_WALK(marbleExitRuns, at,                                                                            \
            TIME_IF(TIME_FIRST, (i) == 0) | TIME_IF(TIME_MORE, (i) + 1 < (s8)gUnknown_03005088)            \
             | TIME_IF(MARBLE_EXIT_LEFT, end->left != 0)                                                   \
             | TIME_IF(MARBLE_EXIT_DEAD, PLAYER_AT(i).moveState & MOVESTATE_DEAD)                          \
             | TIME_IF(MARBLE_EXIT_CARRIED, GET_BIT(end->carrying, i)) | TIME_IF(MARBLE_EXIT_SMALL, small) \
             | TIME_IF(MARBLE_EXIT_FALLING, PLAYER_AT(i).speedAirY > 0)                                    \
             | TIME_IF(MARBLE_EXIT_TRACKED, (s8)PLAYER_AT(i).unk6D[0] != MARBLE_NONE)                      \
             | TIME_IF(MARBLE_EXIT_IN_LEFT, fromX <= (PLAYER_AT(i).x >> 8))                     \
             | TIME_IF(MARBLE_EXIT_IN_RIGHT, fromX + EXIT_REACH >= (PLAYER_AT(i).x >> 8))       \
             | TIME_IF(MARBLE_EXIT_IN_TOP, atY - EXIT_REACH <= (PLAYER_AT(i).y >> 8))                   \
             | TIME_IF(MARBLE_EXIT_IN_BOTTOM, atY + EXIT_REACH >= (PLAYER_AT(i).y >> 8))                \
             | TIME_IF(MARBLE_EXIT_IGNORING, PLAYER_AT(i).moveState & MOVESTATE_IGNORE_INPUT)              \
             | TIME_IF(TIME_OFF_ACROSS, (u16)(screenX + 128) > 240 + 256)                                  \
             | TIME_IF(TIME_OFF_UP, screenY + 128 < 0) | TIME_IF(TIME_OFF_DOWN, screenY > 160 + 128))

/** Task_MarbleTrack_Exit, 0x080834F8: the end throwing each character alive it has up, slowing as they rise, where
 *  it caught them across, shrinking to 176/256 of their size, until they start to fall, when they're curled up, no
 *  longer flying or boosting, at their full size, with their controls back, and it lets them go. It catches a
 *  character any piece of a run has, who comes into the box 24 pixels wide beside it, to its right or its left, and
 *  24 above and below it, thrown up 5 pixels a frame, curled up and in the air, turning with their run, with a
 *  spring's sound, and no piece has them any more. A character with their controls stands on it. Off the screen, it
 *  gives anyone it has their controls back and goes. */
void Task_MarbleTrack_Exit(void) {
  s16 worldX, worldY;
  s16 screenX, screenY;
  s16 boxFrom;
  struct MarbleTrackExit *end = TASK_DATA(gCurTask);
  struct Sprite *s = &end->s;
  struct MapEntity *me = end->base.me;
  s32 i;

  worldX = TO_WORLD_POS(end->base.meX, end->base.regionX);
  worldY = TO_WORLD_POS(me->y, end->base.regionY);

  screenX = worldX - gStageCamera.x;
  screenY = worldY - gStageCamera.y;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (end->left != 0) {
    boxFrom = -EXIT_REACH;
  } else {
    boxFrom = 0;
  }

#ifndef MATCHING
  // (for the macro of the console's time, as the console's stack can't move a local that a macro names)
  s32 fromX = worldX + boxFrom, atY = worldY;
#endif
  TIME_WALK_FROM(at, 0x080834F8);
  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (GET_BIT(end->carrying, i)) {
        PLAYER_AT(i).speedAirY += MARBLE_GRAVITY;

        end->thrownY[i] += PLAYER_AT(i).speedAirY;
        PLAYER_AT(i).y = end->thrownY[i];
        PLAYER_AT(i).x = end->thrownX[i];
        PLAYER_AT(i).unk54 -= SCALE_STEP;

        EXIT_TIME(i, (s16)PLAYER_AT(i).unk54 < SCALE_IN_TRACK);
        if ((s16)PLAYER_AT(i).unk54 < SCALE_IN_TRACK) {
          PLAYER_AT(i).unk54 = SCALE_IN_TRACK;
        }

        PLAYER_AT(i).unk56 = (s16)PLAYER_AT(i).unk54;
        PLAYER_AT(i).moveState |= MOVESTATE_IGNORE_INPUT;
        PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;

        if (PLAYER_AT(i).speedAirY > 0) {
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          EXIT_TIME(i, FALSE);
          PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
          PLAYER_AT(i).moveState &= ~MOVESTATE_IGNORE_INPUT;
          PLAYER_AT(i).unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);
          PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
          CLEAR_BIT(end->carrying, i);
          PLAYER_AT(i).unk54 = SCALE_FULL;
          PLAYER_AT(i).unk56 = SCALE_FULL;
          PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_TELEPORT;
        }
      } else {
        EXIT_TIME(i, FALSE);
        if ((s8)PLAYER_AT(i).unk6D[0] != MARBLE_NONE) {
          if ((worldX + boxFrom <= (PLAYER_AT(i).x >> 8)) && (worldX + boxFrom + EXIT_REACH >= (PLAYER_AT(i).x >> 8))
              && (worldY - EXIT_REACH <= (PLAYER_AT(i).y >> 8)) && (worldY + EXIT_REACH >= (PLAYER_AT(i).y >> 8))) {
            if (!GET_BIT(end->carrying, i)) {
              end->thrownX[i] = PLAYER_AT(i).x;
              end->thrownY[i] = PLAYER_AT(i).y;
            }

            Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
            EXIT_TIME(i, FALSE);

            PLAYER_AT(i).moveState &= ~MOVESTATE_100;
            PLAYER_AT(i).moveState |= MOVESTATE_FLIP_WITH_MOVE_DIR;
            PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
            PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
            PLAYER_AT(i).moveState |= MOVESTATE_IGNORE_INPUT;
            PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;

            PLAYER_AT(i).speedAirY = EXIT_SPEED;
            PLAYER_AT(i).speedAirX = 0;
            PLAYER_AT(i).speedGroundX = 0;
            PLAYER_AT(i).unk38 = 0;
            PLAYER_AT(i).unk3A = 0;

            SET_HEIGHT(&PLAYER_AT(i), 6, 14);
            EXIT_TIME(i, FALSE);

            m4aSongNumStart(SE_SPRING);
            EXIT_TIME(i, FALSE);

            PLAYER_AT(i).unk6D[0] = MARBLE_NONE;

            SET_BIT(end->carrying, i);

            PLAYER_AT(i).itemEffect |= ITEM_EFFECT_TELEPORT;
          }
        }

        if (!(PLAYER_AT(i).moveState & MOVESTATE_IGNORE_INPUT)) {
          sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));
          EXIT_TIME(i, FALSE);
        }
      }
    }
#ifndef MATCHING
    else {
      EXIT_TIME(i, FALSE);
    }
#endif
  } while (++i < (s8)gUnknown_03005088);

#ifndef MATCHING
  i = 0;
  EXIT_TIME(i, FALSE);
#endif
  if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
    s32 i = 0;
    do {
      EXIT_TIME(i, FALSE);
      if (GET_BIT(end->carrying, i)) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_IGNORE_INPUT;
        PLAYER_AT(i).unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);
        PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
      }
    } while (++i < (s8)gUnknown_03005088);

    SET_MAP_ENTITY_NOT_INITIALIZED(me, end->base.meX);
    TaskDestroy(gCurTask);
    EXIT_TIME(0, FALSE);
    return;
  }

  UpdateSpriteAnimation(s);
  EXIT_TIME(0, FALSE);
  DisplaySprite(s);
  EXIT_TIME(0, FALSE);
}

/** TaskDestructor_MarbleTrack_Exit, 0x08083B68: the end gone, its sprite's tiles given back. */
void TaskDestructor_MarbleTrack_Exit(struct Task *t) {
  struct MarbleTrackExit *end = TASK_DATA(t);
  VramFree(end->s.graphics.dest);
}
