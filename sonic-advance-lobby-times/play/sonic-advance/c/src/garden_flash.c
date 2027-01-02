// The garden's save library: the console's library for the cartridge's flash memory, linked into its program as into the
// cartridge (flash.c), at addresses of its own and with its own work memory. This is that C a second time, each function
// under a name of its own, which the comment above it heads as it would its definition (tools/README.md, Shared
// libraries).

/** Garden_ReadFlashId, 0x0200DB4C: the library's ReadFlashId. */
#define ReadFlashId Garden_ReadFlashId
/** Garden_FlashTimerIntr, 0x0200DC78: the library's FlashTimerIntr. */
#define FlashTimerIntr Garden_FlashTimerIntr
/** GardenSetFlashTimer, 0x0200DC9C: the library's SetFlashTimerIntr. */
#define SetFlashTimerIntr GardenSetFlashTimer
/** GardenIdentifyFlash, 0x0200DBE4: the library's IdentifyFlash. */
#define IdentifyFlash GardenIdentifyFlash
/** Garden_StartFlashTimer, 0x0200DCD4: the library's StartFlashTimer. */
#define StartFlashTimer Garden_StartFlashTimer
/** Garden_StopFlashTimer, 0x0200DD7C: the library's StopFlashTimer. */
#define StopFlashTimer Garden_StopFlashTimer
/** Garden_ReadFlash1, 0x0200DDC0: the library's ReadFlash1. */
#define ReadFlash1 Garden_ReadFlash1
/** Garden_SetReadFlash1, 0x0200DDC4: the library's SetReadFlash1. */
#define SetReadFlash1 Garden_SetReadFlash1
/** Garden_WaitForFlashWrite512K_Common, 0x0200DDFC: the library's WaitForFlashWrite512K_Common. */
#define WaitForFlashWrite512K_Common Garden_WaitForFlashWrite512K_Common
/** Garden_ReadFlash_Core, 0x0200DE88: the library's ReadFlash_Core. */
#define ReadFlash_Core Garden_ReadFlash_Core
/** GardenReadFlash, 0x0200DEAC: the library's ReadFlash. */
#define ReadFlash GardenReadFlash
/** Garden_VerifyFlashSector_Core, 0x0200DF28: the library's VerifyFlashSector_Core. */
#define VerifyFlashSector_Core Garden_VerifyFlashSector_Core
/** Garden_VerifyFlashSector, 0x0200DF58: the library's VerifyFlashSector. */
#define VerifyFlashSector Garden_VerifyFlashSector
/** Garden_VerifyFlashSectorNBytes, 0x0200DFCC: the library's VerifyFlashSectorNBytes. */
#define VerifyFlashSectorNBytes Garden_VerifyFlashSectorNBytes
/** GardenProgramFlash, 0x0200E084: the library's ProgramFlashSectorAndVerifyNBytes. */
#define ProgramFlashSectorAndVerifyNBytes GardenProgramFlash
/** Garden_EraseFlashSector_LE, 0x0200E140: the library's EraseFlashSector_LE. */
#define EraseFlashSector_LE Garden_EraseFlashSector_LE
/** Garden_ProgramByte, 0x0200E1DC: the library's ProgramByte. */
#define ProgramByte Garden_ProgramByte
/** Garden_ProgramFlashSector_MX, 0x0200E374: the library's ProgramFlashSector_MX. */
#define ProgramFlashSector_MX Garden_ProgramFlashSector_MX

// what the library keeps, and what it knows of each chip
#define gSetup512KInfos gGardenSetup512KInfos
#define DefaultFlash512K gGardenDefaultFlash512K
#define ProgramFlashSector gGardenProgramFlashSector
#define EraseFlashChip gGardenEraseFlashChip
#define EraseFlashSector gGardenEraseFlashSector
#define WaitForFlashWrite gGardenWaitForFlashWrite
#define gFlashMaxTime gGardenFlashMaxTime
#define gFlash gGardenFlash
#define gFlashNumRemainingBytes gGardenFlashNumRemainingBytes
#define PollFlashStatus gGardenPollFlashStatus
#define sTimerNum gGardenTimerNum
#define sTimerCount gGardenTimerCount
#define gFlashTimeoutFlag gGardenFlashTimeoutFlag
#define gTimerReg gGardenTimerReg
#define gSavedIme gGardenSavedIme

#include "garden_calls.h"
#include "flash.h"
#include "core.h"
#include "time.h"
#ifndef MATCHING
#define GARDEN_FLASH
#include "stack.h"
// the console's time (time.h), with each run at its place in the program: the library's, or the compiler's indirect call.
// What the library reads of its own code is in the slow work memory, not the cartridge
static u32 garden_at(u32 at) {
  if (at >= 0x08098C54 && at < 0x080997D8) return at - 0x08098C54 + 0x0200DB4C;
  if (at >= 0x08099844 && at < 0x08099880) return at - 0x08099844 + 0x0200E6D0;
  return at;
}
// and where each of its calls goes back to, which the console's stack keeps (stack.h)
#define gba_stack_call(to) gba_stack_call(garden_at(to))
#undef ROM
#define ROM EW
#undef TIME
#define TIME(from, to, next, ...)                                                                                 \
  do {                                                                                                            \
    const uint32_t time_at_[] = { 0, ##__VA_ARGS__ };                                                             \
    gba_clock_run(garden_at(from), garden_at(to), garden_at(next), time_at_ + 1,                                  \
                  (int)(sizeof time_at_ / sizeof time_at_[0]) - 1);                                               \
  } while (0)
#endif

#include "flash.c"
#include "flash_le.c"
#include "flash_mx.c"
