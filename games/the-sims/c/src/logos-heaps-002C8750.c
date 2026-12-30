// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x002C8750 and 0x002C8C98: the runs of 4096 bytes a heap hands out kept as many as asked for, and a piece taken from
// the first of a list of heaps with room for it. Each is named by its address in the comment above it.

typedef unsigned int u32;

/** a heap that keeps runs of 4096 bytes at its end: how many it has at 76, how many bytes it keeps after them at 80,
 *  the run last put on their list at 84, the piece they're in at 88, and where the heap's memory ends at 92 */
typedef struct {
  u32 before[18];
  u32 at_72, at_76, at_80, at_84, at_88, at_92;
} runs;

/** a heap given out as a piece of another, as logos-kept-002B2598.c lays a piece out */
typedef struct piece {
  u32 before[4];
  u32 at_16;
  u32 at_20;
  u32 power;
  struct piece *next, *back;
} piece;

/** the object whose list of pieces these move within, which these only hand on */
typedef struct pieces pieces;

// twins in the version's other files that these call. The original's zero_003273A0 is given two values it never
// looks at, which the compiler that matches the original's bytes needs to see; where a twin is built without it, its
// own declaration, taking nothing, is the one used.
#ifdef MATCHING
int zero_003273A0(void *all, int value);
#else
int zero_003273A0(void);
#endif
u32 give_back_00327130(void *in, void *piece);
void *take_at_00326C08(void *in, void *piece, u32 size);
void *take_00326A10(void *in, u32 size, u32 multiple);
void move_piece_002C8BB8(pieces *object, piece *one);

/** 0x002C8750: the runs of 4096 bytes the heap hands out made as many as asked for, when not already that many: the
 *  old piece given back, the new one taken from the end, the runs added one by one on the list, and 1 when done or 0
 *  when there's no room */
int grow_002C8750(runs *object, u32 many) {
  if (many == object->at_76) return 1;
  else {
#ifdef MATCHING
    int saved = zero_003273A0(object, 0);
#else
    int saved = zero_003273A0();
#endif
    u32 size;
    char *piece;
    give_back_00327130(object, (void *)object->at_88);
    size = object->at_80 + (many << 12);
    piece = (char *)take_at_00326C08(object, (void *)(object->at_92 - size), size);
    if (piece) {
      u32 at = object->at_76;
      if (at < many) {
        char *one = piece;
        do {
          u32 before = object->at_84;
          at++;
          *(u32 *)one = before;
          object->at_84 = (u32)one;
          one += 4096;
        } while (at < many);
      }
      object->at_76 = many;
      many = 1;
      // an empty asm keeps the store of the piece after the flag is set, as the original's order has them
#ifdef MATCHING
      __asm__("" : : "r"(piece));
#endif
      object->at_88 = (u32)piece;
    } else {
      size = object->at_80 + (object->at_76 << 12);
      take_at_00326C08(object, (void *)(object->at_92 - size), size);
      many = 0;
    }
#ifdef MATCHING
    zero_003273A0(object, saved);
#else
    (void)saved;
    zero_003273A0();
#endif
    return many;
  }
}

/** 0x002C8C98: a piece taken from the first heap of a list with room for it, each heap whose size changed moved to the
 *  list for its new size, and 0 when none has room */
void *take_from_002C8C98(pieces *object, piece **list, u32 size, u32 multiple) {
  piece *one = *list;
  while (one) {
    piece *next = one->back;
    u32 had = one->at_16;
    void *got = take_00326A10(one, size, multiple);
    if (got) return got;
    if (one->at_16 != had) move_piece_002C8BB8(object, one);
    one = next;
  }
  return 0;
}
