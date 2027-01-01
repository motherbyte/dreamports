// The engine's start, its loop and its interrupts. Every copy and fill by DMA is waited for before the next, as the third
// game's engine does.
#include "core.h"
#include "dma.h"
#include "malloc.h"
#include "screen.h"
#include "task.h"
#include "time.h"
#ifndef MATCHING
#include "link.h"
#endif

/** The memory the cartridge that started this one over the link cable leaves its own program in. */
#define MULTIBOOT_SAVED 0x02035000
// a copy or fill by DMA channel 3 with the first look at whether it's done, which it is
#define DMA3_DONE DMA3, 0x040000DCu

/** EngineInit, 0x080BB664: the engine from power-on. The console's wait states, the screen and every list the engine
 *  keeps emptied, the interrupt handler copied to the fast work memory, the sound, the task list, the heaps, the save
 *  memory, the interrupts and the link cable. Start, Select, B and A held at power-on skip the story's opening. */
void EngineInit(void) {
  s16 i;
  u16 errorIdentifying;

  REG_WRITE16(REG_IME, 0);
  REG_WRITE16(REG_WAITCNT, 0x4014);
  gFlags = 0;
  gFlagsPreVBlank = 0;
  gUnknown_030035A4 = ~0;

  if ((REG_READ16(REG_RCNT) & 0xC000) != 0x8000) {
    TIME(0x080BB664, 0x080BB6B8, 0x080BB6BB, 0x04000208, 0x04000204, IW, IW, IW, 0x04000134);
    gFlags = FLAGS_200;
    DMA3_COPY16(0x0600C000, MULTIBOOT_SAVED, 0xA000);
    DMA_WAIT(3);
    TIME(0x080BB6BA, 0x080BB6D6, 0x080BB6D9, IW, DMA3_DONE);
  }
#ifndef MATCHING
  else TIME(0x080BB664, 0x080BB6B8, 0x080BB6D9, 0x04000208, 0x04000204, IW, IW, IW, 0x04000134);
#endif

  if (gInput == (START_BUTTON | SELECT_BUTTON | B_BUTTON | A_BUTTON)) {
    gFlags |= FLAGS_SKIP_INTRO;
    TIME(0x080BB6D8, 0x080BB6E6, 0x080BB72B, IW, IW);
  } else {
    gFlags = 0;
    TIME(0x080BB6D8, 0x080BB6DC, 0x080BB729, IW);
    TIME(0x080BB728, 0x080BB728, 0x080BB72B);
  }

  DMA3_FILL32(0, VRAM, VRAM_SIZE);
  DMA_WAIT(3);
  TIME(0x080BB72A, 0x080BB74A, 0x080BB755, IW, DMA3_DONE);
  DMA3_FILL32(0, OAM, OAM_SIZE);
  DMA_WAIT(3);
  TIME(0x080BB754, 0x080BB772, 0x080BB77D, DMA3_DONE);
  DMA3_FILL32(0, PLTT, PLTT_SIZE);
  DMA_WAIT(3);
  TIME(0x080BB77C, 0x080BB79A, 0x080BB7A5, DMA3_DONE);

  sLastCalledVblankFuncId = VBLANK_FUNC_ID_NONE;
  gBackgroundsCopyQueueCursor = 0;
  gBackgroundsCopyQueueIndex = 0;
  gBgSpritesCount = 0;
  gVramGraphicsCopyCursor = 0;
  gVramGraphicsCopyQueueIndex = 0;
  DMA3_FILL32(0, gBgSprites_Unknown2, sizeof(gBgSprites_Unknown2));
  DMA_WAIT(3);
  TIME(0x080BB7A4, 0x080BB7DC, 0x080BB7E7, IW, IW, IW, IW, IW, IW, DMA3_DONE);
  *(u32 *)gBgSprites_Unknown1 = 0;
  DMA3_FILL32(0, gBgScrollRegs, sizeof(gBgScrollRegs));
  DMA_WAIT(3);
  TIME(0x080BB7E6, 0x080BB808, 0x080BB813, IW, DMA3_DONE);

  gSpriteOffset.x = 0;
  gSpriteOffset.y = 0;
  gDispCnt = DISPCNT_FORCED_BLANK;
  DMA3_FILL32(0, gVramGraphicsCopyQueue, sizeof(gVramGraphicsCopyQueue));
  DMA_WAIT(3);
  TIME(0x080BB812, 0x080BB83C, 0x080BB847, IW, IW, IW, DMA3_DONE);
  gOamFreeIndex = 0;
  gOamFirstPausedIndex = 0;
  DMA3_FILL16(0x200, gOamBuffer, sizeof(gOamBuffer));
  DMA_WAIT(3);
  TIME(0x080BB846, 0x080BB870, 0x080BB87B, IW, IW, IW, DMA3_DONE);
  DMA3_FILL16(0x200, gOamMallocBuffer, sizeof(gOamMallocBuffer));
  DMA_WAIT(3);
  TIME(0x080BB87A, 0x080BB89A, 0x080BB8A5, IW, DMA3_DONE);
  DMA3_FILL32(~0, gOamMallocOrders_StartIndex, sizeof(gOamMallocOrders_StartIndex));
  DMA_WAIT(3);
  TIME(0x080BB8A4, 0x080BB8C4, 0x080BB8CF, DMA3_DONE);
  DMA3_FILL32(~0, gOamMallocOrders_EndIndex, sizeof(gOamMallocOrders_EndIndex));
  DMA_WAIT(3);
  TIME(0x080BB8CE, 0x080BB8EE, 0x080BB8F9, DMA3_DONE);
  DMA3_FILL32(0, gObjPalette, sizeof(gObjPalette));
  DMA_WAIT(3);
  TIME(0x080BB8F8, 0x080BB916, 0x080BB921, DMA3_DONE);
  DMA3_FILL32(0, gBgPalette, sizeof(gBgPalette));
  DMA_WAIT(3);
  TIME(0x080BB920, 0x080BB93E, 0x080BB949, DMA3_DONE);
  TIME(0x080BB948, 0x080BB94A, 0x080C47C1);
  InitRgbMap();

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

  gNextFreeAffineIndex = 0;
  gSpriteTransformRotation = 0;
  gSpriteTransformScaleX = 0x100;
  gSpriteTransformScaleY = 0x100;
  gUnknown_03003F3C = 0;
  gUnknown_03006204 = 0;
  gSpriteTransformX = 0;
  gSpriteTransformY = 0;
  gSpriteTransformScaleUnknown = 0x100;

  gWinRegs[0] = 0;
  gWinRegs[1] = 0;
  gWinRegs[2] = 0;
  gWinRegs[3] = 0;
  gWinRegs[4] = 0;
  gWinRegs[5] = 0;

  gBldRegs.bldCnt = 0;
  gBldRegs.bldAlpha = 0;
  gBldRegs.bldY = 0;

  gPseudoRandom = 0;
  TIME(0x080BB94C, 0x080BB9B4, 0x080BB9B7, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);

  for (i = 0; i < 10; i++) {
    gKeysFirstRepeatIntervals[i] = 20;
    gKeysContinuedRepeatIntervals[i] = 8;
    TIME(0x080BB9B6, 0x080BB9CC, i < 9 ? 0x080BB9B7 : 0x080BB9CF, IW, IW);
  }

  gInputRecorder.mode = 0;
  gPhysicalInput = 0;
  gInputPlaybackData = NULL;
  gFrameCount = 0;
  TIME(0x080BB9CE, 0x080BB9FA, 0x080BB9FD, IW, IW, IW, IW);

  for (i = 0; i < 15; i++) {
    gIntrTable[i] = gIntrTableTemplate[i];
    TIME(0x080BB9FC, 0x080BBA14, i < 14 ? 0x080BB9FD : 0x080BBA17, ROM, IW);
  }

  DMA3_FILL32(0, gBgOffsetsBuffer, sizeof(gBgOffsetsBuffer));
  DMA_WAIT(3);
  TIME(0x080BBA16, 0x080BBA32, 0x080BBA3D, DMA3_DONE);
  gBgOffsetsHBlankPrimary = gBgOffsetsBuffer[0];
  gBgOffsetsHBlankSecondary = gBgOffsetsBuffer[1];
  gHBlankCopyTarget = NULL;
  gHBlankCopySize = 0;
  gNumHBlankCallbacks = 0;
  gNumHBlankIntrs = 0;
  DMA3_FILL32(0, gHBlankCallbacks, sizeof(gHBlankCallbacks));
  DMA_WAIT(3);
  TIME(0x080BBA3C, 0x080BBA74, 0x080BBA7F, IW, IW, IW, IW, IW, IW, DMA3_DONE);
  DMA3_FILL32(0, gHBlankIntrs, sizeof(gHBlankCallbacks));
  DMA_WAIT(3);
  TIME(0x080BBA7E, 0x080BBA9C, 0x080BBB79, DMA3_DONE);
  TIME(0x080BBB78, 0x080BBB78, 0x080BBB83);

  gNumVBlankCallbacks = 0;
  gNumVBlankIntrs = 0;
  DMA3_FILL32(0, gVBlankCallbacks, sizeof(gVBlankCallbacks));
  DMA_WAIT(3);
  TIME(0x080BBB82, 0x080BBBAA, 0x080BBBB5, IW, IW, DMA3_DONE);
  DMA3_FILL32(0, gVBlankIntrs, sizeof(gVBlankIntrs));
  DMA_WAIT(3);
  TIME(0x080BBBB4, 0x080BBBD2, 0x080BBBDD, DMA3_DONE);

  TIME(0x080BBBDC, 0x080BBBDE, 0x080BA171);
  m4aSoundInit();
  TIME(0x080BBBE0, 0x080BBBE4, 0x080BA70D);
  m4aSoundMode(0x93A600);
  gExecSoundMain = TRUE;
  TIME(0x080BBBE6, 0x080BBBEE, 0x080BCA85, IW);

  TasksInit();
  TIME(0x080BBBF0, 0x080BBBF2, 0x080C673D);
  EwramInitHeap();
  gVramHeapMaxTileSlots = 0x2F0;
  gVramHeapStartAddr = (u8 *)(OBJ_VRAM0 + 0x2200);
  TIME(0x080BBBF4, 0x080BBC06, 0x080C2F55, IW, IW);
  VramResetHeapState();

  TIME(0x080BBC08, 0x080BBC0A, 0x080C6D21);
  errorIdentifying = IdentifyFlash();
  TIME(0x080BBC0C, 0x080BBC10, errorIdentifying ? 0x080BBC13 : 0x080BBC51);
  if (errorIdentifying) {
    gFlags |= FLAGS_NO_FLASH_MEMORY;
    TIME(0x080BBC12, 0x080BBC1E, 0x080BBC59, IW, IW);
  } else {
    TIME(0x080BBC50, 0x080BBC56, 0x080C6909);
    SetFlashTimerIntr(1, &gIntrTable[5]);
  }

  DMA3_COPY32(IntrMain, gIntrMainBuf, sizeof(gIntrMainBuf));
  DMA_WAIT(3);
  TIME(0x080BBC58, 0x080BBC78, 0x080BBC83, DMA3_DONE);
  INTR_VECTOR = gIntrMainBuf;

  REG_WRITE16(REG_IE, INTR_FLAG_VBLANK);
  REG_WRITE16(REG_DISPSTAT, DISPSTAT_HBLANK_INTR | DISPSTAT_VBLANK_INTR);
  REG_WRITE16(REG_IME, INTR_FLAG_VBLANK);

  DMA3_FILL32(0, gMultiSioSend, sizeof(gMultiSioSend));
  DMA_WAIT(3);
  TIME(0x080BBC82, 0x080BBCB2, 0x080BBCBD, IW, 0x04000200, 0x04000004, 0x04000208, DMA3_DONE);
  DMA3_FILL32(0, gMultiSioRecv, sizeof(gMultiSioRecv));
  DMA_WAIT(3);
  TIME(0x080BBCBC, 0x080BBCD8, 0x080BBCE3, DMA3_DONE);
  gMultiSioStatusFlags = 0;
  gMultiSioEnabled = FALSE;
  TIME(0x080BBCE2, 0x080BBCEC, 0x080C2FFD, IW, IW);
  MultiSioInit(0);
  gUnknown_0300620C = 0;
  gUnknown_03002BF0 = 0;
  gUnknown_03002C60 = 0;
  TIME(0x080BBCEE, 0x080BBD08, BACK, IW, IW, IW);
}

