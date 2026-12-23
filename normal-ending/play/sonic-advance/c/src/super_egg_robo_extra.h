// The twins of The Moon Zone's Super Egg Robo body update, ground collision, debris spawning, and part task helpers,
// declared for the table that calls them by their addresses (main.c).
#ifndef SUPER_EGG_ROBO_EXTRA_H
#define SUPER_EGG_ROBO_EXTRA_H
#include "console.h"
#include "task.h"

struct SuperEggRobo;
struct MoonBossPart;

struct Task *MoonBoss_CreatePartTask(void *param0, TaskMain main, TaskDestructor dtor);
void TaskDestructor_MoonBossPart(struct Task *t);
void MoonBoss_ApplyPartVelocity(struct MoonBossPart *part);
void Task_SuperEggRoboMain(void);
s32 SuperEggRobo_CheckGround(struct SuperEggRobo *boss);
bool32 SuperEggRobo_SpawnDefeatDebris(struct SuperEggRobo *boss);
void SuperEggRobo_UpdateGrounded(struct SuperEggRobo *boss);
void SuperEggRobo_UpdateAirborne(struct SuperEggRobo *boss);
void SuperEggRobo_IntegrateMotion(struct SuperEggRobo *boss);
void SuperEggRobo_ApplyGravity(struct SuperEggRobo *boss);

#endif
