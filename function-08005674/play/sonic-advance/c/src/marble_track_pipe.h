// The marble track's drop pipes, declared for the table that calls them by their addresses (main.c).
#ifndef MARBLE_TRACK_PIPE_H
#define MARBLE_TRACK_PIPE_H
#include "console.h"
#include "stage_objects.h"

void CreateEntity_MarbleTrack_Pipe(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_MarbleTrack_Unk(void);

#endif
