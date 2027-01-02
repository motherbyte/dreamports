// The Tiny Chao Garden's save: six of the flash's sectors, written in turn.
#include "garden.h"

#define GARDEN_SECTOR_FIRST 10
#define GARDEN_SECTORS 6
#define GARDEN_MAGIC 0x817

extern u8 gUnknown_030000B0;
#define gGardenSector gUnknown_030000B0
extern u32 gUnknown_030000B4;
#define gGardenSaveVersion gUnknown_030000B4


/** GardenLoad, 0x02000204: reads the newest of the six sectors whose sum is right, or starts a new save, and adds the
 *  rings won in the game since. */
void GardenLoad(void) {
  s32 i;
  u32 p;
  s8 sector;

  TIME(0x02000204, 0x0200020E, 0x0200DBE5);
  GardenIdentifyFlash();
  TIME(0x02000210, 0x02000216, 0x0200DC9D);
  GardenSetFlashTimer(2, &gGardenIntrs[2]);
  TIME(0x02000218, 0x02000226, 0x02000229);
  p = 0;
  sector = -1;
  for (i = 0; i < GARDEN_SECTORS; i++) {
    TIME(0x02000228, 0x02000238, 0x0200DEAD);
    GardenReadFlash(i + GARDEN_SECTOR_FIRST, 0, &gGardenSave, sizeof(struct GardenSaveData));
    TIME(0x0200023A, 0x0200023E, gGardenSave.magic == GARDEN_MAGIC ? 0x02000241 : 0x02000285, IW);
    if (gGardenSave.magic == GARDEN_MAGIC) {
      u16 checksum;
      TIME(0x02000240, 0x02000246, 0x0200148D);
      checksum = GardenCrc((u8 *)&gGardenSave.magic, sizeof(struct GardenSaveData) - sizeof(u16));
      TIME(0x02000248, 0x02000250, checksum == gGardenSave.checksum ? 0x02000253 : 0x02000285, IW);
      if (checksum == gGardenSave.checksum) {
        TIME(0x02000252, 0x02000258, sector < 0 ? 0x0200025B : 0x02000279);
        if (sector < 0) {
          sector = i;
          p = gGardenSave.version;
          TIME(0x0200025A, 0x02000260, 0x02000285, IW);
        } else {
          TIME(0x02000278, 0x0200027C, gGardenSave.version > p ? 0x0200027F : 0x02000285, IW);
          if (gGardenSave.version > p) {
            sector = i;
            p = gGardenSave.version;
            TIME(0x0200027E, 0x02000282, 0x02000285);
          }
        }
      }
    }
    TIME(0x02000284, 0x0200028E, i < GARDEN_SECTORS - 1 ? 0x02000229 : 0x02000291);
  }
  TIME(0x02000290, 0x02000296, sector < 0 ? 0x02000299 : 0x020002C9);

  if (sector < 0) {
    gGardenSector = GARDEN_SECTORS;
    gGardenSaveVersion = 0;
    TIME(0x02000298, 0x020002A6, 0x02000369, IW, IW);
    GardenClearSave();
    gGardenSave.unk59 = 0;
    gGardenSave.unk1F = 0x58;
    gGardenSave.unk20 = 0x68;
    TIME(0x020002A8, 0x020002BA, 0x020002E9, IW, IW, IW);
  } else {
    gGardenSector = sector;
    gGardenSaveVersion = p;
    TIME(0x020002C8, 0x020002E0, 0x0200DEAD, IW, IW, IW);
    GardenReadFlash(gGardenSector + GARDEN_SECTOR_FIRST, 0, &gGardenSave, sizeof(struct GardenSaveData));
    TIME(0x020002E2, 0x020002E6, 0x02001109, IW);
    GardenSetSeed(gGardenSave.seed);
  }
  TIME(0x020002E8, 0x020002F4, gGardenSave.gameRings >= gGardenStart.rings ? 0x020002F7 : 0x02000319, IW, EW);
  if (gGardenSave.gameRings >= gGardenStart.rings) {
    gGardenRings = gGardenSave.rings;
    TIME(0x020002F6, 0x020002FE, 0x0200032D, IW, IW);
  } else {
    p = gGardenSave.rings + (gGardenStart.rings - gGardenSave.gameRings);
    TIME(0x02000318, 0x02000322, p > 99999 ? 0x02000325 : 0x02000327, IW);
    if (p > 99999) {
      p = 99999;
      TIME(0x02000324, 0x02000324, 0x02000327);
    }
    gGardenRings = p;
    gGardenSave.gameRings = gGardenStart.rings;
    TIME(0x02000326, 0x0200032A, 0x0200032D, IW, IW);
  }
  gGardenSave.ringsForLink = (gGardenRings & 0xFF) << 24 | (gGardenRings & 0xFF00) << 8 | (gGardenRings & 0xFF0000) >> 8
    | gGardenRings >> 24;
  gGardenSave.unk68 = 0;
  TIME(0x0200032C, 0x0200035E, BACK, IW, IW, IW, IW);
}

