// The twins of the torch, declared for the table that calls them by their addresses (main.c).
#ifndef TORCH_H
#define TORCH_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_Torch(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_TorchMain(void);
void TaskDestructor_Torch(struct Task *t);

#endif
