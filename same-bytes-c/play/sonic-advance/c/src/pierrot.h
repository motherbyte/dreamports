// The Pierrot, declared for the table that calls them by their addresses (main.c).
#ifndef PIERROT_H
#define PIERROT_H
#include "console.h"

struct MapEntity;

void CreateEntity_Pierrot(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Pierrot(void);

#endif
