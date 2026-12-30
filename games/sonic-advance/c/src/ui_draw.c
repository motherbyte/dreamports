// Drawing menu text and tile strips as OAM sprites, from the table kept in gTask_03006240.
#include "ui_draw.h"
#include "time.h"
#include "wide.h"

extern void *iwram_end;
struct OamData *OamMalloc(u8 order);

void SetAffineParams(u16 angle, s16 scaleX, s16 scaleY, u16 set);

// a letter as big as it is, neither turned nor stretched
#define SCALE_NONE 0x100

/** UiDrawTextTurned, 0x08052C50: draws a row of letters see-through, turned and stretched at double size as the box
 *  says, or plain when it asks for neither. */
void UiDrawTextTurned(const u8 *text, struct UiTurnedText *box) {
  struct Strc0 *slot;
  struct OamData *oam;
  s32 set;
  s32 turned;
  s32 col;

  slot = &*(struct Strc0 *)((u8 *)TASK_DATA(gTask_03006240) + 0);
  slot = &slot[box->slot];
#ifndef MATCHING
  // (which of the UI's pictures these entries of the list are of, for the widescreen view: wide.h)
  gWideSprites.ui_now = (uint8_t)(box->slot + 1);
#endif

  if (box->rotation == 0 && box->scaleX == SCALE_NONE && box->scaleY == SCALE_NONE) {
    set = 0;
    turned = 0;
  } else {
    SetAffineParams(box->rotation, box->scaleX, box->scaleY, box->set);
    set = box->set;
    turned = 3;
  }

  for (col = 0; col < box->length; col++) {
    oam = OamMalloc(box->order >> 3);
    if (iwram_end == oam) break;

    oam->attr0 = (slot->unk9 << 14) | (u8)box->y | (turned << 8) | 0x400;
    oam->attr1 = (slot->unk8 << 14) | (set << 9) | ((slot->unkA * col * 8 + box->x) & 0x1FF);
    oam->attr2 = (box->palette << 12) + (slot->unk0 + slot->unk4 * (text[col] - 0x20));
  }
#ifndef MATCHING
  gWideSprites.ui_now = 0;
#endif
}

/** 0x08052E0C, sub_8052E40: draws a row of UI tiles as OAM sprites turned and stretched by the box's set of the
 *  console's turn and stretch values, at double size, each `unk0` 32nds of a pixel after the one before. */
void sub_8052E40(const u8 *text, struct GameOverB *box) {
  struct Strc0 *slot;
  struct OamData *oam;
  s32 set;
  s32 turned;
  s32 attr2;
  s32 col;

  slot = &*(struct Strc0 *)((u8 *)TASK_DATA(gTask_03006240) + 0);
  slot = &slot[box->unk10];
#ifndef MATCHING
  // (which of the UI's pictures these entries of the list are of, for the widescreen view: wide.h)
  gWideSprites.ui_now = (uint8_t)(box->unk10 + 1);
#endif

  set = box->unk6;
  // turned and stretched, and drawn twice its size so nothing turned is cut off
  turned = 3;
  for (col = 0; col < box->unkE; col++) {
    oam = OamMalloc(box->unk8 >> 3);
    if (iwram_end == oam) break;

    oam->attr0 = (slot->unk9 << 14) + (turned << 8) + (box->unkC & 0x1FF);
    oam->attr1 = (slot->unk8 << 14) + (set << 9) + ((box->unk0 * col) >> 5) + box->qUnkA;
    attr2 = box->unk12 << 12;
    attr2 += slot->unk0 + slot->unk4 * (text[col] - 0x20);
    oam->attr2 = attr2;
  }
#ifndef MATCHING
  gWideSprites.ui_now = 0;
#endif
}

#ifndef MATCHING
// (for the console's time: the memory a text is in, the cartridge's 8 MB, or the work memory, where the console's
// stack is too. This build's own stack comes after the cartridge's 8 MB, so a text on it counts as the work memory's)
static u32 text_memory(const void *text) {
  return (uintptr_t)text >= ROM && (uintptr_t)text < ROM + 0x00800000u ? ROM : IW;
}
#endif

/** 0x08052F44, sub_8052F78: draws a row or grid of UI tiles as semi-transparent OAM sprites, stepping horizontally by
 *  the slot's tile width and vertically by its height. */
