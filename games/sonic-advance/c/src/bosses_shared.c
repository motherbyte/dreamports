// What the bosses share: a boss's sprite meeting a player, and the camera closing in on the boss's arena. And two of
// the stage's own that run as Secret Base act 2 ends: the act's background, and the start of the act after it.
#include "core.h"
#include "bosses_shared.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "time.h"

// the player's states
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_DEAD 0x80
// Amy, among the characters
#define CHARACTER_AMY 3
// the screen's height
#define DISPLAY_HEIGHT 160

// a box's sides from where its sprite is
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
// whether two boxes touch: across, then down, each with either one first
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

/** Where the camera's limits go as a boss's arena closes in: its top, bottom, left and right, in the stage's pixels. */
struct CameraBounds {
  /* 0x00 */ s16 top;
  /* 0x02 */ s16 bottom;
  /* 0x04 */ s16 left;
  /* 0x06 */ s16 right;
};

u32 Coll_DamagePlayer(struct StagePlayer *p);
void StageBgUpdate_Zone2_Interior(s32 x, s32 y);

/** Coll_Player_Bosses_2_6, 0x0800BCBC: a boss's sprite at a place meeting one character alive, and what came of it:
 *  1 when the character, in the air, hit its first box with their attack box, which sends them back the way they
 *  came, Amy at half her speed across, 2 when either of its boxes hurt the character's body, and 0 for nothing. */
u32 Coll_Player_Bosses_2_6(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p) {
  struct PlayerSprite2 *sprPlayer = &p->bodySprite->s;

  if (p->moveState & MOVESTATE_DEAD) {
    return 0;
  }

  if ((sprPlayer->hitboxes[1].index != -1) && (s->hitboxes[0].index != -1) && (p->moveState & MOVESTATE_IN_AIR)) {
    if (BOXES_TOUCH(sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[1])) {
      if (p->character != CHARACTER_AMY) {
        p->speedAirX = -p->speedAirX;
        p->speedAirY = -p->speedAirY;
      } else {
        p->speedAirX = p->speedAirX >> 1;
        p->speedAirY = -p->speedAirY;
      }

      return 1;
    }
  }

  if (sprPlayer->hitboxes[0].index != -1) {
    if (s->hitboxes[0].index != -1) {
      if (BOXES_TOUCH(sx, sy, s->hitboxes[0], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[0])) {
        Coll_DamagePlayer(p);
        return 2;
      }
    }

    if (s->hitboxes[1].index != -1) {
      if (BOXES_TOUCH(sx, sy, s->hitboxes[1], p->x >> 8, p->y >> 8, sprPlayer->hitboxes[0])) {
        Coll_DamagePlayer(p);
        return 2;
      }
    }
  }

  return 0;
}

/** Bosses_SetCamBounds, 0x08017170: the camera kept to a boss's arena. Its right limit goes there at once; its top,
 *  left and bottom start where the screen is, the bottom a screen lower if the arena's is lower still, and the task
 *  it answers moves them to the arena's a pixel a frame. */
struct Task *Bosses_SetCamBounds(s16 top, s16 bottom, s16 left, s16 right) {
  struct Task *t;
  struct CameraBounds *bounds;

  t = TaskCreate(CODE(Task_8017244), sizeof(struct CameraBounds), 0x2000, 0, NULL);
  bounds = TASK_DATA(t);

  bounds->top = top;
  bounds->bottom = bottom;
  bounds->left = left;
  bounds->right = right;
  gStageCamera.minY = gStageCamera.y;
  gStageCamera.maxY = gStageCamera.y + DISPLAY_HEIGHT;
  gStageCamera.minX = gStageCamera.x;
  gStageCamera.maxX = right;
  if (bounds->bottom > gStageCamera.maxY) {
    gStageCamera.maxY = gStageCamera.y + DISPLAY_HEIGHT * 2;
  }
#ifndef MATCHING
  // the arena's walls, which the widescreen view doesn't show past (bosses.js setBossCamBounds)
  // (declared where it's called, so the file's other twins are built as they were)
  void sa_wide_arena(int min_x, int max_x, int min_y, int max_y);
  void sa_ach_arena_enter(void);
  sa_wide_arena(left, right, top, bottom);
  sa_ach_arena_enter();
#endif
  return t;
}

