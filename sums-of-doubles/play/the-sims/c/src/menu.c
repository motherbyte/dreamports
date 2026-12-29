// Twins of the functions of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run, each
// named by its address in the comment above it, with every value it uses where the console keeps it, as
// games/the-sims/proof/addresses.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef short s16;

// a value handed out by its address, which no twin rewrites yet, named by where the original has it
extern const char value_003D01D8[];

/** 0x001034C8: an object's word at 96 set */
void set_at_96_001034C8(u32 *object, u32 value) { object[24] = value; }

/** 0x00103AE8: an object's word at 4 cleared, and the object given back */
u32 *clear_at_4_00103AE8(u32 *object) {
  object[1] = 0;
  return object;
}

/** 0x0010B668: an object's word at 72 set */
void set_at_72_0010B668(u32 *object, u32 value) { object[18] = value; }

/** 0x00114808: what it's given, given back */
u32 *itself_00114808(u32 *object) { return object; }

/** 0x00186770: an object's word at 1128 set to 1 */
void one_at_1128_00186770(u32 *object) { object[282] = 1; }

/** 0x00186780: an object's word at 1128 set to 2 */
void two_at_1128_00186780(u32 *object) { object[282] = 2; }

/** 0x00188680: nothing to do */
void nothing_00188680(void) {}

/** 0x001FA778: nothing to do */
void nothing_001FA778(void) {}

/** 0x001FB620: where the value at 0x003D01D8 is */
u32 where_001FB620(void) { return (u32)value_003D01D8; }

/** 0x002074D0: 0 */
int zero_002074D0(void) { return 0; }

/** 0x00207710: an object's first word */
int first_word_00207710(const int *object) { return object[0]; }

/** 0x00208080: an object's first word */
int first_word_00208080(const int *object) { return object[0]; }

/** 0x00213E18: an object's word at 24 set to 1 */
void one_at_24_00213E18(u32 *object) { object[6] = 1; }

/** 0x002266A0: the word at 28 of what an object's word at 24 points to */
int inner_at_28_002266A0(int **object) { return object[6][7]; }

/** 0x0023AE78: an object's 16 bits at 4, with their sign */
int short_at_4_0023AE78(const s16 *object) { return object[2]; }

/** 0x0023F888: 1 */
int one_0023F888(void) { return 1; }

/** 0x00240418: an object's word at 1056 */
int word_at_1056_00240418(const int *object) { return object[264]; }

/** 0x00240428: an object's word at 1636 */
int word_at_1636_00240428(const int *object) { return object[409]; }

/** 0x002404F8: an object's word at 8 */
int word_at_8_002404F8(const int *object) { return object[2]; }

/** 0x00240548: an object's word at 8 */
int word_at_8_00240548(const int *object) { return object[2]; }

/** 0x002405B8: an object's word at 8 */
int word_at_8_002405B8(const int *object) { return object[2]; }

/** 0x00249FC0: nothing to do */
void nothing_00249FC0(void) {}

/** 0x00249FD8: an object's word at 16 set to one less than the value it's given */
void one_less_at_16_00249FD8(int *object, int value) { object[4] = value - 1; }

/** 0x00250A98: where an object's part at 344 is */
u32 *part_at_344_00250A98(u32 *object) { return (u32 *)((char *)object + 344); }

// values handed out by their addresses, which no twin rewrites yet, named by where the original has them
extern const char value_004E1B40[];
extern const char value_004E2030[];
extern const char value_004E1B80[];

/** 0x00252C18: what it's given, given back */
u32 *itself_00252C18(u32 *object) { return object; }

/** 0x00252D18: an object's word at 8 */
int word_at_8_00252D18(const int *object) { return object[2]; }

/** 0x00252D50: an object's word at 8 */
int word_at_8_00252D50(const int *object) { return object[2]; }

/** 0x00253BC0: an object's word at 4 */
int word_at_4_00253BC0(const int *object) { return object[1]; }

/** 0x00260BA8: nothing to do */
void nothing_00260BA8(void) {}

/** 0x00262E70: an object's word at 8 */
int word_at_8_00262E70(const int *object) { return object[2]; }

/** 0x00262E78: an object's word at 12 */
int word_at_12_00262E78(const int *object) { return object[3]; }

/** 0x00262E88: an object's word at 16 */
int word_at_16_00262E88(const int *object) { return object[4]; }

/** 0x00262EB8: an object's word at 28 set, and its word at 32 cleared */
void set_at_28_00262EB8(u32 *object, u32 value) {
  object[7] = value;
  object[8] = 0;
}

/** 0x00263038: an object's word at 8 */
int word_at_8_00263038(const int *object) { return object[2]; }

