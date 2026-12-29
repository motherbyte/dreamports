// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002B2598 to
// 0x002C8BB8 and that call another, already made: an object started, a name looked for in a list of pairs, the place of
// something the console moves by itself, and a free piece of memory put in the list of its size. Each is named by its
// address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-kept-002B2598.json names it.

typedef unsigned int u32;

/** an object 0x002B2598 starts, with another inside it */
typedef struct { const u32 *table; u32 inside; u32 at_8, at_12, at_16; } holder;

/** a list of places, how many there are first, and what they're counted from */
typedef struct { int *places; const char *from; } pairs;

/** an object with such a list */
typedef struct { u32 before[12]; u32 list; } listed;

/** a piece of memory, in a list of those as big */
typedef struct piece {
  u32 before[4];
  int size;
  u32 at_20;
  int power;
  struct piece *next, *back;
} piece;

/** the last and the first of a list of them */
typedef struct { piece *last, *first; } kept;

/** the pieces of memory, in a list for each power of two */
typedef struct { u32 before[24]; kept lists[12]; } pieces;

// a table the object is given as it's made, which no twin rewrites
extern const u32 table_003C4110[];

// the memory only the processor reaches, the second vector unit's, and the bit that says a place is in the first
#define QUICK 0x70000000
#define UNIT 0x1100C000
#define UNIT_END 0x11010000
#define IN_QUICK 0x80000000

// how many lists would fill what's before the first
#define LISTS 12

// twins in the version's other files that these call
void both_002B3918(u32 *object, u32 value);
int listed_002B3928(int **object, int which);
void *copy_002C72F8(void *to, const void *from, u32 size);
int power_002C8B70(int value);
void table_0031AD10(u32 *object);
int compare_capitals_0031B360(const void *object, const char *other);

/** 0x002B2598: an object started, with its table, the one inside it started too, and given back */
holder *start_002B2598(holder *object) {
  object->table = table_003C4110;
  table_0031AD10(&object->inside);
  object->at_16 = 1;
  object->at_8 = 0;
  return object;
}

/** 0x002B3698: what goes with a name in an object's list, where names and what goes with them take turns, or nothing
 *  when the name isn't there */
const char *found_002B3698(const listed *object, const void *name) {
  if (object->list) {
    pairs list;
    int count, i;
    both_002B3918((u32 *)&list, object->list);
    count = *list.places;
    for (i = 0; i < count; i += 2) {
      if (compare_capitals_0031B360(name, list.from + listed_002B3928(&list.places, i)) == 0)
        return list.from + listed_002B3928(&list.places, i + 1);
    }
  }
  return 0;
}

/** 0x002B7670: a place made one the console can move from by itself: what's in the second vector unit's memory is
 *  copied out first, up to that memory's end */
void movable_002B7670(void *unused, u32 *place) {
  u32 at = *place;
  if ((at & UNIT) == UNIT) {
    copy_002C72F8((void *)QUICK, (const void *)at, UNIT_END - at);
    *place = IN_QUICK;
  } else if ((at & 0xF0000000) == QUICK) {
    *place = (at & 0x3FF0) | IN_QUICK;
  }
}

/** 0x002C8BB8: a piece of memory moved to the front of the list for its size, when it's in another */
void move_piece_002C8BB8(pieces *object, piece *one) {
  int power = power_002C8B70(one->size);
  if (one->power != power) {
    kept *list = (kept *)(one->power * (int)sizeof *list + (u32)object);
    list += LISTS;
    if (list->last == one) list->last = one->back;
    else one->next->back = one->back;
    if (list->first == one) list->first = one->next;
    else one->back->next = one->next;
    list = (kept *)(power * (int)sizeof *list + (u32)object);
    list += LISTS;
    one->next = list->first;
    if (list->first) list->first->back = one;
    else list->last = one;
    one->back = 0;
    list->first = one;
    one->power = power;
  }
}
