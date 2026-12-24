// The staff credits, the list scrolling up between two black bands with the companies' logos among its lines, and while
// a Chaos Emerald is missing, the message after them to go and collect them all.
#include "staff_credits.h"
#include "core.h"
#include "logos.h"
#include "save.h"
#include "sprite.h"
#include "stage_init.h"
#include "ui.h"
#include "wide.h"

#define MUS_STAFF_CREDITS 40
#define ALL_CHAOS_EMERALDS 0x7F
// the save's Chaos Emeralds, a bit each, which save.h names for the buttons
#define SAVE_CHAOS_EMERALDS (gLoadedSaveGame.btnConfig)

// the list starts 48 frames in, stops moving at 8334, fades from 8520 and is over past 8550
#define CREDITS_FIRST_FRAME 48
#define CREDITS_LAST_SCROLL 8334
#define CREDITS_FADE 8520
#define CREDITS_OVER 8550
// how far the list goes in all, in 256ths of a pixel, over how many frames
#define CREDITS_LENGTH 0x143000
#define CREDITS_FRAMES 0x201C

/** One of the menus' sets of tiles: the tiles, their colours, and where a picture made of them is. */
struct UiGraphics {
  /* 0x00 */ const u8 *tiles;
  /* 0x04 */ const u16 *palette;
  /* 0x08 */ s32 unk8;
  /* 0x0C */ s32 unkC;
  /* 0x10 */ s32 unk10;
  /* 0x14 */ s32 unk14;
  /* 0x18 */ s32 unk18;
};

/** A line of the list: how many letters, its colours, how far it is moved down, and its letters. */
struct CreditsLine {
  /* 0x00 */ u8 length;
  /* 0x01 */ u8 palette;
  /* 0x02 */ s8 offsetY;
  /* 0x03 */ u8 text[29];
};

/** The logos' task and the lines' task: the logo and the copyright under the last one, the box a line is written in,
 *  the credits' frame as their main task gives it, and how far the list has gone, in 256ths of a pixel. */
struct CreditsPart {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct Sprite s2;
  /* 0x60 */ struct GameOverB box;
  /* 0x78 */ u32 frame;
  /* 0x7C */ u32 qScroll;
};

/** The credits' main task: their fade, the other two tasks, and their frame. */
struct StaffCredits {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Task *logos;
  /* 0x10 */ struct Task *text;
  /* 0x14 */ s32 frame;
};

extern const struct UiGraphics gUiGraphics[];
extern const u8 gUnknown_0867D738[];
// the list's row each of the four logos is at
extern const u32 gUnknown_0868159C[4];
extern const struct CreditsLine gUnknown_086815B4[];

extern void *iwram_end;
struct OamData *OamMalloc(u8 order);
s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);

/** DrawCreditsText, 0x0805333C: writes a line of the staff credits a letter at a time, each a sprite of its own, a space
 *  only moving on, and the small letters drawn 8 pixels lower from their own tiles. */
void DrawCreditsText(const u8 *text, struct GameOverB *box) {
  struct Strc0 *slot;
  struct OamData base;
  struct OamData *oamBuf;
  struct OamData *oam;
  s32 stepX;
  s32 a;
  s32 i;

  slot = &*(struct Strc0 *)((u8 *)TASK_DATA(gTask_03006240) + 0);
  slot = &slot[box->unk10];
#ifndef MATCHING
  // (which of the UI's pictures these entries of the list are of, for the widescreen view: wide.h)
  gWideSprites.ui_now = (uint8_t)(box->unk10 + 1);
#endif
  stepX = slot->unkA * 8;

  oamBuf = &base;
  a = (slot->unk9 << 14) + (u8)box->unkC;
  oamBuf->attr0 = a;
  base.attr1 = (slot->unk8 << 14) + (box->qUnkA & 0x1FF);
  base.attr2 = (box->unk12 << 12) | (slot->unk0 & 0x3FF);

  for (i = 0; i < box->unkE; text++, i++) {
    if (*text == ' ') {
      base.attr1 += stepX;
    } else {
      s32 tile;

      oam = OamMalloc((box->unk8 + i) >> 3);
      if (iwram_end == oam) break;
#ifndef MATCHING
      WideSpriteAt(box->qUnkA + stepX * i, box->unkC);
#endif

      oam->attr0 = base.attr0;
      oam->attr1 = base.attr1;
      base.attr1 += stepX;
      if (*text > 0x60) {
        oam->attr0 += 8;
        tile = (*text - 0x11) * slot->unk4;
      } else {
        tile = (*text - 0x20) * slot->unk4;
      }
      oam->attr2 = (tile + base.attr2) & 0xF3FF;
    }
  }
#ifndef MATCHING
  gWideSprites.ui_now = 0;
#endif
}

