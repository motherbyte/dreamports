// The twins of the Slot, Casino Paradise's slot machine enemy, and its shot, declared for the table that calls them by
// their addresses (main.c).
#ifndef SLOT_H
#define SLOT_H
#include "console.h"

struct MapEntity;

void CreateEntity_Slot(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_SlotInit(void);
void sub_806E374(void);
void CreateSlotProjectile(s16 worldX, s16 worldY);
void Task_SlotProjectileMain(void);
void sub_806E7E0(void);

#endif
