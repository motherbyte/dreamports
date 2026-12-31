// The twins of the made-up PlayStation 2 program of the function check's test (program.mjs), written as a game's C is:
// each names the function of the original it's the twin of in the comment above it, and keeps every value where the
// console keeps it, a place in the console's memory written as its address or named, as the game's
// proof/addresses.json names its values, which the test writes. ../ps2-twin.mjs checks them against the original.

#include "ps2.h"

// the game's own names for its types, which the check asks the compiler about
typedef unsigned char u8;
typedef float f32;
typedef long long s64;
enum which { FIRST, SECOND, THIRD };

extern const unsigned values[];
extern unsigned char buffer[];
extern int (*const functions[])(int);
extern unsigned mode;

/** 0x00100094: the sum of two numbers */
int sum(int a, int b) {
  return a + b;
}

/** 0x0010009C: count bytes of value from to */
void fill(u8 *to, int count, int value) {
  while (count != 0) {
    *to++ = value;
    count--;
  }
}

/** 0x001000BC: one of the program's values */
unsigned lookup(int index) {
  return values[index];
}

/** 0x001000D4: */
int twice(int a) {
  return sum(a, a);
}

/** 0x001000F0: a sum of two 64-bit numbers */
s64 wide(s64 a, s64 b) {
  return a + b;
}

// a product as the EE's FPU makes it: cut towards zero, a float whose exponent is all ones taken as the number it is
static f32 product(f32 a, f32 b) {
  return ee_mul(a, b);
}

/** 0x001000F8: a product of two floats, cut towards zero */
f32 scale(f32 a, f32 b) {
  return product(a, b);
}

/** 0x00100104: eight numbers' sum, four of them in t0 to t3 */
int eight(int a, int b, int c, int d, int e, int f, int g, int h) {
  return a + b + c + d + e + f + g + h;
}

/** 0x00100124: a quadword, at the quadwords the two addresses are in */
void copy16(unsigned __int128 *to, const unsigned __int128 *from) {
  *(unsigned __int128 *)((unsigned)to & ~15u) = *(const unsigned __int128 *)((unsigned)from & ~15u);
}

/** 0x00100134: the larger of two numbers */
int biggest(int a, int b) {
  return a > b ? a : b;
}

/** 0x00100140: */
int likely(int a) {
  return a == 0 ? 7 : 3;
}

/** 0x00100158: a switch */
int pick(enum which n) {
  switch (n) {
  case FIRST: return 10;
  case SECOND: return 20;
  case THIRD: return 30;
  }
  return 0;
}

/** 0x00100198: a word in the scratchpad and in the GS's register that says where the screen is */
void hardware(unsigned value) {
  *(volatile unsigned *)0x70000010 = value;
  *(volatile unsigned *)0x12000070 = value;
}

/** 0x001001E8: reached through the table of functions */
int shine(int a) {
  return 1;
}

/** 0x001001F0: ten numbers' sum, the last two on the stack */
int ten(int a, int b, int c, int d, int e, int f, int g, int h, int i, int j) {
  return a + b + c + d + e + f + g + h + i + j;
}

/** 0x00100220: one more when the game is in the mode only play puts it in */
int moded(int a) {
  return mode << 3 == 0x12350000 ? a + 1 : a;
}

/** 0x0010001C: the rest, one after another, and the first of the table through its pointer */
int game_main(void) {
  sum(2, 3);
  fill(buffer, 4, 0x5A);
  twice(21);
  lookup(1);
  wide(40, 2);
  likely(0);
  pick(1);
  return functions[0](1);
}

/** 0x001001B0: the original calls the console's kernel */
void kernel(void) {
}

/** 0x001001C8: the original reads a word where none starts */
unsigned misaligned(unsigned char *at) {
  return at[1];
}

/** 0x001001D4: doubles four floats on vector unit 0, in macro mode, where the sum sets the unit's flags: LQC2 and
 *  SQC2 leave out an address's low four bits, as LQ and SQ do, and VADD.xyzw vf2, vf1, vf1 is given as its word */
void vu0(vu_vector *values) {
  vu_vector *at = (vu_vector *)((unsigned)values & ~15u);
  *vu0_vf(1) = *at;
  vu0_macro(0x4BE108A8);
  *at = *vu0_vf(2);
}

/** 0x00100278: the place of a number's highest bit, counted in a loop that ends with a branch likely */
int highest(unsigned a) {
  int place = 0;
  for (a >>= 1; a != 0; a >>= 1) place++;
  return place;
}