void sub_8052F78(const char *text, struct GameOverB *box) {
  struct Strc0 *slot;
  u16 base[4];
  struct OamData *oam;
  s32 stepX;
  s32 stepY;
  s32 col;
  s32 row;

  slot = &*(struct Strc0 *)((u8 *)TASK_DATA(gTask_03006240) + 0);
  slot = &slot[box->unk10];
#ifndef MATCHING
  // (which of the UI's pictures these entries of the list are of, for the widescreen view: wide.h)
  gWideSprites.ui_now = (uint8_t)(box->unk10 + 1);
#endif
  stepX = slot->unkA * 8;
  stepY = slot->unkB * 8;

  base[0] = (slot->unk9 << 14) + (box->unkC & 0xFF) + 0x400;
  base[1] = (slot->unk8 << 14) + (box->qUnkA & 0x1FF);
  base[2] = (box->unk12 << 12) | (slot->unk0 & 0x3FF);

  TIME(0x08052F44, 0x08052FAC, box->unk16 != 0 ? 0x08052FAFu : 0x08053009u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW, IW);
  if (box->unk16 != 0) {
    TIME(0x08052FAE, 0x08052FB2, 0x08052FE3u);
    for (col = 0; col < box->unkE; col++) {
      TIME(0x08052FE2, 0x08052FF4, 0x080047FDu, IW, IW);
      oam = OamMalloc(box->unk8 >> 3);
      TIME(0x08052FF6, 0x08052FFE, iwram_end == oam ? 0x08053001u : 0x08052FC1u, IW);
      if (iwram_end == oam) {
        TIME(0x08053000, 0x08053000, 0x08053085u);
        break;
      }
#ifndef MATCHING
      WideSpriteAt(box->qUnkA + stepX * col, box->unkC);
#endif

      oam->attr0 = base[0];
      oam->attr1 = base[1];
      base[1] += stepX;
      oam->attr2 = ((u8)text[col] - 0x20) * slot->unk4 + base[2];
      TIME(0x08052FC0, 0x08052FE0, 0x08052FE3u, IW, IW, IW, IW, IW, IW, text_memory(text), IW,
           (u32)((u8)text[col] - 0x20), IW, IW);
    }
    if (col >= box->unkE) {
      TIME(0x08052FE2, 0x08052FE8, 0x08053085u, IW);
    }
  } else {
    TIME(0x08053008, 0x0805300E, box->unk14 <= 0 ? 0x08053085u : 0x08053011u, IW);
    if (box->unk14 > 0) TIME(0x08053010, 0x08053012, 0x08053015u);
    for (row = 0; row < box->unk14; row++) {
      base[1] = (slot->unk8 << 14) + (box->qUnkA & 0x1FF);
      TIME(0x08053014, 0x08053030, 0x08053055u, IW, IW, IW, IW);
      for (col = ((-box->qUnkA) & 0x1FF) >> 7; col < box->unkE; col++) {
        TIME(0x08053054, 0x08053068, 0x080047FDu, IW, IW);
        oam = OamMalloc(box->unk8 >> 3);
        TIME(0x0805306A, 0x08053074, iwram_end == oam ? 0x08053077u : 0x08053033u, IW);
        if (iwram_end == oam) break;
#ifndef MATCHING
        WideSpriteAt(box->qUnkA + stepX * (col - (((-box->qUnkA) & 0x1FF) >> 7)), box->unkC + stepY * row);
#endif

        oam->attr0 = base[0];
        oam->attr1 = base[1];
        base[1] += stepX;
        oam->attr2 = ((u8)text[col] - 0x20) * slot->unk4 + base[2];
        TIME(0x08053032, 0x08053052, 0x08053055u, IW, IW, IW, IW, IW, IW, text_memory(text), IW,
             (u32)((u8)text[col] - 0x20), IW, IW);
      }
      if (col >= box->unkE) {
        TIME(0x08053054, 0x0805305A, 0x08053077u, IW);
      }
      {
        s32 attr0 = base[0];
        base[0] = stepY + attr0;
      }
      TIME(0x08053076, 0x08053082, row + 1 < box->unk14 ? 0x08053015u : 0x08053085u, IW, IW, IW);
    }
  }
  TIME(0x08053084, 0x08053092, BACK);
#ifndef MATCHING
  gWideSprites.ui_now = 0;
#endif
}

/** UiDrawTextFade, 0x08053098: draws a row or grid of UI tiles as opaque OAM sprites, all at the box's OAM order,
 *  stepping horizontally by the slot's tile width and vertically by its height. */
