// What the game's stages keep, as far as the engine names it.
#ifndef STAGE_H
#define STAGE_H
#include "console.h"

struct MapHeader;
/** The game's tile maps, by number. */
extern const struct MapHeader *const *gTilemapsRef;

#endif
