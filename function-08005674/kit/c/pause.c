// Ending a frame from anywhere in a game's C, and going on from there in the next (kit.h: kit_wait_frame, kit_run), or
// pausing partway through one until the page has what the game waits for (kit_pause), and running a second program
// beside the game's, in turns, as a console's second processor runs one (kit_run_beside). A console's game waits for
// the screen from inside its own functions, as a fade written as a loop does, and its main loop never returns.
// WebAssembly has no way to leave a function halfway, so the build runs one pass over a game that calls these
// (Binaryen's Asyncify, tools/lib/c.mjs), which makes every function on the way to a wait able to put its values away
// and come back to them. The pass's four calls are made from here, so the page needs nothing new.
//
// A game with no wait calls none of this, the linker leaves it out, and its build gets no pass.

#ifndef __wasm__
// on a computer, the system's own way to ask for memory by the page, which plain C11 leaves out of its headers
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#elif !defined(_WIN32)
#define _DEFAULT_SOURCE 1
#endif
#endif

#include "kit.h"

#ifdef __wasm__
#define ASYNCIFY(name) __attribute__((import_module("asyncify"), import_name(name)))
ASYNCIFY("start_unwind") void asyncify_start_unwind(void *);
ASYNCIFY("stop_unwind") void asyncify_stop_unwind(void);
ASYNCIFY("start_rewind") void asyncify_start_rewind(void *);
ASYNCIFY("stop_rewind") void asyncify_stop_rewind(void);

// C keeps some of a function's values in a stack in memory, which the pass doesn't put away. The game gets a stack of
// its own, so what the page's other calls do between two frames can't write over a function that is waiting.
__asm__(".globaltype __stack_pointer, i32\n"
        ".section .text.kit_stack_get,\"\",@\n"
        ".type kit_stack_get,@function\nkit_stack_get:\n.functype kit_stack_get () -> (i32)\nglobal.get __stack_pointer\nend_function\n"
        ".section .text.kit_stack_set,\"\",@\n"
        ".type kit_stack_set,@function\nkit_stack_set:\n.functype kit_stack_set (i32) -> ()\nlocal.get 0\nglobal.set __stack_pointer\nend_function\n");
uintptr_t kit_stack_get(void);
void kit_stack_set(uintptr_t to);

// where the pass keeps the waiting functions' other values, as it asks for them: where it is now and where it ends
#define KEPT_BYTES 65536
#define STACK_BYTES 262144
static struct { uint8_t *at, *end; } paused;
static uint8_t *kept, *stack;
static uintptr_t game_stack;
// whether the game has started, whether it's on its way back to where it waited, and whether it waits partway through
// its frame: kept here, as the pass's own word for it can't be asked from C
static int started, resuming, partway;

// outside the game's code and never inlined, so the pass sees a call to it in every function that waits
__attribute__((noinline)) void kit_wait_frame(void) {
  if (resuming) {
    resuming = 0;
    asyncify_stop_rewind();
    return;
  }
  paused.at = kept;
  paused.end = kept + KEPT_BYTES;
  asyncify_start_unwind(&paused);
}

// the same, for a wait partway through the frame
__attribute__((noinline)) void kit_pause(void) {
  if (resuming) {
    resuming = 0;
    partway = 0;
    asyncify_stop_rewind();
    return;
  }
  partway = 1;
  paused.at = kept;
  paused.end = kept + KEPT_BYTES;
  asyncify_start_unwind(&paused);
}

__attribute__((noinline)) int kit_run(void (*game)(void)) {
  // called through a pointer the compiler can't see through, as a game's main loop never ends by itself, and a call
  // that never returns would have nothing after it to come back to
  void (*volatile run)(void) = game;
  if (!kept) {
    kept = kit_alloc(KEPT_BYTES);
    stack = kit_alloc(STACK_BYTES);
  }
  uintptr_t ours = kit_stack_get();
  if (started) {
    resuming = 1;
    kit_stack_set(game_stack);
    asyncify_start_rewind(&paused);
  } else {
    started = 1;
    kit_stack_set((uintptr_t)stack + STACK_BYTES);
  }
  run();
  game_stack = kit_stack_get();
  kit_stack_set(ours);
  asyncify_stop_unwind();
  return !partway;
}