/** 0x00268210: an object's first byte, with its sign */
int byte_at_0_00268210(const signed char *object) { return object[0]; }

/** 0x00268218: an object's byte at 1, with its sign */
int byte_at_1_00268218(const signed char *object) { return object[1]; }

/** 0x00268298: an object's byte at 2, with its sign */
int byte_at_2_00268298(const signed char *object) { return object[2]; }

/** 0x002687F0: what it's given, given back */
u32 *itself_002687F0(u32 *object) { return object; }

/** 0x0026A340: the word at 12 of what an object's first word points to */
int inner_at_12_0026A340(int **object) { return object[0][3]; }

/** 0x0026A350: the first word of what an object's first word points to */
int inner_at_0_0026A350(int **object) { return object[0][0]; }

/** 0x0026EDB0: the word at 4 of what an object's first word points to */
int inner_at_4_0026EDB0(int **object) { return object[0][1]; }

/** 0x0026EDC0: the word at 8 of what an object's first word points to */
int inner_at_8_0026EDC0(int **object) { return object[0][2]; }

/** 0x002758E0: an object's word at 36 set */
void set_at_36_002758E0(u32 *object, u32 value) { object[9] = value; }

/** 0x00275910: an object's word at 52 set, and 1 */
int set_at_52_00275910(u32 *object, u32 value) {
  object[13] = value;
  return 1;
}

/** 0x0027A5F8: 1 */
int one_0027A5F8(void) { return 1; }

/** 0x0027ABB8: an object's first word cleared, and 1 */
int clear_at_0_0027ABB8(u32 *object) {
  object[0] = 0;
  return 1;
}

/** 0x0027E760: an object's word at 8 */
int word_at_8_0027E760(const int *object) { return object[2]; }

/** 0x0027E790: an object's word at 12 */
int word_at_12_0027E790(const int *object) { return object[3]; }

/** 0x0027E9F8: an object's word at 220 */
int word_at_220_0027E9F8(const int *object) { return object[55]; }

/** 0x0027EB88: an object's word at 444 */
int word_at_444_0027EB88(const int *object) { return object[111]; }

/** 0x0027EED0: an object's word at 808 */
int word_at_808_0027EED0(const int *object) { return object[202]; }

/** 0x00280B88: an object's word at 12 */
int word_at_12_00280B88(const int *object) { return object[3]; }

/** 0x00280F58: 1 */
int one_00280F58(void) { return 1; }

/** 0x00281548: an object's word at 1044 set to 1 */
void one_at_1044_00281548(u32 *object) { object[261] = 1; }

/** 0x00283A60: 0 */
int zero_00283A60(void) { return 0; }

/** 0x00288BE0: 64 */
int sixty_four_00288BE0(void) { return 64; }

/** 0x0028A928: an object's first byte set, and the object given back */
char *set_byte_0028A928(char *object, char value) {
  object[0] = value;
  return object;
}

/** 0x0028BDD0: an object's 16 bits at 52, with their sign */
int short_at_52_0028BDD0(const s16 *object) { return object[26]; }

/** 0x0028C678: an object's word at 4 */
int word_at_4_0028C678(const int *object) { return object[1]; }

/** 0x0028C680: an object's word at 4 set */
void set_at_4_0028C680(u32 *object, u32 value) { object[1] = value; }

/** 0x0028DFF8: whether an object's word at 8 is anything but 0 */
int any_at_8_0028DFF8(const u32 *object) { return object[2] != 0; }

/** 0x0029EA30: an object's word at 152 set */
void set_at_152_0029EA30(u32 *object, u32 value) { object[38] = value; }

/** 0x0029EA38: an object's word at 148 set */
void set_at_148_0029EA38(u32 *object, u32 value) { object[37] = value; }

/** 0x0029EA40: an object's word at 148 set */
void set_at_148_0029EA40(u32 *object, u32 value) { object[37] = value; }

/** 0x0029EA88: an object's word at 148 */
int word_at_148_0029EA88(const int *object) { return object[37]; }

/** 0x002A0358: nothing to do */
void nothing_002A0358(void) {}

/** 0x002A0E58: nothing to do */
void nothing_002A0E58(void) {}

/** 0x002A0F48: where an object's part at 36 is */
u32 *part_at_36_002A0F48(u32 *object) { return object + 9; }

/** 0x002A2EB8: an object's word at 76 set */
void set_at_76_002A2EB8(u32 *object, u32 value) { object[19] = value; }

/** 0x002ABE70: where the value at 0x004E1B40 is */
u32 where_002ABE70(void) { return (u32)value_004E1B40; }

/** 0x002ACC28: nothing to do */
void nothing_002ACC28(void) {}

