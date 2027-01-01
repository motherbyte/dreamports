// The cartridge's flash memory, which the save is kept in: the console's library for it, which Sonic Advance 3 was given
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

/** SwitchFlashBank, 0x080C6820: which half of a chip of 128 KB answers from here on. */
void SwitchFlashBank(u8 bankNum) {
  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0xB0);
  FLASH_WRITE(0x0000, bankNum);
  TIME(0x080C6820, 0x080C683A, BACK, 0x0E005555, 0x0E002AAA, 0x0E005555, 0x0E000000);
}

/** ReadFlashId, 0x080C6844: the chip's maker and kind, read in its ID mode through ReadFlash1 run from the stack, as
 *  the flash can't be read while the cartridge's code runs from it. */
u16 ReadFlashId(void) {
  u16 flashId;
  u16 readFlash1Buffer[0x20];
  u8 (*readFlash1)(u8 *);

  TIME(0x080C6844, 0x080C684C, 0x080C6A35);
  SetReadFlash1(readFlash1Buffer);
  readFlash1 = (u8(*)(u8 *))((s32)readFlash1Buffer + 1);

  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0x90);
  TIME(0x080C684E, 0x080C6868, 0x080C687D, 0x0E005555, 0x0E002AAA, 0x0E005555);
  DELAY(0x080C687C, 0x080C6878);

  // each read through the compiler's bx to the copy
  TIME(0x080C6884, 0x080C6888, 0x080C817D);
  TIME(0x080C817C, 0x080C817C, (u32)readFlash1);
  flashId = CALL(readFlash1)(FLASH_BASE + 1) << 8;
  TIME((u32)readFlash1 & ~1u, ((u32)readFlash1 & ~1u) + 2, BACK, 0x0E000001);
  TIME(0x080C688A, 0x080C6894, 0x080C817D);
  TIME(0x080C817C, 0x080C817C, (u32)readFlash1);
  flashId |= CALL(readFlash1)(FLASH_BASE);
  TIME((u32)readFlash1 & ~1u, ((u32)readFlash1 & ~1u) + 2, BACK, 0x0E000000);

  FLASH_WRITE(0x5555, 0xAA);
  FLASH_WRITE(0x2AAA, 0x55);
  FLASH_WRITE(0x5555, 0xF0);
  FLASH_WRITE(0x5555, 0xF0);
  TIME(0x080C6896, 0x080C68B4, 0x080C68CD, 0x0E005555, 0x0E002AAA, 0x0E005555, 0x0E005555);
  DELAY(0x080C68CC, 0x080C68C8);
  TIME(0x080C68D4, 0x080C68DC, BACK);
  return flashId;
}

/** FlashTimerIntr, 0x080C68E0: the timer's interrupt counts a wait down, and says when it has run out. */
void FlashTimerIntr(void) {
#ifdef MATCHING
  if (sTimerCount != 0 && --sTimerCount == 0) gFlashTimeoutFlag = 1;
#else
  if (sTimerCount == 0) {
    TIME(0x080C68E0, 0x080C68E8, 0x080C68FD, IW);
  } else if (--sTimerCount != 0) {
    TIME(0x080C68E0, 0x080C68F4, 0x080C68FD, IW, IW, IW);
  } else {
    gFlashTimeoutFlag = 1;
    TIME(0x080C68E0, 0x080C68FA, 0x080C68FD, IW, IW, IW, IW);
  }
  TIME(0x080C68FC, 0x080C68FE, BIOS_BACK);
#endif
}

/** SetFlashTimerIntr, 0x080C6908: the flash library counts its waits on timer `timerNum`, whose interrupt runs
 *  FlashTimerIntr. None but timers 0 to 3. */
