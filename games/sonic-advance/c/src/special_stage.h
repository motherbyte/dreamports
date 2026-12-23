// A special stage: shared structures, global state in IWRAM, and twin declarations for the stage, player, and helpers.
#ifndef SPECIAL_STAGE_H
#define SPECIAL_STAGE_H
#include "background.h"
#include "console.h"
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"

struct SpSpriteTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  /* 0x0A */ s16 pad;
};

struct SpPlayerSprite {
  /* 0x00 */ struct SpSpriteTransform tf;
  /* 0x0C */ struct Sprite s;
};

struct SpStageCheckpoint {
  /* 0x00 */ u8 kind;
  /* 0x01 */ u8 pad1;
  /* 0x02 */ s16 timer;
  /* 0x04 */ u16 blend;
};

struct SpStageBg {
  /* 0x00 */ s16 baseX;
  /* 0x02 */ s16 baseY;
  /* 0x04 */ s16 x;
  /* 0x06 */ s16 y;
  /* 0x08 */ s16 unk8;
  /* 0x0A */ s16 unkA;
  /* 0x0C */ s16 unkC;
  /* 0x0E */ s16 unkE;
  /* 0x10 */ s16 unk10;
  /* 0x12 */ s8 frame;
  /* 0x13 */ u8 unk13;
};

struct SpStagePlayer {
  /* 0x00 */ s32 x;
  /* 0x04 */ s32 y;
  /* 0x08 */ s32 depth;
  /* 0x0C */ s16 screenX;
  /* 0x0E */ s16 screenY;
  /* 0x10 */ s16 lift;
  /* 0x12 */ s16 phase;
  /* 0x14 */ s16 vx;
  /* 0x16 */ s16 vy;
  /* 0x18 */ s16 speed;
  /* 0x1A */ s16 unk1A;
  /* 0x1C */ s16 ax;
  /* 0x1E */ s16 ay;
  /* 0x20 */ s16 accel;
  /* 0x22 */ u8 filler22[6];
  /* 0x28 */ u8 state;
  /* 0x29 */ u8 flags;
  /* 0x2A */ u8 end;
  /* 0x2B */ u8 unk2B;
  /* 0x2C */ u16 unk2C;
  /* 0x2E */ u16 unk2E;
  /* 0x30 */ u8 unk30;
  /* 0x31 */ u8 unk31;
  /* 0x32 */ s16 timer;
  /* 0x34 */ s16 blink;
  /* 0x36 */ u8 filler36[4];
  /* 0x3A */ s16 trickTime;
  /* 0x3C */ s8 turn;
  /* 0x3D */ s8 window;
  /* 0x3E */ s8 cooldown;
  /* 0x3F */ u8 unk3F;
  /* 0x40 */ u8 unk40;
  /* 0x41 */ u8 filler41;
  /* 0x42 */ u16 held;
  /* 0x44 */ u16 pressed;
  /* 0x46 */ u16 unk46;
  /* 0x48 */ u16 anim;
  /* 0x4A */ u16 variant;
  /* 0x4C */ u8 character;
  /* 0x4D */ u8 filler4D[3];
  /* 0x50 */ u16 pad;
  /* 0x52 */ u16 lastPad;
  /* 0x54 */ u16 padKind;
};

struct SpSharedAnim {
  u16 anim;
  u16 variant;
};

struct SpStageSpawner {
  /* 0x00 */ s16 unk0;
  /* 0x02 */ u16 index;
  /* 0x04 */ u16 lastZ;
  /* 0x06 */ u8 done;
};

struct SpLayoutEntry {
  /* 0x00 */ s16 x;
  /* 0x02 */ s16 y;
  /* 0x04 */ s32 z;
  /* 0x08 */ u16 kind;
  /* 0x0A */ u16 pad;
};

struct SpStageObject {
  /* 0x00 */ struct SpSpriteTransform tf;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 x;
  /* 0x40 */ s32 y;
  /* 0x44 */ s32 z;
  /* 0x48 */ s16 projX;
  /* 0x4A */ s16 projY;
  /* 0x4C */ s16 screenX;
  /* 0x4E */ s16 screenY;
  /* 0x50 */ s16 depth;
  /* 0x52 */ s16 vx;
  /* 0x54 */ s16 vy;
  /* 0x56 */ s16 vz;
  /* 0x58 */ s16 ax;
  /* 0x5A */ s16 ay;
  /* 0x5C */ s16 az;
  /* 0x5E */ u16 unk5E;
  /* 0x60 */ u16 kind;
  /* 0x62 */ u16 anim;
  /* 0x64 */ u16 variant;
  /* 0x66 */ u8 matrix;
  /* 0x67 */ u8 flags;
  /* 0x68 */ u16 layoutId;
  /* 0x6A */ u8 index;
  /* 0x6B */ u8 count;
  /* 0x6C */ u8 blink;
  /* 0x6D */ u8 timer;
  /* 0x6E */ s16 unk6E;
  /* 0x70 */ s16 unk70;
  /* 0x72 */ u16 unk72;
};

