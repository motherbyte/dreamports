// The twins of the flippers, declared for the table that calls them by their addresses (main.c).
#ifndef FLIPPERS_H
#define FLIPPERS_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_Flipper(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Flipper_Horizontal(void);
void CreateEntity_Flipper_Vertical(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Flipper_Vertical(void);
void Task_Flipper_Vertical_2(void);
void TaskDestructor_Flipper(struct Task *t);

#endif