/** EngineMainLoop, 0x080BBD54: a frame of the game, for ever. The buttons, the link cable or the Game Boy Player and
 *  every task, then the wait for the screen's blank lines, in which what the tasks drew goes to the screen, and the
 *  sound. */
void EngineMainLoop(void) {
  TIME(0x080BBD54, 0x080BBD5A, 0x080BBD5D);
  while (TRUE) {
    gExecSoundMain = FALSE;
    TIME(0x080BBD5C, 0x080BBD6C, (gFlags & FLAGS_40000) ? 0x080BBD6F : 0x080BBD73, IW, IW);
    if (gFlags & FLAGS_40000) {
      TIME(0x080BBD6E, 0x080BBD70, 0x080BC7FD);
      sub_80BC7FC();
    }
#ifndef MATCHING
    gba_link_busy();
#endif

    TIME(0x080BBD72, 0x080BBD78, sLastCalledVblankFuncId == VBLANK_FUNC_ID_NONE ? 0x080BBD7B : 0x080BBDCD, IW);
    if (sLastCalledVblankFuncId == VBLANK_FUNC_ID_NONE) {
      TIME(0x080BBD7A, 0x080BBD7C, 0x080BC70D);
      GetInput();
      TIME(0x080BBD7E, 0x080BBD84, gMultiSioEnabled ? 0x080BBD87 : 0x080BBDB5, IW);
      if (gMultiSioEnabled) {
        TIME(0x080BBD86, 0x080BBD8E, 0x080C3109);
        gMultiSioStatusFlags = MultiSioMain(gMultiSioSend, gMultiSioRecv, 0);
        TIME(0x080BBD90, 0x080BBD94, 0x080BBDC9, IW);
      } else if ((gFlags & (FLAGS_RUNNING_ON_GB_PLAYER | FLAGS_10000)) == FLAGS_RUNNING_ON_GB_PLAYER) {
        TIME(0x080BBDB4, 0x080BBDC2, 0x080BBDC5, IW);
        TIME(0x080BBDC4, 0x080BBDC6, 0x080C6581);
        GBPlayerSioStart();
      }
#ifndef MATCHING
      else TIME(0x080BBDB4, 0x080BBDC2, 0x080BBDC9, IW);
#endif
      TIME(0x080BBDC8, 0x080BBDCA, 0x080BCCA1);
      TasksExec();
    }

    gFlagsPreVBlank = gFlags;
#ifndef MATCHING
    TIME(0x080BBDCC, 0x080BBDD6, 0x080C71E5u, IW, IW);
#endif
    VBlankIntrWait();
    TIME(0x080C71E8, 0x080C71E8, 0x080BBDD9);
    gNextFreeAffineIndex = 0;
    TIME(0x080BBDD8, 0x080BBDE8, (gFlags & FLAGS_UPDATE_WITH_CPU_SET) ? 0x080BBDEB : 0x080BBE09, IW, IW);

    if (gFlags & FLAGS_UPDATE_WITH_CPU_SET) {
      TIME(0x080BBDEA, 0x080BBDEC, 0x080BC229);
      UpdateScreenCpuSet();
      TIME(0x080BBDEE, 0x080BBDF4, (gFlags & FLAGS_PAUSE_GAME) ? 0x080BBE25 : 0x080BBDF7, IW);
      if (!(gFlags & FLAGS_PAUSE_GAME)) {
        TIME(0x080BBDF6, 0x080BBDF8, 0x080BC9D5);
        ClearOamBufferCpuSet();
        TIME(0x080BBDFA, 0x080BBDFA, 0x080BBE19);
        TIME(0x080BBE18, 0x080BBE22, 0x080BBE39, IW);
      }
    } else {
      TIME(0x080BBE08, 0x080BBE0A, 0x080BBE75);
      UpdateScreenDma();
      TIME(0x080BBE0C, 0x080BBE12, (gFlags & FLAGS_PAUSE_GAME) ? 0x080BBE25 : 0x080BBE15, IW);
      if (!(gFlags & FLAGS_PAUSE_GAME)) {
        TIME(0x080BBE14, 0x080BBE16, 0x080BC149);
        ClearOamBufferDma();
        TIME(0x080BBE18, 0x080BBE22, 0x080BBE39, IW);
      }
    }

    if (gFlags & FLAGS_PAUSE_GAME) {
      gFlags |= FLAGS_PAUSED;
      TIME(0x080BBE24, 0x080BBE30, 0x080BBE3F, IW, IW);
    } else {
      gFlags &= ~FLAGS_PAUSED;
      TIME(0x080BBE38, 0x080BBE3C, 0x080BBE3F, IW);
    }

    TIME(0x080BBE3E, 0x080BBE48, (gFlags & FLAGS_UPDATE_WITH_CPU_SET) ? 0x080BBE4F : 0x080BBE4B, IW);
#ifndef MATCHING
    if (!(gFlags & FLAGS_UPDATE_WITH_CPU_SET)) TIME(0x080BBE4A, 0x080BBE4C, 0x080BA1E9);
#endif
    // the call on the same line for both compilers, so the console's stack pairs the Dreamport's with the console's
    if (!(gFlags & FLAGS_UPDATE_WITH_CPU_SET)) m4aSoundMain();

    // until the blank lines are over: each look at the display's status at its load's time
#ifdef MATCHING
    while (REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK) {}
#else
    TIME(0x080BBE4E, 0x080BBE4E, 0x080BBE51);
    if (REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK) {
      TIME(0x080BBE50, 0x080BBE58, 0x080BBE5D, 0x04000004);
      TIME(0x080BBE5C, 0x080BBE5C, 0x080BBE5F);
      while (REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK) TIME(0x080BBE5E, 0x080BBE66, 0x080BBE5F, 0x04000004);
      TIME(0x080BBE5E, 0x080BBE68, 0x080BBD5D, 0x04000004);
    } else {
      TIME(0x080BBE50, 0x080BBE5A, 0x080BBD5D, 0x04000004);
    }
#endif
  }
}

