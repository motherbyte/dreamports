// What goes to the screen each V-blank.
#include "screen.h"
#include "time.h"
#include "core.h"
#include "dma.h"

/** UpdateScreenDma, 0x080BBE74: in the V-blank, the registers the game keeps go to the console's, with the palettes
 *  that changed, the line callbacks and copy the game asked for, and the sprites' list. Then the V-blank's callbacks,
 *  and as many of the V-blank's steps as the blank lines leave time for, from the one the last V-blank stopped at. */
void UpdateScreenDma(void) {
  u8 i, j = 0;

  // (each of the original's runs is timed after the work it does, on whichever path the game's flags take. The V-blank's
  // callbacks are timed as far as their calls, and their own work as far as their twins time it)
  REG_WRITE16(REG_DISPCNT, gDispCnt);
  DMA_COPY32(3, gBgCntRegs, 0x04000000 + REG_BG0CNT, sizeof(gBgCntRegs));
  TIME(0x080BBE74, 0x080BBEA2, (gFlags & FLAGS_UPDATE_BACKGROUND_PALETTES) ? 0x080BBEA5 : 0x080BBEB9, IW, 0x04000000, DMA3, IW);

  if (gFlags & FLAGS_UPDATE_BACKGROUND_PALETTES) {
    DMA_COPY32(3, gBgPalette, BG_PLTT, 0x200);
    gFlags ^= FLAGS_UPDATE_BACKGROUND_PALETTES;
    TIME(0x080BBEA4, 0x080BBEB6, 0x080BBEB9, DMA3, IW);
  }
  TIME(0x080BBEB8, 0x080BBEC0, (gFlags & FLAGS_UPDATE_SPRITE_PALETTES) ? 0x080BBEC3 : 0x080BBED7, IW);
  if (gFlags & FLAGS_UPDATE_SPRITE_PALETTES) {
    DMA_COPY32(3, gObjPalette, OBJ_PLTT, 0x200);
    gFlags ^= FLAGS_UPDATE_SPRITE_PALETTES;
    TIME(0x080BBEC2, 0x080BBED4, 0x080BBED7, DMA3, IW, IW);
  }

  DMA_COPY32(3, gWinRegs, 0x04000000 + REG_WIN0H, sizeof(gWinRegs));
  DMA_COPY16(3, &gBldRegs, 0x04000000 + REG_BLDCNT, 6);
  DMA_COPY16(3, gBgScrollRegs, 0x04000000 + REG_BG0HOFS, sizeof(gBgScrollRegs));
  DMA_COPY32(3, &gBgAffineRegs, 0x04000000 + REG_BG2PA, sizeof(gBgAffineRegs));
  TIME(0x080BBED6, 0x080BBF16, (gFlags & FLAGS_EXECUTE_HBLANK_CALLBACKS) ? 0x080BBF19 : 0x080BBFC5, DMA3, DMA3, DMA3, DMA3, DMA3, IW);

  if (gFlags & FLAGS_EXECUTE_HBLANK_CALLBACKS) {
    REG_OR16(REG_IE, INTR_FLAG_HBLANK);
    // the fill's zero is on the stack, as the original's is
    DMA_FILL32(3, 0, gHBlankIntrs, sizeof(gHBlankIntrs));
    TIME(0x080BBF18, 0x080BBF38, gNumHBlankCallbacks != 0 ? 0x080BBF3B : 0x080BBF4D, 0x04000200, 0x04000200, DMA3, IW);
    if (gNumHBlankCallbacks != 0) {
      DMA_COPY32(3, gHBlankCallbacks, gHBlankIntrs, gNumHBlankCallbacks * sizeof(HBlankIntrFunc));
      TIME(0x080BBF3A, 0x080BBF4A, 0x080BBF4D, 0x040000D4, 0x040000D8, IW, 0x040000DC, 0x040000DC);
    }
    gNumHBlankIntrs = gNumHBlankCallbacks;
    TIME(0x080BBF4C, 0x080BBF52, 0x080BBFD3, IW, IW);
  } else {
    REG_AND16(REG_IE, ~INTR_FLAG_HBLANK);
    gNumHBlankIntrs = 0;
    TIME(0x080BBFC4, 0x080BBFD0, 0x080BBFD3, 0x04000200, 0x04000200, IW);
  }

  TIME(0x080BBFD2, 0x080BBFDA, (gFlags & FLAGS_EXECUTE_HBLANK_COPY) ? 0x080BBFDD : 0x080BBFFB, IW);
  if (gFlags & FLAGS_EXECUTE_HBLANK_COPY) {
    DMA_COPY16(3, gBgOffsetsHBlankPrimary, gHBlankCopyTarget, gHBlankCopySize);
    TIME(0x080BBFDC, 0x080BBFF8, 0x080BBFFB, IW, 0x040000D4, IW, 0x040000D8, IW, 0x040000DC, 0x040000DC);
  }

  if (sLastCalledVblankFuncId == VBLANK_FUNC_ID_NONE) {
    TIME(0x080BBFFA, 0x080BC004, 0x080C0D9D, IW);
    ProcessOamBuffers();
    DMA_COPY16(3, gOamBuffer + 32 * 0, OAM + 0x100 * 0, OAM_SIZE / 4);
    DMA_COPY16(3, gOamBuffer + 32 * 1, OAM + 0x100 * 1, OAM_SIZE / 4);
    DMA_COPY16(3, gOamBuffer + 32 * 2, OAM + 0x100 * 2, OAM_SIZE / 4);
    DMA_COPY16(3, gOamBuffer + 32 * 3, OAM + 0x100 * 3, OAM_SIZE / 4);
    TIME(0x080BC006, 0x080BC046, 0x080BC049, DMA3, DMA3, DMA3, DMA3);
  } else {
    TIME(0x080BBFFA, 0x080BC000, 0x080BC049, IW);
  }

  TIME(0x080BC048, 0x080BC050, gNumVBlankIntrs != 0 ? 0x080BC053 : 0x080BC06D, IW);
  for (i = 0; i < gNumVBlankIntrs; i++) {
    // each through the compiler's `bx r0`
    TIME(i == 0 ? 0x080BC052 : 0x080BC056, 0x080BC05E, 0x080C8169, IW);
    TIME(0x080C8168, 0x080C8168, (u32)gVBlankIntrs[i]);
    CALL(gVBlankIntrs[i])();
    TIME(0x080BC060, 0x080BC06A, i + 1 < gNumVBlankIntrs ? 0x080BC057 : 0x080BC06D, IW);
  }

  TIME(0x080BC06C, 0x080BC076, (gFlags & FLAGS_EXECUTE_VBLANK_CALLBACKS) ? 0x080BC079 : 0x080BC0FD, IW);
  if (gFlags & FLAGS_EXECUTE_VBLANK_CALLBACKS) {
    DMA_FILL32(3, 0, gVBlankIntrs, sizeof(gVBlankIntrs));
    TIME(0x080BC078, 0x080BC092, gNumVBlankCallbacks != 0 ? 0x080BC095 : 0x080BC0A7, DMA3, IW);
    if (gNumVBlankCallbacks != 0) {
      DMA_COPY32(3, gVBlankCallbacks, gVBlankIntrs, gNumVBlankCallbacks * sizeof(VBlankFunc));
      TIME(0x080BC094, 0x080BC0A4, 0x080BC0A7, 0x040000D4, 0x040000D8, IW, 0x040000DC, 0x040000DC);
    }
    gNumVBlankIntrs = gNumVBlankCallbacks;
    TIME(0x080BC0A6, 0x080BC0AC, 0x080BC101, IW, IW);
  } else {
    gNumVBlankIntrs = 0;
    TIME(0x080BC0FC, 0x080BC0FE, 0x080BC101, IW);
  }

  j = sLastCalledVblankFuncId;
  if (j == VBLANK_FUNC_ID_NONE) {
    j = 0;
    TIME(0x080BC100, 0x080BC110, 0x080BC127, IW, IW);
  } else {
    TIME(0x080BC100, 0x080BC106, 0x080BC10B, IW);
    TIME(0x080BC10A, 0x080BC110, 0x080BC127, IW);
  }
  sLastCalledVblankFuncId = VBLANK_FUNC_ID_NONE;

#ifdef MATCHING
  for (; j < 4; j++) {
    if (CALL(sVblankFuncs[j])() == 0) {
      sLastCalledVblankFuncId = j;
      break;
    }
  }
#else
  // each step is called through the compiler's `bx r0`
  for (; j < 4; j++) {
    TIME(0x080BC126, 0x080BC132, 0x080C8169, ROM);
    TIME(0x080C8168, 0x080C8168, (u32)sVblankFuncs[j]);
    if (CALL(sVblankFuncs[j])() == 0) {
      sLastCalledVblankFuncId = j;
      TIME(0x080BC134, 0x080BC13A, 0x080BC13D, IW);
      TIME(0x080BC13C, 0x080BC142, BACK);
      return;
    }
    TIME(0x080BC134, 0x080BC136, 0x080BC121);
    TIME(0x080BC120, 0x080BC124, 0x080BC127);
  }
  TIME(0x080BC126, 0x080BC128, 0x080BC13D);
  TIME(0x080BC13C, 0x080BC142, BACK);
#endif
}

