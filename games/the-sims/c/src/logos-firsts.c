// Twins of functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run first: each part of
// the program's own first step, which starts what that part keeps, and two that ask about a text. Each is named by its
// address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-firsts.json names it.

typedef unsigned int u32;

/** an object that's given a table: the two words 0x002D8998 clears, the table and three words of its own */
typedef struct {
  u32 cleared[2];
  const void *table;
  int on;
  u32 words[2];
} member;

/** the same with no words of its own */
typedef struct {
  u32 cleared[2];
  const void *table;
  u32 unused;
} plain_member;

extern u32 crc_0032AA18(const char *text);
extern int compare_texts_003446BC(const char *one, const char *other);
extern void *given_table_002D8998(void *object);
extern void clear_words_001246E8(int step, int which);
extern void fill_pairs_00130200(int step, int which);
extern void fill_pairs_0013BC68(int step, int which);
extern void fill_colours_00141A80(int step, int which);
extern void fill_pair_001561E8(int step, int which);
extern void fill_corners_00156A30(int step, int which);
extern void fill_pairs_00159120(int step, int which);
extern void fill_pairs_0015B440(int step, int which);

// the five objects 0x0011DEF0 starts, one after another, and the tables they're given
extern plain_member member_0035E990;
extern member member_0035E9A0, member_0035E9B8, member_0035E9D0, member_0035E9E8;
extern const char table_003AA118[], table_003AA150[];

/** 0x0011DA10: a text's CRC-32, as 0x0032AA18 works it out */
u32 crc_0011DA10(const char *text) { return crc_0032AA18(text); }

/** 0x0011DA30: whether a text is the one an object keeps at 4 */
int same_text_0011DA30(const char *object, const char *text) { return compare_texts_003446BC(text, object + 4) == 0; }

// one of the four objects with words of its own started: both words cleared, and on. It's braces alone, with no do
// around them, as the original's compiler never moves an instruction across a loop's end
#define START_MEMBER(object) { \
  member *made = &(object); \
  given_table_002D8998(made); \
  made->table = table_003AA118; \
  made->words[0] = 0; \
  made->words[1] = 0; \
  made->on = 1; \
}

/** 0x0011DEF0: the five objects started in any step for everything that isn't 0, and given their tables again in step 0 */
void start_members_0011DEF0(int step, int which) {
  if (which != 0xFFFF) return;
  if (step != 0) {
    plain_member *first = &member_0035E990;
    given_table_002D8998(first);
    first->table = table_003AA150;
    START_MEMBER(member_0035E9A0)
    START_MEMBER(member_0035E9B8)
    START_MEMBER(member_0035E9D0)
    START_MEMBER(member_0035E9E8)
  } else {
    member_0035E9E8.table = table_003AA118;
    member_0035E9D0.table = table_003AA118;
    member_0035E9B8.table = table_003AA118;
    member_0035E9A0.table = table_003AA118;
    member_0035E990.table = table_003AA150;
  }
}

/** 0x001249D0: the first step for everything of what 0x001246E8 clears */
void first_step_001249D0(void) { clear_words_001246E8(1, 0xFFFF); }

/** 0x00130318: the first step for everything of what 0x00130200 fills */
void first_step_00130318(void) { fill_pairs_00130200(1, 0xFFFF); }

/** 0x0013BF30: the first step for everything of what 0x0013BC68 fills */
void first_step_0013BF30(void) { fill_pairs_0013BC68(1, 0xFFFF); }

/** 0x00141B88: the first step for everything of what 0x00141A80 fills */
void first_step_00141B88(void) { fill_colours_00141A80(1, 0xFFFF); }

/** 0x00156298: the first step for everything of what 0x001561E8 fills */
void first_step_00156298(void) { fill_pair_001561E8(1, 0xFFFF); }

/** 0x00156B18: the first step for everything of what 0x00156A30 fills */
void first_step_00156B18(void) { fill_corners_00156A30(1, 0xFFFF); }

/** 0x001591A8: the first step for everything of what 0x00159120 fills */
void first_step_001591A8(void) { fill_pairs_00159120(1, 0xFFFF); }

/** 0x0015B4C8: the first step for everything of what 0x0015B440 fills */
void first_step_0015B4C8(void) { fill_pairs_0015B440(1, 0xFFFF); }
