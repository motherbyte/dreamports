// The twins of the Oct, declared for the table that calls them by their addresses (main.c).
#ifndef OCT_H
#define OCT_H
#include "console.h"

struct MapEntity;

void CreateEntity_Oct(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_OctInit(void);
void Task_OctFloat(void);
void Task_OctTurn(void);
void Task_OctShoot(void);
void CreateOctProjectile(s16 worldX, s16 worldY);
void Task_OctProjectile(void);

#endif
