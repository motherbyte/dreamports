// More twins of the functions of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run:
// small ones that call nothing, each named by its address in the comment above it, with every value it uses where the
// console keeps it, as games/the-sims/proof/addresses.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef short s16;

// values and tables these twins reach by their addresses, named by where the original has them
extern const char table_003BEDB8[], table_003CCD68[], table_003B7FD0[], value_003D01FC[], table_003B8220[];
extern u32 *value_004D4398;
extern u32 value_004DBB00[];
extern u32 *value_003A5BDC;
extern int value_003AB440;
extern const u32 table_003890A8[], table_003890B8[];

/** 0x002753E0: an object's first word set to the table at 0x003BEDB8 and its next two cleared, and the object given back */
u32 *start_002753E0(u32 *object) {
  object[1] = 0;
  object[0] = (u32)table_003BEDB8;
  object[2] = 0;
  return object;
}

/** 0x0027AB30: an object's first word cleared, and 1 */
int clear_first_0027AB30(u32 *object) {
  if (object[0] != 0) object[0] = 0;
  return 1;
}

/** 0x00283708: an object's word at 36 less its word at 88, and no less than 0 */
int less_at_36_00283708(const int *object) {
  int value = object[9] - object[22];
  if (value < 0) return 0;
  return value;
}

/** 0x00283728: an object's word at 36 and its word at 88 together, and no more than 25 */
int more_at_36_00283728(const int *object) {
  int value = object[9] + object[22];
  if (value >= 26) return 25;
  return value;
}

/** 0x00283748: an object's word at 40 less its word at 84, and no less than 0 */
int less_at_40_00283748(const int *object) {
  int value = object[10] - object[21];
  if (value < 0) return 0;
  return value;
}

/** 0x00283768: an object's word at 40 and its word at 84 together, and no more than 13 */
int more_at_40_00283768(const int *object) {
  int value = object[10] + object[21];
  if (value >= 14) return 13;
  return value;
}

/** 0x00294E60: an object's first four bytes set to 127, and the object given back */
u8 *all_127_00294E60(u8 *object) {
  object[0] = 127;
  object[3] = 127;
  object[2] = 127;
  object[1] = 127;
  return object;
}

/** 0x002FB500: an object's word at 32 set to 100, its word at 28 to -1, and its words at 24 and 36 cleared */
void start_002FB500(int *object) {
  object[8] = 100;
  object[7] = -1;
  object[6] = 0;
  object[9] = 0;
}

/** 0x00340120: a number without its sign */
float without_sign_00340120(float value) {
  union {
    float number;
    u32 bits;
  } both;
  both.number = value;
  both.bits &= 0x7FFFFFFF;
  return both.number;
}

/** 0x001FB600: an object's word at 4 one more, when its first word is set, and 1 */
int count_at_4_001FB600(u32 *object) {
  if (object[0] != 0) object[1] = object[1] + 1;
  return 1;
}

/** 0x00267C10: an object's first three bytes set from another's, and the object given back */
u8 *copy_three_bytes_00267C10(u8 *object, const u8 *other) {
  object[0] = other[0];
  object[1] = other[1];
  object[2] = other[2];
  return object;
}

/** 0x00279910: how two values compare, kept in an object: less at 460, the same at 452 and more at 456 */
void compare_00279910(int *object, int first, int second) {
  object[115] = first < second;
  object[113] = first == second;
  object[114] = second < first;
}

/** 0x00295DC0: where a cell of an object's table at 60 is, 1008 bytes a row and 72 a cell */
u32 cell_00295DC0(const u32 *object, u32 row, u32 cell) { return object[15] + row * 1008 + cell * 72; }

/** 0x002A0DE8: an object's 12 bytes from 24 set from another's first 12 */
void copy_twelve_at_24_002A0DE8(u8 *object, const u8 *other) {
  u8 kept[12];
  int i;
  for (i = 0; i < 12; i++) kept[i] = other[i];
  for (i = 0; i < 12; i++) object[24 + i] = kept[i];
}

/** 0x002BC2A8: an object put first in the list kept at 0x004D4398, when there is one */
void put_first_002BC2A8(u32 *object) {
  if (object == 0) return;
  object[0] = (u32)value_004D4398;
  value_004D4398 = object;
}

/** 0x0031D580: an object's first word set to the table at 0x003CCD68 and its words at 20, 24 and 28 cleared, and the object given back */
u32 *start_0031D580(u32 *object) {
  object[5] = 0;
  object[0] = (u32)table_003CCD68;
  object[7] = 0;
  object[6] = 0;
  return object;
}

/** 0x00280FC8: an object's word at 24 less 512, as a 1024th */
float part_of_1024_00280FC8(const int *object) { return ee_mul(ee_from_int(object[6] - 512), 0.0009765625f); }

