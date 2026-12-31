// The Chao of the Chao Hunt: each waits at one of its course's eight places until a player touches it, and then
// follows them.
#include "core.h"
#include "task.h"
#include "malloc.h"
#include "stage_init.h"
#include "multiplayer.h"

// the picture of a Chao sitting, and the tiles it takes
#define ANIM_CHAO_SITTING 704
#define TILES_CHAO_SITTING 16
// the sound of a Chao caught
#define SE_CHAO_CAUGHT 163
// a Chao with nobody
#define NOBODY 0xFF
// a sprite upside down
#define SPRITE_FLIP_Y 0x800
// the first course of the Chao Hunt, and its last, where the last three places are on a ceiling
#define LEVEL_CHAO_HUNT_A 14
#define LEVEL_CHAO_HUNT_D 17
#define SPAWN_PLACES 8
#define FIRST_PLACE_ON_CEILING 5

/** A Chao's task: its sprite, where it is and how fast it goes, how far the player it follows is and which way, its
 *  number, and the player it follows now and the one it followed the frame before. */
struct Chao {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 qWorldX;
  /* 0x34 */ s32 qWorldY;
  /* 0x38 */ s16 qDistanceToPlayer;
  /* 0x3A */ s16 qSpeedX;
  /* 0x3C */ s16 qSpeedY;
  /* 0x3E */ u16 angle;
  /* 0x40 */ u8 id;
  /* 0x41 */ u8 player;
  /* 0x42 */ u8 playerBefore;
  /* 0x43 */ u8 filler43;
};

// the places a Chao can appear in, for each course
extern const u16 gUnknown_080B8570[][SPAWN_PLACES][2];

struct Task *CreateMultiplayerChao(u8 place, u8 id);
void Task_802816C(void);
void Task_FirstChaoFollows(void);
void Task_SecondChaoFollows(void);
void Task_ThirdChaoFollows(void);
void TaskDestructor_Chao(struct Task *t);

// two boxes that touch, each with the place it's measured from: either's near edge is inside the other
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
#define BOXES_TOUCH(x0, y0, box0, x1, y1, box1)                                                          \
  (((BOX_LEFT(x0, box0) <= BOX_LEFT(x1, box1) && BOX_RIGHT(x0, box0) >= BOX_LEFT(x1, box1))              \
    || (BOX_LEFT(x0, box0) >= BOX_LEFT(x1, box1) && BOX_RIGHT(x1, box1) >= BOX_LEFT(x0, box0)))          \
   && ((BOX_TOP(y0, box0) <= BOX_TOP(y1, box1) && BOX_BOTTOM(y0, box0) >= BOX_TOP(y1, box1))             \
       || (BOX_TOP(y0, box0) >= BOX_TOP(y1, box1) && BOX_BOTTOM(y1, box1) >= BOX_TOP(y0, box0))))

/** CreateMultiplayerChao, 0x08028004: a Chao sitting at one of its course's places, standing on the ground or, in the
 *  last course's last places, upside down on the ceiling. */
struct Task *CreateMultiplayerChao(u8 place, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_802816C), sizeof(struct Chao), 0x2000, 0, CODE(TaskDestructor_Chao));
  struct Chao *chao = TASK_DATA(t);
  struct Sprite *s = &chao->s;
  s16 x, y;

  s->frameFlags = SPRITE_PRIORITY(2);

  x = gUnknown_080B8570[gCurrentLevel - LEVEL_CHAO_HUNT_A][place][0];
  if (gCurrentLevel == LEVEL_CHAO_HUNT_D && place >= FIRST_PLACE_ON_CEILING) {
    s->frameFlags |= SPRITE_FLIP_Y;
    s->frameFlags |= SPRITE_PRIORITY(2);
    y = gUnknown_080B8570[gCurrentLevel - LEVEL_CHAO_HUNT_A][place][1] + 16;
  } else {
    y = gUnknown_080B8570[gCurrentLevel - LEVEL_CHAO_HUNT_A][place][1] - 16;
  }

  chao->id = id;
  chao->player = NOBODY;
  chao->playerBefore = -1;
  chao->qWorldX = x << 8;
  chao->qWorldY = y << 8;
  chao->qDistanceToPlayer = 0;
  chao->angle = 0;

  s->x = (chao->qWorldX >> 8) - gStageCamera.x;
  s->y = (chao->qWorldY >> 8) - gStageCamera.y;
  s->graphics.dest = VramMalloc(TILES_CHAO_SITTING);
  s->oamFlags = SPRITE_OAM_ORDER(16 - id);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_CHAO_SITTING;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;

  return t;
}

/** Task_802816C, 0x0802813C: a Chao sitting where it is. Given to a player by another console, it follows them;
 *  otherwise the first player who touches it, and isn't out of reach, gets it. */
void Task_802816C(void) {
  struct Chao *chao = TASK_DATA(gCurTask);
  struct Sprite *s = &chao->s;

  s->graphics.anim = ANIM_CHAO_SITTING;
  s->variant = 0;
  UpdateSpriteAnimation(s);

  if (chao->player != NOBODY) {
    chao->playerBefore = chao->player;
    if (chao->id == 0) {
      gCurTask->main = CODE(Task_FirstChaoFollows);
    } else if (chao->id == 1) {
      gCurTask->main = CODE(Task_SecondChaoFollows);
    } else {
      gCurTask->main = CODE(Task_ThirdChaoFollows);
    }
  } else {
    u32 i;

    for (i = 0; i < MAX_PLAYERS; i++) {
      struct Task **tasks = gMultiplayerPlayerTasks;
      struct MpPlayer *mpp;

      if (tasks[i] == NULL) {
        break;
      }

      mpp = TASK_DATA(gMultiplayerPlayerTasks[i]);
      if (!(mpp->unk54 & 4)) {
#ifndef MATCHING
        // with the bugs fixed a player with no box out touches nothing, where the cartridge tests the box it had last
        // (chao.js)
        extern int sa_fixes_on(void);
        if (sa_fixes_on() && mpp->s.hitboxes[0].index == -1) continue;
#endif
        if (BOXES_TOUCH(chao->qWorldX >> 8, chao->qWorldY >> 8, s->hitboxes[0], mpp->x, mpp->y, mpp->s.hitboxes[0])) {
          mpp->unk5C |= 0x10000 << chao->id;
          chao->player = i;
          chao->playerBefore = i;

          if (chao->id == 0) {
            gCurTask->main = CODE(Task_FirstChaoFollows);
          } else if (chao->id == 1) {
            gCurTask->main = CODE(Task_SecondChaoFollows);
          } else {
            gCurTask->main = CODE(Task_ThirdChaoFollows);
          }

          m4aSongNumStart(SE_CHAO_CAUGHT);
          break;
        }
      }
    }
  }

  s->x = (chao->qWorldX >> 8) - gStageCamera.x;
  s->y = (chao->qWorldY >> 8) - gStageCamera.y;
  DisplaySprite(s);
}

/** TaskDestructor_Chao, 0x08028C40: the Chao's tiles given back. */
void TaskDestructor_Chao(struct Task *t) {
  struct Chao *chao = TASK_DATA(t);

  VramFree(chao->s.graphics.dest);
}
