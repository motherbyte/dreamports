// Falling platform interactable in X Zone (0x080935B0..0x08093C54).
#ifndef PLATFORM_FALLING_H
#define PLATFORM_FALLING_H
#include "stage_objects.h"

void CreateEntity_PlatformFalling(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_PlatformFalling(void);
void Task_PlatformFalling_Wait(void);
void Task_PlatformFalling_Fall(void);
void TaskDestructor_PlatformFalling(struct Task *t);

#endif
