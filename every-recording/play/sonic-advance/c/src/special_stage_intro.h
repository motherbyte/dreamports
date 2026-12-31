// The fall into a special stage and the board flight over the clouds before the stage begins.
#ifndef SPECIAL_STAGE_INTRO_H
#define SPECIAL_STAGE_INTRO_H
#include "console.h"
#include "sprite.h"
#include "task.h"
#include "ui.h"

void CreateSpecialStageIntro(void);
void SpecialStageIntroLoadClouds(u32 frame);
void Task_SpecialStageIntroFallMain(void);
void Task_SpecialStageIntroBoardMain(void);
void Task_SpecialStageIntroBoardActor(void);
void Task_SpecialStageIntroStreaks(void);
void Task_SpecialStageIntroFallActor(void);
void Task_SpecialStageIntroWord(void);

#endif
