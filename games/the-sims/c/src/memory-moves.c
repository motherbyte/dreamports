// The twin of the function of The Sims's boot program, SLUS_205.73, that moves a stretch of memory: the C library its
// makers were given, with the console's 128-bit loads and stores. It's named by its address in the comment above it.
//
// It comes out as the original's own bytes, so its lines are in the order and shape the compiler needs for that. An
// empty __asm__ writes no instruction: it keeps a value in a register of its own, where the compiler would have made
// it a constant or shared it with another.

typedef unsigned int u32;
typedef unsigned long long u64;
typedef unsigned int u128 __attribute__((mode(TI)));

// a value kept in its own register; a register taken and given back, so what's between uses another; two kept at once
#define HELD(value) __asm__("" : "=r"(value) : "0"(value))
#define TAKEN(value) __asm__("" : "=r"(value))
#define GIVEN(value) __asm__("" : : "r"(value))
#define BOTH_HELD(one, other) __asm__("" : "=r"(one), "=r"(other) : "0"(one), "1"(other))

/** 0x00343208: a stretch of memory moved, right even where the two places overlap, and where it went given back: from
 *  its end when it goes into itself further on, and otherwise 32 bytes at a time, then 8, then one */
void *move_00343208(char *to, const char *from, int left) {
  char *first = to, *place, *at;
  int none, last;
  HELD(first);
  place = first;
  if (from < place && (at = (char *)from + left, place < at)) {
    none = -1;
    BOTH_HELD(none, at);
    place += left;
    from = at;
    left--;
    if (left == none) goto out;
    last = none;
  again:
    *--place = *--from;
    if (--left != last) goto again;
    return first;
  } else {
    if ((u32)left >= 32 && !(((u32)from | (u32)place) & 15)) {
      u128 some, more;
      u32 few, other;
      at = place;
      do {
        TAKEN(other);
        some = *(const u128 *)from;
        left -= 32;
        from += 16;
        few = (u32)left < 32;
        HELD(other);
        GIVEN(other);
        *(u128 *)at = some;
        at += 16;
        more = *(const u128 *)from;
        from += 16;
        *(u128 *)at = more;
        at += 16;
      } while (!few);
      while ((u32)left >= 8) {
        *(u64 *)at = *(const u64 *)from;
        from += 8;
        at += 8;
        left -= 8;
      }
      place = at;
    }
    left--;
    HELD(left);
    none = -1;
    HELD(none);
    if (left != none) {
      last = none;
      do *place++ = *from++;
      while (--left != last);
    }
  }
out:
  return first;
}
