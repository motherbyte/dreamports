// The twins of the spinning launcher, declared for the table that calls them by their addresses (main.c).
#ifndef INTERACTABLE_107_H
#define INTERACTABLE_107_H
#include "console.h"

struct MapEntity;

void CreateEntity_Interactable107(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Interactable107(void);

#endif
