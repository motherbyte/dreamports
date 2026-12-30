// Twins of seven functions of The Sims's boot program, SLUS_205.73, that move a run of 16-, 20- or 8-byte entries
// forwards or backwards: each is named by its address in the comment above it.

typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;

/** 16 bytes moved together, four bytes at a time */
typedef struct { u64 first, second; } __attribute__((packed, aligned(4))) sixteen;

/** 20 bytes moved together: two doubles and a word, four bytes at a time */
typedef struct {
  u64 first, second;
  u32 last;
} __attribute__((packed, aligned(4))) twenty;

/** 8 bytes moved together, four bytes at a time */
typedef struct { u64 only; } __attribute__((packed, aligned(4))) eight;

/** 0x00200C80: 16-byte entries moved backwards from between two places to end at a third, and where the last went */
u8 *copy_back_16_00200C80(u8 *first, u8 *end, u8 *result) {
  while (first != end) {
    result -= 16;
    end -= 16;
    *(sixteen *)result = *(const sixteen *)end;
  }
  return result;
}

// The entries going forwards are put in a place of their own before the places move on, so the original keeps the
// places of the entry before the move in registers of their own each time round.
#define MOVE_ON(type) \
  while (first != end) { \
    type *to = (type *)result; \
    const type *from = (const type *)first; \
    first++; \
    result++; \
    *to = *from; \
  } \
  return result;

/** 0x00200CC0: 16-byte entries moved forwards from between two places to a third, and where they end */
sixteen *copy_16_00200CC0(sixteen *first, sixteen *end, sixteen *result) {
  MOVE_ON(sixteen)
}

/** 0x00200F00: 20-byte entries moved backwards from between two places to end at a third, and where the last went */
u8 *copy_back_20_00200F00(u8 *first, u8 *end, u8 *result) {
  while (first != end) {
    result -= 20;
    end -= 20;
    *(twenty *)result = *(const twenty *)end;
  }
  return result;
}

/** 0x00200F48: 20-byte entries moved forwards from between two places to a third, and where they end */
twenty *copy_20_00200F48(twenty *first, twenty *end, twenty *result) {
  MOVE_ON(twenty)
}

/** 0x002013D8: 8-byte entries moved backwards from between two places to end at a third, and where the last went */
u8 *copy_back_8_002013D8(u8 *first, u8 *end, u8 *result) {
  while (first != end) {
    result -= 8;
    end -= 8;
    *(eight *)result = *(const eight *)end;
  }
  return result;
}

/** 0x00201408: 8-byte entries moved forwards from between two places to a third, and where they end */
eight *copy_8_00201408(eight *first, eight *end, eight *result) {
  MOVE_ON(eight)
}

/** 0x00201638: 16-byte entries moved forwards from between two places to a third, and where they end */
sixteen *copy_16_00201638(sixteen *first, sixteen *end, sixteen *result) {
  MOVE_ON(sixteen)
}
