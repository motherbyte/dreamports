// The twins of the bosses, declared for the table that calls them by their addresses (main.c).
#ifndef BOSSES_H
#define BOSSES_H
#include "console.h"
#include "sprite.h"
#include "task.h"

struct MapEntity;
struct StagePlayer;

// egg_hammer_tank.c
void CreateEntity_EggHammerTank_Intro(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_EggHammerTank_Intro(void);
void Task_8025CC4(void);
void Task_8025D80(void);
void Task_8025E6C(void);
void CreateEntity_EggHammerTank(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_802611C(void);
void Task_80264C8(void);
void Task_8026C44(void);
void Task_8026ED0(void);
void Task_80271E4(void);
void Task_80272D0(void);
void Task_EHTHammer(void);
void Task_8027600(void);
void Task_8027714(void);
struct Task *CreateEHTArm(u8 segment);
struct Task *CreateEHTHammer(void);
void Task_EggHammerTankMain(void);
void TaskDestructor_EggHammerTank(struct Task *t);
void Task_EHTArm(void);
void TaskDestructor_EHTArm(struct Task *t);
void TaskDestructor_EHTHammer(struct Task *t);

/** A nut or a bolt flying off a beaten boss: its sprite, where it is, in 256ths of a pixel, how fast it moves and
 *  how fast that changes, in 256ths of a pixel a frame, and the frames it lasts at least. */
struct NutsAndBolts {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 qUnk30;
  /* 0x34 */ s32 qUnk34;
  /* 0x38 */ s16 qUnk38;
  /* 0x3A */ s16 qUnk3A;
  /* 0x3C */ u16 qUnk3C;
  /* 0x3E */ s16 qUnk3E;
  /* 0x40 */ u16 qUnk40;
};

// boss_capsule.c
void CreateBossCapsule(s16 worldX, s16 worldY);
void Task_BossCapsuleInit(void);
void Task_801623C(void);
void Task_BossCapsuleUpdate(void);
void Task_8016650(void);
void Task_801685C(void);
struct Task *sub_80168F0(s16 worldX, s16 worldY, u16 numTiles, u16 anim, u8 variant);
void Task_8016A14(void);
void Task_8016B6C(void);
struct Task *sub_8016D80(s16 worldX, s16 worldY, u16 anim, u8 variant);
void sub_8016E54(void);
struct Task *sub_8016F44(s16 worldX, s16 worldY, u16 anim, u8 variant);
void sub_8017054(void);
void Task_PreBossCameraPan(void);
void Task_8017334(void);
void Task_8017400(void);
struct Task *sub_801749C(s16 worldX, s16 worldY);
struct Task *CreatePreBossCameraPan(s16 top, s16 bottom);
struct Task *sub_8017540(s32 qX, s32 qY);
void TaskDestructor_BossCapsule(struct Task *t);
void TaskDestructor_sub_80168F0(struct Task *t);
void TaskDestructor_sub_8017658(struct Task *t);
void sub_801766C(struct StagePlayer *p);

// nuts_and_bolts.c
struct Task *CreateNutsAndBoltsTask(u16 priority, void *tiles, u16 anim, u8 variant, TaskDestructor dtor);
void Task_NutsAndBolts(void);
void TaskDestructor_NutsAndBolts(struct Task *t);

// screen_shake.c
void Task_ScreenShake(void);
struct Task *CreateScreenShake(u32 strength, u32 fade, u32 shakes, u32 frames, u32 flags);
void TaskDestructor_ScreenShake(struct Task *t);

// egg_mobile.c
void CreatePostBossEggMobile(s16 worldX, s16 worldY);
void Task_EggMobileAscent(void);
void Task_EggMobileTurnAround(void);
void Task_EggMobileEscape(void);

#endif
