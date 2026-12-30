// Drawing a row of letters behind the backgrounds in front, as the list of players met over the link does.
#include "ui_draw.h"
#include "time.h"
#include "wide.h"

extern void *iwram_end;
struct OamData *OamMalloc(u8 order);

/** sub_805345C, 0x08053428: draws a row of letters as sub_805321C does, behind the backgrounds in front. */
void sub_805345C(const u8 *text, struct GameOverB *box) {
  struct Strc0 *slot;
  struct OamData base;
  struct OamData *oamBuf;
  struct OamData *oam;
  s32 stepX;
  s32 a;
  s32 col;

  slot = &*(struct Strc0 *)((u8 *)TASK_DATA(gTask_03006240) + 0);
  slot = &slot[box->unk10];
#ifndef MATCHING
  gWideSprites.ui_now = (uint8_t)(box->unk10 + 1);
#endif
  stepX = slot->unkA * 8;

  oamBuf = &base;
  a = (slot->unk9 << 14) + (u8)box->unkC;
  oamBuf->attr0 = a;
  oamBuf->attr1 = (slot->unk8 << 14) + (box->qUnkA & 0x1FF);
  oamBuf->attr2 = (box->unk12 << 12) | (slot->unk0 & 0x3FF) | 0x800;

  for (col = 0; col < box->unkE; col++) {
    oam = OamMalloc((box->unk8 + col) >> 3);
    if (iwram_end == oam) break;
#ifndef MATCHING
    WideSpriteAt(box->qUnkA + stepX * col, box->unkC);
#endif

    oam->attr0 = base.attr0;
    oam->attr1 = base.attr1;
    base.attr1 += stepX;
    oam->attr2 = (text[col] - 0x20) * slot->unk4 + base.attr2;
  }
#ifndef MATCHING
  gWideSprites.ui_now = 0;
#endif
}