/** 0x002AD818: nothing to do */
void nothing_002AD818(void) {}

/** 0x002B8470: 0, as a number with a fraction */
float zero_002B8470(void) { return 0.0f; }

/** 0x002BAD78: the lowest bit of an object's word at 1776 */
int bit_at_1776_002BAD78(const u32 *object) { return object[444] & 1; }

/** 0x002C39B8: what it's given, given back */
u32 *itself_002C39B8(u32 *object) { return object; }

/** 0x002C5FC0: an object's word at 16 set, and what it held before */
u32 swap_at_16_002C5FC0(u32 *object, u32 value) {
  u32 before = object[4];
  object[4] = value;
  return before;
}

/** 0x002C71D0: an object's words at 76 and 72 cleared */
void clear_at_72_002C71D0(u32 *object) {
  object[19] = 0;
  object[18] = 0;
}

/** 0x002CEBA8: nothing to do */
void nothing_002CEBA8(void) {}

/** 0x002DA1C8: what it's given, given back */
u32 *itself_002DA1C8(u32 *object) { return object; }

/** 0x002DA220: the bits of an object's word at 16 that are in a mask */
u32 masked_at_16_002DA220(const u32 *object, u32 mask) { return object[4] & mask; }

/** 0x002E08A8: an object's number at 40 set */
void set_float_at_40_002E08A8(float *object, float value) { object[10] = value; }

/** 0x002E1E00: what it's given, given back */
u32 *itself_002E1E00(u32 *object) { return object; }

/** 0x0030A570: where the value at 0x004E2030 is */
u32 where_0030A570(void) { return (u32)value_004E2030; }

/** 0x0031D7D0: where the value at 0x004E1B80 is */
u32 where_0031D7D0(void) { return (u32)value_004E1B80; }

/** 0x0032F348: 0 */
int zero_0032F348(void) { return 0; }

/** 0x0034C218: nothing to do */
void nothing_0034C218(void) {}

/** 0x0034C220: nothing to do */
void nothing_0034C220(void) {}

/** 0x0034EF10: 1 */
int one_0034EF10(void) { return 1; }

typedef unsigned short u16;
typedef unsigned char u8;

// words and tables the console keeps at these addresses, named by where the original has them
extern u32 value_003D0334, value_003D0878;
extern const char table_003C0860[], table_003C0CF0[];

/** 0x001562B8: an object's first two words cleared, and the object given back */
u32 *clear_two_001562B8(u32 *object) {
  object[1] = 0;
  object[0] = 0;
  return object;
}

/** 0x0015A848: an object's words at 40 and 304 cleared, and the object given back */
u32 *clear_at_40_0015A848(u32 *object) {
  object[10] = 0;
  object[76] = 0;
  return object;
}

/** 0x001F6948: an object's first four words cleared, and the object given back */
u32 *clear_four_001F6948(u32 *object) {
  object[0] = 0;
  object[1] = 0;
  object[2] = 0;
  object[3] = 0;
  return object;
}

/** 0x001F7118: the word at 0x003D0334 */
u32 kept_001F7118(void) { return value_003D0334; }

/** 0x001F7320: the word at 0x003D0334 */
u32 kept_001F7320(void) { return value_003D0334; }

/** 0x001FA2C8: an object's first word set to 4 and its second cleared, and the object given back */
u32 *four_at_0_001FA2C8(u32 *object) {
  object[1] = 0;
  object[0] = 4;
  return object;
}

/** 0x00208700: the word at 0x003D0878 */
u32 kept_00208700(void) { return value_003D0878; }

/** 0x00208710: the word at 0x003D0878 set */
void keep_00208710(u32 value) { value_003D0878 = value; }

/** 0x002092D8: an object's first word and its 16 bits at 8 set, its word at 4 cleared, and the object given back */
u32 *start_002092D8(u32 *object, u32 first, u32 at_8) {
  object[0] = first;
  *(u16 *)(object + 2) = at_8;
  object[1] = 0;
  return object;
}

/** 0x0023A858: how many words lie between an object's words at 8280 and 8284 */
int count_0023A858(const int *object) { return (object[2071] - object[2070]) >> 2; }

/** 0x00249DB0: the 16 bits at 8 of what an object's word at 60 points to, written where the third value says */
void short_out_00249DB0(u32 *object, u32 unused, u16 *out) { *out = *(const u16 *)(object[15] + 8); }

/** 0x00252BA0: one of an object's 16 bit values from 740 on, with its sign */
int short_from_740_00252BA0(const char *object, int index) { return *(const s16 *)(object + (u32)(index << 1) + 740); }

/** 0x00262300: how many words lie between an object's words at 36 and 40 */
int count_00262300(const int *object) { return (object[10] - object[9]) >> 2; }

