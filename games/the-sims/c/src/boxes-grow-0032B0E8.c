// Twins of the functions of The Sims's boot program, SLUS_205.73, that grow a box to hold points, and the corners they
// end up with. Each is named by its address in the comment above it.

#include "ps2.h"

typedef unsigned int u32;

/** 0x0032B0E8: a box of two corners grown to hold count points of three floats each, one after another */
void grow_box_0032B0E8(float *box, const float *points, int count) {
  int i;
  if (count <= 0) return;
  for (i = 0; i < count; i++) {
    const float *point = points + i * 3;
    int j;
    for (j = 0; j < 3; j++) {
      float low = box[j], high = box[3 + j];
      box[j] = ee_c_lt(low, point[j]) ? low : point[j];
      box[3 + j] = ee_c_lt(point[j], high) ? high : point[j];
    }
  }
}

/** 0x0032B180: a box of two corners grown to hold count points of four floats each, the first three used */
void grow_box_16_0032B180(float *box, const float *points, int count) {
  int i;
  if (count <= 0) return;
  for (i = 0; i < count; i++) {
    const float *point = points + i * 4;
    float p[3];
    int j;
    p[0] = point[0];
    p[1] = point[1];
    p[2] = point[2];
    for (j = 0; j < 3; j++) {
      float low = box[j], high = box[3 + j];
      box[j] = ee_c_lt(low, p[j]) ? low : p[j];
      box[3 + j] = ee_c_lt(p[j], high) ? high : p[j];
    }
  }
}

/** 0x0032B238: a box of two corners grown to hold count points of three floats each moved by a matrix of four by four */
void grow_box_matrix_0032B238(float *box, const float *points, int count, const float *matrix) {
  int i;
  if (count <= 0) return;
  for (i = 0; i < count; i++) {
    const float *point = points + i * 3;
    float x = point[0], y = point[1], z = point[2];
    float p[3];
    int j;
    p[0] = ee_add(ee_add(ee_add(ee_mul(x, matrix[0]), ee_mul(y, matrix[4])), ee_mul(z, matrix[8])), matrix[12]);
    p[1] = ee_add(ee_add(ee_add(ee_mul(x, matrix[1]), ee_mul(y, matrix[5])), ee_mul(z, matrix[9])), matrix[13]);
    p[2] = ee_add(ee_add(ee_add(ee_mul(x, matrix[2]), ee_mul(y, matrix[6])), ee_mul(z, matrix[10])), matrix[14]);
    for (j = 0; j < 3; j++) {
      float low = box[j], high = box[3 + j];
      box[j] = ee_c_lt(low, p[j]) ? low : p[j];
      box[3 + j] = ee_c_lt(p[j], high) ? high : p[j];
    }
  }
}
