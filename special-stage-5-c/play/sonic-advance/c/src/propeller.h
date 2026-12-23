// The twins of the propeller, declared for the table that calls them by their addresses (main.c).
#ifndef PROPELLER_H
#define PROPELLER_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_Propeller(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_PropellerMain(void);
void TaskDestructor_Propeller(struct Task *t);

#endif
