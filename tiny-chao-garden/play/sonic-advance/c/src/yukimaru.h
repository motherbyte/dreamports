// Yukimaru and its snowballs, declared for the table that calls them by their addresses (main.c).
#ifndef YUKIMARU_H
#define YUKIMARU_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateSnowball(s16 x, s16 y);
void Task_Snowball(void);
void CreateEntity_Yukimaru(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Yukimaru(void);
void Task_YukimaruThrow(void);
void TaskDestructor_Yukimaru(struct Task *t);

#endif
