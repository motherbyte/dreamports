// The twin of one function of The Sims's boot program, SLUS_205.73, that calls no other: it takes a point and a table of
// pairs of coordinates, and puts into the point the place on the table's segments nearest to it, as far as a distance
// the function measures. It's named by its address in the comment above it.
//
// A segment is two pairs in a row, and its nearest place to the point is found by taking the point's distance along the
// segment as a ratio of two products of floats, held between 0 and 1, then rounding the place on the segment to whole
// numbers with half a step added. The sums are the console's own (ps2.h), as the original's are its FPU's.

#include "ps2.h"

typedef unsigned int u32;

/** two whole numbers, where a place on the table is: its x and its y */
typedef struct { int x, y; } point;

/** the table: where its pairs start and where they end, as addresses */
typedef struct { u32 start, end; } points;

// an entry's place, 8 bytes each: the original works in bytes and shifts the count by three, which for addresses that
// can be far apart wraps as the console's own numbers do
#define AT(table, index) ((const point *)(uintptr_t)((table)->start + ((u32)(index) << 3)))

// the last pair a table's segments are looked at from, three before its end
#define LAST(table) ((u32)((int)((table)->end - (table)->start) >> 3) - 3)

// the console's 32-bit numbers wrap around without a sign
#define SUB(a, b) ((int)((u32)(a) - (u32)(b)))
#define SQUARE(a) ((u32)(a) * (u32)(a))

/** 0x001FF728: the place on the table nearest to the point at `out`, put there, for one pair or for as far as `which`
 *  says */
void nearest_001FF728(const points *object, point *out, int which) {
  int begin, stop, k;
  u32 most;
  point input = *out, best, near;
  float best_far, along;
  if (which < 0) {
    begin = 0;
    stop = (int)LAST(object);
  } else if (which == 0) {
    begin = 0;
    stop = 0;
  } else {
    stop = which - 1;
    begin = stop;
  }
  if (begin < 0) return;
  // read from the table again, as the original does
  most = LAST(object);
  if (most < (u32)begin) return;
  if (stop < 0) return;
  if (most < (u32)stop) return;
  best = *AT(object, begin);
  best_far = ee_from_int((int)(SQUARE(SUB(best.y, input.y)) + SQUARE(SUB(best.x, input.x))));
  for (k = begin; k <= stop; k++) {
    const point *c = AT(object, k), *d = AT(object, k + 1);
    float f1, f0, f3, f2, f4;
    int px, py;
    f1 = ee_from_int(SUB(c->x, d->x));
    f0 = ee_from_int(SUB(input.x, d->x));
    f3 = ee_from_int(SUB(c->y, d->y));
    f2 = ee_from_int(SUB(input.y, d->y));
    f0 = ee_mul(f0, f1);
    f4 = ee_mul(f3, f3);
    f2 = ee_mul(f2, f3);
    f1 = ee_mul(f1, f1);
    f2 = ee_add(f2, f0);
    f4 = ee_add(f4, f1);
    f4 = ee_div(f2, f4);
    if (ee_c_lt(f4, 0.0f)) f4 = 0.0f;
    else if (ee_c_lt(1.0f, f4)) f4 = 1.0f;
    f3 = ee_from_int(d->y);
    f0 = ee_mul(f4, ee_from_int(SUB(c->y, d->y)));
    f1 = ee_mul(f4, ee_from_int(SUB(c->x, d->x)));
    f3 = ee_add(f3, f0);
    f2 = ee_add(ee_from_int(d->x), f1);
    f3 = ee_add(f3, 0.5f);
    f2 = ee_add(f2, 0.5f);
    py = ee_to_int(f3);
    px = ee_to_int(f2);
    along = ee_from_int((int)(SQUARE(SUB(py, input.y)) + SQUARE(SUB(px, input.x))));
    if (ee_c_lt(along, best_far)) {
      near.x = px;
      near.y = py;
      best = near;
      best_far = along;
    }
  }
  *out = best;
}
