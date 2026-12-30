// A game's own WebAssembly module, turned into C by wasm2c, on a computer (host-module.c): what kit/c/game.js does with
// the module in the browser. The host (host.h) and the kits' programs call a game by the same few functions the page
// calls, dp_start, dp_step, dp_draw and the rest, and here each goes into the module, as the module's memory is the
// game's: its values at the console's addresses and its pointers in 32 bits, as in the browser. A game doesn't include
// this, and nothing of it is in a game's WebAssembly.
//
// The build makes module-names.h beside the C wasm2c made (tools/lib/c.mjs): which functions the module has, by the
// names wasm2c gave them, and a stand-in for each function of the original the game calls and has no C for yet.

#ifndef DREAMPORTS_HOST_MODULE_H
#define DREAMPORTS_HOST_MODULE_H

#include <stdint.h>

/**
 * `size` bytes of the module's memory from address `at`, which is the address the game's C knows them by, or NULL when
 * the memory doesn't reach that far. For a program that looks at what the game keeps, as the tests compare a console's
 * work memory after each frame.
 */
const uint8_t *kit_module_memory(uint32_t at, uint32_t size);

/** Whether the game has stopped: a read or write outside its memory, a function of the original it has no C for, or
 *  anything else WebAssembly stops a game for. kit_host_problem() says what, and nothing of the game runs after it. */
int kit_module_stopped(void);

/**
 * The game's whole state between two frames, for a program that goes back to an earlier moment of a visit, as the
 * launcher does for a game that stopped (launcher/rewind.h): up to `most` parts of memory, the module's own values and
 * then its memory, and how many there are, or 0 before the game has started. A program copies them after a frame, and
 * to go back asks for them again, as the memory may have moved, writes each copy over its part, with zeros after a
 * copy shorter than its part is now, and calls kit_module_state_back(), with nothing of the game called in between.
 * The game is then running as it was at that frame, and one that had stopped has not.
 */
typedef struct kit_module_part {
  uint8_t *bytes;
  uint64_t size;
} kit_module_part;
int kit_module_state(kit_module_part *parts, int most);
void kit_module_state_back(void);

/** What a stand-in for a function of the original with no C yet calls (module-names.h): the game stops there, and
 *  says that function's name, as the page says it. */
void kit_module_missing(const char *name);

/** Which optional interfaces this module exports. */
int kit_module_has_draw_list(void);
int kit_module_has_sound_list(void);
int kit_module_has_memory_cards(void);
int kit_module_has_video_state(void);
/** Whether the game's module exports dp_rumble, saying what its console's controller motors are doing. */
int kit_module_has_rumble(void);

/** For a game on a console with the kit's clock, which keeps a frame's instructions as it times them for `prove
 *  --time` (kit/gba/c/clock.c): asks for frame `frame`'s, up to `most`, and gives them, as their number of words and
 *  NULL until the clock is past that frame. Nothing for a game that doesn't keep them. */
void kit_module_time_ask(uint32_t frame, uint32_t most);
const uint32_t *kit_module_time_trace(uint32_t *words);

/** Releases the wasm2c module instance and runtime before unloading a shared library. */
void kit_module_shutdown(void);

/** Forwards an optional extra toggle into the module if dp_extra_set is exported. */
void dp_extra_set(uint32_t index, int32_t enabled);

#endif
