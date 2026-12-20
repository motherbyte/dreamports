// Pen and its snowballs, declared for the table that calls them by their addresses (main.c).
#ifndef PEN_H
#define PEN_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_PenMk1(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_PenMk1Main(void);
void Task_PenMk1Throw(void);
void CreatePenMk1Snowball(s16 x, s16 y, u8 right);
void Task_PenMk1Snowball(void);
void CreatePenMk1SnowballDebris(s16 x, s16 y);
void Task_SnowballDebris(void);

#endif
