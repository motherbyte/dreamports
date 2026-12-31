// The staff credits, and the message to go and collect the Chaos Emeralds that follows them while any is missing.
#ifndef STAFF_CREDITS_H
#define STAFF_CREDITS_H
#include "console.h"
#include "task.h"
#include "ui_draw.h"

void DrawCreditsText(const u8 *text, struct GameOverB *box);
void StaffCreditsLoadGraphics(void);
void CreateStaffCredits(void);
void Task_StaffCreditsMain(void);
void Task_StaffCreditsText(void);
void Task_StaffCreditsLogos(void);
void TaskDestructor_StaffCredits(struct Task *t);

void EmeraldsMessageLoadGraphics(void);
void CreateEmeraldsMessage(void);
void Task_EmeraldsMessage(void);
void EmeraldsMessageDraw(void);

#endif
