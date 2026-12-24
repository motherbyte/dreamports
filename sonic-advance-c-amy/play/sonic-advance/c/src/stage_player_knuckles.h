// Knuckles's movement in an act: his glide, his climb, his punches, his float in the water, and the step that picks
// between them.
#ifndef STAGE_PLAYER_KNUCKLES_H
#define STAGE_PLAYER_KNUCKLES_H
#include "stage_init.h"

// the flame of his uppercut and the splash he floats in (stage_player_effects.c)
struct Task *CreateUppercutFlame(struct StagePlayer *p);
struct Task *CreateFloatSplash(struct StagePlayer *p);
void Task_FloatSplash(void);

void PlayerGlideLand(struct StagePlayer *p);
void PlayerGlideCollideDown(struct StagePlayer *p);
void PlayerGlideCollideUp(struct StagePlayer *p);
void PlayerGlideCollideLeft(struct StagePlayer *p);
void PlayerGlideCollideRight(struct StagePlayer *p);
void PlayerGlideCollision(struct StagePlayer *p);
s32 PlayerSensorPairLeftTurned(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairRightTurned(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairFeet(struct StagePlayer *p, u8 *rot, s32 *out);
void PlayerKnucklesAirAction(struct StagePlayer *p);
void PlayerKnucklesGlidePose(struct StagePlayer *p);
void PlayerKnucklesGlide(struct StagePlayer *p);
void PlayerKnucklesGlideFall(struct StagePlayer *p);
void PlayerKnucklesSlideOn(struct StagePlayer *p);
void PlayerKnucklesSlide(struct StagePlayer *p);
s32 PlayerKnucklesWallSensor(struct StagePlayer *p);
void PlayerKnucklesClimb(struct StagePlayer *p);
void PlayerKnucklesGlideSpeed(struct StagePlayer *p);
bool32 PlayerKnucklesPunch(struct StagePlayer *p);
bool32 PlayerKnucklesUppercut(struct StagePlayer *p);
s32 PlayerKnucklesAttack(struct StagePlayer *p);
void PlayerKnucklesGroundMove(struct StagePlayer *p);
void PlayerKnucklesFloat(struct StagePlayer *p);
void PlayerKnucklesAirMove(struct StagePlayer *p);
void PlayerKnucklesMove(struct StagePlayer *p);

#endif
