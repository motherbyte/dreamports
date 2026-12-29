// Twins of the functions of The Sims's boot program, SLUS_205.73, each named by its address in the comment above it,
// with every value it uses where the console keeps it, as games/the-sims/proof/addresses.json names them.

#include "ps2.h"

typedef unsigned int u32;

// a word the start-up keeps, which says which of two functions the game hands on
extern u32 boot_choice;
// the two functions it hands on, which no twin rewrites yet, named by where the original has them
extern const char boot_chosen[], boot_unchosen[];

/** 0x00100B30: nothing to do, and 0 for it */
int boot_nothing(void) {
  return 0;
}

/** 0x00100820: which of two functions the game takes, the first when boot_choice is set and the second when it isn't */
u32 boot_pick(void) {
  if (boot_choice != 0) return (u32)boot_chosen;
  return (u32)boot_unchosen;
}

/** 0x00119118: nothing to do for the start-up's step it's given */
void boot_step_nothing(int step, int which) {}

/** 0x00119120: the start-up's first step for everything, which 0x00119118 has nothing to do for */
void boot_first_step(void) {
  boot_step_nothing(1, 0xFFFF);
}

/** 0x0011D230: nothing to do */
void boot_nothing_too(void) {}

/** 0x0011D9D8: an object made ready, its word at 76 cleared and its word at 80 set, and given back */
u32 *boot_ready(u32 *object) {
  object[19] = 0;
  object[20] = 1;
  return object;
}

// three sets of four floats the start-up fills, one after another
extern float boot_tones[3][4];
// a table an object is given as it's made, which no twin rewrites yet, named by where the original has it
extern const char boot_object_table[];

/** 0x0011C238: the three sets of floats filled, only for step 1 of everything */
void boot_fill_tones(int step, int which) {
  if (which != 0xFFFF || step == 0) return;
  boot_tones[0][0] = 0.43f;
  boot_tones[0][1] = 0.08f;
  boot_tones[0][2] = 0.08f;
  boot_tones[0][3] = 0.75f;
  boot_tones[1][0] = 0.08f;
  boot_tones[1][1] = 0.43f;
  boot_tones[1][2] = 0.43f;
  boot_tones[1][3] = 0.75f;
  boot_tones[2][0] = 0.25f;
  boot_tones[2][1] = 0.25f;
  boot_tones[2][2] = 0.25f;
  boot_tones[2][3] = 0.75f;
}

/** 0x0011C2F8: the start-up's first step for everything, which fills the three sets of floats */
void boot_first_tones(void) {
  boot_fill_tones(1, 0xFFFF);
}

/** 0x0011E310: an object made ready, with its table, its words at 4 and 8 cleared and those at 36 and 40 all ones, and
 *  given back */
u32 *boot_ready_with_table(u32 *object) {
  object[0] = (u32)boot_object_table;
  object[10] = 0xFFFFFFFF;
  object[1] = 0;
  object[2] = 0;
  object[9] = 0xFFFFFFFF;
  return object;
}

typedef unsigned short u16;
typedef unsigned char u8;

// tables objects are given as they're made, and a value handed out by its address, which no twin rewrites yet, each
// named by where the original has it
extern const char table_003BB008[], table_003C42E8[], value_003D3E68[];

/** 0x00167948: an object's first three words cleared, and the object given back */
u32 *clear_three_00167948(u32 *object) {
  object[2] = 0;
  object[1] = 0;
  object[0] = 0;
  return object;
}

/** 0x001FB630: what it's given, given back */
u32 *itself_001FB630(u32 *object) { return object; }

/** 0x002075B8: an object's word at 4 */
int word_at_4_002075B8(const int *object) { return object[1]; }

/** 0x002075E0: the 16 bits an object's first word points to, cleared */
void clear_first_002075E0(u16 **object) { **object = 0; }

/** 0x00207F38: an object's word at 4 */
int word_at_4_00207F38(const int *object) { return object[1]; }

/** 0x00208078: an object's first word */
int first_word_00208078(const int *object) { return object[0]; }

/** 0x0023AE30: an object made ready, with its table and the 16 bits it's given at 4, and given back */
u32 *ready_0023AE30(u32 *object, int value) {
  *(u16 *)(object + 1) = (u16)value;
  object[0] = (u32)table_003BB008;
  return object;
}

/** 0x00260B98: where the value at 0x003D3E68 is */
u32 where_00260B98(void) { return (u32)value_003D3E68; }

