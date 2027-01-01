// The player's save: a new one, one put right, and whether the cartridge has one.
#include "core.h"
#include "flash.h"
#include "keys.h"
#include "save.h"
#include "time.h"

/** ClearSave, 0x08000974: a new player's save, with the number `playerId`, no name, Sonic and Tails and the
 *  first zone. */
void ClearSave(struct SaveGame *save, u32 playerId) {
  s16 i, j;

  save->playerId = playerId;
  TIME(0x08000974, 0x0800098A, 0x0800098D, IW);
  for (i = 0; i < PLAYER_NAME_LENGTH; i++) {
    save->playerName[i] = -1;
    TIME(0x0800098C, 0x080009A4, i < PLAYER_NAME_LENGTH - 1 ? 0x0800098D : 0x080009A7, IW, IW);
  }

  save->unlockedCharacters = NEWGAME_CHARACTERS;
  save->unlockedZones = 1;
  save->continueZone = 0;

  TIME(0x080009A6, 0x080009F4, 0x080009F7, IW, IW, IW);
  for (i = 0; i < NUM_ZONES; i++) {
    save->chaoCount[i] = 0;
    TIME(0x080009F6, 0x08000A0A, i < NUM_ZONES - 1 ? 0x080009F7 : 0x08000A0D, IW);
  }
  TIME(0x08000A0C, 0x08000A10, 0x08000A13);
  for (i = 0; i < NUM_ZONES; i++) {
    save->specialKeys[i] = 0;
    TIME(0x08000A12, 0x08000A24, i < NUM_ZONES - 1 ? 0x08000A13 : 0x08000A27, IW);
  }
  TIME(0x08000A26, 0x08000A2A, 0x08000A2D);
  for (i = 0; i < 9; i++) {
    u8 *stages = (u8 *)save->unlockedStages;
    stages[i] = 0;
    TIME(0x08000A2C, 0x08000A3E, i < 8 ? 0x08000A2D : 0x08000A41, IW);
  }

  save->collectedEmeralds = 0;
  save->unlockFlags = 0;
  save->unk34 = 0;
  save->unk36 = 2;
  save->unk5B = 0;
  save->unk5C = 0;
  save->unk5D = 0;
  save->vsWins = 0;
  save->vsLosses = 0;
  save->vsDraws = 0;

  {
    // (the races' results are always the played save's, whichever this one is)
    struct VsRecord *record = &gLoadedSaveGame.vsRecords[0];
    TIME(0x08000A40, 0x08000A70, 0x08000A73, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    for (i = 0; i < NUM_MULTIPLAYER_SCORES; i++, record++) {
      record->slotFilled = FALSE;
      record->wins = 0;
      record->losses = 0;
      record->draws = 0;
      record->playerId = 0;
      TIME(0x08000A72, 0x08000A84, 0x08000A87, IW, IW, IW, IW, IW);
      for (j = 0; j < PLAYER_NAME_LENGTH; j++) {
        record->playerName[j] = 0;
        TIME(0x08000A86, 0x08000A9A, j < PLAYER_NAME_LENGTH - 1 ? 0x08000A87 : 0x08000A9D, IW);
      }
      TIME(0x08000A9C, 0x08000AAC, i < NUM_MULTIPLAYER_SCORES - 1 ? 0x08000A73 : 0x08000AAF);
    }
  }

  {
    struct TimeRecord *record = &save->timeRecords[0][0][0];
    TIME(0x08000AAE, 0x08000AB8, 0x08000ABB);
    for (i = 0; i < (u16)(sizeof(save->timeRecords) / sizeof(struct TimeRecord)); i++, record++) {
      record->character1 = PLAYERCHAR_NONE;
      record->character2 = PLAYERCHAR_NONE;
      record->time = MAX_COURSE_TIME;
      TIME(0x08000ABA, 0x08000AD8, i < NUM_ZONES * 4 * 5 - 1 ? 0x08000ABB : 0x08000ADB, IW, IW, IW, IW, IW);
    }
  }

  TIME(0x08000ADA, 0x08000ADE, 0x08000AE1);
  for (i = 0; i < 9; i++) {
    TIME(0x08000AE0, 0x08000AE4, 0x08000AE7);
    for (j = 0; j < 4; j++) {
      save->collectedMedals[i][j] = 0;
      TIME(0x08000AE6, 0x08000AFA, j < 3 ? 0x08000AE7 : 0x08000AFD, IW);
    }
    TIME(0x08000AFC, 0x08000B08, i < 8 ? 0x08000AE1 : 0x08000B0B);
  }

  save->buttonConfig.jump = A_BUTTON;
  save->buttonConfig.attack = B_BUTTON;
  save->buttonConfig.trick = R_BUTTON;

  save->difficulty = 0;
  save->disableTimeLimit = FALSE;
  save->language = LANG_ENGLISH;

  TIME(0x08000B0A, 0x08000B42, 0x08000D69, IW, IW, IW, IW, IW, IW);
  ValidateSave(save);
  TIME(0x08000B44, 0x08000B52, BACK);
}

/** ValidateSave, 0x08000D68: every value of the save that can't be one of the game's own made one that can. */
void ValidateSave(struct SaveGame *save) {
  s16 i, j, k;
  bool32 wrongButtons = FALSE;

  TIME(0x08000D68, 0x08000D82, 0x08000D85);
  for (i = 0; i < PLAYER_NAME_LENGTH; i++) {
#ifndef MATCHING
    int wrong = save->playerName[i] >= NUM_NAME_LETTERS;
    TIME(0x08000D84, 0x08000D8E, wrong ? 0x08000D91 : 0x08000D97, IW);
    if (wrong) TIME(0x08000D90, 0x08000D92, save->playerName[i] == PLAYER_NAME_END ? 0x08000D97 : 0x08000D95);
#endif
    if (save->playerName[i] >= NUM_NAME_LETTERS && save->playerName[i] != PLAYER_NAME_END) {
      save->playerName[i] = 0xF1;
      TIME(0x08000D94, 0x08000D94, 0x08000D97, IW);
    }
    TIME(0x08000D96, 0x08000DA4, i < PLAYER_NAME_LENGTH - 1 ? 0x08000D85 : 0x08000DA7);
  }

  save->unlockedCharacters &= ALL_CHARACTERS;
  TIME(0x08000DA6, 0x08000DB2, save->unlockedZones > NUM_ZONES_UNLOCKED ? 0x08000DB5 : 0x08000DB9, IW, IW, IW);
  if (save->unlockedZones > NUM_ZONES_UNLOCKED) {
    save->unlockedZones = NUM_ZONES_UNLOCKED;
    TIME(0x08000DB4, 0x08000DB6, 0x08000DB9, IW);
  }
  TIME(0x08000DB8, 0x08000DBC, save->continueZone > NUM_ZONES - 1 ? 0x08000DBF : 0x08000DC3, IW);
  if (save->continueZone > NUM_ZONES - 1) {
    save->continueZone = 0;
    TIME(0x08000DBE, 0x08000DC0, 0x08000DC3, IW);
  }

  TIME(0x08000DC2, 0x08000DF8, 0x08000DFB);
  for (i = 0; i < NUM_ZONES; i++) {
    save->chaoCount[i] &= 0x3FF;
    TIME(0x08000DFA, 0x08000E14, i < NUM_ZONES - 1 ? 0x08000DFB : 0x08000E17, IW, IW);
  }
  TIME(0x08000E16, 0x08000E1A, 0x08000E1D);
  for (i = 0; i < 9; i++) {
    save->unlockedStages[i] &= 0x7F;
    TIME(0x08000E1C, 0x08000E34, i < 8 ? 0x08000E1D : 0x08000E37, IW, IW);
  }

  save->collectedEmeralds &= 0x7F;
  save->unlockFlags &= 0x07;
  save->unk34 &= 0x0031;

  save->unk5B = 0;
  save->unk5C = 0;
  save->unk5D = 0;
  save->unk63 = 0;
  TIME(0x08000E36, 0x08000E6E, 0x08000E71, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);

  for (i = 0; i < NUM_MULTIPLAYER_SCORES; i++) {
    TIME(0x08000E70, 0x08000E7A, 0x08000E7D);
    for (j = 0; j < PLAYER_NAME_LENGTH; j++) {
#ifndef MATCHING
      int wrong = !(save->vsRecords[i].playerName[j] < NUM_NAME_LETTERS);
      TIME(0x08000E7C, 0x08000E88, wrong ? 0x08000E8B : 0x08000E93, IW);
      if (wrong) TIME(0x08000E8A, 0x08000E8C, save->vsRecords[i].playerName[j] == PLAYER_NAME_END ? 0x08000E93 : 0x08000E8F);
#endif
      if (!(save->vsRecords[i].playerName[j] < NUM_NAME_LETTERS) && save->vsRecords[i].playerName[j] != PLAYER_NAME_END) {
        save->vsRecords[i].playerName[j] = 0xF1;
        TIME(0x08000E8E, 0x08000E90, 0x08000E93, IW);
      }
      TIME(0x08000E92, 0x08000EA0, j < PLAYER_NAME_LENGTH - 1 ? 0x08000E7D : 0x08000EA3);
    }
    TIME(0x08000EA2, 0x08000EB6, save->vsRecords[i].slotFilled > 1 ? 0x08000EB9 : 0x08000EBD, IW);
    if (save->vsRecords[i].slotFilled > 1) {
      save->vsRecords[i].slotFilled = 1;
      TIME(0x08000EB8, 0x08000EBA, 0x08000EBD, IW);
    }
    TIME(0x08000EBC, 0x08000EC6, i < NUM_MULTIPLAYER_SCORES - 1 ? 0x08000E71 : 0x08000EC9);
  }

  TIME(0x08000EC8, 0x08000ED0, 0x08000ED3);
  for (i = 0; i < NUM_ZONES; i++) {
    TIME(0x08000ED2, 0x08000EDE, 0x08000EE1);
    for (j = 0; j < 4; j++) {
      TIME(0x08000EE0, 0x08000EEC, 0x08000EEF);
      for (k = 0; k < 5; k++) {
        TIME(0x08000EEE, 0x08000F04, save->timeRecords[i][j][k].character1 < 5 ? 0x08000F0D : 0x08000F07, IW);
        if (!(save->timeRecords[i][j][k].character1 < 5)) {
          save->timeRecords[i][j][k].character1 = PLAYERCHAR_NONE;
          TIME(0x08000F06, 0x08000F0A, 0x08000F0D, IW);
        }
        TIME(0x08000F0C, 0x08000F14, save->timeRecords[i][j][k].character2 < 5 ? 0x08000F1D : 0x08000F17, IW);
        if (!(save->timeRecords[i][j][k].character2 < 5)) {
          save->timeRecords[i][j][k].character2 = PLAYERCHAR_NONE;
          TIME(0x08000F16, 0x08000F1A, 0x08000F1D, IW);
        }
        TIME(0x08000F1C, 0x08000F2A, save->timeRecords[i][j][k].time <= MAX_COURSE_TIME ? 0x08000F2F : 0x08000F2D, IW);
        if (!(save->timeRecords[i][j][k].time <= MAX_COURSE_TIME)) {
          save->timeRecords[i][j][k].time = MAX_COURSE_TIME;
          TIME(0x08000F2C, 0x08000F2C, 0x08000F2F, IW);
        }
        TIME(0x08000F2E, 0x08000F38, k < 4 ? 0x08000EEF : 0x08000F3B);
      }
      TIME(0x08000F3A, 0x08000F46, j < 3 ? 0x08000EE1 : 0x08000F49);
    }
    TIME(0x08000F48, 0x08000F50, i < NUM_ZONES - 1 ? 0x08000ED3 : 0x08000F53);
  }

#ifndef MATCHING
  TIME(0x08000F52, 0x08000F62, (u16)(save->buttonConfig.jump - 1) > 1 ? 0x08000F65 : 0x08000F71, IW);
  if ((u16)(save->buttonConfig.jump - 1) > 1) TIME(0x08000F64, 0x08000F6A, save->buttonConfig.jump != R_BUTTON ? 0x08000F6D : 0x08000F71);
#endif
  if ((u16)(save->buttonConfig.jump - 1) > 1 && save->buttonConfig.jump != R_BUTTON) {
    wrongButtons = TRUE;
    TIME(0x08000F6C, 0x08000F6E, 0x08000F71);
  }
#ifndef MATCHING
  TIME(0x08000F70, 0x08000F7E, (u16)(save->buttonConfig.attack - 1) > 1 ? 0x08000F81 : 0x08000F8D, IW);
  if ((u16)(save->buttonConfig.attack - 1) > 1) TIME(0x08000F80, 0x08000F86, save->buttonConfig.attack != R_BUTTON ? 0x08000F89 : 0x08000F8D);
#endif
  if ((u16)(save->buttonConfig.attack - 1) > 1 && save->buttonConfig.attack != R_BUTTON) {
    wrongButtons = TRUE;
    TIME(0x08000F88, 0x08000F8A, 0x08000F8D);
  }
#ifndef MATCHING
  TIME(0x08000F8C, 0x08000F9C, (u16)(save->buttonConfig.trick - 1) > 1 ? 0x08000F9F : 0x08000FAB, IW);
  if ((u16)(save->buttonConfig.trick - 1) > 1) TIME(0x08000F9E, 0x08000FA4, save->buttonConfig.trick != R_BUTTON ? 0x08000FA7 : 0x08000FAB);
#endif
  if ((u16)(save->buttonConfig.trick - 1) > 1 && save->buttonConfig.trick != R_BUTTON) {
    wrongButtons = TRUE;
    TIME(0x08000FA6, 0x08000FA8, 0x08000FAB);
  }
  TIME(0x08000FAA, 0x08000FC8, (u16)(save->buttonConfig.jump | save->buttonConfig.attack | save->buttonConfig.trick) != (A_BUTTON | B_BUTTON | R_BUTTON) ? 0x08000FCB : 0x08000FCF, IW, IW, IW);
  if ((u16)(save->buttonConfig.jump | save->buttonConfig.attack | save->buttonConfig.trick) != (A_BUTTON | B_BUTTON | R_BUTTON)) {
    wrongButtons = TRUE;
    TIME(0x08000FCA, 0x08000FCC, 0x08000FCF);
  }

  TIME(0x08000FCE, 0x08000FD2, wrongButtons ? 0x08000FD5 : 0x08000FE1);
  if (wrongButtons) {
    save->buttonConfig.jump = A_BUTTON;
    save->buttonConfig.attack = B_BUTTON;
    save->buttonConfig.trick = R_BUTTON;
    TIME(0x08000FD4, 0x08000FDE, 0x08000FE1, IW, IW, IW);
  }

  TIME(0x08000FE0, 0x08000FEA, save->difficulty > 2 ? 0x08000FED : 0x08000FF1, IW);
  if (save->difficulty > 2) {
    save->difficulty = 0;
    TIME(0x08000FEC, 0x08000FEE, 0x08000FF1, IW);
  }
  TIME(0x08000FF0, 0x08000FF8, save->disableTimeLimit > 1 ? 0x08000FFB : 0x08000FFF, IW);
  if (save->disableTimeLimit > 1) {
    save->disableTimeLimit = 0;
    TIME(0x08000FFA, 0x08000FFC, 0x08000FFF, IW);
  }
  TIME(0x08000FFE, 0x08001006, save->language > NUM_LANGUAGES - 1 ? 0x08001009 : 0x0800100D, IW);
  if (save->language > NUM_LANGUAGES - 1) {
    save->language = LANG_ENGLISH;
    TIME(0x08001008, 0x0800100A, 0x0800100D, IW);
  }
  TIME(0x0800100C, 0x0800101A, BACK);
}

/** ValidateSaveSector, 0x08001040: a sector with a new player's save, as the cartridge's flash chip keeps it. */
void ValidateSaveSector(struct SaveSectorData *sector, u32 playerId) {
  s16 i;

  TIME(0x08001040, 0x08001054, 0x080C7199);
  CpuFill32(0, sector, sizeof(struct SaveSectorData));
  TIME(0x080C719A, 0x080C719A, BACK);

  sector->header.security = SECTOR_SECURITY_NUM;
  sector->playerId = playerId;
  TIME(0x08001056, 0x08001064, 0x08001067, IW, IW);
  for (i = 0; i < PLAYER_NAME_LENGTH; i++) {
    sector->playerName[i] = PLAYER_NAME_END;
    TIME(0x08001066, 0x0800107E, i < PLAYER_NAME_LENGTH - 1 ? 0x08001067 : 0x08001081, IW, IW);
  }

  sector->unk18 = 0;
  sector->unlockedCharacters = NEWGAME_CHARACTERS;
  sector->unlockedZones = 1;
  sector->continueZone = 0;
  sector->unk1C = 0;

  {
    struct TimeRecord *record = &sector->timeRecords[0][0][0];
    TIME(0x08001080, 0x0800109A, 0x0800109D, IW, IW, IW, IW, IW);
    for (i = 0; i < NUM_ZONES * 4 * 5; i++, record++) {
      record->character1 = PLAYERCHAR_NONE;
      record->character2 = PLAYERCHAR_NONE;
      record->time = MAX_COURSE_TIME;
      TIME(0x0800109C, 0x080010BA, i < NUM_ZONES * 4 * 5 - 1 ? 0x0800109D : 0x080010BD, IW, IW, IW, IW, IW);
    }
  }

  sector->jumpButton = A_BUTTON;
  sector->attackButton = B_BUTTON;
  sector->trickButton = R_BUTTON >> 6;

  sector->difficulty = 0;
  sector->disableTimeLimit = 0;
  sector->language = LANG_ENGLISH;

  TIME(0x080010BC, 0x080010F0, 0x0800212D, IW, IW, IW, IW, IW, IW);
  sector->checksum = GetSaveSectorChecksum(sector);
  TIME(0x080010F2, 0x08001100, BACK, IW);
}

/** NewSaveGame, 0x08001DDC: a new player's save in both of the game's own and in the sector it writes. */
void NewSaveGame(u32 playerId) {
  TIME(0x08001DDC, 0x08001DE6, 0x08000975);
  ClearSave(&gLoadedSaveGame, playerId);
  TIME(0x08001DE8, 0x08001DEE, 0x08000975);
  ClearSave(&gLastWrittenSaveGame, playerId);
  TIME(0x08001DF0, 0x08001DF6, 0x08001041);
  ValidateSaveSector(&gSaveSectorData, playerId);
  TIME(0x08001DF8, 0x08001DFC, BACK);
}

/** SaveGameExists, 0x08001E94: whether any of the flash chip's sectors has a save of this game. */
bool16 SaveGameExists(void) {
  struct SaveSectorHeader headers[NUM_SAVE_SECTORS];
  s16 i;

  TIME(0x08001E94, 0x08001EA4, (gFlags & FLAGS_NO_FLASH_MEMORY) ? 0x08001EA7 : 0x08001EB1, IW);
  if (gFlags & FLAGS_NO_FLASH_MEMORY) {
    TIME(0x08001EA6, 0x08001EA6, 0x08001EDD);
    TIME(0x08001EDC, 0x08001EE4, BACK);
    return FALSE;
  }
  TIME(0x08001EB0, 0x08001EB0, 0x08001EB3);

  for (i = 0; i < NUM_SAVE_SECTORS; i++) {
    TIME(0x08001EB2, 0x08001EC6, 0x080C6A99);
    ReadFlash(i, 0, &headers[i], sizeof(struct SaveSectorHeader));
    TIME(0x08001EC8, 0x08001ECE, headers[i].security == SECTOR_SECURITY_NUM ? 0x08001EAD : 0x08001ED1, IW);
    if (headers[i].security == SECTOR_SECURITY_NUM) {
      TIME(0x08001EAC, 0x08001EAE, 0x08001EDF);
      TIME(0x08001EDE, 0x08001EE4, BACK);
      return TRUE;
    }
    TIME(0x08001ED0, 0x08001EDA, i < NUM_SAVE_SECTORS - 1 ? 0x08001EB3 : 0x08001EDD);
  }
  TIME(0x08001EDC, 0x08001EE4, BACK);
  return FALSE;
}

/** GetSaveSectorChecksum, 0x0800212C: every word of the sector but its last added up. */
u32 GetSaveSectorChecksum(struct SaveSectorData *sector) {
  u8 *bytes = (u8 *)sector;
  u32 checksum = 0;
  u32 i = 0;
  u32 size = sizeof(struct SaveSectorData) - sizeof(sector->checksum);

  TIME(0x0800212C, 0x08002136, 0x08002139);
  for (; i < size; i += sizeof(u32)) {
    checksum += *(u32 *)(bytes + i);
    TIME(0x08002138, 0x08002142, i + sizeof(u32) < size ? 0x08002139 : 0x08002145, IW);
  }
  TIME(0x08002144, 0x0800214A, BACK);
  return checksum;
}
