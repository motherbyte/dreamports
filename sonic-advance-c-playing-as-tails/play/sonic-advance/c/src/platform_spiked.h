// The twins of the spiked platforms, declared for the table that calls them by their addresses (main.c).
#ifndef PLATFORM_SPIKED_H
#define PLATFORM_SPIKED_H
#include "console.h"
#include "task.h"

struct MapEntity;
struct Rect8;
struct Sprite;
struct StagePlayer;

void CreateEntity_Platform_Spiked(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Platform_Spiked(void);
bool32 sub_80805C8(struct Sprite *s, s32 worldX, s32 worldY, struct Rect8 *rect, struct StagePlayer *p);
void TaskDestructor_Platform_Spiked(struct Task *t);

#endif
