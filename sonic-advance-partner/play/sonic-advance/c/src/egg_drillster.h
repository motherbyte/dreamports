// Egg Drillster: X Zone's second boss (0x0803593C..0x08036CB0).
#ifndef EGG_DRILLSTER_H
#define EGG_DRILLSTER_H
#include "stage_objects.h"

void EggDrillsterCheckHit(s16 x, s16 y);
void EggDrillsterDrawAndFlash(void);
void CreateEntity_EggDrillster(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_EggDrillsterWaitCamera(void);
void Task_EggDrillsterIntro(void);
void Task_EggDrillsterFight(void);
void EggDrillsterStartDefeat(void);
void Task_EggDrillsterDefeat(void);
void EggDrillsterSpawnDebris(s16 x, s16 y);
void EggDrillsterCreateParts(void);
void Task_EggDrillsterWheel(void);
void Task_EggDrillsterWheelBounce(void);
void Task_EggDrillsterDrill(void);
void Task_EggDrillsterDrillLaunch(void);
void TaskDestructor_EggDrillster(struct Task *t);
void TaskDestructor_EggDrillsterPart(struct Task *t);

#endif
