// Twins of functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002B1DD8 to
// 0x002B7C10 and that call no other: how a point falls on the screen's dots, a save's number and size, how the GS keeps
// colours and depths, and what the screen shows of them. Each is named by its address in the comment above it, with
// what it reaches where the console keeps it, as games/the-sims/c/proof/addresses/logos-depths-002B1DD8.json names it.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned long long u64;

/** how many sixteenths of a dot a step is, across and down */
typedef struct { float across, unknown[4], down; } scale;

/** the screen, with its size in dots, and how it keeps its colours and depths */
typedef struct { u32 before[5]; int across, down; u32 at_28[2]; int colours, depths; } screen;

/** a save, one of the eleven kept, as logos-saves-002B40F0.c lays it out */
typedef struct { int number; u32 size, size_in_1024s; u32 rest[247]; } save;

/** the saves, and what goes before them */
typedef struct { u32 before[6]; save saves[11]; } saves;

/** what the GS is told of a picture, its word for the depths at 32 */
typedef struct { u64 before[4]; u64 depths; } picture;

/** an object with such a picture, and where its depths are and how they're kept */
typedef struct { u32 before[272]; const picture *shown; u32 between[69]; int depths_at, depths_kept; } shower;

// the scale used when none is given, and the screen
extern const scale *scale_003D039C;
extern const screen *screen_003D041C;

// where the second vector unit's memory keeps the GS's word for the depths
#define DEPTHS_1100C68C (*(u32 *)0x1100C68C)

/** 0x002B1DD8: a point moved to the nearest dot, across, down or both, when either is asked for: by the scale given, by
 *  the one kept when none is, or by the screen's size when there's none kept */
void to_dots_002B1DD8(void *unused, float *point, int across, int down, const scale *by) {
  float wide, high, back_across, back_down;
  if (!across && !down) return;
  if (!by) by = scale_003D039C;
  wide = by ? by->across : ee_from_int(screen_003D041C->across * 16);
  high = by ? by->down : ee_from_int(screen_003D041C->down * 16);
  wide = ee_mul(wide, 0.0625f);
  high = ee_mul(high, 0.0625f);
  point[0] = ee_mul(point[0], wide);
  point[1] = ee_mul(point[1], high);
  back_across = ee_div(1.0f, wide);
  back_down = ee_div(1.0f, high);
  if (across) point[0] = ee_from_int(ee_to_int(ee_add(point[0], 0.5f)));
  if (down) point[1] = ee_from_int(ee_to_int(ee_add(point[1], 0.5f)));
  point[0] = ee_mul(point[0], back_across);
  point[1] = ee_mul(point[1], back_down);
}

/** 0x002B5B58: one save's number, its size, and that size in runs of 1,024, the last one counted whole */
void size_save_002B5B58(saves *object, int which, u32 size) {
  object->saves[which].number = which;
  object->saves[which].size = size;
  object->saves[which].size_in_1024s = (size + 1023) >> 10;
}

/** 0x002B6DA0: nearly the furthest depth the screen can keep, 95 in 100 of it, for depths of 16 bits, or of 24 when
 *  they have more, and 1 for any other way to keep them */
float furthest_002B6DA0(const screen *object) {
  switch (object->depths) {
    case 0: return 62258.25f;
    case -1:
    case 1: return 15938354.0f;
    case 2: return 15938354.0f;
  }
  return 1.0f;
}

/** 0x002B6E18: the GS's number for one way to keep depths, and how many bytes each takes */
void depths_kept_002B6E18(void *unused, int depths, int *number, int *bytes) {
  switch (depths) {
    case 0:
      *number = 50;
      *bytes = 2;
      break;
    case -1:
    case 1:
      *number = 49;
      *bytes = 4;
      break;
    case 2:
      *number = 48;
      *bytes = 4;
      break;
  }
}

/** 0x002B6E70: the GS's number for one way to keep colours, the screen's own for -1 and its depths for 3, and how many
 *  bytes each takes */
void colours_kept_002B6E70(const screen *object, int colours, int *number, int *bytes) {
  if (colours == -1) colours = object->colours;
  switch (colours) {
    case 0:
      if (object->depths == 1) *number = 10;
      else *number = 2;
      *bytes = 2;
      break;
    case 2:
      *number = 1;
      *bytes = 3;
      break;
    case -1:
    case 1:
      *number = 0;
      *bytes = 4;
      break;
    case 3:
      if (object->depths == 1) {
        *number = 49;
        *bytes = 4;
      } else {
        *number = 50;
        *bytes = 2;
      }
      break;
  }
}

/** 0x002B74E8: a picture shown, with where its depths are and how they're kept, both told to the second vector unit */
void show_002B74E8(shower *object, const picture *shown) {
  object->shown = shown;
  object->depths_at = (int)(shown->depths & 0x1FF);
  object->depths_kept = (int)(shown->depths >> 24 & 15);
  DEPTHS_1100C68C = object->depths_at | object->depths_kept << 24;
}

/** 0x002B7560: the screen's left, top, right and bottom, in sixteenths of a dot around the middle of the GS's 4,096 */
void edges_002B7560(const screen *object, float *edges) {
  edges[0] = ee_from_int(0x8000 - object->across * 8);
  edges[1] = ee_from_int(0x8000 - object->down * 8);
  edges[2] = ee_from_int(object->across * 8 + 0x8000);
  edges[3] = ee_from_int(object->down * 8 + 0x8000);
}

/** 0x002B7C10: the left, top, right and bottom of a part of a box, each as how far across or down the box it is, in the
 *  dots the GS has from where the box starts, with the right and the bottom a dot less */
void part_002B7C10(void *unused, float *to, const float *part, const float *box) {
  float left = box[0], top = box[1];
  float across = ee_sub(4096.0f, ee_mul(left, 0.125f)), down = ee_sub(4096.0f, ee_mul(top, 0.125f));
  float wide = ee_sub(box[2], left), high = ee_sub(box[3], top);
  to[0] = ee_div(ee_mul(ee_sub(part[0], left), across), wide);
  to[2] = ee_sub(ee_div(ee_mul(ee_sub(part[2], box[0]), across), wide), 1.0f);
  to[1] = ee_div(ee_mul(ee_sub(part[1], box[1]), down), high);
  to[3] = ee_sub(ee_div(ee_mul(ee_sub(part[3], box[1]), down), high), 1.0f);
}
