// The twin of one function of The Sims's boot program, SLUS_205.73, that calls no other: whether two pairs of words are
// the same, its word at 4 and then its word at 0.

typedef unsigned int u32;

/** 0x00201680: whether an object's word at 4 and its word at 0 are another's */
int equal_00201680(const u32 *object, const u32 *other) {
  return object[1] == other[1] && (object[0] ^ other[0]) == 0;
}