void UiDrawTextFade(const char *text, struct GameOverB *box) {
  struct Strc0 *slot;
  u16 base[4];
  struct OamData *oam;
  s32 stepX;
  s32 stepY;
  s32 col;
  s32 row;
#ifndef MATCHING
  u32 textAt = text_memory(text);
  u32 boxAt = IW;
#endif

  slot = &*(struct Strc0 *)((u8 *)TASK_DATA(gTask_03006240) + 0);
  slot = &slot[box->unk10];
#ifndef MATCHING
  // (which of the UI's pictures these entries of the list are of, for the widescreen view: wide.h)
  gWideSprites.ui_now = (uint8_t)(box->unk10 + 1);
#endif
  stepX = slot->unkA * 8;
  stepY = slot->unkB * 8;

  base[0] = (slot->unk9 << 14) + (box->unkC & 0xFF);
  base[1] = (slot->unk8 << 14) + (box->qUnkA & 0x1FF);
  base[2] = (box->unk12 << 12) | (slot->unk0 & 0x3FF);

  TIME(0x08053098, 0x080530FA, box->unk16 != 0 ? 0x080530FDu : 0x08053159u, IW, IW, boxAt, IW, IW, IW, boxAt, IW, IW,
       boxAt, IW, boxAt, IW, IW, boxAt);
  if (box->unk16 != 0) {
    TIME(0x080530FC, 0x08053100, 0x08053133u);
    for (col = 0; col < box->unkE; col++) {
      TIME(0x08053132, 0x08053144, 0x080047FDu, boxAt, boxAt);
      oam = OamMalloc(box->unk8 >> 3);
      TIME(0x08053146, 0x0805314E, iwram_end == oam ? 0x08053151u : 0x08053111u, IW);
      if (iwram_end == oam) {
        TIME(0x08053150, 0x08053150, 0x080531D5u);
        break;
      }
#ifndef MATCHING
      WideSpriteAt(box->qUnkA + stepX * col, box->unkC);
#endif

      oam->attr0 = base[0];
      oam->attr1 = base[1];
      base[1] += stepX;
      oam->attr2 = ((u8)text[col] - 0x20) * slot->unk4 + base[2];
      TIME(0x08053110, 0x08053130, 0x08053133u, IW, IW, IW, IW, IW, IW, textAt, IW, (u32)slot->unk4, IW, IW);
    }
    if (col >= box->unkE) {
      TIME(0x08053132, 0x08053138, 0x080531D5u, boxAt);
    }
  } else {
    TIME(0x08053158, 0x0805315E, box->unk14 <= 0 ? 0x080531D5u : 0x08053161u, boxAt);
    if (box->unk14 > 0) TIME(0x08053160, 0x08053162, 0x08053165u);
    for (row = 0; row < box->unk14; row++) {
      base[1] = (slot->unk8 << 14) + (box->qUnkA & 0x1FF);
      TIME(0x08053164, 0x08053180, 0x080531A5u, IW, boxAt, IW, boxAt);
      for (col = ((-box->qUnkA) & 0x1FF) >> 7; col < box->unkE; col++) {
        TIME(0x080531A4, 0x080531B8, 0x080047FDu, boxAt, boxAt);
        oam = OamMalloc(box->unk8 >> 3);
        TIME(0x080531BA, 0x080531C4, iwram_end == oam ? 0x080531C7u : 0x08053183u, IW);
        if (iwram_end == oam) break;
#ifndef MATCHING
        WideSpriteAt(box->qUnkA + stepX * (col - (((-box->qUnkA) & 0x1FF) >> 7)), box->unkC + stepY * row);
#endif

        oam->attr0 = base[0];
        oam->attr1 = base[1];
        base[1] += stepX;
        oam->attr2 = ((u8)text[col] - 0x20) * slot->unk4 + base[2];
        TIME(0x08053182, 0x080531A2, 0x080531A5u, IW, IW, IW, IW, IW, IW, textAt, IW, (u32)slot->unk4, IW, IW);
      }
      if (col >= box->unkE) {
        TIME(0x080531A4, 0x080531AA, 0x080531C7u, boxAt);
      }
      {
        s32 attr0 = base[0];
        base[0] = stepY + attr0;
      }
      TIME(0x080531C6, 0x080531D2, row + 1 < box->unk14 ? 0x08053165u : 0x080531D5u, IW, IW, boxAt);
    }
  }
  TIME(0x080531D4, 0x080531E2, BACK);
#ifndef MATCHING
  gWideSprites.ui_now = 0;
#endif
}

