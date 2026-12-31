// The twins of The Moon Zone's Super Sonic air movement, landing check, dash aura, sparkles, boss intro banner, and
// Super Egg Robo's ice projectile and freeze-trap tasks, declared for main.c's table.
#ifndef MOON_ZONE_ACTORS_H
#define MOON_ZONE_ACTORS_H
#include "console.h"
#include "task.h"

struct StagePlayer;
struct Sprite;
struct MoonBossPart;
struct SuperEggRobo;

void MoonPlayer_UpdateAir(struct StagePlayer *p);
void MoonPlayer_CheckLanding(struct StagePlayer *p);
void Task_MoonSuperSonicAura(void);
void CreateMoonSparkle(s32 qX, s32 qY, u32 variant);
void Task_MoonSparkle(void);
void CreateMoonBossIntroText(s32 qX, s32 qY);
void Task_MoonBossIntroText(void);
void TaskDestructor_MoonSparkle(struct Task *t);
void CreateMoonSuperSonicAura(struct StagePlayer *p);
void Task_MoonIceProjectileSpawn(void);
void Task_MoonIceProjectileHome(void);
void Task_MoonIceTrapGrab(void);
void Task_MoonIceTrapHold(void);
void CreateMoonIceShards(s32 qX, s32 qY);
void Task_MoonIceShard(void);
s32 MoonIce_CheckPlayerCollision(struct MoonBossPart *part, struct Sprite *s, struct SuperEggRobo *boss,
                                 struct StagePlayer *p);
void CreateMoonZoneRing(s32 qX, s32 qY);
void MoonIce_DrawDouble(struct Sprite *s, s32 sx, s32 sy);

#endif
