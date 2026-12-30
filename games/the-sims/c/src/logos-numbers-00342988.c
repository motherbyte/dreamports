// The twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x00342988
// and that calls another, already made: a 64-bit number of an object's at 8 compared with itself, and 0 given back.

typedef unsigned int u32;
typedef unsigned long long u64;

/** an object with a 64-bit number at 8 */
typedef struct { u32 before; u64 number; } numbered;

// the twin in logos-sums.c that this calls
int compare_001F07B8(u64 one, u64 other);

/** 0x00342988: a 64-bit number of an object's at 8 compared with itself, and 0 given back */
int same_00342988(const numbered *object) {
  compare_001F07B8(object->number, object->number);
  return 0;
}
