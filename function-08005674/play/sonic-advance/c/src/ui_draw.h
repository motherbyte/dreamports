// Drawing menu text and tile rows as sprites from gTask_03006240's table of graphics slots.
#ifndef UI_DRAW_H
#define UI_DRAW_H
#include "ui.h"

/** Where a menu text or tile row sits on screen, which slot in gTask_03006240 it uses, and its OAM order and palette. */
struct GameOverB {
  /* 0x00 */ u16 unk0;   // how far apart sub_8052E40 draws its letters, in 32nds of a pixel
  /* 0x02 */ u8 filler2[4];
  /* 0x06 */ u16 unk6;   // the set of the console's turn and stretch values sub_8052E40 draws with
  /* 0x08 */ u16 unk8;
  /* 0x0A */ s16 qUnkA;
  /* 0x0C */ s16 unkC;
  /* 0x0E */ s16 unkE;
  /* 0x10 */ u16 unk10;
  /* 0x12 */ u16 unk12;
  /* 0x14 */ u16 unk14;
  /* 0x16 */ u8 unk16;
};

/** A row of letters turned and stretched: how much, which of the console's sets of values it uses, where, and from
 *  which slot of the pictures. */
struct UiTurnedText {
  /* 0x00 */ s16 scaleX;
  /* 0x02 */ s16 scaleY;
  /* 0x04 */ u16 rotation;
  /* 0x06 */ u16 set;
  /* 0x08 */ u16 order;
  /* 0x0A */ u16 x;
  /* 0x0C */ u16 y;
  /* 0x0E */ s16 length;
  /* 0x10 */ u16 slot;
  /* 0x12 */ u16 palette;
  /* 0x14 */ u8 filler14[2];
  /* 0x16 */ u8 unk16;
};

void UiDrawTextTurned(const u8 *text, struct UiTurnedText *box);
void sub_8052E40(const u8 *text, struct GameOverB *box);
void sub_8052F78(const char *text, struct GameOverB *box);
void sub_805321C(const u8 *text, struct GameOverB *box);
void sub_80535C8(const struct Strc0 *src, u8 slot);

#endif
