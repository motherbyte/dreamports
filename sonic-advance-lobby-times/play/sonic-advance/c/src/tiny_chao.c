// The main menu's last line, Tiny Chao Garden: its program, which the cartridge keeps packed as it sends it to a second
// console, unpacked to the work memory, told what it needs of the game, and started there (garden.h).
#include "tiny_chao.h"
#include "save.h"
#include "time.h"
#ifndef MATCHING
#include "stack.h"
#endif

#define MUS_CHARACTER_SELECTION 3

void m4aSongNumStop(u16 n);
void m4aSoundVSyncOff(void);
void LZ77UnCompWram(const void *src, void *dest);

extern const u8 gUnknown_0809BE78[];
/** What the garden's program is told: the save's rings, its language and where its random numbers start. */
#define GARDEN_TOLD ((u32 *)0x02000008)

/** LoadTinyChaoGarden, 0x0800E060: the menu's music and the sound stop, and the garden's program is unpacked, told the
 *  rings, the language and a seed, and started. */
void LoadTinyChaoGarden(void) {
  gFlags |= FLAGS_8000;
  TIME(0x0800E060, 0x0800E072, 0x080978B1, IW, IW);
  m4aSongNumStop(MUS_CHARACTER_SELECTION);
  TIME(0x0800E074, 0x0800E076, 0x08097DE9);
  m4aSoundVSyncOff();
  TIME(0x0800E078, 0x0800E080, 0x080997F1);
  LZ77UnCompWram(gUnknown_0809BE78, (void *)0x02000000);
  GARDEN_TOLD[0] = gLoadedSaveGame.score;
  GARDEN_TOLD[1] = gLoadedSaveGame.uiLanguage;
  GARDEN_TOLD[2] = gFrameCount + gLoadedSaveGame.checksum;
  TIME(0x0800E082, 0x0800E0AA, 0x08099825, IW, EW, IW, EW, IW, IW, EW);
  SoftResetExram(0);
}
