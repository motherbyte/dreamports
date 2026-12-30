// Twins of two functions of The Sims's boot program, SLUS_205.73, that fill a run of bytes from the byte a place holds:
// one until a second place and the other a number of times. Each is named by its address in the comment above it.

typedef unsigned char u8;
typedef unsigned int u32;

/** 0x002038D8: bytes from one place up to another set to the byte a third place holds */
void fill_to_002038D8(u8 *to, u8 *end, const u8 *value) {
  while (to != end) *to++ = *value;
}

/** 0x00203910: a number of bytes from a place set to the byte another holds, and where they end */
u8 *fill_count_00203910(u8 *to, u32 count, const u8 *value) {
  while (count--) {
    u8 *at = to;
    to++;
    *at = *value;
  }
  return to;
}
