// The special stage results screen: score tally, emerald display, and return to the act.
#ifndef SPECIAL_STAGE_RESULTS_H
#define SPECIAL_STAGE_RESULTS_H
#include "console.h"
#include "task.h"

void SpStageResultsFormatDigits(u8 which);
void SpStageResultsLoadGfx(u8 won);
void CreateSpecialStageResults(u8 won);
void Task_SpStageResultsMain(void);
void Task_SpStageResultsBand(void);
void Task_SpStageResultsStripe(void);
void Task_SpStageResultsContinues(void);
void SpStageResultsDrawTotalNumber(void);
void Task_SpStageResultsTotal(void);
void Task_SpStageResultsBonus(void);
void SpStageResultsDrawRingsNumber(void);
void Task_SpStageResultsRings(void);
void Task_SpStageResultsEmeralds(void);
void TaskDestructor_SpStageResults(struct Task *t);

#endif
