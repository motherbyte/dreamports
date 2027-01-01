// What goes to the screen each V-blank.
#include "screen.h"
#include "time.h"
#include "core.h"
#include "dma.h"

/** UpdateScreenDma, 0x080019A0: in the V-blank, the registers the game keeps go to the console's, with the palettes
 *  that changed, the line callbacks and copy the game asked for, and the sprites' list. Then the V-blank's callbacks,
 *  and as many of the V-blank's steps as the blank lines leave time for, from the one the last V-blank stopped at. */
void UpdateScreenDma(void) {
  u8 i, j = 0;

  // (each of the original's runs is timed after the work it does, on whichever path the game's flags take. The V-blank's
  // callbacks are timed as far as their calls, and their own work as far as their twins time it)
  REG_WRITE16(REG_DISPCNT, gDispCnt);
  DMA_COPY32(3, gBgCntRegs, 0x04000000 + REG_BG0CNT, sizeof(gBgCntRegs));
  TIME(0x080019A0, 0x080019CE, (gFlags & FLAGS_UPDATE_BACKGROUND_PALETTES) ? 0x080019D1 : 0x080019E5, IW, 0x04000000, DMA3, IW);

  if (gFlags & FLAGS_UPDATE_BACKGROUND_PALETTES) {
    DMA_COPY32(3, gBgPalette, BG_PLTT, 0x200);
    gFlags ^= FLAGS_UPDATE_BACKGROUND_PALETTES;
    TIME(0x080019D0, 0x080019E2, 0x080019E5, DMA3, IW);
  }
  TIME(0x080019E4, 0x080019EC, (gFlags & FLAGS_UPDATE_SPRITE_PALETTES) ? 0x080019EF : 0x08001A03, IW);
  if (gFlags & FLAGS_UPDATE_SPRITE_PALETTES) {
    DMA_COPY32(3, gObjPalette, OBJ_PLTT, 0x200);
    gFlags ^= FLAGS_UPDATE_SPRITE_PALETTES;
    TIME(0x080019EE, 0x08001A00, 0x08001A03, DMA3, IW, IW);
  }

  DMA_COPY32(3, gWinRegs, 0x04000000 + REG_WIN0H, sizeof(gWinRegs));
  DMA_COPY16(3, &gBldRegs, 0x04000000 + REG_BLDCNT, 6);
  // (the game's own slip: the mosaic's register is two bytes, and it copies four)
  DMA_COPY16(3, &gMosaicReg, 0x04000000 + REG_MOSAIC, 4);
  DMA_COPY16(3, gBgScrollRegs, 0x04000000 + REG_BG0HOFS, sizeof(gBgScrollRegs));
  DMA_COPY32(3, &gBgAffineRegs, 0x04000000 + REG_BG2PA, sizeof(gBgAffineRegs));
  TIME(0x08001A02, 0x08001A50, (gFlags & FLAGS_EXECUTE_HBLANK_CALLBACKS) ? 0x08001A53 : 0x08001B0D, DMA3, DMA3, DMA3, DMA3, DMA3, IW);

  if (gFlags & FLAGS_EXECUTE_HBLANK_CALLBACKS) {
    REG_OR16(REG_IE, INTR_FLAG_HBLANK);
    // the fill's zero is on the stack, as the original's is
    DMA_FILL32(3, 0, gHBlankIntrs, sizeof(gHBlankIntrs));
    TIME(0x08001A52, 0x08001A72, gNumHBlankCallbacks != 0 ? 0x08001A75 : 0x08001A87, 0x04000200, 0x04000200, DMA3, IW);
    if (gNumHBlankCallbacks != 0) {
      DMA_COPY32(3, gHBlankCallbacks, gHBlankIntrs, gNumHBlankCallbacks * sizeof(HBlankIntrFunc));
      TIME(0x08001A74, 0x08001A84, 0x08001A87, 0x040000D4, 0x040000D8, IW, 0x040000DC, 0x040000DC);
    }
    gNumHBlankIntrs = gNumHBlankCallbacks;
    TIME(0x08001A86, 0x08001A8C, 0x08001B1B, IW, IW);
  } else {
    REG_AND16(REG_IE, ~INTR_FLAG_HBLANK);
    gNumHBlankIntrs = 0;
    TIME(0x08001B0C, 0x08001B18, 0x08001B1B, 0x04000200, 0x04000200, IW);
  }

  TIME(0x08001B1A, 0x08001B22, (gFlags & FLAGS_EXECUTE_HBLANK_COPY) ? 0x08001B25 : 0x08001B43, IW);
  if (gFlags & FLAGS_EXECUTE_HBLANK_COPY) {
    DMA_COPY16(3, gBgOffsetsHBlankPrimary, gHBlankCopyTarget, gHBlankCopySize);
    TIME(0x08001B24, 0x08001B40, 0x08001B43, IW, 0x040000D4, IW, 0x040000D8, IW, 0x040000DC, 0x040000DC);
  }

  if (sLastCalledVblankFuncId == VBLANK_FUNC_ID_NONE) {
    TIME(0x08001B42, 0x08001B4C, 0x0800594D, IW);
    ProcessOamBuffers();
    DMA_COPY16(3, gOamBuffer + 32 * 0, OAM + 0x100 * 0, OAM_SIZE / 4);
    DMA_COPY16(3, gOamBuffer + 32 * 1, OAM + 0x100 * 1, OAM_SIZE / 4);
    DMA_COPY16(3, gOamBuffer + 32 * 2, OAM + 0x100 * 2, OAM_SIZE / 4);
    DMA_COPY16(3, gOamBuffer + 32 * 3, OAM + 0x100 * 3, OAM_SIZE / 4);
    TIME(0x08001B4E, 0x08001B8E, 0x08001B91, DMA3, DMA3, DMA3, DMA3);
  } else {
    TIME(0x08001B42, 0x08001B48, 0x08001B91, IW);
  }

  TIME(0x08001B90, 0x08001B98, gNumVBlankIntrs != 0 ? 0x08001B9B : 0x08001BB5, IW);
  for (i = 0; i < gNumVBlankIntrs; i++) {
    // each through the compiler's `bx r0`
    TIME(i == 0 ? 0x08001B9A : 0x08001B9E, 0x08001BA6, 0x080971AD, IW);
    TIME(0x080971AC, 0x080971AC, (u32)gVBlankIntrs[i]);
    CALL(gVBlankIntrs[i])();
    TIME(0x08001BA8, 0x08001BB2, i + 1 < gNumVBlankIntrs ? 0x08001B9F : 0x08001BB5, IW);
  }

  TIME(0x08001BB4, 0x08001BBE, (gFlags & FLAGS_EXECUTE_VBLANK_CALLBACKS) ? 0x08001BC1 : 0x08001C45, IW);
  if (gFlags & FLAGS_EXECUTE_VBLANK_CALLBACKS) {
    DMA_FILL32(3, 0, gVBlankIntrs, sizeof(gVBlankIntrs));
    TIME(0x08001BC0, 0x08001BDA, gNumVBlankCallbacks != 0 ? 0x08001BDD : 0x08001BEF, DMA3, IW);
    if (gNumVBlankCallbacks != 0) {
      DMA_COPY32(3, gVBlankCallbacks, gVBlankIntrs, gNumVBlankCallbacks * sizeof(VBlankFunc));
      TIME(0x08001BDC, 0x08001BEC, 0x08001BEF, 0x040000D4, 0x040000D8, IW, 0x040000DC, 0x040000DC);
    }
    gNumVBlankIntrs = gNumVBlankCallbacks;
    TIME(0x08001BEE, 0x08001BF4, 0x08001C49, IW, IW);
  } else {
    gNumVBlankIntrs = 0;
    TIME(0x08001C44, 0x08001C46, 0x08001C49, IW);
  }

  j = sLastCalledVblankFuncId;
  if (j == VBLANK_FUNC_ID_NONE) {
    j = 0;
    TIME(0x08001C48, 0x08001C58, 0x08001C6F, IW, IW);
  } else {
    TIME(0x08001C48, 0x08001C4E, 0x08001C53, IW);
    TIME(0x08001C52, 0x08001C58, 0x08001C6F, IW);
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
    TIME(0x08001C6E, 0x08001C7A, 0x080971AD, ROM);
    TIME(0x080971AC, 0x080971AC, (u32)sVblankFuncs[j]);
    if (CALL(sVblankFuncs[j])() == 0) {
      sLastCalledVblankFuncId = j;
      TIME(0x08001C7C, 0x08001C82, 0x08001C85, IW);
      TIME(0x08001C84, 0x08001C8A, BACK);
      return;
    }
    TIME(0x08001C7C, 0x08001C7E, 0x08001C69);
    TIME(0x08001C68, 0x08001C6C, 0x08001C6F);
  }
  TIME(0x08001C6E, 0x08001C70, 0x08001C85);
  TIME(0x08001C84, 0x08001C8A, BACK);
#endif
}

