// The player's save, before any is read: an empty one, and whether the cartridge has one.
#include "core.h"
#include "save.h"
#include "keys.h"
#include "malloc.h"
#include "flash.h"
#include "time_memset.h"

void *memset(void *at, int value, u32 size);
void *EwramMalloc(u32 size);

void GenerateNewSaveGame(struct SaveGame *save);
void InitSaveGameSectorData(struct SaveSectorData *save);

/** GenerateNewSaveGame, 0x080717EC: a save nobody has played: English, Sonic alone, and no time under ten minutes. */
void GenerateNewSaveGame(struct SaveGame *save) {
  s16 i, *record;
  struct MultiplayerScore *score;
  struct ButtonConfig *buttons;

#ifndef MATCHING
  u32 at = (u32)save;
#endif

  TIME(0x080717EC, 0x080717F8, 0x080979A5);
  memset(save, 0, sizeof(struct SaveGame));
  TIME_MEMSET(save, sizeof(struct SaveGame));

  save->id = 0;
  save->unlockedCharacters = 1 << SONIC;
  save->difficultyLevel = 0;
  save->timeLimitDisabled = 0;
  save->language = LANG_ENGLISH;
  save->playerName[0] = PLAYER_NAME_END;

  buttons = &save->buttonConfig;
  buttons->jump = A_BUTTON;
  buttons->attack = B_BUTTON;
  buttons->trick = R_BUTTON;
  TIME(0x080717FA, 0x08071826, 0x08071829, at, at, at, at, at, at, at, at, at);

  record = (void *)save->timeRecords.table;
  for (i = 0; i < NUM_TIME_RECORDS; i++, record++) {
    *record = (s16)MAX_COURSE_TIME;
    TIME(0x08071828, 0x0807183A, i + 1 < NUM_TIME_RECORDS ? 0x08071829 : 0x0807183D, at);
  }

  save->multiplayerWins = 0;
  save->multiplayerLoses = 0;
  save->multiplayerDraws = 0;
  TIME(0x0807183C, 0x08071850, 0x08071853, at, at, at);

  score = save->multiplayerScores;
  for (i = 0; i < NUM_MULTIPLAYER_SCORES; i++, score++) {
    score->slotFilled = FALSE;
    score->wins = 0;
    score->losses = 0;
    score->draws = 0;
    score->playerName[0] = PLAYER_NAME_END;
    TIME(0x08071852, 0x08071870, i + 1 < NUM_MULTIPLAYER_SCORES ? 0x08071853 : 0x08071873, at, at, at, at, at, at);
  }

  save->score = 0;
  save->completedCharacters[AMY] = FALSE;
  save->extraZoneStatus = 0;
  save->extraEndingCreditsPlayed = FALSE;
  save->completedCharacters[SONIC] = FALSE;
  save->completedCharacters[CREAM] = FALSE;
  save->completedCharacters[TAILS] = FALSE;
  save->completedCharacters[KNUCKLES] = FALSE;
  TIME(0x08071872, 0x0807188E, BACK, at, at, at, at, at, at, at, at);
}

