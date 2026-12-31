// The kit's waits (kit/c/pause.c), as a quick round of prove builds them (#2666). The page that round plays the game on
// (quick-page.js) has the browser put a game that waits away and come back to it, so the module needs no pass over it
// to be able to leave a function halfway, and that pass takes longer than everything else a round does after an edit.
// The same two functions as kit.h says them, taking the same memory in the same order. Only ever in what a quick round
// plays: the game a player gets, and every proof that's kept, has pause.c.

#include "kit.h"

#define WAITS(name) __attribute__((import_module("waits"), import_name(name)))
// runs the game on the stack that ends at `stack`, or lets it go on from its wait, until it waits or ends
WAITS("run") void waits_run(void (*game)(void), uintptr_t stack);
// what the game calls to wait, which comes back when it's let go on
WAITS("wait") void waits_wait(void);

// the game has a stack of its own in memory, as in pause.c, so whoever goes on after a wait takes its own back
__asm__(".globaltype __stack_pointer, i32\n"
        ".section .text.waits_stack_get,\"\",@\n"
        ".type waits_stack_get,@function\nwaits_stack_get:\n.functype waits_stack_get () -> (i32)\nglobal.get __stack_pointer\nend_function\n"
        ".section .text.waits_stack_set,\"\",@\n"
        ".type waits_stack_set,@function\nwaits_stack_set:\n.functype waits_stack_set (i32) -> ()\nlocal.get 0\nglobal.set __stack_pointer\nend_function\n");
uintptr_t waits_stack_get(void);
void waits_stack_set(uintptr_t to);

/** Where the page starts the game. */
__attribute__((export_name("waits_start"), noinline)) void waits_start(void (*game)(void), uintptr_t stack) {
  waits_stack_set(stack);
  game();
}

__attribute__((noinline)) void kit_wait_frame(void) {
  uintptr_t ours = waits_stack_get();
  waits_wait();
  waits_stack_set(ours);
}

// Nothing waits partway through its frame here: only a linked game does, for its cable, and a recording that links
// consoles is always played by the build with the pass (playsQuickly).
void kit_pause(void) { __builtin_trap(); }
int kit_frame_paused(void) { return 0; }

#define KEPT_BYTES 65536
#define STACK_BYTES 262144
// `kept` is where pause.c's pass puts values away: asked for here too, so what's asked for after it is where it is there
static uint8_t *kept, *stack;

__attribute__((noinline)) int kit_run(void (*game)(void)) {
  if (!kept) {
    kept = kit_alloc(KEPT_BYTES);
    stack = kit_alloc(STACK_BYTES);
  }
  uintptr_t ours = waits_stack_get();
  waits_run(game, (uintptr_t)stack + STACK_BYTES);
  waits_stack_set(ours);
  return 1;
}
