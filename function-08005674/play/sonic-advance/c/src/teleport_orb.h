// The twins of the teleport orb, declared for the table that calls them by their addresses (main.c).
#ifndef TELEPORT_ORB_H
#define TELEPORT_ORB_H
#include "console.h"

struct MapEntity;

void CreateEntity_TeleportOrb(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_TeleportOrb(void);

#endif
