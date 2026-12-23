// The twins of the Mirror, an enemy that slides back and forth and stops to shoot, and of its shot, declared for the
// table that calls them by their addresses (main.c).
#ifndef MIRROR_H
#define MIRROR_H
#include "console.h"

struct MapEntity;

void CreateEntity_Mirror(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Mirror(void);
void Task_MirrorShoot(void);
void CreateMirrorProjectile(s16 x, s16 y, u8 direction);
void Task_MirrorProjectile(void);

#endif
