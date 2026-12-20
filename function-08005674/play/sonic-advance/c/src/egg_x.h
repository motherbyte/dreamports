// Egg X, the third boss of X Zone, declared for main.c's dispatch table.
#ifndef EGG_X_H
#define EGG_X_H
#include "console.h"
#include "sprite.h"
#include "task.h"

struct MapEntity;

void EggXCheckHit(s16 x, s16 y);
u32 EggXCheckArmHit(s16 x, s16 y, u8 grab);
void EggXDrawAndFlash(void);
u8 EggXChooseAttack(s16 bossX);
void CreateEntity_EggX(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_EggXWaitCamera(void);
void Task_EggXIntro(void);
void Task_EggXFight(void);
void EggXStartDefeat(void);
void Task_EggXDefeat(void);
void EggXSpawnDebris(s16 x, s16 y);
void Task_EggXOutro(void);
void CreateEggXTransformSpark(void);
void Task_EggXTransformSpark(void);
void CreateEggXMoonObj1(void);
void CreateEggXMoonObj2(void);
void Task_EggXMoonObj(void);
void CreateEggXHead(void);
void EggXHeadStartAttackAnim(u8 attackType);
void EggXHeadEndAttackAnim(void);
void EggXHeadCycleVariant(u8 targetVariant);
void Task_EggXHead(void);
void CreateEggXArm(void);
void Task_EggXArm(void);
void CreateEggXArmLink(void);
void Task_EggXArmLink(void);
void TaskDestructor_EggX(struct Task *t);
void CreateEggXOutro(void);
void TaskDestructor_EggXHead(struct Task *t);
void TaskDestructor_EggXTransformSpark(struct Task *t);
void TaskDestructor_EggXPart(struct Task *t);

#endif
