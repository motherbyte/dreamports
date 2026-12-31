// The twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x002B93D0 and
// that calls the functions of an object's own: the players' controllers read. It reaches where the players are named by
// its distance from $gp, so it's built with -G8 and in a file of its own.

#include "ps2.h"

typedef unsigned int u32;

/** one of the functions of an object's own, in the table the object names: how far on from the object the part it's of
 *  starts, and where it is */
typedef struct { short move, unused; void *code; } own;
#define OWN(object, table, n, gives) ((gives (*)(void *))(table)[n].code)((char *)(object) + (table)[n].move)
#define OWN_GIVEN(object, table, n, gives, takes, given) ((gives (*)(void *, takes))(table)[n].code)((char *)(object) + (table)[n].move, given)

/** what one thread at a time may hold: the third function of its own waits for it, as long as it's told to, and the
 *  fourth gives it back */
typedef struct { own *table; } lock;
#define FOR_EVER 0xFFFFFFFFu

typedef struct { u32 before[2780]; own *table; } player;
extern player **players_003D0438;

typedef struct { u32 before[26]; lock lock; } reader;

/** 0x002B93D0: each of the eight players' controllers read, with the lock held for each */
void read_all_002B93D0(reader *object) {
  lock *its = &object->lock;
  int each;
  for (each = 0; each < 8; ) {
    player *one;
    OWN_GIVEN(its, object->lock.table, 2, int, u32, FOR_EVER);
    one = players_003D0438[each++];
    OWN(one, one->table, 4, int);
    OWN(its, object->lock.table, 3, int);
  }
}
