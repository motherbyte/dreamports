// The twins of the curler, declared for the table that calls them by their addresses (main.c).
#ifndef CURLER_H
#define CURLER_H
#include "console.h"

struct MapEntity;

void Task_Interactable096(void);
void CreateEntity_Interactable096(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);

#endif
