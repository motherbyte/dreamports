// The ship swing, declared for the table that calls it by its addresses (main.c).
#ifndef SHIP_SWING_H
#define SHIP_SWING_H
#include "console.h"
#include "stage_objects.h"
#include "task.h"

void CreateEntity_ShipSwing(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_ShipSwing(void);
void TaskDestructor_ShipSwing(struct Task *t);

#endif