/** InitSaveGameSectorData, 0x08071898: the same, as a sector of the flash chip has it. */
void InitSaveGameSectorData(struct SaveSectorData *save) {
  s16 i, *record;
  struct MultiplayerScore *score;

#ifndef MATCHING
  u32 at = (u32)save;
#endif

  TIME(0x08071898, 0x080718A4, 0x080979A5);
  memset(save, 0, sizeof(struct SaveSectorData));
  TIME_MEMSET(save, sizeof(struct SaveSectorData));

  save->header.security = SECTOR_SECURITY_NUM;
  save->header.version = 0;
  save->unk8 = 0;
  save->playerName[0] = PLAYER_NAME_END;
  save->language = LANG_ENGLISH;
  save->unlocks = 0;
  save->completions = 0;
  save->gamePlayOptions = 0;
  save->jumpControl = 1;
  save->attackControl = 2;
  save->trickControl = 4;
  save->multiplayerWins = 0;
  save->multiplayerLoses = 0;
  save->multiplayerDraws = 0;
  TIME(0x080718A6, 0x080718E2, 0x080718E5, at, at, at, at, at, at, at, at, at, at, at, at, at, at);

  record = (s16 *)save->timeRecords.table;
  for (i = 0; i < NUM_TIME_RECORDS; i++, record++) {
    *record = (s16)MAX_COURSE_TIME;
    TIME(0x080718E4, 0x080718F6, i + 1 < NUM_TIME_RECORDS ? 0x080718E5 : 0x080718F9, at);
  }
  TIME(0x080718F8, 0x08071904, 0x08071907);

  score = save->multiplayerScores;
  for (i = 0; i < NUM_MULTIPLAYER_SCORES; i++, score++) {
    score->slotFilled = FALSE;
    score->wins = 0;
    score->losses = 0;
    score->draws = 0;
    score->playerName[0] = PLAYER_NAME_END;
    TIME(0x08071906, 0x08071924, i + 1 < NUM_MULTIPLAYER_SCORES ? 0x08071907 : 0x08071927, at, at, at, at, at, at);
  }

  save->score = 0;
  TIME(0x08071926, 0x08071934, BACK, at);
}

/** SaveInit, 0x080723C4: room for the save, a copy of it as last written and a sector, each made empty. */
void SaveInit(void) {
  TIME(0x080723C4, 0x080723D6, 0x08007B41);
  gLoadedSaveGame = EwramMalloc(sizeof(struct SaveGame));
  TIME(0x080723D8, 0x080723E2, 0x08007B41, IW);
  gLastWrittenSaveGame = EwramMalloc(sizeof(struct SaveGame));
  TIME(0x080723E4, 0x080723EC, 0x08007B41, IW);
  gSaveSectorDataBuffer = EwramMalloc(sizeof(struct SaveSectorData));

  TIME(0x080723EE, 0x080723F6, 0x080717ED, IW, IW);
  GenerateNewSaveGame(gLoadedSaveGame);
  TIME(0x080723F8, 0x080723FC, 0x080717ED, IW);
  GenerateNewSaveGame(gLastWrittenSaveGame);
  TIME(0x080723FE, 0x08072402, 0x08071899, IW);
  InitSaveGameSectorData(gSaveSectorDataBuffer);
  TIME(0x08072404, 0x0807240C, BACK);
}

/** SaveGameExists, 0x0807241C: whether any sector of the flash chip starts as one of this game's does. */
bool16 SaveGameExists(void) {
  struct SaveSectorHeader sectors[16];
  s16 i;

  TIME(0x0807241C, 0x0807242C, (gFlags & FLAGS_NO_FLASH_MEMORY) ? 0x0807242F : 0x08072439, IW);
  if (gFlags & FLAGS_NO_FLASH_MEMORY) {
    TIME(0x0807242E, 0x0807242E, 0x08072465);
    TIME(0x08072464, 0x08072464, 0x08072467);
    TIME(0x08072466, 0x0807246C, BACK);
    return FALSE;
  }
  TIME(0x08072438, 0x08072438, 0x0807243B);

  for (i = 0; i < NUM_SAVE_SECTORS; i++) {
    TIME(0x0807243A, 0x0807244E, 0x08096A15);
    ReadFlash(i, 0, &sectors[i], sizeof(struct SaveSectorHeader));
#ifndef MATCHING
    bool32 ours = sectors[i].security == SECTOR_SECURITY_NUM;  // as an array a macro names stays off the console's stack
    TIME(0x08072450, 0x08072456, ours ? 0x08072435 : 0x08072459, IW);
#endif
    if (sectors[i].security == SECTOR_SECURITY_NUM) {
      TIME(0x08072434, 0x08072436, 0x08072467);
      TIME(0x08072466, 0x0807246C, BACK);
      return TRUE;
    }
    TIME(0x08072458, 0x08072462, i + 1 < NUM_SAVE_SECTORS ? 0x0807243B : 0x08072465);
  }
  TIME(0x08072464, 0x08072464, 0x08072467);
  TIME(0x08072466, 0x0807246C, BACK);
  return FALSE;
}
