// Casino Paradise's triangle bumpers that stand upright and the big ones with a slanted face, declared for the table
// that calls them by their addresses (main.c).
#ifndef BUMPERS_B_H
#define BUMPERS_B_H
#include "console.h"
#include "sprite.h"
#include "stage_objects.h"

struct TriangleBumper;

void CreateEntity_BumperTriVertical(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void CreateEntity_BumperTriBig(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_BumperTriVertical(void);
void Task_BumperTriBig(void);
bool32 BumperCheckCollAndPosC2(struct TriangleBumper *bumper, struct Sprite *s, s32 worldX, s32 worldY);
bool32 BumperCheckCollAndPosC3(struct TriangleBumper *bumper, struct Sprite *s, s32 worldX, s32 worldY);

#endif
