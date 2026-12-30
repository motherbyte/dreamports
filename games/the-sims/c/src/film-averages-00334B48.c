// Twins of ten functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from
// 0x00334B48 to 0x00335420: the film library's functions that average rows of a picture, in the console's 128-bit
// instructions, which the kit has a word for each of (kit/ps2/c/mmi.h). Each is named by its address in the comment
// above it. Some average into the rows already there, and three of those round up only a sum above 0.

#include "mmi.h"

/** how rows of a picture are averaged: where the answers go, how far along the rows are shifted, how many rows are
 *  in the first pass and in the one after it, how far apart rows are, and where the two halves of each row are read */
typedef struct {
  uint32_t to;
  uint32_t across;
  int rows;
  uint32_t rows_after;
  uint32_t apart;
  uint32_t from;
  uint32_t from_next;
} averaging;

// a load or a store of sixteen bytes leaves out the last four bits of where it is
#define QUAD(place) (*(ee_quad *)(uintptr_t)((place) & ~15u))
#define EIGHT(place) (*(const uint64_t *)(uintptr_t)(place))
#define NOTHING ((ee_quad){ .d = { 0, 0 } })
#define BOTH(from, next) ((ee_quad){ .d = { EIGHT(from), EIGHT(next) } })
#define ONE ee_psrlh(ee_pnor(NOTHING, NOTHING), 15)
#define TWO ee_psllh(ee_psrlh(ee_pnor(NOTHING, NOTHING), 15), 1)
// a signed halfword sum divided by two, adding one only where it is positive
#define HALVED(sum) do { \
  ee_quad halved_bias = ee_psrlh(ee_pcgth(sum, NOTHING), 15); \
  (sum) = ee_psrlh(ee_paddh(sum, halved_bias), 1); \
} while (0)

/** 0x00334B48: sixteen bytes of each row, made halfwords in two quads, averaged with the row after, rounded up */
void blend_rows_00334B48(const volatile averaging *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart, to = how->to;
  uint32_t across = how->across;
  int rows = how->rows;
  const ee_quad one = ONE;
  uint32_t first = 0xFFFFFFFFu, more;
  ee_mtsab(across, 0);
  ee_quad row = ee_qfsrv(QUAD(next), QUAD(from));
  ee_quad low = ee_pextlb(NOTHING, row), high = ee_pextub(NOTHING, row);
  do {
    if (rows != 0) do {
      from += apart;
      next += apart;
      row = ee_qfsrv(QUAD(next), QUAD(from));
      ee_quad next_low = ee_pextlb(NOTHING, row), next_high = ee_pextub(NOTHING, row);
      rows--;
      ee_quad out_low = ee_psrlh(ee_paddh(ee_paddh(low, next_low), one), 1);
      ee_quad out_high = ee_psrlh(ee_paddh(ee_paddh(high, next_high), one), 1);
      low = next_low;
      high = next_high;
      QUAD(to) = out_low;
      QUAD(to + 16) = out_high;
      to += apart * 2;
    } while (rows > 0);
    from += 128;
    next += 128;
    rows = (int)how->rows_after;
    more = first & (uint32_t)rows;
    first = 0;
  } while (more);
}

/** 0x00334C00: eight bytes of each row, made halfwords, averaged with the row before, rounded up, and the same again
 *  64 bytes on, with its answers 128 bytes on */
void blend_halves_00334C00(const volatile averaging *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart, to = how->to;
  uint32_t across = how->across;
  const ee_quad one = ONE;
  int again = 1;
  ee_mtsab(across, 0);
  for (;;) {
    uint32_t first = 0xFFFFu, more;
    int rows = how->rows;
    ee_quad both = BOTH(from, next);
    ee_quad prev = ee_pextlb(NOTHING, ee_qfsrv(both, both));
    do {
      if (rows != 0) do {
        from += apart;
        next += apart;
        both = BOTH(from, next);
        ee_quad cur = ee_pextlb(NOTHING, ee_qfsrv(both, both));
        rows--;
        ee_quad sum = ee_paddh(cur, prev);
        prev = cur;
        QUAD(to) = ee_psrlh(ee_paddh(sum, one), 1);
        to += apart * 2;
      } while (rows > 0);
      from += 320;
      next += 320;
      rows = (int)how->rows_after;
      more = first & (uint32_t)rows;
      first = 0;
    } while (more);
    from = how->from + 64;
    next = how->from_next + 64;
    to = how->to + 128;
    if (!again) break;
    again = 0;
  }
}

