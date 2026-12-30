// The normal ending's congratulations: Sonic's fall after X Zone, the Tornado catching the player, and the leap.
#ifndef CONGRATULATIONS_H
#define CONGRATULATIONS_H
#include "console.h"
#include "sprite.h"
#include "task.h"
#include "ui.h"

void CreateCongratulationsAnimation(void);
void Task_CongratulationsFall(void);
void Task_CongratulationsCatch(void);
void Task_CongratulationsLand(void);
void Task_CongratulationsRide(void);
void Task_CongratulationsFlickies(void);
void Task_CongratulationsCloseUp(void);
void Task_CongratulationsLeap(void);
void Task_CongratsPlayerCaught(void);
void Task_CongratsPlayerRide(void);
void Task_CongratsPlayerLeap(void);
void Task_CongratsTailsPilot(void);
void Task_CongratsFlickiesUnseen(void);
void Task_CongratsFlickiesFlyIn(void);
void Task_CongratsFlickiesStay(void);
void Task_CongratsStreaks(void);
void Task_CongratsLine(void);
void Task_CongratsLineWait(void);
void Task_CongratsPlayerFall(void);
void Task_CongratsPlayerLand(void);
void Task_CongratsTailsWait(void);
void Task_CongratsTailsFlyIn(void);
void Task_CongratsTailsComeDown(void);
void Task_CongratsTornadoWait(void);
void Task_CongratsTornadoFlyIn(void);
void Task_CongratsTornadoComeDown(void);
void Task_CongratsTornadoBob(void);
void Task_CongratsSkyScroll(void);
void Task_CongratsCloseUpWait(void);
void Task_CongratsCloseUpStill(void);
void Task_CongratsThumbsUp(void);
void Task_CongratsCloudDrift(void);
void Task_CongratsCloudFall(void);
void Task_CongratsCloudRise(void);
void Task_CongratsCloudLeave(void);

#endif