/** 0x00295DE0: an object's first word set, and its words at 4, 8, 12, 20, 24 and 28 cleared, and the object given back */
u32 *start_00295DE0(u32 *object, u32 value) {
  object[0] = value;
  object[1] = 0;
  object[2] = 0;
  object[3] = 0;
  object[5] = 0;
  object[6] = 0;
  object[7] = 0;
  return object;
}

/** 0x00342C58: whether a number's bits, without its sign, are past infinity's */
u32 past_infinity_00342C58(float value) {
  union {
    float number;
    u32 bits;
  } both;
  both.number = value;
  return (0x7F800000 - (both.bits & 0x7FFFFFFF)) >> 31;
}

/** 0x0034F7C0: the four words at 0x004DBB00 started with a value, and where they are */
u32 *start_0034F7C0(u32 value) {
  value_004DBB00[0] = value;
  value_004DBB00[2] = (u32)(value_004DBB00 + 4);
  value_004DBB00[1] = 0;
  value_004DBB00[3] = (u32)(value_004DBB00 + 4);
  return value_004DBB00;
}

/** 0x001BD1B8: an object's word at 8 set to 1, and its words at 0, 4, 12, 272, 276 and 280 and its 16 bits at 16 cleared */
void start_001BD1B8(u32 *object) {
  object[70] = 0;
  object[2] = 1;
  object[0] = 0;
  object[1] = 0;
  object[3] = 0;
  *(s16 *)(object + 4) = 0;
  object[68] = 0;
  object[69] = 0;
}

/** 0x00206F60: an object's first word set to the table at 0x003B7FD0, its word at 12 to where 0x003D01FC is, and its words at 4 and 8 cleared, and the object given back */
u32 *start_00206F60(u32 *object) {
  object[3] = (u32)value_003D01FC;
  object[0] = (u32)table_003B7FD0;
  object[1] = 0;
  object[2] = 0;
  return object;
}

/** 0x00300708: an object's word at 32 kept on its pile from 36, counted at 76, and set to another's word at 4 */
void keep_and_set_00300708(u32 *object, const u32 *other) {
  u32 count = object[19];
  u32 kept = object[8];
  *(u32 *)((char *)object + (count << 2) + 36) = kept;
  object[19] = count + 1;
  object[8] = other[1];
}

/** 0x0032CAA8: 1 over the most a number of bits can hold */
float one_over_most_0032CAA8(u32 unused, u32 bits) { return ee_div(1.0f, ee_from_int((1 << (bits & 31)) - 1)); }

/** 0x00117BE8: an object's 13 bytes from 13413 set, one at a time, from the 13 before them */
void copy_thirteen_00117BE8(u8 *object) {
  u8 *to = object + 13413;
  u32 i = 0;
  do {
    to[0] = to[-13];
    i++;
    to++;
  } while (i < 13);
}

/** 0x0019B0A8: an object's first eight words cleared, the last first */
void clear_eight_0019B0A8(u32 *object) {
  int i;
  for (i = 7; i >= 0; i--) object[i] = 0;
}

/** 0x002836D8: a hundredth of an object's word at 1564 times the word at 12 of what its word at 20 points to */
int hundredth_002836D8(const int *object) {
  const int *inner = (const int *)object[5];
  int scale = object[391];
  return (int)((u32)inner[3] * (u32)scale) / 100;
}

/** 0x0032BC58: whether a bit is set in the bits an object's first word points to */
u32 bit_0032BC58(const u32 *object, u32 bit) {
  const u32 *bits = (const u32 *)object[0];
  return (bits[bit >> 5] & (1u << (bit & 31))) != 0;
}

/** 0x0032CA78: 1 over the most one less than a number of bits can hold */
float one_over_most_0032CA78(u32 unused, u32 bits) { return ee_div(1.0f, ee_from_int((1 << ((bits - 1) & 31)) - 1)); }

/** 0x0023E100: an object's word at 1660 more by the words at 60 and 64 of what another's word at 8 points to, when it points to any */
void add_two_0023E100(u32 *object, const u32 *other) {
  const u32 *inner = (const u32 *)other[2];
  u32 sum;
  if (inner == 0) return;
  sum = object[415] + inner[15];
  object[415] = sum;
  sum = sum + inner[16];
  object[415] = sum;
}

/** 0x00343E98: the next random number, from the word at 88 of what 0x003A5BDC points to */
u32 random_00343E98(void) {
  u32 *state = value_003A5BDC;
  u32 next = state[22] * 0x41C64E6D + 12345;
  state[22] = next;
  return next & 0x7FFFFFFF;
}

/** 0x00136388: how many times a value halves before it's 1 */
int halvings_00136388(int value) {
  int count = 0;
  if (value == 1) return 0;
  do {
    value = value / 2;
    count++;
  } while (value != 1);
  return count;
}

/** 0x00208920: an object started from another's three numbers from 4, with the table at 0x003B8220 at 16 and -1 at 12, and the object given back */
u32 *start_00208920(u32 *object, const u32 *other) {
  object[4] = (u32)table_003B8220;
  object[0] = other[1];
  object[1] = other[2];
  {
    u32 third = other[3];
    object[3] = 0xFFFFFFFF;
    object[2] = third;
  }
  return object;
}

