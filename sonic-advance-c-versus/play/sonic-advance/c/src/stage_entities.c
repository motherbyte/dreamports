// The entities manager: what the act places on its map, made as the camera comes near it, in C.
#include "stage_init.h"
#include "time.h"

// A place on the map, as the act's lists keep it, 7 bytes each with nothing between: within its region, in steps of 8
// pixels, then which kind it is and what it needs.
struct MapEntity {
  /* 0x00 */ u8 x;
  /* 0x01 */ u8 y;
  /* 0x02 */ u8 index;
  /* 0x03 */ u8 data[4];
} __attribute__((packed));

// An item box's place, as the act's list of them keeps it, 3 bytes each.
struct MapEntityItemBox {
  /* 0x00 */ u8 x;
  /* 0x01 */ u8 y;
  /* 0x02 */ u8 index;
} __attribute__((packed));

// A list of places, as decompressed into the work memory: a few words, then where each region's places start.
struct MapEntityList {
  /* 0x00 */ u32 unk0;
  /* 0x04 */ u32 unk4;
  /* 0x08 */ u32 unk8;
  /* 0x0C */ u32 offsets[1];
};

// The entities manager's own memory, with each list as it is.
struct EntitiesManagerLists {
  /* 0x00 */ u32 *interactables;
  /* 0x04 */ struct MapEntityList *items;
  /* 0x08 */ struct MapEntityList *enemies;
  /* 0x0C */ s16 prevCamX;
  /* 0x0E */ s16 prevCamY;
  /* 0x10 */ u8 spawnAll;
};

typedef void (*MapEntityInit)(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);

// what makes each kind of place, by its index, in the act, its enemies, and the multiplayer ring game
extern const MapEntityInit gUnknown_080B806C[];
extern const MapEntityInit gUnknown_080B823C[];
extern const MapEntityInit gUnknown_080B82C8[];

