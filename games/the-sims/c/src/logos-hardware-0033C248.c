// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x0033C248 to
// 0x0033FEC0 and that call no other: small steps of the console's own libraries, which fill in what clears the screen,
// set how memory is moved, keep a list of commands and wait for the picture unit. Each is named by its address in the
// comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-hardware-0033C248.json names it.

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef long long s64;
typedef unsigned long long u64;

/** a value for the GS, and which of its registers it's for */
typedef struct { u64 value, which; } setting;

/** what clears a part of the screen: a test that lets every dot through, a flat box, and the test to go on with */
typedef struct { setting every, shape, color, from, to, after; } clear_box;

/** how the console moves memory by itself, as it's asked for */
typedef struct {
  u8 from, to, fifo, pause;
  u16 on, told;
  u16 skip, take;
  u32 *ring;
  u32 ring_size;
} moves;

/** a list of commands being filled in: where its next word goes, its first word, and the word that says how long the
 *  piece now open is, or 0 */
typedef struct { u32 *next, *start, *open; } commands;

// which number the console takes for each kind of place, which no twin rewrites
extern const u8 kinds_003CDD30[], kinds_003CDD40[], kinds_003CDD50[];
// how memory is moved, as last set
extern moves kept_004DB000;

// the hardware's registers these reach
#define MOVES_CONTROL (*(volatile u32 *)0x1000E000)
#define MOVES_ALLOWED (*(volatile u32 *)0x1000E020)
#define MOVES_SKIP (*(volatile u32 *)0x1000E030)
#define MOVES_RING_SIZE (*(volatile u32 *)0x1000E040)
#define MOVES_RING (*(volatile u32 *)0x1000E050)
#define PICTURE_CONTROL (*(volatile u32 *)0x10002010)

// The console waits here for every store to land. A Dreamport's stores have, so only `match`'s build has the step.
#ifdef MATCHING
#define LANDED() __asm__("sync")
#else
#define LANDED()
#endif

// an empty step that writes no instruction: it keeps a value in a register of its own, as the original has it
#define HELD(value) __asm__("" : "=r"(value) : "0"(value))

#define PLACE(x, y, z) ((u64)(x) | (u64)(y) << 16 | (u64)(z) << 32)
#define COLOR(r, g, b, a, q) ((u64)(r) | (u64)(g) << 8 | (u64)(b) << 16 | (u64)(a) << 24 | (u64)(q) << 32)
#define DEPTH_TEST(on, how) ((u64)(on) << 16 | (u64)(how) << 17)

/** 0x0033C248: what clears a box of the screen filled in, with its corner, size, color and depth and the depth test to
 *  go on with, and how many settings it is */
int fill_clear_0033C248(clear_box *box, short test, short x, short y, short wide, short high, u8 r, u8 g, u8 b, u8 a,
                        u32 z) {
  box->every.which = 0x47;
  box->every.value = DEPTH_TEST(1, 1);
  box->shape.which = 0;
  box->shape.value = 6;
  box->color.which = 1;
  box->color.value = COLOR(r, g, b, a, 0x3F800000);
  box->from.which = 5;
  box->from.value = PLACE(x << 4, y << 4, z);
  box->to.which = 5;
  box->to.value = PLACE((x + wide) << 4, (y + high) << 4, z);
  box->after.which = 0x47;
  if (test != 0) box->after.value = DEPTH_TEST(1, test & 3);
  else box->after.value = DEPTH_TEST(1, 1);
  LANDED();
  return 6;
}

/** 0x0033CBE0: some bytes cleared */
void clear_0033CBE0(u8 *at, int many) {
  while (many-- != 0) *at++ = 0;
}

/** 0x0033CD20: how the console moves memory set as asked for and kept, and 0, or a number under 0 that says which part
 *  of it is past what there is, with nothing set */
int set_moves_0033CD20(const moves *asked) {
  u32 control, allowed, skip, ring, ring_size;
  control = MOVES_CONTROL;
  allowed = MOVES_ALLOWED;
  skip = MOVES_SKIP;
  ring = MOVES_RING;
  ring_size = MOVES_RING_SIZE;
  if (asked->from >= 10) return -1;
  if (asked->to >= 10) return -2;
  if (asked->fifo >= 10) return -3;
  if (asked->pause >= 7) return -4;
  control = (control & 0xFFFFFFCF) | kinds_003CDD30[asked->from] << 4;
  control = (control & 0xFFFFFF3F) | kinds_003CDD40[asked->to] << 6;
  control = (control & 0xFFFFFFF3) | kinds_003CDD50[asked->fifo] << 2;
  if (asked->pause != 0) {
    control |= 2;
    control = (control & 0xFFFFFCFF) | (asked->pause - 1) << 8;
  } else {
    control &= 0xFFFFFFFD;
  }
  allowed = asked->on << 16 | asked->told;
  skip = asked->take << 16 | asked->skip;
  ring_size = asked->ring_size;
  MOVES_CONTROL = control;
  MOVES_ALLOWED = allowed;
  MOVES_SKIP = skip;
  ring = (u32)asked->ring;
  MOVES_RING = ring;
  MOVES_RING_SIZE = ring_size;
  kept_004DB000 = *asked;
  return 0;
}

/** 0x0033DC70: the first unpacker started again, and its mistakes passed over */
void restart_first_0033DC70(void) {
  u32 one = 1, *again = (u32 *)0x10003810, *mistakes;
  HELD(one);
  HELD(again);
  *again = one;
  mistakes = (u32 *)0x10003820;
  HELD(mistakes);
  *mistakes = 6;
}

/** 0x0033DFA0: the second unpacker started again, and its mistakes passed over */
void restart_second_0033DFA0(void) {
  u32 one = 1, *again = (u32 *)0x10003C10, *mistakes;
  HELD(one);
  HELD(again);
  *again = one;
  mistakes = (u32 *)0x10003C20;
  HELD(mistakes);
  *mistakes = 6;
}

/** 0x0033E3A8: a list filled up with zeros to a whole sixteen bytes, its open piece closed with its length, and where
 *  the list goes on */
u32 *close_0033E3A8(commands *list) {
  u32 *next = list->next;
  u32 *open = list->open;
  int more;
  while (((u32)next & 0xC) != 0) *next++ = 0;
  if (open != 0) {
    more = (((int)next - (int)open) >> 4) - 1;
    *open += more;
  }
  list->next = next;
  list->open = 0;
  return next;
}

/** 0x0033E630: 64 bits added to a list, a word at a time */
void add_long_0033E630(commands *list, s64 value) {
  u32 *next = list->next;
  *next++ = (u32)value;
  *next = (u32)(value >> 32);
  list->next = next + 1;
}

/** 0x0033E658: a setting added to a list: the value, and the register it's for */
void add_setting_0033E658(commands *list, u32 which, u64 value) {
  u64 *next = (u64 *)list->next;
  *next++ = value;
  *next++ = which;
  list->next = (u32 *)next;
}

/** 0x0033FEC0: the picture unit waited for when asked with 0, or whether it's busy when asked with 1 */
int wait_picture_0033FEC0(int how) {
  int busy = 0;
  switch (how) {
    case 0:
      while ((int)PICTURE_CONTROL < 0);
      busy = 0;
      break;
    case 1:
      busy = PICTURE_CONTROL >> 31;
      break;
  }
  return busy;
}
