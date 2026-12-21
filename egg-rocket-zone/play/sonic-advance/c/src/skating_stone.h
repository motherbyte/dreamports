// The skating stone and the pieces it breaks into, declared for the table that calls them by their addresses (main.c).
#ifndef SKATING_STONE_H
#define SKATING_STONE_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_SkatingStone(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_SkatingStoneInit(void);
void Task_SkatingStoneSlide(void);
void TaskDestructor_SkatingStone(struct Task *t);
void TaskDestructor_SkatingStoneDebris(struct Task *t);
void CreateSkatingStoneDebris(s16 x, s16 y);
void Task_SkatingStoneDebris(void);

#endif
