// The twins of the line that turns gravity over as the player crosses it, declared for the table that calls them by
// their addresses (main.c).
#ifndef TOGGLE_GRAVITY_H
#define TOGGLE_GRAVITY_H
#include "console.h"

struct MapEntity;

void Task_ToggleGravity(void);
void CreateEntity_ToggleGravity(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);

#endif
