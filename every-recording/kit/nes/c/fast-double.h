/* Bit-exact finite IEEE double helpers for the PSP, where double arithmetic is in libgcc. */
#ifndef DP_FAST_DOUBLE_H
#define DP_FAST_DOUBLE_H
#include <stdint.h>

#define FD_SIGN 0x8000000000000000ULL
#define FD_FRAC 0x000FFFFFFFFFFFFFULL

static inline uint64_t fd_bits(double d) { uint64_t u; __builtin_memcpy(&u, &d, 8); return u; }
static inline double fd_dbl(uint64_t u) { double d; __builtin_memcpy(&d, &u, 8); return d; }
static inline uint64_t fd_sig(uint64_t u) { return (u & FD_FRAC) | (1ULL << 52); }
static inline int fd_clz(uint64_t v) { return __builtin_clzll(v); }

static double fd_add_raw(double a, double b, int sub) {
  uint64_t ua = fd_bits(a), ub = fd_bits(b);
  if (sub) ub ^= FD_SIGN;
  uint64_t ea = (ua >> 52) & 0x7FFULL, eb = (ub >> 52) & 0x7FFULL;
  uint64_t fa = ua & FD_FRAC, fb = ub & FD_FRAC;
  if (ea == 0x7FFULL || eb == 0x7FFULL || (ea == 0 && fa) || (eb == 0 && fb))
    return sub ? a - b : a + b;
  int sa = (int)(ua >> 63), sb = (int)(ub >> 63);
  if (ea == 0 && eb == 0) return fd_dbl((sa && sb) ? FD_SIGN : 0);
  if (ea == 0) return fd_dbl(ub);
  if (eb == 0) return fd_dbl(ua);
  uint64_t siga = fa | (1ULL << 52), sigb = fb | (1ULL << 52);
  if (ea < eb || (ea == eb && siga < sigb)) {
    uint64_t t;
    t = ea; ea = eb; eb = t;
    t = siga; siga = sigb; sigb = t;
    int ts = sa; sa = sb; sb = ts;
  }
  int diff = (int)(ea - eb);
  uint64_t big = siga << 10, small = sigb << 10;
  uint64_t aligned; int sticky = 0;
  if (diff == 0) aligned = small;
  else if (diff >= 64) { aligned = 0; sticky = small != 0; }
  else {
    aligned = small >> diff;
    if (small & ((1ULL << diff) - 1)) sticky = 1;
  }
  uint64_t R;
  if (sa == sb) R = big + aligned;
  else {
    R = big - aligned;
    if (sticky) R -= 1;
    if (R == 0 && sticky) return sub ? a - b : a + b;
  }
  if (R == 0) return fd_dbl(0);
  int msb = 63 - fd_clz(R);
  if (msb < 52) {
    if (sticky) return sub ? a - b : a + b;
    uint64_t sig = R << (52 - msb);
    int E = (int)ea + msb - 62;
    if (E <= 0 || E >= 0x7FF) return sub ? a - b : a + b;
    return fd_dbl(((uint64_t)sa << 63) | ((uint64_t)E << 52) | (sig & FD_FRAC));
  }
  int rshift = msb - 52;
  uint64_t trunc = R >> rshift;
  uint64_t rem = R & ((1ULL << rshift) - 1);
  uint64_t half = 1ULL << (rshift - 1);
  if (rem > half || (rem == half && (sticky || (trunc & 1)))) trunc++;
  int E = (int)ea + msb - 62;
  if (trunc >= (1ULL << 53)) { trunc >>= 1; E++; }
  if (E <= 0 || E >= 0x7FF) return sub ? a - b : a + b;
  return fd_dbl(((uint64_t)sa << 63) | ((uint64_t)E << 52) | (trunc & FD_FRAC));
}
static inline double fd_add(double a, double b) { return fd_add_raw(a, b, 0); }
static inline double fd_sub(double a, double b) { return fd_add_raw(a, b, 1); }

static float fd_to_float(double d) {
  uint64_t u = fd_bits(d);
  uint64_t ea = (u >> 52) & 0x7FFULL, fa = u & FD_FRAC;
  int sign = (int)(u >> 63);
  if (ea == 0x7FFULL || (ea == 0 && fa)) return (float)d;
  if (ea == 0 && !fa) { float f; uint32_t fb = (uint32_t)sign << 31; __builtin_memcpy(&f, &fb, 4); return f; }
  int ef = (int)ea - 1023 + 127;
  if (ef <= 0 || ef >= 0xFF) return (float)d;
  uint64_t mant = fa | (1ULL << 52);
  uint32_t m24 = (uint32_t)(mant >> 29);
  uint64_t rem = mant & ((1ULL << 29) - 1);
  uint64_t half = 1ULL << 28;
  if (rem > half || (rem == half && (m24 & 1))) {
    m24++;
    if (m24 == (1u << 24)) { m24 >>= 1; ef++; }
  }
  if (ef >= 0xFF) return (float)d;
  uint32_t fb = ((uint32_t)sign << 31) | ((uint32_t)ef << 23) | (m24 & 0x7FFFFF);
  float f; __builtin_memcpy(&f, &fb, 4); return f;
}

