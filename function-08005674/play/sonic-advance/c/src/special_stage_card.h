// The special stage title card: target graphics loader and banner/stripe/word animation tasks.
#ifndef SPECIAL_STAGE_CARD_H
#define SPECIAL_STAGE_CARD_H
#include "console.h"
#include "task.h"

void SpStageTitleCardLoadGfx(u16 target);
void CreateSpecialStageTitleCard(u8 showWord);
void Task_SpStageTitleCardMain(void);
void Task_SpStageTitleCardBand(void);
void Task_SpStageTitleCardStripe(void);
void Task_SpStageTitleCardWord(void);
void TaskDestructor_SpStageTitleCard(struct Task *t);

#endif
