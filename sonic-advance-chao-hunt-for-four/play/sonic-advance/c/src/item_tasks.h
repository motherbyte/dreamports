// The shields and the invincibility a character carries, declared for the item boxes that make them and for the table
// that calls them by their addresses (main.c).
#ifndef ITEM_TASKS_H
#define ITEM_TASKS_H
#include "console.h"

struct Task;

struct Task *CreateItemTask_Shield_Normal(s8 playerId);
void Task_Item_Shield_Normal(void);
struct Task *CreateItemTask_Invincibility(s8 playerId);
void Task_Item_Invincibility(void);
struct Task *CreateItemTask_Shield_Magnetic(s8 playerId);
void Task_Item_Shield_Magnetic(void);
void TaskDestructor_ItemTasks(struct Task *t);

#endif
