// The twins of the spiked barrel, declared for the table that calls them by their addresses (main.c).
#ifndef SPIKED_BARREL_H
#define SPIKED_BARREL_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_SpikedBarrel(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_SpikedBarrel(void);
void TaskDestructor_SpikedBarrel(struct Task *t);

#endif
