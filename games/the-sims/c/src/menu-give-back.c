// The twin of a function of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run, named by
// its address in the comment above it, with the word it reaches where the console keeps it, as
// games/the-sims/proof/addresses.json names it.
//
// The original reaches the word it reads from one place it keeps in a register, so it's in a file of its own, which
// `match` builds the same way.

typedef unsigned int u32;

// the heap pieces are given back to, or 0 before there is one
extern u32 value_003CFC30;

// the twin in logos-memory.c that this calls
u32 give_back_00327130(u32 in, void *piece);

/** 0x00155440: a piece given back to the heap at 0x003CFC30, when there is one */
void give_back_00155440(void *piece) {
  if (value_003CFC30 != 0) give_back_00327130(value_003CFC30, piece);
}
