// The console's stack, as the original's functions leave it (stack.h).
#include "stack.h"

// the registers a function's caller keeps through its call: r0 to r12, of which a routine in assembly may push any,
// and lr, which a call sets
enum { KEPT = 13, LR = 14, DEPTH = 256, NONE_ANCHOR = 0xFF };

static uint32_t sp;
static uint32_t value[16];
static uint16_t known;   // a bit for each register whose value the game's C gave
static uint32_t return_address;
static int return_known;
static uint32_t gaps;
// whether a game started it: a build that never does, as the function check's, has every call cost nothing
static int started;
// the lowest the stack pointer went since a call of the function check began (gba_stack_begin)
static uint32_t low;
static uint32_t (*console_address)(uint32_t pointer);

// What the console's processor reads at the BIOS's addresses, 0 to 0x3FFF, from code that isn't the BIOS's own: the
// last instruction it fetched from the BIOS, which the reference emulator keeps as the processor leaves the BIOS
// (mGBA 0.10.5's GBASetActiveRegion and its loads from the BIOS), the instruction two words on from the one that left.
// Its BIOS (hle-bios.s) leaves at four places: at power-on, its jump to the cartridge's start (resetBase's bxne lr),
// which leaves 0xE59E1000; an interrupt's jump to the game's handler (irqBase's ldr pc), 0xE25EF004; the handler's way
// back to the code the interrupt stopped (subs pc, lr, #4), 0xE55EC002; and a swi's way back to the game (swiBase's
// movs pc, lr), 0xE3A02004, which the emulator also leaves after a call it works out by itself (GBASwi16). An
// interrupt that stopped the BIOS's own code, as a swi's wait, goes back into the BIOS, and that swi's way back is the
// next to leave it.
#define BUS_POWER_ON 0xE59E1000u
#define BUS_HANDLER 0xE25EF004u
#define BUS_HANDLED 0xE55EC002u
#define BUS_SWI 0xE3A02004u
#define BIOS_BYTES 0x4000u
static uint32_t bus;
#ifdef __wasm__
// where the module's own values start: a game's build has them above the BIOS's addresses (tools/lib/c.mjs)
extern char __global_base;
#endif

// The processor leaves the BIOS with `word` the last it fetched there. A module with the BIOS's addresses its own has
// the word at each of them, so the game's C reads there what the console's code reads: the word, either of its
// halfwords by where it reads, and its bytes the same.
static void bus_left(uint32_t word) {
  if (word == bus) return;
  bus = word;
#ifdef __wasm__
  if ((uintptr_t)&__global_base < BIOS_BYTES) return;
  for (uint32_t at = 0; at < BIOS_BYTES; at += 4) *(volatile uint32_t *)(uintptr_t)at = word;
#endif
}

// each function running: the stack pointer, the registers and the return address as it was called, and for a routine
// in assembly its table and the last of its anchors its twin reached
// the code each interrupt being taken stopped: its stack pointer and registers
enum { NESTED = 4 };
static struct { uint32_t sp, value[KEPT]; uint16_t known; } stopped[NESTED];
static int interrupts;

static struct {
  uint32_t sp, value[KEPT], lr;
  uint16_t known;
  uint8_t lr_known, last;
  const gba_asm *routine;
} calls[DEPTH];
static int depth;

static void store(uint32_t at, uint32_t v, int bytes) {
  // a routine in assembly stores its pushes before its stack pointer is known to have moved past them
  if (at < low) low = at;
  for (int i = 0; i < bytes; i++) ((volatile uint8_t *)(uintptr_t)at)[i] = (uint8_t)(v >> (8 * i));
}

void gba_stack_start(uint32_t start) {
  started = 1;
  sp = start;
  // the registers as the emulator's BIOS leaves them for the cartridge's first instruction: all of them 0
  for (int r = 0; r < KEPT; r++) value[r] = 0;
  known = (uint16_t)((1u << KEPT) - 1);
  return_known = 0;
  depth = 0;
  interrupts = 0;
  gaps = 0;
  bus_left(BUS_POWER_ON);
}

void gba_stack_begin(uint32_t start) {
  started = 1;
  sp = low = start;
  // what the original's call starts with in its registers is the check's, which the twin's C doesn't give: the check
  // says what r4 to r11 hold and where the call goes back to, with gba_stack_reg and gba_stack_call
  known = 0;
  return_known = 0;
  depth = 0;
  interrupts = 0;
  gaps = 0;
}

uint32_t gba_stack_lowest(void) { return low; }

void gba_stack_reset(uint32_t start) {
  // the emulator's BIOS leaves each register as the soft reset found it, and so does the stack's count of them
  sp = start;
  return_known = 0;
  depth = 0;
  interrupts = 0;
  // and the soft reset is a swi the emulator works out by itself
  bus_left(BUS_SWI);
}

void gba_stack_addresses(uint32_t (*console)(uint32_t pointer)) { console_address = console; }

