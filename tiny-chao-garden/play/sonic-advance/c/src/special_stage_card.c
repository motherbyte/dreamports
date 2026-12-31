// The special stage title card: slides the target banner and scrolling stripe across the screen at the start and
// checkpoint, fading in and scaling the stage word at the start.
#include "special_stage_card.h"
#include "core.h"
#include "special_stage.h"
#include "special_stage_hud.h"
#include "stage.h"
#include "stage_init.h"
#include "ui.h"
#include "ui_draw.h"

struct SpCardUiGraphic {
  /* 0x00 */ const u8 *tiles;
  /* 0x04 */ const u16 *palette;
  /* 0x08 */ s32 unk8;
  /* 0x0C */ u32 unkC;
  /* 0x10 */ u32 unk10;
  /* 0x14 */ u32 unk14;
  /* 0x18 */ u32 unk18;
};

struct SpTitleCardMain {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Task *wordTask;
  /* 0x10 */ struct Task *bandTask;
  /* 0x14 */ struct Task *stripeTask;
  /* 0x18 */ s16 frame;
  /* 0x1A */ u8 showWord;
};

struct SpTitleCardPiece {
  /* 0x00 */ struct GameOverB box;
  /* 0x18 */ s16 frame;
  /* 0x1A */ u16 scroll;
};

extern struct SpCardUiGraphic gUiGraphics[];
extern const char gUnknown_08681528[];
extern const char gUnknown_08681534[22];
extern const char gUnknown_0868154C[];

void *memcpy(void *dest, const void *src, unsigned long n);
void *memset(void *dest, int c, unsigned long n);
s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);

#define LOAD_CARD_GFX(gfx, id, slot, vramOff, size, tileOff)               \
  do {                                                                     \
    (gfx).uiGfxID = (id);                                                  \
    (gfx).unk2B = (slot);                                                  \
    (gfx).tiles = gUiGraphics[(gfx).uiGfxID].tiles + (tileOff);            \
    (gfx).palette = gUiGraphics[(gfx).uiGfxID].palette;                    \
    (gfx).tilesSize = (size);                                              \
    (gfx).paletteSize = 0x20;                                              \
    (gfx).unk28 = 6;                                                       \
    (gfx).vramC = (u8 *)(OBJ_VRAM0 + (vramOff));                           \
    (gfx).unk2A = 0xD;                                                     \
    (gfx).unk0.unk4 = gUiGraphics[(gfx).uiGfxID].unk8;                     \
    (gfx).unk0.unk8 = gUiGraphics[(gfx).uiGfxID].unkC;                     \
    (gfx).unk0.unk9 = gUiGraphics[(gfx).uiGfxID].unk10;                    \
    (gfx).unk0.unkA = gUiGraphics[(gfx).uiGfxID].unk14;                    \
    (gfx).unk0.unkB = gUiGraphics[(gfx).uiGfxID].unk18;                    \
    sub_80528AC(&(gfx));                                                   \
  } while (0)

#define LOAD_CARD_DIGIT_SLOT(gfx, slot, digit, topOff, botOff)             \
  do {                                                                     \
    (gfx).uiGfxID = 32;                                                    \
    (gfx).unk2B = (slot);                                                  \
    (gfx).tiles = gUiGraphics[32].tiles + ((digit) << 7);                  \
    (gfx).palette = gUiGraphics[32].palette;                               \
    (gfx).vramC = (u8 *)(OBJ_VRAM0 + (topOff));                            \
    (gfx).tilesSize = 0x40;                                                \
    (gfx).paletteSize = 0x20;                                              \
    (gfx).unk28 = 6;                                                       \
    (gfx).unk2A = 0xD;                                                     \
    (gfx).unk0.unk4 = gUiGraphics[32].unk8;                                \
    (gfx).unk0.unk8 = gUiGraphics[32].unkC;                                \
    (gfx).unk0.unk9 = gUiGraphics[32].unk10;                               \
    (gfx).unk0.unkA = gUiGraphics[32].unk14;                               \
    (gfx).unk0.unkB = gUiGraphics[32].unk18;                               \
    sub_80528AC(&(gfx));                                                   \
                                                                           \
    (gfx).uiGfxID = 32;                                                    \
    (gfx).unk2B = (slot);                                                  \
    (gfx).tiles = gUiGraphics[32].tiles + ((digit) << 7) + 0x40;           \
    (gfx).palette = gUiGraphics[32].palette;                               \
    (gfx).vramC = (u8 *)(OBJ_VRAM0 + (botOff));                            \
    (gfx).tilesSize = 0x40;                                                \
    (gfx).paletteSize = 0x20;                                              \
    (gfx).unk28 = 6;                                                       \
    (gfx).unk2A = 0xD;                                                     \
    (gfx).unk0.unk4 = gUiGraphics[32].unk8;                                \
    (gfx).unk0.unk8 = gUiGraphics[32].unkC;                                \
    (gfx).unk0.unk9 = gUiGraphics[32].unk10;                               \
    (gfx).unk0.unkA = gUiGraphics[32].unk14;                               \
    (gfx).unk0.unkB = gUiGraphics[32].unk18;                               \
    sub_80528AC(&(gfx));                                                   \
  } while (0)