/** ClearOamBufferDma, 0x080BC148: after a frame's V-blank, no line callbacks, the two buffers of lines' scroll swapped
 *  unless the game holds them, and every sprite of the next frame's list hidden. */
void ClearOamBufferDma(void) {
  gNumHBlankCallbacks = 0;
  gFlags &= ~FLAGS_EXECUTE_HBLANK_CALLBACKS;
  if (!(gFlags & FLAGS_20)) {
    if (gBgOffsetsHBlankPrimary == gBgOffsetsBuffer[0]) {
      gBgOffsetsHBlankPrimary = gBgOffsetsBuffer[1];
      gBgOffsetsHBlankSecondary = gBgOffsetsBuffer[0];
      TIME(0x080BC148, 0x080BC17E, 0x080BC1A1, IW, IW, IW, IW, IW, IW);
    } else {
      gBgOffsetsHBlankPrimary = gBgOffsetsBuffer[0];
      gBgOffsetsHBlankSecondary = gBgOffsetsBuffer[1];
      TIME(0x080BC148, 0x080BC170, 0x080BC195, IW, IW, IW, IW);
      TIME(0x080BC194, 0x080BC19E, 0x080BC1A1, IW, IW);
    }
  }
#ifndef MATCHING
  else TIME(0x080BC148, 0x080BC166, 0x080BC1A1, IW, IW, IW);
#endif
  gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  DMA3_FILL16(0x200, gOamBuffer + 32 * 0, OAM_SIZE / 4);
  DMA3_FILL16(0x200, gOamBuffer + 32 * 1, OAM_SIZE / 4);
  DMA3_FILL16(0x200, gOamBuffer + 32 * 2, OAM_SIZE / 4);
  DMA3_FILL16(0x200, gOamBuffer + 32 * 3, OAM_SIZE / 4);
  gNumVBlankCallbacks = 0;
  gFlags &= ~FLAGS_EXECUTE_VBLANK_CALLBACKS;
  TIME(0x080BC1A0, 0x080BC212, BACK, IW, IW, IW, DMA3, IW, DMA3, IW, DMA3, IW, DMA3, IW, IW, IW);
}

