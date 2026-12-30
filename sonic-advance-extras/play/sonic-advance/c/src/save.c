// What the game keeps on the cartridge.
#include "save.h"
#include "core.h"
#include "time.h"

/** 0x08012F78: the sum of a sector's words, all but the last, which keeps it. */
u32 SaveSectorSum(void *sector) {
  u32 sum = 0;
  u32 i;

#ifdef MATCHING
  for (i = 0; i < SAVE_SECTOR_SIZE - 4; i += 4) sum += *(u32 *)((u8 *)sector + i);
#else
  for (i = 0; i < SAVE_SECTOR_SIZE - 4; i += 4) {
    sum += *(u32 *)((u8 *)sector + i);
    if (i == 0) TIME(0x08012F78, 0x08012F8C, 0x08012F83, IW);
    else if (i + 4 < SAVE_SECTOR_SIZE - 4) TIME(0x08012F82, 0x08012F8C, 0x08012F83, IW);
    else TIME(0x08012F82, 0x08012F94, BACK, IW);
  }
#endif
  return sum;
}

/** SaveGameExists, 0x08012C5C: reads the save from the last of the flash's sectors that holds one with the right sum,
 *  counting from the first and stopping at one never written (from the second, when the first was never written).
 *  None with no flash. */
bool32 SaveGameExists(void) {
  s8 sectorID = 0;
  bool32 res;

  gUsedSaveSectorID = -1;
  TIME(0x08012C5C, 0x08012C76, (gFlags & FLAGS_NO_FLASH_MEMORY) ? 0x08012C79 : 0x08012C85, IW, IW);
#ifndef MATCHING
  if (gFlags & FLAGS_NO_FLASH_MEMORY) {
    TIME(0x08012C78, 0x08012C7A, 0x08012D43);
    TIME(0x08012D42, 0x08012D46, BACK);
  }
#endif
  if (gFlags & FLAGS_NO_FLASH_MEMORY) return 0;

  {
    TIME(0x08012C84, 0x08012C92, 0x08098FB5);
    ReadFlash(sectorID, 0, &gLoadedSaveGame, sizeof(struct SaveGame));
    TIME(0x08012C94, 0x08012C9A, gLoadedSaveGame.security == SECTOR_SECURITY_NUM ? 0x08012C9D : 0x08012CC1, IW);
    if (gLoadedSaveGame.security == SECTOR_SECURITY_NUM) {
      TIME(0x08012C9C, 0x08012CA4, 0x08012F79);
      if (gLoadedSaveGame.checksum == SaveSectorSum(&gLoadedSaveGame)) {
        gUsedSaveSectorID = sectorID;
        TIME(0x08012CA6, 0x08012CAA, 0x08012CAD, IW);
        TIME(0x08012CAC, 0x08012CB0, 0x08012CC3, IW);
      }
#ifndef MATCHING
      else TIME(0x08012CA6, 0x08012CAA, 0x08012CC3, IW);
#endif
    } else {
      sectorID = 1;
      TIME(0x08012CC0, 0x08012CC0, 0x08012CC3);
    }
  }

  // (its first sector is the first or the second, so the first look at the count never ends it)
  TIME(0x08012CC2, 0x08012CC8, 0x08012CCB);
  TIME(0x08012CCA, 0x08012CCE, 0x08012CD1);
  for (; sectorID < NUM_SAVE_SECTORS; sectorID++) {
    TIME(0x08012CD0, 0x08012CE0, 0x08098FB5);
    ReadFlash(sectorID, 0, &gLoadedSaveGame, sizeof(struct SaveGame));
    TIME(0x08012CE2, 0x08012CE8, gLoadedSaveGame.security == SECTOR_SECURITY_NUM ? 0x08012CEB : 0x08012D09, IW);
    if (gLoadedSaveGame.security == SECTOR_SECURITY_NUM) {
      TIME(0x08012CEA, 0x08012CEE, 0x08012F79);
      if (gLoadedSaveGame.checksum == SaveSectorSum(&gLoadedSaveGame)) {
        gUsedSaveSectorID = sectorID;
        TIME(0x08012CF0, 0x08012CF4, 0x08012CF7, IW);
        TIME(0x08012CF6, 0x08012CF8, 0x08012CFB, IW);
      }
#ifndef MATCHING
      else TIME(0x08012CF0, 0x08012CF4, 0x08012CFB, IW);
#endif
    } else {
      break;
    }
    TIME(0x08012CFA, 0x08012D06, sectorID + 1 < NUM_SAVE_SECTORS ? 0x08012CD1 : 0x08012D09);
  }

  TIME(0x08012D08, 0x08012D0E, (u8)gUsedSaveSectorID == 0xFF ? 0x08012D11 : 0x08012D2D, IW);
  if ((u8)gUsedSaveSectorID == 0xFF) {
    gUsedSaveSectorID = -1;
    res = FALSE;
    TIME(0x08012D10, 0x08012D1A, 0x08012D43, IW);
  } else {
    TIME(0x08012D2C, 0x08012D3E, 0x08098FB5, IW);
    ReadFlash(gUsedSaveSectorID, 0, &gLoadedSaveGame, sizeof(struct SaveGame));
    res = TRUE;
    TIME(0x08012D40, 0x08012D40, 0x08012D43);
  }
  TIME(0x08012D42, 0x08012D46, BACK);
  return res;
}

/** WriteSaveGame, 0x08012D4C: nothing with no flash, or when the sector the save was read from holds it already.
 *  Otherwise the sector after next is erased, so reading stops there, and the next takes the save, marked and summed:
 *  ten sectors in turn. Gives back the flash's error, or 0. */