void CreateEntity_ItemBox(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_EntitiesManager(void);

// how far a number is from 0
#define ABS(n) ((n) >= 0 ? (n) : -(n))
// where a place's own steps of 8 pixels, within its region of 256, are on the map
#define MAP_POS(pos, region) ((pos) * 8 + (region) * 256)
// the start of a region's list of places, by where it is among the regions
#define REGION_START(list, perRow, rx, ry) (*(u32 *)((u8 *)(list) + (perRow) * (ry) * 4 + (rx) * 4))

/** SpawnMapEntities, 0x080088A8: makes everything the act places within 128 pixels around the screen, and hands the
 *  manager's task over to Task_EntitiesManager. */
void SpawnMapEntities(void) {

  if (!(gStageFlags & 2)) {
    u32 i;
    u16 regionX, regionY;
    s16 range[4];
    u32 perRow, rows;
    struct EntitiesManagerLists *em = TASK_DATA(gCurTask);
    u32 *interactables;
    u32 *itemBoxes;
    u32 *enemies;

    interactables = em->interactables;
    if (gGameMode != 6) {
      enemies = em->enemies->offsets;
      itemBoxes = em->items->offsets;
    }

    interactables++;
    perRow = (u16)*interactables++;
    rows = (u16)*interactables++;

    range[0] = gStageCamera.x - 128;
    range[2] = gStageCamera.x + (240 + 128);
    range[1] = gStageCamera.y - 128;
    range[3] = gStageCamera.y + (160 + 128);

    if (range[0] < 0) range[0] = 0;
    if (range[1] < 0) range[1] = 0;
    if (range[2] < 0) range[2] = 0;
    if (range[3] < 0) range[3] = 0;

    // each compared as an unsigned number, as the original does
    if ((u32)range[0] >= MAP_POS(0, perRow)) range[0] = MAP_POS(0, perRow) - 1;
    if ((u32)range[1] >= MAP_POS(0, rows)) range[1] = MAP_POS(0, rows) - 1;
    if ((u32)range[2] >= MAP_POS(0, perRow)) range[2] = MAP_POS(0, perRow) - 1;
    if ((u32)range[3] >= MAP_POS(0, rows)) range[3] = MAP_POS(0, rows) - 1;

    regionY = range[1] >> 8;
    while (MAP_POS(0, regionY) < range[3] && regionY < rows) {
      regionX = range[0] >> 8;
      while (MAP_POS(0, regionX) < range[2] && regionX < perRow) {
        if (gGameMode != 6) {
          i = REGION_START(interactables, perRow, regionX, regionY);
          if (i != 0) {
            struct MapEntity *me = (void *)((u8 *)interactables + (i - 8));
            for (i = 0; (s8)me->x != -1; me++, i++) {
              if ((s8)me->x >= -2) {
                s16 x = MAP_POS(me->x, regionX);
                s16 y = MAP_POS(me->y, regionY);
                if (x >= range[0] && x <= range[2] && y >= range[1] && y <= range[3]) {
                  CALL(gUnknown_080B806C[me->index])(me, regionX, regionY, i);
                }
              }
            }
          }

          i = REGION_START(itemBoxes, perRow, regionX, regionY);
          if (i != 0) {
            struct MapEntityItemBox *me = (void *)((u8 *)itemBoxes + (i - 8));
            for (i = 0; (s8)me->x != -1; me++, i++) {
              if ((s8)me->x >= -2) {
                s16 x = MAP_POS(me->x, regionX);
                s16 y = MAP_POS(me->y, regionY);
                if (x >= range[0] && x <= range[2] && y >= range[1] && y <= range[3]) {
                  CreateEntity_ItemBox((void *)me, regionX, regionY, i);
                }
              }
            }
          }

          i = REGION_START(enemies, perRow, regionX, regionY);
          if (i != 0) {
            struct MapEntity *me = (void *)((u8 *)enemies + (i - 8));
            for (i = 0; (s8)me->x != -1; me++, i++) {
              if ((s8)me->x >= -2) {
                s16 x = MAP_POS(me->x, regionX);
                s16 y = MAP_POS(me->y, regionY);
                if (x >= range[0] && x <= range[2] && y >= range[1] && y <= range[3]) {
                  CALL(gUnknown_080B823C[me->index])(me, regionX, regionY, i);
                }
              }
            }
          }
        } else {
          i = REGION_START(interactables, perRow, regionX, regionY);
          if (i != 0) {
            struct MapEntity *me = (void *)((u8 *)interactables + (i - 8));
            for (i = 0; (s8)me->x != -1; me++, i++) {
              if ((s8)me->x >= -2) {
                s16 x = MAP_POS(me->x, regionX);
                s16 y = MAP_POS(me->y, regionY);
                if (x >= range[0] && x <= range[2] && y >= range[1] && y <= range[3]) {
                  CALL(gUnknown_080B82C8[me->index])(me, regionX, regionY, i);
                }
              }
            }
          }
        }
        regionX++;
      }
      regionY++;
    }

    em->prevCamX = gStageCamera.x;
    em->prevCamY = gStageCamera.y;
    em->spawnAll = 0;
    gCurTask->main = CODE(Task_EntitiesManager);
  }
}

/** Task_EntitiesManager, 0x08008CEC to 0x080095B4: each frame, makes what the act places in the strips the camera has
 *  just come to, across and down, or everything around the screen again when the camera jumped or the manager asks. */
void Task_EntitiesManager(void) {
#ifndef MATCHING
  if (gStageFlags & 2) {
    TIME(0x08008CEC, 0x08008D06, 0x080095B5, IW);
    TIME(0x080095B4, 0x080095C2, BACK);
    return;
  }
#endif
  if (!(gStageFlags & 2)) {
    u32 i;
    u16 regionX, regionY;
    s16 across[4];
    s16 down[4];
    u32 perRow, rows;
    struct EntitiesManagerLists *em = TASK_DATA(gCurTask);
    u32 width, left, top, height;
    u32 *interactables;
    u32 *itemBoxes;
    u32 *enemies;

    // everything near the camera at once when asked, or when the camera has jumped more than a screen: the original
    // makes this call in one place, below, for these and for the check there
    if (em->spawnAll != 0 || ABS(gStageCamera.x - em->prevCamX) > 248 || ABS(gStageCamera.y - em->prevCamY) > 208) {
      goto spawn_all;
    }
#ifndef MATCHING
    TIME(0x08008CEC, 0x08008D02, 0x08008D09u, IW);
    TIME(0x08008D08, 0x08008D1A, 0x08008D1Du, IW, IW, IW);
    {
      s32 dx = gStageCamera.x - em->prevCamX;
      s32 dy = gStageCamera.y - em->prevCamY;
      if (dx < 0) {
        TIME(0x08008D1C, 0x08008D2E, 0x08008D45u, IW, IW);
        TIME(0x08008D44, 0x08008D48, 0x08008D4Bu);
      } else {
        TIME(0x08008D1C, 0x08008D34, 0x08008D4Bu, IW, IW);
      }
      if (dy < 0) {
        TIME(0x08008D4A, 0x08008D58, 0x08008D61u, IW, IW);
        TIME(0x08008D60, 0x08008D64, 0x08008D67u);
      } else {
        TIME(0x08008D4A, 0x08008D5E, 0x08008D67u, IW, IW);
      }
    }
#endif

    interactables = em->interactables;
    if (gGameMode != 6) {
      enemies = em->enemies->offsets;
      itemBoxes = em->items->offsets;
      TIME(0x08008D66, 0x08008D80, 0x08008D83u, IW, IW, IW, IW);
    }
#ifndef MATCHING
    else {
      TIME(0x08008D66, 0x08008D72, 0x08008D83u, IW, IW);
    }
#endif

    interactables++;
    perRow = (u16)*interactables++;
    rows = (u16)*interactables++;

    // the strip the camera came to across, as tall as the screen and 128 pixels more each way
    if (gStageCamera.x > em->prevCamX) {
      across[0] = em->prevCamX + (240 + 128);
      across[2] = gStageCamera.x + (240 + 128);
      TIME(0x08008D82, 0x08008DAA, 0x08008DADu, EW, EW, IW, IW, IW, IW);
      TIME(0x08008DAC, 0x08008DBC, 0x08008DD3u, IW);
      TIME(0x08008DD2, 0x08008DDA, 0x08008DE3u, IW, IW);
    } else {
      across[0] = gStageCamera.x - 128;
      across[2] = em->prevCamX - 128;
      TIME(0x08008D82, 0x08008DAA, 0x08008DC5u, EW, EW, IW, IW, IW, IW);
      TIME(0x08008DC4, 0x08008DDA, 0x08008DE3u, IW, IW, IW, IW);
    }

    if (em->spawnAll != 0) {
    spawn_all:
      SpawnMapEntities();
      return;
    }

    across[1] = gStageCamera.y - 128;
    across[3] = gStageCamera.y + (160 + 128);

    // and the strip it came to down, as wide as the screen and 128 pixels more each way
    if (gStageCamera.y > em->prevCamY) {
      down[1] = em->prevCamY + (160 + 128);
      down[3] = gStageCamera.y + (160 + 128);
      TIME(0x08008DE2, 0x08008E08, 0x08008E0Bu, IW, IW, IW, IW, IW);
      TIME(0x08008E0A, 0x08008E14, 0x08008E23u, IW, IW);
    } else {
      down[1] = gStageCamera.y - 128;
      down[3] = em->prevCamY - 128;
      TIME(0x08008DE2, 0x08008E08, 0x08008E17u, IW, IW, IW, IW, IW);
      TIME(0x08008E16, 0x08008E20, 0x08008E23u, IW, IW, IW);
    }

    down[0] = gStageCamera.x - 128;
    down[2] = gStageCamera.x + (240 + 128);
    TIME(0x08008E22, 0x08008E36, 0x08008E39u, IW, IW, IW);

#ifndef MATCHING
#define EM_CLAMP_LOW(v, a, b, c)                                     \
  do {                                                               \
    if ((v) < 0) {                                                   \
      TIME((a), (b), (c), IW);                                       \
      TIME((b) + 2, (c) - 1, (c) + 1, IW);                           \
    } else {                                                         \
      TIME((a), (b), (c) + 1, IW);                                   \
    }                                                                \
  } while (0)
#define EM_CLAMP_HI(v, lim, a, b, c)                                 \
  do {                                                               \
    if ((u32)(v) >= (lim)) {                                         \
      TIME((a), (b), (b) + 3, IW);                                   \
      TIME((b) + 2, (c) - 1, (c) + 1, IW);                           \
    } else {                                                         \
      TIME((a), (b), (c) + 1, IW);                                   \
    }                                                                \
  } while (0)
    EM_CLAMP_LOW(across[0], 0x08008E38, 0x08008E40, 0x08008E45u);
    EM_CLAMP_LOW(across[1], 0x08008E46, 0x08008E4E, 0x08008E53u);
    EM_CLAMP_LOW(across[2], 0x08008E54, 0x08008E5C, 0x08008E61u);
    EM_CLAMP_LOW(across[3], 0x08008E62, 0x08008E6A, 0x08008E6Fu);
    width = MAP_POS(0, perRow);
    height = MAP_POS(0, rows);
    EM_CLAMP_HI(across[0], width, 0x08008E70, 0x08008E7C, 0x08008E83u);
    EM_CLAMP_HI(across[1], height, 0x08008E84, 0x08008E90, 0x08008E97u);
    EM_CLAMP_HI(across[2], width, 0x08008E98, 0x08008EA0, 0x08008EA7u);
    EM_CLAMP_HI(across[3], height, 0x08008EA8, 0x08008EB0, 0x08008EB7u);
    EM_CLAMP_LOW(down[0], 0x08008EB8, 0x08008EC0, 0x08008EC3u);
    EM_CLAMP_LOW(down[1], 0x08008EC4, 0x08008ECC, 0x08008ECFu);
    EM_CLAMP_LOW(down[2], 0x08008ED0, 0x08008ED6, 0x08008EDBu);
    EM_CLAMP_LOW(down[3], 0x08008EDC, 0x08008EE2, 0x08008EE7u);
    EM_CLAMP_HI(down[0], width, 0x08008EE8, 0x08008EEE, 0x08008EF3u);
    EM_CLAMP_HI(down[1], height, 0x08008EF4, 0x08008EFA, 0x08008EFFu);
    EM_CLAMP_HI(down[2], width, 0x08008F00, 0x08008F06, 0x08008F0Bu);
    EM_CLAMP_HI(down[3], height, 0x08008F0C, 0x08008F12, 0x08008F17u);
#undef EM_CLAMP_LOW
#undef EM_CLAMP_HI
#endif

    if (across[0] < 0) across[0] = 0;
    if (across[1] < 0) across[1] = 0;
    if (across[2] < 0) across[2] = 0;
    if (across[3] < 0) across[3] = 0;

    // the map's width and height, and the strip's left and top, each read once, as the original keeps them
    left = across[0];
    width = MAP_POS(0, perRow);
    if (left >= width) across[0] = width - 1;

    top = across[1];
    height = MAP_POS(0, rows);
    if (top >= height) across[1] = height - 1;

    if ((u32)across[2] >= width) across[2] = width - 1;
    if ((u32)across[3] >= height) across[3] = height - 1;

    if (down[0] < 0) down[0] = 0;
    if (down[1] < 0) down[1] = 0;
    if (down[2] < 0) down[2] = 0;
    if (down[3] < 0) down[3] = 0;

    if ((u32)down[0] >= width) down[0] = width - 1;
    if ((u32)down[1] >= height) down[1] = height - 1;
    if ((u32)down[2] >= width) down[2] = width - 1;
    if ((u32)down[3] >= height) down[3] = height - 1;

    if (gStageCamera.x != em->prevCamX && across[0] != across[2] && across[1] != across[3]) {
      TIME(0x08008F18, 0x08008F24, 0x08008F29u, IW, IW);
      TIME(0x08008F28, 0x08008F36, 0x08008F3Bu, IW, IW);
      TIME(0x08008F3A, 0x08008F4A, 0x08008F4Fu, IW, IW);
      regionY = across[1] >> 8;
      TIME(0x08008F4E, 0x08008F60, MAP_POS(0, regionY) < across[3] ? 0x08008F65u : 0x08008F63u, IW);
#ifndef MATCHING
      if (!(MAP_POS(0, regionY) < across[3])) TIME(0x08008F62, 0x08008F62, 0x0800926Du);
#endif
      while (MAP_POS(0, regionY) < across[3] && regionY < rows) {
#ifndef MATCHING
        if (regionY == (across[1] >> 8))
          TIME(0x08008F64, 0x08008F68, 0x08008F6Du);
#endif
        regionX = across[0] >> 8;
        TIME(0x08008F6C, 0x08008F8A, MAP_POS(0, regionX) < across[2] ? 0x08008F8Fu : 0x08009251u, IW, IW);
        while (MAP_POS(0, regionX) < across[2] && regionX < perRow) {
#ifndef MATCHING
          if (regionX == (across[0] >> 8)) {
            TIME(0x08008F8E, 0x08008F92, 0x08008F97u);
            TIME(0x08008F96, 0x08008F96, 0x08008F99u);
          }
#endif
          if (gGameMode != 6) {
            TIME(0x08008F98, 0x08008F9E, 0x08008FA3u, IW);
            i = REGION_START(interactables, perRow, regionX, regionY);
            TIME(0x08008FA2, 0x08008FC2, i != 0 ? 0x08008FC5u : 0x0800904Bu, regionY, EW);
            if (i != 0) {
              struct MapEntity *me = (void *)((u8 *)interactables + (i - 8));
              TIME(0x08008FC4, 0x08008FCC, 0x0800903Du);
              for (i = 0; (s8)me->x != -1; me++, i++) {
                TIME(0x0800903C, 0x08009048, 0x08008FD5u, EW, EW);
                if ((s8)me->x >= -2) {
                  s16 x = MAP_POS(me->x, regionX);
                  s16 y = MAP_POS(me->y, regionY);
                  if (x >= across[0] && x <= across[2] && y >= across[1] && y <= across[3]) {
                    TIME(0x08008FD4, 0x08009032, 0x08009039u, EW, EW, IW, IW, IW, IW, EW, ROM);
                    CALL(gUnknown_080B806C[me->index])(me, regionX, regionY, i);
                  }
#ifndef MATCHING
                  else if (x < across[0]) {
                    TIME(0x08008FD4, 0x08009002, 0x08009039u, EW, EW, IW);
                  } else if (x > across[2]) {
                    TIME(0x08008FD4, 0x0800900A, 0x08009039u, EW, EW, IW, IW);
                  } else if (y < across[1]) {
                    TIME(0x08008FD4, 0x08009016, 0x08009039u, EW, EW, IW, IW, IW);
                  } else {
                    TIME(0x08008FD4, 0x0800901E, 0x08009039u, EW, EW, IW, IW, IW, IW);
                  }
                } else {
                  TIME(0x08008FD4, 0x08008FDE, 0x08009039u);
                }
#else
                }
#endif
                TIME(0x08009038, 0x0800903A, 0x0800903Du);
              }
              TIME(0x0800903C, 0x08009048, 0x0800904Bu, EW, EW);
            }

            i = REGION_START(itemBoxes, perRow, regionX, regionY);
            TIME(0x0800904A, 0x0800905A, i != 0 ? 0x0800905Du : 0x080090DFu, EW);
            if (i != 0) {
              struct MapEntityItemBox *me = (void *)((u8 *)itemBoxes + (i - 8));
              TIME(0x0800905C, 0x08009062, 0x08009065u);
              for (i = 0; (s8)me->x != -1; me++, i++) {
#ifndef MATCHING
                if (i == 0) TIME(0x08009064, 0x08009074, 0x08009077u, EW, EW);
                else TIME(0x080090D0, 0x080090DC, 0x08009077u, EW, EW);
#endif
                if ((s8)me->x >= -2) {
                  s16 x = MAP_POS(me->x, regionX);
                  s16 y = MAP_POS(me->y, regionY);
                  if (x >= across[0] && x <= across[2] && y >= across[1] && y <= across[3]) {
                    TIME(0x08009076, 0x080090C6, 0x080090CDu, EW, EW, IW, IW, IW, IW);
                    CreateEntity_ItemBox((void *)me, regionX, regionY, i);
                  }
#ifndef MATCHING
                  else if (x < across[0]) {
                    TIME(0x08009076, 0x080090A0, 0x080090CDu, EW, EW, IW);
                  } else if (x > across[2]) {
                    TIME(0x08009076, 0x080090A8, 0x080090CDu, EW, EW, IW, IW);
                  } else if (y < across[1]) {
                    TIME(0x08009076, 0x080090B4, 0x080090CDu, EW, EW, IW, IW, IW);
                  } else {
                    TIME(0x08009076, 0x080090BC, 0x080090CDu, EW, EW, IW, IW, IW, IW);
                  }
                } else {
                  TIME(0x08009076, 0x0800907C, 0x080090CDu);
                }
#else
                }
#endif
                TIME(0x080090CC, 0x080090CE, 0x080090D1u);
              }
#ifndef MATCHING
              if (i == 0) TIME(0x08009064, 0x08009070, 0x080090DFu, EW, EW);
              else TIME(0x080090D0, 0x080090DC, 0x080090DFu, EW, EW);
#endif
            }

            i = REGION_START(enemies, perRow, regionX, regionY);
            TIME(0x080090DE, 0x080090EE, i != 0 ? 0x080090F3u : 0x080090F1u, EW);
#ifndef MATCHING
            if (i == 0) TIME(0x080090F0, 0x080090F0, 0x08009237u);
#endif
            if (i != 0) {
              struct MapEntity *me = (void *)((u8 *)enemies + (i - 8));
              TIME(0x080090F2, 0x080090F8, 0x080090FBu);
              for (i = 0; (s8)me->x != -1; me++, i++) {
#ifndef MATCHING
                if (i == 0) {
                  TIME(0x080090FA, 0x08009106, 0x0800910Bu, EW, EW);
                  TIME(0x0800910A, 0x0800910E, 0x08009111u);
                }
                else TIME(0x08009174, 0x08009180, 0x08009111u, EW, EW);
#endif
                if ((s8)me->x >= -2) {
                  s16 x = MAP_POS(me->x, regionX);
                  s16 y = MAP_POS(me->y, regionY);
                  if (x >= across[0] && x <= across[2] && y >= across[1] && y <= across[3]) {
#ifndef MATCHING
                    {
                      // a create function timed by its own runs is called through the veneer at 0x08099854; the
                      // rest aren't timed yet
                      void CreateEntity_Drisame(struct MapEntity *, u16, u16, u8);
                      if (gUnknown_080B823C[me->index] == CODE(CreateEntity_Drisame)) {
                        TIME(0x08009110, 0x0800916E, 0x08099855u, EW, EW, IW, IW, IW, IW, EW, ROM);
                        TIME(0x08099854, 0x08099854, 0x080727D9u);
                      } else {
                        TIME(0x08009110, 0x0800916A, 0x08009171u, EW, EW, IW, IW, IW, IW, EW, ROM);
                      }
                    }
#endif
                    CALL(gUnknown_080B823C[me->index])(me, regionX, regionY, i);
                  }
#ifndef MATCHING
                  else if (x < across[0]) {
                    TIME(0x08009110, 0x0800913A, 0x08009171u, EW, EW, IW);
                  } else if (x > across[2]) {
                    TIME(0x08009110, 0x08009142, 0x08009171u, EW, EW, IW, IW);
                  } else if (y < across[1]) {
                    TIME(0x08009110, 0x0800914E, 0x08009171u, EW, EW, IW, IW, IW);
                  } else {
                    TIME(0x08009110, 0x08009156, 0x08009171u, EW, EW, IW, IW, IW, IW);
                  }
                } else {
                  TIME(0x08009110, 0x08009116, 0x08009171u);
                }
#else
                }
#endif
                TIME(0x08009170, 0x08009172, 0x08009175u);
              }
#ifndef MATCHING
              if (i == 0) TIME(0x080090FA, 0x08009108, 0x08009237u, EW, EW);
              else TIME(0x08009174, 0x08009182, 0x08009237u, EW, EW);
#endif
            }
          } else {
            i = REGION_START(interactables, perRow, regionX, regionY);
            if (i != 0) {
              struct MapEntity *me = (void *)((u8 *)interactables + (i - 8));
              for (i = 0; (s8)me->x != -1; me++, i++) {
                if ((s8)me->x >= -2) {
                  s16 x = MAP_POS(me->x, regionX);
                  s16 y = MAP_POS(me->y, regionY);
                  if (x >= across[0] && x <= across[2] && y >= across[1] && y <= across[3]) {
                    CALL(gUnknown_080B82C8[me->index])(me, regionX, regionY, i);
                  }
                }
              }
            }
          }
          regionX++;
#ifndef MATCHING
          TIME(0x08009236, 0x08009246, MAP_POS(0, regionX) < across[2] ? 0x08009249u : 0x08009251u, IW);
          if (MAP_POS(0, regionX) < across[2]) {
            TIME(0x08009248, 0x0800924C, regionX < perRow ? 0x0800924Fu : 0x08009251u);
            if (regionX < perRow)
              TIME(0x0800924E, 0x0800924E, 0x08008F99u);
          }
#endif
        }
        regionY++;
#ifndef MATCHING
        TIME(0x08009250, 0x08009262, MAP_POS(0, regionY) < across[3] ? 0x08009265u : 0x0800926Du, IW);
        if (MAP_POS(0, regionY) < across[3]) {
          TIME(0x08009264, 0x08009268, regionY < rows ? 0x0800926Bu : 0x0800926Du);
          if (regionY < rows) TIME(0x0800926A, 0x0800926A, 0x08008F6Du);
        }
#endif
      }
    }
