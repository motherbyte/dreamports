// Egg Wrecker: X Zone's first boss (0x08034270..0x080357E8).
#ifndef EGG_WRECKER_H
#define EGG_WRECKER_H
#include "stage_objects.h"

void EggWreckerCheckHit(s16 x, s16 y);
void EggWreckerDrawAndFlash(void);
void CreateEntity_EggWrecker(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_EggWreckerWaitCamera(void);
void Task_EggWreckerIntro(void);
void Task_EggWreckerFight(void);
void EggWreckerStartDefeat(void);
void Task_EggWreckerDefeat(void);
void EggWreckerSpawnDebris(s16 x, s16 y);
void EggWreckerCreateParts(void);
void Task_EggWreckerAnchor(void);
void Task_EggWreckerChainDeploy(void);
void Task_EggWreckerChainSwing(void);
void Task_EggWreckerBallDeploy(void);
void Task_EggWreckerBallSwing(void);
void Task_EggWreckerJet(void);
void TaskDestructor_EggWrecker(struct Task *t);
void TaskDestructor_EggWreckerPart(struct Task *t);

#endif