/** 0x00334CD0: sixteen bytes of each row, made halfwords in two quads, each averaged with the byte after it, rounded
 *  up */
void mix_halves_00334CD0(const volatile averaging *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart, to = how->to;
  uint32_t across = how->across;
  int rows = how->rows;
  const ee_quad one = ONE;
  uint32_t first = 0xFFFFFFFFu, more;
  do {
    do {
      ee_quad left = QUAD(from), right = QUAD(next);
      ee_mtsab(across, 0);
      ee_quad there = ee_qfsrv(right, left), back = ee_qfsrv(left, right);
      ee_quad low = ee_pextlb(NOTHING, there), high = ee_pextub(NOTHING, there);
      rows--;
      ee_mtsab(1, 0);
      back = ee_qfsrv(back, there);
      ee_quad more_low = ee_pextlb(NOTHING, back), more_high = ee_pextub(NOTHING, back);
      ee_quad out_low = ee_psrlh(ee_paddh(ee_paddh(low, more_low), one), 1);
      ee_quad out_high = ee_psrlh(ee_paddh(ee_paddh(high, more_high), one), 1);
      QUAD(to) = out_low;
      QUAD(to + 16) = out_high;
      from += apart;
      next += apart;
      to += apart * 2;
    } while (rows > 0);
    from += 128;
    next += 128;
    rows = (int)how->rows_after;
    more = first & (uint32_t)rows;
    first = 0;
  } while (more);
}

/** 0x00334D80: eight bytes of each row, made halfwords, each averaged with the byte after it, rounded up, and the
 *  same again 64 bytes on, with its answers 128 bytes on */
void blend_eights_00334D80(const volatile averaging *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart, to = how->to;
  uint32_t across = how->across;
  const ee_quad one = ONE;
  int again = 1;
  for (;;) {
    uint32_t first = 0xFFFFFFFFu, more;
    int rows = how->rows;
    do {
      do {
        ee_quad both = BOTH(from, next);
        ee_mtsab(across, 0);
        both = ee_qfsrv(both, both);
        ee_quad low = ee_pextlb(NOTHING, both);
        rows--;
        from += apart;
        next += apart;
        ee_mtsab(1, 0);
        ee_quad high = ee_pextlb(NOTHING, ee_qfsrv(NOTHING, both));
        ee_quad sum = ee_paddh(low, high);
        QUAD(to) = ee_psrlh(ee_paddh(sum, one), 1);
        to += apart * 2;
      } while (rows > 0);
      from += 320;
      next += 320;
      rows = (int)how->rows_after;
      more = first & (uint32_t)rows;
      first = 0;
    } while (more);
    from = how->from + 64;
    next = how->from_next + 64;
    to = how->to + 128;
    if (!again) break;
    again = 0;
  }
}

/** 0x00334E38: sixteen bytes of each row, made halfwords in two quads, each averaged with the byte after it and the
 *  same two of the row before: the four summed, two added, and divided by four */
