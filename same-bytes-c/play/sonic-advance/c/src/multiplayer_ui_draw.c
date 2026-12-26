// A name's letters drawn turned and stretched, as the name entry's screen shows the one being typed.
#include "ui_draw.h"
#ifndef MATCHING
#include "wide.h"
#endif

extern void *iwram_end;
struct OamData *OamMalloc(u8 order);
void SetAffineParams(u16 angle, s16 scaleX, s16 scaleY, u16 set);

/** sub_8052D64, 0x08052D30: draws a row of letters turned and stretched at double size as the box says. What every
 *  letter's sprite shares is worked out once, on the stack, and copied to each. */
void sub_8052D64(const u8 *text, struct UiTurnedText *box) {
  struct Strc0 *slot;
  u16 shared[4];
  s32 set;
  s32 turned;
  s32 col;

  slot = &*(struct Strc0 *)((u8 *)TASK_DATA(gTask_03006240) + 0);
  slot = &slot[box->slot];
#ifndef MATCHING
  // (which of the UI's pictures these entries of the list are of, for the widescreen view: wide.h)
  gWideSprites.ui_now = (uint8_t)(box->slot + 1);
#endif

  SetAffineParams(box->rotation, box->scaleX, box->scaleY, box->set);

  set = box->set;
  turned = 3;

  shared[0] = ((turned << 8) | (slot->unk9 << 14)) | (box->y & 0xFF);
  shared[2] = (box->palette << 12) | (slot->unk0 & 0x3FF);

  for (col = 0; col < box->length; col++) {
    struct OamData *oam = OamMalloc(box->order >> 3);
    if (iwram_end == oam) break;

    oam->attr0 = shared[0];
    oam->attr1 = (slot->unk8 << 14) | (set << 9) | ((slot->unkA * col * 8 + box->x) & 0x1FF);
    oam->attr2 = shared[2] + slot->unk4 * (text[col] - 0x20);
  }
#ifndef MATCHING
  gWideSprites.ui_now = 0;
#endif
}
