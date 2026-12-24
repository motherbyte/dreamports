// The twins of the Wamu, declared for the table that calls them by their addresses (main.c).
#ifndef WAMU_H
#define WAMU_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_Wamu(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Wamu(void);
void TaskDestructor_Wamu(struct Task *t);

#endif
