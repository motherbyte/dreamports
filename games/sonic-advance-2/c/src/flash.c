// The cartridge's flash memory, which the save is kept in: the console's library for it, which Sonic Advance 2 was given
// already built, with -O1 (its proof/original.json, "compiler").
#include "flash.h"
#include "core.h"
#include "time.h"
#ifndef MATCHING
#include "stack.h"
#endif

#define REG_TMCNT(n) (0x100 + (n) * 4)
#define INTR_FLAG_TIMER0 0x0008
// (for the console's time: the library's timer's count and its control)
#define TIMER_AT(at) (0x04000000u + REG_TMCNT(sTimerNum) + (at))

// a wait long enough for the chip to take a command. In the console's time, it starts at `store`, where the count is
// kept, and goes round from `loop`, each turn a run: frames of power-on end in the middle of it
#ifdef MATCHING
#define DELAY(store, loop)               \
  do {                                   \
    vu16 i;                              \
    for (i = 20000; i != 0; i--) {}      \
  } while (0)
#else
#define DELAY(store, loop)                                                  \
  do {                                                                      \
    vu16 i;                                                                 \
    for (i = 20000; i != 0; i--) {                                          \
      if (i == 20000) TIME((store), (store) + 6, (loop) + 1, IW, IW);       \
      else TIME((loop), (loop) + 0xA, (loop) + 1, IW, IW, IW);              \
    }                                                                       \
    TIME((loop), (loop) + 0xA, (loop) + 0xC, IW, IW, IW);                   \
  } while (0)
#endif

/** SwitchFlashBank, 0x0809679C: which half of a chip of 128 KB answers from here on. */
void SwitchFlashBank(u8 bankNum) {
  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0xB0);
  FLASH_WRITE(0x0000, bankNum);
  TIME(0x0809679C, 0x080967B6, BACK, 0x0E005555, 0x0E002AAA, 0x0E005555, 0x0E000000);
}

/** ReadFlashId, 0x080967C0: the chip's maker and kind, read in its ID mode through ReadFlash1 run from the stack, as
 *  the flash can't be read while the cartridge's code runs from it. */
u16 ReadFlashId(void) {
  u16 flashId;
  u16 readFlash1Buffer[0x20];
  u8 (*readFlash1)(u8 *);

  TIME(0x080967C0, 0x080967C8, 0x080969B1);
  SetReadFlash1(readFlash1Buffer);
  readFlash1 = (u8(*)(u8 *))((s32)readFlash1Buffer + 1);

  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0x90);
  TIME(0x080967CA, 0x080967E4, 0x080967F9, 0x0E005555, 0x0E002AAA, 0x0E005555);
  DELAY(0x080967F8, 0x080967F4);

  // each read through the compiler's bx to the copy
  TIME(0x08096800, 0x08096804, 0x080971C1);
  TIME(0x080971C0, 0x080971C0, (u32)readFlash1);
  flashId = CALL(readFlash1)(FLASH_BASE + 1) << 8;
  TIME((u32)readFlash1 & ~1u, ((u32)readFlash1 & ~1u) + 2, BACK, 0x0E000001);
  TIME(0x08096806, 0x08096810, 0x080971C1);
  TIME(0x080971C0, 0x080971C0, (u32)readFlash1);
  flashId |= CALL(readFlash1)(FLASH_BASE);
  TIME((u32)readFlash1 & ~1u, ((u32)readFlash1 & ~1u) + 2, BACK, 0x0E000000);

  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0xF0);
  FLASH_WRITE(0x5555, 0xF0);
  TIME(0x08096812, 0x08096830, 0x08096849, 0x0E005555, 0x0E002AAA, 0x0E005555, 0x0E005555);
  DELAY(0x08096848, 0x08096844);
  TIME(0x08096850, 0x08096858, BACK);
  return flashId;
}

