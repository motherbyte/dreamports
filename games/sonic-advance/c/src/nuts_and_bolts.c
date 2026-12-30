// The nuts and bolts, and the bits of a boss, that fly off it once it's beaten, and fall away off the screen.
#include "core.h"
#include "bosses.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "time.h"

// the screen's size
#define DISPLAY_WIDTH 240
#define DISPLAY_HEIGHT 160
// how far off the screen a nut or bolt goes before it's gone
#define OFF_SCREEN 32
// what UpdateSpriteAnimation says when an animation has ended
#define ANIM_ENDED 0

/** CreateNutsAndBoltsTask, 0x08017650: a nut or bolt, its task and sprite, with its tiles where it's told, still at
 *  the stage's corner until it's given where it is and how it moves. */
struct Task *CreateNutsAndBoltsTask(u16 priority, void *tiles, u16 anim, u8 variant, TaskDestructor dtor) {
  struct Task *t;
  struct NutsAndBolts *nuts;

  TIME(0x08017650, 0x08017682, 0x08001589u);
  t = TaskCreate(CODE(Task_NutsAndBolts), sizeof(struct NutsAndBolts), priority, 0, dtor);
  nuts = TASK_DATA(t);

  nuts->qUnk30 = 0;
  nuts->qUnk34 = 0;
  nuts->qUnk38 = 0;
  nuts->qUnk3A = 0;
  nuts->qUnk3A = 0;
  nuts->qUnk3C = 0;
  nuts->qUnk3E = 0;
  nuts->qUnk40 = 0;

  nuts->s.x = 0;
  nuts->s.y = 0;
  nuts->s.graphics.dest = tiles;
  nuts->s.oamFlags = 0;
  nuts->s.graphics.size = 0;
  nuts->s.graphics.anim = anim;
  nuts->s.variant = variant;
  nuts->s.animCursor = 0;
  nuts->s.qAnimDelay = 0;
  nuts->s.prevVariant = -1;
  nuts->s.animSpeed = SPRITE_ANIM_SPEED_1;
  nuts->s.palId = 0;
  nuts->s.hitboxes[0].index = -1;
  nuts->s.frameFlags = SPRITE_PRIORITY(0);

  TIME(0x08017684, 0x080176EC, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW);
  return t;
}

#ifndef MATCHING
// (for the console's time: a nut or bolt's animation brought on a frame, and the tests of what that says and of the
// frames it has left, as the original makes them)
static s32 UpdateAnimationTimed(struct NutsAndBolts *nuts) {
  s32 res;

  TIME(0x0801776E, 0x08017772, 0x080034CDu);
  res = UpdateSpriteAnimation(&nuts->s);
  TIME(0x08017774, 0x08017776, res != ANIM_ENDED ? 0x08017795u : 0x08017779u);
  if (res == ANIM_ENDED) TIME(0x08017778, 0x0801777C, nuts->qUnk40 != 0 ? 0x08017795u : 0x0801777Fu, IW);
  return res;
}
#define UPDATE_ANIMATION(nuts) UpdateAnimationTimed(nuts)
#else
#define UPDATE_ANIMATION(nuts) UpdateSpriteAnimation(&(nuts)->s)
#endif

/** Task_NutsAndBolts, 0x08017704: a frame of a nut or bolt moving as it's told, faster or slower each frame, until
 *  it's off the screen, or its animation has ended and its frames are up. */
void Task_NutsAndBolts(void) {
  // the running task, kept by where it's held, as the original's compiler keeps that for the end
  struct Task **taskPtr = &gCurTask;
  struct NutsAndBolts *nuts = TASK_DATA(*taskPtr);
  struct Sprite *s = &nuts->s;

  nuts->qUnk38 += nuts->qUnk3C;
  nuts->qUnk3A += nuts->qUnk3E;
  nuts->qUnk30 += nuts->qUnk38;
  nuts->qUnk34 += nuts->qUnk3A;

  s->x = (nuts->qUnk30 >> 8) - gStageCamera.x;
  s->y = (nuts->qUnk34 >> 8) - gStageCamera.y;

#ifndef MATCHING
  // (for the console's time: whether the frames left were counted down, and whether it's off the screen across,
  // then down)
  {
    int off = (s->x < -OFF_SCREEN) || (s->x > DISPLAY_WIDTH + OFF_SCREEN);

    if (nuts->qUnk40 != 0) {
      TIME(0x08017704, 0x08017762, off ? 0x0801777Fu : 0x08017765u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
           IW, IW, IW, IW, IW, IW, IW, IW);
    } else {
      TIME(0x08017704, 0x08017750, 0x08017757u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
           IW);
      TIME(0x08017756, 0x08017762, off ? 0x0801777Fu : 0x08017765u, IW);
    }
    if (!off) TIME(0x08017764, 0x0801776C, (s->y) - OFF_SCREEN > DISPLAY_HEIGHT ? 0x0801777Fu : 0x0801776Fu, IW);
  }
#endif
  if (nuts->qUnk40 != 0) {
    nuts->qUnk40--;
  }

  if (((s->x < -OFF_SCREEN) || (s->x > DISPLAY_WIDTH + OFF_SCREEN) || ((s->y) - OFF_SCREEN > DISPLAY_HEIGHT))
      || ((UPDATE_ANIMATION(nuts) == ANIM_ENDED) && (nuts->qUnk40 == 0))) {
    TIME(0x0801777E, 0x08017782, 0x08001621u, IW);
    TaskDestroy(*taskPtr);
    TIME(0x08017784, 0x08017784, 0x0801779Bu);
    TIME(0x0801779A, 0x0801779E, BACK);
    return;
  }

  TIME(0x08017794, 0x08017798, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0801779A, 0x0801779E, BACK);
}

/** TaskDestructor_NutsAndBolts, 0x080177A0: a nut or bolt's tiles given back. */
void TaskDestructor_NutsAndBolts(struct Task *t) {
  struct NutsAndBolts *nuts = TASK_DATA(t);
  TIME(0x080177A0, 0x080177AE, 0x08006C35, IW, IW);
  VramFree(nuts->s.graphics.dest);
  TIME(0x080177B0, 0x080177B2, BACK);
}
