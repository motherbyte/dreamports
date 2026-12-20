// The Egg Press, Secret Base Zone's boss: its entity's creator, its tasks and its task's end, declared for the table
// that calls them by their addresses (main.c).
#ifndef EGG_PRESS_H
#define EGG_PRESS_H
#include "console.h"
#include "task.h"

struct MapEntity;

void CreateEntity_EggPress(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_EggPressMain(void);
void Task_802DC3C(void);
void Task_802DDCC(void);
void Task_802DEFC(void);
void Task_802E130(void);
void Task_802E290(void);
void Task_802E3DC(void);
void Task_802E500(void);
void Task_802E714(void);
void Task_802EA8C(void);
void sub_802ECFC(void);
void TaskDestructor_EggPress(struct Task *t);

#endif
