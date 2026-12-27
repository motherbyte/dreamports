// Super Sonic player logic used at the end of X Zone and in The Moon Zone (0x08049864..0x0804A814).
#ifndef SUPER_SONIC_H
#define SUPER_SONIC_H
#include "core.h"
#include "stage_init.h"

void Task_SuperSonicMain(void);
void SuperSonicDrainRings(struct StagePlayer *p);
void SuperSonicGroundAccel(struct StagePlayer *p);
void SuperSonicGroundUpdate(struct StagePlayer *p);
bool32 SuperSonicCheckDash(struct StagePlayer *p);
void SuperSonicUpdate(struct StagePlayer *p);
void SuperSonicDraw(struct StagePlayer *p);
void SuperSonicFloorCollision(struct StagePlayer *p);
void SuperSonicInit(struct StagePlayer *p);
void SuperSonicApplyAnim(struct StagePlayer *p);
void SuperSonicReadInput(struct StagePlayer *p);
void SuperSonicSetBgScrollSpeed(void);

#endif
