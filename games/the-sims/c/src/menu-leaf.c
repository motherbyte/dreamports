// More twins of the functions of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run:
// ones that walk a list or a run of values, and call nothing but twins already here, each named by its address in
// the comment above it, with every value it uses where the console keeps it, as
// games/the-sims/proof/addresses.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef signed char s8;
typedef short s16;

// what these twins reach by its address, named by where the original has it
extern const u32 table_003A1210[];

// twins in the version's other files that these call
void copy_thirteen_00117BE8(u8 *object);
void one_at_5972_002BFF90(u32 *object);
void set_rounded_at_12_0032BDD0(u32 *object, u32 value);

/** 0x001125D0: an object's 24 bytes at 224 set from those at 200, and then 0x00117BE8 for what its word at 88 points to */
void keep_24_001125D0(u8 *object) {
  u8 kept[24];
  int i;
  for (i = 0; i < 24; i++) kept[i] = object[200 + i];
  for (i = 0; i < 24; i++) object[224 + i] = kept[i];
  copy_thirteen_00117BE8((u8 *)*(u32 *)(object + 88));
}

/** 0x00207550: a text's bytes, up to its 0, written as 16 bit values, with a 0 after them */
void widen_00207550(u16 *to, const s8 *text) {
  if (*text != 0) {
    do {
      u16 letter = *(const u8 *)text;
      text++;
      *to = letter;
      to++;
    } while (*text != 0);
  }
  *to = 0;
}

/** 0x0023EF78: of the entries an object's words from 1600 to 1604 point to, the first whose first word is a value, or 0 */
u32 *with_first_0023EF78(const u32 *object, u32 value) {
  u32 **end = (u32 **)object[401];
  u32 **at = (u32 **)object[400];
  while (at != end) {
    u32 *entry = *at;
    if (entry[0] == value) return entry;
    at++;
  }
  return 0;
}

/** 0x00239820: the word at 4 of an object's entry of a number, counted from 1 among the words from where its word at 28 points up to its word at 32, or 0 when there's none */
u32 at_4_of_00239820(const u32 *object, int number) {
  const u32 *first;
  const u32 *entry;
  if (number <= 0) return 0;
  first = (const u32 *)object[7];
  if (((int)(object[8] - (u32)first) >> 2) < number) return 0;
  entry = (const u32 *)first[number - 1];
  if (entry == 0) return 0;
  return entry[1];
}

/** 0x00262250: whether a value is among the words from where an object's word at 36 points up to its word at 40 */
int has_00262250(const u32 *object, u32 value) {
  const u32 *end = (const u32 *)object[10];
  const u32 *at = (const u32 *)object[9];
  while (at != end) {
    if (*at == value) return 1;
    at++;
  }
  return 0;
}

/** 0x00263040: an object started: its word at 4 and its bytes at 18, 19, 20 and 22 set to 1, and the rest of its first 23 bytes cleared, and the object given back */
u8 *start_00263040(u8 *object) {
  object[22] = 1;
  *(u32 *)object = 0;
  *(u32 *)(object + 4) = 1;
  object[8] = 0;
  object[9] = 0;
  object[10] = 0;
  object[11] = 0;
  object[12] = 0;
  object[13] = 0;
  object[14] = 0;
  object[15] = 0;
  object[16] = 0;
  object[17] = 0;
  object[18] = 1;
  object[19] = 1;
  object[20] = 1;
  object[21] = 0;
  return object;
}

/** 0x0026A1C8: a text of 16 bit values copied up to its 0, with a 0 after it, and where it was copied to */
u16 *copy_wide_0026A1C8(u16 *to, const u16 *text) {
  u16 *at = to;
  u16 letter = *text;
  while (letter != 0) {
    *at = letter;
    text++;
    letter = *text;
    at++;
  }
  *at = 0;
  return to;
}

/** 0x0027AE18: an entry, when there is one, put first in the list an object keeps at 528, and the first of the object's 64 words that is the entry cleared */
void let_go_0027AE18(u32 *object, u32 *entry) {
  int i;
  if (entry != 0) {
    entry[0] = object[132];
    object[132] = (u32)entry;
  }
  if (object[0] == (u32)entry) {
    object[0] = 0;
    return;
  }
  for (i = 1; i < 64; i++) {
    if (object[i] == (u32)entry) {
      object[i] = 0;
      return;
    }
  }
}

/** 0x00288A80: whether either of a pair's two bytes is outside 1 to two less than an object's word at 20 */
int outside_00288A80(const int *object, const s8 *pair) {
  int limit = object[5] - 1;
  int first = pair[0];
  int second;
  if (first <= 0) return 1;
  if (!(first < limit)) return 1;
  second = pair[1];
  if (second <= 0) return 1;
  if (second < limit) return 0;
  return 1;
}

