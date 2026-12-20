// The pause menu's tasks, declared for the table that calls them by their addresses (main.c).
#ifndef PAUSE_MENU_H
#define PAUSE_MENU_H
#include "console.h"

struct Task;

void CreatePauseMenu(void);
void Task_PauseMenuInit(void);
void Task_PauseMenuUpdate(void);
void TaskDestructor_PauseMenu(struct Task *t);

#endif
