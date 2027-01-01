// The hand that reaches over an emerald in a strip of the screen, between the intro's two logos.
#include "background.h"
#include "core.h"
#include "dma.h"
#include "task.h"
#include "time.h"

#define TM_HAND 301
#define TM_EMERALD 302
// how far the hand's layer goes across, in 1/256ths of a pixel, and the frames before it starts
#define HAND_END 0x5000
#define HAND_WAIT 4

/** The scene, as its task keeps it. Its places are in 1/256ths of a pixel. */
struct EmeraldHand {
  /* 0x00 */ u8 from;
  /* 0x01 */ u8 speed;
  /* 0x02 */ u8 filler2[2];
  /* 0x04 */ u16 wait;
  /* 0x06 */ u16 unk6;
  /* 0x08 */ u16 unk8;
  /* 0x0C */ s32 stripHeight;
  /* 0x10 */ s32 unk10;
  /* 0x14 */ s32 stripY;
  /* 0x18 */ s32 x;
  /* 0x1C */ s32 y;
  /* 0x20 */ struct Background hand;
  /* 0x60 */ struct Background emerald;
};

void Task_EmeraldHandStart(void);
void Task_EmeraldHand(void);
void TaskDestructor_EmeraldHand(struct Task *t);
void EmeraldHandCreateBackgrounds(struct EmeraldHand *hand);
void CreateLogos(s16 scene);
u16 ColorForScreen(u16 color);