// A second program beside the game's, as a console's second processor runs one (kit_run_beside): the same pass, with
// a place of its own for its waiting functions' values and a stack of its own, so the kit can run it from inside the
// game's code, which is itself waiting or not, and each comes back to where it was.
static struct { uint8_t *at, *end; } beside;
static uint8_t *beside_kept, *beside_stack;
static uintptr_t beside_stack_at;
static int beside_started, beside_resuming, beside_waited;

__attribute__((noinline)) void kit_wait_beside(void) {
  if (beside_resuming) {
    beside_resuming = 0;
    asyncify_stop_rewind();
    return;
  }
  beside_waited = 1;
  beside.at = beside_kept;
  beside.end = beside_kept + KEPT_BYTES;
  asyncify_start_unwind(&beside);
}

__attribute__((noinline)) int kit_run_beside(void (*program)(void)) {
  void (*volatile run)(void) = program;
  if (!beside_kept) {
    beside_kept = kit_alloc(KEPT_BYTES);
    beside_stack = kit_alloc(STACK_BYTES);
  }
  uintptr_t ours = kit_stack_get();
  beside_waited = 0;
  if (beside_started) {
    beside_resuming = 1;
    kit_stack_set(beside_stack_at);
    asyncify_start_rewind(&beside);
  } else {
    beside_started = 1;
    kit_stack_set((uintptr_t)beside_stack + STACK_BYTES);
  }
  run();
  beside_stack_at = kit_stack_get();
  kit_stack_set(ours);
  asyncify_stop_unwind();
  // a program that came back starts again the next time
  if (!beside_waited) beside_started = 0;
  return beside_waited;
}
#else
// A computer's program has no such pass, and needs none: the game runs on a stack of its own, and a wait switches back
// to the stack that called kit_run, with a few instructions of assembly, so the game's C is the same C. The switch is
// minicoro's (minicoro.h, kept here as its author wrote it: kit/c/README.md), and the stacks are the kit's own, each
// with a page below it that nothing may touch, so a game that uses more stack than it has stops at once, where it
// would otherwise write over whatever came next. Nothing here runs by a clock or on another thread: a wait happens
// only where the game's C calls one, so every read and write comes in the order it does as WebAssembly.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__vita__) || defined(__psp__) || defined(PSP) || defined(__3ds__) || defined(_3DS)
#define KIT_HANDHELD_EMBEDDED 1
#endif

#if defined(__psp__) || defined(PSP)

#ifndef KIT_STACK_BYTES
#define KIT_STACK_BYTES (256u * 1024u)
#endif
#define KIT_CANARY_BYTES 64u

static void stop(const char *why) {
  fprintf(stderr, "%s\n", why);
  abort();
}

typedef struct kit_mips_ctx {
  uint32_t regs[12];  /* s0-s7, gp, sp, fp, ra */
  uint32_t fregs[12]; /* f20-f31 */
} kit_mips_ctx;

typedef struct waiting {
  kit_mips_ctx caller_ctx;
  kit_mips_ctx coro_ctx;
  uint8_t *stack_mem;
  size_t stack_bytes;
  void (*program)(void);
  int active;
  int finished;
} waiting;

static waiting game, beside;
static waiting *mips_current;
static int started, partway;
static int beside_started, beside_waited;

void _kit_mips_switch(kit_mips_ctx *from, const kit_mips_ctx *to);
void _kit_mips_entry(void);

static void kit_mips_trampoline(waiting *w) {
  w->program();
  w->finished = 1;
  mips_current = NULL;
  _kit_mips_switch(&w->coro_ctx, &w->caller_ctx);
}

