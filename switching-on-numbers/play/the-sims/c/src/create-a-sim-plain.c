// Twins of the functions of The Sims's boot program, SLUS_205.73, that making a Sim for Get a Life is the first part to
// run, as in create-a-sim.c: small ones that call nothing, each named by its address in the comment above it.
//
// The original's makers built this part with nothing optimised, unlike the rest, so it's in a file of its own, which
// `match` builds the same way.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned long long u64;

// what the list of an object holds, as far as these twins read it
typedef struct entry { u32 at_0, next, at_8, at_12, at_16; } entry;

/** 0x00298838: the first entry of an object's list at 72 whose word at 16 is a value, or 0 */
entry *find_at_16_00298838(register const u32 *object, u32 value) {
  entry *at = (entry *)object[18];
  while (at != 0) {
    if (at->at_16 == value) break;
    at = (entry *)at->next;
  }
  return at;
}

/** 0x002988C0: whether an entry's word at 12 or 8 is set, or the entry is the one at an object's 76 */
int in_list_002988C0(register const u32 *object, const entry *at) {
  return at->at_12 != 0 || at->at_8 != 0 || (u32)at == object[19];
}

/** 0x00299290: an entry put first in an object's list at 8 */
void put_first_00299290(register u32 *object, register u32 *entry) {
  u32 *first = entry;
  first[0] = object[2];
  object[2] = (u32)first;
}

/** 0x002E7118: 64 bits put in an object at 48 past the cache, and read back from there through it */
void set_past_cache_002E7118(register u32 *object, const u64 *value) {
  u64 *at = (u64 *)(object + 12);
  volatile u64 *past = (volatile u64 *)((u32)at | 0x20000000);
  *at = (*past = *value, *past);
}
