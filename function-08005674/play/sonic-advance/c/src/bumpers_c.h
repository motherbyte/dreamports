// Casino Paradise's triangle bumpers that lie down, declared for the table that calls them by their addresses
// (main.c).
#ifndef BUMPERS_C_H
#define BUMPERS_C_H
#include "console.h"
#include "sprite.h"
#include "stage_objects.h"

struct TriangleBumper;

void CreateEntity_BumperTriHorizontal(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_BumperTriHorizontal(void);
void Task_BumperTriHorizontal2(void);
bool32 BumperCheckCollAndPosC1(struct TriangleBumper *bumper, struct Sprite *s, s32 worldX, s32 worldY);

#endif