__asm__(
  ".text\n"
  ".globl _kit_mips_switch\n"
  ".type _kit_mips_switch, @function\n"
  "_kit_mips_switch:\n"
  "  sw $s0, 0($a0)\n"
  "  sw $s1, 4($a0)\n"
  "  sw $s2, 8($a0)\n"
  "  sw $s3, 12($a0)\n"
  "  sw $s4, 16($a0)\n"
  "  sw $s5, 20($a0)\n"
  "  sw $s6, 24($a0)\n"
  "  sw $s7, 28($a0)\n"
  "  sw $gp, 32($a0)\n"
  "  sw $sp, 36($a0)\n"
  "  sw $fp, 40($a0)\n"
  "  sw $ra, 44($a0)\n"
  "  swc1 $f20, 48($a0)\n"
  "  swc1 $f21, 52($a0)\n"
  "  swc1 $f22, 56($a0)\n"
  "  swc1 $f23, 60($a0)\n"
  "  swc1 $f24, 64($a0)\n"
  "  swc1 $f25, 68($a0)\n"
  "  swc1 $f26, 72($a0)\n"
  "  swc1 $f27, 76($a0)\n"
  "  swc1 $f28, 80($a0)\n"
  "  swc1 $f29, 84($a0)\n"
  "  swc1 $f30, 88($a0)\n"
  "  swc1 $f31, 92($a0)\n"
  "  lw $s0, 0($a1)\n"
  "  lw $s1, 4($a1)\n"
  "  lw $s2, 8($a1)\n"
  "  lw $s3, 12($a1)\n"
  "  lw $s4, 16($a1)\n"
  "  lw $s5, 20($a1)\n"
  "  lw $s6, 24($a1)\n"
  "  lw $s7, 28($a1)\n"
  "  lw $gp, 32($a1)\n"
  "  lw $sp, 36($a1)\n"
  "  lw $fp, 40($a1)\n"
  "  lw $ra, 44($a1)\n"
  "  lwc1 $f20, 48($a1)\n"
  "  lwc1 $f21, 52($a1)\n"
  "  lwc1 $f22, 56($a1)\n"
  "  lwc1 $f23, 60($a1)\n"
  "  lwc1 $f24, 64($a1)\n"
  "  lwc1 $f25, 68($a1)\n"
  "  lwc1 $f26, 72($a1)\n"
  "  lwc1 $f27, 76($a1)\n"
  "  lwc1 $f28, 80($a1)\n"
  "  lwc1 $f29, 84($a1)\n"
  "  lwc1 $f30, 88($a1)\n"
  "  lwc1 $f31, 92($a1)\n"
  "  jr $ra\n"
  ".size _kit_mips_switch, .-_kit_mips_switch\n"
  "\n"
  ".globl _kit_mips_entry\n"
  ".type _kit_mips_entry, @function\n"
  "_kit_mips_entry:\n"
  "  move $a0, $s0\n"
  "  jalr $s1\n"
  ".size _kit_mips_entry, .-_kit_mips_entry\n"
);

static void write_canary(waiting *w) {
  for (size_t i = 0; i < KIT_CANARY_BYTES; i++) {
    w->stack_mem[i] = (uint8_t)(0xA5u ^ (uint8_t)i);
  }
}

static void check_canary(const waiting *w) {
  for (size_t i = 0; i < KIT_CANARY_BYTES; i++) {
    if (w->stack_mem[i] != (uint8_t)(0xA5u ^ (uint8_t)i)) {
      stop("A waiting program overran its stack.");
    }
  }
}

static void start(waiting *w, void (*program)(void)) {
  if (!w->stack_mem) {
    w->stack_bytes = (size_t)KIT_STACK_BYTES + KIT_CANARY_BYTES;
    w->stack_mem = (uint8_t *)calloc(1u, w->stack_bytes);
    if (!w->stack_mem) stop("The kit couldn't get memory for a waiting program's stack.");
  } else {
    memset(w->stack_mem, 0, w->stack_bytes);
  }
  write_canary(w);
  w->program = program;
  w->finished = 0;
  w->active = 1;
  memset(&w->coro_ctx, 0, sizeof w->coro_ctx);
  uint32_t cur_gp = 0u;
  __asm__ volatile("move %0, $gp" : "=r"(cur_gp));
  uintptr_t top = ((uintptr_t)(w->stack_mem + w->stack_bytes) & ~(uintptr_t)15u) - 32u;
  w->coro_ctx.regs[0] = (uint32_t)(uintptr_t)w;
  w->coro_ctx.regs[1] = (uint32_t)(uintptr_t)kit_mips_trampoline;
  w->coro_ctx.regs[8] = cur_gp;
  w->coro_ctx.regs[9] = (uint32_t)top;
  w->coro_ctx.regs[10] = (uint32_t)top;
  w->coro_ctx.regs[11] = (uint32_t)(uintptr_t)_kit_mips_entry;
}

