// The Egg Ball, Casino Paradise Zone's boss: its entity's creator, its tasks, its spiked ball's and its pipes', and
// their ends, declared for the table that calls them by their addresses (main.c).
#ifndef EGG_BALL_H
#define EGG_BALL_H
#include "console.h"
#include "task.h"

struct MapEntity;

void sub_802EF94(s16 worldX, s16 worldY);
void Task_802F0D0(void);
void CreateEntity_EggBall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_EggBallMain(void);
void Task_802F56C(void);
void Task_802F644(void);
void Task_802F804(void);
void Task_802F9F8(void);
void sub_802FB2C(void);
void Task_802FC14(void);
void Task_802FE88(void);
void Task_8030120(void);
void Task_803020C(void);
void Task_8030364(void);
void Task_8030414(void);
void Task_PipeInitialDelay(void);
void Task_PipeExtend(void);
void TaskDestructor_EggBall(struct Task *t);
void TaskDestructor_EggBall_44(struct Task *t);
void TaskDestructor_8030754(struct Task *t);
void sub_8030778(s16 worldX, s16 worldY);
void sub_8030814(void);
void sub_8030850(void);
void sub_8030870(s16 worldX, s16 worldY);

#endif
