// Twins of five functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x002E21D8 and 0x002E7AB0 and that call another, already made: commands added to a list, an object cleared, and
// objects taken from a list of free ones and given back. Each is named by its address in the comment above it, with what
// it reaches where the console keeps it, as games/the-sims/c/proof/addresses/logos-steps-plain-002E21D8.json names it.
//
// The original's makers built this part with nothing optimised, unlike the rest, so it's in a file of its own, which
// `match` builds the same way.

typedef unsigned int u32;

/** an object in a list, by the one after it */
typedef struct link { struct link *next; } link;

/** a row of a table, by its first word */
typedef struct { u32 first, rest[3]; } row;

extern const row table_0039DCC0[];
extern link list_0039ED60;

// twins in the version's other files that these call
void clear_two_002E7880(u32 *object);
link *take_first_002ED450(link *list);
void put_first_002ED4A0(link *list, link *object);
void put_next_002EFB08(u32 *object, u32 word);
u32 *add_command_002EFB20(u32 *object, int kind, u32 with, u32 length);

/** 0x002E21D8: a command of kind 5 put in a list, with the first word of one row of the table at 0x0039DCC0, and two
 *  words of 0 after it. The object it's asked of isn't looked at */
void add_row_002E21D8(register u32 *object, u32 *list, int which) {
  const row *one = &table_0039DCC0[which];
  add_command_002EFB20(list, 5, one->first, 0);
  put_next_002EFB08(list, 0);
  put_next_002EFB08(list, 0);
}

/** 0x002E24B0: a command of kind 1 put in a list, with where the first vector unit's two halves start, 230, and how far
 *  apart they are, 216. The object it's asked of isn't looked at */
void add_halves_002E24B0(register u32 *object, u32 *list) {
  u32 start = 230, apart = 216;
  add_command_002EFB20(list, 1, 0, 0);
  put_next_002EFB08(list, start | 0x03000000);
  put_next_002EFB08(list, apart | 0x02000000);
}

/** 0x002E7830: an object's first two words cleared, as 0x002E7880 does, and the object given back */
u32 *cleared_002E7830(register u32 *object) {
  clear_two_002E7880(object);
  return object;
}

// a place taken through a number of 64 bits, which leaves the copy in another register that the original has
#define COPIED(place) ((link *)(u32)(unsigned long long)(u32)(place))

/** 0x002E7A60: the first of the free objects at 0x0039ED60 taken, whatever the size asked for */
link *take_002E7A60(u32 size) {
  return COPIED(take_first_002ED450(&list_0039ED60));
}

/** 0x002E7AB0: an object, if there is one, put back with the free ones at 0x0039ED60 */
void give_back_002E7AB0(link *object) { put_first_002ED4A0(&list_0039ED60, object); }