/** Task_8017244, 0x080171F8: a frame of the camera's top, bottom and left limits moving a pixel to the arena's, and
 *  once all four are the arena's, the task's end. */
void Task_8017244(void) {
  struct CameraBounds *bounds = TASK_DATA(gCurTask);

  if (bounds->top > gStageCamera.minY) {
    gStageCamera.minY++;
  } else if (bounds->top < gStageCamera.minY) {
    gStageCamera.minY--;
  }

  if (bounds->bottom > gStageCamera.maxY) {
    gStageCamera.maxY++;
  } else if (bounds->bottom < gStageCamera.maxY) {
    gStageCamera.maxY--;
  }

  if (bounds->left > gStageCamera.minX) {
    gStageCamera.minX++;
  } else if (bounds->left < gStageCamera.minX) {
    gStageCamera.minX--;
  }

  if ((bounds->top == gStageCamera.minY) && (bounds->bottom == gStageCamera.maxY) && (bounds->left == gStageCamera.minX)
      && (bounds->right == gStageCamera.maxX)) {
    TaskDestroy(gCurTask);
  }
}

/** StageInit_Zone3Act1, 0x0803D854: Casino Paradise act 1's own start, made as Secret Base act 2 ends: its eleven
 *  background animations, one of them twice, and its song. */
void StageInit_Zone3Act1(void) {
  TIME(0x0803D854, 0x0803D866, 0x0800CF05);
  sub_800CF04(0x2000, 0x330, 0, NULL);
  TIME(0x0803D868, 0x0803D872, 0x0800CF05);
  sub_800CF04(0x2000, 0x331, 0, NULL);
  TIME(0x0803D874, 0x0803D87E, 0x0800CF05);
  sub_800CF04(0x2000, 0x332, 0, NULL);
  TIME(0x0803D880, 0x0803D88C, 0x0800CF05);
  sub_800CF04(0x2000, 0x338, 0, NULL);
  TIME(0x0803D88E, 0x0803D898, 0x0800CF05);
  sub_800CF04(0x2000, 0x339, 0, NULL);
  TIME(0x0803D89A, 0x0803D8A6, 0x0800CF05);
  sub_800CF04(0x2000, 0x33B, 0, NULL);
  TIME(0x0803D8A8, 0x0803D8B2, 0x0800CF05);
  sub_800CF04(0x2000, 0x33B, 0, NULL);
  TIME(0x0803D8B4, 0x0803D8C0, 0x0800CF05);
  sub_800CF04(0x2000, 0x33C, 0, NULL);
  TIME(0x0803D8C2, 0x0803D8CC, 0x0800CF05);
  sub_800CF04(0x2000, 0x34B, 0, NULL);
  TIME(0x0803D8CE, 0x0803D8DA, 0x0800CF05);
  sub_800CF04(0x2000, 0x34C, 0, NULL);
  TIME(0x0803D8DC, 0x0803D8E6, 0x0800CF05);
  sub_800CF04(0x2000, 0x33A, 0, NULL);
  TIME(0x0803D8E8, 0x0803D8EC, 0x080977E5);
  m4aSongNumStart(16);
  TIME(0x0803D8EE, 0x0803D8F2, BACK);
}

/** StageBgUpdate_Zone2Act2, 0x0803F86C: Secret Base act 2's background: the walls inside all the way, as act 1's
 *  past its sky, from the camera's place less the camera's two numbers at 0x10 and 0x12, as act 1's takes it. */
void StageBgUpdate_Zone2Act2(s32 x, s32 y) {
  struct StageCamera *cam = &gStageCamera;

  x -= cam->unk10;
  y -= cam->unk12;
  TIME(0x0803F86C, 0x0803F87E, 0x0803E845, IW, IW);

  StageBgUpdate_Zone2_Interior(x, y);
  TIME(0x0803F880, 0x0803F884, BACK);
}
