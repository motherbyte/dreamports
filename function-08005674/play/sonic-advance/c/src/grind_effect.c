// The sparks under Sonic or Amy grinding a rail: a sprite at the player's feet while they grind in the pose that
// shows them, turned the way they face, gone once they're off the rail.
#include "core.h"
#include "stage_objects.h"
#include "task.h"

void VramFree(void *addr);
void Task_GrindEffect(void);
void TaskDestructor_GrindEffect(struct Task *t);

// the sparks' sprite and the tiles it takes
#define ANIM_GRIND_EFFECT 749
#define TILES_GRIND_EFFECT 16
// the player's pose grinding, and which of its variants is on the rail
#define CHAR_ANIM_GRINDING 44
#define GRINDING_ON_RAIL 1

#define MOVESTATE_FACING_LEFT 0x1
// on a rail, grinding
#define MOVESTATE_GRINDING 0x1000000
#define SPRITE_X_FLIP 0x400

/** CreateGrindEffect, 0x0804088C: the sparks' task, with their sprite at priority 2 and nothing drawn yet. */
struct Task *CreateGrindEffect(void) {
  struct Task *t = TaskCreate(CODE(Task_GrindEffect), sizeof(struct Sprite), 0x2001, 0,
                              CODE(TaskDestructor_GrindEffect));
  struct Sprite *s = TASK_DATA(t);

  s->graphics.dest = VramMalloc(TILES_GRIND_EFFECT);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_GRIND_EFFECT;
  s->variant = 0;
  s->prevVariant = 0xFF;
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
  return t;
}

/** Task_GrindEffect, 0x08040910: the sparks at the player's feet, turned the way they face, while the player grinds on
 *  the rail; gone once they're off it or have no sprite. */
void Task_GrindEffect(void) {
  struct StagePlayer *p = &gStagePlayer;

  if (p->spriteTask == NULL || !(p->moveState & MOVESTATE_GRINDING)) {
    TaskDestroy(gCurTask);
    return;
  } else if (p->anim == CHAR_ANIM_GRINDING && (u16)p->variant == GRINDING_ON_RAIL) {
    struct Sprite *s = TASK_DATA(gCurTask);
    struct StageCamera *cam = &gStageCamera;

    s->x = (p->x >> 8) - cam->x;
    s->y = ((p->y >> 8) + p->unkF) - cam->y;

    if (!(p->moveState & MOVESTATE_FACING_LEFT)) {
      s->frameFlags |= SPRITE_X_FLIP;
    } else {
      s->frameFlags &= ~SPRITE_X_FLIP;
    }

    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** TaskDestructor_GrindEffect, 0x080409B0: the sparks gone, their tiles given back. */
void TaskDestructor_GrindEffect(struct Task *t) {
  struct Sprite *s = TASK_DATA(t);

  VramFree(s->graphics.dest);
}