struct SpRingsTask {
  /* 0x00 */ struct SpSpriteTransform tf;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 *collectedBits;
};

extern u8 gUnknown_03005730;
extern u16 gUnknown_0300507C;
extern u16 gUnknown_03005078;
extern u16 gUnknown_03005028;
extern u16 gUnknown_03005070;
extern u16 gUnknown_03005154;
extern struct SpStageCheckpoint gUnknown_030055E0;
extern struct SpPlayerSprite gUnknown_030055F0;
extern struct SpStagePlayer gUnknown_03005690;
extern u16 gUnknown_030056F0[16][2];
extern s16 gUnknown_03005670[16];
extern s8 gUnknown_030057E0[16];
extern u16 gUnknown_03005840[16];
extern struct SpStageBg gUnknown_03005780;
extern struct Background gUnknown_03005630;
extern struct Background gUnknown_030055A0;
extern struct Background gUnknown_03005740;
extern struct Background gUnknown_03005800;
extern struct Background gUnknown_030057A0;

extern const struct SpLayoutEntry *const gUnknown_087B97F8[];
extern const u8 gUnknown_08480034[];
extern const u16 gUnknown_0848018C[][2];
extern const u16 gUnknown_084801C4[];

void CreateSpecialStage(void);
void Task_SpStageWatch(void);
void Task_SpStageCheckpointWait(void);
void Task_SpStageFadeOut(void);
void CreateSpStageTunnel(void);
void Task_SpStageTunnel(void);
void SpStageCreateControlTasks(void);
void SpStageCreatePlayer(void);
void SpStageCreateSpawner(void);
void Task_SpStageStartMusic(void);
void Task_SpStageHolding(void);
void Task_SpStageTunnelStart(void);
void SpStageClearSharedAnims(void);
u8 SpStageAllocDepthMatrix(s16 depth);
void SpStagePlayRingSound(void);
void Task_SpStageDestroySelf(void);
void Task_SpStagePauseCheck(void);

void SpStagePlayerInitState(s16 character);
void SpStagePlayerInitSprite(s16 character);
s32 SpStagePlayerCheckHits(struct SpStagePlayer *p);
s32 SpStagePlayerCheckTrick(struct SpStagePlayer *p);
void SpStagePlayerSteer(struct SpStagePlayer *p);
void SpStagePlayerAnimate(struct SpStagePlayer *p);
void SpStagePlayerMove(struct SpStagePlayer *p);
void SpStagePlayerPlace(struct SpStagePlayer *p);
void Task_SpStagePlayerFly(void);
void SpStagePlayerDash(void);
void Task_SpStagePlayerDash(void);
void SpStagePlayerHit(void);
void Task_SpStagePlayerHurt(void);
void SpStageScatterRings(void);
void Task_SpStagePlayerGlide(void);
void Task_SpStagePlayerFall(void);
u16 SpStagePlayerArea(struct SpStagePlayer *p);

void SpStageCreateFallEffect(void);
void Task_SpStageSpawner(void);
void SpStageShareGraphics(struct Sprite *s);
s32 SpStageObjectCheckHit(struct SpStageObject *obj, struct Sprite *s, s16 x, s16 y);
void SpStageObjectCollide(void);
void SpStageObjectMove(void);
s32 SpStageObjectProject(void);
void SpStageTransformSprite(struct Sprite *s, struct SpSpriteTransform *tf);
void Task_SpStageObjectInit(void);
void SpStageCreateBumperRings(struct SpStageObject *bumper);
void SpStageCreateBumperSparks(struct SpStageObject *bumper);
void Task_SpStageBumperMessage(void);
void CreateSpStageMessage(u8 kind);
void Task_SpStageEndMarker(void);
void Task_SpStageObjectMain(void);
void Task_SpStageObjectBurst(void);
void Task_SpStageObjectDestroy(void);
void SpStageObjectCheckOrbit(void);
void Task_SpStageMessage(void);
void Task_SpStageFallEffect(void);
void Task_SpStageLostRingInit(void);
void Task_SpStageLostRing(void);

void CreateSpStageRings(void);
void Task_SpStageRings(void);
void TaskDestructor_SpStageRings(struct Task *t);

#endif
