// The special stage's rings around a bumper: caught as they turn, or drawn to the player who does a trick near them.
#include "special_stage.h"

#define ANIM_OVER 0x4000
#define MAX_SPEED 0xE00

extern const s16 gSineTable[1280];
s16 sa2__sub_8004418(s16 y, s16 x);

void Task_SpStageObjectUnk_802C1F4(void);

/** Task_SpStageObjectUnk_802C09C, 0x0802C09C: a ring that flies to the player after a trick: faster by the frame across the
 *  tunnel, and along it by how far away they are. */
void Task_SpStageObjectUnk_802C09C(void) {
  s16 speed;
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;
  struct SpSpriteTransform *tf = &obj->tf;
  s16 theta;
  s16 x, y;
  s32 across, down;

  x = p->screenX - obj->screenX;
  y = p->screenY - obj->screenY;
  theta = sa2__sub_8004418(y, x);
  obj->vx += 21;
  across = obj->vx * gSineTable[theta + 256];
  down = gSineTable[theta];
  obj->x += across >> 14;
  obj->y -= (obj->vx * down) >> 14;

  obj->az = (p->depth - obj->z) >> 8;
  speed = obj->vz + obj->az;
  if (speed >= 0) {
    if (speed > MAX_SPEED) speed = MAX_SPEED;
  } else if (speed < -MAX_SPEED) {
    speed = -MAX_SPEED;
  }
  obj->vz = speed;
  obj->z += obj->vz;
  if (p->depth + 0x100 < obj->z) obj->z = p->depth;

  if (SpStageObjectProject()) {
    if (obj->unk70 != 0) {
      obj->unk70--;
    } else {
      SpStageObjectCollide();
    }
    SpStageShareGraphics(s);
    UpdateSpriteAnimation(s);
    SpStageTransformSprite(s, tf);
    DisplaySprite(s);
  }
}

/** Task_SpStageObjectUnk_802C1F4, 0x0802C1F4: such a ring just caught, its sparkle kept beside the player until it ends. */
void Task_SpStageObjectUnk_802C1F4(void) {
  s16 speed;
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct SpStageObject *obj = TASK_DATA(gCurTask);
  struct Sprite *s = &obj->s;
  struct SpSpriteTransform *tf = &obj->tf;

  if (s->frameFlags & ANIM_OVER) {
    gCurTask->main = CODE(Task_SpStageObjectDestroy);
    return;
  }

  obj->az = (p->depth - obj->z) >> 8;
  speed = obj->vz + obj->az;
  if (speed >= 0) {
    if (speed > MAX_SPEED) speed = MAX_SPEED;
  } else if (speed < -MAX_SPEED) {
    speed = -MAX_SPEED;
  }
  obj->vz = speed;
  obj->z += obj->vz;
  if (p->depth + 0x100 < obj->z) obj->z = p->depth;

  if (SpStageObjectProject()) {
    SpStageShareGraphics(s);
    UpdateSpriteAnimation(s);
    SpStageTransformSprite(s, tf);
    DisplaySprite(s);
  }
}

/** Task_SpStageGoalWait, 0x0802D244: counts down the pause at the stage's end, then fades out. */
void Task_SpStageGoalWait(void) {
  if (--gUnknown_030055E0.timer <= 0) {
    gStageFlags |= 0x20;
    gCurTask->main = CODE(Task_SpStageFadeOut);
  }
}
