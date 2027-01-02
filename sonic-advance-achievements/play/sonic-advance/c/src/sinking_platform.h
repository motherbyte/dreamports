// Sinking platform object used in Cosmic Angel Zone.
#ifndef SINKING_PLATFORM_H
#define SINKING_PLATFORM_H
#include "console.h"

struct MapEntity;

void CreateEntity_SinkingPlatform(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_SinkingPlatform(void);

#endif
