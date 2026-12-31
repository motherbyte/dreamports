// The Tiny Chao Garden's buttons.
#include "garden.h"

#define REG_KEYINPUT 0x130
#define RESET_BUTTONS (A_BUTTON | B_BUTTON | START_BUTTON | SELECT_BUTTON)

/** GardenInputInit, 0x02000B2C: nothing held, and how long a button waits before it repeats. */
void GardenInputInit(void) {
  gGardenInput.repeated = 0;
  gGardenInput.pressed = 0;
  gGardenInput.held = 0;
  gGardenInput.released = 0xFFFF;
  gGardenInput.repeatFirst = 0xF;
  gGardenInput.repeatIn = 0xF;
  gGardenInput.repeatNext = 7;
  TIME(0x02000B2C, 0x02000B44, BACK, IW, IW, IW, IW, IW, IW, IW);
}

/** GardenGetInput, 0x02000B50: the buttons held, the ones just pressed and the ones that repeat. A, B, Start and Select
 *  at once start the console again. */
void GardenGetInput(void) {
  u16 before = gGardenInput.held;
  u16 up = gGardenInput.released;
  u16 input = REG_READ16(REG_KEYINPUT) | 0xFC00;

  gGardenInput.released = input;
  gGardenInput.held = ~input;
  TIME(0x02000B50, 0x02000B78, gGarden.flags & 0x40 ? 0x02000BA1 : 0x02000B7B, IW, IW, 0x04000000 + REG_KEYINPUT, IW, IW, IW);
  if (!(gGarden.flags & 0x40)) TIME(0x02000B7A, 0x02000B80, (~input & RESET_BUTTONS) == RESET_BUTTONS ? 0x02000B83 : 0x02000BA1);
  if (!(gGarden.flags & 0x40) && (~input & RESET_BUTTONS) == RESET_BUTTONS) {
    GardenSongsStop();
    GardenSoundMain();
    VBlankIntrWait();
    GardenSoundVSyncOff();
    REG_WRITE16(REG_IME, 0);
    REG_WRITE16(REG_IE, 0);
    SoftResetRom(0x20);
  }

  gGardenInput.pressed = up & gGardenInput.held;
  TIME(0x02000BA0, 0x02000BB0, gGardenInput.held == 0 ? 0x02000BDD : 0x02000BB3, IW, IW);
  if (gGardenInput.held == 0) {
    gGardenInput.repeated = 0;
    TIME(0x02000BDC, 0x02000BDE, 0x02000BE7, IW);
    TIME(0x02000BE6, 0x02000BEA, BACK);
    return;
  }
  TIME(0x02000BB2, 0x02000BB4, gGardenInput.held > before ? 0x02000BB7 : 0x02000BD1);
  if (gGardenInput.held > before) {
    gGardenInput.repeated = before ^ gGardenInput.held;
    gGardenInput.repeatIn = gGardenInput.repeatFirst;
    TIME(0x02000BB6, 0x02000BBC, 0x02000BE5, IW, IW);
    TIME(0x02000BE4, 0x02000BEA, BACK, IW);
    return;
  }
  if (--gGardenInput.repeatIn != 0) {
    gGardenInput.repeated = 0;
    TIME(0x02000BD0, 0x02000BDA, 0x02000BDD, IW, IW);
    TIME(0x02000BDC, 0x02000BDE, 0x02000BE7, IW);
    TIME(0x02000BE6, 0x02000BEA, BACK);
    return;
  }
  TIME(0x02000BD0, 0x02000BDA, 0x02000BE1, IW, IW);
  gGardenInput.repeated = gGardenInput.held;
  gGardenInput.repeatIn = gGardenInput.repeatNext;
  TIME(0x02000BE0, 0x02000BE2, 0x02000BE5, IW, IW);
  TIME(0x02000BE4, 0x02000BEA, BACK, IW);
}
