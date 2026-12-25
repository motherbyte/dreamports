// Secret Base's steam exhausts, declared for the table that calls them by their addresses (main.c).
#ifndef STEAM_EXHAUST_H
#define STEAM_EXHAUST_H
#include "console.h"
#include "stage_objects.h"
#include "task.h"

void CreateEntity_SteamExhaust(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_SteamExhaust(void);
void Task_SteamExhaust2(void);
void TaskDestructor_SteamExhaust(struct Task *t);

#endif