static void resume(waiting *w) {
  if (!w->active || w->finished) return;
  waiting *prev = mips_current;
  mips_current = w;
  _kit_mips_switch(&w->caller_ctx, &w->coro_ctx);
  mips_current = prev;
  check_canary(w);
}

static void yield(waiting *w, const char *outside) {
  if (!w->active || mips_current != w) stop(outside);
  mips_current = NULL;
  _kit_mips_switch(&w->coro_ctx, &w->caller_ctx);
}

void kit_wait_frame(void) { yield(&game, "A game waits for the screen only from code that runs under kit_run."); }

void kit_pause(void) {
  partway = 1;
  yield(&game, "A game pauses only from code that runs under kit_run.");
  partway = 0;
}

int kit_run(void (*program)(void)) {
  if (!started) {
    started = 1;
    start(&game, program);
  }
  if (!game.finished) resume(&game);
  return !partway;
}

void kit_wait_beside(void) {
  beside_waited = 1;
  yield(&beside, "A second program waits only from code that runs under kit_run_beside.");
}

int kit_run_beside(void (*program)(void)) {
  beside_waited = 0;
  if (!beside_started) {
    beside_started = 1;
    start(&beside, program);
  }
  resume(&beside);
  if (!beside_waited) beside_started = 0;
  return beside_waited;
}

#else

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif !defined(KIT_HANDHELD_EMBEDDED)
#include <sys/mman.h>
#include <unistd.h>
#endif

#if defined(KIT_HANDHELD_EMBEDDED)
#define MCO_NO_MULTITHREAD
#endif
// the kit gives each coroutine its memory itself (stack_alloc), so minicoro's own way of asking for it is left out
#define MCO_NO_DEFAULT_ALLOCATOR
#define MINICORO_IMPL
#include "minicoro.h"

// A waiting game keeps every function's values on its stack, where WebAssembly keeps most of them elsewhere, so it gets
// more than the 256 KB the other build's has. The system gives a page only once it's written to.
#ifndef KIT_STACK_BYTES
#if defined(KIT_HANDHELD_EMBEDDED)
#define KIT_STACK_BYTES (256u * 1024u)
#else
#define KIT_STACK_BYTES (1u << 20)
#endif
#endif

static void stop(const char *why) {
  fprintf(stderr, "%s\n", why);
  abort();
}

#if defined(KIT_HANDHELD_EMBEDDED)
#define KIT_CANARY_BYTES 64u
static void *stack_alloc(size_t size, void *unused) {
  (void)unused;
  return calloc(1u, size ? size : 1u);
}
static void stack_dealloc(void *at, size_t size, void *unused) {
  (void)size;
  (void)unused;
  free(at);
}
#else
static size_t page_bytes(void) {
#if defined(_WIN32)
  SYSTEM_INFO info;
  GetSystemInfo(&info);
  return info.dwPageSize;
#else
  return (size_t)sysconf(_SC_PAGESIZE);
#endif
}

// whole pages from the system, zeroed, as minicoro asks for a coroutine's memory, and given back the same way
static void *stack_alloc(size_t size, void *unused) {
  (void)unused;
#if defined(_WIN32)
  return VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
  void *at = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  return at == MAP_FAILED ? NULL : at;
#endif
}
static void stack_dealloc(void *at, size_t size, void *unused) {
  (void)unused;
#if defined(_WIN32)
  (void)size;
  VirtualFree(at, 0, MEM_RELEASE);
#else
  munmap(at, size);
#endif
}
#endif

// A program that waits: the game's, or the one beside it. minicoro keeps a coroutine's own values below its stack in
// the same memory, so the page nothing may touch is the stack's lowest whole one, between the two.
typedef struct {
  mco_coro *co;
  mco_desc desc;
  void (*program)(void);
} waiting;

static void enter(mco_coro *co) { ((waiting *)mco_get_user_data(co))->program(); }