/** UpdateScreenCpuSet, 0x080BC228: UpdateScreenDma's work through the BIOS's copiers, for the screens that ask for
 *  it: the palettes, the callbacks and the sprites' list by its fast one, the registers by the other. (Not timed: no
 *  recording asks for the copiers yet.) */
void UpdateScreenCpuSet(void) {
  u8 i, j = 0;

  REG_WRITE16(REG_DISPCNT, gDispCnt);
  CpuCopy32(gBgCntRegs, (void *)(0x04000000 + REG_BG0CNT), sizeof(gBgCntRegs));

  if (gFlags & FLAGS_UPDATE_BACKGROUND_PALETTES) {
    CpuFastSet(gBgPalette, (void *)BG_PLTT, 0x200 / 4);
    gFlags ^= FLAGS_UPDATE_BACKGROUND_PALETTES;
  }
  if (gFlags & FLAGS_UPDATE_SPRITE_PALETTES) {
    CpuFastSet(gObjPalette, (void *)OBJ_PLTT, 0x200 / 4);
    gFlags ^= FLAGS_UPDATE_SPRITE_PALETTES;
  }

  CpuCopy32(gWinRegs, (void *)(0x04000000 + REG_WIN0H), sizeof(gWinRegs));
  CpuSet(&gBldRegs, (void *)(0x04000000 + REG_BLDCNT), 6 / 2);
  CpuSet(gBgScrollRegs, (void *)(0x04000000 + REG_BG0HOFS), sizeof(gBgScrollRegs) / 2);
  CpuCopy32(&gBgAffineRegs, (void *)(0x04000000 + REG_BG2PA), sizeof(gBgAffineRegs));

  if (gFlags & FLAGS_EXECUTE_HBLANK_CALLBACKS) {
    REG_OR16(REG_IE, INTR_FLAG_HBLANK);
    {
      u32 zero = j;
      CpuFastSet(&zero, gHBlankIntrs, CPU_SET_SRC_FIXED | sizeof(gHBlankIntrs) / 4);
    }
    if (gNumHBlankCallbacks != 0) CpuFastSet(gHBlankCallbacks, gHBlankIntrs, gNumHBlankCallbacks);
    gNumHBlankIntrs = gNumHBlankCallbacks;
  } else {
    REG_AND16(REG_IE, ~INTR_FLAG_HBLANK);
    gNumHBlankIntrs = j;
  }

  if (sLastCalledVblankFuncId == VBLANK_FUNC_ID_NONE) {
    ProcessOamBuffers();
    CpuFastSet(gOamBuffer, (void *)OAM, OAM_SIZE / 4);
  }

  for (i = 0; i < gNumVBlankIntrs; i++) CALL(gVBlankIntrs[i])();

  if (gFlags & FLAGS_EXECUTE_VBLANK_CALLBACKS) {
    {
      u32 zero = 0;
      CpuFastSet(&zero, gVBlankIntrs, CPU_SET_SRC_FIXED | sizeof(gVBlankIntrs) / 4);
    }
    if (gNumVBlankCallbacks != 0) CpuFastSet(gVBlankCallbacks, gVBlankIntrs, gNumVBlankCallbacks);
    gNumVBlankIntrs = gNumVBlankCallbacks;
  } else {
    gNumVBlankIntrs = 0;
  }

  j = sLastCalledVblankFuncId;
  if (j == VBLANK_FUNC_ID_NONE) j = 0;
  sLastCalledVblankFuncId = VBLANK_FUNC_ID_NONE;

  for (; j < 4; j++) {
    if (CALL(sVblankFuncs[j])() == 0) {
      sLastCalledVblankFuncId = j;
      break;
    }
  }
}

