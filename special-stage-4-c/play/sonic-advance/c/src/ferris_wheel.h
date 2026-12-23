// The twins of the ferris wheel's platforms, declared for the table that calls them by their addresses (main.c).
#ifndef FERRIS_WHEEL_H
#define FERRIS_WHEEL_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_FerrisWheel(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_FerrisWheel(void);
void TaskDestructor_FerrisWheel(struct Task *t);

#endif