uint32_t gba_stack_address(uint32_t pointer) { return console_address ? console_address(pointer) : pointer; }

void gba_stack_reg(int reg, uint32_t v) {
  value[reg] = v;
  known |= (uint16_t)(1u << reg);
}

void gba_stack_unknown(int reg) { known &= (uint16_t) ~(1u << reg); }

void gba_stack_set(int reg, uint64_t v) {
  if (v == GBA_STACK_NONE) gba_stack_unknown(reg);
  else gba_stack_reg(reg, (uint32_t)v);
}

void gba_stack_call(uint32_t to) {
  return_address = to;
  return_known = 1;
  // a call's own arguments and its scratch register are the twin's C's, which says nothing of them
  known &= (uint16_t) ~0x100Fu;
}

void gba_stack_jump(void) {
  return_known = 0;
  known &= (uint16_t) ~0x100Fu;
}

static void enter(const gba_asm *routine) {
  if (depth < DEPTH) {
    calls[depth].sp = sp;
    for (int r = 0; r < KEPT; r++) calls[depth].value[r] = value[r];
    calls[depth].known = known;
    calls[depth].lr = return_address;
    calls[depth].lr_known = (uint8_t)return_known;
    calls[depth].routine = routine;
    calls[depth].last = 0;
  }
  depth++;
}

uint32_t gba_stack_enter(const gba_frame *frame) {
  int lowest = 0;
  if (!started) return 0;
  enter(0);
  for (int i = 0; i < frame->count; i++) {
    const gba_push *push = &frame->pushes[i];
    int has = frame->unproven != GBA_STACK_UNPROVEN && (push->reg == LR ? return_known : (known >> push->reg) & 1);
    if (has) store(sp + (uint32_t)(int32_t)push->slot, push->reg == LR ? return_address : value[push->reg], 4);
    else gaps += 4;
    if (push->slot < lowest) lowest = push->slot;
  }
  return_known = 0;
  // what's known in it of its caller's registers: none in one not proven at all, and in one proven at its start those
  // it doesn't push, which the console's compiler leaves alone
  if (frame->unproven == GBA_STACK_UNPROVEN) known = 0;
  else if (frame->unproven == GBA_STACK_START_PROVEN)
    for (int i = 0; i < frame->count; i++) known &= (uint16_t) ~(1u << frame->pushes[i].reg);
  sp = sp + (uint32_t)lowest - frame->frame;
  if (sp < low) low = sp;
  return (uint32_t)depth;
}

uint32_t gba_stack_asm_enter(const gba_asm *routine) {
  if (!started) return 0;
  enter(routine);
  return_known = 0;
  return (uint32_t)depth;
}

void gba_stack_asm_at(int anchor, const uint64_t *values) {
  if (!started || depth < 1 || depth > DEPTH || !calls[depth - 1].routine) return;
  const gba_asm *routine = calls[depth - 1].routine;
  uint32_t entry = calls[depth - 1].sp;
  const gba_asm_step *step = 0;
  for (int i = 0; i < routine->count && !step; i++)
    if (routine->steps[i].from == calls[depth - 1].last && routine->steps[i].to == anchor) step = &routine->steps[i];
  if (step) {
    for (int i = 0; i < step->count; i++) {
      const gba_asm_write *w = &routine->writes[step->first + i];
      uint64_t v = w->value == NONE_ANCHOR ? GBA_STACK_NONE : values[w->value];
      if (v == GBA_STACK_NONE) gaps += w->bytes;
      else store(entry + (uint32_t)(int32_t)w->slot, (uint32_t)v, w->bytes);
    }
  } else {
    // the twin went a way the routine's table has no step for: whatever the routine stored on it is left out
    gaps++;
  }
  calls[depth - 1].last = (uint8_t)anchor;
  if (routine->sp[anchor] != GBA_STACK_NO_SP) sp = entry + (uint32_t)(int32_t)routine->sp[anchor];
  if (sp < low) low = sp;
}

uint64_t gba_stack_asm_caller(int reg) {
  if (!started || depth < 1 || depth > DEPTH) return GBA_STACK_NONE;
  if (reg == LR) return calls[depth - 1].lr_known ? calls[depth - 1].lr : GBA_STACK_NONE;
  return reg < KEPT && (calls[depth - 1].known >> reg) & 1 ? calls[depth - 1].value[reg] : GBA_STACK_NONE;
}

uint64_t gba_stack_asm_sp(int32_t offset) {
  return !started || depth < 1 || depth > DEPTH ? GBA_STACK_NONE : (uint32_t)(calls[depth - 1].sp + (uint32_t)offset);
}