u16 WriteSaveGame(void) {
  s32 i;
  s8 sectorID;
  u16 result;

  TIME(0x08012D4C, 0x08012D5A, (gFlags & FLAGS_NO_FLASH_MEMORY) ? 0x08012DC3 : 0x08012D5D, IW);
  if (gFlags & FLAGS_NO_FLASH_MEMORY) {
    TIME(0x08012DC2, 0x08012DC4, 0x08012E3F);
    TIME(0x08012E3E, 0x08012E42, BACK);
    return 0;
  }

  TIME(0x08012D5C, 0x08012D68, gUsedSaveSectorID == -1 ? 0x08012DD1 : 0x08012D6B, IW);
  if (gUsedSaveSectorID != -1) {
    u8 *sectorBuffer;
    bool32 sectorIsUpToDate;

    TIME(0x08012D6A, 0x08012D72, 0x08006A89);
    sectorBuffer = EwramMalloc(sizeof(struct SaveGame));
    TIME(0x08012D74, 0x08012D86, 0x08098FB5, IW);
    ReadFlash(gUsedSaveSectorID, 0, sectorBuffer, sizeof(struct SaveGame));
    sectorIsUpToDate = TRUE;
    TIME(0x08012D88, 0x08012D90, 0x08012DB1, EW);
    for (i = 0; i < sizeof(struct SaveGame); i++) {
      bool32 neq = sectorBuffer[i] != ((u8 *)&gLoadedSaveGame)[i];
#ifndef MATCHING
      TIME(0x08012DB0, 0x08012DB4, neq ? 0x08012DB7 : 0x08012DA1, IW);
#endif
      if (neq) {
        sectorIsUpToDate = FALSE;
        TIME(0x08012DB6, 0x08012DB6, 0x08012DB9);
        break;
      }
#ifndef MATCHING
      TIME(0x08012DA0, 0x08012DA6, (u32)(i + 1) >= sizeof(struct SaveGame) ? 0x08012DB9 : 0x08012DA9);
      if ((u32)(i + 1) < sizeof(struct SaveGame)) TIME(0x08012DA8, 0x08012DAE, 0x08012DB1, EW);
#endif
    }
    TIME(0x08012DB8, 0x08012DBC, 0x08006AE9);
    EwramFree(sectorBuffer);
    TIME(0x08012DBE, 0x08012DC0, sectorIsUpToDate ? 0x08012DC3 : 0x08012DD1);
    if (sectorIsUpToDate) {
      TIME(0x08012DC2, 0x08012DC4, 0x08012E3F);
      TIME(0x08012E3E, 0x08012E42, BACK);
      return 0;
    }
  }

  sectorID = gUsedSaveSectorID + 1;
  if (sectorID == NUM_SAVE_SECTORS - 1) {
    result = CALL(EraseFlashSector)(0);
  } else {
    TIME(0x08012DD0, 0x08012DDE, 0x08012DF1, IW);
    if (sectorID >= NUM_SAVE_SECTORS) {
      sectorID = 0;
      TIME(0x08012DF0, 0x08012DF4, 0x08012DF7);
    } else {
      TIME(0x08012DF0, 0x08012DF2, 0x08012DF7);
    }
    TIME(0x08012DF6, 0x08012E08, 0x08099849, IW);
    TIME(0x08099848, 0x08099848, (u32)EraseFlashSector);
    result = CALL(EraseFlashSector)(sectorID + 1);
  }

  if (result == 0) {
    gLoadedSaveGame.security = SECTOR_SECURITY_NUM;
    TIME(0x08012E0A, 0x08012E1C, 0x08012F79, IW);
    gLoadedSaveGame.checksum = SaveSectorSum(&gLoadedSaveGame);
    gUsedSaveSectorID = sectorID;
    TIME(0x08012E1E, 0x08012E38, 0x0809918D, IW, IW, IW);
    result = ProgramFlashSectorAndVerifyNBytes(gUsedSaveSectorID, &gLoadedSaveGame, sizeof(struct SaveGame));
    TIME(0x08012E3A, 0x08012E42, BACK);
  }
  return result;
}

/** EraseSaves, 0x08012F20: every sector of the flash emptied, one after another, until one fails, whose answer it gives.
 *  With no flash, nothing. */
u32 EraseSaves(void) {
  s8 i;

  // (timed with a flash that every sector is emptied of)
  TIME(0x08012F20, 0x08012F2E, (gFlags & FLAGS_NO_FLASH_MEMORY) ? 0x08012F31 : 0x08012F3D, IW);
  if (gFlags & FLAGS_NO_FLASH_MEMORY) {
    TIME(0x08012F30, 0x08012F30, 0x08012F67);
    TIME(0x08012F66, 0x08012F6C, BACK);
    return 0;
  }

  for (i = 0; i < NUM_SAVE_SECTORS; i++) {
    s32 result;
    TIME(i == 0 ? 0x08012F3C : 0x08012F40, 0x08012F4C, 0x08099849, IW);
    TIME(0x08099848, 0x08099848, (u32)EraseFlashSector);
    result = (u16)CALL(EraseFlashSector)(i);
    if (result != 0) {
      return result;
    }
    TIME(0x08012F4E, 0x08012F60, i + 1 < NUM_SAVE_SECTORS ? 0x08012F41 : 0x08012F63);
  }

  gUsedSaveSectorID = 0;
  TIME(0x08012F62, 0x08012F6C, BACK, IW);

  return 0;
}
