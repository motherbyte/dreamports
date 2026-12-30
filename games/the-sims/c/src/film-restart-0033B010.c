// The twin of the function of The Sims's boot program, SLUS_205.73, that starts the way to the GS again for a film. It's
// named by its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/film-restart-0033B010.json names it.

typedef unsigned int u32;
typedef unsigned int u128 __attribute__((mode(TI)));

// the registers of the way to the second vector unit, where what's sent to it goes, and the way to the GS
#define VIF1_RESET (*(volatile u32 *)0x10003C10)
#define VIF1_ERRORS (*(volatile u32 *)0x10003C20)
#define VIF1_QUEUE (*(volatile u128 *)0x10005000)
#define GIF_CONTROL (*(volatile u32 *)0x10003000)

// the vector units' control registers 28, what starts and stops them, and 29, whether they're running. C has no words
// for them, so the console's build has its instructions, a wait where one is needed and one register for all of it,
// and a Dreamport's has the kit's functions.
#ifdef MATCHING
#define IN_ONE __asm__("$4")
#define CLEAR(value) __asm__ volatile("move %0,$0" : "=r"(value))
#define SETTLE() __asm__ volatile("sync")
#define SETTLE_PIPES() __asm__ volatile("sync.p")
#define WAIT() __asm__ volatile("nop")
#define READ_RESET(value) __asm__ volatile("cfc2 %0,$28" : "=r"(value))
#define READ_RUNNING(value) __asm__ volatile("cfc2 %0,$29" : "=r"(value))
#define WRITE_RESET(value) __asm__ volatile("ctc2 %0,$28" : : "r"(value))
#else
u32 vu0_cfc2(int reg);
void vu0_ctc2(int reg, u32 value);
#define IN_ONE
#define CLEAR(value) ((value) = 0)
#define SETTLE()
#define SETTLE_PIPES()
#define WAIT()
#define READ_RESET(value) ((value) = vu0_cfc2(28))
#define READ_RUNNING(value) ((value) = vu0_cfc2(29))
#define WRITE_RESET(value) vu0_ctc2(28, value)
#endif

// what this twin reaches by its address, named by where the original has it: what the second vector unit is sent first
extern u128 value_003A1A90, value_003A1AA0;

/** 0x0033B010: the way to the second vector unit started again and its errors let go, the unit itself too, and once it
 *  has stopped, what it's sent first, and the way to the GS started again */
void start_again_0033B010(void) {
  register u32 value IN_ONE;
  u32 yes = 1;
  VIF1_RESET = yes;
  VIF1_ERRORS = 2;
  CLEAR(value);
  SETTLE();
  READ_RESET(value);
  WAIT();
  value |= 0x200;
  WRITE_RESET(value);
  SETTLE_PIPES();
running:
  READ_RUNNING(value);
  WAIT();
  WAIT();
  WAIT();
  value &= 0x100;
  if (value) goto running;
  value = 0x404;
  WRITE_RESET(value);
  WAIT();
  VIF1_QUEUE = value_003A1A90;
  VIF1_QUEUE = value_003A1AA0;
  GIF_CONTROL = yes;
}