/** 0x080531E8, sub_805321C: draws a row or grid of UI tiles as opaque OAM sprites, advancing the OAM order by column. */
void sub_805321C(const u8 *text, struct GameOverB *box) {
  struct Strc0 *slot;
  struct OamData base;
  struct OamData *oamBuf;
  struct OamData *oam;
  s32 stepX;
  s32 stepY;
  s32 a;
  s32 col;
  s32 row;

  slot = &*(struct Strc0 *)((u8 *)TASK_DATA(gTask_03006240) + 0);
  slot = &slot[box->unk10];
#ifndef MATCHING
  // (which of the UI's pictures these entries of the list are of, for the widescreen view: wide.h)
  gWideSprites.ui_now = (uint8_t)(box->unk10 + 1);
#endif
  stepX = slot->unkA * 8;
  stepY = slot->unkB * 8;

  oamBuf = &base;
  a = (slot->unk9 << 14) + (u8)box->unkC;
  oamBuf->attr0 = a;
  base.attr1 = (slot->unk8 << 14) + (box->qUnkA & 0x1FF);
  base.attr2 = (box->unk12 << 12) | (slot->unk0 & 0x3FF);

  TIME(0x080531E8, 0x0805324A, box->unk16 != 0 ? 0x0805324Du : 0x080532A9u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW, IW);
  if (box->unk16 != 0) {
    TIME(0x0805324C, 0x08053250, 0x08053283u);
    for (col = 0; col < box->unkE; col++) {
      TIME(0x08053282, 0x08053296, 0x080047FDu, IW, IW);
      oam = OamMalloc((box->unk8 + col) >> 3);
      TIME(0x08053298, 0x080532A0, iwram_end == oam ? 0x080532A3u : 0x08053261u, IW);
      if (iwram_end == oam) {
        TIME(0x080532A2, 0x080532A2, 0x08053327u);
        break;
      }
#ifndef MATCHING
      WideSpriteAt(box->qUnkA + stepX * col, box->unkC);
#endif

      oam->attr0 = base.attr0;
      oam->attr1 = base.attr1;
      base.attr1 += stepX;
      oam->attr2 = (text[col] - 0x20) * slot->unk4 + base.attr2;
      TIME(0x08053260, 0x08053280, 0x08053283u, IW, IW, IW, IW, IW, IW, text_memory(text), IW, (u32)(text[col] - 0x20),
           IW, IW);
    }
    if (col >= box->unkE) {
      TIME(0x08053282, 0x08053288, 0x08053327u, IW);
    }
  } else {
    TIME(0x080532A8, 0x080532AE, box->unk14 <= 0 ? 0x08053327u : 0x080532B1u, IW);
    if (box->unk14 > 0) TIME(0x080532B0, 0x080532B2, 0x080532B5u);
    for (row = 0; row < box->unk14; row++) {
      base.attr1 = (slot->unk8 << 14) + (box->qUnkA & 0x1FF);
      TIME(0x080532B4, 0x080532D0, 0x080532F5u, IW, IW, IW, IW);
      for (col = ((-box->qUnkA) & 0x1FF) >> 7; col < box->unkE; col++) {
        TIME(0x080532F4, 0x0805330A, 0x080047FDu, IW, IW);
        oam = OamMalloc((box->unk8 + col) >> 3);
        TIME(0x0805330C, 0x08053316, iwram_end == oam ? 0x08053319u : 0x080532D3u, IW);
        if (iwram_end == oam) break;
#ifndef MATCHING
        WideSpriteAt(box->qUnkA + stepX * (col - (((-box->qUnkA) & 0x1FF) >> 7)), box->unkC + stepY * row);
#endif

        oam->attr0 = base.attr0;
        oam->attr1 = base.attr1;
        base.attr1 += stepX;
        oam->attr2 = (text[col] - 0x20) * slot->unk4 + base.attr2;
        TIME(0x080532D2, 0x080532F2, 0x080532F5u, IW, IW, IW, IW, IW, IW, text_memory(text), IW,
             (u32)(text[col] - 0x20), IW, IW);
      }
      if (col >= box->unkE) {
        TIME(0x080532F4, 0x080532FA, 0x08053319u, IW);
      }
      base.attr0 += stepY;
      TIME(0x08053318, 0x08053324, row + 1 < box->unk14 ? 0x080532B5u : 0x08053327u, IW, IW, IW);
    }
  }
  TIME(0x08053326, 0x08053334, BACK);
#ifndef MATCHING
  gWideSprites.ui_now = 0;
#endif
}

/** 0x08053594, sub_80535C8: updates the tile stride and sprite shape of one graphics slot in gTask_03006240. */
void sub_80535C8(const struct Strc0 *src, u8 slot) {
  struct Task_3006240 *taskData = TASK_DATA(gTask_03006240);
  struct Strc0 *dst = &taskData->unk0[slot];

  dst->unk4 = src->unk4;
  dst->unk8 = src->unk8;
  dst->unk9 = src->unk9;
  dst->unkA = src->unkA;
  dst->unkB = src->unkB;
  TIME(0x08053594, 0x080535C0, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}
