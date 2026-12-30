// Casino Paradise's big letters of SEGA and SONIC, declared for the table that calls them by their addresses (main.c).
#ifndef SEGA_SONIC_LETTERS_H
#define SEGA_SONIC_LETTERS_H
#include "console.h"
#include "stage_objects.h"
#include "task.h"

void CreateEntity_SegaSonicLetter(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_SegaSonicLetter(void);
void TaskDestructor_SegaSonicLetter(struct Task *t);

#endif
