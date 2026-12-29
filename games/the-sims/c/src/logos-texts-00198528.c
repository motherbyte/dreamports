// Twins of eleven functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x00198528 and 0x002A82E0 and that call another, already made: five start-up steps, two objects started, and what's
// done with texts, letters added to the end of one, one compared with a part of another, and where one is. Each is
// named by its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-texts-00198528.json names it.

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/** a text in some room, and how many letters the room has, of 16 bits or of 8 */
typedef struct { u16 *letters; int size; } wide_text;
typedef struct { char *letters; int size; } text;

/** an object with two texts, each with its room, and five words */
typedef struct {
  wide_text name;
  u16 name_room[16];
  wide_text other;
  u16 other_room[4];
  u32 at_56, at_60, at_64, at_68, at_72;
} named;

/** an object 0x002A82E0 starts, as logos-kept-002B2598.c lays it out, with one more word */
typedef struct { const u32 *table; u32 inside; u32 at_8, at_12, at_16, at_20; } holder;

// a table an object is given as it's made, which no twin rewrites, and a text with nothing in it
extern const u32 table_003C3958[];
extern const char text_003BEBE0[];

// twins in the version's other files that these call
void fill_pairs_001E2AF0(int step, int which);
void start_001FBE28(int step, int which);
void start_002139D8(int step, int which);
void start_00252AE0(int step, int which);
void start_00258DE8(int step, int which);
u32 *start_text_00207588(wide_text *object, u16 *room, u32 size);
int word_at_4_002075B8(const wide_text *object);
int length_of_002075C0(const wide_text *object);
void clear_first_002075E0(wide_text *object);
int word_at_4_00207F38(const text *object);
int length_of_00207F40(const text *object);
int length_0026A0F0(const u16 *letters);
int length_00344914(const char *letters);
void nothing_0026F080(void);
const char *inner_first_0026F0E8(int **object);
int zero_0026FB10(void);
u32 inner_at_4_00273560(int **object);
holder *start_002B2598(holder *object);
int compare_00343174(const char *one, const char *other, u32 count);

/** 0x00198528: an object's two texts started with nothing in them, in rooms of 16 and 4 letters, its five words
 *  cleared, and the object given back */
named *start_00198528(named *object) {
  start_text_00207588(&object->name, object->name_room, 16);
  start_text_00207588(&object->other, object->other_room, 4);
  clear_first_002075E0(&object->name);
  clear_first_002075E0(&object->other);
  object->at_56 = 0;
  object->at_60 = 0;
  object->at_64 = 0;
  object->at_68 = 0;
  object->at_72 = 0;
  return object;
}

/** 0x001E2CC8: what 0x001E2AF0 does as the program starts */
void start_001E2CC8(void) { fill_pairs_001E2AF0(1, 0xFFFF); }

/** 0x001FBE58: what 0x001FBE28 does as the program starts */
void start_001FBE58(void) { start_001FBE28(1, 0xFFFF); }

/** 0x002075F0: letters of 16 bits added to the end of a text, all of them or as many as asked for, and no more than
 *  its room holds with the 0 that ends them */
void add_002075F0(wide_text *object, const u16 *letters, int count) {
  int had, i;
  if (!letters) return;
  if (count < 0) {
    count = length_0026A0F0(letters);
  } else {
    int length;
    for (length = 0; length < count && letters[length]; length++);
    if (length < count) count = length;
  }
  had = length_of_002075C0(object);
  if (count + had >= word_at_4_002075B8(object)) count = word_at_4_002075B8(object) - had - 1;
  for (i = 0; i < count; i++) object->letters[had + i] = letters[i];
  object->letters[had + i] = 0;
}

/** 0x00207F70: letters added to the end of a text, all of them or as many as asked for, and no more than its room holds
 *  with the 0 that ends them */
void add_00207F70(text *object, const char *letters, int count) {
  int had, i;
  if (!letters) return;
  if (count < 0) {
    count = length_00344914(letters);
  } else {
    int length;
    for (length = 0; length < count && letters[length]; length++);
    if (length < count) count = length;
  }
  had = length_of_00207F40(object);
  if (count + had >= word_at_4_00207F38(object)) count = word_at_4_00207F38(object) - had - 1;
  for (i = 0; i < count; i++) object->letters[had + i] = letters[i];
  object->letters[had + i] = 0;
}

/** 0x00213C00: what 0x002139D8 does as the program starts */
void start_00213C00(void) { start_002139D8(1, 0xFFFF); }

/** 0x00252D58: what 0x00252AE0 does as the program starts */
void start_00252D58(void) { start_00252AE0(1, 0xFFFF); }

/** 0x00258E60: what 0x00258DE8 does as the program starts */
void start_00258E60(void) { start_00258DE8(1, 0xFFFF); }

/** 0x00270200: a text from one place on compared with letters given, as many as asked for but no more than there are:
 *  0 when they're the same and end together, less when the text comes first, more when the letters do */
int compare_00270200(int **object, u32 from, const char *letters, u32 count, u32 length) {
  int apart;
  if (inner_at_4_00273560(object) < from) nothing_0026F080();
  if (length < count) count = length;
  if (inner_at_4_00273560(object) == 0) {
    if (letters) return zero_0026FB10() - *(const signed char *)letters;
    return zero_0026FB10();
  }
  apart = compare_00343174(inner_first_0026F0E8(object) + from, letters, count);
  if (apart) return apart;
  return inner_at_4_00273560(object) - from - length;
}

/** 0x00272148: where a text's letters are, or a text with nothing in it when it has none */
const char *letters_00272148(int **object) {
  const char *letters = inner_first_0026F0E8(object);
  if (!letters) return text_003BEBE0;
  return letters;
}

/** 0x002A82E0: an object started as 0x002B2598 does, with a table of its own and one more word cleared, and given
 *  back */
holder *start_002A82E0(holder *object) {
  start_002B2598(object);
  object->at_20 = 0;
  object->table = table_003C3958;
  return object;
}
