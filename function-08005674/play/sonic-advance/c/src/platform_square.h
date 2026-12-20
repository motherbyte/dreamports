// The twins of the swinging platforms and the small barrel of doom, declared for the table that calls them by their
// addresses (main.c).
#ifndef PLATFORM_SQUARE_H
#define PLATFORM_SQUARE_H
#include "console.h"

struct MapEntity;
struct Sprite;
struct Task;
struct Box;
struct StagePlayer;

void CreateEntity_Platform_Square(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Platform_Square(void);
void CreateEntity_BarrelOfDoomMini(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_BarrelOfDoomMini(void);
bool32 sub_807E914(struct Sprite *s, s32 worldX, s32 worldY, struct Box *box, struct StagePlayer *p);
void TaskDestructor_Platform_Square(struct Task *t);

#endif