/** FlashTimerIntr, 0x0809685C: the timer's interrupt counts a wait down, and says when it has run out. */
void FlashTimerIntr(void) {
#ifdef MATCHING
  if (sTimerCount != 0 && --sTimerCount == 0) gFlashTimeoutFlag = 1;
#else
  if (sTimerCount == 0) {
    TIME(0x0809685C, 0x08096864, 0x08096879, IW);
  } else if (--sTimerCount != 0) {
    TIME(0x0809685C, 0x08096870, 0x08096879, IW, IW, IW);
  } else {
    gFlashTimeoutFlag = 1;
    TIME(0x0809685C, 0x08096876, 0x08096879, IW, IW, IW, IW);
  }
  TIME(0x08096878, 0x0809687A, BIOS_BACK);
#endif
}

/** SetFlashTimerIntr, 0x08096884: the flash library counts its waits on timer `timerNum`, whose interrupt runs
 *  FlashTimerIntr. None but timers 0 to 3. */
u16 SetFlashTimerIntr(u8 timerNum, void (**intrFunc)(void)) {
  TIME(0x08096884, 0x0809688E, timerNum >= 4 ? 0x080968B9 : 0x08096891);
#ifndef MATCHING
  if (timerNum >= 4) {
    TIME(0x080968B8, 0x080968B8, 0x080968BB);
    TIME(0x080968BA, 0x080968BC, BACK);
  }
#endif
  if (timerNum >= 4) return 1;

  sTimerNum = timerNum;
  gTimerReg = (vu16 *)(0x04000000 + REG_TMCNT(sTimerNum));
  *intrFunc = CODE(FlashTimerIntr);
  TIME(0x08096890, 0x080968A6, 0x080968BB, IW, IW, IW, IW);
  TIME(0x080968BA, 0x080968BC, BACK);
  return 0;
}

/** StartFlashTimer, 0x080968C0: a wait of `phase`'s length starts on the library's timer, whose interrupt counts it. */
void StartFlashTimer(u8 phase) {
  const u16 *maxTime = &gFlashMaxTime[phase * 3];
  // the timer's registers, from where gTimerReg points as the wait starts: a halfword stored through it changes no
  // pointer, as the console's compiler reads it once
  vu16 *timer;

  gSavedIme = REG_READ16(REG_IME);
  REG_WRITE16(REG_IME, 0);
  timer = gTimerReg;
  timer[1] = 0;
  TIMER_WROTE(&timer[1]);
  REG_WRITE16(REG_IE, REG_READ16(REG_IE) | (INTR_FLAG_TIMER0 << sTimerNum));
  gFlashTimeoutFlag = 0;
  sTimerCount = *maxTime++;
  *timer = *maxTime++;
  TIMER_WROTE(timer);
  TIME(0x080968C0, 0x0809691A, 0x0809691D, IW, 0x04000208, IW, 0x04000208, IW, TIMER_AT(2), IW, 0x04000200, 0x04000200, IW, ROM, IW, ROM,
       TIMER_AT(0));
  gTimerReg = timer + 1;
  timer[1] = *maxTime++;
  TIMER_WROTE(timer + 1);
  TIME(0x0809691C, 0x08096920, 0x08096923, IW, ROM, TIMER_AT(2));
  gTimerReg = timer;
  REG_WRITE16(REG_IF, INTR_FLAG_TIMER0 << sTimerNum);
  REG_WRITE16(REG_IME, 1);
  TIME(0x08096922, 0x08096940, BACK, IW, IW, 0x04000202, 0x04000208);
}

/** StopFlashTimer, 0x08096968: the library's timer stopped, and its interrupt off. */
void StopFlashTimer(void) {
  REG_WRITE16(REG_IME, 0);
#ifdef MATCHING
  *gTimerReg++ = 0;
  *gTimerReg-- = 0;
#else
  *gTimerReg = 0;
  TIMER_WROTE(gTimerReg);
  TIME(0x08096968, 0x08096974, 0x08096977, 0x04000208, IW, TIMER_AT(0));
  gTimerReg++;
  *gTimerReg = 0;
  TIMER_WROTE(gTimerReg);
  TIME(0x08096976, 0x0809697A, 0x0809697D, IW, TIMER_AT(2));
  gTimerReg--;
#endif
  REG_WRITE16(REG_IE, REG_READ16(REG_IE) & ~(INTR_FLAG_TIMER0 << sTimerNum));
  REG_WRITE16(REG_IME, gSavedIme);
  TIME(0x0809697C, 0x08096994, BACK, IW, IW, 0x04000200, 0x04000200, IW, 0x04000208);
}

