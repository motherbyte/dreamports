// What the stage's objects and enemies share: their entity on the stage's map, where their task keeps it, and when
// they're too far from the camera to stay.
#ifndef STAGE_OBJECTS_H
#define STAGE_OBJECTS_H
#include "console.h"
#include "sprite.h"
#include "stage_init.h"

/** An object or enemy on the stage's map: where it is in its region, in tiles, which it is, and its own numbers. Its
 *  `x` says it has a task while it holds -2. */
struct MapEntity {
  /* 0x00 */ u8 x;
  /* 0x01 */ u8 y;
  /* 0x02 */ u8 index;
  /* 0x03 */ u8 d[4];   // read as signed or not, as each object takes them
};

/** What every object's task keeps first: its entity, the region it's in, its `x` to put back, and its number. */
struct SpriteBase {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ u16 regionX;
  /* 0x06 */ u16 regionY;
  /* 0x08 */ u8 meX;
  /* 0x09 */ u8 id;
};

/** A place in tiles of a region, in the stage's pixels. */
#define TO_WORLD_POS(pos, region) ((pos) * 8 + (region) * 256)

/** The entity taken by a task, or given back to the map with its `x`. */
#define SET_MAP_ENTITY_INITIALIZED(me) \
  {                                    \
    s32 taken = -2;                    \
    s16 asByte = taken;                \
    (me)->x = asByte;                  \
  }
/** The same, as some objects' code writes it: the -2 as the byte it is. */
#define SET_MAP_ENTITY_INITIALIZED_SIMPLE(me) \
  { (me)->x = (u8)-2; }
#define SET_MAP_ENTITY_NOT_INITIALIZED(me, initialX) \
  { (me)->x = (initialX); }

/** A place in the stage too far from the camera, or a sprite too far off the screen, for its object to stay. */
#define IS_OUT_OF_DISPLAY_RANGE(placeX, placeY)                                                             \
  ((placeX) > gStageCamera.x + (240 + 128) || (placeX) < gStageCamera.x - 128                                \
   || (placeY) > gStageCamera.y + (160 + 128) || (placeY) < gStageCamera.y - 128)
#define IS_OUT_OF_CAM_RANGE(screenX, screenY) \
  (((u16)((screenX) + 128) > 240 + 256) || ((screenY) + 128 < 0) || ((screenY) > 160 + 128))

/** The player, or the partner. */
#define PLAYER(i) ((i) != 0 ? &gStagePartner : &gStagePlayer)

/** The player or the partner itself, chosen again at each use, as the original's code does. The console's compiler
 *  takes the choice as a place to write to, and the Dreamport's build takes it through its pointer. */
#ifdef MATCHING
#define PLAYER_AT(i) ((i) != 0 ? gStagePartner : gStagePlayer)
#else
#define PLAYER_AT(i) (*PLAYER(i))
#endif

#endif
