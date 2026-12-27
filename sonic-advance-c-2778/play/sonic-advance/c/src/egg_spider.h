// The Egg Spider, Ice Mountain Zone's boss: its entity's creator, its tasks, its icicles', their end, and the
// helpers that place it and Eggman, declared for the table that calls them by their addresses (main.c).
#ifndef EGG_SPIDER_H
#define EGG_SPIDER_H
#include "console.h"
#include "task.h"

struct MapEntity;
struct EggSpider;

void sub_80308A4(s16 worldX, s16 worldY);
void sub_80309CC(void);
void CreateEntity_EggSpider(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_EggSpiderInit(void);
void sub_8030EE4(void);
void sub_80311D4(void);
void Task_8031480(void);
void sub_803170C(void);
void CreateIciclePlatform(struct EggSpider *boss);
void sub_8031AB4(void);
void TaskDestructor_8031CB4(struct Task *t);
void sub_8031CD0(void);
void sub_8031D0C(void);
void sub_8031D54(s16 worldX, s16 worldY);

#endif