/** SpStageTitleCardLoadGfx, 0x0805BC60: uploads the title card word, band, stripe template, and target ring digits
 *  into sprite VRAM. */
void SpStageTitleCardLoadGfx(u16 target) {
  struct Strc_80528AC gfx;
  u8 leading;
  u8 digits;

  if ((u8)Div(target, 100) != 0) {
    digits = 3;
  } else if ((u8)Div(target, 10) != 0) {
    digits = 2;
  } else {
    digits = 1;
  }

  LOAD_CARD_GFX(gfx, 50, 4, 0x5DA0, 0xA00, 0);

  gfx.uiGfxID = 16;
  gfx.unk2B = 8;
  gfx.tiles = gUiGraphics[16].tiles;
  gfx.palette = gUiGraphics[16].palette;
  gfx.tilesSize = 0x200;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 6;
  gfx.vramC = (u8 *)(OBJ_VRAM0 + 0x77A0);
  gfx.unk2A = 0xD;
  gfx.unk0.unk4 = gUiGraphics[16].unk8;
  gfx.unk0.unk8 = gUiGraphics[16].unkC;
  gfx.unk0.unk9 = gUiGraphics[16].unk10;
  gfx.unk0.unkA = gUiGraphics[16].unk14;
  gfx.unk0.unkB = gUiGraphics[16].unk18;
  sub_80528AC(&gfx);

  if (digits == 1) {
    gfx.uiGfxID = 47;
  } else if (digits == 2) {
    gfx.uiGfxID = 48;
  } else {
    gfx.uiGfxID = 49;
  }
  gfx.unk2B = 2;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0xE00;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 6;
  gfx.vramC = (u8 *)(OBJ_VRAM0 + 0x67A0);
  gfx.unk2A = 0xD;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  if (digits == 3) {
    u8 d;

    leading = 1;
    d = Div(target, 100);
    target = Mod(target, 100);
    if (d != 0) {
      leading = 0;
      LOAD_CARD_DIGIT_SLOT(gfx, digits, d, 0x69E0, 0x6A60);
    }

    d = Div(target, 10);
    target = Mod(target, 10);
    if (d != 0 || !leading) {
      leading = 0;
      LOAD_CARD_DIGIT_SLOT(gfx, digits, d, 0x6BA0, 0x6C20);
    }

    d = target;
    if (d != 0 || !leading) {
      LOAD_CARD_DIGIT_SLOT(gfx, 3, d, 0x6BE0, 0x6C60);
    }
  } else if (digits == 2) {
    u8 d = Div(target, 10);
    target = Mod(target, 10);
    LOAD_CARD_DIGIT_SLOT(gfx, 3, d, 0x69E0, 0x6A60);
    LOAD_CARD_DIGIT_SLOT(gfx, 3, target, 0x6BA0, 0x6C20);
  } else {
    u8 d = target;
    LOAD_CARD_DIGIT_SLOT(gfx, 3, d, 0x69E0, 0x6A60);
  }
}

/** CreateSpecialStageTitleCard, 0x0805C414: spawns the special stage title card controller and its band, stripe, and
 *  optional word tasks. */
