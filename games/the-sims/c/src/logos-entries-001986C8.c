// Twin of the function of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x001986C8: an
// object's lists started, and eight groups of five named entries filled in with their names, their second text, and
// their numbers.

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/** a text in some room, and how many letters the room has, as logos-texts-00198528.c lays it out */
typedef struct { u16 *letters; int size; } wide_text;

/** an object with two texts, each with its room, and five words */
typedef struct {
  wide_text name;
  u16 name_room[16];
  wide_text other;
  u16 other_room[4];
  u32 at_56, at_60, at_64, at_68, at_72;
} named;

/** a list's three words, as logos-starts.c lays it out */
typedef struct { u32 words[3]; } list;

/** the object this starts: three words, five bytes, thirty-two lists and forty named entries */
typedef struct {
  u32 at_0, at_4, at_8;
  u8 at_12, at_13, at_14, at_15, at_16;
  u8 padding[3];
  list lists[32];
  named entries[8][5];
} board;

// twins in the version's other files that these call
list *start_lists_002018F8(list *lists);
named *start_00198528(named *object);
void clear_first_002075E0(wide_text *object);
void add_002075F0(wide_text *object, const u16 *letters, int count);

/** 0x001986C8: an object started with its lists and forty named entries, in eight groups of five: each group's names
 *  are JASON, JACOB, DAVID, HOOF and BEN, their second texts EOR, the words at 56 run 100 down by 20 and those at 60,
 *  64, 68 and 72 run 25 down by 5, and the object given back */
board *start_001986C8(board *object) {
  u16 word[8];
  named *five;
  int group, i;
  object->at_14 = 0;
  object->at_15 = 0;
  object->at_8 = 1;
  object->at_13 = 10;
  object->at_16 = (u8)-1;
  object->at_0 = 1;
  object->at_4 = 1;
  start_lists_002018F8(object->lists);
  object->at_12 = 10;
  for (group = 0; group < 8; group++) {
    for (i = 0; i < 5; i++) start_00198528(&object->entries[group][i]);
  }
  for (group = 0; group < 8; group++) {
    five = object->entries[group];
    word[0] = 'J'; word[1] = 'A'; word[2] = 'S'; word[3] = 'O'; word[4] = 'N'; word[5] = 0;
    clear_first_002075E0(&five[0].name);
    add_002075F0(&five[0].name, word, -1);
    word[0] = 'J'; word[1] = 'A'; word[2] = 'C'; word[3] = 'O'; word[4] = 'B'; word[5] = 0;
    clear_first_002075E0(&five[1].name);
    add_002075F0(&five[1].name, word, -1);
    word[0] = 'D'; word[1] = 'A'; word[2] = 'V'; word[3] = 'I'; word[4] = 'D'; word[5] = 0;
    clear_first_002075E0(&five[2].name);
    add_002075F0(&five[2].name, word, -1);
    word[0] = 'H'; word[1] = 'O'; word[2] = 'O'; word[3] = 'F'; word[4] = 0;
    clear_first_002075E0(&five[3].name);
    add_002075F0(&five[3].name, word, -1);
    word[0] = 'B'; word[1] = 'E'; word[2] = 'N'; word[3] = 0;
    clear_first_002075E0(&five[4].name);
    add_002075F0(&five[4].name, word, -1);
    word[0] = 'E'; word[1] = 'O'; word[2] = 'R'; word[3] = 0;
    for (i = 0; i < 5; i++) {
      clear_first_002075E0(&five[i].other);
      add_002075F0(&five[i].other, word, 4);
      five[i].at_56 = 100 - i * 20;
      five[i].at_60 = 25 - i * 5;
      five[i].at_64 = 25 - i * 5;
      five[i].at_68 = 25 - i * 5;
      five[i].at_72 = 25 - i * 5;
    }
  }
  return object;
}
