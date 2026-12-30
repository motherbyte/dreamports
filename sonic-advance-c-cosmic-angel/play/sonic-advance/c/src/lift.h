// The twins of Secret Base's lift, declared for the table that calls them by their addresses (main.c).
#ifndef LIFT_H
#define LIFT_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_Lift(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_LiftMain(void);
void Task_LiftGoingUp(void);
void Task_LiftAtTop(void);
void Task_LiftGoingDown(void);
void TaskDestructor_Lift(struct Task *t);

#endif
