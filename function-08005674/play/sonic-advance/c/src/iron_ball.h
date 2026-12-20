// The twins of the iron ball, declared for the table that calls them by their addresses (main.c).
#ifndef IRON_BALL_H
#define IRON_BALL_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_IronBall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_IronBallMain(void);
void TaskDestructor_IronBall(struct Task *t);

#endif
