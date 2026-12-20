// Yukimaru on a wall, declared for the table that calls them by their addresses (main.c).
#ifndef YUKIMARU_WALL_H
#define YUKIMARU_WALL_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_YukimaruWall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_YukimaruWall(void);
void Task_YukimaruWallLeft(void);
void Task_YukimaruWallThrow(void);
void CreateSnowball2(s16 x, s16 y, u8 right);
void Task_Snowball2(void);
void TaskDestructor_YukimaruWall(struct Task *t);

#endif