void blend_fours_00334E38(const volatile averaging *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart, to = how->to;
  uint32_t across = how->across;
  int rows = how->rows;
  const ee_quad two = TWO;
  uint32_t first = 0xFFFFFFFFu, more;
  ee_mtsab(across, 0);
  ee_quad row = ee_qfsrv(QUAD(next), QUAD(from)), turned = ee_qfsrv(QUAD(from), QUAD(next));
  ee_quad low = ee_pextlb(NOTHING, row), high = ee_pextub(NOTHING, row);
  ee_mtsab(1, 0);
  turned = ee_qfsrv(turned, row);
  low = ee_paddh(low, ee_pextlb(NOTHING, turned));
  high = ee_paddh(high, ee_pextub(NOTHING, turned));
  do {
    if (rows != 0) do {
      from += apart;
      next += apart;
      ee_quad left = QUAD(from), right = QUAD(next);
      ee_mtsab(across, 0);
      row = ee_qfsrv(right, left);
      turned = ee_qfsrv(left, right);
      ee_quad lowest = ee_pextlb(NOTHING, row), highest = ee_pextub(NOTHING, row);
      rows--;
      ee_mtsab(1, 0);
      turned = ee_qfsrv(turned, row);
      lowest = ee_paddh(lowest, ee_pextlb(NOTHING, turned));
      highest = ee_paddh(highest, ee_pextub(NOTHING, turned));
      ee_quad out_low = ee_psrlh(ee_paddh(ee_paddh(low, lowest), two), 2);
      ee_quad out_high = ee_psrlh(ee_paddh(ee_paddh(high, highest), two), 2);
      low = lowest;
      high = highest;
      QUAD(to) = out_low;
      QUAD(to + 16) = out_high;
      to += apart * 2;
    } while (rows > 0);
    from += 128;
    next += 128;
    rows = (int)how->rows_after;
    more = first & (uint32_t)rows;
    first = 0;
  } while (more);
}

/** 0x00334F30: eight bytes of each row, made halfwords, each averaged with the byte after it and the same two of the
 *  row before: the four summed, two added, and divided by four, and the same again 64 bytes on, with its answers 128
 *  bytes on */
void blend_pairs_00334F30(const volatile averaging *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart, to = how->to;
  uint32_t across = how->across;
  const ee_quad two = TWO;
  int again = 1;
  for (;;) {
    uint32_t first = 0xFFFFu, more;
    int rows = how->rows;
    ee_quad both = BOTH(from, next);
    ee_mtsab(across, 0);
    both = ee_qfsrv(both, both);
    ee_quad low = ee_pextlb(NOTHING, both);
    from += apart;
    ee_mtsab(1, 0);
    ee_quad high = ee_pextlb(NOTHING, ee_qfsrv(NOTHING, both));
    ee_quad prev = ee_paddh(low, high);
    do {
      if (rows != 0) do {
        next += apart;
        both = BOTH(from, next);
        ee_mtsab(across, 0);
        both = ee_qfsrv(both, both);
        low = ee_pextlb(NOTHING, both);
        rows--;
        from += apart;
        ee_mtsab(1, 0);
        high = ee_pextlb(NOTHING, ee_qfsrv(NOTHING, both));
        ee_quad cur = ee_paddh(low, high);
        ee_quad sum = ee_paddh(cur, prev);
        prev = cur;
        QUAD(to) = ee_psrlh(ee_paddh(sum, two), 2);
        to += apart * 2;
      } while (rows > 0);
      from += 320;
      next += 320;
      rows = (int)how->rows_after;
      more = first & (uint32_t)rows;
      first = 0;
    } while (more);
    from = how->from + 64;
    next = how->from_next + 64;
    to = how->to + 128;
    if (!again) break;
    again = 0;
  }
}

/** 0x00335030: sixteen bytes of each row, made halfwords in two quads, averaged with the quads already where the
 *  answers go, rounded up */
void add_rows_00335030(const volatile averaging *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart, to = how->to;
  uint32_t across = how->across;
  int rows = how->rows;
  uint32_t first = 0xFFFFFFFFu, more;
  const ee_quad one = ONE;
  ee_mtsab(across, 0);
  do {
    do {
      ee_quad row = ee_qfsrv(QUAD(next), QUAD(from));
      ee_quad low = ee_pextlb(NOTHING, row), high = ee_pextub(NOTHING, row);
      ee_quad was_low = QUAD(to), was_high = QUAD(to + 16);
      ee_quad out_low = ee_psrlh(ee_paddh(ee_paddh(was_low, low), one), 1);
      ee_quad out_high = ee_psrlh(ee_paddh(ee_paddh(was_high, high), one), 1);
      QUAD(to) = out_low;
      QUAD(to + 16) = out_high;
      rows--;
      from += apart;
      next += apart;
      to += apart * 2;
    } while (rows > 0);
    from += 128;
    next += 128;
    rows = (int)how->rows_after;
    more = first & (uint32_t)rows;
    first = 0;
  } while (more);
}

