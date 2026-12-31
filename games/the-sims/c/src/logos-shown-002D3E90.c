// Twins of functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002D3E90 to
// 0x002D4598 and that call the functions of an object's own: what is shown started, and what a store of things hands
// out while its lock is held. Each is named by its address in the comment above it.

#include "ps2.h"

typedef unsigned int u32;

/** one of the functions of an object's own, in the table the object names: how far on from the object the part it's of
 *  starts, and where it is */
typedef struct { short move, unused; void *code; } own;
#define OWN(object, table, n, gives) ((gives (*)(void *))(table)[n].code)((char *)(object) + (table)[n].move)
#define OWN_GIVEN(object, table, n, gives, takes, given) ((gives (*)(void *, takes))(table)[n].code)((char *)(object) + (table)[n].move, given)
#define OWN_GIVEN_TWO(object, table, n, gives, takes, given, and, too) ((gives (*)(void *, takes, and))(table)[n].code)((char *)(object) + (table)[n].move, given, too)

/** what one thread at a time may hold: the third function of its own waits for it, as long as it's told to, and the
 *  fourth gives it back */
typedef struct { own *table; } lock;
#define FOR_EVER 0xFFFFFFFFu
#define TAKE(lock) OWN_GIVEN(lock, (lock)->table, 2, int, u32, FOR_EVER)
#define GIVE_BACK(lock) OWN(lock, (lock)->table, 3, int)

typedef struct { u32 before[7]; own *table; } drawing;
// These are of another file of the original's, so its assembler didn't know they're small and reached each by its whole
// address, and not by its distance from $gp. The one `match` runs is told the size by the compiler, so here it's told
// another. A Dreamport's own build has none of it.
#ifdef MATCHING
#define ELSEWHERE(name) asm(".extern " #name ", 16");
#else
#define ELSEWHERE(name)
#endif
extern drawing *drawing_003D05EC;
extern void *named_003D0508;
extern const void *scale_003D039C;
ELSEWHERE(drawing_003D05EC)
ELSEWHERE(named_003D0508)
ELSEWHERE(scale_003D039C)

typedef struct { float x, y, z; } triple;
typedef struct { u32 before[11]; own *table; } layer;
typedef struct { own *table; int ready, on; u32 between[38]; int kept; } shown;

/** 0x002D3E90: what is shown started, with its own functions told where it looks and given the layer it's drawn on; 0
 *  when what draws isn't ready */
int start_002D3E90(shown *object) {
  triple towards;
  layer *made;
  int each;
  object->on = 1;
  OWN_GIVEN_TWO(object, object->table, 8, int, triple *, (towards.x = 0.0f, towards.y = 0.0f, towards.z = 1.0f, &towards), int, 1);
  OWN(object, object->table, 46, int);
  if (!OWN(drawing_003D05EC, drawing_003D05EC->table, 3, int)) return 0;
  made = OWN_GIVEN(object, object->table, 12, layer *, int, 1);
  for (each = 0; each < 2; each++) OWN_GIVEN_TWO(made, made->table, 32, void, int, 0, int, each);
  object->kept = OWN_GIVEN(object, object->table, 13, int, layer *, made);
  return 1;
}

/** 0x002D3FC0: what draws given what 0x003D0508 names, and an object made ready; always 1 */
int ready_002D3FC0(shown *object) {
  OWN_GIVEN(drawing_003D05EC, drawing_003D05EC->table, 4, void, void *, named_003D0508);
  scale_003D039C = 0;
  object->ready = 1;
  return 1;
}

/** 0x002D41E0: an object whose own functions are named at 84 done away with, and its memory with it */
void do_away_002D41E0(void *unused, own **object) {
  if (object) OWN_GIVEN(object, object[21], 1, void, int, 3);
}

/** a store of things others ask for: how many of each kind it has given out, its lock at 140, and the last it gave */
typedef struct { own *table; u32 at_4[11]; int others; int at_52; int given; u32 at_60[20]; lock lock; u32 at_144[8]; layer *last; } store;

/** 0x002D4278: a thing handed out by a store, with its lock held, and told what it's for; one handed out for nothing is
 *  kept as its last */
layer *hand_out_002D4278(store *object, int what) {
  layer *made;
  lock *its = &object->lock, *again;
  TAKE(its);
  made = OWN(object, object->table, 36, layer *);
  if (made) {
    object->given++;
    if (!what) object->last = made;
  }
  again = &object->lock;
  GIVE_BACK(again);
  if (made) OWN_GIVEN(made, made->table, 65, void, int, what);
  return made;
}

/** 0x002D4418: what draws given two things */
void give_two_002D4418(void *unused, u32 one, u32 other) {
  drawing *to = drawing_003D05EC;
  OWN_GIVEN_TWO(to, to->table, 5, void, u32, one, u32, other);
}

/** 0x002D4448: what the 35th function of a store's own gives, called with its lock held */
int ask_002D4448(store *object) {
  lock *its = &object->lock;
  int gave;
  TAKE(its);
  gave = OWN(object, object->table, 34, int);
  GIVE_BACK(its);
  return gave;
}

/** 0x002D4518: something given to the 36th, with its lock held */
void give_002D4518(store *object, void *what) {
  lock *its = &object->lock;
  TAKE(its);
  OWN_GIVEN(object, object->table, 35, int, void *, what);
  GIVE_BACK(its);
}

typedef struct { u32 before[8]; own *table; } other;

/** 0x002D4598: a thing of another kind handed out by a store, with its lock held, and started with what it's given.
 *  One that doesn't start is given back, and nothing comes of it. */
other *hand_out_002D4598(store *object, void *what) {
  lock *its = &object->lock;
  other *made;
  TAKE(its);
  made = OWN(object, object->table, 38, other *);
  if (made) object->others++;
  GIVE_BACK(its);
  if (made) {
    if (OWN_GIVEN(made, made->table, 9, int, void *, what)) return made;
    OWN_GIVEN(object, object->table, 16, void, other *, made);
  }
  return 0;
}
