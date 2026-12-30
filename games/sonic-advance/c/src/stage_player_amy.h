// Amy's movement in an act: her hammer attack and jump on the ground, ground movement, and movement dispatch.
#ifndef STAGE_PLAYER_AMY_H
#define STAGE_PLAYER_AMY_H
#include "stage_init.h"

s32 PlayerAmyCheckAttack(struct StagePlayer *p);
void PlayerAmyAirAttack(struct StagePlayer *p);
void PlayerAmyGroundMove(struct StagePlayer *p);
void PlayerAmyHammerDive(struct StagePlayer *p);
void PlayerAmyMove(struct StagePlayer *p);

// the hearts her hammer throws (stage_player_amy_hearts.c)
void CreateAmyAttackHeartEffect(void);
void Task_AmyHearts(void);
void AmyHeartsThrow(u16 step);
void TaskDestructor_AmyHearts(struct Task *t);

#endif
