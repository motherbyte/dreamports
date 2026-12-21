// The twins of Casino Paradise's bowls, declared for the table that calls them by their addresses (main.c).
#ifndef BOWL_H
#define BOWL_H
#include "console.h"
#include "task.h"

struct MapEntity;

void CreateEntity_Bowl(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Bowl(void);
void Task_BowlRotating(void);
void Task_Bowl3(void);
void TaskDestructor_Bowl(struct Task *t);

#endif