/** UpdateScreenCpuSet, 0x08001D78: UpdateScreenDma's work through the BIOS's copiers, for the screens that ask for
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
  CpuSet(&gMosaicReg, (void *)(0x04000000 + REG_MOSAIC), 4 / 2);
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

/** VBlankIntr, 0x08001F9C: the V-blank's interrupt. The sound's frame, the line copy for the next frame started on DMA
 *  channel 0, the VCOUNT interrupt as the game asked, and Start, Select, B and A held together start the game again
 *  from the BIOS. */
void VBlankIntr(void) {
  u16 keys;

  DMA_STOP(0);
  TIME(0x08001F9C, 0x08001FB4, 0x08094C4D, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA);
  m4aSoundVSync();
  REG_INTR_CHECK |= 1;
  gExecSoundMain = TRUE;

  // (timed where no line copy is asked for and the VCOUNT interrupt isn't, as on the screens before the title)
  if (gFlagsPreVBlank & FLAGS_EXECUTE_HBLANK_COPY) {
    TIME(0x08001FB6, 0x08001FCE, 0x08001FD1, IW, IW, IW, IW);
    REG_OR16(REG_IE, INTR_FLAG_HBLANK);
    // (the channel was stopped above, so the wait for it ends at its first look)
    DMA_WAIT(0);
    TIME(0x08001FD0, 0x08001FEC, 0x08001FF7, 0x04000200, 0x04000200, 0x040000B8);
    DMA_COPY16(0, gBgOffsetsHBlankPrimary, gHBlankCopyTarget, gHBlankCopySize);
    DMA_SET(0, gBgOffsetsHBlankPrimary + gHBlankCopySize, gHBlankCopyTarget, ((0x8000 | 0x2000 | 0x0200 | 0x0060) << 16) | (gHBlankCopySize >> 1));
    TIME(0x08001FF6, 0x08002026, 0x0800206B, IW, 0x040000B0, IW, 0x040000B4, IW, 0x040000B8, 0x040000B8, IW, IW, 0x040000B0,
         IW, 0x040000B4, IW, 0x040000B8, 0x040000B8);
  } else if (gHBlankCopyTarget) {
    TIME(0x08001FB6, 0x08001FCE, 0x08002055, IW, IW, IW, IW);
    TIME(0x08002054, 0x0800205C, 0x0800205F, IW);
    REG_AND16(REG_IE, ~INTR_FLAG_HBLANK);
    gHBlankCopyTarget = NULL;
    TIME(0x0800205E, 0x08002068, 0x0800206B, 0x04000200, 0x04000200, IW);
  } else {
    TIME(0x08001FB6, 0x08001FCE, 0x08002055, IW, IW, IW, IW);
    TIME(0x08002054, 0x0800205C, 0x0800206B, IW);
  }

  if (gFlagsPreVBlank & FLAGS_40) {
    REG_OR16(REG_DISPSTAT, DISPSTAT_VCOUNT_INTR);
    REG_AND16(REG_DISPSTAT, 0xff);
    REG_OR16(REG_DISPSTAT, gUnknown_03002874 << 8);
    REG_AND16(REG_DISPSTAT, ~DISPSTAT_VCOUNT);
    REG_OR16(REG_DISPSTAT, DISPSTAT_VCOUNT_INTR);
    REG_OR16(REG_IE, INTR_FLAG_VCOUNT);
    TIME(0x0800206A, 0x08002072, 0x08002075, IW);
    TIME(0x08002074, 0x080020AA, 0x080020E1, 0x04000004, 0x04000004, 0x04000004, 0x04000004, IW, 0x04000004, 0x04000004,
         0x04000004, 0x04000004, 0x04000004, 0x04000004, 0x04000200, 0x04000200);
  } else {
    REG_AND16(REG_DISPSTAT, ~DISPSTAT_VCOUNT);
    REG_AND16(REG_DISPSTAT, ~DISPSTAT_VCOUNT_INTR);
    REG_AND16(REG_IE, ~INTR_FLAG_VCOUNT);
    TIME(0x0800206A, 0x08002072, 0x080020C5, IW);
    TIME(0x080020C4, 0x080020DE, 0x080020E1, 0x04000004, 0x04000004, 0x04000004, 0x04000004, 0x04000200, 0x04000200);
  }

  if (!(gFlagsPreVBlank & FLAGS_8000)) {
    keys = ~REG_READ16(REG_KEYINPUT) & (START_BUTTON | SELECT_BUTTON | B_BUTTON | A_BUTTON);
    if (keys != (START_BUTTON | SELECT_BUTTON | B_BUTTON | A_BUTTON)) TIME(0x080020E0, 0x080020F8, 0x0800217B, IW, 0x04000130);
    if (keys == (START_BUTTON | SELECT_BUTTON | B_BUTTON | A_BUTTON)) {
      gFlags |= FLAGS_8000;
      REG_WRITE16(REG_IE, 0);
      REG_WRITE16(REG_IME, 0);
      REG_WRITE16(REG_DISPSTAT, 0);
      TIME(0x080020E0, 0x080020F8, 0x080020FB, IW, 0x04000130);
      TIME(0x080020FA, 0x08002110, 0x08095461, IW, IW, 0x04000200, 0x04000208, 0x04000004);
      m4aMPlayAllStop();
      TIME(0x08002112, 0x08002114, 0x08095931);
      m4aSoundVSyncOff();
      gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
      DMA_STOP(0);
      DMA_STOP(1);
      DMA_STOP(2);
      DMA_STOP(3);
      gInput = keys;
      TIME(0x08002116, 0x08002178, 0x08097135, IW, IW, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA,
           0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2,
           0x040000D2, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, IW);
      SoftReset(0x20);
    }
  } else {
    TIME(0x080020E0, 0x080020EA, 0x0800217B, IW);
  }

  gFrameCount++;
  REG_WRITE16(REG_IF, INTR_FLAG_VBLANK);
  // back to the BIOS, which called the game's interrupt code
  TIME(0x0800217A, 0x0800218C, BIOS_BACK, IW, IW, 0x04000202);
}

