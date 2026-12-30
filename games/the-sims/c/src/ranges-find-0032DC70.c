// Twins of three functions of The Sims's boot program, SLUS_205.73, that find the range a value is in from a list, and
// read or set a word of an object. Each is named by its address in the comment above it, with the list's head where the
// console keeps it, as games/the-sims/c/proof/addresses/ranges-find-0032DC70.json names it.

typedef unsigned int u32;

/** a range of a list: where it starts at 4, how long it is at 8, and the next at 24 */
typedef struct range {
  u32 at_0;
  u32 start;
  u32 length;
  u32 at_12, at_16, at_20;
  struct range *next;
} range;

extern range *ranges_004D84D0;

/** 0x0032DC70: the first range in a list that a value is in, or nothing for no value or none of them */
range *find_0032DC70(u32 value) {
  range *at;
  if (value != 0) {
    for (at = ranges_004D84D0; at != 0; at = at->next) {
      if (!(value < at->start) && value < at->start + at->length) return at;
    }
  }
  return 0;
}

/** 0x0032DCE8: an object's word at 16 set */
void set_16_0032DCE8(u32 *object, u32 value) { object[4] = value; }

/** 0x0032DCF0: an object's word at 16 */
u32 at_16_0032DCF0(const u32 *object) { return object[4]; }
