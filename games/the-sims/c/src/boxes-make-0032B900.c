// Twins of the functions of The Sims's boot program, SLUS_205.73, that make a box around a point or a sphere. Each is
// named by its address in the comment above it.

#include "ps2.h"

typedef unsigned int u32;

/** 0x0032B900: a box around a point of three floats and a radius, and where its far corner is */
float *box_around_0032B900(float *box, const float *point, float radius) {
  float x = point[0], y = point[1], z = point[2];
  box[0] = ee_sub(x, radius);
  box[1] = ee_sub(y, radius);
  box[2] = ee_sub(z, radius);
  x = point[0];
  y = point[1];
  z = point[2];
  box[3] = ee_add(x, radius);
  box[4] = ee_add(y, radius);
  box[5] = ee_add(z, radius);
  return box + 3;
}

/** 0x0032B950: a box around a sphere of three floats and a radius at 12, and where its far corner is */
float *box_around_sphere_0032B950(float *box, const float *sphere) {
  float radius = sphere[3], x = sphere[0], y = sphere[1], z = sphere[2];
  box[0] = ee_sub(x, radius);
  box[1] = ee_sub(y, radius);
  box[2] = ee_sub(z, radius);
  radius = sphere[3];
  x = sphere[0];
  y = sphere[1];
  z = sphere[2];
  box[3] = ee_add(x, radius);
  box[4] = ee_add(y, radius);
  box[5] = ee_add(z, radius);
  return box + 3;
}