/** ProcessVramGraphicsCopyQueue, 0x080021C4: the tiles waiting go to video memory, 1 KB at a time, while the blank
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
    TIME(0x080021C4, 0x080021D2, 0x08002273, IW, IW);
    TIME(0x08002272, 0x08002278, BACK);
  }
#endif

  while (gVramGraphicsCopyCursor != gVramGraphicsCopyQueueIndex) {
    graphics = (void *)gVramGraphicsCopyQueue[gVramGraphicsCopyCursor];
#ifndef MATCHING
    at = (u32)graphics;
    if (first) TIME(0x080021C4, graphics->size != 0 ? 0x080021F2 : 0x080021E6, graphics->size == 0 ? 0x0800224F : graphics->size > 1024 ? 0x080021F5 : 0x08002229, IW, IW, IW, IW, at + 8);
    else TIME(0x080021DA, graphics->size != 0 ? 0x080021F2 : 0x080021E6, graphics->size == 0 ? 0x0800224F : graphics->size > 1024 ? 0x080021F5 : 0x08002229, IW, IW, at + 8);
    first = 0;
#endif
    if (graphics->size != 0) {
      for (offset = 0; graphics->size > 0; offset += 1024) {
        if (graphics->size > 1024) {
          DMA_COPY16(3, graphics->src + offset, graphics->dest + offset, 1024);
          graphics->size -= 1024;
#ifndef MATCHING
          TIME(0x080021F4, 0x0800220E, 0x08002245, at, 0x040000D4, at + 4, 0x040000D8, 0x040000DC, 0x040000DC, at + 8);
          TIME(0x08002244, 0x0800224C, 0x080021F1, at + 8, at + 8);
          TIME(0x080021F0, 0x080021F2, graphics->size > 1024 ? 0x080021F5 : 0x08002229);
#endif
        } else {
          DMA_COPY16(3, graphics->src + offset, graphics->dest + offset, graphics->size);
          graphics->size = 0;
#ifndef MATCHING
          TIME(0x08002228, 0x0800224C, 0x0800224F, at, 0x040000D4, at + 4, 0x040000D8, at + 8, 0x040000DC, 0x040000DC, at + 8, at + 8);
#endif
        }
      }
    }
    gVramGraphicsCopyCursor = (gVramGraphicsCopyCursor + 1) & 31;
#ifdef MATCHING
    if (!(REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK)) return FALSE;
#else
    TIME(0x0800224E, 0x08002258, 0x0800225B, IW, IW);
    if (!(REG_READ16(REG_DISPSTAT) & DISPSTAT_VBLANK)) {
      TIME(0x0800225A, 0x08002262, 0x08002265, 0x04000004);
      TIME(0x08002264, 0x08002266, 0x08002275);
      TIME(0x08002274, 0x08002278, BACK);
      return FALSE;
    }
    TIME(0x0800225A, 0x08002262, 0x0800226D, 0x04000004);
    if (gVramGraphicsCopyCursor != gVramGraphicsCopyQueueIndex) TIME(0x0800226C, 0x08002270, 0x080021DB, IW);
    else TIME(0x0800226C, 0x08002278, BACK, IW);
#endif
  }
  return TRUE;
}
