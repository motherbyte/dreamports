// More twins of the functions of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run:
// ones that look through lists, runs and trees by way of the twins in the version's other files, each named by its
// address in the comment above it, with every value it uses where the console keeps it, as
// games/the-sims/proof/addresses.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef signed char s8;
typedef short s16;

// what these twins reach by its address, named by where the original has it
extern const char table_003C12E0[], table_003892B0[];

// twins in the version's other files that these call
int byte_at_0_00268210(const s8 *object);
int byte_at_1_00268218(const s8 *object);
int byte_at_2_00268298(const s8 *object);
u32 sum_at_20_002A5E50(const int *object);
int word_at_4_00253BC0(const int *object);
int which_of_four_002499B8(u32 value);
int which_of_six_002499F0(u32 value);
int which_00249A28(u32 value);
u32 *start_0028C5E0(u32 *object);
u32 *with_key_00261AA0(const u32 *object, const u32 *value);
int start_part_0027AAD0(u32 *part, int count, u32 first);
const u32 *pair_with_00260F70(const u32 *from, const u32 *end, int value);
const u32 *entry_with_002754F8(const u32 *from, const u32 *end, int value);
void turn_00328378(u32 *tree, u32 *entry);
void turn_003283E0(u32 *tree, u32 *entry);

/** 0x0027BBF8: in the tree an object's first word is the end of, the entry whose word at 16 is a value with its sign, or the end */
u32 *with_key_0027BBF8(const u32 *object, const int *value) {
  u32 *found = (u32 *)object[0];
  u32 *at = (u32 *)found[1];
  u32 *end;
  while (at != 0) {
    if ((int)at[4] < *value) {
      at = (u32 *)at[3];
    } else {
      found = at;
      at = (u32 *)at[2];
    }
  }
  end = (u32 *)object[0];
  if (found == end || *value < (int)found[4]) return end;
  return found;
}

/** 0x00288E00: the byte at a pair's place in the rows the word at 12 of what an object's word at 32 points to leads to */
int at_pair_00288E00(const u32 *object, const s8 *pair) {
  const u32 *inner;
  int across, down;
  byte_at_2_00268298(pair);
  inner = (const u32 *)object[8];
  across = byte_at_0_00268210(pair);
  down = byte_at_1_00268218(pair);
  return *(const u8 *)(((const u32 *)inner[3])[across] + (u32)down);
}

/** 0x002A9788: the word at 12 of an object's entry of a number, 20 bytes each, or where the nearest one before it that has one ends */
u32 reach_002A9788(const u32 *object, int number) {
  const u32 *entries = (const u32 *)object[5];
  u32 value = entries[number * 5 + 3];
  if (value != 0 || number <= 0) return value;
  for (number--;; number--) {
    const u32 *entry = entries + number * 5;
    value = entry[3];
    if (value != 0) {
      u32 times = entry[6], each = entry[5];
      if (times == 0) times = 1;
      return times * each + value;
    }
    if (number <= 0) return value;
  }
}

/** 0x002F0EE8: 0x002A5E50 for each of an object's entries, 76 bytes each, added up */
u32 sum_of_002F0EE8(const u32 *object) {
  u32 sum = 0;
  int i;
  for (i = 0; i < (int)object[1]; i++) sum += sum_at_20_002A5E50((const int *)(object[0] + 76 * i));
  return sum;
}

/** 0x00207018: of a run of 12 byte entries in order, the one whose 16 bit value at 8 is a value, found by halves, or 0 */
const u32 *entry_with_00207018(const u32 *from, const u32 *end, int value) {
  for (;;) {
    int count = (int)(((u32)end - (u32)from) * 0xAAAAAAAB) >> 2;
    const u32 *middle;
    int more;
    if (count <= 0) return 0;
    if (count == 1) return *(const s16 *)(from + 2) == value ? from : 0;
    middle = from + (count >> 1) * 3;
    more = (int)((u32)value - (u32)*(const s16 *)(middle + 2));
    if (more == 0) return middle;
    if (more <= 0) {
      end = middle;
    } else {
      from = middle + 3;
    }
  }
}

/** 0x002C6E98: an entry of a list taken out of its place and put after another, each leading back by its word at 4 and on by its word at 8 */
void move_after_002C6E98(u32 *list, u32 *entry, u32 *other) {
  if ((u32 *)list[0] == entry) {
    list[0] = entry[2];
  } else {
    ((u32 *)entry[1])[2] = entry[2];
  }
  if ((u32 *)list[1] == entry) {
    list[1] = entry[1];
  } else {
    ((u32 *)entry[2])[1] = entry[1];
  }
  if (other[2] != 0) {
    ((u32 *)other[2])[1] = (u32)entry;
    entry[2] = other[2];
    other[2] = (u32)entry;
    entry[1] = (u32)other;
  } else {
    entry[1] = list[1];
    if (list[1] == 0) {
      list[0] = (u32)entry;
    } else {
      ((u32 *)list[1])[2] = (u32)entry;
    }
    entry[2] = 0;
    list[1] = (u32)entry;
  }
}

/** 0x002C6F20: an entry of a list taken out of its place and put before another, each leading back by its word at 4 and on by its word at 8 */
void move_before_002C6F20(u32 *list, u32 *entry, u32 *other) {
  if ((u32 *)list[0] == entry) {
    list[0] = entry[2];
  } else {
    ((u32 *)entry[1])[2] = entry[2];
  }
  if ((u32 *)list[1] == entry) {
    list[1] = entry[1];
  } else {
    ((u32 *)entry[2])[1] = entry[1];
  }
  if (other[1] != 0) {
    ((u32 *)other[1])[2] = (u32)entry;
    entry[1] = other[1];
    other[1] = (u32)entry;
    entry[2] = (u32)other;
  } else {
    entry[2] = list[0];
    if (list[0] == 0) {
      list[1] = (u32)entry;
    } else {
      ((u32 *)list[0])[1] = (u32)entry;
    }
    entry[1] = 0;
    list[0] = (u32)entry;
  }
}

