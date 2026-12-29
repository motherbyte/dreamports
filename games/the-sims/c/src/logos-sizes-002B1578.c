// A twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run, that works with
// floats and calls another, already made: the nearest of some sizes chosen. It's named by its address in the comment
// above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-sizes-002B1578.json names it.

#include "ps2.h"

typedef unsigned int u32;

/** something made for one size */
typedef struct { u32 at_0; int size; } sized;

/** a list of them */
typedef struct link { sized *one; u32 at_4; struct link *next; } link;

/** an object with such a list, the one chosen from it, and the size asked for */
typedef struct { u32 before[6]; link *list; u32 between[11]; float down, across; sized *chosen; } chooser;

// what a size down is multiplied by, and what one across is divided by after that, when it isn't 0
extern float across_003D03F8, down_003D03FC;

// a twin in another of the version's files that this calls
float without_sign_00340120(float value);

/** 0x002B1578: the size asked for kept, each way times what the game keeps for it, and, when that's asked too, the
 *  nearest one of the object's list chosen: one of that very size ends the search, a smaller one only takes the place of
 *  one smaller still, and a bigger one that of any further off, or of a smaller one when it's at most twice the size */
void choose_size_002B1578(chooser *object, int choose, float down, float across) {
  down = ee_mul(down, down_003D03FC);
  if (!ee_c_eq(across_003D03F8, 0.0f)) across = ee_mul(across, ee_div(down_003D03FC, across_003D03F8));
  if (choose) {
    float nearest = 0.0f;
    sized *chosen = 0;
    link *each;
    for (each = object->list; each; each = each->next) {
      sized *one = each->one;
      float over = ee_sub(ee_from_int(one->size), down);
      int nearer;
      if (ee_c_eq(over, 0.0f)) {
        chosen = one;
        break;
      }
      if (!chosen) nearer = 1;
      else if (ee_c_lt(over, 0.0f)) nearer = ee_c_lt(nearest, over);
      else if (ee_c_lt(without_sign_00340120(over), without_sign_00340120(nearest))) nearer = 1;
      else nearer = ee_c_lt(nearest, 0.0f) && ee_c_le(ee_div(ee_from_int(one->size), down), 2.0f);
      if (nearer) {
        nearest = over;
        chosen = one;
      }
    }
    object->chosen = chosen;
  }
  object->down = down;
  object->across = across;
}
