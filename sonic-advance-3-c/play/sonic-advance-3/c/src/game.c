// The game's own start.
#include "animation.h"
#include "background.h"
#include "core.h"
#include "malloc.h"
#include "stage.h"
#include "task.h"
#include "time.h"

/** What the game points a list at before it has one. */
#define NO_LIST ((void *)0x80000000)
#define SPRITE_TILES 1616

extern const struct MapHeader *const gTilemaps[];
extern const struct SpriteTables gSpriteTables;
extern struct Task *gUnknown_03001CFC;

void CreateLanguageScreen(s16 selected, u8 *tiles, s16 *chosen, u8 *active);
void StartGame(void);
void CreateLogos(s16 scene);
void Task_StartIntro(void);
void LaunchLanguageScreen(void);
void ResetScreenRegisters(void);

/** GameInit, 0x080001CC: the game's start, once the engine has its own. */
void GameInit(void) {
  gTilemapsRef = NO_LIST;
  gRefSpriteTables = NO_LIST;
  TIME(0x080001CC, 0x080001DC, 0x080001ED, IW, IW);
  StartGame();
  TIME(0x080001DE, 0x080001E0, BACK);
}

/** StartGame, 0x080001EC: the screens' values emptied and a new save made. Then the first screen: the language's
 *  without a save on the cartridge, or the intro with the save there is, or with everything unlocked when the
 *  cartridge has no flash chip. */
void StartGame(void) {
  u16 *slots;
  void *tiles;
  u16 count;

  TIME(0x080001EC, 0x080001F2, 0x080003B9);
  ResetScreenRegisters();
  gStageData.unk7 = 0;
  gStageData.levelTimer = 0;
  gStageData.timer = 0;
  gStageData.colorSetting = COLORS_GBA;
  gUnknown_03001CFC = NULL;
  slots = &gVramHeapMaxTileSlots;
  tiles = (void *)(OBJ_VRAM0 + 620 * 32);
  count = SPRITE_TILES / 4;
  *slots = count;
  gVramHeapStartAddr = tiles;
  TIME(0x080001F4, 0x0800021C, 0x08001DDD, IW, IW, IW, IW, IW, IW, IW);
  NewSaveGame(0);
  TIME(0x0800021E, 0x0800022A, (gFlags & FLAGS_NO_FLASH_MEMORY) ? 0x0800022D : 0x08000255, IW);

  if (gFlags & FLAGS_NO_FLASH_MEMORY) {
    TIME(0x0800022C, 0x0800022E, 0x08001E49);
    LoadCompletedSaveGame();
    TIME(0x08000230, 0x08000234, 0x08000267);
    TIME(0x08000266, 0x0800026E, 0x080BCB6D);
    TaskCreate(CODE(Task_StartIntro), 0, 0x100, 0, NULL);
    TIME(0x08000270, 0x08000270, 0x0800027D);
  } else {
    bool16 exists;
    TIME(0x08000254, 0x08000256, 0x08001E95);
    exists = SaveGameExists();
    TIME(0x08000258, 0x0800025C, exists ? 0x0800025F : 0x08000279);
    if (exists) {
      TIME(0x0800025E, 0x08000260, 0x08001E85);
      LoadSaveGame();
      TIME(0x08000262, 0x0800026E, 0x080BCB6D);
      TaskCreate(CODE(Task_StartIntro), 0, 0x100, 0, NULL);
      TIME(0x08000270, 0x08000270, 0x0800027D);
    } else {
      TIME(0x08000278, 0x0800027A, 0x08000391);
      LaunchLanguageScreen();
    }
  }
  TIME(0x0800027C, 0x08000282, BACK);
}

/** LaunchGameIntro, 0x08000300: the makers' logos, which the intro follows. */
void LaunchGameIntro(void) {
  TIME(0x08000300, 0x08000304, 0x080003B9);
  ResetScreenRegisters();
  TIME(0x08000306, 0x0800030A, 0x080A1D15);
  CreateLogos(1);
  TIME(0x0800030C, 0x0800030E, BACK);
}

/** LaunchLanguageScreen, 0x08000390: the language's screen, as at a first start. */
void LaunchLanguageScreen(void) {
  TIME(0x08000390, 0x08000394, 0x080003B9);
  ResetScreenRegisters();
  TIME(0x08000396, 0x080003A0, 0x0808F82D);
  CreateLanguageScreen(0, (u8 *)OBJ_VRAM0, NULL, NULL);
  TIME(0x080003A2, 0x080003A4, BACK);
}

/** ResetScreenRegisters, 0x080003B8: the display as a screen of the game finds it, with its third background and the
 *  sprites on, the game's own tile maps and sprites, and the two colours its words are written in. */
void ResetScreenRegisters(void) {
  gDispCnt = 0x1440;
  gBgCntRegs[2] = 0x1E01;
  gTilemapsRef = gTilemaps;
  gRefSpriteTables = &gSpriteTables;
  gBgPalette[1] = 0x7FFF;
  gBgPalette[17] = 0x03E0;
  gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
  TIME(0x080003B8, 0x080003EA, BACK, IW, IW, IW, IW, IW, IW, IW, IW);
}
