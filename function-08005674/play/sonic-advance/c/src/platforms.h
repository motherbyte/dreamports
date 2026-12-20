// The twins of the thin platforms and the crumbling ones, declared for the table that calls them by their addresses (main.c).
#ifndef PLATFORMS_H
#define PLATFORMS_H
#include "console.h"
#include "task.h"

struct MapEntity;

// platform_thin.c
void CreateEntity_PlatformThin(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_PlatformThin(void);
void CreateEntity_PlatformThin_Falling(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_PlatformThin_Falling(void);
void Task_802473C(void);
void Task_802492C(void);
void TaskDestructor_PlatformThin(struct Task *t);

// platform_crumbling.c
void CreateEntity_PlatformCrumbling(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_PlatformCrumbling(void);
void Task_8025008(void);
void Task_8025190(void);
void Task_8025400(void);
void TaskDestructor_PlatformCrumbling(struct Task *t);

#endif
