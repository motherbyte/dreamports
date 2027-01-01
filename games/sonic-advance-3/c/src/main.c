// Sonic Advance 3 Dreamport in C, made a function at a time (docs/STANDARD.md, Twins and their proof): every function
// here but the few lines below is the twin of one of the original's, with every value where the console keeps it, and
// has its proof in proof/proofs/. src/main.js runs it on the page, built to WebAssembly as src/game.wasm
// (kit/gba/c/README.md).
//
// The twins are made in the order the game runs them, a task of its parts at a time, and it plays as far as they go
// (proof/progress.json). The table that finds a twin from its address in the original is the build's to write
// (tools/README.md, From an address to its twin), so a file with new twins asks nothing of this one.
//
// Its twins follow SAT-R's decompilation of Sonic Advance 3 (https://github.com/SAT-R/sa3 at dd2566e), and the engine
// it shares with the first two games comes from their Dreamports.

#ifndef MATCHING
#include "core.h"
#include "hardware.h"

// where this cartridge has its start, its interrupts' code and the BIOS's stubs, for the console's hardware
const struct console_program console_cartridge = {
  .first = 0x08000000, .start = 0x080000C0, .handler = 0x080000FC, .main_at = 0x080BCA70, .main = AgbMain,
  .intr_code = 0x03001EF0, .intr_main = console_intr_main, .intr_table = gIntrTable,
  .wait_stub = 0x080C71E4, .cpu_set_stub = 0x080C7198, .cpu_fast_set_stub = 0x080C7194,
};

// a frame stepped, drawn and heard, as the proof tools run one (kit/gba/c/gba.c, sound.c)
void dp_step(uint32_t keys);
uint32_t *dp_draw(void);
float *dp_sound_render(int count);

// the start points under the proof tools, `?screen=` and a recording's name: how many frames the game runs from power-on
// with nothing held, as the original does before the recording that opens there. No dreamportsProof.neverInPlay for
// them: the game really plays those frames, so every frame it shows is one a player sees.
static const struct { const char *screen; int frames; } starts[] = { { "name-entry", 600 } };

static int start_frames(void) {
  const char *screen = gba_start_point("screen");
  for (unsigned i = 0; screen && i < sizeof starts / sizeof *starts; i++) {
    const char *a = screen, *b = starts[i].screen;
    while (*b && *a == *b) a++, b++;
    if (!*a && !*b) return starts[i].frames;
  }
  return 0;
}

// once: the console's work memory at the console's addresses, and the player's copy where the console has the cartridge
void game_start(void) {
  gba_console_memory(1);
  console_power_on();
  for (int n = 0, frames = start_frames(); n < frames; n++) {
    dp_step(0);
    dp_draw();
    // the frame's sound, 1,097.25 samples at the 65,536 a second the proof tools take, made and let go
    dp_sound_render((n + 1) * 4389 / 4 - n * 4389 / 4);
  }
}

// every frame: the buttons held, then the game from where it last waited for the V-blank to its next wait
void game_step(uint16_t keys) {
  // (a frame stopped partway through, for the link cable, goes on from there)
  if (!kit_frame_paused()) console_set_keys((u16)(keys & 0x3FF));
  kit_run(console_start);
}
#endif
