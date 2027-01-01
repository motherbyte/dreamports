// The flash library's functions that nothing calls while Sonic Advance 3 runs on a cartridge with its own chip: the
// whole chip erased, a sector written and checked entire, and the ways of the other chips the library knows. They run
// only if the chip or something else is changed, so none keeps the console's time.
#include "flash.h"
#include "core.h"

/** The wait states of the flash chip's memory, `wait` as the library's own numbers for them. */
#define FLASH_WAIT(wait) REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | (wait))

/** Atmel's AT29LV512, which the library writes 128 bytes at a time and shows as sectors of 4,096. */
extern const struct FlashSetupInfo AT29LV512;
/** The same chip by its own sectors of 128 bytes. */
extern const struct FlashSetupInfo gAT29LV512Pages;

u32 VerifyEraseSector_Core(u8 *dest);
u16 VerifyEraseSector(u8 *dest, u8 *core);
u16 EraseFlashSector_AT_2(u16 page);
u16 ProgramFlashSector_AT_2(u16 page, u8 *src);

/** ProgramFlashSectorAndVerify, 0x080C6C94: a sector written and the whole of it checked, up to three times. Gives
 *  back 0 once it reads back. */
u32 ProgramFlashSectorAndVerify(u16 sectorNum, u8 *src) {
  u8 i;
  u32 result;

  for (i = 0; i < 3; i++) {
    result = CALL(ProgramFlashSector)(sectorNum, src);
    if (result != 0) continue;
    result = VerifyFlashSector(sectorNum, src);
    if (result == 0) break;
  }
  return result;
}

/** EraseFlashChip_LE, 0x080C6E3C: the whole LE39FW512 chip erased, waited on. */
u16 EraseFlashChip_LE(void) {
  u16 result;
  u16 readFlash1Buffer[0x20];

  FLASH_WAIT(gFlash->wait[0]);
  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0x80);
  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0x10);
  SetReadFlash1(readFlash1Buffer);
  result = CALL(WaitForFlashWrite)(3, FLASH_BASE, 0xFF);
  FLASH_WAIT(3);
  return result;
}

/** VerifyEraseSector_Core, 0x080C70A8: how many bytes of a sector are left from the first that isn't erased, or 0, run
 *  from RAM. */
u32 VerifyEraseSector_Core(u8 *dest) {
  u32 left;
  u8 byte;

  for (left = gFlash->sector.size; left != 0; left--) {
    byte = FLASH_PEEK(dest++);
    if (byte != 0xFF) break;
  }
  return left;
}

/** VerifyEraseSector, 0x080C70CC: 0 for a sector that reads as erased, by VerifyEraseSector_Core run from the stack, or
 *  the library's error for one that doesn't. */
u16 VerifyEraseSector(u8 *dest, u8 *core) {
  u32 left = CALL(((u32(*)(u8 *))(s32)core))(dest);

  if (left != 0) return 0x8004;
  return 0;
}
