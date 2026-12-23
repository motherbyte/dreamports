// The screen shaking, as when a boss lands or the capsule drops: the camera moved back and forth a little each frame,
// less each time, for so many frames.
#include "core.h"
#include "bosses.h"
#include "stage_init.h"
#include "task.h"
#include "time.h"

// how the shake moves the screen: by a random amount or along a wave, only one way or the other, every other frame
// only, across and down
#define SCREENSHAKE_RANDOM_VALUE 0x10
#define SCREENSHAKE_FACTOR_MASK 3
#define SCREENSHAKE_FACTOR_POSITIVE 1
#define SCREENSHAKE_FACTOR_NEGATIVE 2
#define SCREENSHAKE_EVERY_OTHER_FRAME 0x20
#define SCREENSHAKE_HORIZONTAL 0x40
#define SCREENSHAKE_VERTICAL 0x80
// a turn, in 1024ths
#define ONE_CYCLE 0x3FF
// the shake's place among the tasks
#define SCREENSHAKE_PRIORITY 0xEFF

#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)
#define ABS(n) ((n) >= 0 ? (n) : -(n))
// the camera's shake across and down
#define shakeOffsetX unk34
#define shakeOffsetY unk36
#define gStageTime gUnknown_03005120

extern const s16 gSineTable[];
extern u32 gUnknown_03005120;

/** The shake's task: how strong it is, in 256ths of a pixel, how much weaker it gets each frame, how fast it goes
 *  along its wave, its frames left, or -1 for as long as it's strong, how it moves the screen, and how far along its
 *  wave it is. */
struct ScreenShake {
  /* 0x00 */ s32 strength;
  /* 0x04 */ s32 fade;
  /* 0x08 */ s32 speed;
  /* 0x0C */ s32 frames;
  /* 0x10 */ u32 flags;
  /* 0x14 */ s32 along;
};

/** Task_ScreenShake, 0x0804CAEC: a frame of the shake, the camera moved by its strength times a random amount or
 *  its wave, until its frames are up or it has no strength left. */
