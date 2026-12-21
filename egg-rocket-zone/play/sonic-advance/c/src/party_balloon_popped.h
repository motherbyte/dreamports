// The party balloon popping, and its tiles given back, declared for the table that calls them by their addresses
// (main.c).
#ifndef PARTY_BALLOON_POPPED_H
#define PARTY_BALLOON_POPPED_H
#include "console.h"
#include "task.h"

void Task_PartyBalloonPopped(void);
void TaskDestructor_PartyBalloon(struct Task *t);

#endif
