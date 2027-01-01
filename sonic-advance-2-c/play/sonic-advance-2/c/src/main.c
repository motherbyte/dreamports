// Sonic Advance 2 Dreamport in C, made a function at a time (docs/STANDARD.md, Twins and their proof): every function
// here but the few lines below is the twin of one of the original's, with every value where the console keeps it, and
// has its proof in proof/proofs/. src/main.js runs it on the page, built to WebAssembly as src/game.wasm
// (kit/gba/c/README.md).
//
// The twins are made in the order the game runs them, a task of its parts at a time, and it plays as far as they go
// (proof/progress.json). The table that finds a twin from its address in the original is the build's to write
// (tools/README.md, From an address to its twin), so a file with new twins asks nothing of this one.
//
// Its twins follow SAT-R's decompilation of Sonic Advance 2 (https://github.com/SAT-R/sa2 at 098aadd), and the engine
// it shares with the first game comes from the Sonic Advance Dreamport.

#ifndef MATCHING
#include "core.h"
#include "hardware.h"

// where this cartridge has its start, its interrupts' code and the BIOS's stubs, for the console's hardware
const struct console_program console_cartridge = {
  .first = 0x08000000, .start = 0x080000C0, .handler = 0x080000FC, .main_at = 0x080024F0, .main = AgbMain,
  .intr_code = 0x030007F0, .intr_main = console_intr_main, .intr_table = gIntrTable,
  .wait_stub = 0x08097150, .cpu_set_stub = 0x08097114, .cpu_fast_set_stub = 0x08097110,
};

// once: the console's work memory at the console's addresses, and the player's copy where the console has the cartridge
void game_start(void) {
  gba_console_memory(1);
  console_power_on();
}

// every frame: the buttons held, then the game from where it last waited for the V-blank to its next wait
void game_step(uint16_t keys) {
  // (a frame stopped partway through, for the link cable, goes on from there)
  if (!kit_frame_paused()) console_set_keys((u16)(keys & 0x3FF));
  kit_run(console_start);
}
#endif
