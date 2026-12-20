// The twins of the Leon, declared for the table that calls them by their addresses (main.c).
#ifndef LEON_H
#define LEON_H
#include "console.h"

struct MapEntity;

void CreateEntity_Leon(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_LeonInit(void);
void Task_LeonTurn(void);
void Task_LeonLash(void);

#endif
