// Twins of functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x002C3BB8 and
// 0x002C93D8: a list told of, by a function each on it has of its own, and one counted. Each is named by its address in
// the comment above it.

#include "ps2.h"

typedef unsigned int u32;

/** one of the functions of an object's own, in the table the object names: how far on from the object the part it's of
 *  starts, and where it is */
typedef struct { short move, unused; void *code; } own;
#define OWN(object, table, n, gives) ((gives (*)(void *))(table)[n].code)((char *)(object) + (table)[n].move)

typedef struct listed { own *table; u32 between[46]; struct listed *next; } listed;
typedef struct { u32 before[8]; listed *first; } list;

/** 0x002C3BB8: each on an object's list told, by the 25th of its own functions, which may take it off */
void tell_all_002C3BB8(list *object) {
  listed *each = object->first, *next;
  while (each) {
    next = each->next;
    OWN(each, each->table, 24, void);
    each = next;
  }
}

typedef struct link { struct link *next; } link;
typedef struct { u32 before[21]; link *first; } linked;

/** 0x002C93D8: how many are on an object's list */
int count_002C93D8(linked *object) {
  link *each = object->first;
  int many = 0;
  while (each) {
    each = each->next;
    many++;
  }
  return many;
}
