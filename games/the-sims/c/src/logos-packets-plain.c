// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x002ED450,
// 0x002ED4A0, 0x0030F0D0 and 0x0030F220 and that call another, already made: an object taken out of a list and put in
// one, and what the second vector unit's memory is given. Each is named by its address in the comment above it.
//
// The original's makers built these parts with nothing optimised, unlike the rest, so they're in a file of their own,
// which `match` builds the same way.

typedef unsigned int u32;

/** an object in a list, by the one after it */
typedef struct link { struct link *next; } link;

// a word in the second vector unit's memory: a place in that memory
#define PLACE_1100C678 (*(volatile u32 *)0x1100C678)

// twins in the version's other files that these call
link *take_first_002ED648(link *list);
void put_first_002ED6A8(link *list, link *object);
void set_count_0030F048(int number);
u32 where_0030F088(void);
u32 *copy_003243D0(u32 *to, const u32 *from);

/** 0x002ED450: the first object of a list taken out of it, as 0x002ED648 does */
link *take_first_002ED450(register link *list) { return take_first_002ED648(list); }

/** 0x002ED4A0: an object, if there is one, put first in a list, as 0x002ED6A8 does */
void put_first_002ED4A0(register link *list, register link *object) { put_first_002ED6A8(list, object); }

/** 0x0030F0D0: the count at 0x1100CE5C set for the other of its two numbers, 0 or 1, and the place 64 bytes past the one
 *  it then gives kept at 0x1100C678 */
void change_over_0030F0D0(void) {
  int other;
  register u32 place;
  if (where_0030F088() == 0x1100E960) other = 1;
  else other = 0;
  set_count_0030F048(other);
  place = where_0030F088();
  PLACE_1100C678 = place + 64;
}

/** 0x0030F220: a number of grids, one at least, copied one after another to every other place for one from 0x1100C020 in
 *  the second vector unit's memory, from the pair a number says */
void copy_grids_0030F220(const u32 *from, int which, int left) {
  u32 *to = (u32 *)(which * 128 + 0x1100C020);
  do {
    copy_003243D0(to, from);
    to += 32;
    from += 16;
    left--;
  } while (left);
}
