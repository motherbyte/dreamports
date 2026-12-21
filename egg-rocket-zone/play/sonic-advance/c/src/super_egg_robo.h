// Super Egg Robo (Moon Zone final boss), declared for main.c's dispatch table.
#ifndef SUPER_EGG_ROBO_H
#define SUPER_EGG_ROBO_H
#include "boss_transform.h"
#include "console.h"
#include "task.h"

struct MapEntity;
struct SuperEggRobo;

void SuperEggRoboInitParts(struct SuperEggRobo *boss, struct MapEntity *me);
void Task_SuperEggRoboBody(void);
void Task_SuperEggRoboHead(void);
void Task_SuperEggRoboUpperArm(void);
void Task_SuperEggRoboForearm(void);
void Task_SuperEggRoboHand(void);
void Task_SuperEggRoboJoint(void);
void Task_SuperEggRoboThigh(void);
void Task_SuperEggRoboShin(void);
void Task_SuperEggRoboFoot(void);
void Task_SuperEggRoboKnee(void);
void CreateEntity_SuperEggRobo(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
struct BossSpriteExt *CreateSuperEggRoboHead(struct BossSpriteExt *parent, s32 qX, s32 qY, u32 order);
struct BossSpriteExt *CreateSuperEggRoboUpperArm(struct BossSpriteExt *parent, s32 qX, s32 qY, u32 order);
struct BossSpriteExt *CreateSuperEggRoboJoint(struct BossSpriteExt *parent, s32 qX, s32 qY, u32 order);
struct BossSpriteExt *CreateSuperEggRoboForearm(struct BossSpriteExt *parent, s32 qX, s32 qY, u32 order);
struct BossSpriteExt *CreateSuperEggRoboHand(struct BossSpriteExt *parent, s32 qX, s32 qY, u32 order);
struct BossSpriteExt *CreateSuperEggRoboThigh(struct BossSpriteExt *parent, s32 qX, s32 qY, const struct BossAnimDesc *desc, u32 order);
struct BossSpriteExt *CreateSuperEggRoboKnee(struct BossSpriteExt *parent, s32 qX, s32 qY, const struct BossAnimDesc *desc, u32 order);
struct BossSpriteExt *CreateSuperEggRoboShin(struct BossSpriteExt *parent, s32 qX, s32 qY, const struct BossAnimDesc *desc, u32 order);
struct BossSpriteExt *CreateSuperEggRoboFoot(struct BossSpriteExt *parent, s32 qX, s32 qY, const struct BossAnimDesc *desc, u32 order);
struct BossSpriteExt *CreateSuperEggRoboBody(struct SuperEggRobo *boss, s32 qX, s32 qY, u32 order);

#endif
