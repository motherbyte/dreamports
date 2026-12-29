// More twins of the functions of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run:
// searches, trees and the starts of objects, each named by its address in the comment above it, with every value it
// uses where the console keeps it, as games/the-sims/proof/addresses.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned char u8;
typedef short s16;
typedef long long s64;

// what these twins reach by its address, named by where the original has it
extern u32 value_003D0878, value_003D09C8;
extern u32 table_003A1170[], table_003A11C0[];
extern const char table_003C10E0[], table_003C06D0[];

// twins in the version's other files that these call
void add_first_0028C588(u32 *object);
void set_at_4_0028C680(u32 *object, u32 value);
void put_first_0027F458(u32 *object, u32 *other);
u8 *start_00263040(u8 *object);
int without_sign_00342E30(int value);

/** 0x00134ED0: the next byte of an object's run, whole when its word at 44 is set, and else half of it with half of the one after */
int next_byte_00134ED0(u32 *object) {
  u32 place = object[9];
  int value;
  if (object[11] != 0) {
    value = *(const u8 *)(object[5] + place);
    object[9] = place + 1;
  } else {
    const u8 *from = (const u8 *)object[5];
    value = from[place];
    object[9] = place + 1;
    value = (value & 15) << 4 | from[place + 1] >> 4;
  }
  return value;
}

/** 0x00208760: the next of a run of made-up numbers: the value at 0x003D0878 times 1103515245 and 12345 more, the upper half of which is given back */
u32 next_number_00208760(void) {
  u32 seed = value_003D0878;
  u32 low = seed & 0xFFFF, high = seed >> 16;
  value_003D0878 = seed * 0x41C64E6D + 12345;
  return ((low * 20077 + 12345) >> 16) + low * 16838 + high * 20077 + (high * 16838 << 16);
}

/** 0x001F2608: the product of two 64 bit numbers */
s64 times_001F2608(s64 a, s64 b) { return a * b; }

/** 0x002071A8: the word of a number, counted from 1, in the run an object's word at 8 leads to, which keeps how many it has just before it, or 0 */
u32 word_of_002071A8(const u32 *object, int number) {
  const u32 *run = (const u32 *)object[2];
  int count;
  if (run == 0) return 0;
  if (number <= 0) return 0;
  count = run[0] != 0 ? ((const int *)run[0])[-1] : 0;
  if (count < number) return 0;
  return ((const u32 *)((const u32 *)object[2])[0])[number - 1];
}

/** 0x0028C5E0: an object started with the table at 0x003C10E0, 0x0028C588 and 0x0028C680 for it, and given back */
u32 *start_0028C5E0(u32 *object) {
  object[2] = 0;
  object[3] = (u32)table_003C10E0;
  add_first_0028C588(object);
  set_at_4_0028C680(object, 0);
  return object;
}

/** 0x0027AAD0: a part of a list started, when it isn't yet, with so many values of 0x80000000 from 28 on and its first number */
int start_part_0027AAD0(u32 *part, int count, u32 first) {
  if (part[0] == 0) {
    int i;
    part[2] = first;
    part[3] = (u32)(part + 7);
    part[1] = count;
    part[6] = 0;
    for (i = 0; i < (int)part[1]; i++) ((u32 *)part[3])[i] = 0x80000000;
  }
  part[0] = 1;
  return 1;
}

/** 0x0027ABC8: a part of a list started, when it isn't yet, with so many values of 0x80000000 from 28 on and its first number */
int start_part_0027ABC8(u32 *part, int count, u32 first) {
  if (part[0] == 0) {
    int i;
    part[2] = first;
    part[3] = (u32)(part + 7);
    part[1] = count;
    part[6] = 0;
    for (i = 0; i < (int)part[1]; i++) ((u32 *)part[3])[i] = 0x80000000;
  }
  part[0] = 1;
  return 1;
}

