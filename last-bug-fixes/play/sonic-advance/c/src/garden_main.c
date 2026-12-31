// The Tiny Chao Garden's start and its main loop.
#include "garden_games.h"

static void GardenStart(void);
static void GardenSetupInterrupts(void);
extern const u32 gUnknown_0200005C[0x2C];
extern u32 gGardenIntrMain[0x2C];
void GardenIntrDummy(void);

/** GardenMain, 0x02000104: starts the garden, then runs its screen once a frame, for ever. */
void GardenMain(void) {
  TIME(0x02000104, 0x02000108, 0x02000139);
  GardenStart();
  gGarden.frame = CODE(InitGarden);
  TIME(0x0200010A, 0x02000112, 0x02000115, IW);
  for (;;) {
    TIME(0x02000114, 0x02000116, 0x0200DB29);
    VBlankIntrWait();
    TIME(0x02000118, 0x0200011A, 0x02000B51);
    GardenGetInput();
    TIME(0x0200011C, 0x02000120, 0x0200E6D1, IW);
    TIME(0x0200E6D0, 0x0200E6D0, (u32)gGarden.frame | 1);
    CALL(gGarden.frame)();
    TIME(0x02000122, 0x02000124, 0x0200C685);
    GardenSoundMain();
    gGarden.frames++;
    gGarden.busy = 1;
    TIME(0x02000126, 0x0200012E, 0x02000115, IW, IW, IW);
  }
}

/** GardenStart, 0x02000138: the language and the random numbers as the game gives them, then the console, the save,
 *  the link, the buttons and the sound. */
static void GardenStart(void) {
  gGarden.language = gGardenStart.language != 0;
  TIME(0x02000138, 0x0200014E, 0x02001109, EW, IW, EW);
  GardenSetSeed(gGardenStart.seed);
  TIME(0x02000150, 0x02000152, 0x02000185);
  GardenSetupInterrupts();
  TIME(0x02000154, 0x02000156, 0x02000205);
  GardenLoad();
  TIME(0x02000158, 0x0200015A, 0x0200043D);
  JoyBusInit();
  TIME(0x0200015C, 0x0200015E, 0x02000B2D);
  GardenInputInit();
  TIME(0x02000160, 0x02000162, 0x020014D1);
  GardenSoundInit();
  TIME(0x02000164, 0x02000166, 0x020090DD);
  CardsInit();
  TIME(0x02000168, 0x0200016A, 0x0200B4D5);
  HandsInit();
  gGarden.flags = 0;
  gGarden.fade = 0;
  gGarden.frames = 0;
  gGarden.busy = 0;
  TIME(0x0200016C, 0x0200017A, BACK, IW, IW, IW, IW);
}

/** GardenSetupInterrupts, 0x02000184: the garden's own interrupt code and the table of what each calls. */
static void GardenSetupInterrupts(void) {
  IntrFunc *base, *place;
  IntrFunc dummy;

  TIME(0x02000184, 0x02000190, 0x0200DB09);
  CpuCopy32(gUnknown_0200005C, gGardenIntrMain, sizeof(gGardenIntrMain));
  INTR_VECTOR = gGardenIntrMain;
  TIME(0x02000192, 0x0200019C, 0x0200019F, IW);
  base = gGardenIntrs;
  dummy = CODE(GardenIntrDummy);
  place = &base[8];
  do {
    *place = dummy;
    TIME(0x0200019E, 0x020001A4, place > base ? 0x0200019F : 0x020001A7, IW);
  } while ((s32)--place >= (s32)base);
  REG_WRITE16(REG_IE, 0x2001);
  REG_WRITE16(REG_DISPSTAT, DISPSTAT_VBLANK_INTR);
  REG_WRITE16(REG_IME, 1);
  TIME(0x020001A6, 0x020001BE, BACK, 0x04000200, 0x04000004, 0x04000208);
}

/** GardenSetVBlankIntr, 0x020001E8: what the V-blank calls. */
void GardenSetVBlankIntr(IntrFunc func) {
  IntrFunc to;

  if (func == NULL) to = CODE(GardenIntrDummy);
  else to = func;
  gGardenIntrs[1] = to;
  TIME(0x020001E8, 0x020001EC, func ? 0x020001F1 : 0x020001EF);
  if (func == NULL) TIME(0x020001EE, 0x020001EE, 0x020001F1);
  TIME(0x020001F0, 0x020001F4, BACK, IW);
}

/** GardenIntrDummy, 0x02000200: an interrupt nothing waits for. */
void GardenIntrDummy(void) { TIME(0x02000200, 0x02000200, BACK); }
