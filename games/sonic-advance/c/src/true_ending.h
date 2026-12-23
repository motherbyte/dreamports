// The true ending, after the Moon Zone: the night scene, "A few days later", the Tornado's flight and four pictures.
#ifndef TRUE_ENDING_H
#define TRUE_ENDING_H
#include "console.h"
#include "sprite.h"
#include "task.h"
#include "ui.h"

void CreateTrueEnding(void);
void TrueEndingLoadSky(s32 frame);
void Task_TrueEndingNight(void);
void Task_TrueEndingFewDaysLater(void);
void Task_TrueEndingFlight(void);
void Task_TrueEndingPicture1(void);
void Task_TrueEndingPicture2(void);
void Task_TrueEndingPicture3(void);
void Task_TrueEndingPicture4(void);
void Task_TrueEndingNightScroll(void);
void Task_TrueEndingShowPicture3(void);
void Task_TrueEndingShowPicture4(void);
void Task_TrueEndingTwinkles(void);
void Task_TrueEndingTails(void);
void Task_TrueEndingTornado(void);
void Task_TrueEndingCloudWaits(void);
void Task_TrueEndingCaption(void);
void Task_TrueEndingCaptionDone(void);
void Task_TrueEndingShowPicture1(void);
void Task_TrueEndingShowPicture2(void);
void Task_TrueEndingTailsWaits(void);
void Task_TrueEndingTornadoWaits(void);
void Task_TrueEndingSparkleWaits(void);
void Task_TrueEndingSparkle(void);
// the normal ending's too
void Task_EndingCloud(void);
void Task_CongratulationsLine(void);

#endif