/** 0x080969AC, ReadFlash1: a byte of the flash, from code copied to RAM. */
u8 ReadFlash1(u8 *addr) { return FLASH_PEEK(addr); }

/** SetReadFlash1, 0x080969B0: ReadFlash1 copied to `dest`, from where PollFlashStatus runs it. */
void SetReadFlash1(u16 *dest) {
  u16 *src;
  u16 i;

  PollFlashStatus = (u8(*)(u8 *))((s32)dest + 1);
  src = (u16 *)CODE(ReadFlash1);
  src = (u16 *)((s32)src ^ 1);
  i = ((s32)CODE(SetReadFlash1) - (s32)CODE(ReadFlash1)) >> 1;
  TIME(0x080969B0, 0x080969C8, 0x080969E5, IW);
#ifndef MATCHING
  if (i != 0) TIME(0x080969E4, 0x080969E8, 0x080969D9);
  else TIME(0x080969E4, 0x080969EC, BACK);
#endif
  while (i != 0) {
    *dest++ = *src++;
    i--;
#ifndef MATCHING
    if (i != 0) TIME(0x080969D8, 0x080969E8, 0x080969D9, ROM, IW);
    else TIME(0x080969D8, 0x080969EC, BACK, ROM, IW);
#endif
  }
}

#ifndef MATCHING
u32 flash_core_at;
#endif

/** ReadFlash_Core, 0x080969F0: `size` bytes copied, run from RAM. */
void ReadFlash_Core(u8 *src, u8 *dest, u32 size) {
#ifdef MATCHING
  while (size-- != 0) *dest++ = *src++;
#else
  u32 at = flash_core_at, destAt = (u32)dest;
  TIME(at, at + 0x08, size != 0 ? at + 0x0B : at + 0x1D);
  if (size != 0) TIME(at + 0x0A, at + 0x0C, at + 0x0F);
  while (size-- != 0) {
    *dest++ = *src++;
    TIME(at + 0x0E, at + 0x1A, size != 0 ? at + 0x0F : at + 0x1D, FLASH, destAt);
  }
  TIME(at + 0x1C, at + 0x20, BACK);
#endif
}

/** ReadFlash, 0x08096A14: `size` bytes of a sector of the flash from `offset`, read by ReadFlash_Core run from the
 *  stack. */
void ReadFlash(u16 sectorNum, u32 offset, void *dest, u32 size) {
  u8 *src;
  u16 i;
  u16 readFlash_Core_Buffer[0x40];
  u16 *funcSrc;
  u16 *funcDest;
  void (*readFlash_Core)(u8 *, u8 *, u32);

  REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | 3);
  TIME(0x08096A14, 0x08096A3C, gFlash->romSize == FLASH_ROM_SIZE_1M ? 0x08096A3F : 0x08096A4D, 0x04000204, 0x04000204, IW, ROM);
  if (gFlash->romSize == FLASH_ROM_SIZE_1M) {
    TIME(0x08096A3E, 0x08096A46, 0x0809679D);
    SwitchFlashBank(sectorNum / SECTORS_PER_BANK);
    sectorNum %= SECTORS_PER_BANK;
    TIME(0x08096A48, 0x08096A5C, 0x08096A81);
  }
#ifndef MATCHING
  else TIME(0x08096A4C, 0x08096A5C, 0x08096A81);
