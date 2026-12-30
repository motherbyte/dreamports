// The game's own start, after the engine's: what every screen of it shares, the save, and the first screen.
#include "core.h"
#include "logos.h"
#include "save.h"
#include "stage.h"
#include "time.h"

/** GameInit, 0x0803CB90: everything the game's screens share emptied, and the save read, or an empty one made. Then the
 *  first screen: the language screen at a first start, the title screen when Start, Select, B and A were held at
 *  power-on, and SEGA's logo otherwise. With no flash every level is open; a single-cartridge link shows its results. */
void GameInit(void) {
  u32 i;
  bool32 hasProfile = FALSE;

  gTilemapsRef = gTilemaps;
  gRefSpriteTables = &gSpriteTables;
  gStageFlags = gUnknown_0300502C = 0;
  gTailsEnabled = FALSE;
  gRingsScatterTask = NULL;
  gDummyTask = NULL;
  gGameStageTask = NULL;
  gPlayer.spriteTask = NULL;
  gPartner.spriteTask = NULL;
  gCamera.movementTask = NULL;
  gDustEffectBrakingTask.t = NULL;
  gWater.t = NULL;
  gUnknown_03005018 = 0;
  gGameMode = 0;
  gEntitiesManagerTask = NULL;
  gSmallAirBubbleCount = 0;
  gDemoPlayCounter = 0;
  gDestroySpotlights = FALSE;

  TIME(0x0803CB90, 0x0803CBEC, 0x0803CBEF, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW, IW, IW);
  for (i = 0; i < 4; i++) {
    gMultiplayerPlayerTasks[i] = NULL;
    TIME(0x0803CBEE, 0x0803CBF4, i < 3 ? 0x0803CBEF : 0x0803CBF7, IW);
  }
  gTask_03006240 = NULL;
  TIME(0x0803CBF6, 0x0803CC02, 0x0803CC05, IW);

  for (i = 0; i < 4; i++) {
    gMultiplayerCharacters[i] = 0;
    gMultiplayerRanks[i] = 0;
    gMultiplayerMissingHeartbeats[i] = 0;
    TIME(0x0803CC04, 0x0803CC14, i < 3 ? 0x0803CC05 : 0x0803CC17, IW, IW, IW);
  }

  TIME(0x0803CC16, 0x0803CC18, 0x08012C5D);
  if (SaveGameExists() != TRUE) {
    TIME(0x0803CC1A, 0x0803CC1C, 0x0803CC1F);
    TIME(0x0803CC1E, 0x0803CC20, 0x0803CD05);
    CreateEmptySaveGame();
    hasProfile = TRUE;
    TIME(0x0803CC22, 0x0803CC22, 0x0803CC25);
  }
#ifndef MATCHING
  else TIME(0x0803CC1A, 0x0803CC1C, 0x0803CC25);
#endif

  TIME(0x0803CC24, 0x0803CC30, (gFlags & FLAGS_200) ? 0x0803CC33 : 0x0803CCA5, IW);
  if (gFlags & FLAGS_200) {
    TIME(0x0803CC32, 0x0803CC34, 0x0800FE81);
    ShowSinglePakResults();
    TIME(0x0803CC36, 0x0803CC36, 0x0803CCFD);
    TIME(0x0803CCFC, 0x0803CD00, BACK);
    return;
  }

  TIME(0x0803CCA4, 0x0803CCAC, (gFlags & FLAGS_NO_FLASH_MEMORY) ? 0x0803CCAF : 0x0803CCCD);
  if (gFlags & FLAGS_NO_FLASH_MEMORY) {
    TIME(0x0803CCAE, 0x0803CCB0, 0x0800CFB9);
    CreateSegaLogo();
    TIME(0x0803CCB2, 0x0803CCB8, 0x0803CCBB);
    for (i = 0; i < NUM_CHARACTERS; i++) {
      gLoadedSaveGame.unlockedLevels[i] = 0xF;
      TIME(0x0803CCBA, 0x0803CCC2, i < NUM_CHARACTERS - 1 ? 0x0803CCBB : 0x0803CCC5, IW);
    }
    TIME(0x0803CCC4, 0x0803CCC4, 0x0803CCFD);
    TIME(0x0803CCFC, 0x0803CD00, BACK);
    return;
  }

  TIME(0x0803CCCC, 0x0803CCCE, hasProfile ? 0x0803CCD1 : 0x0803CCD9);
  if (hasProfile) {
    TIME(0x0803CCD0, 0x0803CCD4, 0x0806A701);
    CreateEditLanguageScreen(1);
    TIME(0x0803CCD6, 0x0803CCD6, 0x0803CCFD);
    TIME(0x0803CCFC, 0x0803CD00, BACK);
    return;
  }

  TIME(0x0803CCD8, 0x0803CCE0, (gFlags & FLAGS_SKIP_INTRO) ? 0x0803CCE3 : 0x0803CCF9);
  if (gFlags & FLAGS_SKIP_INTRO) {
    TIME(0x0803CCE2, 0x0803CCE6, 0x0800D4E1);
    CreateTitleScreen(1);
    gFlags &= ~FLAGS_SKIP_INTRO;
    TIME(0x0803CCE8, 0x0803CCF0, 0x0803CCFD, IW, IW);
    TIME(0x0803CCFC, 0x0803CD00, BACK);
    return;
  }

  TIME(0x0803CCF8, 0x0803CCFA, 0x0800CFB9);
  CreateSegaLogo();
  TIME(0x0803CCFC, 0x0803CD00, BACK);
}

/** CreateEmptySaveGame, 0x0803CD04: the save of a first start: normal difficulty, no level open, no results, every
 *  time at its most, and the menus in English. */
void CreateEmptySaveGame(void) {
  u32 i;

  DMA3_FILL32(0, &gLoadedSaveGame, sizeof(gLoadedSaveGame));
  gLoadedSaveGame.unk4 = 0;
  gLoadedSaveGame.unk420 = 50000;
  gLoadedSaveGame.difficultyLevel = 0;

  for (i = 0; i < NUM_CHARACTERS; i++) gLoadedSaveGame.unlockedLevels[i] = 0;

  for (i = 0; i < 10; i++) {
    u32 charIndex;

    gLoadedSaveGame.multiplayerScores[i].wins |= 0xFF;
    for (charIndex = 0; charIndex < (s32)8; charIndex++) gLoadedSaveGame.multiplayerScores[i].playerName[charIndex] = ' ';
  }

  DMA3_FILL32(MAX_COURSE_TIME, gLoadedSaveGame.timeRecords, sizeof(gLoadedSaveGame.timeRecords));

  gLoadedSaveGame.uiLanguage = 1;
  gLoadedSaveGame.language = 0;
  gLoadedSaveGame.timeLimitDisabled = 0;
  gLoadedSaveGame.score = 0;
}