void CreateSpecialStageTitleCard(u8 showWord) {
  struct Task *wordTask = NULL;
  struct Task *bandTask;
  struct Task *stripeTask;
  struct Task *mainTask;
  struct SpTitleCardPiece *piece;
  struct SpTitleCardMain *card;

  sub_80535FC();
  UiGfxStackInit();

  bandTask = TaskCreate(CODE(Task_SpStageTitleCardBand), sizeof(struct SpTitleCardPiece), 0x2120, 0, NULL);
  piece = TASK_DATA(bandTask);
  piece->frame = 0;
  piece->scroll = 0;
  piece->box.qUnkA = 240;
  piece->box.unkC = 126;
  piece->box.unkE = 8;
  piece->box.unk10 = 8;
  piece->box.unk12 = 6;
  piece->box.unk16 = 1;
  piece->box.unk8 = 10;

  stripeTask = TaskCreate(CODE(Task_SpStageTitleCardStripe), sizeof(struct SpTitleCardPiece), 0x2120, 0, NULL);
  piece = TASK_DATA(stripeTask);
  piece->frame = 0;
  piece->scroll = 0;
  piece->box.qUnkA = 256;
  piece->box.unkC = 128;
  piece->box.unkE = 9;
  piece->box.unk10 = 2;
  piece->box.unk12 = 6;
  piece->box.unk16 = 1;
  piece->box.unk8 = 0;

  if (showWord != 0) {
    struct UiTurnedText *word;
    wordTask = TaskCreate(CODE(Task_SpStageTitleCardWord), sizeof(struct SpTitleCardPiece), 0x2120, 0, NULL);
    piece = TASK_DATA(wordTask);
    piece->frame = 0;
    piece->scroll = 0;
    word = (struct UiTurnedText *)&piece->box;
    word->scaleX = 0x100;
    word->scaleY = 0;
    word->rotation = 0;
    word->set = 0;
    word->x = 57;
    word->y = 73;
    word->length = 5;
    word->slot = 4;
    word->palette = 6;
    word->unk16 = 1;
    word->order = 0;
  }

  mainTask = TaskCreate(CODE(Task_SpStageTitleCardMain), sizeof(struct SpTitleCardMain), 0x2100, 0,
                        CODE(TaskDestructor_SpStageTitleCard));
  card = TASK_DATA(mainTask);
  card->frame = 0;
  card->showWord = showWord;
  card->bandTask = bandTask;
  card->stripeTask = stripeTask;
  card->wordTask = wordTask;
  card->fade.unk0 = 0;
  card->fade.unk2 = 1;
  card->fade.unk4 = 2;
  card->fade.unk6 = 0;
  card->fade.unk8 = 96;
  card->fade.unkA = 1;

  if (showWord != 0) {
    sub_80543A4(&card->fade);
  }
#ifndef MATCHING
  // with the bugs fixed the band's picture is there from the card's first frame, where the cartridge loads it with the
  // rest on the second and shows what the memory held (special/card.js)
  {
    extern int sa_fixes_on(void);
    if (sa_fixes_on()) {
      struct Strc_80528AC gfx;
      LOAD_CARD_GFX(gfx, 16, 8, 0x77A0, 0x200, 0);
    }
  }
#endif
}

/** Task_SpStageTitleCardMain, 0x0805C560: steps the title card timer, fade-in, target graphics load, and HUD
 *  handoff after 256 frames. */
void Task_SpStageTitleCardMain(void) {
  struct SpTitleCardMain *card = TASK_DATA(gCurTask);
  struct SpTitleCardPiece *band = TASK_DATA(card->bandTask);
  struct SpTitleCardPiece *stripe = TASK_DATA(card->stripeTask);
  struct SpTitleCardPiece *word;

  if (card->showWord != 0) {
    word = TASK_DATA(card->wordTask);
  }

#ifndef MATCHING
  // with the bugs fixed the card keeps its colours while it shows, where on the cartridge the stage's rings write over
  // them (special/card.js): the digits', the last of its pictures loaded
  {
    extern int sa_fixes_on(void);
    if (sa_fixes_on() && card->frame >= 4) {
      s32 i;
      for (i = 0; i < 16; i++) gObjPalette[6 * 16 + i] = gUiGraphics[32].palette[i];
      gFlags |= 0x2;
    }
  }
#endif
  band->frame = card->frame;
  stripe->frame = card->frame;
  if (card->showWord != 0) {
    word->frame = card->frame;
  }

  if (card->showWord != 0 && card->frame <= 105) {
    if (card->frame > 20) {
      sub_805423C(&card->fade);
    } else {
      sub_80543A4(&card->fade);
    }
  }

  card->frame++;
  if (card->frame > 255) {
    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    gStageFlags &= ~1;
    gStagePlayer.moveState &= ~0x200000;
    gStagePlayer.unk38 |= gUnknown_030060E0[0] | gUnknown_030060E0[1];
    gStagePartner.moveState &= ~0x200000;
    gStagePartner.unk38 |= gUnknown_030060E0[0] | gUnknown_030060E0[1];
    CreateSpecialStageHud();
    TaskDestroy(card->stripeTask);
    TaskDestroy(card->bandTask);
    if (card->showWord != 0) {
      TaskDestroy(card->wordTask);
    }
    TaskDestroy(gCurTask);
  } else if (card->frame == 2) {
    SpStageTitleCardLoadGfx(gUnknown_03005154);
  }
}

