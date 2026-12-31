// The twins of the wall bumper, declared for the table that calls them by their addresses (main.c).
#ifndef WALL_BUMPER_H
#define WALL_BUMPER_H
#include "console.h"

struct MapEntity;

void Task_WallBumper(void);
void CreateEntity_WallBumper(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);

#endif
