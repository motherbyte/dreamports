// More twins of the functions of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run:
// ones that go round a list, a run or a table, each named by its address in the comment above it, with every value it
// uses where the console keeps it, as games/the-sims/proof/addresses.json names them.

#include "ps2.h"

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

// what these twins reach by its address, named by where the original has it
extern u32 value_003D0334, value_003D0370, value_003D0320, value_003D0324;
extern const u32 value_003D02B0[];
extern const char table_003BE970[], table_003BEBD0[];

// twins in the version's other files that these call
void let_go_0027AE18(u32 *object, u32 *entry);
u32 count_00322F08(const u32 *object);
int inner_at_4_0026EDB0(int **object);
u32 **where_at_12_0028CDC0(const u32 *object, u32 value);

/** 0x001D4420: the words from one place up to another copied, and where the copy ends */
u32 *copy_words_001D4420(const u32 *from, const u32 *end, u32 *to) {
  while (from != end) *to++ = *from++;
  return to;
}

/** 0x0023FAA0: the words from one place up to another copied, and where the copy ends */
u32 *copy_words_0023FAA0(const u32 *from, const u32 *end, u32 *to) {
  while (from != end) *to++ = *from++;
  return to;
}

/** 0x00250C58: the words from one place up to another copied, and where the copy ends */
u32 *copy_words_00250C58(const u32 *from, const u32 *end, u32 *to) {
  while (from != end) *to++ = *from++;
  return to;
}

/** 0x00262798: the words from one place up to another copied, and where the copy ends */
u32 *copy_words_00262798(const u32 *from, const u32 *end, u32 *to) {
  while (from != end) *to++ = *from++;
  return to;
}

/** 0x0028D210: the words from one place up to another copied, and where the copy ends */
u32 *copy_words_0028D210(const u32 *from, const u32 *end, u32 *to) {
  while (from != end) *to++ = *from++;
  return to;
}

/** 0x0028D598: the words from one place up to another copied, and where the copy ends */
u32 *copy_words_0028D598(const u32 *from, const u32 *end, u32 *to) {
  while (from != end) *to++ = *from++;
  return to;
}

/** 0x00294EF0: four bytes set from another four, unless they're the same ones, and where they are */
u8 *copy_four_00294EF0(u8 *to, const u8 *from) {
  if (to != from) {
    to[0] = from[0];
    to[1] = from[1];
    to[2] = from[2];
    to[3] = from[3];
  }
  return to;
}

/** 0x001FA8E8: in the tree an object's first word is the end of, the first entry whose word at 16 isn't less than a value, or the end */
u32 *first_not_less_001FA8E8(const u32 *object, const int *value) {
  u32 *found = (u32 *)object[0];
  u32 *at = (u32 *)found[1];
  while (at != 0) {
    if ((int)at[4] < *value) {
      at = (u32 *)at[3];
    } else {
      found = at;
      at = (u32 *)at[2];
    }
  }
  return found;
}

/** 0x001FA928: in the tree an object's first word is the end of, the first entry whose word at 16 is more than a value, or the end */
u32 *first_more_001FA928(const u32 *object, const int *value) {
  u32 *found = (u32 *)object[0];
  u32 *at = (u32 *)found[1];
  while (at != 0) {
    if (*value < (int)at[4]) {
      found = at;
      at = (u32 *)at[2];
    } else {
      at = (u32 *)at[3];
    }
  }
  return found;
}

/** 0x0024D608: of the entries an object's words from 772 to 776 point to, the first whose word at 8 is a value, or 0 */
u32 *with_at_8_0024D608(const u32 *object, u32 value) {
  u32 **end = (u32 **)object[194];
  u32 **at = (u32 **)object[193];
  u32 *found = 0;
  while (at != end) {
    u32 *entry = *at;
    if (entry != 0 && entry[2] == value && found == 0) found = entry;
    at++;
  }
  return found;
}

/** 0x002DA400: an object's word from 40 on for the highest bit of a size */
u32 by_size_002DA400(const u32 *object, u32 size) {
  u32 place = 0;
  if (size >> 1 != 0) {
    place = 1;
    while (size >> ((place + 1) & 31) != 0) place++;
  }
  return object[10 + place];
}

/** 0x003194C0: how many letters a text of 16 bit values has, or 0 when there's none */
int length_wide_003194C0(const u16 *text) {
  int count = 0;
  if (text == 0) return 0;
  while (*text != 0) {
    text++;
    count++;
  }
  return count;
}

/** 0x0027AA80: an object's values, as many as its word at 4 says, where its word at 12 points, set from another's */
void copy_at_12_0027AA80(const volatile u32 *object, const volatile u32 *other) {
  int i;
  for (i = 0; i < (int)object[1]; i++) {
    const volatile u32 *from = (const volatile u32 *)other[3];
    volatile u32 *to = (volatile u32 *)object[3];
    to[i] = from[i];
  }
}

/** 0x00293C00: an object's 16 bit values, as many as its word at 4 says, where its word at 8 points, cleared */
void clear_shorts_00293C00(const volatile u32 *object) {
  int i;
  for (i = 0; i < (int)object[1]; i++) ((volatile u16 *)object[2])[i] = 0;
}

/** 0x0028C588: an object put first in the list the value at 0x003D0370 starts */
void add_first_0028C588(u32 *object) {
  object[0] = value_003D0370;
  value_003D0370 = (u32)object;
}

/** 0x0027EF60: 0x0027AE18 for an entry, with what the word at 84 of what the value at 0x003D0334 points to is */
void let_go_0027EF60(u32 *entry) {
  let_go_0027AE18((u32 *)((const u32 *)value_003D0334)[21], entry);
}

/** 0x00249A28: which of the two words at 0x003D02B0 is a value, or -1 */
int which_00249A28(u32 value) {
  int i;
  for (i = 0; i < 2; i++) {
    if (value_003D02B0[i] == value) return i;
  }
  return -1;
}

/** 0x00268FA8: an object started with the next number, put first in the list the value at 0x003D0320 starts, and given back */
u32 *start_00268FA8(u32 *object) {
  u32 number = value_003D0324;
  u32 next = value_003D0320;
  object[2] = number;
  object[3] = (u32)table_003BE970;
  object[0] = next;
  object[1] = 0;
  value_003D0324 = number + 1;
  value_003D0320 = (u32)object;
  return object;
}

/** 0x0031DA90: the first word of the first entry of a list, or 0 when it has none */
u32 first_0031DA90(const u32 *object) {
  if (count_00322F08(object) == 0) return 0;
  return *(const u32 *)object[0];
}

/** 0x0026D7B0: the text an object's first word leads to, or the one at 0x003BEBD0 when it has none */
u32 text_of_0026D7B0(int **object) {
  u32 text = 0;
  if (inner_at_4_0026EDB0(object) != 0) text = (u32)object[0][0];
  if (text == 0) text = (u32)table_003BEBD0;
  return text;
}

/** 0x0028CAC0: how many words the entry 0x0028CDC0 finds has, from where its first word points up to its second, or 0 when it finds none */
int count_of_0028CAC0(const u32 *object, u32 value) {
  u32 **at = where_at_12_0028CDC0(object, value);
  const u32 *entry;
  if (at == (u32 **)object[2]) return 0;
  entry = *at;
  return (int)(entry[1] - entry[0]) >> 2;
}