/** 0x0010029C: the byte a pointer points at, or 7 when it points at nothing */
int first(const u8 *at) {
  return at == 0 ? 7 : *at;
}

/** 0x001002C0: the words from one place up to another copied, and where the copy ends */
unsigned *run(const unsigned *from, const unsigned *end, unsigned *to) {
  while (from != end) *to++ = *from++;
  return to;
}

extern int lock, total;

/** 0x001002E4: the console's system signals a semaphore */
int signal(int id) {
  return ee_syscall(66, id);
}

/** 0x001002F4: the console's system waits for one */
int waitFor(int id) {
  return ee_syscall(68, id);
}

/** 0x00100304: a number added to the total by whoever holds the semaphore */
int locked(int more) {
  int now;
  waitFor(lock);
  now = total += more;
  signal(lock);
  return now;
}

/** 0x00100354: one more in the total, with interrupts off, and on again only if they were */
int quiet(void) {
  unsigned on = ee_mfc0(12) & EE_STATUS_EIE;
  int now;
  if (on) do ee_di(); while (ee_mfc0(12) & EE_STATUS_EIE);
  now = ++total;
  if (on) ee_ei();
  return now;
}

/** 0x001003A4: a semaphore made, and kept unless it was refused */
int maker(int most, int first) {
  int asked[6];
  int id;
  asked[1] = most;
  asked[2] = first;
  asked[5] = 0;
  id = ee_syscall(64, asked);
  if (id >= 0) lock = id;
  return id;
}

struct counted { int unknown, semaphore, most, waiting, left; };

/** 0x001003DC: one taken of what a lock counts, waiting until another thread leaves one, and how many are left */
int until(struct counted *of) {
  while (of->left == 0) {
    of->waiting++;
    ee_syscall(68, of->semaphore);
  }
  return --of->left;
}

// a table of a class's own functions as the EE's C++ compiler makes one: for each, how far to move the object, and
// where it is
struct entry { short move, unused; void *code; };
struct thing { const struct entry *table; int count; };

/** 0x00100418: a function of a thing's own told a number and the total, and what it gives back counted */
int told(struct thing *of, int number) {
  const struct entry *entry = &of->table[1];
  int gave = ((int (*)(void *, int, int))entry->code)((char *)of + entry->move, number + 1, total);
  of->count += gave;
  return gave;
}

/** 0x00100464: twice the float a function of a thing's own gives for a product of two */
f32 weighed(struct thing *of, f32 a, f32 b) {
  f32 gave = ((f32 (*)(struct thing *, f32))of->table[0].code)(of, ee_mul(a, b));
  return ee_add(gave, gave);
}

/** 0x0010048C: how many things a list has, each asked for the next */
int chain(struct thing *of) {
  int many = 0;
  while (of) {
    many++;
    of = ((struct thing *(*)(struct thing *))of->table[0].code)(of);
  }
  return many;
}

/** 0x001004CC: a function of a thing's own given a place on the stack */
int handed(struct thing *of, int number) {
  return ((int (*)(struct thing *, int *))of->table[0].code)(of, &number);
}

/** 0x001004F4: what told gives back, and the thing's count after it */
int around(struct thing *of, int number) {
  int gave = told(of, number);
  return gave + of->count;
}

struct extent { int x, y; };

/** 0x00100520: two numbers a function of a thing's own leaves in a place on the stack, added when the second is small */
int measured(struct thing *of) {
  struct extent size;
  ((void (*)(struct thing *, struct extent *))of->table[0].code)(of, &size);
  return size.y < 8 ? size.x + size.y : size.x;
}

struct letter { int number, read; u8 text[12]; };

/** 0x00100558: a structure filled on the stack, given to a function of a thing's own, and what that leaves in it */
int posted(struct thing *of, int number, int with) {
  struct letter letter;
  letter.number = number;
  letter.read = 0;
  fill(letter.text, 12, with);
  ((void (*)(struct thing *, struct letter *))of->table[1].code)(of, &letter);
  return letter.read;
}

/** 0x001005A4: a place given on to a function of a thing's own, and what's there after it */
int lent(struct thing *of, int *where) {
  ((void (*)(struct thing *, int *))of->table[0].code)(of, where);
  return *where;
}

/** 0x001005D8: the same place on the stack read again by who lent it */
int lender(struct thing *of, int number) {
  int gave = lent(of, &number);
  return gave + number;
}
