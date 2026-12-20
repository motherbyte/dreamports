// The twins of the special spring, declared for the table that calls them by their addresses (main.c).
#ifndef SPECIAL_SPRING_H
#define SPECIAL_SPRING_H
#include "console.h"
#include "task.h"

struct MapEntity;

void CreateEntity_SpecialSpring(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_SpecialSpringMain(void);
void Task_TransitionSpStage(void);
void TaskDestructor_SpecialSpring(struct Task *t);

#endif
