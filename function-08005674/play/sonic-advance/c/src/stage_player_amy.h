// Amy's movement in an act: her hammer attack and jump on the ground, ground movement, and movement dispatch.
#ifndef STAGE_PLAYER_AMY_H
#define STAGE_PLAYER_AMY_H
#include "stage_init.h"

s32 PlayerAmyCheckAttack(struct StagePlayer *p);
void PlayerAmyAirAttack(struct StagePlayer *p);
void PlayerAmyGroundMove(struct StagePlayer *p);
void PlayerAmyMove(struct StagePlayer *p);

#endif
