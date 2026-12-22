// The Hanabii and its fireworks, declared for the table that calls them by their addresses (main.c).
#ifndef HANABII_H
#define HANABII_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_Hanabii(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_HanabiiInit(void);
void Task_806D804(void);
void CreateHanabiiProjectile(s16 worldX, s16 worldY);
void Task_HanabiiProjectile(void);
void Task_HanabiiProjectile2(void);
void TaskDestructor_HanabiiProjectile(struct Task *t);

#endif
