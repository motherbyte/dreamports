// Single-precision soft-float comparison helpers used by Cosmic Angel Zone's boss bridge culling check.
#include "softfloat_cmp.h"

struct kit_float_parts {
  unsigned int kind;
  unsigned int sign;
  int exp;
  unsigned int fraction;
};

enum {
  FP_SNAN = 0,
  FP_QUIET_NAN = 1,
  FP_ZERO = 2,
  FP_NUMBER = 3,
  FP_INFINITY = 4
};

void __unpack_f(const unsigned int *word, struct kit_float_parts *parts);

static __inline int fp_isnan(const struct kit_float_parts *p) {
  return (p->kind == FP_QUIET_NAN || p->kind == FP_SNAN);
}

static __inline int fp_isinf(const struct kit_float_parts *p) {
  return (p->kind == FP_INFINITY);
}

static __inline int fp_iszero(const struct kit_float_parts *p) {
  return (p->kind == FP_ZERO);
}

/** __fpcmp_parts_f, 0x0809AE1C: compares two unpacked single-precision floats, returning 1 for NaN, 0 when equal,
 *  -1 when a < b, and 1 when a > b (or b->sign - a->sign for infinities). */
int __fpcmp_parts_f(const struct kit_float_parts *a, const struct kit_float_parts *b) {
  if (fp_isnan(a) || fp_isnan(b)) {
    return 1;
  }
  if (fp_isinf(a) && fp_isinf(b)) {
    return (int)(b->sign - a->sign);
  }
  if (fp_isinf(a)) {
    return a->sign ? -1 : 1;
  }
  if (fp_isinf(b)) {
    return b->sign ? 1 : -1;
  }
  if (fp_iszero(a) && fp_iszero(b)) {
    return 0;
  }
  if (fp_iszero(a)) {
    return b->sign ? 1 : -1;
  }
  if (fp_iszero(b)) {
    return a->sign ? -1 : 1;
  }
  if (a->sign != b->sign) {
    return a->sign ? -1 : 1;
  }
  if (a->exp > b->exp) {
    return a->sign ? -1 : 1;
  }
  if (a->exp < b->exp) {
    return a->sign ? 1 : -1;
  }
  if (a->fraction > b->fraction) {
    return a->sign ? -1 : 1;
  }
  if (a->fraction < b->fraction) {
    return a->sign ? 1 : -1;
  }
  return 0;
}

/** __ltsf2, 0x0809B048: compares two packed single-precision floats, returning -1 if a < b, 0 if equal, and 1 if
 *  greater or unordered. */
int __ltsf2(unsigned int a, unsigned int b) {
  struct kit_float_parts aParts, bParts;

  __unpack_f(&a, &aParts);
  __unpack_f(&b, &bParts);
  if (fp_isnan(&aParts) || fp_isnan(&bParts)) {
    return 1;
  }
  return __fpcmp_parts_f(&aParts, &bParts);
}