/** VBlankIntr, 0x080BC438: the V-blank's interrupt. The sound's frame, the line copy for the next frame started on DMA
 *  channel 0, the VCOUNT interrupt as the game asked, and Start, Select, B and A held together start the game again
 *  from the BIOS. */
void VBlankIntr(void) {
  u16 keys;

  DMA_STOP(0);
  TIME(0x080BC438, 0x080BC450, 0x080B9B15, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA);
  m4aSoundVSync();
  REG_INTR_CHECK |= 1;
  gExecSoundMain = TRUE;

  // (timed where no line copy is asked for and the VCOUNT interrupt isn't, as on the screens before the title)
  if (gFlagsPreVBlank & FLAGS_EXECUTE_HBLANK_COPY) {
    TIME(0x080BC452, 0x080BC46A, 0x080BC46D, IW, IW, IW, IW);
    REG_OR16(REG_IE, INTR_FLAG_HBLANK);
    // (the channel was stopped above, so the wait for it ends at its first look)
    DMA_WAIT(0);
    TIME(0x080BC46C, 0x080BC488, 0x080BC493, 0x04000200, 0x04000200, 0x040000B8);
    DMA_COPY16(0, gBgOffsetsHBlankPrimary, gHBlankCopyTarget, gHBlankCopySize);
    DMA_SET(0, gBgOffsetsHBlankPrimary + gHBlankCopySize, gHBlankCopyTarget, ((0x8000 | 0x2000 | 0x0200 | 0x0060) << 16) | (gHBlankCopySize >> 1));
    TIME(0x080BC492, 0x080BC4C2, 0x080BC507, IW, 0x040000B0, IW, 0x040000B4, IW, 0x040000B8, 0x040000B8, IW, IW, 0x040000B0,
         IW, 0x040000B4, IW, 0x040000B8, 0x040000B8);
  } else if (gHBlankCopyTarget) {
    TIME(0x080BC452, 0x080BC46A, 0x080BC4F1, IW, IW, IW, IW);
    TIME(0x080BC4F0, 0x080BC4F8, 0x080BC4FB, IW);
    REG_AND16(REG_IE, ~INTR_FLAG_HBLANK);
    gHBlankCopyTarget = NULL;
    TIME(0x080BC4FA, 0x080BC504, 0x080BC507, 0x04000200, 0x04000200, IW);
  } else {
    TIME(0x080BC452, 0x080BC46A, 0x080BC4F1, IW, IW, IW, IW);
    TIME(0x080BC4F0, 0x080BC4F8, 0x080BC507, IW);
  }

  if (gFlagsPreVBlank & FLAGS_40) {
    REG_OR16(REG_DISPSTAT, DISPSTAT_VCOUNT_INTR);
    REG_AND16(REG_DISPSTAT, 0xff);
    REG_OR16(REG_DISPSTAT, gUnknown_03003C58 << 8);
    REG_AND16(REG_DISPSTAT, ~DISPSTAT_VCOUNT);
    REG_OR16(REG_DISPSTAT, DISPSTAT_VCOUNT_INTR);
    REG_OR16(REG_IE, INTR_FLAG_VCOUNT);
    TIME(0x080BC506, 0x080BC50E, 0x080BC511, IW);
    TIME(0x080BC510, 0x080BC546, 0x080BC57D, 0x04000004, 0x04000004, 0x04000004, 0x04000004, IW, 0x04000004, 0x04000004,
         0x04000004, 0x04000004, 0x04000004, 0x04000004, 0x04000200, 0x04000200);
  } else {
    REG_AND16(REG_DISPSTAT, ~DISPSTAT_VCOUNT);
    REG_AND16(REG_DISPSTAT, ~DISPSTAT_VCOUNT_INTR);
    REG_AND16(REG_IE, ~INTR_FLAG_VCOUNT);
    TIME(0x080BC506, 0x080BC50E, 0x080BC561, IW);
    TIME(0x080BC560, 0x080BC57A, 0x080BC57D, 0x04000004, 0x04000004, 0x04000004, 0x04000004, 0x04000200, 0x04000200);
  }

  if (!(gFlagsPreVBlank & FLAGS_8000)) {
    keys = ~REG_READ16(REG_KEYINPUT) & (START_BUTTON | SELECT_BUTTON | B_BUTTON | A_BUTTON);
    if (keys != (START_BUTTON | SELECT_BUTTON | B_BUTTON | A_BUTTON)) TIME(0x080BC57C, 0x080BC594, 0x080BC60B, IW, 0x04000130);
    if (keys == (START_BUTTON | SELECT_BUTTON | B_BUTTON | A_BUTTON)) {
      gFlags |= FLAGS_8000;
      REG_WRITE16(REG_IE, 0);
      REG_WRITE16(REG_IME, 0);
      REG_WRITE16(REG_DISPSTAT, 0);
      TIME(0x080BC57C, 0x080BC594, 0x080BC597, IW, 0x04000130);
      gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
      DMA_STOP(0);
      DMA_STOP(1);
      DMA_STOP(2);
      DMA_STOP(3);
      gInput = keys;
      TIME(0x080BC596, 0x080BC608, 0x080C71B9, IW, 0x04000200, 0x04000208, 0x04000004, IW, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA,
           0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2,
           0x040000D2, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, IW);
      SoftReset(0x20);
    }
  } else {
    TIME(0x080BC57C, 0x080BC586, 0x080BC60B, IW);
  }

  gFrameCount++;
  REG_WRITE16(REG_IF, INTR_FLAG_VBLANK);
  // back to the BIOS, which called the game's interrupt code
  TIME(0x080BC60A, 0x080BC61C, BIOS_BACK, IW, IW, 0x04000202);
}

