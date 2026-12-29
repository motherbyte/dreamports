// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run, each named by
// its address in the comment above it, with every value it uses where the console keeps it, as
// games/the-sims/proof/addresses.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

// tables objects are given as they're made, and values handed out by their addresses, which no twin rewrites yet, each
// named by where the original has it
extern const char table_003C7578[], table_003C9B58[], table_003CCC38[], table_003A1150[];
extern const char value_004E1D60[], value_003A3E10[], value_003CF048[];

/** 0x00207F60: the byte an object's first word points to, cleared */
void clear_first_byte_00207F60(u8 **object) { **object = 0; }

/** 0x002D40E0: nothing to do */
void nothing_002D40E0(void) {}

/** 0x002D4130: four of an object's words set, at 20, 24, 36 and 40 */
void set_four_002D4130(u32 *object, u32 at_20, u32 at_24, u32 at_36, u32 at_40) {
  object[10] = at_40;
  object[5] = at_20;
  object[6] = at_24;
  object[9] = at_36;
}

/** 0x002D5728: 1 */
int one_002D5728(void) { return 1; }

/** 0x002D57D8: 1 */
int one_002D57D8(void) { return 1; }

/** 0x002D6B20: where the value at 0x004E1D60 is */
u32 where_002D6B20(void) { return (u32)value_004E1D60; }

/** 0x002D7D38: nothing to do */
void nothing_002D7D38(void) {}

/** 0x002D82A8: nothing to do */
void nothing_002D82A8(void) {}

/** 0x002D82B0: nothing to do */
void nothing_002D82B0(void) {}

/** 0x002D8788: 1 */
int one_002D8788(void) { return 1; }

/** 0x002D9310: an object given its table at 64, and given back */
u32 *table_at_64_002D9310(u32 *object) {
  object[16] = (u32)table_003C7578;
  return object;
}

/** 0x002DA200: the bits of an object's word at 8 that are in the mask it's given */
u32 masked_at_8_002DA200(const u32 *object, u32 mask) { return object[2] & mask; }

/** 0x002DC748: an object's first word cleared, and the object given back */
u32 *clear_first_002DC748(u32 *object) {
  object[0] = 0;
  return object;
}

/** 0x002DD128: an object's words at 56, 60 and 64 set, and its word at 48 set to 1 */
void set_three_002DD128(u32 *object, u32 at_56, u32 at_60, u32 at_64) {
  object[16] = at_64;
  object[14] = at_56;
  object[12] = 1;
  object[15] = at_60;
}

/** 0x002DD148: whether an object's word at 44 is 1 or 2 */
int one_or_two_002DD148(const u32 *object) { return object[11] - 1 < 2; }

/** 0x002DD158: an object's words at 36 and 40 set */
void set_two_002DD158(u32 *object, u32 at_36, u32 at_40) {
  object[10] = at_40;
  object[9] = at_36;
}

/** 0x002DD2F8: 0x10000 */
int number_002DD2F8(void) { return 0x10000; }

/** 0x002EFB08: a word put where an object's word at 4 points, which then points one word on */
void put_next_002EFB08(u32 *object, u32 word) {
  u32 *place = (u32 *)object[1];
  *place = word;
  object[1] = (u32)(place + 1);
}

/** 0x002F0CB0: nothing to do */
void nothing_002F0CB0(void) {}

/** 0x002F0CC0: an object's byte at 26 */
int byte_at_26_002F0CC0(const u8 *object) { return object[26]; }

/** 0x002F0CC8: an object's 16 bits at 16 */
int half_at_16_002F0CC8(const u16 *object) { return object[8]; }

/** 0x002F0CD0: an object's 16 bits at 18 */
int half_at_18_002F0CD0(const u16 *object) { return object[9]; }

/** 0x002F8F98: an object's word at 40 cleared, its table put at 44, and the object given back */
u32 *table_at_44_002F8F98(u32 *object) {
  object[10] = 0;
  object[11] = (u32)table_003C9B58;
  return object;
}

/** 0x002F90F0: an object's word at 20 set to 1 */
void set_at_20_002F90F0(u32 *object) { object[5] = 1; }

/** 0x002FCF18: nothing to do */
void nothing_002FCF18(void) {}

