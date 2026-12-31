// Casino Paradise's marble track: its hole, its turns and its end, declared for the table that calls them by their
// addresses (main.c).
#ifndef MARBLE_TRACK_H
#define MARBLE_TRACK_H
#include "console.h"
#include "stage_objects.h"
#include "task.h"

void CreateEntity_MarbleTrack_Dir(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_MarbleTrack_Dir(void);
void CreateEntity_MarbleTrack_Entrance(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_MarbleTrack_Entrance(void);
void TaskDestructor_MarbleTrack_Entrance(struct Task *t);
void CreateEntity_MarbleTrack_Exit(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_MarbleTrack_Exit(void);
void TaskDestructor_MarbleTrack_Exit(struct Task *t);

#endif
