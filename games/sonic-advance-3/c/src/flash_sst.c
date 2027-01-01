// The flash library's writing for the chips it erases a sector of at once and then writes a byte at a time.
#include "flash.h"
#include "core.h"
#include "time.h"

/** ProgramFlashSector_SST, 0x080C70E4: a sector erased, then written a byte at a time from `src`. */
u16 ProgramFlashSector_SST(u16 sectorNum, void *src) {
  u16 result;
  u8 *dest;
  u16 readFlash1Buffer[0x20];

  if (sectorNum >= gFlash->sector.count) return 0x80FF;
  TIME(0x080C70E4, 0x080C70F6, 0x080C7105, IW, ROM);
  TIME(0x080C7104, 0x080C7108, 0x080C6EB1);

  result = EraseFlashSector_LE(sectorNum);
  if (result != 0) return result;
  TIME(0x080C710A, 0x080C7110, 0x080C7113);
  TIME(0x080C7112, 0x080C7116, 0x080C6A35);

  SetReadFlash1(readFlash1Buffer);

  REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | gFlash->wait[0]);

  gFlashNumRemainingBytes = gFlash->sector.size;
  dest = FLASH_BASE + (sectorNum << gFlash->sector.shift);

  // (timed for a sector with bytes to write, each written at the first try)
  TIME(0x080C7118, 0x080C713C, 0x080C715B, 0x04000204, IW, ROM, 0x04000204, ROM, IW, ROM);
  TIME(0x080C715A, 0x080C715E, 0x080C7161, IW);
  TIME(0x080C7160, 0x080C7166, 0x080C6F4D);

  while (gFlashNumRemainingBytes != 0 && (result = ProgramByte(src, dest)) == 0) {
    TIME(0x080C7168, 0x080C716E, 0x080C7151);
    // (the count is read and lowered before it is stored, and a frame can end in between)
    TIME(0x080C7150, 0x080C7152, 0x080C7155, IW);
    gFlashNumRemainingBytes--;
    src = src + 1;
    dest = dest + 1;
#ifndef MATCHING
    TIME(0x080C7154, 0x080C7158, 0x080C715B, IW);
    TIME(0x080C715A, 0x080C715E, gFlashNumRemainingBytes == 0 ? 0x080C7171 : 0x080C7161, IW);
    if (gFlashNumRemainingBytes != 0) TIME(0x080C7160, 0x080C7166, 0x080C6F4D);
#endif
  }

  REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | 3);
  TIME(0x080C7170, 0x080C717C, 0x080C717F, 0x04000204, 0x04000204);
  TIME(0x080C717E, 0x080C717E, 0x080C7181);
  TIME(0x080C7180, 0x080C7186, BACK);

  return result;
}
