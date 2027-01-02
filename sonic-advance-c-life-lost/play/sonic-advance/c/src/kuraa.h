// The Kuraa, Ice Mountain's crab, declared for the table that calls it by its addresses (main.c).
#ifndef KURAA_H
#define KURAA_H
#include "console.h"

struct MapEntity;

void CreateEntity_Kuraa(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_KuraaInit(void);
void Task_80737A8(void);

#endif