/** 0x0028DE48: 0x0028C5E0 for an object, its word at 12 set to the table at 0x003C12E0, and the object given back */
u32 *start_0028DE48(u32 *object) {
  start_0028C5E0(object);
  object[3] = (u32)table_003C12E0;
  return object;
}

/** 0x00261368: the word at 24 of the entry 0x00261AA0 finds for a value, or 0 when it finds none */
u32 found_at_24_00261368(const u32 *object, u32 value) {
  u32 *found = with_key_00261AA0(object, &value);
  if (found == (u32 *)object[0]) return 0;
  return found[6];
}

/** 0x0027A0A8: the part of a list an object has at 24 started with 31 values from 17 on, and its words at 40 and 44 set */
int start_at_24_0027A0A8(u32 *object) {
  u32 *part = object + 6;
  start_part_0027AAD0(part, 31, 17);
  part[4] = 0;
  part[5] = (u32)table_003892B0;
  return 1;
}

/** 0x00260E00: an object's word at 4 set to what 0x00260F70 finds in the run the word at 48 of what another's word at 8 points to leads to, when there's one */
void find_00260E00(u32 *object, const u32 *other, int value) {
  const u32 *inner;
  int count;
  if (other == 0) return;
  inner = (const u32 *)other[2];
  if (inner == 0) return;
  count = inner[12] != 0 ? ((const int *)inner[12])[-1] : 0;
  object[1] = (u32)pair_with_00260F70((const u32 *)inner[12], (const u32 *)(inner[12] + ((u32)count << 3)), (s16)value);
}

/** 0x00275430: an object's words at 4 and 8 set to another and what 0x002754F8 finds in its run, and 0, or -1 when it finds nothing */
int find_00275430(u32 *object, const u32 *other, int value) {
  const u32 *inner = (const u32 *)other[2];
  int count = inner[1] != 0 ? ((const int *)inner[1])[-1] : 0;
  const u32 *found = entry_with_002754F8((const u32 *)inner[1], (const u32 *)(inner[1] + ((u32)count << 3)), (s16)value);
  if (found == 0) return -1;
  object[1] = (u32)other;
  object[2] = (u32)found;
  return 0;
}

/** 0x0024D578: of the entries an object's words from 772 to 776 point to, the first 0x00253BC0 gives a value for, or 0 */
u32 *with_0024D578(const u32 *object, int value) {
  u32 *found = 0;
  u32 **at;
  if (value == 0) return 0;
  for (at = (u32 **)object[193]; at != (u32 **)object[194]; at++) {
    if (*at != 0 && word_at_4_00253BC0((const int *)*at) == value && found == 0) found = *at;
  }
  return found;
}

/** 0x0024A328: where an object keeps the word for a value, by which of the four, the six or the two values it is, or 0 */
u32 place_for_0024A328(const u32 *object, u32 value) {
  int which = which_of_four_002499B8(value);
  if (which >= 0) return object[5] + ((u32)which << 2);
  which = which_of_six_002499F0(value);
  if (which >= 0) return object[object[4] + 6] + ((u32)which << 2);
  which = which_00249A28(value);
  if (which >= 0) return object[14] + ((u32)which << 2);
  return 0;
}

/** 0x002263B0: an object's first 128 bytes set as they start, but its words at 16 and 20 and the half of one at 78, and the object given back */
u32 *start_002263B0(u32 *object) {
  int i;
  object[23] = 0xFFFF0000;
  object[22] = 0xFFFFFFFF;
  for (i = 1; i < 4; i++) object[i] = 0;
  object[6] = 0;
  object[7] = 0;
  for (i = 12; i < 19; i++) object[i] = 0;
  *(u16 *)(object + 19) = 0;
  object[20] = 0xFFFFFFFF;
  object[21] = 0xFFFFFFFF;
  for (i = 24; i < 32; i++) object[i] = 0;
  object[0] = 0;
  for (i = 8; i < 12; i++) object[i] = 0;
  return object;
}

/** 0x00328448: a tree put right after an entry went in, by its entries' words at 20, 1 for one kind and 0 for the other, with 0x003283E0 and 0x00328378 to turn them */
void put_right_00328448(u32 *tree, u32 *entry) {
  while (entry != (u32 *)tree[2] && ((u32 *)entry[2])[5] == 1) {
    u32 *above = (u32 *)entry[2];
    u32 *top = (u32 *)above[2];
    int first = above == (u32 *)top[0];
    u32 *beside = first ? (u32 *)top[1] : (u32 *)top[0];
    if (beside[5] == 1) {
      above[5] = 0;
      beside[5] = 0;
      ((u32 *)((u32 *)entry[2])[2])[5] = 1;
      entry = (u32 *)((u32 *)entry[2])[2];
    } else if (first) {
      if (entry == (u32 *)above[1]) {
        entry = above;
        turn_00328378(tree, entry);
      }
      ((u32 *)entry[2])[5] = 0;
      ((u32 *)((u32 *)entry[2])[2])[5] = 1;
      turn_003283E0(tree, (u32 *)((u32 *)entry[2])[2]);
    } else {
      if (entry == (u32 *)above[0]) {
        entry = above;
        turn_003283E0(tree, entry);
      }
      ((u32 *)entry[2])[5] = 0;
      ((u32 *)((u32 *)entry[2])[2])[5] = 1;
      turn_00328378(tree, (u32 *)((u32 *)entry[2])[2]);
    }
  }
  ((u32 *)tree[2])[5] = 0;
}
