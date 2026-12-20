// The twins of the run wheel, declared for the table that calls them by their addresses (main.c).
#ifndef RUN_WHEEL_H
#define RUN_WHEEL_H
#include "console.h"

struct MapEntity;
struct RunWheel;
struct Sprite;
struct StagePlayer;
struct Task;

void CreateEntity_RunWheel(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_RunWheel(void);
bool32 RunWheel_WaitForRider(struct RunWheel *wheel, struct Sprite *s, s32 worldX, s32 worldY, struct StagePlayer *p);
bool32 RunWheel_CarryRider(struct RunWheel *wheel, struct Sprite *s, s32 worldX, s32 worldY, struct StagePlayer *p);
void TaskDestructor_RunWheel(struct Task *t);

#endif