/** 0x0028BAC8: which of four kinds an object's 16 bit value at 20 is: 2 under 6, 3 at 6, 0 up to 17, 1 at 18 and 2 over it */
int kind_0028BAC8(const s16 *object) {
  int value = object[10];
  if (value < 6) return 2;
  if (value < 7) return 3;
  if (value < 18) return 0;
  if (18 < value) return 2;
  return 1;
}

/** 0x0028CDC0: of the entries an object's words from 4 to 8 point to, where the first whose word at 12 is a value is kept, or where they end */
u32 **where_at_12_0028CDC0(const u32 *object, u32 value) {
  u32 **end = (u32 **)object[2];
  u32 **at = (u32 **)object[1];
  while (at != end) {
    const u32 *entry = *at;
    if (entry[3] == value) break;
    at++;
  }
  return at;
}

/** 0x0029EA48: an object's 28 bytes at 120 set from another's first 28 */
void copy_28_at_120_0029EA48(u8 *object, const u8 *other) {
  u8 kept[28];
  int i;
  for (i = 0; i < 28; i++) kept[i] = other[i];
  for (i = 0; i < 28; i++) object[120 + i] = kept[i];
}

/** 0x002BACE0: an object's word at 188, as a number without a sign, over 16383 */
float part_of_16383_002BACE0(const u32 *object) {
  u32 value = object[47];
  float number;
  if ((int)value >= 0) {
    number = ee_from_int((int)value);
  } else {
    number = ee_from_int((int)((value & 1) | (value >> 1)));
    number = ee_add(number, number);
  }
  return ee_mul(number, 0x1.0004p-14f);
}

/** 0x002C0058: an object's number at 5968 set, and then 0x002BFF90 for it */
void set_at_5968_002C0058(u32 *object, float value) {
  *(float *)(object + 1492) = value;
  one_at_5972_002BFF90(object);
}

/** 0x002C0078: from what an object's word at 512 points to, its first 12 bytes and its four numbers from 56 on, each given where it's asked for */
void give_002C0078(const u32 *object, u8 *first, u32 *second, u32 *third, u32 *fourth, u32 *fifth) {
  const u8 *inner = (const u8 *)object[128];
  u8 kept[12];
  int i;
  for (i = 0; i < 12; i++) kept[i] = inner[i];
  for (i = 0; i < 12; i++) first[i] = kept[i];
  *second = ((const u32 *)object[128])[14];
  *third = ((const u32 *)object[128])[15];
  *fourth = ((const u32 *)object[128])[16];
  *fifth = ((const u32 *)object[128])[17];
}

/** 0x002C3F28: an entry put last in the list an object keeps from its word at 20 to its word at 24, each entry leading on by its word at 284 and back by its word at 288, unless it's in it already */
void add_last_002C3F28(u32 *object, u32 *entry) {
  u32 *at = (u32 *)object[5];
  while (at != 0) {
    if (at == entry) return;
    at = (u32 *)at[71];
  }
  entry[72] = object[6];
  if (object[6] == 0) {
    object[5] = (u32)entry;
  } else {
    ((u32 *)object[6])[71] = (u32)entry;
  }
  entry[71] = 0;
  object[6] = (u32)entry;
}

/** 0x00318778: three numbers made from three bytes, each over 127 */
void parts_of_127_00318778(float *to, const s8 *from) {
  int left = 2;
  do {
    int value = *from;
    left--;
    from++;
    *to = ee_mul(ee_from_int(value), 0x1.020408p-7f);
    to++;
  } while (left >= 0);
}

/** 0x00322F08: how many entries the list an object's first word starts has, each leading on by its word at 8 */
u32 count_00322F08(const u32 *object) {
  const u32 *entry = (const u32 *)object[0];
  u32 count = 0;
  while (entry != 0) {
    entry = (const u32 *)entry[2];
    count++;
  }
  return count;
}

/** 0x0032A9C0: the CRC-32 of a run of bytes, by the table at 0x003A1210 */
u32 crc_0032A9C0(const u8 *bytes, u32 count) {
  u32 crc = 0xFFFFFFFF;
  while (count != 0) {
    crc = (crc >> 8) ^ table_003A1210[(crc & 0xFF) ^ *bytes];
    bytes++;
    count--;
  }
  return ~crc;
}

/** 0x0032BAE8: an object's first three words cleared, and then 0x0032BDD0 for it with 4096, and the object given back */
u32 *start_0032BAE8(u32 *object) {
  object[0] = 0;
  object[2] = 0;
  object[1] = 0;
  set_rounded_at_12_0032BDD0(object, 4096);
  return object;
}
