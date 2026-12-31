// Twins of three functions of The Sims's boot program, SLUS_205.73, that give memory back to the game's heap of pages,
// between 0x002C85A8 and 0x002C991C: a page given up, one none of whose pieces is used any more taken from its list, and
// a piece given back to the heap. With give_back_002C9138 in logos-pages-002C90D0.c they call each other in a circle, as
// a page given up can itself be given back. Each is named by its address in the comment above it, with what they reach
// where the console keeps it, as games/the-sims/c/proof/addresses/logos-pages-002C85A8.json names it.

typedef unsigned int u32;

/** a page of 4,096 bytes, in a list of the pages with as much room */
typedef struct page {
  u32 before[6];
  int power;
  struct page *next, *back;
} page;

/** the last and the first of a list of pages */
typedef struct { page *last, *first; } kept;

/** the heap, with its pages in use in a list for each power of two */
typedef struct { u32 before[24]; kept lists[12]; } heap;

// the game's heap
extern heap heap_003922C0;

// what says a page is given up, and that its memory is given back too
#define GIVE_BACK 1
#define GIVEN_UP 2

// how many lists would fill what's before the first
#define LISTS 12

// twins in the version's other files that these call
void free_page_002C90D0(heap *in, void *one);
u32 give_back_002C9138(heap *in, void *piece);

u32 give_back_002C98F8(void *piece);

/** 0x002C85A8: a page given up, and its memory given back when asked to */
void give_up_002C85A8(page *one, int how) {
  if (how & GIVE_BACK) give_back_002C98F8(one);
}

/** 0x002C8AD8: a page taken from its list, given up and put with the free ones */
void drop_page_002C8AD8(heap *in, page *one) {
  kept *list = (kept *)(one->power * (int)sizeof *list + (u32)in);
  list += LISTS;
  if (list->last == one) list->last = one->back;
  else one->next->back = one->back;
  if (list->first == one) list->first = one->next;
  else one->back->next = one->next;
  give_up_002C85A8(one, GIVEN_UP);
  free_page_002C90D0(in, one);
}

/** 0x002C98F8: a piece of memory given back to the game's heap, and how big it was */
u32 give_back_002C98F8(void *piece) { return give_back_002C9138(&heap_003922C0, piece); }
