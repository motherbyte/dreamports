// Twins of two functions of The Sims's boot program, SLUS_205.73, that give memory back to the game's heap of pages,
// between 0x002C90D0 and 0x002C9290: a page put with the free ones, and a piece given back to the page it was taken
// from. Each is named by its address in the comment above it, with what they reach where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-pages-002C90D0.json names it. The original reaches one value by its distance
// from the console's global pointer, so this file is built the way games/the-sims/proof/stretches/002C90D0.json says.

typedef unsigned int u32;

/** a page of 4,096 bytes, itself a heap whose pieces are all in it: its first and last blocks, and how much
 *  room it has */
typedef struct page {
  u32 before[2];
  struct block { struct block *behind; u32 whole; } *first;
  struct block *last;
  u32 room;
} page;

/** a lock, as logos-locks-0034E780.c lays it out */
typedef struct { u32 unknown[6]; } lock;

/** the heap: a lock for its pieces, one for its free pages, the first of those, and where the pages start */
typedef struct {
  u32 before[6];
  lock pieces, pages;
  u32 at_72, at_76, at_80;
  void *free;
  u32 start;
} heap;

// whether more than one thread may use the heap, so that it's locked first
extern volatile int shared_003D0460;

// how big a page is, and how long to wait for a lock
#define PAGE 4096
#define FOREVER 0xFFFFFFFF

// twins in the version's other files that these call
int lock_00323068(lock *one, u32 wait);
int unlock_00323088(lock *one);
u32 give_back_00327130(void *in, u32 piece);
void move_piece_002C8BB8(heap *in, page *one);
void drop_page_002C8AD8(heap *in, page *one);

/** 0x002C90D0: a page put first of the heap's free ones */
void free_page_002C90D0(heap *in, void *one) {
  if (shared_003D0460) lock_00323068(&in->pages, FOREVER);
  *(void **)one = in->free;
  in->free = one;
  if (shared_003D0460) unlock_00323088(&in->pages);
}

/** 0x002C9138: a piece of memory given back, and how big it was: a whole page goes with the free ones, a piece of a
 *  page back to its page, which goes too when that was its last, and any other, before the pages start, back to the
 *  heap itself; 0 for no piece */
u32 give_back_002C9138(heap *in, u32 piece) {
  u32 size;
  if (!piece) return 0;
  if (piece >= in->start) {
    if (piece % PAGE) {
      page *of = (page *)(piece & -PAGE);
      u32 room;
      int empty;
      struct block *first;
      if (shared_003D0460) lock_00323068(&in->pieces, FOREVER);
      room = of->room;
      size = give_back_00327130(of, piece);
      first = of->first;
      empty = 0;
      if (!first || ((first->whole & 1) && (struct block *)((u32)first + (first->whole >> 1)) == of->last)) empty = 1;
      if (empty) drop_page_002C8AD8(in, of);
      else if (of->room != room) move_piece_002C8BB8(in, of);
      if (shared_003D0460) unlock_00323088(&in->pieces);
      return size;
    }
    free_page_002C90D0(in, (void *)piece);
    piece = PAGE;
  } else {
    if (shared_003D0460) lock_00323068(&in->pieces, FOREVER);
    piece = give_back_00327130(in, piece);
    if (shared_003D0460) unlock_00323088(&in->pieces);
  }
  return piece;
}