/** GetInput, 0x080BC70C: the buttons held, and those pressed and let go since the last frame, or those of a demo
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
    TIME(0x080BC70C, 0x080BC736, 0x080BC761, 0x04000130, IW, IW, IW);
    TIME(0x080BC760, 0x080BC762, 0x080BC76B);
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
      if (i == 0) TIME(0x080BC76A, 0x080BC7AE, 0x080BC7E3, IW, IW, IW, IW, IW, IW, IW, IW, IW);
      else TIME(0x080BC792, 0x080BC7AE, 0x080BC7E3, IW, IW, IW);
#endif
    } else if (repeatKeyCounters[i] > 0) {
      repeatKeyCounters[i]--;
#ifndef MATCHING
      if (i == 0) TIME(0x080BC76A, 0x080BC7A2, 0x080BC7C5, IW, IW, IW, IW, IW, IW, IW);
      else TIME(0x080BC792, 0x080BC7A2, 0x080BC7C5, IW);
      TIME(0x080BC7C4, 0x080BC7CE, 0x080BC7E1, IW);
      TIME(0x080BC7E0, 0x080BC7E0, 0x080BC7E3, IW);
#endif
    } else {
      gRepeatedKeys |= 1 << i;
      repeatKeyCounters[i] = continuedHoldIntervals[i];
#ifndef MATCHING
      if (i == 0) TIME(0x080BC76A, 0x080BC7A2, 0x080BC7C5, IW, IW, IW, IW, IW, IW, IW);
      else TIME(0x080BC792, 0x080BC7A2, 0x080BC7C5, IW);
      TIME(0x080BC7C4, 0x080BC7CA, 0x080BC7D1, IW);
      TIME(0x080BC7D0, 0x080BC7E0, 0x080BC7E3, IW, IW, IW, IW);
#endif
    }
#ifndef MATCHING
    if (i < 9) TIME(0x080BC7E2, 0x080BC7EE, 0x080BC793);
    else TIME(0x080BC7E2, 0x080BC7FA, BACK);
#endif
  }
}

/** HBlankIntr, 0x080BC8E4: at the end of each line of the picture, what the game asked to run there. */
void HBlankIntr(void) {
  u8 i;
  u8 vcount = REG_READ8(REG_VCOUNT);

  // (timed on each path, and what the lines' callbacks do as far as their twins time it: each is called through the
  // compiler's `bx r1`)
  if (vcount < DISPLAY_HEIGHT) {
    TIME(0x080BC8E4, 0x080BC8EE, 0x080BC8F1, 0x04000006);
    TIME(0x080BC8F0, 0x080BC8F8, gNumHBlankIntrs != 0 ? 0x080BC8FB : 0x080BC917, IW);
    for (i = 0; i < gNumHBlankIntrs; i++) {
      TIME(i == 0 ? 0x080BC8FA : 0x080BC8FC, 0x080BC906, 0x080C816D, IW);
      TIME(0x080C816C, 0x080C816C, (u32)gHBlankIntrs[i]);
      CALL(gHBlankIntrs[i])(vcount);
      TIME(0x080BC908, 0x080BC914, i + 1 < gNumHBlankIntrs ? 0x080BC8FD : 0x080BC917, IW);
    }
  } else {
    TIME(0x080BC8E4, 0x080BC8EE, 0x080BC917, 0x04000006);
  }
  REG_WRITE16(REG_IF, INTR_FLAG_HBLANK);
  TIME(0x080BC916, 0x080BC920, BIOS_BACK, 0x04000202);
}