/** 0x00267C78: an object's first three bytes set, and the object given back */
u8 *three_bytes_00267C78(u8 *object, int first, int second, int third) {
  object[0] = (u8)first;
  object[1] = (u8)second;
  object[2] = (u8)third;
  return object;
}

/** 0x002687C0: what it's given, given back */
u32 *itself_002687C0(u32 *object) { return object; }

/** 0x0026A840: 0 */
int zero_0026A840(void) { return 0; }

/** 0x0026A848: an object's word at 12 one more, and the object given back */
u32 *one_more_0026A848(u32 *object) {
  object[3] = object[3] + 1;
  return object;
}

/** 0x0026F0D8: the word at 12 of what an object's first word points to */
int inner_at_12_0026F0D8(int **object) { return object[0][3]; }

/** 0x0026F120: the first word of what an object's first word points to */
int inner_first_0026F120(int **object) { return object[0][0]; }

/** 0x0026F620: 0 */
int zero_0026F620(void) { return 0; }

/** 0x0026F628: an object's word at 12 one more, and the object given back */
u32 *one_more_0026F628(u32 *object) {
  object[3] = object[3] + 1;
  return object;
}

/** 0x0026FB10: 0 */
int zero_0026FB10(void) { return 0; }

/** 0x00273560: the word at 4 of what an object's first word points to */
int inner_at_4_00273560(int **object) { return object[0][1]; }

/** 0x00273570: the word at 8 of what an object's first word points to */
int inner_at_8_00273570(int **object) { return object[0][2]; }

/** 0x002937C8: an object's first four words cleared, and the object given back */
u32 *clear_four_002937C8(u32 *object) {
  object[2] = 0;
  object[3] = 0;
  object[0] = 0;
  object[1] = 0;
  return object;
}

/** 0x002959B8: what it's given, given back */
u32 *itself_002959B8(u32 *object) { return object; }

/** 0x00299EB8: nothing to do */
void nothing_00299EB8(void) {}

/** 0x00299EC8: nothing to do */
void nothing_00299EC8(void) {}

/** 0x00299ED0: 0 */
int zero_00299ED0(void) { return 0; }

/** 0x00299ED8: 0 */
int zero_00299ED8(void) { return 0; }

/** 0x002B29E8: nothing to do */
void nothing_002B29E8(void) {}

/** 0x002B2A18: an object given its table, and given back */
u32 *ready_002B2A18(u32 *object) {
  object[0] = (u32)table_003C42E8;
  return object;
}

/** 0x002B2D00: nothing to do */
void nothing_002B2D00(void) {}

/** 0x002B3918: an object's first two words set to one value */
void both_002B3918(u32 *object, u32 value) {
  object[0] = value;
  object[1] = value;
}

/** 0x002B3928: one word of the list an object's first word points to, counted from the list's word at 4 */
int listed_002B3928(int **object, int which) { return *(int *)((u32)object[0] + ((u32)which << 2) + 4); }

/** 0x002B6530: whether the number it's given is under 2 */
int under_two_002B6530(u32 *object, u32 number) { return number < 2; }

/** 0x002B6C90: nothing to do */
void nothing_002B6C90(void) {}

/** 0x002B8658: what it's given, given back */
u32 *itself_002B8658(u32 *object) { return object; }

/** 0x002BBF88: an object's word at 168 put where it's told, and 0xB800 where it's told next */
void two_out_002BBF88(const u32 *object, u32 *first, u32 *second) {
  u32 word = object[42];
  *first = word;
  *second = 0xB800;
}

/** 0x002C85A0: what it's given, given back */
u32 *itself_002C85A0(u32 *object) { return object; }

/** 0x002CD840: an object's first word all ones, and the object given back */
u32 *all_ones_002CD840(u32 *object) {
  object[0] = 0xFFFFFFFF;
  return object;
}

/** 0x002D40D8: nothing to do */
void nothing_002D40D8(void) {}

// the first object of a list each new one goes in front of, and a value the game keeps as it's given
extern u32 list_first_003D02B8, kept_003D0304;

/** 0x0024B850: an object put first in the list, with the one that was first after it */
void put_first_0024B850(u32 *object) {
  object[0] = list_first_003D02B8;
  list_first_003D02B8 = (u32)object;
}

/** 0x00260920: a value kept, and given back */
u32 *keep_00260920(u32 *value) {
  kept_003D0304 = (u32)value;
  return value;
}