#if defined(KIT_HANDHELD_EMBEDDED)
static void write_canary(const waiting *w) {
  uint8_t *base = (uint8_t *)w->co->stack_base;
  if (!base) return;
  for (size_t i = 0; i < KIT_CANARY_BYTES; i++) base[i] = (uint8_t)(0xA5u ^ (uint8_t)i);
}
static void check_canary(const waiting *w) {
  const uint8_t *base = (const uint8_t *)w->co->stack_base;
  if (!base) return;
  for (size_t i = 0; i < KIT_CANARY_BYTES; i++) {
    if (base[i] != (uint8_t)(0xA5u ^ (uint8_t)i)) stop("A waiting program overran its stack.");
  }
}
#endif

// makes the program ready to run from its start: the first time with memory of its own, and after that in the same
static void start(waiting *w, void (*program)(void)) {
  w->program = program;
  if (w->co) {
    if (mco_uninit(w->co) != MCO_SUCCESS || mco_init(w->co, &w->desc) != MCO_SUCCESS) stop("The kit couldn't start a waiting program again.");
#if defined(KIT_HANDHELD_EMBEDDED)
    write_canary(w);
#endif
    return;
  }
#if defined(KIT_HANDHELD_EMBEDDED)
  w->desc = mco_desc_init(enter, (size_t)KIT_STACK_BYTES + KIT_CANARY_BYTES);
  w->desc.alloc_cb = stack_alloc;
  w->desc.dealloc_cb = stack_dealloc;
  w->desc.user_data = w;
  if (mco_create(&w->co, &w->desc) != MCO_SUCCESS) stop("The kit couldn't get memory for a waiting program's stack.");
  write_canary(w);
#else
  size_t page = page_bytes();
  // the stack and two pages more: the one given up, and what's lost lining it up with the system's pages
  w->desc = mco_desc_init(enter, KIT_STACK_BYTES + 2 * page);
  w->desc.alloc_cb = stack_alloc;
  w->desc.dealloc_cb = stack_dealloc;
  w->desc.user_data = w;
  if (mco_create(&w->co, &w->desc) != MCO_SUCCESS) stop("The kit couldn't get memory for a waiting program's stack.");
  uintptr_t guard = ((uintptr_t)w->co->stack_base + page - 1) / page * page;
#if defined(_WIN32)
  DWORD before;
  if (!VirtualProtect((void *)guard, page, PAGE_NOACCESS, &before)) stop("The kit couldn't guard a waiting program's stack.");
#else
  if (mprotect((void *)guard, page, PROT_NONE) != 0) stop("The kit couldn't guard a waiting program's stack.");
#endif
#endif
}
static void resume(waiting *w) {
  if (mco_resume(w->co) != MCO_SUCCESS) stop("The kit couldn't go on with a waiting program.");
#if defined(KIT_HANDHELD_EMBEDDED)
  check_canary(w);
#endif
}
// ends the program's turn where it is. Only the program itself can: a wait from anywhere else has nothing to come back to
static void yield(waiting *w, const char *outside) {
  if (!w->co || mco_running() != w->co || mco_yield(w->co) != MCO_SUCCESS) stop(outside);
}

static waiting game, beside;
// whether the game has started, and whether it waits partway through its frame, as the other build keeps them
static int started, partway;

void kit_wait_frame(void) { yield(&game, "A game waits for the screen only from code that runs under kit_run."); }

// the same, for a wait partway through the frame
void kit_pause(void) {
  partway = 1;
  yield(&game, "A game pauses only from code that runs under kit_run.");
  partway = 0;
}

int kit_run(void (*program)(void)) {
  if (!started) {
    started = 1;
    start(&game, program);
  }
  // a main loop never ends by itself: one that did has nothing left to run, and every frame after it is the game's last
  if (mco_status(game.co) != MCO_DEAD) resume(&game);
  return !partway;
}

static int beside_started, beside_waited;

void kit_wait_beside(void) {
  beside_waited = 1;
  yield(&beside, "A second program waits only from code that runs under kit_run_beside.");
}

int kit_run_beside(void (*program)(void)) {
  beside_waited = 0;
  if (!beside_started) {
    beside_started = 1;
    start(&beside, program);
  }
  resume(&beside);
  // a program that came back starts again the next time
  if (!beside_waited) beside_started = 0;
  return beside_waited;
}
#endif
#endif

int kit_frame_paused(void) { return partway; }
