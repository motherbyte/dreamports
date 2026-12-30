// The twin of a function of The Sims's boot program, SLUS_205.73, that making a Sim for Get a Life runs at 0x001553D0
// and that calls another, already made: a piece taken from the heap at 0x003CFC30 when there is one.

typedef unsigned int u32;

// the heap pieces are taken from, or 0 before there is one
extern u32 value_003CFC30;

// the twin in logos-named-0031B888.c that this calls
void *take_00326A10(u32 heap, u32 size, u32 multiple);

/** 0x001553D0: a piece of that size taken from the heap at 0x003CFC30, rounded to a multiple of 4, or 0 when there is
 *  no heap */
void *take_piece_001553D0(u32 size) {
  if (value_003CFC30 != 0) return take_00326A10(value_003CFC30, size, 4);
  return 0;
}