/** 0x002FE3A0: an object's word at 180 set to 1, and its word at 160 one more */
void count_002FE3A0(u32 *object) {
  u32 count = object[40];
  object[45] = 1;
  object[40] = count + 1;
}

/** 0x002FE3B8: an object's word at 180 cleared */
void clear_at_180_002FE3B8(u32 *object) { object[45] = 0; }

/** 0x002FF838: nothing to do */
void nothing_002FF838(void) {}

/** 0x00303830: nothing to do */
void nothing_00303830(void) {}

/** 0x00303838: nothing to do */
void nothing_00303838(void) {}

/** 0x003091C0: an object's first two words set */
void set_two_003091C0(u32 *object, u32 first, u32 second) {
  object[1] = second;
  object[0] = first;
}

/** 0x00318930: an object given its table, and given back */
u32 *ready_00318930(u32 *object) {
  object[0] = (u32)table_003CCC38;
  return object;
}

/** 0x0031AD10: an object given its table */
void table_0031AD10(u32 *object) { object[0] = (u32)table_003A1150; }

/** 0x00327D40: an object's first three words cleared */
void clear_three_00327D40(u32 *object) {
  object[2] = 0;
  object[0] = 0;
  object[1] = 0;
}

/** 0x00328EE8: an object's first two words cleared, and the object given back */
u32 *clear_two_00328EE8(u32 *object) {
  object[0] = 0;
  object[1] = 0;
  return object;
}

/** 0x003294C8: an object's word at 16 set */
void set_at_16_003294C8(u32 *object, u32 value) { object[4] = value; }

/** 0x0032CE50: an object's first two words cleared, its word at 8 set to 8192, and the object given back */
u32 *ready_0032CE50(u32 *object) {
  object[1] = 0;
  object[2] = 8192;
  object[0] = 0;
  return object;
}

/** 0x0032CF28: nothing to do */
void nothing_0032CF28(void) {}

/** 0x0032DC48: nothing to do */
void nothing_0032DC48(void) {}

/** 0x0032F218: the low 32 bits of an object's 64 bits at 64 */
int low_at_64_0032F218(const long long *object) { return (int)object[8]; }

/** 0x0032F388: an object's word at 28 */
int word_at_28_0032F388(const int *object) { return object[7]; }

/** 0x0032F3A0: an object's word at 32 set */
void set_at_32_0032F3A0(u32 *object, u32 value) { object[8] = value; }

/** 0x0032F3A8: an object's word at 36 set */
void set_at_36_0032F3A8(u32 *object, u32 value) { object[9] = value; }

/** 0x0032F3B0: an object's word at 40 set */
void set_at_40_0032F3B0(u32 *object, u32 value) { object[10] = value; }

/** 0x003326C8: 1 */
int one_003326C8(void) { return 1; }

/** 0x00332810: the first word of what an object's word at 64 points to */
int inner_first_00332810(int **object) { return object[16][0]; }

/** 0x00332A18: an object's words at 0, 8 and 12 set to one value, and its word at 4 to another */
void set_all_00332A18(u32 *object, u32 value, u32 at_4) {
  object[3] = value;
  object[1] = at_4;
  object[0] = value;
  object[2] = value;
}

/** 0x00332A30: an object's word at 8 copied to its word at 12 */
void keep_at_12_00332A30(u32 *object) { object[3] = object[2]; }

/** 0x00332A40: an object's word at 12 copied to its word at 8 */
void back_at_8_00332A40(u32 *object) { object[2] = object[3]; }

/** 0x0033BC28: where the value at 0x003A3E10 is */
u32 where_0033BC28(void) { return (u32)value_003A3E10; }

/** 0x0033E388: an object's first two words set to one value, and its word at 8 cleared */
void set_pair_0033E388(u32 *object, u32 value) {
  object[0] = value;
  object[2] = 0;
  object[1] = value;
}

/** 0x0033E398: an object's word at 4 copied to its first, and its word at 8 cleared */
void back_to_first_0033E398(u32 *object) {
  u32 word = object[1];
  object[2] = 0;
  object[0] = word;
}

/** 0x0034B570: where the value at 0x003CF048 is */
u32 where_0034B570(void) { return (u32)value_003CF048; }
