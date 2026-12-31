// Transformed sprite task helpers used by bosses and stage sequences (0x0804CD4C..0x0804CFAC).
#ifndef BOSS_TRANSFORM_H
#define BOSS_TRANSFORM_H
#include "core.h"
#include "stage_init.h"
#include "task.h"

struct SpriteTransformData {
  /* 0x00 */ u16 rotation;
  /* 0x02 */ s16 width;
  /* 0x04 */ s16 height;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  /* 0x0A */ u16 padA;
};

struct BossAnimDesc {
  /* 0x00 */ u16 anim;
  /* 0x02 */ u8 variant;
  /* 0x03 */ u8 pad3;
  /* 0x04 */ void *tiles;
};

struct BossSpriteBase {
  /* 0x00 */ u16 unk0;
  /* 0x02 */ u8 unk2;
  /* 0x03 */ u8 unk3;
  /* 0x04 */ s32 unk4;
  /* 0x08 */ s32 unk8;
  /* 0x0C */ struct SpriteTransformData transform;
  /* 0x18 */ struct PlayerSprite2 s;
  /* 0x50 */ s32 unk50;
  /* 0x54 */ s32 unk54;
  /* 0x58 */ u16 unk58;
  /* 0x5A */ u16 unk5A;
  /* 0x5C */ u16 unk5C;
  /* 0x5E */ u16 unk5E;
};

struct BossSpriteExt {
  /* 0x00 */ struct BossSpriteBase base;
  /* 0x60 */ s32 unk60;
  /* 0x64 */ s32 unk64;
  /* 0x68 */ s32 unk68;
  /* 0x6C */ s32 unk6C;
  /* 0x70 */ u16 unk70;
  /* 0x72 */ u16 unk72;
  /* 0x74 */ u16 unk74;
  /* 0x76 */ u16 unk76;
  /* 0x78 */ u32 unk78;
};

void InitBossSpriteBase(struct BossSpriteBase *dst, const struct BossAnimDesc *src);
struct Task *CreateBossSpriteExtTask(const struct BossAnimDesc *src, TaskMain main, TaskDestructor dtor);
void InitBossSpriteExt(struct BossSpriteExt *dst, const struct BossAnimDesc *src);
bool32 StepAngleToward(u16 *val, u16 target, u16 step);

#endif