/** GardenClearSave, 0x02000368: a new save. */
void GardenClearSave(void) {
  u8 *p;
  s32 i;

  p = (u8 *)&gGardenSave.gameRings;
  TIME(0x02000368, 0x02000372, 0x02000375);
  TIME(0x02000374, 0x02000374, 0x02000377);
  for (i = 0; (u32)i < (u32)&gGardenSave.unk58 - (u32)&gGardenSave.gameRings; i++) {
    *p++ = 0;
    TIME(0x02000376, 0x0200037E, i < 0x4F ? 0x02000377 : 0x02000381, IW);
  }
  TIME(0x02000380, 0x02000386, 0x02000389);
  for (i = 0; i < 18; i++) {
    (&gGardenSave.unk58)[i] = 0xFF;
    TIME(0x02000388, 0x0200038E, i < 17 ? 0x02000389 : 0x02000391, IW);
  }
  TIME(0x02000390, 0x02000392, 0x02001CB1);
  gGardenSave.unk10 = GardenRandomWait();
  gGardenSave.unk1C = 0xFF;
  TIME(0x02000394, 0x0200039E, BACK, IW, IW);
}

/** GardenSave, 0x020003AC: writes the save to the next sector, or the one after when that fails, with the sound off
 *  meanwhile. */
void GardenSave(void) {
  s32 i;

  gGardenSave.magic = GARDEN_MAGIC;
  gGardenSaveVersion++;
  gGardenSave.version = gGardenSaveVersion;
  gGardenSave.rings = gGardenRings;
  TIME(0x020003AC, 0x020003C6, 0x020010FD, IW, IW, IW, IW, IW, IW);
  gGardenSave.seed = GardenGetSeed();
  TIME(0x020003C8, 0x020003D0, 0x0200148D, IW);
  gGardenSave.checksum = GardenCrc((u8 *)&gGardenSave.magic, sizeof(struct GardenSaveData) - sizeof(u16));
  TIME(0x020003D2, 0x020003D6, 0x0200C7C5, IW);
  GardenSongsStop();
  TIME(0x020003D8, 0x020003DA, 0x0200C685);
  GardenSoundMain();
  TIME(0x020003DC, 0x020003DE, 0x0200DB29);
  VBlankIntrWait();
  TIME(0x020003E0, 0x020003E2, 0x0200CC95);
  GardenSoundVSyncOff();

  TIME(0x020003E4, 0x020003E6, 0x020003E9);
  for (i = 0; i < GARDEN_SECTORS - 1; i++) {
    u32 failure;

    gGardenSector++;
    TIME(0x020003E8, 0x020003F4, gGardenSector >= GARDEN_SECTORS ? 0x020003F7 : 0x020003FB, IW, IW);
    if (gGardenSector >= GARDEN_SECTORS) {
      gGardenSector = 0;
      TIME(0x020003F6, 0x020003F8, 0x020003FB, IW);
    }
    TIME(0x020003FA, 0x02000404, 0x0200E085, IW);
    failure = GardenProgramFlash(gGardenSector + GARDEN_SECTOR_FIRST, &gGardenSave, sizeof(struct GardenSaveData));
    TIME(0x02000406, 0x02000408, failure ? 0x0200040B : 0x02000411);
    if (!failure) break;
    TIME(0x0200040A, 0x0200040E, i < GARDEN_SECTORS - 2 ? 0x020003E9 : 0x02000411);
  }
  TIME(0x02000410, 0x02000412, 0x0200CD11);
  GardenSoundVSyncOn();
  TIME(0x02000414, 0x02000416, 0x0200DB29);
  VBlankIntrWait();
  TIME(0x02000418, 0x0200041C, BACK);
}
