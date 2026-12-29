// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x002D8660 to
// 0x002E1098 and that call no other: most keep what sixteen buttons and two sticks do. Each is named by its address in
// the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-buttons.json names it.

typedef unsigned int u32;

// a table an object is given as it's made, which no twin rewrites
extern const u32 table_003C7490[];

/** sixteen buttons, a bit each, and two sticks of two numbers, as they are and as they were */
typedef struct {
  u32 now;
  u32 before;
  u32 down;
  u32 down_before;
  u32 up;
  u32 up_before;
  u32 pressed;
  u32 released;
  u32 pressed_before;
  u32 released_before;
  int presses[16];
  int releases[16];
  int held[16];
  int changed[16];
  float sticks[2][2];
  float sticks_before[2][2];
} buttons;

/** 0x002D8660: nothing, for ever */
void forever_002D8660(void) {
  for (;;) {}
}

/** 0x002D8998: an object's first two words cleared, its table put at 8, and the object given back */
u32 *given_table_002D8998(u32 *object) {
  object[1] = 0;
  object[2] = (u32)table_003C7490;
  object[0] = 0;
  return object;
}

/** 0x002D89B8: an object's words at 0 and 8 set to 1, those at 12, 16, 20 and 24 cleared, and the object given back */
u32 *ready_002D89B8(u32 *object) {
  object[4] = 0;
  object[3] = 0;
  object[0] = 1;
  object[2] = 1;
  object[6] = 0;
  object[5] = 0;
  return object;
}

/** 0x002D9328: eight pairs of words, each word set to its pair's place, and 1 given back */
int number_pairs_002D9328(int (*pairs)[2]) {
  int i;
  for (i = 0; i < 8; i++) {
    pairs[i][0] = i;
    pairs[i][1] = i;
  }
  return 1;
}

/** 0x002D9D20: the buttons and the sticks cleared, and which buttons were up at some time set to none or to all */
void clear_002D9D20(buttons *all, int none_up) {
  int i;
  all->down_before = 0;
  all->pressed_before = 0;
  all->released_before = 0;
  for (i = 0; i < 2; i++) {
    all->sticks[i][0] = all->sticks[i][1] = all->sticks_before[i][0] = all->sticks_before[i][1] = 0.0f;
  }
  if (!none_up) all->up = all->up_before = 0xFFFFFFFF;
  else all->up = all->up_before = 0;
  all->now = 0;
  all->before = 0;
  all->down = 0;
  all->pressed = 0;
  all->released = 0;
  for (i = 0; i < 16; i++) {
    all->changed[i] = 0;
    all->held[i] = 0;
    all->presses[i] = 0;
    all->releases[i] = 0;
  }
}

/** 0x002D9DD0: what the buttons did kept as what they did before, and then cleared, with which were up at some time set
 *  to none or to all */
void keep_002D9DD0(buttons *all, int none_up) {
  int i;
  all->down_before = all->down;
  all->up_before = all->up;
  all->pressed_before = all->pressed;
  all->released_before = all->released;
  all->pressed = 0;
  all->released = 0;
  all->down = 0;
  if (!none_up) all->up = 0xFFFFFFFF;
  else all->up = 0;
  for (i = 0; i < 16; i++) {
    all->changed[i] = 0;
    all->held[i] = 0;
    all->presses[i] = 0;
    all->releases[i] = 0;
  }
}

/** 0x002D9E60: the buttons and the sticks copied from others */
void copy_002D9E60(buttons *all, const buttons *from) {
  int stick, i;
  all->now = from->now;
  all->before = from->before;
  all->down = from->down;
  all->down_before = from->down_before;
  all->up = from->up;
  all->up_before = from->up_before;
  all->pressed = from->pressed;
  all->released = from->released;
  all->pressed_before = from->pressed_before;
  all->released_before = from->released_before;
  for (stick = 0; stick < 2; stick++) {
    all->sticks[stick][0] = from->sticks[stick][0];
    all->sticks[stick][1] = from->sticks[stick][1];
    all->sticks_before[stick][0] = from->sticks_before[stick][0];
    all->sticks_before[stick][1] = from->sticks_before[stick][1];
  }
  for (i = 0; i < 16; i++) {
    all->changed[i] = from->changed[i];
    all->held[i] = from->held[i];
    all->presses[i] = from->presses[i];
    all->releases[i] = from->releases[i];
  }
}

// whether a button's bit is among others, with both taken first, as the original's makers did it here
#define AMONG(all, one) ({ u32 many = (all), bit = (one); many & bit; })

/** 0x002D9F68: the buttons told which are down now: each one's presses and releases counted, the first of the two it did
 *  kept, and which were down, up, pressed and released at some time added to */
void tell_002D9F68(buttons *all, u32 now) {
  int i;
  u32 before = all->now;
  u32 pressed, released;
  all->before = before;
  all->now = now;
  released = before & ~now;
  pressed = now & ~before;
  for (i = 0; i < 16; i++) {
    u32 button = 1 << i;
    if (all->changed[i] == 0) {
      if ((pressed & button) && !(released & button)) {
        all->held[i] = 1;
        all->changed[i] = 1;
      } else if ((released & button) && !(pressed & button)) {
        all->held[i] = 0;
        all->changed[i] = 1;
      }
    }
    if (AMONG(pressed, button)) all->presses[i]++;
    if (AMONG(released, button)) all->releases[i]++;
  }
  all->down |= all->now;
  all->up |= ~all->now;
  all->released |= released;
  all->pressed |= pressed;
}

/** 0x002DA180: a stick's number set, with what it was kept as what it was before */
void move_stick_002DA180(buttons *all, int stick, int which, float number) {
  all->sticks_before[stick][which] = all->sticks[stick][which];
  all->sticks[stick][which] = number;
}

/** 0x002DC6D0: two rows of sixteen gone through as the program starts, with nothing to do for any */
void start_rows_002DC6D0(int starting, int order) {
  int row, i;
  if (order == 0xFFFF && starting) {
    for (row = 1; row != -1; row--) {
      for (i = 15; i != -1; i--) {}
    }
  }
}

/** 0x002E1098: 256 gone through as the program starts, with nothing to do for any */
void start_all_002E1098(int starting, int order) {
  int i;
  if (order == 0xFFFF && starting) {
    for (i = 255; i != -1; i--) {}
  }
}
