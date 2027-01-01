// The engine's start, its loop and its interrupts.
#include "core.h"
#include "malloc.h"
#include "screen.h"
#include "task.h"
#include "time.h"
#ifndef MATCHING
#include "link.h"
#endif

/** EngineInit, 0x08001404: the engine from power-on. The console's wait states, the screen and every list the engine
 *  keeps emptied, the interrupt handler copied to the fast work memory, the sound, the task list, the heaps, the save
 *  memory, the interrupts and the link cable. Start, Select, B and A held at power-on skip the story's opening. */
void EngineInit(void) {
  s16 i;
  u16 errorIdentifying;

  REG_WRITE16(REG_WAITCNT, 0x4014);
  gFlags = 0;
  gFlagsPreVBlank = 0;

  if ((REG_READ16(REG_RCNT) & 0xC000) != 0x8000) {
    TIME(0x08001404, 0x08001432, 0x08001435, 0x04000204, IW, IW, 0x04000134);
    gFlags = FLAGS_200;
    DMA3_COPY16(OBJ_VRAM0, EWRAM_START + 0x3B000, 0x5000);
    TIME(0x08001434, 0x08001448, 0x0800144B, IW, DMA3);
  } else TIME(0x08001404, 0x08001432, 0x0800144B, 0x04000204, IW, IW, 0x04000134);

  if (gInput == (START_BUTTON | SELECT_BUTTON | B_BUTTON | A_BUTTON)) {
    gFlags |= FLAGS_SKIP_INTRO;
    TIME(0x0800144A, 0x08001450, 0x08001453, IW);
    TIME(0x08001452, 0x0800145A, 0x0800148B, IW);
    TIME(0x0800148A, 0x0800148A, 0x0800148D, IW);
  } else {
    gFlags &= ~FLAGS_SKIP_INTRO;
    TIME(0x0800144A, 0x08001450, 0x08001485, IW);
    TIME(0x08001484, 0x0800148A, 0x0800148D, IW, IW);
  }

  DMA3_FILL32(0, VRAM, VRAM_SIZE);
  DMA3_FILL32(0, OAM, OAM_SIZE);  DMA3_FILL32(0, PLTT, PLTT_SIZE);

  sLastCalledVblankFuncId = VBLANK_FUNC_ID_NONE;
  gBackgroundsCopyQueueCursor = 0;
  gBackgroundsCopyQueueIndex = 0;
  gBgSpritesCount = 0;
  gVramGraphicsCopyCursor = 0;
  gVramGraphicsCopyQueueIndex = 0;
  DMA3_FILL32(0, gBgSprites_Unknown2, sizeof(gBgSprites_Unknown2));
  *(u32 *)gBgSprites_Unknown1 = 0;
  DMA3_FILL32(0, gBgScrollRegs, sizeof(gBgScrollRegs));

  gSpriteOffset.x = 0;
  gSpriteOffset.y = 0;
  gDispCnt = DISPCNT_FORCED_BLANK;
  DMA3_FILL32(0, gVramGraphicsCopyQueue, sizeof(gVramGraphicsCopyQueue));
  gOamFreeIndex = 0;
  gOamFirstPausedIndex = 0;
  DMA3_FILL16(0x200, gOamBuffer, sizeof(gOamBuffer));
  DMA3_FILL16(0x200, gOamMallocBuffer, sizeof(gOamMallocBuffer));
  DMA3_FILL32(~0, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
  DMA3_FILL32(~0, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
  DMA3_FILL32(0, gObjPalette, sizeof(gObjPalette));
  DMA3_FILL32(0, gBgPalette, sizeof(gBgPalette));

  gBgAffineRegs[0].pa = 0x100;
  gBgAffineRegs[0].pb = 0;
  gBgAffineRegs[0].pc = 0;
  gBgAffineRegs[0].pd = 0x100;
  gBgAffineRegs[0].x = 0;
  gBgAffineRegs[0].y = 0;
  gBgAffineRegs[1].pa = 0x100;
  gBgAffineRegs[1].pb = 0;
  gBgAffineRegs[1].pc = 0;
  gBgAffineRegs[1].pd = 0x100;
  gBgAffineRegs[1].x = 0;
  gBgAffineRegs[1].y = 0;

  gUnknown_03001944 = 0;
  gUnknown_030017F0 = 0x100;
  gUnknown_03005394 = 0x100;
  gUnknown_03002A8C = 0;
  gUnknown_03004D58 = 0;
  gUnknown_0300194C = 0;
  gUnknown_03002820 = 0;
  gUnknown_03005398 = 0x100;

  gWinRegs[0] = 0;
  gWinRegs[1] = 0;
  gWinRegs[2] = 0;
  gWinRegs[3] = 0;
  gWinRegs[4] = 0;
  gWinRegs[5] = 0;

  gBldRegs.bldCnt = 0;
  gBldRegs.bldAlpha = 0;
  gBldRegs.bldY = 0;
  gMosaicReg = 0;

  gPseudoRandom = 0;

  for (i = 0; i < 10; i++) {
    gKeysFirstRepeatIntervals[i] = 20;
    gKeysContinuedRepeatIntervals[i] = 8;
    // in the console's time, the first pass ends the run from the skip-intro flag, through the fills and the values
    // above, and the last goes on below
    if (i == 0)
      TIME(0x0800148C, 0x08001612, 0x080015FD, DMA3, DMA3, DMA3, IW, IW, IW, IW, IW, IW, DMA3, IW, DMA3, IW, IW, IW, DMA3,
           IW, IW, IW, DMA3, IW, DMA3, DMA3, DMA3, DMA3, DMA3, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
           IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    else if (i < 9) TIME(0x080015FC, 0x08001612, 0x080015FD, IW, IW);
  }

  gInputRecorder.mode = 0;
  gPhysicalInput = 0;
  gInputPlaybackData = NULL;
  gFrameCount = 0;

  for (i = 0; i < 15; i++) {
    gIntrTable[i] = gIntrTableTemplate[i];
    if (i == 0) TIME(0x080015FC, 0x08001644, 0x0800162D, IW, IW, IW, IW, IW, IW, ROM, IW);
    else if (i < 14) TIME(0x0800162C, 0x08001644, 0x0800162D, ROM, IW);
  }

  DMA3_FILL32(0, gBgOffsetsBuffer, sizeof(gBgOffsetsBuffer));
  gBgOffsetsHBlankPrimary = gBgOffsetsBuffer[0];
  gBgOffsetsHBlankSecondary = gBgOffsetsBuffer[1];
  gHBlankCopyTarget = NULL;
  gHBlankCopySize = 0;
  gNumHBlankCallbacks = 0;
  gNumHBlankIntrs = 0;
  DMA3_FILL32(0, gHBlankCallbacks, sizeof(gHBlankCallbacks));
  DMA3_FILL32(0, gHBlankIntrs, sizeof(gHBlankCallbacks));

  gNumVBlankCallbacks = 0;
  gNumVBlankIntrs = 0;
  DMA3_FILL32(0, gVBlankCallbacks, sizeof(gVBlankCallbacks));
  DMA3_FILL32(0, gVBlankIntrs, sizeof(gVBlankIntrs));

  TIME(0x0800162C, 0x080016BA, 0x080952A9, ROM, IW, DMA3, IW, IW, IW, IW, IW, IW, DMA3, DMA3, IW, IW, DMA3, DMA3);
  m4aSoundInit();
  TIME(0x080016BC, 0x080016C0, 0x08095845);
  m4aSoundMode(0x93F500);
  gExecSoundMain = TRUE;
  TIME(0x080016C2, 0x080016CA, 0x08002505, IW);

  TasksInit();
  TIME(0x080016CC, 0x080016CE, 0x08007B2D);
  EwramInitHeap();
  gVramHeapMaxTileSlots = 0x230;
  gVramHeapStartAddr = (u8 *)(OBJ_VRAM0 + 0x3A00);
  TIME(0x080016D0, 0x080016E2, 0x08007CC9, IW, IW);
  VramResetHeapState();

  TIME(0x080016E4, 0x080016E6, 0x08096C9D);
  errorIdentifying = IdentifyFlash();
  TIME(0x080016E8, 0x080016EC, errorIdentifying ? 0x080016F1 : 0x080016EF);
  if (errorIdentifying) {
    gFlags |= FLAGS_NO_FLASH_MEMORY;
    TIME(0x080016F0, 0x080016FC, 0x08001821, IW, IW);
  } else {
    TIME(0x080016EE, 0x080016EE, 0x08001819);
    TIME(0x08001818, 0x0800181E, 0x08096BCD);
    SetFlashTimerIntr(1, &gIntrTable[5]);
  }

  DMA3_COPY32(IntrMain, gIntrMainBuf, sizeof(gIntrMainBuf));
  INTR_VECTOR = gIntrMainBuf;

  REG_WRITE16(REG_IME, INTR_FLAG_VBLANK);
  REG_WRITE16(REG_IE, INTR_FLAG_VBLANK);
  REG_WRITE16(REG_DISPSTAT, DISPSTAT_HBLANK_INTR | DISPSTAT_VBLANK_INTR);

  DMA3_FILL32(0, gMultiSioSend, sizeof(gMultiSioSend));
  DMA3_FILL32(0, gMultiSioRecv, sizeof(gMultiSioRecv));
  gMultiSioStatusFlags = 0;
  gMultiSioEnabled = FALSE;
  TIME(0x08001820, 0x08001870, 0x0800032D, DMA3, IW, 0x04000208, 0x04000200, 0x04000004, DMA3, DMA3, IW, IW);
  MultiSioInit(0);
  TIME(0x08001872, 0x08001880, BACK);
}

/** EngineMainLoop, 0x080018BC: a frame of the game, for ever. The sound, the buttons, the link cable and every task,
 *  then the wait for the screen's blank lines, in which what the tasks drew goes to the screen. */
void EngineMainLoop(void) {
  TIME(0x080018BC, 0x080018C2, 0x080018C5);
  while (TRUE) {
    // (the frame's work is timed where the recording goes: the sound each frame, no link cable)
    gExecSoundMain = FALSE;
#ifndef MATCHING
    gba_link_busy();
    if (!(gFlags & FLAGS_UPDATE_WITH_CPU_SET)) TIME(0x080018C4, 0x080018D8, 0x08095321, IW, IW);
#endif
    // the call on the same line for both compilers, so the console's stack pairs the Dreamport's with the console's
    if (!(gFlags & FLAGS_UPDATE_WITH_CPU_SET)) m4aSoundMain();

    if (sLastCalledVblankFuncId == VBLANK_FUNC_ID_NONE) {
      TIME(0x080018DA, 0x080018E4, 0x0800227D, IW);
      GetInput();
      if (gMultiSioEnabled) gMultiSioStatusFlags = MultiSioMain(gMultiSioSend, gMultiSioRecv, 0);
#ifndef MATCHING
      else TIME(0x080018E6, 0x080018EC, 0x080018FD, IW);
#endif
      TIME(0x080018FC, 0x080018FE, 0x08002725);
      TasksExec();
    }

    gFlagsPreVBlank = gFlags;
#ifndef MATCHING
    TIME(0x08001900, 0x0800190A, 0x08097151u, IW, IW);
#endif
    VBlankIntrWait();
    // (from the wait's way back, the blank lines' work is timed where the screen goes up by DMA)
    TIME(0x08097154, 0x08097154, 0x0800190D);

    if (gFlags & FLAGS_UPDATE_WITH_CPU_SET) {
      UpdateScreenCpuSet();
      if (!(gFlags & FLAGS_PAUSE_GAME)) ClearOamBufferCpuSet();
    } else {
      TIME(0x0800190C, 0x08001916, 0x0800194D, IW);
      TIME(0x0800194C, 0x0800194E, 0x080019A1);
      UpdateScreenDma();
      if (!(gFlags & FLAGS_PAUSE_GAME)) {
        TIME(0x08001950, 0x0800195A, 0x08001C91, IW);
        ClearOamBufferDma();
        TIME(0x0800195C, 0x08001966, 0x08001979, IW);
      }
#ifndef MATCHING
      else TIME(0x08001950, 0x08001956, 0x08001969, IW);
#endif
    }

    if (gFlags & FLAGS_PAUSE_GAME) {
      gFlags |= FLAGS_PAUSED;
      TIME(0x08001968, 0x08001972, 0x0800197F, IW, IW);
    } else {
      gFlags &= ~FLAGS_PAUSED;
      TIME(0x08001978, 0x0800197C, 0x0800197F, IW);
    }

    // until the blank lines are over: each look at the display's status at its load's time
#ifdef MATCHING
    while (REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK) {}
#else
    TIME(0x0800197E, 0x0800197E, 0x08001981);
    if (REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK) {
      TIME(0x08001980, 0x0800198A, 0x0800198D, 0x04000004);
      while (REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK) TIME(0x0800198C, 0x08001994, 0x0800198D, 0x04000004);
      TIME(0x0800198C, 0x08001996, 0x080018C5, 0x04000004);
    } else {
      TIME(0x08001980, 0x08001988, 0x080018C5, 0x04000004);
    }
#endif
  }
}

/** ClearOamBufferDma, 0x08001C90: after a frame's V-blank, no line callbacks, the two buffers of lines' scroll swapped
 *  unless the game holds them, and every sprite of the next frame's list hidden. */
void ClearOamBufferDma(void) {
  gNumHBlankCallbacks = 0;
  gFlags &= ~FLAGS_EXECUTE_HBLANK_CALLBACKS;
  if (!(gFlags & FLAGS_20)) {
    if (gBgOffsetsHBlankPrimary == gBgOffsetsPrimary) {
      gBgOffsetsHBlankPrimary = gBgOffsetsSecondary;
      gBgOffsetsHBlankSecondary = gBgOffsetsPrimary;
      TIME(0x08001C90, 0x08001CC6, 0x08001CEB, IW, IW, IW, IW, IW, IW, IW, IW);
    } else {
      gBgOffsetsHBlankPrimary = gBgOffsetsPrimary;
      gBgOffsetsHBlankSecondary = gBgOffsetsSecondary;
      TIME(0x08001C90, 0x08001CBA, 0x08001CE1, IW, IW, IW, IW, IW);
      TIME(0x08001CE0, 0x08001CE8, 0x08001CEB, IW, IW, IW);
    }
  }
#ifndef MATCHING
  else TIME(0x08001C90, 0x08001CAE, 0x08001CEB, IW, IW, IW);
#endif
  gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  DMA3_FILL16(0x200, gOamBuffer + 32 * 0, OAM_SIZE / 4);
  DMA3_FILL16(0x200, gOamBuffer + 32 * 1, OAM_SIZE / 4);
  DMA3_FILL16(0x200, gOamBuffer + 32 * 2, OAM_SIZE / 4);
  DMA3_FILL16(0x200, gOamBuffer + 32 * 3, OAM_SIZE / 4);
  gNumVBlankCallbacks = 0;
  gFlags &= ~FLAGS_EXECUTE_VBLANK_CALLBACKS;
  TIME(0x08001CEA, 0x08001D5C, BACK, IW, IW, IW, DMA3, IW, DMA3, IW, DMA3, IW, DMA3, IW, IW, IW);
}

/** GetInput, 0x0800227C: the buttons held, and those pressed and let go since the last frame, or those of a demo
 *  played back. A button held long enough is pressed again, after its first wait and then every few frames. */
void GetInput(void) {
  s8 i;
  u8 *repeatKeyCounters = gRepeatedKeysTestCounter, *firstIntervals = gKeysFirstRepeatIntervals, *continuedHoldIntervals = gKeysContinuedRepeatIntervals;

  gInput = ~REG_READ16(REG_KEYINPUT) & KEYS_MASK;
  gPhysicalInput = gInput;

  if (gInputRecorder.mode == RECORDER_RECORD) InputRecorderWrite(gInput);
  else if (gInputRecorder.mode == RECORDER_PLAYBACK) gInput = InputRecorderRead();
#ifndef MATCHING
  // (timed with the recorder off, and each button as one not held)
  else {
    TIME(0x0800227C, 0x080022A6, 0x080022D1, 0x04000130, IW, IW, IW);
    TIME(0x080022D0, 0x080022D2, 0x080022DB);
  }
#endif

  gPressedKeys = (gInput ^ gPrevInput) & gInput;
  gReleasedKeys = (gInput ^ gPrevInput) & gPrevInput;
  gPrevInput = gInput;
  gRepeatedKeys = gPressedKeys;

  for (i = 0; i < 10; i++) {
    if (!((gInput >> i) & 1)) {
      repeatKeyCounters[i] = firstIntervals[i];
#ifndef MATCHING
      if (i == 0) TIME(0x080022DA, 0x0800231E, 0x08002353, IW, IW, IW, IW, IW, IW, IW, IW, IW);
      else TIME(0x08002302, 0x0800231E, 0x08002353, IW, IW, IW);
#endif
    } else if (repeatKeyCounters[i] > 0) {
      repeatKeyCounters[i]--;
#ifndef MATCHING
      if (i == 0) TIME(0x080022DA, 0x08002312, 0x08002335, IW, IW, IW, IW, IW, IW, IW);
      else TIME(0x08002302, 0x08002312, 0x08002335, IW);
      TIME(0x08002334, 0x0800233E, 0x08002351, IW);
      TIME(0x08002350, 0x08002350, 0x08002353, IW);
#endif
    } else {
      gRepeatedKeys |= 1 << i;
      repeatKeyCounters[i] = continuedHoldIntervals[i];
#ifndef MATCHING
      if (i == 0) TIME(0x080022DA, 0x08002312, 0x08002335, IW, IW, IW, IW, IW, IW, IW);
      else TIME(0x08002302, 0x08002312, 0x08002335, IW);
      TIME(0x08002334, 0x0800233A, 0x08002341, IW);
      TIME(0x08002340, 0x08002350, 0x08002353, IW, IW, IW, IW);
#endif
    }
#ifndef MATCHING
    if (i < 9) TIME(0x08002352, 0x0800235E, 0x08002303);
    else TIME(0x08002352, 0x0800236A, BACK);
#endif
  }
}

/** HBlankIntr, 0x0800236C: at the end of each line of the picture, what the game asked to run there. */
void HBlankIntr(void) {
  u8 i;
  u8 vcount = REG_READ8(REG_VCOUNT);

  // (timed on each path, and what the lines' callbacks do as far as their twins time it: each is called through the
  // compiler's `bx r1`)
  if (vcount < DISPLAY_HEIGHT) {
    TIME(0x0800236C, 0x08002376, 0x08002379, 0x04000006);
    TIME(0x08002378, 0x08002380, gNumHBlankIntrs != 0 ? 0x08002383 : 0x0800239F, IW);
    for (i = 0; i < gNumHBlankIntrs; i++) {
      TIME(i == 0 ? 0x08002382 : 0x08002384, 0x0800238E, 0x080971B1, IW);
      TIME(0x080971B0, 0x080971B0, (u32)gHBlankIntrs[i]);
      CALL(gHBlankIntrs[i])(vcount);
      TIME(0x08002390, 0x0800239C, i + 1 < gNumHBlankIntrs ? 0x08002385 : 0x0800239F, IW);
    }
  } else {
    TIME(0x0800236C, 0x08002376, 0x0800239F, 0x04000006);
  }
  REG_WRITE16(REG_IF, INTR_FLAG_HBLANK);
  TIME(0x0800239E, 0x080023A8, BIOS_BACK, 0x04000202);
}

// The interrupts the game has nothing to do at, in its table from power-on: each only says it was seen to.

/** Dma0Intr, 0x080023C8: DMA channel 0's interrupt seen to. */
void Dma0Intr(void) { REG_WRITE16(REG_IF, 0x0100); }

/** Dma1Intr, 0x080023D8: DMA channel 1's interrupt seen to. */
void Dma1Intr(void) { REG_WRITE16(REG_IF, 0x0200); }

/** Dma2Intr, 0x080023E8: DMA channel 2's interrupt seen to. */
void Dma2Intr(void) { REG_WRITE16(REG_IF, 0x0400); }

/** Dma3Intr, 0x080023F8: DMA channel 3's interrupt seen to. */
void Dma3Intr(void) { REG_WRITE16(REG_IF, 0x0800); }

/** Timer0Intr, 0x08002408: timer 0's interrupt seen to. */
void Timer0Intr(void) { REG_WRITE16(REG_IF, 0x0008); }

/** Timer1Intr, 0x08002414: timer 1's interrupt seen to. */
void Timer1Intr(void) { REG_WRITE16(REG_IF, 0x0010); }

/** Timer2Intr, 0x08002420: timer 2's interrupt seen to. */
void Timer2Intr(void) { REG_WRITE16(REG_IF, 0x0020); }

/** KeypadIntr, 0x0800242C: the buttons' interrupt seen to. */
void KeypadIntr(void) { REG_WRITE16(REG_IF, 0x1000); }

/** GamepakIntr, 0x0800243C: the cartridge's interrupt seen to. */
void GamepakIntr(void) { REG_WRITE16(REG_IF, 0x2000); }

/** DummyFunc, 0x0800244C: nothing, for an interrupt nobody sees to. */
void DummyFunc(void) {}

/** ClearOamBufferCpuSet, 0x08002450: ClearOamBufferDma's work through the BIOS's fast copier, for the screens that ask
 *  for it: no line callbacks, the two buffers of lines' scroll swapped unless the game holds them, and every sprite of
 *  the next frame's list hidden. (Not timed: no recording asks for the copiers yet.) */
void ClearOamBufferCpuSet(void) {
  gNumHBlankCallbacks = 0;
  gFlags &= ~FLAGS_EXECUTE_HBLANK_CALLBACKS;
  if (!(gFlags & FLAGS_20)) {
    if (gBgOffsetsHBlankPrimary == gBgOffsetsPrimary) {
      gBgOffsetsHBlankPrimary = gBgOffsetsSecondary;
      gBgOffsetsHBlankSecondary = gBgOffsetsPrimary;
    } else {
      gBgOffsetsHBlankPrimary = gBgOffsetsPrimary;
      gBgOffsetsHBlankSecondary = gBgOffsetsSecondary;
    }
  }
  gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  CpuFastFill(0x200, gOamBuffer, sizeof(gOamBuffer));
  gNumVBlankCallbacks = 0;
  gFlags &= ~FLAGS_EXECUTE_VBLANK_CALLBACKS;
}

/** AgbMain, 0x080024F0: where the cartridge's start hands over. The engine, then the game, then the loop. */
void AgbMain(void) {
  TIME(0x080024F0, 0x080024F4, 0x08001405);
  EngineInit();
  TIME(0x080024F6, 0x080024F8, 0x0801A51D);
  GameInit();
  TIME(0x080024FA, 0x080024FC, 0x080018BD);
  EngineMainLoop();
}
