// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run to turn a double
// into a float and a float into a double, which the console hasn't got: each takes its number apart and leaves the rest
// to the functions that work with parts. Each is named by its address in the comment above it.

typedef unsigned int u32;
typedef unsigned long long u64;

/** a double taken apart */
typedef struct {
  u32 kind;
  u32 negative;
  int power;
  u64 fraction;
} parts;

/** a float taken apart */
typedef struct {
  u32 kind;
  u32 negative;
  int power;
  u32 fraction;
} float_parts;

// how many more bits a double's fraction has than a float's, once both are taken apart
#define MORE 30

// twins in the version's other files that these call
void unpack_001EFEF0(const u64 *from, parts *into);
u64 made_001F0A30(u32 kind, u32 negative, int power, u64 fraction);
void apart_001F0BC8(const float *from, float_parts *to);
float together_001F1628(u32 kind, u32 negative, int power, u32 fraction);

/** 0x001F0A60: a double made a float, with the lowest bit of its fraction set when any that no longer fits was */
float to_float_001F0A60(u64 number) {
  parts from;
  u32 fraction;
  unpack_001EFEF0(&number, &from);
  fraction = from.fraction >> MORE;
  if (from.fraction & (((u64)1 << MORE) - 1)) fraction |= 1;
  return together_001F1628(from.kind, from.negative, from.power, fraction);
}

/** 0x001F1658: a float made a double */
u64 to_double_001F1658(float number) {
  float_parts from;
  apart_001F0BC8(&number, &from);
  return made_001F0A30(from.kind, from.negative, from.power, (u64)from.fraction << MORE);
}