u16 SetFlashTimerIntr(u8 timerNum, void (**intrFunc)(void)) {
  TIME(0x080C6908, 0x080C6912, timerNum >= 4 ? 0x080C693D : 0x080C6915);
#ifndef MATCHING
  if (timerNum >= 4) {
    TIME(0x080C693C, 0x080C693C, 0x080C693F);
    TIME(0x080C693E, 0x080C6940, BACK);
  }
#endif
  if (timerNum >= 4) return 1;

  sTimerNum = timerNum;
  gTimerReg = (vu16 *)(0x04000000 + REG_TMCNT(sTimerNum));
  *intrFunc = CODE(FlashTimerIntr);
  TIME(0x080C6914, 0x080C692A, 0x080C693F, IW, IW, IW, IW);
  TIME(0x080C693E, 0x080C6940, BACK);
  return 0;
}

/** StartFlashTimer, 0x080C6944: a wait of `phase`'s length starts on the library's timer, whose interrupt counts it. */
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
  TIME(0x080C6944, 0x080C699E, 0x080C69A1, IW, 0x04000208, IW, 0x04000208, IW, TIMER_AT(2), IW, 0x04000200, 0x04000200, IW, ROM, IW, ROM,
       TIMER_AT(0));
  gTimerReg = timer + 1;
  timer[1] = *maxTime++;
  TIMER_WROTE(timer + 1);
  TIME(0x080C69A0, 0x080C69A4, 0x080C69A7, IW, ROM, TIMER_AT(2));
  gTimerReg = timer;
  REG_WRITE16(REG_IF, INTR_FLAG_TIMER0 << sTimerNum);
  REG_WRITE16(REG_IME, 1);
  TIME(0x080C69A6, 0x080C69C4, BACK, IW, IW, 0x04000202, 0x04000208);
}

/** StopFlashTimer, 0x080C69EC: the library's timer stopped, and its interrupt off. */
void StopFlashTimer(void) {
  REG_WRITE16(REG_IME, 0);
#ifdef MATCHING
  *gTimerReg++ = 0;
  *gTimerReg-- = 0;
#else
  *gTimerReg = 0;
  TIMER_WROTE(gTimerReg);
  TIME(0x080C69EC, 0x080C69F8, 0x080C69FB, 0x04000208, IW, TIMER_AT(0));
  gTimerReg++;
  *gTimerReg = 0;
  TIMER_WROTE(gTimerReg);
  TIME(0x080C69FA, 0x080C69FE, 0x080C6A01, IW, TIMER_AT(2));
  gTimerReg--;
#endif
  REG_WRITE16(REG_IE, REG_READ16(REG_IE) & ~(INTR_FLAG_TIMER0 << sTimerNum));
  REG_WRITE16(REG_IME, gSavedIme);
  TIME(0x080C6A00, 0x080C6A18, BACK, IW, IW, 0x04000200, 0x04000200, IW, 0x04000208);
}

/** 0x080C6A30, ReadFlash1: a byte of the flash, from code copied to RAM. */
u8 ReadFlash1(u8 *addr) { return FLASH_PEEK(addr); }

/** SetReadFlash1, 0x080C6A34: ReadFlash1 copied to `dest`, from where PollFlashStatus runs it. */
void SetReadFlash1(u16 *dest) {
  u16 *src;
  u16 i;

  PollFlashStatus = (u8(*)(u8 *))((s32)dest + 1);
  src = (u16 *)CODE(ReadFlash1);
  src = (u16 *)((s32)src & ~1);
  i = ((s32)CODE(SetReadFlash1) - (s32)CODE(ReadFlash1)) >> 1;
  TIME(0x080C6A34, 0x080C6A4C, 0x080C6A69, IW);
#ifndef MATCHING
  if (i != 0) TIME(0x080C6A68, 0x080C6A6C, 0x080C6A5D);
  else TIME(0x080C6A68, 0x080C6A70, BACK);
#endif
  while (i != 0) {
    *dest++ = *src++;
    i--;
#ifndef MATCHING
    if (i != 0) TIME(0x080C6A5C, 0x080C6A6C, 0x080C6A5D, ROM, IW);
    else TIME(0x080C6A5C, 0x080C6A70, BACK, ROM, IW);
#endif
  }
}

#ifndef MATCHING
u32 flash_core_at;
#endif

