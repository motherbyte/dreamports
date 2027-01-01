// The player's save written to the cartridge's flash chip, each time in the sector whose turn it is.
#include "core.h"
#include "dma.h"
#include "flash.h"
#include "save.h"
#include "screen.h"
#include "stage.h"
#include "time.h"
#ifndef MATCHING
#include "stack.h"
#endif

#define GAME_MODE_MP_STORY_COOP 5
// what each of the three buttons does, as a sector keeps it
#define BUTTON_JUMPS 1
#define BUTTON_ATTACKS 2
#define BUTTON_TRICKS 4
#define R_BUTTON 0x0100

void m4aSoundVSyncOn(void);

s32 WriteSave(void);
bool16 SaveChanged(void);
s16 FindSaveSector(void);
void PackSaveSector(struct SaveSectorData *sector, struct SaveGame *save);
s32 WriteSaveSector(s16 sectorNum, struct SaveSectorData *sector);

/** WriteSaveSector, 0x08001120: a sector of the chip written and read back, with the sound, the interrupts and the
 *  DMA channels stopped while it is. 0 once it reads back. */
s32 WriteSaveSector(s16 sectorNum, struct SaveSectorData *sector) {
  u16 ie;
  u16 ime;
  u16 dispstat;
  u32 result;

  TIME(0x08001120, 0x08001136, 0x080BA329);
  m4aMPlayAllStop();
  TIME(0x08001138, 0x0800113A, 0x080BA7F9);
  m4aSoundVSyncOff();

  gFlags |= FLAGS_8000;
  ie = REG_READ16(REG_IE);
  ime = REG_READ16(REG_IME);
  dispstat = REG_READ16(REG_DISPSTAT);

  REG_WRITE16(REG_IE, 0);
  REG_WRITE16(REG_IME, 0);
  REG_WRITE16(REG_DISPSTAT, 0);

  gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  DMA_STOP(0);
  DMA_STOP(1);
  DMA_STOP(2);
  DMA_STOP(3);
  TIME(0x0800113C, 0x080011CA, 0x080C6CD9, IW, 0x04000200, 0x04000208, 0x04000004, 0x04000200, 0x04000208, 0x04000004, IW, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE);
#ifndef MATCHING
  // (StartFlashTimer saves the register that holds `ime` here, once under the sector's erasing and then under each
  // byte's writing, and the stack's copy gives no value for a local of two bytes)
  gba_stack_store(-232, ime, 4);
  gba_stack_store(-156, ime, 4);
#endif

  result = ProgramFlashSectorAndVerifyNBytes(sectorNum, sector, sizeof(*sector));

  REG_WRITE16(REG_IE, ie);
  REG_WRITE16(REG_IME, ime);
  REG_WRITE16(REG_DISPSTAT, dispstat);
  TIME(0x080011CC, 0x080011E0, 0x080BA875, IW, 0x04000200, 0x04000208, 0x04000004);

  m4aSoundVSyncOn();

  gFlags &= ~FLAGS_8000;
  TIME(0x080011E2, 0x080011FC, BACK, IW, IW);

  return result;
}

