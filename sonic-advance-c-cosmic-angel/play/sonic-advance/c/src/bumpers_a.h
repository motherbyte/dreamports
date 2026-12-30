// Casino Paradise's hexagon bumper and the round one that swings along a line, declared for the table that calls
// them by their addresses (main.c).
#ifndef BUMPERS_A_H
#define BUMPERS_A_H
#include "console.h"
#include "task.h"

struct MapEntity;
struct Sprite;
struct BumperA;

void CreateEntity_BumperHexagon(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_BumperHexagon(void);
void Task_BumperHexagon2(void);
bool32 BumperCheckCollAndPosA1(struct BumperA *bumper, struct Sprite *s, s32 worldX, s32 worldY);
void TaskDestructor_BumperHexagon(struct Task *t);
void CreateEntity_BumperRound_LinearMov(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_BumperRound_LinearMov(void);
void Task_BumperRound_LinearMov2(void);
bool32 BumperCheckCollAndPosA2(struct BumperA *bumper, struct Sprite *s, s32 worldX, s32 worldY);

#endif
