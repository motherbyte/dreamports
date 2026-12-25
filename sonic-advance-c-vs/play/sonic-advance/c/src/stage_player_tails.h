// Tails's movement in an act: his flight, his tail swipe on the ground, and the step that picks between them.
#ifndef STAGE_PLAYER_TAILS_H
#define STAGE_PLAYER_TAILS_H
#include "stage_init.h"

// the arc his swipe leaves (stage_player_effects.c)
struct Task *CreateTailSwipeEffect(struct StagePlayer *p);
bool32 CreateSwimmingBubbles(struct StagePlayer *p);
void PlayerTailsFlightPose(struct StagePlayer *p);
void PlayerTailsFly(struct StagePlayer *p);
s32 PlayerTailsSwipe(struct StagePlayer *p);
void PlayerTailsMove(struct StagePlayer *p);
void PlayerTailsAirAction(struct StagePlayer *p);

#endif