#ifndef MATCHING
    else if (gStageCamera.x == em->prevCamX) {
      TIME(0x08008F18, 0x08008F26, 0x0800926Du, IW, IW);
    } else if (across[0] == across[2]) {
      TIME(0x08008F18, 0x08008F24, 0x08008F29u, IW, IW);
      TIME(0x08008F28, 0x08008F38, 0x0800926Du, IW, IW);
    } else {
      TIME(0x08008F18, 0x08008F24, 0x08008F29u, IW, IW);
      TIME(0x08008F28, 0x08008F36, 0x08008F3Bu, IW, IW);
      TIME(0x08008F3A, 0x08008F4C, 0x0800926Du, IW, IW);
    }
#endif

    if (gStageCamera.y != em->prevCamY && down[1] != down[3] && down[0] != down[2]) {
      TIME(0x0800926C, 0x0800927A, 0x0800927Fu, IW, IW);
      TIME(0x0800927E, 0x0800928E, 0x08009293u, IW, IW);
      TIME(0x08009292, 0x0800929C, 0x080092A1u, IW, IW);
      regionY = down[1] >> 8;
      TIME(0x080092A0, 0x080092B0, MAP_POS(0, regionY) < down[3] ? 0x080092B5u : 0x080095A9u, IW);
      // the region's top worked out in a block of its own, as the original's compiler kept it apart
      while (({ MAP_POS(0, regionY); }) < down[3] && regionY < rows) {
#ifndef MATCHING
        if (regionY == (down[1] >> 8))
          TIME(0x080092B4, 0x080092B8, 0x080092BDu);
#endif
        regionX = down[0] >> 8;
        TIME(0x080092BC, 0x080092D8, MAP_POS(0, regionX) < down[2] ? 0x080092DDu : 0x0800958Du, IW, IW);
        while (MAP_POS(0, regionX) < down[2] && regionX < perRow) {
#ifndef MATCHING
          if (regionX == (down[0] >> 8)) {
            TIME(0x080092DC, 0x080092E0, 0x080092E5u);
            TIME(0x080092E4, 0x080092EE, 0x080092F3u, IW);
          } else {
            TIME(0x080092E8, 0x080092EE, 0x080092F3u, IW);
          }
#endif
          if (gGameMode != 6) {
            i = REGION_START(interactables, perRow, regionX, regionY);
            TIME(0x080092F2, 0x08009310, i != 0 ? 0x08009313u : 0x0800939Du, regionY, EW);
            if (i != 0) {
              struct MapEntity *me = (void *)((u8 *)interactables + (i - 8));
              TIME(0x08009312, 0x0800931A, 0x08009393u);
              for (i = 0; (s8)me->x != -1; me++, i++) {
                TIME(0x08009392, 0x0800939A, 0x08009329u, EW, EW);
                if ((s8)me->x >= -2) {
                  s16 x = MAP_POS(me->x, regionX);
                  s16 y = MAP_POS(me->y, regionY);
                  if (x >= down[0] && x <= down[2] && y >= down[1] && y <= down[3]) {
                    TIME(0x08009328, 0x08009388, 0x0800938Fu, EW, EW, IW, IW, IW, IW, EW, ROM);
                    CALL(gUnknown_080B806C[me->index])(me, regionX, regionY, i);
                  }
#ifndef MATCHING
                  else if (x < down[0]) {
                    TIME(0x08009328, 0x08009358, 0x0800938Fu, EW, EW, IW);
                  } else if (x > down[2]) {
                    TIME(0x08009328, 0x08009360, 0x0800938Fu, EW, EW, IW, IW);
                  } else if (y < down[1]) {
                    TIME(0x08009328, 0x0800936C, 0x0800938Fu, EW, EW, IW, IW, IW);
                  } else {
                    TIME(0x08009328, 0x08009374, 0x0800938Fu, EW, EW, IW, IW, IW, IW);
                  }
                } else {
                  TIME(0x08009328, 0x08009332, 0x0800938Fu);
                }
#else
                }
#endif
                TIME(0x0800938E, 0x08009390, 0x08009393u);
              }
              TIME(0x08009392, 0x0800939A, 0x0800939Du, EW, EW);
            }

            i = REGION_START(itemBoxes, perRow, regionX, regionY);
            TIME(0x0800939C, 0x080093AC, i != 0 ? 0x080093AFu : 0x08009427u, EW);
            if (i != 0) {
              struct MapEntityItemBox *me = (void *)((u8 *)itemBoxes + (i - 8));
              TIME(0x080093AE, 0x080093B6, 0x0800941Du);
              for (i = 0; (s8)me->x != -1; me++, i++) {
                TIME(0x0800941C, 0x08009424, 0x080093BDu, EW, EW);
                if ((s8)me->x >= -2) {
                  s16 x = MAP_POS(me->x, regionX);
                  s16 y = MAP_POS(me->y, regionY);
                  if (x >= down[0] && x <= down[2] && y >= down[1] && y <= down[3]) {
                    TIME(0x080093BC, 0x08009412, 0x08009419u, EW, EW, IW, IW, IW, IW);
                    CreateEntity_ItemBox((void *)me, regionX, regionY, i);
                  }
#ifndef MATCHING
                  else if (x < down[0]) {
                    TIME(0x080093BC, 0x080093EC, 0x08009419u, EW, EW, IW);
                  } else if (x > down[2]) {
                    TIME(0x080093BC, 0x080093F4, 0x08009419u, EW, EW, IW, IW);
                  } else if (y < down[1]) {
                    TIME(0x080093BC, 0x08009400, 0x08009419u, EW, EW, IW, IW, IW);
                  } else {
                    TIME(0x080093BC, 0x08009408, 0x08009419u, EW, EW, IW, IW, IW, IW);
                  }
                } else {
                  TIME(0x080093BC, 0x080093C6, 0x08009419u);
                }
#else
                }
#endif
                TIME(0x08009418, 0x0800941A, 0x0800941Du);
              }
              TIME(0x0800941C, 0x08009424, 0x08009427u, EW, EW);
            }

            i = REGION_START(enemies, perRow, regionX, regionY);
            TIME(0x08009426, 0x08009436, i != 0 ? 0x0800943Bu : 0x08009439u, EW);
#ifndef MATCHING
            if (i == 0) TIME(0x08009438, 0x08009438, 0x08009571u);
#endif
            if (i != 0) {
              struct MapEntity *me = (void *)((u8 *)enemies + (i - 8));
              TIME(0x0800943A, 0x08009440, 0x08009443u);
              for (i = 0; (s8)me->x != -1; me++, i++) {
#ifndef MATCHING
                if (i == 0) {
                  TIME(0x08009442, 0x0800944A, 0x0800944Fu, EW, EW);
                  TIME(0x0800944E, 0x08009452, 0x08009455u);
                }
                else TIME(0x080094BA, 0x080094C2, 0x08009455u, EW, EW);
#endif
                if ((s8)me->x >= -2) {
                  s16 x = MAP_POS(me->x, regionX);
                  s16 y = MAP_POS(me->y, regionY);
                  if (x >= down[0] && x <= down[2] && y >= down[1] && y <= down[3]) {
#ifndef MATCHING
                    {
                      // a create function timed by its own runs is called through the veneer at 0x08099854; the
                      // rest aren't timed yet
                      void CreateEntity_Drisame(struct MapEntity *, u16, u16, u8);
                      if (gUnknown_080B823C[me->index] == CODE(CreateEntity_Drisame)) {
                        TIME(0x08009454, 0x080094B4, 0x08099855u, EW, EW, IW, IW, IW, IW, EW, ROM);
                        TIME(0x08099854, 0x08099854, 0x080727D9u);
                      } else {
                        TIME(0x08009454, 0x080094B0, 0x080094B7u, EW, EW, IW, IW, IW, IW, EW, ROM);
                      }
                    }
#endif
                    CALL(gUnknown_080B823C[me->index])(me, regionX, regionY, i);
                  }
#ifndef MATCHING
                  else if (x < down[0]) {
                    TIME(0x08009454, 0x08009480, 0x080094B7u, EW, EW, IW);
                  } else if (x > down[2]) {
                    TIME(0x08009454, 0x08009488, 0x080094B7u, EW, EW, IW, IW);
                  } else if (y < down[1]) {
                    TIME(0x08009454, 0x08009494, 0x080094B7u, EW, EW, IW, IW, IW);
                  } else {
                    TIME(0x08009454, 0x0800949C, 0x080094B7u, EW, EW, IW, IW, IW, IW);
                  }
                } else {
                  TIME(0x08009454, 0x0800945A, 0x080094B7u);
                }
#else
                }
#endif
                TIME(0x080094B6, 0x080094B8, 0x080094BBu);
              }
#ifndef MATCHING
              if (i == 0) TIME(0x08009442, 0x0800944C, 0x08009571u, EW, EW);
              else TIME(0x080094BA, 0x080094C4, 0x08009571u, EW, EW);
#endif
            }
          } else {
            i = REGION_START(interactables, perRow, regionX, regionY);
            if (i != 0) {
              struct MapEntity *me = (void *)((u8 *)interactables + (i - 8));
              for (i = 0; (s8)me->x != -1; me++, i++) {
                if ((s8)me->x >= -2) {
                  s16 x = MAP_POS(me->x, regionX);
                  s16 y = MAP_POS(me->y, regionY);
                  if (x >= down[0] && x <= down[2] && y >= down[1] && y <= down[3]) {
                    CALL(gUnknown_080B82C8[me->index])(me, regionX, regionY, i);
                  }
                }
              }
            }
          }
          regionX++;