/** 0x003350D0: eight bytes of each row, made halfwords, averaged with the quad already where the answer goes, rounded
 *  up, and the same again 64 bytes on, with its answers 128 bytes on */
void add_eights_003350D0(const volatile averaging *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart, to = how->to;
  uint32_t across = how->across;
  int again = 1;
  ee_mtsab(across, 0);
  for (;;) {
    uint32_t first = 0xFFFFFFFFu, more;
    int rows = how->rows;
    do {
      do {
        ee_quad both = BOTH(from, next);
        ee_quad low = ee_pextlb(NOTHING, ee_qfsrv(both, both));
        rows--;
        from += apart;
        next += apart;
        ee_quad sum = ee_paddh(low, QUAD(to));
        HALVED(sum);
        QUAD(to) = sum;
        to += apart * 2;
      } while (rows > 0);
      from += 320;
      next += 320;
      rows = (int)how->rows_after;
      more = first & (uint32_t)rows;
      first = 0;
    } while (more);
    from = how->from + 64;
    next = how->from_next + 64;
    to = how->to + 128;
    if (!again) break;
    again = 0;
  }
}

/** 0x00335260: eight bytes of each row, made halfwords and averaged with the row before, then with the quad already
 *  where the answer goes, both rounded up, and the same again 64 bytes on, with its answers 128 bytes on */
void add_halves_00335260(const volatile averaging *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart, to = how->to;
  uint32_t across = how->across;
  const ee_quad one = ONE;
  int again = 1;
  ee_mtsab(across, 0);
  for (;;) {
    uint32_t first = 0xFFFFu, more;
    int rows = how->rows;
    ee_quad both = BOTH(from, next);
    ee_quad prev = ee_pextlb(NOTHING, ee_qfsrv(both, both));
    do {
      if (rows != 0) do {
        from += apart;
        next += apart;
        both = BOTH(from, next);
        ee_quad cur = ee_pextlb(NOTHING, ee_qfsrv(both, both));
        rows--;
        ee_quad sum = ee_paddh(cur, prev);
        prev = cur;
        ee_quad avg = ee_psrlh(ee_paddh(sum, one), 1);
        ee_quad total = ee_paddh(avg, QUAD(to));
        HALVED(total);
        QUAD(to) = total;
        to += apart * 2;
      } while (rows > 0);
      from += 320;
      next += 320;
      rows = (int)how->rows_after;
      more = first & (uint32_t)rows;
      first = 0;
    } while (more);
    from = how->from + 64;
    next = how->from_next + 64;
    to = how->to + 128;
    if (!again) break;
    again = 0;
  }
}

/** 0x00335420: eight bytes of each row, made halfwords, each averaged with the byte after it, then with the quad
 *  already where the answer goes, both rounded up, and the same again 64 bytes on, with its answers 128 bytes on */
void add_pairs_00335420(const volatile averaging *how) {
  uint32_t from = how->from, next = how->from_next, apart = how->apart, to = how->to;
  uint32_t across = how->across;
  const ee_quad one = ONE;
  int again = 1;
  for (;;) {
    uint32_t first = 0xFFFFFFFFu, more;
    int rows = how->rows;
    do {
      do {
        ee_quad both = BOTH(from, next);
        ee_mtsab(across, 0);
        both = ee_qfsrv(both, both);
        ee_quad low = ee_pextlb(NOTHING, both);
        rows--;
        from += apart;
        next += apart;
        ee_mtsab(1, 0);
        ee_quad high = ee_pextlb(NOTHING, ee_qfsrv(NOTHING, both));
        ee_quad avg = ee_psrlh(ee_paddh(ee_paddh(low, high), one), 1);
        ee_quad total = ee_paddh(avg, QUAD(to));
        HALVED(total);
        QUAD(to) = total;
        to += apart * 2;
      } while (rows > 0);
      from += 320;
      next += 320;
      rows = (int)how->rows_after;
      more = first & (uint32_t)rows;
      first = 0;
    } while (more);
    from = how->from + 64;
    next = how->from_next + 64;
    to = how->to + 128;
    if (!again) break;
    again = 0;
  }
}
