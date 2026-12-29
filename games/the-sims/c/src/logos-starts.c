// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run to start things:
// the program's list of its parts and an object of many lists. Each is named by its address in the comment above it,
// with what it reaches where the console keeps it, as games/the-sims/c/proof/addresses/logos-starts.json names it.

typedef unsigned int u32;

/** a part of the program, in the list 0x001F3258 puts it at the start of */
typedef struct listed {
  u32 from;
  u32 to;
  u32 first;
  u32 sorted;
  u32 count;
  struct listed *next;
} listed;

/** a list's three words */
typedef struct { u32 words[3]; } list;

extern listed *list_003D3948;

/** 0x001F3258: a part of the program put at the start of the list at 0x003D3948, with where its entries start */
void put_first_001F3258(u32 first, listed *part) {
  part->next = list_003D3948;
  part->sorted = first;
  list_003D3948 = part;
  part->from = part->to = 0;
  part->count = 0;
  part->first = first;
}

// a list started, with nothing in it
#define START_LIST(at) ({ list *one = (at); one->words[0] = 0; one->words[1] = 0; one->words[2] = 0; one; })

/** 0x002018F8: an object's 32 lists started, each with nothing in it, and the object given back */
list *start_lists_002018F8(list *lists) {
  START_LIST(&lists[0]);
  START_LIST(&lists[1]);
  START_LIST(&lists[2]);
  START_LIST(&lists[3]);
  START_LIST(&lists[4]);
  START_LIST(&lists[5]);
  START_LIST(&lists[6]);
  START_LIST(&lists[7]);
  START_LIST(&lists[8]);
  START_LIST(&lists[9]);
  START_LIST(&lists[10]);
  START_LIST(&lists[11]);
  START_LIST(&lists[12]);
  START_LIST(&lists[13]);
  START_LIST(&lists[14]);
  START_LIST(&lists[15]);
  START_LIST(&lists[16]);
  START_LIST(&lists[17]);
  START_LIST(&lists[18]);
  START_LIST(&lists[19]);
  START_LIST(&lists[20]);
  START_LIST(&lists[21]);
  START_LIST(&lists[22]);
  START_LIST(&lists[23]);
  START_LIST(&lists[24]);
  START_LIST(&lists[25]);
  START_LIST(&lists[26]);
  START_LIST(&lists[27]);
  START_LIST(&lists[28]);
  START_LIST(&lists[29]);
  START_LIST(&lists[30]);
  START_LIST(&lists[31]);
  return lists;
}