/** StaffCreditsLoadGraphics, 0x0805E1B4: the credits' letters, in two sets of colours, and the black tiles of the
 *  bands. */
void StaffCreditsLoadGraphics(void) {
  struct Strc_80528AC gfx;

  gfx.unk2B = 8;
  gfx.uiGfxID = 59;
  gfx.unk2A = 13;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x400;
  gfx.tilesSize = 0x20;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 15;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.unk2B = 7;
  gfx.uiGfxID = 0;
  gfx.unk2A = 13;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x400;
  gfx.tilesSize = 0x1D80;
  gfx.palette = gUiGraphics[60].palette;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 14;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 45;
  gfx.unk2B = 0;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x20;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0;
  gfx.unk29 = 1;
  gfx.layout = gUnknown_0867D738;
  gfx.layoutSize = 0;
  gfx.unk2A = 5;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);
}

/** CreateStaffCredits, 0x0805E3CC: every task gone but the one of priority 0, then the credits' three tasks, for the
 *  logos, the lines and the count, the two bands in the console's windows, and the song. */
void CreateStaffCredits(void) {
  struct Task *logosTask;
  struct Task *textTask;
  struct CreditsPart *part;
  struct StaffCredits *credits;
  struct Sprite *s;

  TasksDestroyInPriorityRange(1, 0x1800);
  TasksDestroyInPriorityRange(0x1801, 0xFFFF);
  sub_80535FC();
  UiGfxStackInit();

  gDispCnt = 0x1240;
  gBgCntRegs[1] = 0x1907;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  gBgScrollRegs[2][0] = 0;
  gBgScrollRegs[2][1] = 0;

  logosTask = TaskCreate(CODE(Task_StaffCreditsLogos), sizeof(struct CreditsPart), 0x6200, 0, NULL);
  part = TASK_DATA(logosTask);
  part->frame = CREDITS_FIRST_FRAME;
  part->qScroll = 0;

  s = &part->s;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x4000);
  s->graphics.anim = 740;
  s->variant = 0;
  s->x = 0;
  s->y = 0;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0;
  UpdateSpriteAnimation(s);

  s = &part->s2;
  s->graphics.anim = 741;
  s->variant = 1;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x6000);
  s->x = 120;
  s->y = 0;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0;
  UpdateSpriteAnimation(s);

  textTask = TaskCreate(CODE(Task_StaffCreditsText), sizeof(struct CreditsPart), 0x6120, 0, NULL);
  part = TASK_DATA(textTask);
  part->frame = CREDITS_FIRST_FRAME;
  part->qScroll = 0;
  part->box.qUnkA = -80;
  part->box.unkC = 0;
  part->box.unkE = 3;
  part->box.unk8 = 0;
  part->box.unk10 = 7;
  part->box.unk16 = 1;
  part->box.unk12 = 14;
  part->box.unk14 = 5;

  credits = TASK_DATA(TaskCreate(CODE(Task_StaffCreditsMain), sizeof(struct StaffCredits), 0x6000, 0,
                                 CODE(TaskDestructor_StaffCredits)));
  credits->frame = CREDITS_FIRST_FRAME;
  credits->logos = logosTask;
  credits->text = textTask;
  credits->fade.unk0 = 0;
  credits->fade.unk2 = 0;
  credits->fade.unk4 = 1;
  credits->fade.unk6 = 0;
  credits->fade.unk8 = 0x80;
  credits->fade.unkA = 8;

  DMA3_FILL32(0, (void *)(((gBgCntRegs[1] & 0xC) << 12) + VRAM), 0x40);
  gBgSprites_Unknown1[1] = 1;
  gBgSprites_Unknown2[1][0] = 0;
  gBgSprites_Unknown2[1][1] = 0;
  gBgSprites_Unknown2[1][2] = -1;
  gBgSprites_Unknown2[1][3] = 20;

  gDispCnt |= 0x6000;
  gWinRegs[0] = 240;
  gWinRegs[2] = 36;
  gWinRegs[1] = 240;
  gWinRegs[3] = (132 << 8) | 160;
  gWinRegs[4] = 0x3F3F;
  gWinRegs[5] = 0x1F;
  gBldRegs.bldCnt = 0x1FDF;
  gBldRegs.bldAlpha = 16;
  gBldRegs.bldY = 16;

  StaffCreditsLoadGraphics();
  m4aSongNumStart(MUS_STAFF_CREDITS);
}

/** Task_StaffCreditsMain, 0x0805E664: counts the credits' frames for the other two tasks, which stop at 8334, fades to
 *  black past frame 8520, and then goes on to the message, or with all seven Chaos Emeralds to SEGA's logo. */