#endif
  funcSrc = (u16 *)CODE(ReadFlash_Core);
  funcSrc = (u16 *)((s32)funcSrc ^ 1);
  funcDest = readFlash_Core_Buffer;
  i = ((s32)CODE(ReadFlash) - (s32)CODE(ReadFlash_Core)) >> 1;
  TIME(0x08096A80, 0x08096A84, 0x08096A75);
  while (i != 0) {
    *funcDest++ = *funcSrc++;
    i--;
#ifndef MATCHING
    if (i != 0) TIME(0x08096A74, 0x08096A84, 0x08096A75, ROM, IW);
#endif
  }
  readFlash_Core = (void (*)(u8 *, u8 *, u32))((s32)readFlash_Core_Buffer + 1);
  src = FLASH_BASE + (sectorNum << gFlash->sector.shift) + offset;
#ifndef MATCHING
  TIME(0x08096A74, 0x08096AA2, 0x080971B9, ROM, IW, IW, ROM);
  TIME(0x080971B8, 0x080971B8, (u32)readFlash_Core);
  flash_core_at = (u32)readFlash_Core & ~1u;
  gba_stack_store(-8, sectorNum << gFlash->sector.shift, 4);  // in r4, which the copy saves
#endif
  CALL(readFlash_Core)(src, dest, size);
  TIME(0x08096AA4, 0x08096AAA, BACK);
}

/** VerifyFlashSector_Core, 0x08096AB0: where two runs of bytes first differ, or 0, run from RAM. */
u32 VerifyFlashSector_Core(u8 *src, u8 *tgt, u32 size) {
#ifdef MATCHING
  while (size-- != 0) {
    if (*tgt++ != *src++) return (u32)(tgt - 1);
  }
#else
  u32 at = flash_core_at, first = 1;
  // (timed where every byte is the same, from the first)
  while (size-- != 0) {
    if (*tgt++ != *src++) return (u32)(tgt - 1);
    if (first) TIME(at, at + 0x1A, at + 0x21, FLASH, IW);
    else TIME(at + 0x10, at + 0x1A, at + 0x21, FLASH, IW);
    first = 0;
    if (size != 0) TIME(at + 0x20, at + 0x24, at + 0x11);
    else TIME(at + 0x20, at + 0x2C, BACK);
  }
#endif
  return 0;
}

/** VerifyFlashSector, 0x08096AE0: where a whole sector first differs from `src`, or 0, by VerifyFlashSector_Core run from
 *  the stack. The game never asks for it, as it checks as many bytes as it wrote (VerifyFlashSectorNBytes). */
u32 VerifyFlashSector(u16 sectorNum, u8 *src) {
  u16 i;
  u16 verifyFlashSector_Core_Buffer[0x80];
  u16 *funcSrc;
  u16 *funcDest;
  u8 *tgt;
  u16 size;
  u32 (*verifyFlashSector_Core)(u8 *, u8 *, u32);

  REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | 3);
  if (gFlash->romSize == FLASH_ROM_SIZE_1M) {
    SwitchFlashBank(sectorNum / SECTORS_PER_BANK);
    sectorNum %= SECTORS_PER_BANK;
  }
  funcSrc = (u16 *)CODE(VerifyFlashSector_Core);
  funcSrc = (u16 *)((s32)funcSrc ^ 1);
  funcDest = verifyFlashSector_Core_Buffer;
  i = ((s32)CODE(VerifyFlashSector) - (s32)CODE(VerifyFlashSector_Core)) >> 1;
  while (i != 0) {
    *funcDest++ = *funcSrc++;
    i--;
  }
  verifyFlashSector_Core = (u32(*)(u8 *, u8 *, u32))((s32)verifyFlashSector_Core_Buffer + 1);
  tgt = FLASH_BASE + (sectorNum << gFlash->sector.shift);
  size = gFlash->sector.size;
  return CALL(verifyFlashSector_Core)(src, tgt, size);
}

/** VerifyFlashSectorNBytes, 0x08096B78: where a sector's first `n` bytes first differ from `src`, or 0, by
 *  VerifyFlashSector_Core run from the stack. */
