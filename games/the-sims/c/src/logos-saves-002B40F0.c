// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002B40F0 to
// 0x002B5B88 and that call another, already made: the names of a save's files put together, and what the console's
// browser shows of a save filled in. Each is named by its address in the comment above it.

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/** what the console's browser reads of a save: its title, its colours and lights, and the names of its three pictures */
typedef struct {
  char mark[4];
  u16 at_4, line_break;
  u32 at_8, clear;
  int corners[4][4];
  float directions[3][4], lights[3][4], everywhere[4];
  char title[68];
  char picture[64], copied[64], deleted[64];
  u8 rest[512];
} browser;

/** a save, one of the eleven kept */
typedef struct {
  int number;
  u32 at_4, at_8;
  u32 given[6];
  browser shown;
} save;

/** the saves, and what goes with them */
typedef struct {
  const u32 *table;
  u32 at_4, at_8, unknown[3];
  save saves[11];
  int chosen;
  u32 at_11028;
} saves;

// twins in the version's other files that these call
void *copy_002C72F8(void *to, const void *from, u32 size);
char *copy_text_00344800(char *to, const char *from);
int length_00344914(const char *text);
char *copy_letters_00344C60(char *to, const char *from, u32 room);

/** 0x002B40F0: the name of a save's own file: the thirteen letters an object has at 8, the save's name, a slash, and the
 *  save's name again */
void name_file_002B40F0(const char *object, char *to, const char *name) {
  int length = length_00344914(name);
  copy_002C72F8(to, object + 8, 13);
  copy_002C72F8(to + 13, name, length);
  *(to + 13 + length) = '/';
  copy_002C72F8(to + 13 + length + 1, name, length + 1);
}

/** 0x002B5A10: thirteen letters put after a slash at 8 */
void name_after_slash_002B5A10(char *to, const char *name) {
  copy_002C72F8(to + 9, name, 13);
  to[8] = '/';
}

/** 0x002B5B88: what one save is given: six words, and what the console's browser shows of it, which is its mark, the
 *  names of its three pictures, its colours, the lights' directions and colours, and how clear what's behind it is */
void give_save_002B5B88(saves *object, int which, u32 first, u32 second, u32 third, u32 fourth, u32 fifth, u32 sixth,
                        const char *picture, const char *copied, const char *deleted, const void *corners,
                        const void *directions, const void *lights, const void *everywhere) {
  save *one;
  object->saves[which].given[0] = first;
  object->saves[which].given[1] = second;
  object->saves[which].given[2] = third;
  object->saves[which].given[3] = fourth;
  object->saves[which].given[4] = fifth;
  object->saves[which].given[5] = sixth;
  one = &object->saves[which];
  copy_text_00344800(one->shown.mark, "PS2D");
  copy_letters_00344C60(one->shown.picture, picture, 32);
  copy_letters_00344C60(one->shown.copied, copied, 32);
  copy_letters_00344C60(one->shown.deleted, deleted, 32);
  copy_002C72F8(one->shown.corners, corners, 64);
  copy_002C72F8(one->shown.directions, directions, 48);
  copy_002C72F8(one->shown.lights, lights, 48);
  copy_002C72F8(one->shown.everywhere, everywhere, 16);
  object->saves[which].shown.clear = 96;
}
