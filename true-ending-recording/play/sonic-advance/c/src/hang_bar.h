// The twins of the hang bar, declared for the table that calls them by their addresses (main.c).
#ifndef HANG_BAR_H
#define HANG_BAR_H
#include "console.h"

struct MapEntity;

void Task_HangBar(void);
void CreateEntity_HangBar(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);

#endif