static uint64_t fd_divmod_small(uint64_t n, uint32_t d, uint32_t *rem_out) {
  uint32_t rem = 0;
  uint64_t q = 0;
  for (int i = 3; i >= 0; i--) {
    uint32_t chunk = (uint32_t)((n >> (i * 16)) & 0xFFFFu);
    uint32_t cur = (rem << 16) | chunk;
    uint32_t qc = cur / d;
    rem = cur - qc * d;
    q = (q << 16) | qc;
  }
  if (rem_out) *rem_out = rem;
  return q;
}

static double fd_mul_small(double a, uint32_t k) {
  uint64_t ua = fd_bits(a);
  uint64_t ea = (ua >> 52) & 0x7FFULL, fa = ua & FD_FRAC;
  if (ea == 0x7FFULL || (ea == 0 && fa)) return a * (double)k;
  int sign = (int)(ua >> 63);
  if (ea == 0 && !fa) return fd_dbl(sign ? FD_SIGN : 0);
  uint64_t p = (fa | (1ULL << 52)) * (uint64_t)k;
  int msb = 63 - fd_clz(p);
  int E = (int)ea + msb - 52;
  uint64_t trunc;
  if (msb > 52) {
    int rshift = msb - 52;
    trunc = p >> rshift;
    uint64_t rem = p & ((1ULL << rshift) - 1);
    uint64_t half = 1ULL << (rshift - 1);
    if (rem > half || (rem == half && (trunc & 1))) trunc++;
    if (trunc >= (1ULL << 53)) { trunc >>= 1; E++; }
  } else trunc = p << (52 - msb);
  if (E <= 0 || E >= 0x7FF) return a * (double)k;
  return fd_dbl(((uint64_t)sign << 63) | ((uint64_t)E << 52) | (trunc & FD_FRAC));
}

static double fd_div_48000(double a) {
  uint64_t ua = fd_bits(a);
  uint64_t ea = (ua >> 52) & 0x7FFULL, fa = ua & FD_FRAC;
  if (ea == 0x7FFULL || (ea == 0 && fa)) return a / 48000.0;
  int sign = (int)(ua >> 63);
  if (ea == 0 && !fa) return fd_dbl(sign ? FD_SIGN : 0);
  uint64_t sig = fa | (1ULL << 52);
  uint32_t rem = 0;
  uint64_t q = fd_divmod_small(sig << 11, 375, &rem);
  int msb = 63 - fd_clz(q);
  int rshift = msb - 52;
  uint64_t trunc = q >> rshift;
  uint64_t rembits = q & ((1ULL << rshift) - 1);
  uint64_t half = 1ULL << (rshift - 1);
  if (rembits > half || (rembits == half && (rem != 0 || (trunc & 1)))) trunc++;
  int E = (int)ea + msb - 70;
  if (trunc >= (1ULL << 53)) { trunc >>= 1; E++; }
  if (E <= 0 || E >= 0x7FF) return a / 48000.0;
  return fd_dbl(((uint64_t)sign << 63) | ((uint64_t)E << 52) | (trunc & FD_FRAC));
}

static double fd_ratio_q30(uint64_t n, int d) {
  if (!n) return fd_dbl(0);
  uint32_t rem = 0;
  uint64_t q0 = fd_divmod_small(n, (uint32_t)d, &rem);
  if (!q0) return (double)n / ((double)d * 1073741824.0);
  int m = 63 - fd_clz(q0);
  int f = 52 - m;
  if (f < 0 || f > 40) return (double)n / ((double)d * 1073741824.0);
  uint64_t base = q0 << f;
  uint32_t r2 = 0;
  uint64_t fq = fd_divmod_small((uint64_t)rem << f, (uint32_t)d, &r2);
  uint64_t S = base + fq;
  if (2u * r2 > (uint32_t)d || (2u * r2 == (uint32_t)d && (S & 1))) S++;
  int E = m + 993;
  if (S >= (1ULL << 53)) { S >>= 1; E++; }
  if (E <= 0 || E >= 0x7FF) return (double)n / ((double)d * 1073741824.0);
  return fd_dbl(((uint64_t)E << 52) | (S & FD_FRAC));
}
#endif