#ifndef MATCHING
          TIME(0x08009570, 0x08009582, MAP_POS(0, regionX) < down[2] ? 0x08009585u : 0x0800958Du, IW);
          if (MAP_POS(0, regionX) < down[2]) {
            TIME(0x08009584, 0x08009588, regionX < perRow ? 0x0800958Bu : 0x0800958Du);
            if (regionX < perRow)
              TIME(0x0800958A, 0x0800958A, 0x080092E9u);
          }
#endif
        }
        regionY++;
#ifndef MATCHING
        TIME(0x0800958C, 0x0800959E, MAP_POS(0, regionY) < down[3] ? 0x080095A1u : 0x080095A9u, IW);
        if (MAP_POS(0, regionY) < down[3] && regionY < rows)
          TIME(0x080095A0, 0x080095A6, 0x080092BDu);
#endif
      }
    }
#ifndef MATCHING
    else if (gStageCamera.y == em->prevCamY) {
      TIME(0x0800926C, 0x0800927C, 0x080095A9u, IW, IW);
    } else if (down[1] == down[3]) {
      TIME(0x0800926C, 0x0800927A, 0x0800927Fu, IW, IW);
      TIME(0x0800927E, 0x08009290, 0x080095A9u, IW, IW);
    } else {
      TIME(0x0800926C, 0x0800927A, 0x0800927Fu, IW, IW);
      TIME(0x0800927E, 0x0800928E, 0x08009293u, IW, IW);
      TIME(0x08009292, 0x0800929E, 0x080095A9u, IW, IW);
    }
#endif

    em->prevCamX = gStageCamera.x;
    em->prevCamY = gStageCamera.y;
    TIME(0x080095A8, 0x080095C2, BACK, IW, IW, IW, IW);
  }
}
