// Egg X and what hangs from it, as each part's task keeps it.
#ifndef EGG_X_PARTS_H
#define EGG_X_PARTS_H
#include "boss_transform.h"
#include "bosses_shared.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"

struct EggX {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct PlayerSprite2 s;
  /* 0x44 */ struct Sprite s2;
  /* 0x74 */ s32 qOffsetX;
  /* 0x78 */ s32 qOffsetY;
  /* 0x7C */ s32 qSpeedX;
  /* 0x80 */ s32 qSpeedY;
  /* 0x84 */ s32 qAccelX;
  /* 0x88 */ s16 originX;
  /* 0x8A */ s16 originY;
  /* 0x8C */ s16 worldX;
  /* 0x8E */ s16 worldY;
  /* 0x90 */ u16 bobAngle;
  /* 0x92 */ u16 timer;
  /* 0x94 */ s8 hits;
  /* 0x95 */ s8 invulnTimer;
  /* 0x96 */ u16 unk96;
  /* 0x98 */ u8 active;
  /* 0x99 */ u8 state;
  /* 0x9A */ u8 attackType;
  /* 0x9C */ struct Task *headTask;
};

struct EggXHead {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct Sprite s2;
  /* 0x60 */ u16 timer;
  /* 0x62 */ u16 unk62;
  /* 0x64 */ s32 qOffsetX;
  /* 0x68 */ s32 qOffsetY;
  /* 0x6C */ s32 qSpeedX;
  /* 0x70 */ s32 qSpeedY;
  /* 0x74 */ s16 baseX;
  /* 0x76 */ s16 baseY;
  /* 0x78 */ u8 targetVariant;
  /* 0x79 */ u8 state;
  /* 0x7A */ u8 flags;
  /* 0x7B */ u8 pad7B;
};

struct EggXArm {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct SpriteTransformData transform;
  /* 0x3C */ u16 timer;
  /* 0x40 */ s32 qLength;
  /* 0x44 */ s32 qTargetLength;
  /* 0x48 */ s16 qLengthSpeed;
  /* 0x4A */ s16 angle;
  /* 0x4C */ s16 angleSpeed;
  /* 0x4E */ s16 prevAngle;
  /* 0x50 */ s16 baseX;
  /* 0x52 */ s16 baseY;
  /* 0x54 */ s32 qOffsetX;
  /* 0x58 */ s32 qOffsetY;
  /* 0x5C */ s16 qVelX;
  /* 0x5E */ s16 qVelY;
  /* 0x60 */ u8 linkIndex;
  /* 0x61 */ u8 state;
  /* 0x62 */ u8 grabbed;
  /* 0x63 */ u8 pad63;
};

struct EggXOutro {
  /* 0x00 */ u8 unk0[6];
  /* 0x06 */ u16 timer;
  /* 0x08 */ u8 state;
  /* 0x09 */ u8 partnerState;
  /* 0x0A */ s16 baseY;
  /* 0x0C */ s16 qVel;
  /* 0x0E */ s16 bobAngle;
};

struct EggXTransformSpark {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u16 timer;
  /* 0x32 */ u8 unk32[0x16];
};

#endif
