// Twins of three functions of The Sims's boot program, SLUS_205.73, that decode its films: the next bits of a film
// read and passed, and reading gone on from another place. Each is named by its address in the comment above it.

typedef unsigned char u8;
typedef unsigned int u32;
typedef int s32;
typedef long long s64;
typedef unsigned long long u64;

/** what reads a film's bits: those held, where its ring of bytes is and the next byte in it, how many bits are held,
 *  how many were passed, and the ring's start, end and size */
typedef struct {
  u64 bits;
  const u8 *ring, *next;
  u32 held;
  s32 at_20;
  u64 used;
  const u8 *start, *end;
  u32 size;
} bit_reader;

// twins in film-decoder-003357E8.c that these call
s64 next_bits_00338F18(const bit_reader *from, int count);
void pass_bits_00338F38(bit_reader *from, int count);

/** 0x00338FD0: the next so many bits of a film, read and passed */
s64 take_bits_00338FD0(bit_reader *from, int count) {
  s64 next = next_bits_00338F18(from, count);
  pass_bits_00338F38(from, count);
  return next;
}

/** 0x00339020: the next bit of a film, read and passed */
s64 take_bit_00339020(bit_reader *from) {
  s64 next = next_bits_00338F18(from, 1);
  pass_bits_00338F38(from, 1);
  return next;
}

/** 0x00339068: so many bytes of a film passed, with none of the bits held kept, and the bits there read */
void pass_bytes_00339068(bit_reader *from, int bytes) {
  from->bits = 0;
  from->held = 0;
  from->used += bytes * 8;
  from->next = from->ring + (int)(from->used >> 3);
  if (from->next >= from->end) from->next -= from->size;
  pass_bits_00338F38(from, 0);
}