/** ReadFlash_Core, 0x080C6A74: `size` bytes copied, run from RAM. */
void ReadFlash_Core(u8 *src, u8 *dest, u32 size) {
#ifdef MATCHING
  while (size-- != 0) *dest++ = *src++;
#else
  // (a caller's own array is on the console's stack, in its fast memory)
  u32 at = flash_core_at, destAt = (u32)dest >> 24 == 2 ? (u32)dest : IW;
  TIME(at, at + 0x08, size != 0 ? at + 0x0B : at + 0x1D);
  if (size != 0) TIME(at + 0x0A, at + 0x0C, at + 0x0F);
  while (size-- != 0) {
    *dest++ = *src++;
    TIME(at + 0x0E, at + 0x1A, size != 0 ? at + 0x0F : at + 0x1D, FLASH, destAt);
  }
  TIME(at + 0x1C, at + 0x20, BACK);
#endif
}

/** ReadFlash, 0x080C6A98: `size` bytes of a sector of the flash from `offset`, read by ReadFlash_Core run from the
 *  stack. */
void ReadFlash(u16 sectorNum, u32 offset, void *dest, u32 size) {
  u8 *src;
  u16 i;
  u16 readFlash_Core_Buffer[0x40];
  u16 *funcSrc;
  u16 *funcDest;
  void (*readFlash_Core)(u8 *, u8 *, u32);

  REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | 3);
  TIME(0x080C6A98, 0x080C6AC0, gFlash->romSize == FLASH_ROM_SIZE_1M ? 0x080C6AC3 : 0x080C6AD1, 0x04000204, 0x04000204, IW, ROM);
  if (gFlash->romSize == FLASH_ROM_SIZE_1M) {
    TIME(0x080C6AC2, 0x080C6ACA, 0x080C6821);
    SwitchFlashBank(sectorNum / SECTORS_PER_BANK);
    sectorNum %= SECTORS_PER_BANK;
    TIME(0x080C6ACC, 0x080C6AE0, 0x080C6B05);
  }
#ifndef MATCHING
  else TIME(0x080C6AD0, 0x080C6AE0, 0x080C6B05);
#endif
  funcSrc = (u16 *)CODE(ReadFlash_Core);
  funcSrc = (u16 *)((s32)funcSrc & ~1);
  funcDest = readFlash_Core_Buffer;
  i = ((s32)CODE(ReadFlash) - (s32)CODE(ReadFlash_Core)) >> 1;
  TIME(0x080C6B04, 0x080C6B08, 0x080C6AF9);
  while (i != 0) {
    *funcDest++ = *funcSrc++;
    i--;
#ifndef MATCHING
    if (i != 0) TIME(0x080C6AF8, 0x080C6B08, 0x080C6AF9, ROM, IW);
#endif
  }
  readFlash_Core = (void (*)(u8 *, u8 *, u32))((s32)readFlash_Core_Buffer + 1);
  src = FLASH_BASE + (sectorNum << gFlash->sector.shift) + offset;
#ifndef MATCHING
  TIME(0x080C6AF8, 0x080C6B26, 0x080C8175, ROM, IW, IW, ROM);
  TIME(0x080C8174, 0x080C8174, (u32)readFlash_Core);
  flash_core_at = (u32)readFlash_Core & ~1u;
  gba_stack_store(-8, sectorNum << gFlash->sector.shift, 4);  // in r4, which the copy saves
#endif
  CALL(readFlash_Core)(src, dest, size);
  TIME(0x080C6B28, 0x080C6B2E, BACK);
}

/** VerifyFlashSector_Core, 0x080C6B34: where two runs of bytes first differ, or 0, run from RAM. */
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

/** VerifyFlashSector, 0x080C6B64: where a whole sector first differs from `src`, or 0, by VerifyFlashSector_Core run from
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
  funcSrc = (u16 *)((s32)funcSrc & ~1);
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

/** VerifyFlashSectorNBytes, 0x080C6BFC: where a sector's first `n` bytes first differ from `src`, or 0, by
 *  VerifyFlashSector_Core run from the stack. */
