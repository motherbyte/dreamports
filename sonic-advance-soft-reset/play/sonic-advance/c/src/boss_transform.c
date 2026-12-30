// Transformed sprite task helpers used by bosses and stage sequences (0x0804CD4C..0x0804CFAC).
#include "boss_transform.h"

/** InitBossSpriteBase, 0x0804CD4C: initializes a transformed sprite struct from an animation descriptor, clearing its
 *  fields, setting unit scale, and deactivating both hitboxes. */
void InitBossSpriteBase(struct BossSpriteBase *dst, const struct BossAnimDesc *src) {
  struct PlayerSprite2 *s;
  struct SpriteTransformData *tr;

  dst->unk0 = 0;
  dst->unk2 = 0;
  dst->unk3 = 0;
  dst->unk4 = 0;
  dst->unk8 = 0;
  dst->unk50 = 0;
  dst->unk54 = 0;
  dst->unk58 = 0;
  dst->unk5A = 0;
  dst->unk5C = 0;
  dst->unk5E = 0;

  s = &dst->s;
  tr = &dst->transform;

  s->graphics.dest = src->tiles;
  s->graphics.anim = src->anim;
  s->variant = src->variant;
  s->oamFlags = 0;
  s->frameFlags = 0;
  s->graphics.size = 0;
  s->prevVariant = 0xFF;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;

  tr->rotation = 0;
  tr->width = 256;
  tr->height = 256;
  tr->x = 0;
  tr->y = 0;

  s->hitboxes[1].index = -1;
  s->hitboxes[0].index = -1;
}

/** CreateBossSpriteExtTask, 0x0804CEE8: creates a child task one priority step after the current task and initializes its
 *  extended transformed sprite data. */
struct Task *CreateBossSpriteExtTask(const struct BossAnimDesc *src, TaskMain main, TaskDestructor dtor) {
  struct Task *t = TaskCreate(main, sizeof(struct BossSpriteExt), gCurTask->priority + 1, 0, dtor);
  struct BossSpriteExt *ext = TASK_DATA(t);

  InitBossSpriteExt(ext, src);
  return t;
}

/** InitBossSpriteExt, 0x0804CF28: initializes an extended transformed sprite struct and clears its trailing fields. */
void InitBossSpriteExt(struct BossSpriteExt *dst, const struct BossAnimDesc *src) {
  InitBossSpriteBase(&dst->base, src);
  dst->unk60 = 0;
  dst->unk64 = 0;
  dst->unk68 = 0;
  dst->unk6C = 0;
  dst->unk70 = 0;
  dst->unk72 = 0;
  dst->unk74 = 0;
  dst->unk76 = 0;
}

/** StepAngleToward, 0x0804CFAC: steps `*val` toward `target` by `step` using signed 16-bit difference, returning TRUE
 *  once `target` is reached. */
bool32 StepAngleToward(u16 *val, u16 target, u16 step) {
  if (target != *val) {
    if ((s16)(target - *val) >= 0) {
      *val += step;
      if ((s16)(target - *val) < 0) {
        *val = target;
        return TRUE;
      }
    } else {
      *val -= step;
      if ((s16)(target - *val) >= 0) {
        *val = target;
        return TRUE;
      }
    }
    return FALSE;
  }

  return TRUE;
}
