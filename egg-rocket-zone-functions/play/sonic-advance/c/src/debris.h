// The twins of Angel Island's small pieces of debris, declared for the table that calls them by their addresses
// (main.c).
#ifndef DEBRIS_H
#define DEBRIS_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_Interactable097(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Interactable097(void);
void TaskDestructor_Interactable097(struct Task *t);

#endif