u32 VerifyFlashSectorNBytes(u16 sectorNum, u8 *src, u32 n) {
  u16 i;
  u16 verifyFlashSector_Core_Buffer[0x80];
  u16 *funcSrc;
  u16 *funcDest;
  u8 *tgt;
  u32 (*verifyFlashSector_Core)(u8 *, u8 *, u32);
  u32 differs;

  TIME(0x08096B78, 0x08096B90, gFlash->romSize == FLASH_ROM_SIZE_1M ? 0x08096B93 : 0x08096BA1, IW, ROM);
  if (gFlash->romSize == FLASH_ROM_SIZE_1M) {
    TIME(0x08096B92, 0x08096B9A, 0x0809679D);
    SwitchFlashBank(sectorNum / SECTORS_PER_BANK);
    sectorNum %= SECTORS_PER_BANK;
    TIME(0x08096B9C, 0x08096BBE, 0x08096BE1, 0x04000204, 0x04000204);
  }
#ifndef MATCHING
  else TIME(0x08096BA0, 0x08096BBE, 0x08096BE1, 0x04000204, 0x04000204);
#endif
  REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | 3);
  funcSrc = (u16 *)CODE(VerifyFlashSector_Core);
  funcSrc = (u16 *)((s32)funcSrc ^ 1);
  funcDest = verifyFlashSector_Core_Buffer;
  i = ((s32)CODE(VerifyFlashSector) - (s32)CODE(VerifyFlashSector_Core)) >> 1;
  TIME(0x08096BE0, 0x08096BE4, 0x08096BD5);
  while (i != 0) {
    *funcDest++ = *funcSrc++;
    i--;
#ifndef MATCHING
    if (i != 0) TIME(0x08096BD4, 0x08096BE4, 0x08096BD5, ROM, IW);
#endif
  }
  verifyFlashSector_Core = (u32(*)(u8 *, u8 *, u32))((s32)verifyFlashSector_Core_Buffer + 1);
  tgt = FLASH_BASE + (sectorNum << gFlash->sector.shift);
#ifndef MATCHING
  TIME(0x08096BD4, 0x08096C00, 0x080971B9, ROM, IW, IW, ROM);
  TIME(0x080971B8, 0x080971B8, (u32)verifyFlashSector_Core);
  flash_core_at = (u32)verifyFlashSector_Core & ~1u;
#endif
  // the call on the same line for both compilers, so the console's stack pairs the Dreamport's with the console's
  differs = CALL(verifyFlashSector_Core)(src, tgt, n);
  TIME(0x08096C02, 0x08096C08, BACK);
  return differs;
}

/** ProgramFlashSectorAndVerifyNBytes, 0x08096C54: a sector written and its first `n` bytes checked, up to three
 *  times. Gives back 0 once they read back. */
u32 ProgramFlashSectorAndVerifyNBytes(u16 sectorNum, void *dataSrc, u32 n) {
  u8 i;
  u32 result;

  // (timed where the first try is the one that reads back, as every one does on a chip that works)
  TIME(0x08096C54, 0x08096C60, 0x08096C69);
  for (i = 0; i < 3; i++) {
    TIME(0x08096C68, 0x08096C76, 0x080971B5, IW);
    TIME(0x080971B4, 0x080971B4, (u32)ProgramFlashSector);
#ifndef MATCHING
    // the count of tries, in r6, which the chip's function saves: a byte, so the stack's copy of the C leaves it out
    gba_stack_store(-12, i, 4);
#endif
    result = CALL(ProgramFlashSector)(sectorNum, dataSrc);
    if (result != 0) continue;
    TIME(0x08096C78, 0x08096C88, 0x08096B79);
    result = VerifyFlashSectorNBytes(sectorNum, dataSrc, n);
    if (result == 0) break;
  }
  TIME(0x08096C8A, 0x08096C96, BACK);
  return result;
}

/** IdentifyFlash, 0x08096C9C: the flash chip the cartridge has, by the id it answers, and the library's ways to write
 *  it. Gives back 0 for a chip it knows, and 1, with the last of its list's ways, for one it doesn't. */
