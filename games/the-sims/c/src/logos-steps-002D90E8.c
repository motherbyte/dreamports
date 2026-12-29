// Twins of five functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x002D90E8 and 0x002EFEB8 and that call another, already made: small steps of the controls, and commands added to a
// list. Each is named by its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-steps-002D90E8.json names it.

typedef unsigned int u32;

/** sixteen buttons and two sticks, as logos-buttons.c lays them out */
typedef struct { u32 words[82]; } buttons;

/** the controls, as far as 0x002DA680 reaches them: their number, the buttons of now and those of a step they keep */
typedef struct { int number, flags; buttons now; int which; buttons *kept; } controls;

/** a list of commands being filled in, as logos-packets.c lays it out */
typedef struct { u32 at_0; u32 *next; u32 *open; } commands;

// two values the original reaches in one step of the assembler's, which the compiler `match` runs does for a value it
// takes for a small one, so there, and only there, these say they are
#ifdef MATCHING
#define SMALL __attribute__((section(".sdata")))
#else
#define SMALL
#endif
extern u32 count_003D0510 SMALL, count_003D0544 SMALL;

// twins in the version's other files that these call
void start_002D9048(int starting, int order);
void copy_002DA1A8(buttons *all, const buttons *from);
u32 down_002DA9B8(const u32 *all, u32 mask);
void put_next_002EFB08(u32 *object, u32 word);
u32 *add_command_002EFB20(commands *object, int kind, u32 with, u32 length);

/** 0x002D90E8: what 0x002D9048 does as the program starts */
void start_002D90E8(void) { start_002D9048(1, 0xFFFF); }

/** 0x002DA680: the buttons of now copied to the step the controls keep, and, for the first controls, one of the two
 *  counts copied to the other */
void keep_002DA680(controls *all) {
  if (all->number == 0) count_003D0544 = count_003D0510;
  copy_002DA1A8(all->kept, &all->now);
}

/** 0x002DAC88: which buttons of a few are down, as 0x002DA9B8 says */
u32 down_002DAC88(const u32 *all, u32 mask) { return down_002DA9B8(all, mask); }

/** 0x002EFDF8: a command of a kind, with its length filled in later, put in a list whose open one isn't of that kind */
void open_002EFDF8(commands *list, int kind) {
  if (!list->open || ((*list->open >> 28) & 7) != kind) add_command_002EFB20(list, kind, 0, 0);
}

/** 0x002EFEB8: a command put in a list that sends so many bytes from one place to another in the first vector unit's
 *  memory, sixteen at a time */
void send_002EFEB8(commands *list, u32 to, u32 from, int bytes) {
  int rows = bytes >> 4;
  u32 how;
  add_command_002EFB20(list, 3, from, rows);
  put_next_002EFB08((u32 *)list, 0);
  how = rows << 16 | 0x8000;
  put_next_002EFB08((u32 *)list, to | how | 0x6C000000);
}