/** Task_SpStageTitleCardBand, 0x0805C67C: slides the title card band across the bottom, up to the top, and off left. */
void Task_SpStageTitleCardBand(void) {
  struct SpTitleCardPiece *piece = TASK_DATA(gCurTask);

  if (piece->frame > 245) {
    if (piece->box.qUnkA < -32) {
      piece->box.qUnkA += 32;
      if (piece->box.unkE != 0) {
        piece->box.unkE--;
      }
    }
    piece->box.qUnkA -= 26;
  } else if (piece->frame > 45) {
    piece->box.unkC = 17;
  } else if (piece->frame > 33) {
    piece->box.unkC -= 8;
  } else if (piece->frame > 25) {
    piece->box.qUnkA = -16;
  } else if (piece->frame > 15) {
    piece->box.qUnkA -= 26;
    if (piece->box.qUnkA < -16) {
      piece->box.qUnkA = -16;
    }
  }

  sub_8052F78(gUnknown_08681528, &piece->box);
}

/** Task_SpStageTitleCardStripe, 0x0805C70C: scrolls the repeating target stripe along the title card band. */
void Task_SpStageTitleCardStripe(void) {
  char text[27];
  struct SpTitleCardPiece *piece;

  memcpy(text, gUnknown_08681534, 22);
  memset(text + 22, 0, 5);

  piece = TASK_DATA(gCurTask);

  if (piece->frame > 245) {
    piece->box.qUnkA -= 28;
    if (piece->box.qUnkA < -31) {
      if (piece->box.unkE != 0) {
        piece->box.unkE--;
      }
      piece->box.qUnkA += 32;
      piece->scroll = Mod(piece->scroll + 1, 7);
    }
    sub_8052F78(&text[piece->scroll], &piece->box);
  } else if (piece->frame > 45) {
    piece->box.unkC = 19;
    piece->box.qUnkA -= 2;
    if (piece->box.qUnkA < -31) {
      piece->box.qUnkA += 32;
      piece->scroll = Mod(piece->scroll + 1, 7);
    }
    sub_8052F78(&text[piece->scroll], &piece->box);
  } else if (piece->frame > 33) {
    piece->box.unkC -= 8;
    piece->box.qUnkA -= 2;
    if (piece->box.qUnkA < -31) {
      piece->box.qUnkA += 32;
      piece->scroll = Mod(piece->scroll + 1, 7);
    }
    sub_8052F78(&text[piece->scroll], &piece->box);
  } else if (piece->frame > 25) {
    piece->box.qUnkA -= 2;
    piece->box.unkE = 9;
    if (piece->box.qUnkA < -31) {
      piece->box.qUnkA += 32;
      piece->scroll = Mod(piece->scroll + 1, 7);
    }
    sub_8052F78(&text[piece->scroll], &piece->box);
  } else if (piece->frame > 15) {
    piece->box.qUnkA -= 28;
    if (piece->box.qUnkA <= 239) {
      piece->box.unkE = 9 - (piece->box.qUnkA >> 5);
      if (piece->box.qUnkA < -31) {
        piece->box.qUnkA += 32;
        piece->scroll = Mod(piece->scroll + 1, 7);
      }
      sub_8052F78(&text[piece->scroll], &piece->box);
    }
  }
}

/** Task_SpStageTitleCardWord, 0x0805C808: scales the stage word open vertically at the center and slides it off left. */
void Task_SpStageTitleCardWord(void) {
  struct SpTitleCardPiece *piece = TASK_DATA(gCurTask);
  struct UiTurnedText *word = (struct UiTurnedText *)&piece->box;

  if (piece->frame > 245) {
    piece->box.unkC = 73;
    piece->box.qUnkA -= 28;
    if (piece->box.qUnkA < -128) {
      piece->box.unkE = 0;
      piece->box.qUnkA = -128;
    } else {
      sub_8052F78(gUnknown_0868154C, &piece->box);
    }
  } else if (piece->frame > 45) {
    word->scaleY += 16;
    if ((u16)word->scaleY >= 0x100) {
      word->scaleY = 0x100;
      piece->box.qUnkA = 57;
      piece->box.unkC = 73;
      sub_8052F78(gUnknown_0868154C, &piece->box);
    } else {
      piece->box.qUnkA = 41;
      piece->box.unkC = 84 - ((u16)word->scaleY >> 3);
      UiDrawTextTurned((const u8 *)gUnknown_0868154C, word);
    }
  } else if (piece->frame > 33) {
    piece->box.qUnkA = 41;
    piece->box.unkC = 84 - ((u16)word->scaleY >> 3);
    word->scaleY += 16;
    if ((u16)word->scaleY >= 0x100) {
      word->scaleY = 0x100;
    }
    UiDrawTextTurned((const u8 *)gUnknown_0868154C, word);
  }
}

/** TaskDestructor_SpStageTitleCard, 0x0805C8C8: empty destructor for the title card controller task. */
void TaskDestructor_SpStageTitleCard(struct Task *t) {
}
