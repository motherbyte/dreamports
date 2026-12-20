// The twins of the player's floor sides, the collisions springs and platforms use, a beaten enemy's score, the dust and the freed animals, declared for the table that calls them by their addresses (main.c).
#ifndef STAGE_PLAYER_EXTRAS_H
#define STAGE_PLAYER_EXTRAS_H
#include "console.h"
#include "task.h"

struct Sprite;
struct StagePlayer;

// stage_collision.c
u32 Coll_AmyHammer_Spring(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Spring_Sideways(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);

// enemy_defeat.c
void Task_DefeatScore(void);
void Task_CreateEnemyDefeatScore_Hold(void);
void TaskDestructor_DefeatScore(struct Task *t);
void Task_DustCloud(void);
void Task_AnimalHopping(void);
void Task_AnimalJumping(void);

// stage_player_init.c
struct Task *CreateBrakingDustEffect(s32 x, s32 y);
void Task_BrakingDustEffect(void);

// stage_player_ground.c
void PlayerFloorCollisionUp(struct StagePlayer *p);
void PlayerFloorCollisionRight(struct StagePlayer *p);
void PlayerFloorCollisionLeft(struct StagePlayer *p);

#endif
