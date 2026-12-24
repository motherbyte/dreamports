// The conveyor belts, declared for the table that calls them by their addresses (main.c).
#ifndef CONVEYOR_BELT_H
#define CONVEYOR_BELT_H
#include "console.h"
#include "stage_objects.h"

void CreateEntity_ConveyorBelt(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_ConveyorBeltMvt(void);
void Task_SlowingSnow(void);

#endif