/** ProcessVramGraphicsCopyQueue, 0x080BC654: the tiles waiting go to video memory, 1 KB at a time, while the blank
 *  lines last. Gives back TRUE when none is left waiting. */
bool32 ProcessVramGraphicsCopyQueue(void) {
  u32 offset;
  struct GraphicsData_Hack *graphics;

#ifndef MATCHING
  // (each run timed after its work: the graphics' size, source and destination are read where the game keeps them,
  // and the display's status is looked at at its load's time)
  int first = 1;
  u32 at;

  if (gVramGraphicsCopyCursor == gVramGraphicsCopyQueueIndex) {
    TIME(0x080BC654, 0x080BC662, 0x080BC703, IW, IW);
    TIME(0x080BC702, 0x080BC708, BACK);
  }
#endif

  while (gVramGraphicsCopyCursor != gVramGraphicsCopyQueueIndex) {
    graphics = (void *)&gVramGraphicsCopyQueue[gVramGraphicsCopyCursor];
#ifndef MATCHING
    at = (u32)graphics;
    if (first) TIME(0x080BC654, graphics->size != 0 ? 0x080BC682 : 0x080BC676, graphics->size == 0 ? 0x080BC6DF : graphics->size > 1024 ? 0x080BC685 : 0x080BC6B9, IW, IW, IW, IW, at + 8);
    else TIME(0x080BC666, graphics->size != 0 ? 0x080BC682 : 0x080BC676, graphics->size == 0 ? 0x080BC6DF : graphics->size > 1024 ? 0x080BC685 : 0x080BC6B9, IW, IW, at + 8);
    first = 0;
#endif
    if (graphics->size != 0) {
      for (offset = 0; graphics->size > 0; offset += 1024) {
        if (graphics->size > 1024) {
          DMA_COPY16(3, graphics->src + offset, graphics->dest + offset, 1024);
          graphics->size -= 1024;
#ifndef MATCHING
          TIME(0x080BC684, 0x080BC69E, 0x080BC6D5, at, 0x040000D4, at + 4, 0x040000D8, 0x040000DC, 0x040000DC, at + 8);
          TIME(0x080BC6D4, 0x080BC6DC, 0x080BC681, at + 8, at + 8);
          TIME(0x080BC680, 0x080BC682, graphics->size > 1024 ? 0x080BC685 : 0x080BC6B9);
#endif
        } else {
          DMA_COPY16(3, graphics->src + offset, graphics->dest + offset, graphics->size);
          graphics->size = 0;
#ifndef MATCHING
          TIME(0x080BC6B8, 0x080BC6DC, 0x080BC6DF, at, 0x040000D4, at + 4, 0x040000D8, at + 8, 0x040000DC, 0x040000DC, at + 8, at + 8);
#endif
        }
      }
    }
    gVramGraphicsCopyCursor = (gVramGraphicsCopyCursor + 1) & 31;
#ifdef MATCHING
    if (!(REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK)) return FALSE;
#else
    TIME(0x080BC6DE, 0x080BC6E8, 0x080BC6EB, IW, IW);
    if (!(REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK)) {
      TIME(0x080BC6EA, 0x080BC6F2, 0x080BC6F5, 0x04000004);
      TIME(0x080BC6F4, 0x080BC6F6, 0x080BC705);
      TIME(0x080BC704, 0x080BC708, BACK);
      return FALSE;
    }
    TIME(0x080BC6EA, 0x080BC6F2, 0x080BC6FD, 0x04000004);
    if (gVramGraphicsCopyCursor != gVramGraphicsCopyQueueIndex) TIME(0x080BC6FC, 0x080BC700, 0x080BC667, IW);
    else TIME(0x080BC6FC, 0x080BC708, BACK, IW);
#endif
  }
  return TRUE;
}