/** PackSaveSector, 0x0800132C: the save as a sector keeps it, one version on from the last, with its checksum. */
void PackSaveSector(struct SaveSectorData *sector, struct SaveGame *save) {
  s16 i;
  s16 j;
  s16 k;

  sector->header.security = SECTOR_SECURITY_NUM;
  sector->header.version += 1;
  sector->playerId = save->playerId;

  TIME(0x0800132C, 0x08001350, 0x08001353, IW, IW, IW, IW, IW);
  for (i = 0; i < PLAYER_NAME_LENGTH; i++) {
    sector->playerName[i] = save->playerName[i];
    TIME(0x08001352, 0x0800136A, i < PLAYER_NAME_LENGTH - 1 ? 0x08001353 : 0x0800136D, IW, IW);
  }

  sector->unk18 = 0;
  sector->unlockedCharacters = save->unlockedCharacters;
  sector->unlockedZones = save->unlockedZones;
  sector->continueZone = save->continueZone;
  sector->unk1C = 0;

  TIME(0x0800136C, 0x08001400, 0x08001403, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  for (i = 0; i < NUM_ZONES; i++) {
    sector->chaoCount[i] = save->chaoCount[i];
    TIME(0x08001402, 0x0800141A, i < NUM_ZONES - 1 ? 0x08001403 : 0x0800141D, IW, IW);
  }
  TIME(0x0800141C, 0x08001420, 0x08001423);
  for (i = 0; i < NUM_ZONES; i++) {
    sector->specialKeys[i] = save->specialKeys[i];
    TIME(0x08001422, 0x08001438, i < NUM_ZONES - 1 ? 0x08001423 : 0x0800143B, IW, IW);
  }
  TIME(0x0800143A, 0x0800143E, 0x08001441);
  for (i = 0; i < 9; i++) {
    sector->unlockedStages[i] = save->unlockedStages[i];
    TIME(0x08001440, 0x08001456, i < 9 - 1 ? 0x08001441 : 0x08001459, IW, IW);
  }
  TIME(0x08001458, 0x08001460, 0x08001463);
  for (i = 0; i < 9; i++) {
    TIME(0x08001462, 0x08001466, 0x08001469);
    for (j = 0; j < 4; j++) {
      sector->collectedMedals[i][j] = save->collectedMedals[i][j];
      TIME(0x08001468, 0x08001482, j < 3 ? 0x08001469 : 0x08001485, IW, IW);
    }
    TIME(0x08001484, 0x08001492, i < 9 - 1 ? 0x08001463 : 0x08001495);
  }

  sector->collectedEmeralds = save->collectedEmeralds;
  sector->unk62 = save->unk34;
  sector->unlockFlags = save->unlockFlags;
  sector->vsWins = save->vsWins;
  sector->vsDraws = save->vsDraws;
  sector->vsLosses = save->vsLosses;
  sector->unk67 = 0;

  TIME(0x08001494, 0x080014D0, 0x080014D3, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  for (i = 0; i < NUM_MULTIPLAYER_SCORES; i++) {
    sector->vsRecords[i].slotFilled = save->vsRecords[i].slotFilled;
    sector->vsRecords[i].wins = save->vsRecords[i].wins;
    sector->vsRecords[i].draws = save->vsRecords[i].draws;
    sector->vsRecords[i].losses = save->vsRecords[i].losses;
    sector->vsRecords[i].playerId = save->vsRecords[i].playerId;
    TIME(0x080014D2, 0x08001520, 0x08001523, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    for (j = 0; j < PLAYER_NAME_LENGTH; j++) {
      sector->vsRecords[i].playerName[j] = save->vsRecords[i].playerName[j];
      TIME(0x08001522, 0x0800153E, j < PLAYER_NAME_LENGTH - 1 ? 0x08001523 : 0x08001541, IW, IW);
    }
    TIME(0x08001540, 0x0800154E, i < NUM_MULTIPLAYER_SCORES - 1 ? 0x080014D3 : 0x08001551);
  }

  TIME(0x08001550, 0x08001550, 0x08001553);
  for (i = 0; i < NUM_ZONES; i++) {
    TIME(0x08001552, 0x0800155E, 0x08001561);
    for (j = 0; j < 4; j++) {
      TIME(0x08001560, 0x0800156C, 0x0800156F);
      for (k = 0; k < 5; k++) {
        sector->timeRecords[i][j][k].character1 = save->timeRecords[i][j][k].character1;
        sector->timeRecords[i][j][k].character2 = save->timeRecords[i][j][k].character2;
        sector->timeRecords[i][j][k].time = save->timeRecords[i][j][k].time;
        TIME(0x0800156E, 0x080015B4, k < 4 ? 0x0800156F : 0x080015B7, IW, IW, IW, IW, IW, IW);
      }
      TIME(0x080015B6, 0x080015C2, j < 3 ? 0x08001561 : 0x080015C5);
    }
    TIME(0x080015C4, 0x080015CC, i < NUM_ZONES - 1 ? 0x08001553 : 0x080015CF);
  }

  // (the sector's three are A's, B's and R's, whatever their names of a new save's say)
  TIME(0x080015CE, 0x080015D8, save->buttonConfig.jump == B_BUTTON ? 0x08001601 : 0x080015DB, IW);
#ifndef MATCHING
  if (save->buttonConfig.jump != B_BUTTON) {
    TIME(0x080015DA, 0x080015DC, save->buttonConfig.jump > B_BUTTON ? 0x080015ED : 0x080015DF);
    if (save->buttonConfig.jump > B_BUTTON) {
      TIME(0x080015EC, 0x080015F2, save->buttonConfig.jump == R_BUTTON ? 0x0800160D : 0x080015F5);
      if (save->buttonConfig.jump != R_BUTTON) TIME(0x080015F4, 0x080015F4, 0x08001615);
    } else {
      TIME(0x080015DE, 0x080015E0, save->buttonConfig.jump == A_BUTTON ? 0x080015F7 : 0x080015E3);
      if (save->buttonConfig.jump != A_BUTTON) TIME(0x080015E2, 0x080015E2, 0x08001615);
    }
  }
#endif
  switch (save->buttonConfig.jump) {
    case A_BUTTON:
      sector->jumpButton = BUTTON_JUMPS;
      TIME(0x080015F6, 0x080015FE, 0x08001615, IW);
      break;
    case B_BUTTON:
      sector->attackButton = BUTTON_JUMPS;
      TIME(0x08001600, 0x08001604, 0x08001611);
      TIME(0x08001610, 0x08001612, 0x08001615, IW);
      break;
    case R_BUTTON:
      sector->trickButton = BUTTON_JUMPS;
      TIME(0x0800160C, 0x0800160E, 0x08001611);
      TIME(0x08001610, 0x08001612, 0x08001615, IW);
      break;
  }
  TIME(0x08001614, 0x0800161C, save->buttonConfig.attack == B_BUTTON ? 0x08001641 : 0x0800161F, IW);
#ifndef MATCHING
  if (save->buttonConfig.attack != B_BUTTON) {
    TIME(0x0800161E, 0x08001620, save->buttonConfig.attack > B_BUTTON ? 0x08001631 : 0x08001623);
    if (save->buttonConfig.attack > B_BUTTON) {
      TIME(0x08001630, 0x08001636, save->buttonConfig.attack == R_BUTTON ? 0x0800164D : 0x08001639);
      if (save->buttonConfig.attack != R_BUTTON) TIME(0x08001638, 0x08001638, 0x08001655);
    } else {
      TIME(0x08001622, 0x08001624, save->buttonConfig.attack == A_BUTTON ? 0x0800163B : 0x08001627);
      if (save->buttonConfig.attack != A_BUTTON) TIME(0x08001626, 0x08001626, 0x08001655);
    }
  }
#endif
  switch (save->buttonConfig.attack) {
    case A_BUTTON:
      sector->jumpButton = BUTTON_ATTACKS;
      TIME(0x0800163A, 0x0800163E, 0x0800164F);
      TIME(0x0800164E, 0x08001652, 0x08001655, IW);
      break;
    case B_BUTTON:
      sector->attackButton = BUTTON_ATTACKS;
      TIME(0x08001640, 0x08001646, 0x08001655, IW);
      break;
    case R_BUTTON:
      sector->trickButton = BUTTON_ATTACKS;
      TIME(0x0800164C, 0x0800164C, 0x0800164F);
      TIME(0x0800164E, 0x08001652, 0x08001655, IW);
      break;
  }
  TIME(0x08001654, 0x08001660, save->buttonConfig.trick == B_BUTTON ? 0x0800167F : 0x08001663, IW);
#ifndef MATCHING
  if (save->buttonConfig.trick != B_BUTTON) {
    TIME(0x08001662, 0x08001664, save->buttonConfig.trick > B_BUTTON ? 0x08001671 : 0x08001667);
    if (save->buttonConfig.trick > B_BUTTON) {
      TIME(0x08001670, 0x08001676, save->buttonConfig.trick == R_BUTTON ? 0x08001689 : 0x08001679);
      if (save->buttonConfig.trick != R_BUTTON) TIME(0x08001678, 0x08001678, 0x08001691);
    } else {
      TIME(0x08001666, 0x08001668, save->buttonConfig.trick == A_BUTTON ? 0x0800167B : 0x0800166B);
      if (save->buttonConfig.trick != A_BUTTON) TIME(0x0800166A, 0x0800166A, 0x08001691);
    }
  }
#endif
  switch (save->buttonConfig.trick) {
    case A_BUTTON:
      sector->jumpButton = BUTTON_TRICKS;
      TIME(0x0800167A, 0x0800167C, 0x0800168D);
      TIME(0x0800168C, 0x0800168E, 0x08001691, IW);
      break;
    case B_BUTTON:
      sector->attackButton = BUTTON_TRICKS;
      TIME(0x0800167E, 0x08001682, 0x0800168D);
      TIME(0x0800168C, 0x0800168E, 0x08001691, IW);
      break;
    case R_BUTTON:
      sector->trickButton = BUTTON_TRICKS;
      TIME(0x08001688, 0x0800168A, 0x0800168D);
      TIME(0x0800168C, 0x0800168E, 0x08001691, IW);
      break;
  }

  sector->difficulty = save->difficulty;
  sector->disableTimeLimit = save->disableTimeLimit;
  sector->language = save->language;
  sector->unk367 = 0;
  TIME(0x08001690, 0x080016C0, 0x0800212D, IW, IW, IW, IW, IW, IW, IW);
  sector->checksum = GetSaveSectorChecksum(sector);
  TIME(0x080016C2, 0x080016D8, BACK, IW);
}

/** FindSaveSector, 0x08001A90: the sector to write next: the first with no save of this game, or the one with the
 *  oldest. -1 when the cartridge has no flash chip. */
s16 FindSaveSector(void) {
  struct SaveSectorHeader headers[NUM_SAVE_SECTORS];
  s16 i;
  s16 found;
  u32 oldest;
  u32 newest;

  newest = 0;
  oldest = -1U;
  found = -1;

  TIME(0x08001A90, 0x08001AB6, !(gFlags & FLAGS_NO_FLASH_MEMORY) ? 0x08001AC5 : 0x08001AB9, IW);
#ifndef MATCHING
  if (gFlags & FLAGS_NO_FLASH_MEMORY) {
    TIME(0x08001AB8, 0x08001ABA, 0x08001B4B);
    TIME(0x08001B4A, 0x08001B58, BACK);
  }
#endif
  if (gFlags & FLAGS_NO_FLASH_MEMORY) return -1;
  TIME(0x08001AC4, 0x08001AC4, 0x08001AC7);

  for (i = 0; i < NUM_SAVE_SECTORS; i++) {
    TIME(0x08001AC6, 0x08001ADC, 0x080C6A99);
    ReadFlash(i, 0, &headers[i], sizeof(headers[0]));
    TIME(0x08001ADE, 0x08001AE4, headers[i].security != SECTOR_SECURITY_NUM ? 0x08001B15 : 0x08001AE7, IW);
#ifndef MATCHING
    if (headers[i].security != SECTOR_SECURITY_NUM) {
      TIME(0x08001B14, 0x08001B16, 0x08001B4B);
      TIME(0x08001B4A, 0x08001B58, BACK);
    }
#endif
    if (headers[i].security != SECTOR_SECURITY_NUM) return i;
    TIME(0x08001AE6, 0x08001AEE, headers[i].version <= newest ? 0x08001AF3 : 0x08001AF1, IW);
#ifndef MATCHING
    if (headers[i].version > newest) TIME(0x08001AF0, 0x08001AF0, 0x08001AF3);
#endif
    if (headers[i].version > newest) newest = headers[i].version;
    TIME(0x08001AF2, 0x08001AF4, headers[i].version >= oldest ? 0x08001AFB : 0x08001AF7);
    if (headers[i].version < oldest) {
      oldest = headers[i].version;
      found = i;
      TIME(0x08001AF6, 0x08001AF8, 0x08001AFB);
    }
    TIME(0x08001AFA, 0x08001B04, i < NUM_SAVE_SECTORS - 1 ? 0x08001AC7 : 0x08001B07);
  }
  TIME(0x08001B06, 0x08001B0C, newest == (u32)-1 ? 0x08001B19 : 0x08001B0F);

  if (newest != (u32)-1) {
    TIME(0x08001B0E, 0x08001B0E, 0x08001B45);
    TIME(0x08001B44, 0x08001B48, 0x08001B4B);
    TIME(0x08001B4A, 0x08001B58, BACK);
    return found;
  } else {
    // (the count has come round: the oldest is the lowest of those from before it did)
    oldest = newest;
    TIME(0x08001B18, 0x08001B1E, 0x08001B21);
    for (i = 0; i < NUM_SAVE_SECTORS; i++) {
      TIME(0x08001B20, 0x08001B2A, headers[i].version <= (u32)-0x100 ? 0x08001B37 : 0x08001B2D, IW);
#ifndef MATCHING
      if (headers[i].version > (u32)-0x100) TIME(0x08001B2C, 0x08001B2E, headers[i].version > oldest ? 0x08001B37 : 0x08001B31);
#endif
      if (headers[i].version > (u32)-0x100 && headers[i].version <= oldest) {
        oldest = headers[i].version;
        found = i;
        TIME(0x08001B30, 0x08001B34, 0x08001B37);
      }
      TIME(0x08001B36, 0x08001B42, i < NUM_SAVE_SECTORS - 1 ? 0x08001B21 : 0x08001B45);
    }
  }
  TIME(0x08001B44, 0x08001B48, 0x08001B4B);
  TIME(0x08001B4A, 0x08001B58, BACK);
  return found;
}

/** SaveIfChanged, 0x08001E58: the save written if it isn't as it was last written. Only the first of two who play the
 *  story together has it written. */
s32 SaveIfChanged(void) {
#ifndef MATCHING
  TIME(0x08001E58, 0x08001E60, gStageData.gameMode != GAME_MODE_MP_STORY_COOP ? 0x08001E69 : 0x08001E63, IW);
  if (gStageData.gameMode == GAME_MODE_MP_STORY_COOP) TIME(0x08001E62, 0x08001E66, gStageData.playerIndex != 0 ? 0x08001E7D : 0x08001E69, IW);
#endif
  if (gStageData.gameMode != GAME_MODE_MP_STORY_COOP || gStageData.playerIndex == 0) {
    TIME(0x08001E68, 0x08001E6A, 0x080020F1);
    if (SaveChanged()) {
      s32 result;
      TIME(0x08001E6C, 0x08001E70, 0x08001E73);
      TIME(0x08001E72, 0x08001E74, 0x08001FD5);
      result = WriteSave();
      TIME(0x08001E76, 0x08001E76, 0x08001E7F);
      TIME(0x08001E7E, 0x08001E80, BACK);
      return result;
    }
    TIME(0x08001E6C, 0x08001E70, 0x08001E7D);
  }
  TIME(0x08001E7C, 0x08001E7C, 0x08001E7F);
  TIME(0x08001E7E, 0x08001E80, BACK);
  return 0;
}

/** WriteSave, 0x08001FD4: the save put right, kept as the last written, and written. */
s32 WriteSave(void) {
  struct SaveGame *save = &gLoadedSaveGame;
  struct SaveGame *written = &gLastWrittenSaveGame;
  struct SaveSectorData *sector = &gSaveSectorData;

  TIME(0x08001FD4, 0x08001FE0, 0x08000D69);
  ValidateSave(save);
  TIME(0x08001FE2, 0x08001FEA, 0x080C7199);
  CpuCopy32(save, written, sizeof(struct SaveGame));
  TIME(0x080C719A, 0x080C719A, BACK);
  TIME(0x08001FEC, 0x08001FF2, 0x0800132D);
  PackSaveSector(sector, written);
  TIME(0x08001FF4, 0x08001FF6, 0x08001A91);
  {
    s16 sectorNum = FindSaveSector();
    TIME(0x08001FF8, 0x08001FFE, sectorNum < 0 ? 0x08002019 : 0x08002001);
    if (sectorNum < 0) {
      TIME(0x08002018, 0x0800201A, 0x0800201D);
      TIME(0x0800201C, 0x08002020, BACK);
      return -1;
    } else {
      s32 result;
      TIME(0x08002000, 0x08002004, 0x08001121);
      result = WriteSaveSector(sectorNum, sector);
      TIME(0x08002006, 0x08002006, 0x0800201D);
      TIME(0x0800201C, 0x08002020, BACK);
      return result;
    }
  }
}

/** SaveChanged, 0x080020F0: whether the save is other than it was last written. */
bool16 SaveChanged(void) {
  u16 *now = (u16 *)&gLoadedSaveGame;
  u16 *written = (u16 *)&gLastWrittenSaveGame;
  s16 i = 0;
  s32 size = sizeof(struct SaveGame) / sizeof(u16);

  TIME(0x080020F0, 0x080020FA, 0x080020FD);
  for (; i < size; i++, now++, written++) {
    TIME(0x080020FC, 0x08002102, *now == *written ? 0x08002111 : 0x08002105, IW, IW);
#ifndef MATCHING
    if (*now != *written) {
      TIME(0x08002104, 0x08002106, 0x08002127);
      TIME(0x08002126, 0x0800212A, BACK);
    }
#endif
    if (*now != *written) return 1;
    TIME(0x08002110, 0x08002122, i + 1 < size ? 0x080020FD : 0x08002125);
  }
  TIME(0x08002124, 0x08002124, 0x08002127);
  TIME(0x08002126, 0x0800212A, BACK);
  return 0;
}