uint64_t gba_stack_peek(uint32_t at, int bytes) {
  // only the work memory, which the Dreamport keeps at the console's addresses
  int ewram = at >= 0x02000000u && at + (uint32_t)bytes <= 0x02040000u, iwram = at >= 0x03000000u && at + (uint32_t)bytes <= 0x03008000u;
  if (!ewram && !iwram) return GBA_STACK_NONE;
  uint32_t v = 0;
  for (int i = 0; i < bytes; i++) v |= (uint32_t)((volatile uint8_t *)(uintptr_t)at)[i] << (8 * i);
  return v;
}

void gba_stack_asm_unpaired(void) {
  // a call the routine's table doesn't pair: what it pushes is left out, as nothing says where it comes back to or what
  // the registers hold
  known = 0;
  return_known = 0;
  gaps++;
}

void gba_stack_leave(uint32_t *entered) {
  if (!started || !*entered) return;
  depth = (int)*entered - 1;
  if (depth < DEPTH) {
    sp = calls[depth].sp;
    for (int r = 0; r < KEPT; r++) value[r] = calls[depth].value[r];
    known = calls[depth].known;
  }
  return_known = 0;
}

void gba_stack_interrupt(uint32_t stack, uint32_t back) {
  if (!started) return;
  if (interrupts < NESTED) {
    stopped[interrupts].sp = sp;
    for (int r = 0; r < KEPT; r++) stopped[interrupts].value[r] = value[r];
    stopped[interrupts].known = known;
  }
  interrupts++;
  // the BIOS saves r0 to r3, r12 and lr on the interrupts' stack, which the stack leaves out, and calls the handler
  // with its own registers in r0 to r3 and r12, and the stopped code's in the rest
  sp = stack - 24;
  gaps += 24;
  known &= (uint16_t) ~0x100Fu;
  return_address = back;
  return_known = 1;
  bus_left(BUS_HANDLER);
}

void gba_stack_interrupted(void) {
  if (!started || !interrupts) return;
  interrupts--;
  if (interrupts < NESTED) {
    sp = stopped[interrupts].sp;
    for (int r = 0; r < KEPT; r++) value[r] = stopped[interrupts].value[r];
    known = stopped[interrupts].known;
  }
  return_known = 0;
  bus_left(BUS_HANDLED);
}

// A swi. The reference emulator's BIOS (mGBA's hle-bios.s, swiBase) switches to the mode the game runs in and pushes r2
// and lr there, calls the routine the number names, and that routine saves what it uses: where it goes back to in the
// BIOS, the instruction after swiBase's call, and registers of the game's. A division's, and any other the emulator
// works out by itself, saves nothing.
enum { BIOS_SWI_BACK = 0x000000A4, SWI_INTR_WAIT = 4, SWI_VBLANK_INTR_WAIT = 5, SWI_CPU_SET = 11, SWI_CPU_FAST_SET = 12 };

// a word pushed under `at`: written where something gives it, and a gap that takes its room where nothing does
static uint32_t pushed(uint32_t at, int has, uint32_t v) {
  at -= 4;
  if (has) store(at, v, 4);
  else {
    gaps += 4;
    if (at < low) low = at;
  }
  return at;
}

void gba_stack_swi(int number, uint64_t r2) {
  if (!started) return;
  // the swi's way back, as nothing of the game's runs before it
  bus_left(BUS_SWI);
  // a stub that gives no r2 hands the swi r2 as it was called, which its instructions leave as it is, and which the
  // call said where the game's C gives it (#2120)
  if (r2 == GBA_STACK_NONE) r2 = gba_stack_asm_caller(2);
  // the stub's own call: where it goes back to is in lr still, as a stub pushes nothing
  int in = depth >= 1 && depth <= DEPTH && calls[depth - 1].lr_known;
  uint32_t at = sp;
  at = pushed(at, in, in ? calls[depth - 1].lr : 0);
  at = pushed(at, r2 != GBA_STACK_NONE, (uint32_t)r2);
  if (number == SWI_CPU_SET || number == SWI_CPU_FAST_SET) {
    at = pushed(at, 1, BIOS_SWI_BACK);
    for (int reg = number == SWI_CPU_SET ? 5 : 10; reg >= 4; reg--) at = pushed(at, (known >> reg) & 1, value[reg]);
  } else if (number == SWI_INTR_WAIT || number == SWI_VBLANK_INTR_WAIT) {
    at = pushed(at, 1, BIOS_SWI_BACK);
    // r3 is the stub's caller's scratch, which no C gives
    at = pushed(at, 0, 0);
    at = pushed(at, r2 != GBA_STACK_NONE, (uint32_t)r2);
  }
}

void gba_stack_swi_back(void) {
  if (started) bus_left(BUS_SWI);
}

uint32_t gba_stack_sp(void) { return sp; }

void *gba_stack_local(int32_t at) { return (void *)(uintptr_t)(sp + (uint32_t)at); }

void gba_stack_store(int32_t at, uint32_t v, int bytes) {
  if (started) store(sp + (uint32_t)at, v, bytes);
}

uint32_t gba_stack_gaps(void) { return gaps; }
