// Tails's movement in an act: his flight, his tail swipe on the ground, and the step that picks between them.
#ifndef STAGE_PLAYER_TAILS_H
#define STAGE_PLAYER_TAILS_H
#include "stage_init.h"

void PlayerTailsFlightPose(struct StagePlayer *p);
void PlayerTailsFly(struct StagePlayer *p);
s32 PlayerTailsSwipe(struct StagePlayer *p);
void PlayerTailsMove(struct StagePlayer *p);
void PlayerTailsAirAction(struct StagePlayer *p);

#endif
