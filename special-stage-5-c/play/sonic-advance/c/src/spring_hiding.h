// The twins of the hidden springs, declared for the table that calls them by their addresses (main.c).
#ifndef SPRING_HIDING_H
#define SPRING_HIDING_H
#include "console.h"
#include "task.h"

struct MapEntity;

void CreateEntity_Spring_Hiding(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spring_Hiding(void);
void Task_Spring_Hiding_Launch(void);
void TaskDestructor_Spring_Hiding(struct Task *t);

#endif