void Task_StaffCreditsMain(void) {
  struct StaffCredits *credits = TASK_DATA(gCurTask);
  struct CreditsPart *text = TASK_DATA(credits->text);
  struct CreditsPart *logos = TASK_DATA(credits->logos);
  u8 faded;

  if (credits->frame < CREDITS_LAST_SCROLL) {
    text->frame = credits->frame;
    logos->frame = credits->frame;
  } else {
    text->frame = CREDITS_LAST_SCROLL;
    logos->frame = CREDITS_LAST_SCROLL;
  }

  credits->frame++;
  if (credits->frame > CREDITS_FADE) {
    faded = sub_805423C(&credits->fade);
  } else {
    faded = FALSE;
  }

  if (credits->frame > CREDITS_OVER && faded) {
    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    TaskDestroy(credits->text);
    TaskDestroy(credits->logos);
    TaskDestroy(gCurTask);

    if (SAVE_CHAOS_EMERALDS != ALL_CHAOS_EMERALDS) {
      CreateEmeraldsMessage();
    } else {
      CreateSegaLogo();
    }
  }
}

/** Task_StaffCreditsText, 0x0805E724: writes the lines of the list in sight, up to seven, from how far it has gone. */
void Task_StaffCreditsText(void) {
  struct CreditsPart *part = TASK_DATA(gCurTask);
  u32 frame = part->frame;
  u32 scroll, top, first, offset;
  u32 y;
  u8 rows, i;

  if ((frame & 1) == 0) part->qScroll = (Div(CREDITS_LENGTH, CREDITS_FRAMES) + 1) * frame;

  scroll = part->qScroll >> 8;
  top = scroll - 12;
  if (top > 138) {
    first = (scroll - 134) >> 4;
    offset = Mod(scroll - 150, 16) + 8;
  } else {
    first = 0;
    offset = 0;
  }

  y = 36;
  if (first <= 312) {
    rows = 7;
  } else {
    rows = 67 - first;
  }

  for (i = 0; i < rows; i++) {
    if (gUnknown_086815B4[first + i].length != 0) {
      if (top > 138) {
        part->box.unkC = gUnknown_086815B4[first + i].offsetY + y - offset;
      } else {
        s32 below = gUnknown_086815B4[first + i].offsetY + 138;

        part->box.unkC = below - top + y;
      }
      if (part->box.unkC > 138) break;

      part->box.qUnkA = 120 - gUnknown_086815B4[first + i].length * 4;
      part->box.unkE = gUnknown_086815B4[first + i].length;
      part->box.unk8 = i * 16;
      part->box.unk12 = gUnknown_086815B4[first + i].palette + 14;
      DrawCreditsText(gUnknown_086815B4[first + i].text, &part->box);
    }
    y += 16;
  }
}

/** Task_StaffCreditsLogos, 0x0805E854: shows the logo whose row of the list is in sight, the last one stopping in the
 *  middle with the copyright under it. */
void Task_StaffCreditsLogos(void) {
  struct CreditsPart *part = TASK_DATA(gCurTask);
  struct Sprite *s = &part->s;
  struct Sprite *s2 = &part->s2;
  u32 frame = part->frame;
  // the logo to show, in the register the original's compiler kept it in
#ifdef MATCHING
  register u32 logo asm("r5");
#else
  u32 logo;
#endif
  u32 scroll, top, first;
  s32 offset;
  u8 row, i, j;

  if ((frame & 1) == 0) part->qScroll = (Div(CREDITS_LENGTH, CREDITS_FRAMES) + 1) * frame;

  scroll = part->qScroll >> 8;
  top = scroll - 12;
  if (top > 154) {
    first = (top - 138) >> 4;
    offset = Mod(top - 154, 16) + 4;

    logo = 0xFF;
    for (i = 0; i < 10; i++) {
      for (j = 0; j < 4; j++) {
        if (gUnknown_0868159C[j] == first + i) {
          logo = j;
          row = i;
          i = 10;
          j = 5;
        }
      }
    }
    if (first >= gUnknown_0868159C[3] - 3) {
      logo = 3;
      row = 0;
    }

    if (logo != 0xFF) {
      s32 y = 24 - offset;

      y += row * 16;
      s->y = y;
      if (s->y <= 154) {
        s->x = 120;
        if (logo == 0) {
        } else if (logo == 1) {
          s->graphics.anim = 740;
          s->variant = logo;
        } else if (logo == 2) {
          s->graphics.anim = 740;
          s->variant = logo;
        } else {
          s->graphics.anim = 740;
          s->variant = 3;
          if (s->y < 80) s->y = 80;
          s2->x = 120;
          s2->y = s->y + 40;
          UpdateSpriteAnimation(s2);
          DisplaySprite(s2);
        }
        UpdateSpriteAnimation(s);
        DisplaySprite(s);
      }
    }
  }
}

/** TaskDestructor_StaffCredits, 0x0805E97C: the credits' main task has nothing to give back. */
void TaskDestructor_StaffCredits(struct Task *t) {}