/** CreateEmeraldHand, 0x080A2AB0: the scene's task, with its two layers and nothing on the screen until it starts. */
void CreateEmeraldHand(u8 from) {
  struct EmeraldHand *hand;

  gDispCnt = 0x1040;
  TIME(0x080A2AB0, 0x080A2AD4, 0x080BCB6D, IW);
  hand = TASK_DATA(TaskCreate(CODE(Task_EmeraldHandStart), sizeof(struct EmeraldHand), 0x100, 0, CODE(TaskDestructor_EmeraldHand)));
  hand->stripY = 0x3000;
  hand->stripHeight = 0x4000;
  hand->x = 0;
  hand->y = 0;
  hand->speed = 2;
  hand->wait = 0;
  hand->from = from;

  DMA_FILL32(3, 0, VRAM + ((gBgCntRegs[0] & 0xC) << 12), 0x40);
  gBgSprites_Unknown1[1] = 0;
  gBgSprites_Unknown2[1][0] = 0;
  gBgSprites_Unknown2[1][1] = 0;
  gBgSprites_Unknown2[1][2] = -1;
  gBgSprites_Unknown2[1][3] = 64;
  gBgSprites_Unknown1[2] = 0;
  gBgSprites_Unknown2[2][0] = 0;
  gBgSprites_Unknown2[2][1] = 0;
  gBgSprites_Unknown2[2][2] = -1;
  gBgSprites_Unknown2[2][3] = 64;
  TIME(0x080A2AD6, 0x080A2B3C, 0x080A2B85, IW, IW, IW, IW, IW, IW, IW, IW, 0x040000D4u, IW, 0x040000D8u, 0x040000DCu, 0x040000DCu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  EmeraldHandCreateBackgrounds(hand);
  TIME(0x080A2B3E, 0x080A2B42, 0x080C4885);
  gBgPalette[0] = ColorForScreen(0);
  gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;
  TIME(0x080A2B44, 0x080A2B58, BACK, IW, IW, IW);
}

/** EmeraldHandCreateBackgrounds, 0x080A2B84: the emerald on one layer and the hand on another. */
void EmeraldHandCreateBackgrounds(struct EmeraldHand *hand) {
  gDispCnt |= DISPCNT_BG1_ON;
  gBgCntRegs[1] = 0xC81;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  {
    struct Background *bg = &hand->emerald;
    bg->graphics.dest = (void *)VRAM;
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)(VRAM + 12 * 0x800);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = TM_EMERALD;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 32;
    bg->targetTilesY = 32;
    bg->paletteOffset = 0;
    bg->flags = 5;
    TIME(0x080A2B84, 0x080A2BEC, 0x080BCFFD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    DrawBackground(bg);
  }

  gDispCnt |= DISPCNT_BG2_ON;
  gBgCntRegs[2] = 0x5888;
  gBgScrollRegs[2][0] = 0;
  gBgScrollRegs[2][1] = 0;
  {
    struct Background *bg = &hand->hand;
    bg->graphics.dest = (void *)(VRAM + 0x8000);
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)(VRAM + 24 * 0x800);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = TM_HAND;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 32;
    bg->targetTilesY = 32;
    bg->paletteOffset = 0;
    bg->flags = 6;
    TIME(0x080A2BEE, 0x080A2C36, 0x080BCFFD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    DrawBackground(bg);
  }
  TIME(0x080A2C38, 0x080A2C44, BACK);
}

/** Task_EmeraldHandStart, 0x080A2C6C: the screen black but for the strip the scene shows in. */
void Task_EmeraldHandStart(void) {
  struct EmeraldHand *hand = TASK_DATA(gCurTask);

  gBldRegs.bldCnt = 0x3FFF;
  gDispCnt |= 0x6000;
  gWinRegs[0] = 0xFF;
  gWinRegs[1] = 0xFF;
  gWinRegs[3] = 0xFF;
  gWinRegs[4] = 0x3117;
  gWinRegs[5] = 0;
  gBldRegs.bldY = 16;
  hand->unk6 = 0x1000;
  hand->unk8 = 1;
  gWinRegs[2] = ((hand->stripY >> 8) << 8) + (hand->stripY >> 8) + (hand->stripHeight >> 8);
  gBldRegs.bldAlpha = 31;
  gBldRegs.bldY = 16;
  gCurTask->main = CODE(Task_EmeraldHand);
  TIME(0x080A2C6C, 0x080A2CCC, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** Task_EmeraldHand, 0x080A2CEC: the hand moves across, and when it's over the emerald the runners are back. */
void Task_EmeraldHand(void) {
  struct EmeraldHand *hand = TASK_DATA(gCurTask);
  u8 done = FALSE;

  TIME(0x080A2CEC, 0x080A2D00, hand->wait > HAND_WAIT ? 0x080A2D0F : 0x080A2D03, IW, IW, IW);
#ifndef MATCHING
  if (hand->wait <= HAND_WAIT) TIME(0x080A2D02, 0x080A2D0C, hand->wait == HAND_WAIT ? 0x080A2D0F : 0x080A2D2B, IW);
#endif
  if (hand->wait > HAND_WAIT || ++hand->wait > HAND_WAIT) {
    TIME(0x080A2D0E, 0x080A2D14, hand->x < HAND_END ? 0x080A2D17 : 0x080A2D2B, IW);
    if (hand->x < HAND_END) {
      hand->x += hand->speed << 8;
      TIME(0x080A2D16, 0x080A2D20, hand->x >= HAND_END ? 0x080A2D23 : 0x080A2D2B, IW, IW);
      if (hand->x >= HAND_END) {
        hand->x = HAND_END;
        done = TRUE;
        TIME(0x080A2D22, 0x080A2D28, 0x080A2D2B, IW);
      }
    }
  }

  gWinRegs[2] = ((hand->stripY >> 8) << 8) + (hand->stripY >> 8) + (hand->stripHeight >> 8);
  gBgScrollRegs[2][0] = hand->x >> 8;
  gBgScrollRegs[2][1] = hand->y >> 8;

  TIME(0x080A2D2A, 0x080A2D4C, done ? 0x080A2D4F : 0x080A2D7B, IW, IW, IW, IW, IW, IW, IW);
  if (done) {
    TIME(0x080A2D4E, 0x080A2D52, hand->from == 0 ? 0x080A2D55 : 0x080A2D6D, IW);
    if (hand->from == 0) {
      TIME(0x080A2D54, 0x080A2D58, 0x080A1D15);
      CreateLogos(2);
      TIME(0x080A2D5A, 0x080A2D5A, 0x080A2D73);
    } else {
      TIME(0x080A2D6C, 0x080A2D70, 0x080A1D15);
      CreateLogos(4);
    }
    TIME(0x080A2D72, 0x080A2D78, 0x080BCC05, IW);
    TaskDestroy(gCurTask);
  }
  TIME(0x080A2D7A, 0x080A2D7E, BACK);
}

/** TaskDestructor_EmeraldHand, 0x080A3AAC: nothing to give back. */
void TaskDestructor_EmeraldHand(struct Task *t) {
  TIME(0x080A3AAC, 0x080A3AAC, BACK);
}
