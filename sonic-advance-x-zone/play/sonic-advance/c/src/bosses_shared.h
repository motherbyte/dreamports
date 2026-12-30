// What the bosses share, and two of the stage's own that run as Secret Base act 2 ends, declared for the bosses that
// call them and for the table that calls them by their addresses (main.c).
#ifndef BOSSES_SHARED_H
#define BOSSES_SHARED_H
#include "console.h"
#include "sprite.h"
#include "task.h"

struct StagePlayer;

u32 Coll_Player_Bosses_2_6(struct Sprite *s, s16 sx, s16 sy, struct StagePlayer *p);
struct Task *Bosses_SetCamBounds(s16 top, s16 bottom, s16 left, s16 right);
void Task_8017244(void);
void StageInit_Zone3Act1(void);
void StageBgUpdate_Zone2Act2(s32 x, s32 y);

#endif