/** 0x0027AB50: a part of a list started as 0x0027AAD0 does, with its word at 168 set to where it has 68 too */
int start_part_0027AB50(u32 *part, int count, u32 first) {
  if (part[0] == 0) {
    int i;
    part[2] = first;
    part[3] = (u32)(part + 7);
    part[42] = (u32)(part + 17);
    part[1] = count;
    part[6] = 0;
    for (i = 0; i < (int)part[1]; i++) ((u32 *)part[3])[i] = 0x80000000;
  }
  part[0] = 1;
  return 1;
}

/** 0x002826A0: whether a place is as near an object's words at 36 and 40 as its words at 88 and 84 say */
int near_002826A0(const int *object, u32 across, u32 down) {
  int away = without_sign_00342E30((int)(across - (u32)object[9]));
  if (object[22] < away) return 0;
  away = without_sign_00342E30((int)(down - (u32)object[10]));
  return !(object[21] < away);
}

/** 0x0028A3A0: how many bits of a byte are set */
int bits_of_0028A3A0(u32 value) {
  int count = value & 1;
  if (value & 2) count++;
  if (value & 4) count++;
  if (value & 8) count++;
  if (value & 16) count++;
  if (value & 32) count++;
  if (value & 64) count++;
  if (value & 128) count++;
  return count;
}

/** 0x00295C68: an object's first 16 words set as they start, and the object given back */
u32 *start_00295C68(u32 *object) {
  object[0] = 1024;
  object[3] = 4;
  object[7] = 2;
  object[8] = 120;
  object[9] = 8;
  object[11] = 1;
  object[1] = 0;
  object[2] = 0;
  object[4] = 0;
  object[5] = 0;
  object[6] = 2;
  object[10] = 1;
  object[12] = 0;
  object[13] = 0;
  object[14] = 0;
  object[15] = 0;
  return object;
}

/** 0x00280918: an object started with the table at 0x003C06D0, put in the list of what the value at 0x003D09C8 points to, and given back */
u32 *start_00280918(u32 *object) {
  u32 *list = (u32 *)value_003D09C8;
  object[3] = 0;
  object[0] = (u32)table_003C06D0;
  object[1] = 1;
  object[5] = 1024;
  object[6] = 512;
  object[7] = 60;
  put_first_0027F458(list, object);
  return object;
}

/** 0x00192758: 0x00263040 for each of an object's eight entries of 196 bytes from 12 on, its word at 1632 cleared, and the object given back */
u8 *start_eight_00192758(u8 *object) {
  int i;
  for (i = 0; i < 8; i++) start_00263040(object + 12 + 196 * i);
  *(u32 *)(object + 1632) = 0;
  return object;
}

/** 0x00320F58: an entry of a tree put below the one its first word leads to, which takes its place, with 0x003A1170 where there's none */
void turn_00320F58(u32 *tree, u32 *entry) {
  u32 *other = (u32 *)entry[0];
  u32 *above;
  entry[0] = other[1];
  if ((u32 *)other[1] != table_003A1170) ((u32 *)other[1])[2] = (u32)entry;
  if (other != table_003A1170) other[2] = entry[2];
  above = (u32 *)entry[2];
  if (above == 0) {
    tree[2] = (u32)other;
  } else if ((u32 *)above[1] == entry) {
    above[1] = (u32)other;
  } else {
    above[0] = (u32)other;
  }
  other[1] = (u32)entry;
  if (entry != table_003A1170) entry[2] = (u32)other;
}

/** 0x00328378: an entry of a tree put below the one its word at 4 leads to, which takes its place, with 0x003A11C0 where there's none */
void turn_00328378(u32 *tree, u32 *entry) {
  u32 *other = (u32 *)entry[1];
  u32 *above;
  entry[1] = other[0];
  if ((u32 *)other[0] != table_003A11C0) ((u32 *)other[0])[2] = (u32)entry;
  if (other != table_003A11C0) other[2] = entry[2];
  above = (u32 *)entry[2];
  if (above == 0) {
    tree[2] = (u32)other;
  } else if ((u32 *)above[0] == entry) {
    above[0] = (u32)other;
  } else {
    above[1] = (u32)other;
  }
  other[0] = (u32)entry;
  if (entry != table_003A11C0) entry[2] = (u32)other;
}

