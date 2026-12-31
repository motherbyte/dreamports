// What a game asks the console's own system for (ps2.h): system calls, interrupts off and on, the system registers and
// the caches. Where the console's own is unknown it does what the console's emulator, Play!, does, as a game is proven
// against it: semaphores are numbered from 0, the lowest one free first, and a signal never minds a semaphore's most.
//
// In the function check (tools/ps2/twin.mjs), built with DP_TWIN_CHECK, every request goes to the check instead, which
// holds it to the original's and answers it as it answered the original.

#include "ps2-kit.h"

#ifdef DP_TWIN_CHECK

// the kinds of request, as tools/ps2/requests.mjs has them
enum { ASK_SYSCALL, ASK_DI, ASK_EI, ASK_MFC0, ASK_MTC0, ASK_CACHE };
__attribute__((import_module("dreamports"), import_name("twin_request")))
uint32_t twin_request(int kind, int number, int given, unsigned long long a, unsigned long long b, unsigned long long c, unsigned long long d, unsigned long long e, unsigned long long f);

int ee_system_call(int number, int given, unsigned long long a, unsigned long long b, unsigned long long c, unsigned long long d, unsigned long long e, unsigned long long f) {
  return (int)twin_request(ASK_SYSCALL, number, given, a, b, c, d, e, f);
}
void ee_di(void) { twin_request(ASK_DI, 0, 0, 0, 0, 0, 0, 0, 0); }
void ee_ei(void) { twin_request(ASK_EI, 0, 0, 0, 0, 0, 0, 0, 0); }
uint32_t ee_mfc0(int reg) { return twin_request(ASK_MFC0, reg, 0, 0, 0, 0, 0, 0, 0); }
void ee_mtc0(int reg, uint32_t value) { twin_request(ASK_MTC0, reg, 1, value, 0, 0, 0, 0, 0); }
void ee_cache(int operation, uint32_t address) { twin_request(ASK_CACHE, operation, 1, address, 0, 0, 0, 0, 0); }
void ee_kernel_power(void) {}
int ee_interrupts_on(void) { return 1; }
void ee_interrupt_waits(void (*raised)(void)) { (void)raised; }

#else

enum { COUNT = 9, STATUS = 12, REGISTERS = 32, SEMAPHORES = 256, WAITING = 8 };

static uint32_t registers[REGISTERS];
static struct { int used; uint32_t count, most, option; } semaphores[SEMAPHORES];
// the code of each interrupt raised while they were off, in the order they came, each once, as the console keeps them
static void (*waiting[WAITING])(void);
static int waiting_count;

void ee_kernel_power(void) {
  __builtin_memset(registers, 0, sizeof registers);
  __builtin_memset(semaphores, 0, sizeof semaphores);
  registers[STATUS] = EE_STATUS_IE | EE_STATUS_EIE;
  waiting_count = 0;
}

int ee_interrupts_on(void) {
  uint32_t on = EE_STATUS_IE | EE_STATUS_EIE;
  return (registers[STATUS] & on) == on;
}
void ee_interrupt_waits(void (*raised)(void)) {
  for (int i = 0; i < waiting_count; i++) if (waiting[i] == raised) return;
  if (waiting_count == WAITING) __builtin_trap();
  waiting[waiting_count++] = raised;
}
static void run_waiting(void) {
  while (waiting_count && ee_interrupts_on()) {
    void (*raised)(void) = waiting[0];
    waiting_count--;
    for (int i = 0; i < waiting_count; i++) waiting[i] = waiting[i + 1];
    raised();
  }
}

void ee_di(void) { registers[STATUS] &= ~(uint32_t)EE_STATUS_EIE; }
void ee_ei(void) {
  registers[STATUS] |= EE_STATUS_EIE;
  run_waiting();
}
uint32_t ee_mfc0(int reg) {
  if (reg == COUNT) return registers[COUNT] + (uint32_t)ps2_ee_time();
  return registers[reg & (REGISTERS - 1)];
}
void ee_mtc0(int reg, uint32_t value) {
  // Count goes on from what's written
  registers[reg & (REGISTERS - 1)] = reg == COUNT ? value - (uint32_t)ps2_ee_time() : value;
  if (reg == STATUS) run_waiting();
}
void ee_cache(int operation, uint32_t address) { (void)operation, (void)address; }

static int create_semaphore(const uint32_t *asked) {
  for (int id = 0; id < SEMAPHORES; id++) {
    if (semaphores[id].used) continue;
    semaphores[id].used = 1;
    // a semaphore's structure: how many, its most, what it starts with, how many wait, its attributes and its option
    semaphores[id].most = asked[1];
    semaphores[id].count = asked[2];
    semaphores[id].option = asked[5];
    return id;
  }
  return -1;
}

int ee_system_call(int number, int given, unsigned long long a, unsigned long long b, unsigned long long c, unsigned long long d, unsigned long long e, unsigned long long f) {
  (void)given, (void)c, (void)d, (void)e, (void)f;
  // an interrupt's own code asks for the same by the number below zero
  int which = number < 0 ? -number : number, id = (int)a;
  if (which >= 65 && which <= 71 && (id < 0 || id >= SEMAPHORES || !semaphores[id].used)) return -1;
  switch (which) {
  case 47: return 1;                           // GetThreadId: the game's one thread
  case 64: return create_semaphore((const uint32_t *)(uintptr_t)a);
  case 65: semaphores[id].used = 0; return id; // DeleteSema
  case 66: case 67: semaphores[id].count++; return id;
  case 68:                                     // WaitSema: with no other thread, nothing would ever signal it
    if (!semaphores[id].count) __builtin_trap();
    semaphores[id].count--;
    return id;
  case 69: case 70:                            // PollSema
    if (!semaphores[id].count) return -1;
    semaphores[id].count--;
    return id;
  case 71: case 72: {                          // ReferSemaStatus
    uint32_t *into = (uint32_t *)(uintptr_t)b;
    into[0] = semaphores[id].count;
    into[1] = semaphores[id].most;
    into[3] = 0;
    into[5] = semaphores[id].option;
    return id;
  }
  case 100: case 104: return 0;                // FlushCache: the kit has no caches
  case 118: return sif_dma_stat((uint32_t)a);
  case 119: return (int)sif_set_dma((const sif_transfer *)(uintptr_t)a, (uint32_t)b);
  case 120: sif_set_dchain(number < 0); return 0;
  case 121: sif_set_reg((uint32_t)a, (uint32_t)b); return 0;
  case 122: return (int)sif_get_reg((uint32_t)a);
  }
  // threads, handlers and the rest aren't here yet (README.md)
  __builtin_trap();
}

#endif