// The interrupts the game has nothing to do at, in its table from power-on: each only says it was seen to.

/** Dma0Intr, 0x080BC940: DMA channel 0's interrupt seen to. */
void Dma0Intr(void) { REG_WRITE16(REG_IF, 0x0100); }

/** Dma1Intr, 0x080BC950: DMA channel 1's interrupt seen to. */
void Dma1Intr(void) { REG_WRITE16(REG_IF, 0x0200); }

/** Dma2Intr, 0x080BC960: DMA channel 2's interrupt seen to. */
void Dma2Intr(void) { REG_WRITE16(REG_IF, 0x0400); }

/** Dma3Intr, 0x080BC970: DMA channel 3's interrupt seen to. */
void Dma3Intr(void) { REG_WRITE16(REG_IF, 0x0800); }

/** Timer0Intr, 0x080BC980: timer 0's interrupt seen to. */
void Timer0Intr(void) { REG_WRITE16(REG_IF, 0x0008); }

/** Timer1Intr, 0x080BC98C: timer 1's interrupt seen to. */
void Timer1Intr(void) { REG_WRITE16(REG_IF, 0x0010); }

/** Timer2Intr, 0x080BC998: timer 2's interrupt seen to. */
void Timer2Intr(void) { REG_WRITE16(REG_IF, 0x0020); }