/** 0x003283E0: an entry of a tree put below the one its first word leads to, which takes its place, with 0x003A11C0 where there's none */
void turn_003283E0(u32 *tree, u32 *entry) {
  u32 *other = (u32 *)entry[0];
  u32 *above;
  entry[0] = other[1];
  if ((u32 *)other[1] != table_003A11C0) ((u32 *)other[1])[2] = (u32)entry;
  if (other != table_003A11C0) other[2] = entry[2];
  above = (u32 *)entry[2];
  if (above == 0) {
    tree[2] = (u32)other;
  } else if ((u32 *)above[1] == entry) {
    above[1] = (u32)other;
  } else {
    above[0] = (u32)other;
  }
  other[1] = (u32)entry;
  if (entry != table_003A11C0) entry[2] = (u32)other;
}

/** 0x00209620: of a run of pairs in order, the one whose second word is a value, found by halves, or 0 */
const u32 *pair_with_00209620(const u32 *from, const u32 *end, int value) {
  for (;;) {
    int count = (int)((u32)end - (u32)from) >> 3;
    const u32 *middle;
    int more;
    if (count <= 0) return 0;
    if (count == 1) return (int)from[1] == value ? from : 0;
    middle = from + (count >> 1) * 2;
    more = (int)((u32)value - middle[1]);
    if (more == 0) return middle;
    if (more <= 0) {
      end = middle;
    } else {
      from = middle + 2;
    }
  }
}

/** 0x00260F70: of a run of pairs in order, the one whose second word is a value, found by halves, or 0 */
const u32 *pair_with_00260F70(const u32 *from, const u32 *end, int value) {
  for (;;) {
    int count = (int)((u32)end - (u32)from) >> 3;
    const u32 *middle;
    int more;
    if (count <= 0) return 0;
    if (count == 1) return (int)from[1] == value ? from : 0;
    middle = from + (count >> 1) * 2;
    more = (int)((u32)value - middle[1]);
    if (more == 0) return middle;
    if (more <= 0) {
      end = middle;
    } else {
      from = middle + 2;
    }
  }
}

/** 0x002754F8: of a run of 8 byte entries in order, the one whose 16 bit value at 4 is a value, found by halves, or 0 */
const u32 *entry_with_002754F8(const u32 *from, const u32 *end, int value) {
  for (;;) {
    int count = (int)((u32)end - (u32)from) >> 3;
    const u32 *middle;
    int more;
    if (count <= 0) return 0;
    if (count == 1) return *(const s16 *)(from + 1) == value ? from : 0;
    middle = from + (count >> 1) * 2;
    more = (int)((u32)value - (u32)*(const s16 *)(middle + 1));
    if (more == 0) return middle;
    if (more <= 0) {
      end = middle;
    } else {
      from = middle + 2;
    }
  }
}

/** 0x00261AA0: in the tree an object's first word is the end of, the entry whose word at 16 is a value, or the end */
u32 *with_key_00261AA0(const u32 *object, const u32 *value) {
  u32 *found = (u32 *)object[0];
  u32 *at = (u32 *)found[1];
  u32 *end;
  while (at != 0) {
    if (at[4] < *value) {
      at = (u32 *)at[3];
    } else {
      found = at;
      at = (u32 *)at[2];
    }
  }
  end = (u32 *)object[0];
  if (found == end || *value < found[4]) return end;
  return found;
}

/** 0x002757A0: where the next word is of the run the word at 4 of what an object's first word points to leads to, or the last one when there's no next */
u32 next_002757A0(u32 *object) {
  const u32 *list = (const u32 *)object[0];
  int count = list[1] != 0 ? ((const int *)list[1])[-1] : 0;
  int place = (int)object[1];
  if (place < count) {
    object[1] = place + 1;
    return list[1] + ((u32)place << 2);
  }
  count = list[1] != 0 ? ((const int *)list[1])[-1] : 0;
  return list[1] + ((u32)(count - 1) << 2);
}