u32 VerifyFlashSectorNBytes(u16 sectorNum, u8 *src, u32 n) {
  u16 i;
  u16 verifyFlashSector_Core_Buffer[0x80];
  u16 *funcSrc;
  u16 *funcDest;
  u8 *tgt;
  u32 (*verifyFlashSector_Core)(u8 *, u8 *, u32);
  u32 differs;

  TIME(0x080C6BFC, 0x080C6C14, gFlash->romSize == FLASH_ROM_SIZE_1M ? 0x080C6C17 : 0x080C6C25, IW, ROM);
  if (gFlash->romSize == FLASH_ROM_SIZE_1M) {
    TIME(0x080C6C16, 0x080C6C1E, 0x080C6821);
    SwitchFlashBank(sectorNum / SECTORS_PER_BANK);
    sectorNum %= SECTORS_PER_BANK;
    TIME(0x080C6C20, 0x080C6C42, 0x080C6C65, 0x04000204, 0x04000204);
  }
#ifndef MATCHING
  else TIME(0x080C6C24, 0x080C6C42, 0x080C6C65, 0x04000204, 0x04000204);
#endif
  REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | 3);
  funcSrc = (u16 *)CODE(VerifyFlashSector_Core);
  funcSrc = (u16 *)((s32)funcSrc & ~1);
  funcDest = verifyFlashSector_Core_Buffer;
  i = ((s32)CODE(VerifyFlashSector) - (s32)CODE(VerifyFlashSector_Core)) >> 1;
  TIME(0x080C6C64, 0x080C6C68, 0x080C6C59);
  while (i != 0) {
    *funcDest++ = *funcSrc++;
    i--;
#ifndef MATCHING
    if (i != 0) TIME(0x080C6C58, 0x080C6C68, 0x080C6C59, ROM, IW);
#endif
  }
  verifyFlashSector_Core = (u32(*)(u8 *, u8 *, u32))((s32)verifyFlashSector_Core_Buffer + 1);
  tgt = FLASH_BASE + (sectorNum << gFlash->sector.shift);
#ifndef MATCHING
  TIME(0x080C6C58, 0x080C6C84, 0x080C8175, ROM, IW, IW, ROM);
  TIME(0x080C8174, 0x080C8174, (u32)verifyFlashSector_Core);
  flash_core_at = (u32)verifyFlashSector_Core & ~1u;
#endif
  // the call on the same line for both compilers, so the console's stack pairs the Dreamport's with the console's
  differs = CALL(verifyFlashSector_Core)(src, tgt, n);
  TIME(0x080C6C86, 0x080C6C8C, BACK);
  return differs;
}

/** ProgramFlashSectorAndVerifyNBytes, 0x080C6CD8: a sector written and its first `n` bytes checked, up to three
 *  times. Gives back 0 once they read back. */
u32 ProgramFlashSectorAndVerifyNBytes(u16 sectorNum, void *dataSrc, u32 n) {
  u8 i;
  u32 result;

  // (timed where the first try is the one that reads back, as every one does on a chip that works)
  TIME(0x080C6CD8, 0x080C6CE4, 0x080C6CED);
  for (i = 0; i < 3; i++) {
    TIME(0x080C6CEC, 0x080C6CFA, 0x080C8171, IW);
    TIME(0x080C8170, 0x080C8170, (u32)ProgramFlashSector);
#ifndef MATCHING
    // the count of tries, in r6, which the chip's function saves: a byte, so the stack's copy of the C leaves it out
    gba_stack_store(-12, i, 4);
#endif
    result = CALL(ProgramFlashSector)(sectorNum, dataSrc);
    if (result != 0) continue;
    TIME(0x080C6CFC, 0x080C6D0C, 0x080C6BFD);
    result = VerifyFlashSectorNBytes(sectorNum, dataSrc, n);
    if (result == 0) break;
  }
  TIME(0x080C6D0E, 0x080C6D1A, BACK);
  return result;
}

/** IdentifyFlash, 0x080C6D20: the flash chip the cartridge has, by the id it answers, and the library's ways to write
 *  it. Gives back 0 for a chip it knows, and 1, with the last of its list's ways, for one it doesn't. */
