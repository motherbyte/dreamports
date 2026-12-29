// The twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x00331DF8
// and that calls others, already made: a step of the library that plays its films, which goes past a start in a
// film's bits.

typedef unsigned char u8;
typedef unsigned int u32;
typedef int s32;
typedef long long s64;
typedef unsigned long long u64;

/** the bits of a film being read, as film-decoder-003357E8.c lays them out */
typedef struct {
  u64 bits;
  const u8 *from, *next;
  u32 held;
  s32 at_20;
  u64 used;
  const u8 *start, *end;
  u32 size;
} bit_reader;

// twins in the version's other files that this calls
s64 next_bits_00338F18(const bit_reader *from, int count);
s64 take_bits_00338FD0(bit_reader *from, int count);

/** 0x00331DF8: a start of 96 bits passed, and each piece of 24 after it whose first bit is 1. It always gives back 1 */
int skip_start_00331DF8(bit_reader *from) {
  take_bits_00338FD0(from, 56);
  take_bits_00338FD0(from, 40);
  while (next_bits_00338F18(from, 1) == 1) take_bits_00338FD0(from, 24);
  return 1;
}
