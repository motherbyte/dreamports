// Ice Mountain's block of ice, declared for the table that calls them by their addresses (main.c).
#ifndef ICE_BLOCK_H
#define ICE_BLOCK_H
#include "console.h"

struct Task;

struct MapEntity;

void CreateEntity_IceBlock(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_IceBlock(void);
void CreateIceBlockShards(s16 x, s16 y);
void Task_IceBlockShards(void);
void TaskDestructor_IceBlockShards(struct Task *t);

#endif
