// Drisame and its ice block, declared for the table that calls them by their addresses (main.c).
#ifndef DRISAME_H
#define DRISAME_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_Drisame(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
struct Task *CreateIceBlock(u16 x, u16 y);
void Task_DrisameWait(void);
void Task_DrisameDart(void);
void Task_DrisameIceBlock(void);
void Task_DrisameIceBlockShatter(void);
void TaskDestructor_IceBlock(struct Task *t);

#endif
