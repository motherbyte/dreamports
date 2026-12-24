// The end of the game and the time run out, declared for the table that calls them by their addresses (main.c).
#ifndef GAME_OVER_H
#define GAME_OVER_H
#include "console.h"

struct Task;
struct ContinueVram;

void GameOverLoadGfx(struct ContinueVram *vram);
void CreateGameOverScreen(u8 cause);
void Task_GameOverScreenInit(void);
void Task_GameOverSlideIn(void);
void Task_GameOverHeld(void);
void Task_GameOverTurnAway(void);
void Task_GameOverTurnOut(void);
void Task_ContinueTurnIn(void);
void Task_ContinueHeld(void);
void Task_ContinueHintSlideIn(void);
void Task_ContinueCountdown(void);
void Task_ContinueChosen(void);
void Task_GameOverLeave(void);
void TaskDestructor_GameOverScreen(struct Task *t);
void Task_ContinueFadeWait(void);
void Task_ContinueFadeStart(void);
void Task_ContinueFadeOn(void);
void Task_ContinueFadeHeld(void);
void Task_GameOverFadeWait(void);
void Task_GameOverFadeOut(void);
void Task_ContinueFadeOut(void);
void Task_DestroyGameOverFade(void);
void TaskDestructor_GameOverFade(struct Task *t);
void Task_ContinueHintWait(void);
void Task_ContinueHintHeld(void);
void Task_ContinueCountdownWait(void);
void Task_DestroyContinueCountdown(void);

void CreateTimeOver(void);
void Task_TimeOverTimer(void);
void Task_TimeOverWords(void);
void TaskDestructor_TimeOverWords(struct Task *t);
void TaskDestructor_TimeOverTimer(struct Task *t);

#endif