/** 0x00213C70: an object started with four values, the rest of it cleared, and the object given back */
u32 *start_00213C70(u32 *object, u32 first, u32 second, u32 fourth, int at_16) {
  object[0] = first;
  object[1] = second;
  object[3] = fourth;
  *(s16 *)(object + 4) = (s16)at_16;
  object[2] = 0;
  object[5] = 0;
  object[6] = 0;
  object[7] = 0;
  object[8] = 0;
  object[10] = 0;
  object[11] = 0;
  return object;
}

/** 0x00252640: a number of words set to the one a value is at, and where they end */
u32 *fill_words_00252640(u32 *to, u32 count, const u32 *value) {
  while (count != 0) {
    *to = *value;
    to++;
    count--;
  }
  return to;
}

/** 0x00262290: where one of an object's words from its word at 36 to its word at 40 is, or 0 when there's none */
u32 entry_00262290(const int *object, int index) {
  int first;
  if (index < 0) return 0;
  first = object[9];
  if (index < ((object[10] - first) >> 2)) return (u32)first + ((u32)index << 2);
  return 0;
}

/** 0x00262838: a number of words set to the one a value is at, and where they end */
u32 *fill_words_00262838(u32 *to, u32 count, const u32 *value) {
  while (count != 0) {
    *to = *value;
    to++;
    count--;
  }
  return to;
}

/** 0x0028D2B0: a number of words set to the one a value is at, and where they end */
u32 *fill_words_0028D2B0(u32 *to, u32 count, const u32 *value) {
  while (count != 0) {
    *to = *value;
    to++;
    count--;
  }
  return to;
}

/** 0x0028D798: a number of words set to the one a value is at, and where they end */
u32 *fill_words_0028D798(u32 *to, u32 count, const u32 *value) {
  while (count != 0) {
    *to = *value;
    to++;
    count--;
  }
  return to;
}

/** 0x002B75D8: 1.38 when the word at 0x003AB440 is 1, and 1.31 when it isn't */
float scale_002B75D8(void) {
  if (value_003AB440 == 1) return 1.38f;
  return 1.31f;
}

/** 0x00213CA8: an object cleared, with 2 at its word at 12, and the object given back */
u32 *start_00213CA8(u32 *object) {
  object[0] = 0;
  object[3] = 2;
  object[1] = 0;
  object[2] = 0;
  *(s16 *)(object + 4) = 0;
  object[5] = 0;
  object[6] = 0;
  object[7] = 0;
  object[8] = 0;
  object[10] = 0;
  object[11] = 0;
  return object;
}

/** 0x002499B8: which of the four words at 0x003890A8 a value is, or -1 */
int which_of_four_002499B8(u32 value) {
  int i = 0;
  do {
    if (table_003890A8[i] == value) return i;
    i++;
  } while (i < 4);
  return -1;
}

/** 0x002499F0: which of the six words at 0x003890B8 a value is, or -1 */
int which_of_six_002499F0(u32 value) {
  int i = 0;
  do {
    if (table_003890B8[i] == value) return i;
    i++;
  } while (i < 6);
  return -1;
}

/** 0x00263090: an object's first 24 bytes set from another's, and the object given back */
u8 *copy_24_bytes_00263090(u8 *object, const u8 *other) {
  u8 kept[24];
  int i;
  for (i = 0; i < 24; i++) kept[i] = other[i];
  for (i = 0; i < 24; i++) object[i] = kept[i];
  return object;
}

/** 0x00320B58: an object's four numbers set to another's, each times a scale, and the object given back */
float *scaled_00320B58(float *object, const float *other, float scale) {
  float fourth = ee_mul(scale, other[3]);
  float first = ee_mul(scale, other[0]);
  float second = ee_mul(scale, other[1]);
  float third = ee_mul(scale, other[2]);
  object[3] = fourth;
  object[0] = first;
  object[1] = second;
  object[2] = third;
  return object;
}

/** 0x002A5E50: the words at 20 of an object's entries, 24 bytes each from its word at 56 and as many as its word at 60, added up */
u32 sum_at_20_002A5E50(const int *object) {
  int count = object[15];
  u32 sum = 0;
  const u32 *entry;
  if (count <= 0) return 0;
  entry = (const u32 *)(object[14] + 20);
  do {
    sum += *entry;
    count--;
    entry += 6;
  } while (count != 0);
  return sum;
}

/** 0x002C5F50: an object's first four words cleared and its word at 16 set to 1, and the object given back */
u32 *start_002C5F50(u32 *object) {
  u32 *pair = object;
  int i;
  for (i = 0; i < 2; i++) {
    pair[1] = 0;
    pair[0] = 0;
    pair += 2;
  }
  object[4] = 1;
  return object;
}

