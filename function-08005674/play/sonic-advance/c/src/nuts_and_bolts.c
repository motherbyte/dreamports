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
  struct Task *t = TaskCreate(CODE(Task_NutsAndBolts), sizeof(struct NutsAndBolts), priority, 0, dtor);
  struct NutsAndBolts *nuts = TASK_DATA(t);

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

  return t;
}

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

  if (nuts->qUnk40 != 0) {
    nuts->qUnk40--;
  }

  if (((s->x < -OFF_SCREEN) || (s->x > DISPLAY_WIDTH + OFF_SCREEN) || ((s->y) - OFF_SCREEN > DISPLAY_HEIGHT))
      || ((UpdateSpriteAnimation(s) == ANIM_ENDED) && (nuts->qUnk40 == 0))) {
    TaskDestroy(*taskPtr);
    return;
  }

  DisplaySprite(s);
}

/** TaskDestructor_NutsAndBolts, 0x080177A0: a nut or bolt's tiles given back. */
void TaskDestructor_NutsAndBolts(struct Task *t) {
  struct NutsAndBolts *nuts = TASK_DATA(t);
  TIME(0x080177A0, 0x080177AE, 0x08006C35, IW, IW);
  VramFree(nuts->s.graphics.dest);
  TIME(0x080177B0, 0x080177B2, BACK);
}