/** 0x00268258: an object's first byte set, and the byte given back with its sign */
int set_byte_at_0_00268258(char *object, int value) {
  object[0] = value;
  return (signed char)value;
}

/** 0x00268268: an object's byte at 1 set, and the byte given back with its sign */
int set_byte_at_1_00268268(char *object, int value) {
  object[1] = value;
  return (signed char)value;
}

/** 0x00275710: an object's first two words cleared, and the object given back */
u32 *clear_two_00275710(u32 *object) {
  object[0] = 0;
  object[1] = 0;
  return object;
}

/** 0x00275748: an object's first word set and its second cleared, and the object given back */
u32 *start_00275748(u32 *object, u32 value) {
  object[0] = value;
  object[1] = 0;
  return object;
}

/** 0x00275758: an object's first two words copied from another's, and the object given back */
u32 *copy_two_00275758(u32 *object, const u32 *other) {
  object[0] = other[0];
  object[1] = other[1];
  return object;
}

/** 0x00275770: an object's word at 4 one less, and the object given back */
u32 *one_less_at_4_00275770(u32 *object) {
  object[1] = object[1] - 1;
  return object;
}

/** 0x00275788: an object's word at 4 more by a value, and the object given back */
u32 *more_at_4_00275788(u32 *object, u32 value) {
  object[1] = object[1] + value;
  return object;
}

/** 0x00276288: one of an object's words from 128 on set */
void set_from_128_00276288(char *object, u32 index, u32 value) { *(u32 *)(object + ((index + 10) << 2) + 88) = value; }

/** 0x0027EA20: the word at 0x003D0334 */
u32 kept_0027EA20(void) { return value_003D0334; }

/** 0x0027F458: another object put first in the list an object keeps at 1032, with the one before it at its 32 */
void put_first_0027F458(u32 *object, u32 *other) {
  other[8] = object[258];
  object[258] = (u32)other;
}

/** 0x002809E8: an object's word at 4 one more */
u32 one_more_at_4_002809E8(u32 *object) {
  object[1] = object[1] + 1;
  return object[1];
}

/** 0x00280FB0: an object's word at 20, a 1024th of it */
float part_of_1024_00280FB0(const int *object) { return ee_mul(ee_from_int(object[5]), 0.0009765625f); }

/** 0x00283A68: an object's first word set to the table at 0x003C0860 and its second to a value, and the object given back */
u32 *start_00283A68(u32 *object, u32 value) {
  object[1] = value;
  object[0] = (u32)table_003C0860;
  return object;
}

/** 0x0028A2E8: an object's first word set to the table at 0x003C0CF0, and the object given back */
u32 *start_0028A2E8(u32 *object) {
  object[0] = (u32)table_003C0CF0;
  return object;
}

/** 0x0028A968: whether an object's first byte has any bit of another's first word */
int any_bit_0028A968(const u8 *object, const u32 *mask) { return (object[0] & mask[0]) != 0; }

/** 0x0028C458: one of an object's 16 bit values from 20 on, with its sign */
int short_from_20_0028C458(const char *object, int index) { return *(const s16 *)(object + ((s16)index << 1) + 20); }

/** 0x002A0E08: an object's numbers at 24 and 32 set from another's first two */
void set_pair_002A0E08(float *object, const float *pair) {
  object[6] = pair[0];
  object[8] = pair[1];
}

/** 0x002BFF90: an object's word at 5972 set to 1, and the word at 112 of what its word at 512 points to cleared */
void one_at_5972_002BFF90(u32 *object) {
  u32 *inner = (u32 *)object[128];
  object[1493] = 1;
  inner[28] = 0;
}

/** 0x0031D9C0: an object's first three words cleared, and the object given back */
u32 *clear_three_0031D9C0(u32 *object) {
  object[1] = 0;
  object[0] = 0;
  object[2] = 0;
  return object;
}

/** 0x0032BDD0: an object's word at 12 set to a value rounded up to a whole 32 */
void set_rounded_at_12_0032BDD0(u32 *object, u32 value) { object[3] = (value + 31) & 0xFFFFFFE0; }

/** 0x0032C260: how many 32s an object's word at 4 fills, rounded up */
u32 count_of_32_0032C260(const u32 *object) { return (object[1] + 31) >> 5; }

/** 0x00342E30: a value without its sign */
int without_sign_00342E30(int value) {
  if (value >= 0) return value;
  return -value;
}

/** 0x0034EF18: another object's word at 4 set to 8192 and its 64 bits at 72 cleared, and 0 */
int start_0034EF18(u32 unused, u32 *other) {
  *(unsigned long long *)(other + 18) = 0;
  other[1] = 8192;
  return 0;
}