u16 IdentifyFlash(void) {
  u16 result;
  u16 flashId;
  const struct FlashSetupInfo *const *setupInfo;

  REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | 3);
  TIME(0x08096C9C, 0x08096CAE, 0x080967C1, 0x04000204, 0x04000204);
  flashId = ReadFlashId();
  setupInfo = gSetup512KInfos;
  result = 1;
  TIME(0x08096CB0, 0x08096CB8, 0x08096CCB);

  for (;;) {
    TIME(0x08096CCA, 0x08096CD4, (*setupInfo)->type.ids.separate.makerId == 0 ? 0x08096CDF : 0x08096CD7, ROM, ROM);
    if ((*setupInfo)->type.ids.separate.makerId == 0) break;
    TIME(0x08096CD6, 0x08096CDA, flashId == (*setupInfo)->type.ids.joined ? 0x08096CDD : 0x08096CC9, ROM);
    if (flashId == (*setupInfo)->type.ids.joined) {
      result = 0;
      TIME(0x08096CDC, 0x08096CDC, 0x08096CDF);
      break;
    }
    setupInfo++;
    TIME(0x08096CC8, 0x08096CC8, 0x08096CCB);
  }

  ProgramFlashSector = (*setupInfo)->programFlashSector;
  EraseFlashChip = (*setupInfo)->eraseFlashChip;
  EraseFlashSector = (*setupInfo)->eraseFlashSector;
  WaitForFlashWrite = (*setupInfo)->WaitForFlashWrite;
  gFlashMaxTime = (*setupInfo)->maxTime;
  gFlash = &(*setupInfo)->type;
  TIME(0x08096CDE, 0x08096D14, BACK, ROM, ROM, IW, ROM, ROM, IW, ROM, ROM, IW, ROM, ROM, IW, ROM, ROM, IW, ROM, IW);
  return result;
}

// The chip's status, read by the reader's copy on the stack: in the console's time, the load of the copy's address
// and the call through the compiler's bx, the copy's own two instructions, and back
#ifdef MATCHING
#define POLL_FLASH(addr) CALL(PollFlashStatus)(addr)
#else
static u8 poll_flash(u8 *addr) {
  u8 status;
  TIME(0x08096D7C, 0x08096D82, 0x080971B1, IW);
  TIME(0x080971B0, 0x080971B0, (u32)PollFlashStatus);
  status = CALL(PollFlashStatus)(addr);
  TIME((u32)PollFlashStatus & ~1u, ((u32)PollFlashStatus & ~1u) + 2, BACK, 0x0E000000u);
  return status;
}
#define POLL_FLASH(addr) poll_flash(addr)
#endif


/** WaitForFlashWrite_Common, 0x08096D30: waits until the chip reads back `lastData` at `addr`, or `phase`'s time is
 *  out, which is an error (0xC000 and the phase). */
u16 WaitForFlashWrite_Common(u8 phase, u8 *addr, u8 lastData) {
  u16 result = 0;
  u8 status;

  TIME(0x08096D30, 0x08096D4A, 0x080968C1);
  StartFlashTimer(phase);
  TIME(0x08096D4C, 0x08096D56, 0x08096D7D);
  while ((status = POLL_FLASH(addr)) != lastData) {
    if (gFlashTimeoutFlag) {
      if (CALL(PollFlashStatus)(addr) == lastData) break;
      if (gFlash->ids.separate.makerId == 0xc2) FLASH_WRITE(0x5555, 0xF0);
      result = phase | 0xC000u;
      break;
    }
    TIME(0x08096D84, 0x08096D92, 0x08096D7D, IW);
  }
  // (the way out through a time-out isn't timed)
#ifndef MATCHING
  if (status == lastData) TIME(0x08096D84, 0x08096D8A, 0x08096DA5);
#endif
  TIME(0x08096DA4, 0x08096DA6, 0x08096969);
  StopFlashTimer();
  TIME(0x08096DA8, 0x08096DB2, BACK);
  return result;
}
