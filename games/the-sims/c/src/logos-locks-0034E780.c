// Twins of the functions of The Sims's boot program, SLUS_205.73, that let one of its threads at a time use something,
// which switching on and the logos run between 0x001EF888 and 0x00357240: interrupts turned off and on, the console's
// semaphores, and a lock made of both. Each is named by its address in the comment above it. The console's own system
// does the waiting and the waking, and the kit asks it (kit/ps2/c/ee-kernel.c).

#include "ps2.h"

typedef unsigned int u32;

// how long to wait for a lock that has to come, however long it takes
#define FOREVER 0xFFFFFFFF

// the system calls these make: a semaphore given one more, and one waited for
#define SIGNAL 66
#define WAIT 68

/** what a lock counts with: its semaphore, the most there can be of it, the threads that wait and how many are left.
 *  Another thread may change the last three */
typedef struct {
  int unknown, semaphore;
  volatile int most, waiting, left;
} counted;

/** a lock, whose counts come after its first word */
typedef struct { u32 unknown; counted counts; } lock;

/** 0x0034E780: a semaphore given one more, which wakes a thread that waits for it */
int signal_0034E780(int semaphore) { return ee_syscall(SIGNAL, semaphore); }

/** 0x0034E7A0: one taken from a semaphore, waiting until there is one */
int wait_0034E7A0(int semaphore) { return ee_syscall(WAIT, semaphore); }

/** 0x003571E0: interrupts turned off, asked for until they are, and whether they were on */
int interrupts_off_003571E0(void) {
  int were = (ee_mfc0(12) & EE_STATUS_EIE) != 0;
  if (were) do ee_di(); while (ee_mfc0(12) & EE_STATUS_EIE);
  return were;
}

/** 0x00357228: interrupts turned on, and whether they were already */
int interrupts_on_00357228(void) {
  int were = (ee_mfc0(12) & EE_STATUS_EIE) != 0;
  ee_ei();
  return were;
}

/** 0x001EF888: one taken of what a lock counts, waiting for it as long as it takes when asked to: 1, or 0 when there
 *  was none and it wasn't to wait */
int take_001EF888(counted *of, u32 wait) {
  int taken;
  interrupts_off_003571E0();
  if (wait == FOREVER) {
    while (of->left == 0) {
      of->waiting++;
      interrupts_on_00357228();
      wait_0034E7A0(of->semaphore);
      interrupts_off_003571E0();
    }
  }
  taken = 0;
  if (of->left != 0) {
    taken = 1;
    of->left--;
  }
  interrupts_on_00357228();
  return taken;
}

/** 0x001EF930: one given back to what a lock counts, up to the most it can have, and a thread that waits woken */
int give_001EF930(counted *of) {
  interrupts_off_003571E0();
  if (of->left < of->most) of->left++;
  if (of->waiting != 0) {
    of->waiting--;
    interrupts_on_00357228();
    signal_0034E780(of->semaphore);
  } else interrupts_on_00357228();
  return 1;
}

/** 0x00323068: a lock taken */
int lock_00323068(lock *one, u32 wait) { return take_001EF888(&one->counts, wait); }

/** 0x00323088: a lock given back */
int unlock_00323088(lock *one) { return give_001EF930(&one->counts); }
