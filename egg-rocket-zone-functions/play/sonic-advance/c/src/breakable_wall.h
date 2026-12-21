// The breakable wall's task, declared for the table that calls it by its address (main.c).
#ifndef BREAKABLE_WALL_H
#define BREAKABLE_WALL_H
#include "console.h"
#include "task.h"

struct MapEntity;

void CreateEntity_BreakableWall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_BreakableWall(void);
void Task_BreakableWall2(void);
void TaskDestructor_BreakableWall(struct Task *t);

#endif
