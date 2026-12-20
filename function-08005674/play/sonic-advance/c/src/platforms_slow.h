// The twins of the platform that sinks under a character and the one that rises under one, declared for the table
// that calls them by their addresses (main.c).
#ifndef PLATFORMS_SLOW_H
#define PLATFORMS_SLOW_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_Platform_SlowDescent(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Platform_SlowDescent(void);
void CreateEntity_Platform089(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Platform089(void);
void TaskDestructor_Platforms_085_089(struct Task *t);

#endif
