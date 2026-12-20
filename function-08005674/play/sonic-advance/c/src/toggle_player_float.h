// The twins of the updraft that floats the characters, declared for the table that calls them by their addresses
// (main.c).
#ifndef TOGGLE_PLAYER_FLOAT_H
#define TOGGLE_PLAYER_FLOAT_H
#include "console.h"

struct MapEntity;

void Task_PlayerFloatMain(void);
void CreateEntity_Toggle_PlayerFloat(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);

#endif
