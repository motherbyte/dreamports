// For the C kit's test (c-kit.mjs): a game that counts how many times it has started in its save memory, kept by
// the page in the browser or by native.c in a file, and shows the count as the backdrop's red. It writes the count
// to every byte, one at a time, keeping each as it's written, as a cartridge's flash takes a save.

#include "gba.h"

static uint8_t *save;

void game_start(void) {
  save = gba_save(32);
  // a save memory never written holds 0xFF, as a cartridge's does
  uint8_t count = save[0] == 0xFF ? 1 : save[0] + 1;
  for (int i = 0; i < 32; i++) {
    save[i] = count;
    gba_save_write();
  }
}

void game_step(uint16_t keys) { gba_pal[0] = save[0] & 0x1F; }
