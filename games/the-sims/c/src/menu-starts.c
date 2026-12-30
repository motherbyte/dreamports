// More twins of the functions of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run:
// objects and tables started, and entries looked up. Each is named by its address in the comment above it, with what it
// reaches where the console keeps it, as games/the-sims/c/proof/addresses/menu-starts.json names it.

typedef unsigned int u32;
typedef unsigned short u16;
typedef short s16;

/** a list's three words */
typedef struct { u32 words[3]; } list;

/** an entry of the table of 0x0023B600, with the next one of its row at 124 */
typedef struct entry {
  u32 words[31];
  struct entry *next;
} entry;

/** the table of 0x0023B600, an entry's row by the low 8 bits of its value */
typedef struct {
  u32 words[8];
  entry *rows[256];
} rows;

// what these twins reach by its address, named by where the original has it
extern u32 words_004E0B90[4][64];
extern int orders_004E0F90[4][5];
extern const char table_003B81D8[], table_003BA778[], table_003BA798[], table_003BA9D8[];

// twins in the version's other files that these call
void *fill_0034330C(void *start, int byte, u32 count);
const u32 *entry_with_00207018(const u32 *from, const u32 *end, int value);
u32 *start_00208920(u32 *object, const u32 *other);
u32 *start_00268FA8(u32 *object);
int inner_at_28_002266A0(entry *object);

/** 0x00205EB0: for each of four players, the word for every set of six buttons, which has each button's own in it: the
 *  first four buttons' go one step round for each player, and the last two's swap for every other one. Then the order
 *  the player goes round the other three in, from the next one on */
void fill_tables_00205EB0(void) {
  int player;
  for (player = 0; player < 4; player++) {
    int i, set, each;
    u32 button;
    fill_0034330C(words_004E0B90[player], 0, sizeof words_004E0B90[player]);
    for (i = 0; i < 6; i++) {
      button = 1 << i;
      if (button == 32) {
        if (player & 1) words_004E0B90[player][button] = 16;
        else words_004E0B90[player][button] = button;
      } else if (button == 16) {
        if (player & 1) words_004E0B90[player][button] = 32;
        else words_004E0B90[player][button] = button;
      } else {
        u32 word = button;
        int step;
        for (step = 0; step < player; step++) {
          word <<= 1;
          if (word > 8) word = 1;
        }
        words_004E0B90[player][button] = word;
      }
    }
    for (set = 1; set < 64; set++) {
      if (words_004E0B90[player][set] == 0) {
        for (each = 0; each < 6; each++) {
          button = 1 << each;
          if (set & button) words_004E0B90[player][set] |= words_004E0B90[player][button];
        }
      }
    }
    fill_0034330C(orders_004E0F90[player], 0, sizeof orders_004E0F90[player]);
    for (i = 1; i < 5; i++) {
      int other = i + player;
      if (other > 4) other -= 4;
      orders_004E0F90[player][i] = other;
    }
  }
}

/** 0x002072B8: an object started with the entry whose 16 bit value at 8 is a value, of the run of 12 byte entries another object's word at 8 leads to, or with none */
void start_with_entry_002072B8(u32 *object, const u32 *other, s16 value) {
  object[1] = 0;
  object[2] = 0;
  if (other != 0 && other[2] != 0) {
    const u32 *run = (const u32 *)(other[2] + 16);
    const u32 *from = (const u32 *)run[0];
    int count = from != 0 ? (int)from[-1] : 0;
    object[2] = (u32)entry_with_00207018(from, (const u32 *)(run[0] + count * 12), value);
  }
}

/** 0x002089D0: an object started from another, as 0x00208920 starts one, with a table of its own and eleven more values, and given back */
u32 *start_002089D0(u32 *object, const u32 *other) {
  start_00208920(object, other);
  object[4] = (u32)table_003B81D8;
  object[8] = other[10];
  object[5] = other[7];
  object[6] = other[8];
  object[7] = other[9];
  object[9] = other[11];
  object[10] = other[12];
  object[11] = other[13];
  object[12] = other[14];
  ((float *)object)[13] = ((const float *)other)[15];
  object[14] = other[16];
  object[15] = other[17];
  return object;
}

// a list started, with nothing in it
#define START_LIST(at) ({ list *one = (list *)(at); one->words[0] = 0; one->words[1] = 0; one->words[2] = 0; one; })

/** 0x00234D78: an object started, with its two tables, its seven lists empty and its other values cleared, and given back */
u32 *start_00234D78(u32 *object) {
  object[0] = (u32)table_003BA9D8;
  start_00268FA8(object + 1);
  object[4] = (u32)table_003BA778;
  object[0] = (u32)table_003BA798;
  START_LIST(object + 7);
  START_LIST(object + 10);
  START_LIST(object + 2063);
  START_LIST(object + 2066);
  START_LIST(object + 2070);
  START_LIST(object + 2073);
  START_LIST(object + 2076);
  object[5] = 0;
  object[13] = 0;
  object[14] = 0;
  *(u16 *)(object + 2069) = 0;
  object[2079] = 0;
  object[6] = 0;
  return object;
}

/** 0x0023B600: the entry with a value, in the row of a table its low 8 bits name, put first in its row, or 0 */
entry *entry_with_0023B600(rows *table, int value) {
  const int *wanted = &value;
  int row = value & 0xFF;
  entry *before = 0;
  entry *at;
  for (at = table->rows[row]; at != 0; before = at, at = at->next) {
    int sought = *wanted;
    if (sought == inner_at_28_002266A0(at)) {
      if (before != 0) {
        before->next = at->next;
        at->next = table->rows[row];
        table->rows[row] = at;
      }
      break;
    }
  }
  return at;
}
