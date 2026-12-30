// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002D87D0 to
// 0x002E11C0 and that call another, already made: most start or read what keeps the buttons and the sticks. Each is
// named by its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-controls.json names it.

typedef unsigned int u32;

/** sixteen buttons and two sticks, as logos-buttons.c lays them out */
typedef struct { u32 words[82]; } buttons;

/** the same, as they were at one step, and a word more */
typedef struct { buttons then; u32 at_328; } step;

/** the buttons as they are, and as they were at the last 32 steps */
typedef struct {
  int number;
  int flags;
  buttons now;
  int which;
  step *kept;
  step past[32];
  u32 at_10968[2];
  int at_10976[2][2];
  int pairs[16][2];
  const u32 *table;
} controls;

// tables two objects are given as they're made, which no twin rewrites
extern const u32 table_003C73B0[];
extern const u32 table_003C7698[];
extern u32 object_00392510[];
// The original's assembler made the loop over the 32 steps in 0x002DA560 seven instructions long, with one that does
// nothing. The one `match` runs is GNU's, which leaves that loop as it is, so there, and only there, this puts the same
// one in. A Dreamport's own build has none.
#ifdef MATCHING
#define SEVEN_LONG(value) asm("nop" : : "r"(value))
#else
#define SEVEN_LONG(value)
#endif

// how many controls were made so far: the original stores it in one step of the assembler's, which the compiler `match`
// runs does for a value it takes for a small one, so there, and only there, this one says it's one
#ifdef MATCHING
extern int count_003D0540 __attribute__((section(".sdata")));
#else
extern int count_003D0540;
#endif
extern float numbers_004D4450[3];
extern float numbers_004D4460[3];

// twins in the version's other files that these call
int *ready_0032CE50(int *object);
u32 *ready_002D89B8(u32 *object);
void clear_002D9D20(buttons *all, int none_up);
void copy_002D9E60(buttons *all, const buttons *from);
u32 masked_at_8_002DA200(const u32 *object, u32 mask);
void start_rows_002DC6D0(int starting, int order);
void start_all_002E1098(int starting, int order);

/** 0x002D87D0: an object started, with its table, two lists made ready, and nothing in it, and given back */
int *start_002D87D0(int *object) {
  // each store in its turn, as the original has them
  volatile int *in_turn = object;
  object[21] = (int)table_003C73B0;
  ready_0032CE50(object);
  ready_0032CE50(object + 3);
  in_turn[19] = -1;
  in_turn[7] = 0;
  in_turn[6] = 0;
  in_turn[9] = 0;
  in_turn[8] = 0;
  in_turn[11] = 0;
  in_turn[10] = 0;
  in_turn[12] = 0;
  in_turn[13] = 0;
  in_turn[14] = 0;
  in_turn[15] = 0;
  in_turn[17] = 0;
  in_turn[16] = 0;
  in_turn[18] = -1;
  in_turn[20] = 0;
  return object;
}

/** 0x002D9048: as the program starts, the object at 0x00392510 made ready, and two rows of three numbers set */
void start_002D9048(int starting, int order) {
  if (order == 0xFFFF && starting) {
    ready_002D89B8(object_00392510);
    numbers_004D4450[0] = 0.7f;
    numbers_004D4450[1] = 1.0f;
    numbers_004D4450[2] = 0.4f;
    numbers_004D4460[0] = 1.0f;
    numbers_004D4460[1] = 1.0f;
    numbers_004D4460[2] = 0.5f;
  }
}

/** 0x002DA1A8: the buttons and the sticks copied from others, as 0x002D9E60 does */
void copy_002DA1A8(buttons *all, const buttons *from) { copy_002D9E60(all, from); }

/** 0x002DA560: the controls started, with the next number, every button of now and of the last 32 steps cleared, each
 *  of sixteen pairs set to its place, and given back */
controls *start_002DA560(controls *all) {
  step *past;
  int left, i, j;
  all->table = table_003C7698;
  all->number = count_003D0540++;
  all->flags = 0;
  clear_002D9D20(&all->now, 1);
  all->which = 0;
  past = all->past;
  for (left = 31; left != -1; past++) {
    clear_002D9D20(&past->then, 1);
    left--;
    SEVEN_LONG(past);
  }
  for (i = 0; i < 2; i++) {
    all->at_10968[i] = 0;
    all->at_10976[i][1] = 1;
    all->at_10976[i][0] = 1;
  }
  for (j = 0; j < 16; j++) {
    all->pairs[j][0] = j;
    all->pairs[j][1] = j;
  }
  all->kept = &all->past[all->which];
  return all;
}

/** 0x002DA6C0: the buttons of now cleared, and set to none up or to all by the second bit of the controls' flags */
void clear_now_002DA6C0(controls *all) { clear_002D9D20(&all->now, (all->flags >> 1) & 1); }

/** 0x002DA9B8: which buttons of a few are down, in the step the controls keep */
u32 down_002DA9B8(const u32 *all, u32 mask) { return masked_at_8_002DA200((const u32 *)all[85], mask); }

/** 0x002DC728: the start-up's first step for everything, of 0x002DC6D0 */
void first_step_002DC728(void) { start_rows_002DC6D0(1, 0xFFFF); }

/** 0x002E11C0: the start-up's first step for everything, of 0x002E1098 */
void first_step_002E11C0(void) { start_all_002E1098(1, 0xFFFF); }