void Task_ScreenShake(void) {
  struct ScreenShake *shake = TASK_DATA(gCurTask);
  s32 factor;
  s32 offset;

  if (shake->frames == 0 || shake->strength <= 0) {
#ifndef MATCHING
    if (shake->frames == 0) TIME(0x0804CAEC, 0x0804CAFE, 0x0804CB07u, IW, IW, IW);
    else TIME(0x0804CAEC, 0x0804CB04, 0x0804CB07u, IW, IW, IW, IW);
    TIME(0x0804CB06, 0x0804CB0A, 0x08001621u);
#endif
    TaskDestroy(gCurTask);
    TIME(0x0804CB0C, 0x0804CB0C, 0x0804CBD3u);
    TIME(0x0804CBD2, 0x0804CBD6, BACK);
    return;
  } else {
    struct StageCamera *cam = &gStageCamera;

    TIME(0x0804CAEC, 0x0804CB04, 0x0804CB15u, IW, IW, IW, IW);
    TIME(0x0804CB14, 0x0804CB1E, (shake->flags & SCREENSHAKE_RANDOM_VALUE) ? 0x0804CB21u : 0x0804CB49u, IW);
    if (shake->flags & SCREENSHAKE_RANDOM_VALUE) {
      factor = ((u32)(PseudoRandom32() << 15) >> 23) - 0xFF;
      TIME(0x0804CB20, 0x0804CB36, 0x0804CB57u, IW, 0x00196225u, IW);
    } else {
      factor = gSineTable[shake->along] >> 6;
      TIME(0x0804CB48, 0x0804CB54, 0x0804CB57u, IW, ROM);
    }

    offset = (shake->strength * factor) >> 16;
#ifndef MATCHING
    // (for the console's time: the multiply by the strength as it is, and the way the shake goes, then whether it
    // waits for every other frame)
    switch (shake->flags & SCREENSHAKE_FACTOR_MASK) {
      case SCREENSHAKE_FACTOR_POSITIVE:
        TIME(0x0804CB56, 0x0804CB66, 0x0804CB75u, IW, (u32)shake->strength, IW);
        TIME(0x0804CB74, offset >= 0 ? 0x0804CB76 : 0x0804CB7A, 0x0804CB87u);
        break;
      case SCREENSHAKE_FACTOR_NEGATIVE:
        TIME(0x0804CB56, 0x0804CB6A, 0x0804CB7Du, IW, (u32)shake->strength, IW);
        TIME(0x0804CB7C, offset >= 0 ? 0x0804CB80 : 0x0804CB82, 0x0804CB85u);
        break;
      default:
        TIME(0x0804CB56, 0x0804CB6C, 0x0804CB87u, IW, (u32)shake->strength, IW);
        break;
    }
    TIME((shake->flags & SCREENSHAKE_FACTOR_MASK) == SCREENSHAKE_FACTOR_NEGATIVE ? 0x0804CB84 : 0x0804CB86, 0x0804CB8C,
         (shake->flags & SCREENSHAKE_EVERY_OTHER_FRAME) ? 0x0804CB8Fu : 0x0804CB9Bu);
    if (shake->flags & SCREENSHAKE_EVERY_OTHER_FRAME)
      TIME(0x0804CB8E, 0x0804CB98, (gStageTime % 2u) != 0 ? 0x0804CBB1u : 0x0804CB9Bu, IW);
#endif

    switch (shake->flags & SCREENSHAKE_FACTOR_MASK) {
      case SCREENSHAKE_FACTOR_POSITIVE: {
        offset = +ABS(offset);
      } break;

      case SCREENSHAKE_FACTOR_NEGATIVE: {
        offset = -ABS(offset);
      } break;
    }

    if (!(shake->flags & SCREENSHAKE_EVERY_OTHER_FRAME) || ((gStageTime % 2u) == 0)) {
#ifndef MATCHING
      if (shake->flags & SCREENSHAKE_HORIZONTAL) TIME(0x0804CB9A, 0x0804CBA2, 0x0804CBA5u, IW);
      else TIME(0x0804CB9A, 0x0804CBA0, 0x0804CBA5u);
      if (shake->flags & SCREENSHAKE_VERTICAL) TIME(0x0804CBA4, 0x0804CBAE, 0x0804CBB1u, IW, IW);
      else TIME(0x0804CBA4, 0x0804CBAC, 0x0804CBB1u, IW);
#endif
      if (shake->flags & SCREENSHAKE_HORIZONTAL) {
        cam->shakeOffsetX = offset;
      }
      if (shake->flags & SCREENSHAKE_VERTICAL) {
        cam->shakeOffsetY = offset;
      }
    }

#ifndef MATCHING
    if (shake->frames > 0) TIME(0x0804CBB0, 0x0804CBB8, 0x0804CBBBu, IW, IW);
    else TIME(0x0804CBB0, 0x0804CBB4, 0x0804CBBBu, IW);
    if (shake->strength > 0) TIME(0x0804CBBA, 0x0804CBC4, 0x0804CBC7u, IW, IW, IW);
    else TIME(0x0804CBBA, 0x0804CBBE, 0x0804CBC7u, IW);
#endif
    if (shake->frames > 0)
      shake->frames--;

    if (shake->strength > 0)
      shake->strength -= shake->fade;

    shake->along = (shake->along + shake->speed) & ONE_CYCLE;
    TIME(0x0804CBC6, 0x0804CBD6, BACK, IW, IW, IW);
  }
}

/** CreateScreenShake, 0x0804CBE0: a shake of the screen, its task with how it shakes. */
struct Task *CreateScreenShake(u32 strength, u32 fade, u32 speed, u32 frames, u32 flags) {
  struct Task *t;
  struct ScreenShake *shake;

  TIME(0x0804CBE0, 0x0804CC00, 0x08001589u);
  t = TaskCreate(CODE(Task_ScreenShake), sizeof(struct ScreenShake), SCREENSHAKE_PRIORITY, 0,
                 CODE(TaskDestructor_ScreenShake));

  shake = TASK_DATA(t);
  shake->strength = strength;
  shake->fade = fade;
  shake->speed = speed;
  shake->along = 0;
  shake->frames = frames;
  shake->flags = flags;
  TIME(0x0804CC02, 0x0804CC24, BACK, IW, IW, IW, IW, IW, IW, IW);

  return t;
}

/** TaskDestructor_ScreenShake, 0x0804CC34: the camera back where it was, the way it shook. */
void TaskDestructor_ScreenShake(struct Task *t) {
  struct ScreenShake *shake = TASK_DATA(t);
  struct StageCamera *cam = &gStageCamera;

  if (shake->flags & SCREENSHAKE_HORIZONTAL) {
    TIME(0x0804CC34, 0x0804CC4A, 0x0804CC4D, IW, IW, IW);
    cam->shakeOffsetX = 0;
  } else {
    TIME(0x0804CC34, 0x0804CC46, 0x0804CC4D, IW, IW);
  }

  if (shake->flags & SCREENSHAKE_VERTICAL) {
    TIME(0x0804CC4C, 0x0804CC5A, BACK, IW, IW);
    cam->shakeOffsetY = 0;
  } else {
    TIME(0x0804CC4C, 0x0804CC54, 0x0804CC5B, IW);
    TIME(0x0804CC5A, 0x0804CC5A, BACK);
  }
}
