// Twins of the functions of The Sims's boot program, SLUS_205.73, that copy a movie's blocks sixteen bytes at a time:
// the library's own, written with the console's 128-bit instructions, which the kit has a word for each of
// (kit/ps2/c/mmi.h). Each is named by its address in the comment above it.

#include "mmi.h"

/** how a block is copied out of the pictures before (movie.c) */
typedef struct {
  ee_quad *to;
  uint32_t across;
  int rows;
  uint32_t rows_after;
  uint32_t apart;
  uint32_t from;
  uint32_t from_next;
} copying;

/** 0x00334A38: rows of sixteen dots of light, from two blocks beside each other, each byte made a halfword */
void light_rows_00334A38(const copying *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart;
  uint8_t *to = (uint8_t *)how->to;
  uint32_t first = 0xFFFFFFFFu, more;
  int rows = how->rows;
  const ee_quad none = { .d = { 0, 0 } };
  ee_mtsab(how->across, 0);
  do {
    do {
      ee_quad left = *(const ee_quad *)(uintptr_t)(from & ~15u), right = *(const ee_quad *)(uintptr_t)(next & ~15u);
      ee_quad row = ee_qfsrv(right, left);
      ee_quad *made = (ee_quad *)((uintptr_t)to & ~(uintptr_t)15);
      made[0] = ee_pextlb(none, row);
      made[1] = ee_pextub(none, row);
      from += apart;
      next += apart;
      to += apart * 2;
    } while (--rows > 0);
    from += 128;
    next += 128;
    rows = (int)how->rows_after;
    more = first & (uint32_t)rows;
    first = 0;
  } while (more);
}

/** 0x00334AB0: rows of eight dots of colour, one colour and then the other, from two blocks beside each other */
void colour_rows_00334AB0(const copying *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart;
  uint8_t *to = (uint8_t *)how->to;
  const ee_quad none = { .d = { 0, 0 } };
  int again = 1;
  ee_mtsab(how->across, 0);
  for (;;) {
    uint32_t first = 0xFFFFFFFFu, more;
    int rows = how->rows;
    do {
      do {
        ee_quad both = { .d = { *(const uint64_t *)(uintptr_t)from, *(const uint64_t *)(uintptr_t)next } };
        *(ee_quad *)((uintptr_t)to & ~(uintptr_t)15) = ee_pextlb(none, ee_qfsrv(both, both));
        rows--;
        from += apart;
        to += apart * 2;
        next += apart;
      } while (rows > 0);
      from += 320;
      next += 320;
      rows = (int)how->rows_after;
      more = first & (uint32_t)rows;
      first = 0;
    } while (more);
    from = how->from + 64;
    next = how->from_next + 64;
    to = (uint8_t *)how->to + 128;
    if (!again) break;
    again = 0;
  }
}
