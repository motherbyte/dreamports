// The twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x002A83B0 and
// that calls the functions of an object's own: something given back to the screen. It's built with -G8, and in a file of
// its own.

#include "ps2.h"

/** one of the functions of an object's own, in the table the object names: how far on from the object the part it's of
 *  starts, and where it is */
typedef struct { short move, unused; void *code; } own;
#define OWN_GIVEN(object, table, n, gives, takes, given) ((gives (*)(void *, takes))(table)[n].code)((char *)(object) + (table)[n].move, given)

typedef struct { own *table; } screen;
// This is of another file of the original's, so its assembler didn't know it's small and reached it by its whole
// address, and not by its distance from $gp. The one `match` runs is told the size by the compiler, so here it's told
// another. A Dreamport's own build has none of it.
#ifdef MATCHING
#define ELSEWHERE(name) asm(".extern " #name ", 16");
#else
#define ELSEWHERE(name)
#endif
ELSEWHERE(screen_003D041C)
extern screen *screen_003D041C;

/** 0x002A83B0: what an object keeps at 20 given back to the screen it's of */
void give_back_002A83B0(int *object) {
  screen *of = screen_003D041C;
  OWN_GIVEN(of, of->table, 16, void, int, object[5]);
  object[5] = 0;
}
