// The twins of the falling boulders, declared for the table that calls them by their addresses (main.c).
#ifndef BOULDER_SPAWNER_H
#define BOULDER_SPAWNER_H
#include "console.h"

struct MapEntity;
struct Task;

void Task_BoulderSpawnerMain(void);
void Task_BoulderMain(void);
void CreateBoulderDebris(s32 x, s32 y);
void Task_BoulderDebris(void);
void CreateEntity_BoulderSpawner(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void TaskDestructor_Boulder(struct Task *t);
void TaskDestructor_BoulderDebris(struct Task *t);

#endif
