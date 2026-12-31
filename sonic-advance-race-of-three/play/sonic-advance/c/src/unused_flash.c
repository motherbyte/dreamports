// The flash library's functions that nothing calls while Sonic Advance runs on a cartridge with its own chip: the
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

/** ProgramFlashSectorAndVerify, 0x08099148: a sector written and the whole of it checked, up to three times. Gives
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

/** EraseFlashChip_LE, 0x080991D4: the whole LE39FW512 chip erased, waited on. */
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

/** ProgramFlashSector_LE, 0x0809931C: a sector of the LE39FW512 erased until it reads as erased, up to 81 times, then
 *  once more, or six times when the first try left anything, and written a byte at a time from `src`. */
u16 ProgramFlashSector_LE(u16 sectorNum, void *src) {
  u16 result;
  u8 *dest;
  u16 verifyEraseSector_Core_Buffer[0x30];
  u16 *funcSrc;
  u16 *funcDest;
  u16 i;
  u8 tryNum;
  u8 erasesToTry;
  u8 j;

  if (sectorNum > 15) return 0x80FF;

  dest = FLASH_BASE + (sectorNum << gFlash->sector.shift);
  funcSrc = (u16 *)((s32)CODE(VerifyEraseSector_Core) ^ 1);
  funcDest = verifyEraseSector_Core_Buffer;
  i = ((s32)CODE(VerifyEraseSector) - (s32)CODE(VerifyEraseSector_Core));
  while (i != 0) {
    *funcDest++ = *funcSrc++;
    i -= 2;
  }

  tryNum = 0;
  while ((result = EraseFlashSector_LE(sectorNum))
         || (result = VerifyEraseSector(dest, (u8 *)((s32)&verifyEraseSector_Core_Buffer + 1)))) {
    tryNum++;
    if (tryNum == 0x51) return result;
  }

  erasesToTry = 1;
  if (tryNum != 0) erasesToTry = 6;
  for (j = 1; j <= erasesToTry; j++) EraseFlashSector_LE(sectorNum);

  SetReadFlash1(verifyEraseSector_Core_Buffer);
  FLASH_WAIT(gFlash->wait[0]);
  gFlashNumRemainingBytes = gFlash->sector.size;
  while (gFlashNumRemainingBytes && (result = ProgramByte(src, dest), result == 0)) {
    gFlashNumRemainingBytes--;
    src = src + 1;
    dest = dest + 1;
  }
  FLASH_WAIT(3);
  return result;
}

/** VerifyEraseSector_Core, 0x08099440: how many bytes of a sector are left from the first that isn't erased, or 0, run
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

/** VerifyEraseSector, 0x08099464: 0 for a sector that reads as erased, by VerifyEraseSector_Core run from the stack, or
 *  the library's error for one that doesn't. */
u16 VerifyEraseSector(u8 *dest, u8 *core) {
  u32 left = CALL(((u32(*)(u8 *))(s32)core))(dest);

  if (left != 0) return 0x8004;
  return 0;
}

/** EraseFlashChip_AT, 0x08099520: the whole AT29LV512 chip erased, waited on. */
u16 EraseFlashChip_AT(void) {
  u16 result;
  u16 readFlash1Buffer[0x20];

  SetReadFlash1(readFlash1Buffer);
  FLASH_WAIT(gAT29LV512Pages.type.wait[0]);
  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0x80);
  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0x10);
  result = CALL(WaitForFlashWrite)(3, FLASH_BASE, 0xFF);
  FLASH_WAIT(3);
  return result;
}

/** EraseFlashSector_AT_2, 0x08099590: 128 bytes of the AT29LV512 written as erased ones, with no interrupt between
 *  them, and waited on. */
u16 EraseFlashSector_AT_2(u16 page) {
  u16 result;
  u16 ime;
  u8 *addr;
  u32 size;

  addr = FLASH_BASE + (page << gAT29LV512Pages.type.sector.shift);
  ime = REG_READ16(REG_IME);
  REG_WRITE16(REG_IME, 0);
  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0xA0);
  size = gAT29LV512Pages.type.sector.size;
  while (size != 0) {
    FLASH_POKE(addr++, 0xFF);
    size--;
  }
  addr--;
  REG_WRITE16(REG_IME, ime);
  result = CALL(WaitForFlashWrite)(1, addr, 0xFF);
  if (result) result = (result & 0xFF00) | 2;
  return result;
}

/** EraseFlashSector_AT, 0x08099614: a sector of the AT29LV512 erased, 32 times 128 bytes, each tried up to twice. */
u16 EraseFlashSector_AT(u16 sectorNum) {
  u16 result;
  u8 *addr;
  u16 readFlash1Buffer[0x20];
  u16 i, tries;
  u16 page;

  if (sectorNum >= SECTORS_PER_BANK) return 0x80FF;

  SetReadFlash1(readFlash1Buffer);
  FLASH_WAIT(gAT29LV512Pages.type.wait[0]);
  addr = FLASH_BASE + (sectorNum << gAT29LV512Pages.type.sector.shift);
  page = sectorNum << 5;
  for (i = 0; i < 32; i++) {
    tries = 2;
    while (tries != 0 && (result = EraseFlashSector_AT_2(page))) tries--;
    page++;
    if (result) break;
  }
  FLASH_WAIT(3);
  return result;
}

/** ProgramFlashSector_AT_2, 0x080996A0: 128 bytes of the AT29LV512 written from `src`, with no interrupt between them,
 *  and waited on. */
u16 ProgramFlashSector_AT_2(u16 page, u8 *src) {
  u16 result;
  u16 ime;
  u8 *addr;
  u32 size;

  addr = FLASH_BASE + (page << gAT29LV512Pages.type.sector.shift);
  ime = REG_READ16(REG_IME);
  REG_WRITE16(REG_IME, 0);
  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0xA0);
  size = gAT29LV512Pages.type.sector.size;
  while (size != 0) {
    FLASH_POKE(addr++, *src++);
    size--;
  }
  addr--;
  src--;
  REG_WRITE16(REG_IME, ime);
  result = CALL(WaitForFlashWrite)(1, addr, *src);
  return result;
}

/** ProgramFlashSector_AT, 0x08099718: a sector of the AT29LV512 written from `src`, 128 bytes at a time, each tried up
 *  to twice. */
u16 ProgramFlashSector_AT(u16 sectorNum, void *src) {
  u16 result;
  u16 page;
  u16 readFlash1Buffer[0x20];
  u16 tries;

  if (sectorNum >= SECTORS_PER_BANK) return 0x80FF;

  SetReadFlash1(readFlash1Buffer);
  FLASH_WAIT(gAT29LV512Pages.type.wait[0]);
  page = sectorNum << 5;
  gFlashNumRemainingBytes = AT29LV512.type.sector.size;
  while (gFlashNumRemainingBytes) {
    tries = 2;
    while (tries != 0 && (result = ProgramFlashSector_AT_2(page, src))) tries--;
    if (result) break;
    gFlashNumRemainingBytes -= gAT29LV512Pages.type.sector.size;
    src += gAT29LV512Pages.type.sector.size;
    page++;
  }
  FLASH_WAIT(3);
  return result;
}
