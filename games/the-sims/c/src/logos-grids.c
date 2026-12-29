// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that call no
// other: grids of four rows of four numbers, multiplied, copied, filled, moved and scaled. Each is named by its address
// in the comment above it.

#include "ps2.h"

typedef unsigned int u32;
typedef struct { float at[4][4]; } grid;

/** 0x00324198: two grids multiplied, the first one's rows by the second one's columns, into a third */
void multiply_00324198(grid *to, const grid *rows, const grid *columns) {
  int i, j;
  for (i = 0; i < 4; i++) {
    for (j = 0; j < 4; j++) {
      to->at[i][j] = ee_add(ee_add(ee_add(ee_mul(rows->at[i][0], columns->at[0][j]),
        ee_mul(rows->at[i][1], columns->at[1][j])), ee_mul(rows->at[i][2], columns->at[2][j])),
        ee_mul(rows->at[i][3], columns->at[3][j]));
    }
  }
}

/** 0x003243D0: a grid's sixteen numbers copied from another, and the grid given back */
u32 *copy_003243D0(u32 *to, const u32 *from) {
  u32 *at = to;
  int left = 16;
  do {
    *at++ = *from++;
  } while (--left);
  return to;
}

/** 0x00324400: a grid's sixteen numbers all set to one, and the grid given back */
float *fill_00324400(float *of, float value) {
  float *at = of;
  int left = 16;
  do {
    *at++ = value;
  } while (--left);
  return of;
}

/** 0x003246A0: a grid made the one that changes nothing, 1 from corner to corner and 0 elsewhere, and given back */
grid *plain_003246A0(grid *made) {
  int i, j;
  for (i = 0; i < 4; i++) {
    for (j = 0; j < 4; j++) {
      float *at = &made->at[i][j];
      if (j == i) *at = 1.0f;
      else *at = 0.0f;
    }
  }
  return made;
}

/** 0x00325380: three numbers added to a grid's last row, and the grid given back */
float *move_00325380(float *of, const float *by) {
  of[12] = ee_add(of[12], by[0]);
  of[13] = ee_add(of[13], by[1]);
  of[14] = ee_add(of[14], by[2]);
  return of;
}

/** 0x003254A0: a grid's first three columns, each times its own scale, and the grid given back */
float *scale_columns_003254A0(float *of, const float *scales) {
  of[0] = ee_mul(of[0], scales[0]);
  of[4] = ee_mul(of[4], scales[0]);
  of[8] = ee_mul(of[8], scales[0]);
  of[12] = ee_mul(of[12], scales[0]);
  of[1] = ee_mul(of[1], scales[1]);
  of[5] = ee_mul(of[5], scales[1]);
  of[9] = ee_mul(of[9], scales[1]);
  of[13] = ee_mul(of[13], scales[1]);
  of[2] = ee_mul(of[2], scales[2]);
  of[6] = ee_mul(of[6], scales[2]);
  of[10] = ee_mul(of[10], scales[2]);
  of[14] = ee_mul(of[14], scales[2]);
  return of;
}
