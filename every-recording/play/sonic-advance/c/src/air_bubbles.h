// Ice Mountain's air bubbles, declared for the table that calls them by their addresses (main.c).
#ifndef AIR_BUBBLES_H
#define AIR_BUBBLES_H
#include "console.h"

struct MapEntity;
struct Task;

void CreateEntity_AirBubbles(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_AirBubbles(void);
void CreateBubbleContainingAir(s16 x, s16 y, u8 unk3C);
void Task_BubbleContainingAir(void);
void Task_BubbleContainingAirAfter(void);
void CreateSmallBubble(s16 x, s16 y, u8 n);
void Task_SmallBubble(void);
void TaskDestructor_AirBubbles(struct Task *t);
void TaskDestructor_AirBubble(struct Task *t);

#endif
