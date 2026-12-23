// Casino Paradise's carousel, declared for the table that calls them by their addresses (main.c).
#ifndef CAROUSEL_H
#define CAROUSEL_H
#include "console.h"
#include "stage_objects.h"
#include "task.h"

void CreateEntity_Carousel(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_CarouselIdle(void);
void Task_RidingCarousel(void);
void Task_ExitCarousel(void);
void TaskDestructor_Carousel(struct Task *t);

#endif
