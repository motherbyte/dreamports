// The twins of the functions of the made-up program in tools/test/made-up-psp-twin.mjs, for npm run test:psp-twin: each
// is what its original does, in C, on the PlayStation Portable's kit, and names the address of its original in the
// comment above it, which the test puts where the names between at signs are, as the program is placed where the
// console puts it.

#include "psp.h"

extern const int values[];

/** @SUM@: a + b */
int sum(int a, int b) {
  return a + b;
}

/** @FILL@: writes value to count bytes from to */
void fill(uint8_t *to, int count, int value) {
  while (count != 0) {
    *to++ = (uint8_t)value;
    count--;
  }
}

/** @LOOKUP@: the index-th of the table */
int lookup(int index) {
  return values[index];
}

/** @TWICE@: a + a, by sum */
int twice(int a) {
  return sum(a, a);
}

/** @PICK@: a number for each of three cases */
int pick(unsigned n) {
  switch (n) {
  case 0: return 10;
  case 1: return 20;
  case 2: return 30;
  default: return 0;
  }
}

/** @BIGGER@: the larger, as the Allegrex's max gives it */
int bigger(int a, int b) {
  return a > b ? a : b;
}

/** @MIDDLE@: bits 4 to 11, as the Allegrex's ext gives them */
unsigned middle(unsigned x) {
  return (x >> 4) & 0xFF;
}

/** @CLOCK@: the system's time */
uint32_t system_time(void) {
  return sceKernelGetSystemTimeLow();
}

/** @HALF@: half of a float */
float half(float x) {
  return x / 2;
}

/** @SCALE@: x times y, as the floating-point unit multiplies */
float scale(float x, float y) {
  return psp_mul_s(x, y);
}

/** @WHOLE@: round.w.s */
int whole(float x) {
  return psp_round_w_s(x);
}

/** @CUT@: trunc.w.s */
int cut(float x) {
  return psp_trunc_w_s(x);
}

/** @FLOOR_OF@: floor.w.s */
int floor_of(float x) {
  return psp_floor_w_s(x);
}

/** @CEIL_OF@: ceil.w.s */
int ceil_of(float x) {
  return psp_ceil_w_s(x);
}

/** @NEAREST@: cvt.w.s, as the console starts a program rounding */
int nearest(float x) {
  return psp_cvt_w_s(x, PSP_FPU_NEAREST);
}

/** @LESS@: whether x is less than y */
int less(float x, float y) {
  return x < y;
}

/** @ROOT@: the square root */
float root(float x) {
  return __builtin_sqrtf(x);
}

/** @FROM_WHOLE@: a whole number as a float */
float from_whole(int n) {
  return (float)n;
}

/** @LEADING@: how many top bits are 0 */
unsigned leading(unsigned x) {
  return psp_clz(x);
}

/** @SWAPPED@: each half's bytes swapped */
unsigned swapped(unsigned x) {
  return psp_wsbh(x);
}

/** @REVERSED@: the bits the other way round */
unsigned reversed(unsigned x) {
  return psp_bitrev(x);
}

/** @QUOTIENT@: a over b */
int quotient(int a, int b) {
  return (int)psp_div(a, b).lo;
}

/** @REST@: what's left of a over b */
int rest(int a, int b) {
  return (int)psp_div(a, b).hi;
}

/** @DOT@: a times b plus c times d, the low word */
int dot(int a, int b, int c, int d) {
  return (int)psp_madd(psp_mult(a, b), c, d).lo;
}

/** @TURNED@: x turned right by n */
unsigned turned(unsigned x, unsigned n) {
  return psp_rotr(x, n);
}

/** @INVERSE_SQUARE@: one over the four floats at v dotted with themselves, by the vector unit, as its bits */
unsigned inverse_square(const float *v) {
  psp_vfpu_load(0xD8800000u, (uint32_t)(uintptr_t)v);
  psp_vfpu(0x64808081u);
  psp_vfpu(0xD0100101u);
  return psp_vfpu_get(0x48620001u);
}

/** @RECIPROCAL@: one over the vector unit's S000, as its bits */
unsigned reciprocal(void) {
  psp_vfpu(0xD0100001u);
  return psp_vfpu_get(0x48620001u);
}

/** @SPIN@: angle's sine and cosine, left in the vector unit */
void spin(unsigned angle) {
  psp_vfpu_set(0x48E40000u, angle);
  psp_vfpu(0xD0120002u);
  psp_vfpu(0xD0130003u);
}

// S, the s-th matrix of the program's 16, in M000, and T, the t-th of the next 16, in M100
static void load_matrices(unsigned s, unsigned t) {
  uint32_t from_s = @NANS@u + (s & 15) * 64, from_t = @NANS@u + 1024 + (t & 15) * 64;
  for (uint32_t c = 0; c < 4; c++) {
    psp_vfpu_load(0xD8000000u | c << 16 | c * 16, from_s);
    psp_vfpu_load(0xD8000000u | (4 + c) << 16 | c * 16, from_t);
  }
}

/** @SUMS_OF_FOUR@: every sum the vector unit makes of quads, left in it */
void sums_of_four(unsigned s, unsigned t) {
  static const uint32_t words[] = {
    0xF0048088u, 0xF204808Cu,                           // vmmul.q, vmscl.q
    0x60048090u, 0x64048091u, 0x60848092u, 0x63848093u, // vadd.q, vmul.q, vsub.q, vdiv.q
    0xF2848094u,                                        // vqmul.q
    0x64848095u, 0x660480B5u, 0xD04680D5u, 0xD04780F5u, // vdot.q, vhdp.q, vfad.q, vavg.q
    0xF1848096u, 0xF1848017u,                           // vtfm4.q, vhtfm4.t
    0x65048098u, 0xD0448099u, 0xD042809Au, 0xD043809Bu, // vscl.q, vocp.q, vbfy1.q, vbfy2.q
    0xD04A809Cu, 0xD045009Du,                           // vsgn.q, vsocp.p
  };
  load_matrices(s, t);
  for (unsigned i = 0; i < sizeof words / sizeof *words; i++) psp_vfpu(words[i]);
}

/** @SUMS_OF_FEWER@: the same of triples, pairs and singles */
void sums_of_fewer(unsigned s, unsigned t) {
  static const uint32_t words[] = {
    0xF0048008u, 0xF004008Cu, 0xF2048010u, 0xF2040094u, // vmmul.t, vmmul.p, vmscl.t, vmscl.p
    0xF1048018u, 0xF0840099u, 0xF104009Au, 0xF084001Bu, // vtfm3.t, vtfm2.p, vhtfm3.p, vhtfm2.s
    0x6004801Cu, 0x6404801Du, 0x6684801Eu, 0xF284801Fu, // vadd.t, vmul.t, vcrs.t, vcrsp.t
    0x6484807Cu, 0x6604807Du, 0x670400FEu, 0xD04600FFu, // vdot.t, vhdp.t, vdet.p, vfad.p
    0x600400CCu, 0x640400CDu, 0xD04200CEu, 0x650400CFu, // vadd.p, vmul.p, vbfy1.p, vscl.p
    0x60040054u, 0x64040055u, 0x60840056u, 0x63840057u, // vadd.s, vmul.s, vsub.s, vdiv.s
  };
  load_matrices(s, t);
  for (unsigned i = 0; i < sizeof words / sizeof *words; i++) psp_vfpu(words[i]);
}