/** KeypadIntr, 0x080BC9B0: the buttons' interrupt seen to. */
void KeypadIntr(void) { REG_WRITE16(REG_IF, 0x1000); }

/** GamepakIntr, 0x080BC9C0: the cartridge's interrupt seen to. */
void GamepakIntr(void) { REG_WRITE16(REG_IF, 0x2000); }

/** Timer3Intr, 0x080BC9A4: timer 3's interrupt seen to. */
void Timer3Intr(void) { REG_WRITE16(REG_IF, 0x0040); }

/** VCountIntr, 0x080BC934: the interrupt of the line the game asked for, seen to. */
void VCountIntr(void) { REG_WRITE16(REG_IF, 0x0004); }

/** DummyFunc, 0x080BC9D0: nothing, for an interrupt nobody sees to. */
void DummyFunc(void) {}

/** ClearOamBufferCpuSet, 0x080BC9D4: ClearOamBufferDma's work through the BIOS's fast copier, for the screens that ask
 *  for it. (Not timed: no recording asks for the copiers yet.) */
void ClearOamBufferCpuSet(void) {
  gNumHBlankCallbacks = 0;
  gFlags &= ~FLAGS_EXECUTE_HBLANK_CALLBACKS;
  if (!(gFlags & FLAGS_20)) {
    if (gBgOffsetsHBlankPrimary == gBgOffsetsBuffer[0]) {
      gBgOffsetsHBlankPrimary = gBgOffsetsBuffer[1];
      gBgOffsetsHBlankSecondary = gBgOffsetsBuffer[0];
    } else {
      gBgOffsetsHBlankPrimary = gBgOffsetsBuffer[0];
      gBgOffsetsHBlankSecondary = gBgOffsetsBuffer[1];
    }
  }
  gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  CpuFastFill(0x200, gOamBuffer, sizeof(gOamBuffer));
  gNumVBlankCallbacks = 0;
  gFlags &= ~FLAGS_EXECUTE_VBLANK_CALLBACKS;
}

/** AgbMain, 0x080BCA70: where the cartridge's start hands over. The engine, then the game, then the loop. */
void AgbMain(void) {
  TIME(0x080BCA70, 0x080BCA74, 0x080BB665);
  EngineInit();
  TIME(0x080BCA76, 0x080BCA78, 0x080001CD);
  GameInit();
  TIME(0x080BCA7A, 0x080BCA7C, 0x080BBD55);
  EngineMainLoop();
}
