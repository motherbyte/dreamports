// Twins of functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002B78E0 to
// 0x002BC0F0 and that call the functions of an object's own: objects done away with, and work done while a lock is
// held. Each is named by its address in the comment above it.

#include "ps2.h"

typedef unsigned int u32;

/** one of the functions of an object's own, in the table the object names: how far on from the object the part it's of
 *  starts, and where it is */
typedef struct { short move, unused; void *code; } own;
#define OWN(object, table, n, gives) ((gives (*)(void *))(table)[n].code)((char *)(object) + (table)[n].move)
#define OWN_GIVEN(object, table, n, gives, takes, given) ((gives (*)(void *, takes))(table)[n].code)((char *)(object) + (table)[n].move, given)

// The original's assembler made the loop of 0x002BB2B8 seven instructions long, with one that does nothing. The one
// `match` runs is GNU's, which leaves a loop with another way out as it is, so this puts the same one in there. A
// Dreamport's own build has none.
#ifdef MATCHING
#define AS_LONG(value) asm("nop" : : "r"(value))
#else
#define AS_LONG(value)
#endif

/** what one thread at a time may hold: the third function of its own waits for it, as long as it's told to, and the
 *  fourth gives it back */
typedef struct { own *table; } lock;
#define FOR_EVER 0xFFFFFFFFu
#define TAKE(lock) OWN_GIVEN(lock, (lock)->table, 2, int, u32, FOR_EVER)
#define GIVE_BACK(lock) OWN(lock, (lock)->table, 3, int)

/** 0x002B78E0: an object whose own functions are named at 32 done away with, and its memory with it */
void do_away_002B78E0(void *unused, own **object) {
  if (object) OWN_GIVEN(object, object[8], 1, void, int, 3);
}

/** 0x002B7940: the same for one that names them at 140 */
void do_away_002B7940(void *unused, own **object) {
  if (object) OWN_GIVEN(object, object[35], 1, void, int, 3);
}

/** 0x002B7AC0: the same for one that names them at 8, by the eighth of them */
void do_away_002B7AC0(void *unused, own **object) {
  if (object) OWN_GIVEN(object, object[2], 7, void, int, 3);
}

typedef struct { u32 before[316]; lock lock; } locked;

/** 0x002B8540: an object's lock taken, once it's free */
int take_002B8540(locked *object) {
  lock *its = &object->lock;
  return TAKE(its);
}

/** 0x002B8578: an object's lock given back */
int give_back_002B8578(locked *object) {
  lock *its = &object->lock;
  return GIVE_BACK(its);
}

typedef struct counted { struct counted *next; int at_4, left; } counted;
typedef struct { u32 before[21]; lock lock; u32 between[28]; counted *first; u32 marks; } marked;

/** 0x002BAE98: marks put on an object with its lock held; 1 when it had none of them */
int mark_002BAE98(marked *object, u32 marks) {
  lock *its = &object->lock;
  lock *volatile held = its;
  lock *kept;
  u32 were;
  int none;
  TAKE(its);
  were = object->marks;
  object->marks = were | marks;
  none = !(were & marks);
  kept = held;
  GIVE_BACK(kept);
  return none;
}

/** 0x002BAF20: marks taken off an object with its lock held */
void unmark_002BAF20(marked *object, u32 marks) {
  lock *its = &object->lock;
  lock *volatile held = its;
  lock *kept;
  TAKE(its);
  object->marks &= ~marks;
  kept = held;
  GIVE_BACK(kept);
}

/** 0x002BB2B8: each of an object's counts that isn't down to 0 yet made one less, with its lock held */
void count_down_002BB2B8(marked *object) {
  if (object->first) {
    lock *its = &object->lock;
    lock *volatile held = its;
    lock *kept;
    counted *each;
    TAKE(its);
    each = object->first;
    while (each) {
      if (each->left > 0) each->left--;
      each = each->next;
      AS_LONG(each);
    }
    kept = held;
    GIVE_BACK(kept);
  }
}

typedef struct { u32 before[33]; lock lock; u32 between[411]; u32 kept; } keeper;

/** 0x002BC0F0: what an object keeps at 0x6F4 cleared, with its lock held */
void clear_002BC0F0(keeper *object) {
  lock *its = &object->lock;
  lock *volatile held = its;
  lock *kept;
  TAKE(its);
  object->kept = 0;
  kept = held;
  GIVE_BACK(kept);
}
