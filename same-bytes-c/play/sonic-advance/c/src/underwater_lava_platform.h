// Ice Mountain's underwater lava platforms, declared for the table that calls them by their addresses (main.c).
#ifndef UNDERWATER_LAVA_PLATFORM_H
#define UNDERWATER_LAVA_PLATFORM_H
#include "console.h"
#include "stage_objects.h"
#include "task.h"

void CreateEntity_UnderwaterLavaPlatform(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_UnderwaterLavaPlatform(void);
void Task_80929A0(void);
void TaskDestructor_UnderwaterLavaPlatform(struct Task *t);

#endif
