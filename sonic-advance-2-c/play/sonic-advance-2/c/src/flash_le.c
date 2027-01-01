// The flash library's code for the LE39FW512 chip and the chips it shares with.
#include "flash.h"
#include "core.h"
#include "time.h"

/** EraseFlashSector_LE, 0x08096E2C: a sector of the flash erased, waited on. */
u16 EraseFlashSector_LE(u16 sectorNum) {
  u16 result;
  u8 *addr;
  u16 readFlash1Buffer[0x20];

  if (sectorNum >= 0x10) return 0x80FF;

  REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | gFlash->wait[0]);
  addr = FLASH_BASE + (sectorNum << gFlash->sector.shift);
  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0x80);
  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  // the erase starts at its own store's time, from which the chip settles
  TIME(0x08096E2C, 0x08096E70, 0x08096E73, 0x04000204, IW, ROM, 0x04000204, ROM, FLASH, FLASH, FLASH, FLASH, FLASH);
  FLASH_POKE(addr, 0x30);
  TIME(0x08096E72, 0x08096E78, 0x080969B1, FLASH);
  SetReadFlash1(readFlash1Buffer);
  TIME(0x08096E7A, 0x08096E86, 0x080971B9, IW);
  TIME(0x080971B8, 0x080971B8, (u32)WaitForFlashWrite);
  result = CALL(WaitForFlashWrite)(2, addr, 0xFF);
  REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | 3);
  TIME(0x08096E88, 0x08096E98, 0x08096EB7, 0x04000204, 0x04000204);
  TIME(0x08096EB6, 0x08096EC0, BACK);
  return result;
}

/** 0x08096EC8, ProgramByte: a byte written to the flash, waited on. */
u16 ProgramByte(u8 *src, u8 *dest) {
  u16 result;
  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0xA0);
  // the byte is written at its own store's time, from which the chip settles
  TIME(0x08096EC8, 0x08096EDA, 0x08096EDD, FLASH, FLASH, FLASH, IW);
  FLASH_POKE(dest, *src);
  TIME(0x08096EDC, 0x08096EE8, 0x080971B9, FLASH, IW, IW);
  TIME(0x080971B8, 0x080971B8, (u32)WaitForFlashWrite);
  result = CALL(WaitForFlashWrite)(1, dest, *src);
  TIME(0x08096EEA, 0x08096EF2, BACK);
  return result;
}