u16 IdentifyFlash(void) {
  u16 result;
  u16 flashId;
  const struct FlashSetupInfo *const *setupInfo;

  REG_WRITE16(REG_WAITCNT, (REG_READ16(REG_WAITCNT) & ~3) | 3);
  TIME(0x080C6D20, 0x080C6D32, 0x080C6845, 0x04000204, 0x04000204);
  flashId = ReadFlashId();
  setupInfo = gSetup512KInfos;
  result = 1;
  TIME(0x080C6D34, 0x080C6D3C, 0x080C6D4F);

  for (;;) {
    TIME(0x080C6D4E, 0x080C6D58, (*setupInfo)->type.ids.separate.makerId == 0 ? 0x080C6D63 : 0x080C6D5B, ROM, ROM);
    if ((*setupInfo)->type.ids.separate.makerId == 0) break;
    TIME(0x080C6D5A, 0x080C6D5E, flashId == (*setupInfo)->type.ids.joined ? 0x080C6D61 : 0x080C6D4D, ROM);
    if (flashId == (*setupInfo)->type.ids.joined) {
      result = 0;
      TIME(0x080C6D60, 0x080C6D60, 0x080C6D63);
      break;
    }
    setupInfo++;
    TIME(0x080C6D4C, 0x080C6D4C, 0x080C6D4F);
  }

  ProgramFlashSector = (*setupInfo)->programFlashSector;
  EraseFlashChip = (*setupInfo)->eraseFlashChip;
  EraseFlashSector = (*setupInfo)->eraseFlashSector;
  WaitForFlashWrite = (*setupInfo)->WaitForFlashWrite;
  gFlashMaxTime = (*setupInfo)->maxTime;
  gFlash = &(*setupInfo)->type;
  TIME(0x080C6D62, 0x080C6D98, BACK, ROM, ROM, IW, ROM, ROM, IW, ROM, ROM, IW, ROM, ROM, IW, ROM, ROM, IW, ROM, IW);
  return result;
}

// The chip's status, read by the reader's copy on the stack: in the console's time, the load of the copy's address
// and the call through the compiler's bx, the copy's own two instructions, and back
#ifdef MATCHING
#define POLL_FLASH(addr) CALL(PollFlashStatus)(addr)
#else
static u8 poll_flash(u8 *addr) {
  u8 status;
  TIME(0x080C6E00, 0x080C6E06, 0x080C816D, IW);
  TIME(0x080C816C, 0x080C816C, (u32)PollFlashStatus);
  status = CALL(PollFlashStatus)(addr);
  TIME((u32)PollFlashStatus & ~1u, ((u32)PollFlashStatus & ~1u) + 2, BACK, 0x0E000000u);
  return status;
}
#define POLL_FLASH(addr) poll_flash(addr)
#endif


/** WaitForFlashWrite_Common, 0x080C6DB4: waits until the chip reads back `lastData` at `addr`, or `phase`'s time is
 *  out, which is an error (0xC000 and the phase). */
u16 WaitForFlashWrite_Common(u8 phase, u8 *addr, u8 lastData) {
  u16 result = 0;
  u8 status;

  TIME(0x080C6DB4, 0x080C6DCE, 0x080C6945);
  StartFlashTimer(phase);
  TIME(0x080C6DD0, 0x080C6DDA, 0x080C6E01);
  while ((status = POLL_FLASH(addr)) != lastData) {
    if (gFlashTimeoutFlag) {
      if (CALL(PollFlashStatus)(addr) == lastData) break;
      if (gFlash->ids.separate.makerId == 0xc2) FLASH_WRITE(0x5555, 0xF0);
      result = phase | 0xC000u;
      break;
    }
    TIME(0x080C6E08, 0x080C6E16, 0x080C6E01, IW);
  }
  // (the way out through a time-out isn't timed)
#ifndef MATCHING
  if (status == lastData) TIME(0x080C6E08, 0x080C6E0E, 0x080C6E29);
#endif
  TIME(0x080C6E28, 0x080C6E2A, 0x080C69ED);
  StopFlashTimer();
  TIME(0x080C6E2C, 0x080C6E36, BACK);
  return result;
}
