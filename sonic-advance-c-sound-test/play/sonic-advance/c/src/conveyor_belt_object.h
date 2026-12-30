// The twins of the conveyor belt's sprite, declared for the table that calls them by their addresses (main.c).
#ifndef CONVEYOR_BELT_OBJECT_H
#define CONVEYOR_BELT_OBJECT_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_ConveyorBeltObject(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_ConveyorBeltObject(void);
void TaskDestructor_ConveyorBeltObject(struct Task *t);

#endif
