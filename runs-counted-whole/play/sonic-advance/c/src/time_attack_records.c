// The card before a Time Attack run: the zone, the act and its name sliding by over the character's picture, with the
// character's three best times of the act.
#include "core.h"
#include "malloc.h"
#include "save.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "ui.h"
#include "ui_draw.h"

int Div(int num, int denom);
void m4aSongNumStop(u16 n);
void m4aSongNumStartOrContinue(u16 n);
void ApplyGameStageSettingsAndStart(void);

void TimeAttackRecordsInitUI(u8 *vram);
void Task_806BBC0(void);
void sub_806BD24(void);
void sub_806BDC4(u8 rank, struct Task *t);
void sub_806BF04(void);
void TaskDestructor_806BF38(struct Task *t);

/** One of the menus' sets of tiles, as time_attack_results.c has them. */
struct UiGraphics {
  /* 0x00 */ const u8 *tiles;
  /* 0x04 */ const u16 *palette;
  /* 0x08 */ s32 unk8;
  /* 0x0C */ s32 unkC;
  /* 0x10 */ s32 unk10;
  /* 0x14 */ s32 unk14;
  /* 0x18 */ s32 unk18;
};
extern const struct UiGraphics gUiGraphics[];

/** One layer of a character's picture. */
struct CharacterCard {
  /* 0x00 */ const u8 *tiles;
  /* 0x04 */ s32 tilesSize;
  /* 0x08 */ const u16 *palette;
  /* 0x0C */ const u8 *layout;
};
/** Each character's picture, its front layer and its back one. */
extern const struct CharacterCard gUnknown_08684670[NUM_CHARACTERS][2];
/** How many tiles each picture takes, its animation and its variant: the zones', the acts', and each act's name in each
 *  language. */
extern const u16 gUnknown_086846F0[][3];
extern const u16 gUnknown_08684714[][3];
extern const u16 gUnknown_08684720[][12][3];

// as the stage's clock reads a time (time_attack_results.c)
extern const s16 gUnknown_08657FE0[];
extern const u16 gUnknown_0865805A[];
extern const u8 gUnknown_08657EF0[];
extern const u8 gUnknown_08657F68[];

// the save's time records: three for each character and act, the best first
#define TIME_RECORDS_PER_COURSE 3
#define NUM_LEVEL_IDS 18
struct TimeRecords {
  u32 table[NUM_CHARACTERS][NUM_LEVEL_IDS][TIME_RECORDS_PER_COURSE];
};
/** The save, as far as its time records, which save.h keeps as one list. */
struct SaveTimeRecords {
  /* 0x000 */ u8 filler0[0x20];
  /* 0x020 */ struct TimeRecords timeRecords;
};

#define UIGFX_TIMER_DIGITS 32
#define UIGFX_OPTIONS 128
#define ANIM_TIME_ATTACK_WORDS 882
#define MUS_COURSE_SELECTION 4
#define A_BUTTON 0x0001
#define B_BUTTON 0x0002
#define DISPLAY_HEIGHT 160
#define REG_ADDR_BG0HOFS 0x04000010
// how many frames the card stays, when its fade out starts, and the first a key can bring that on
#define CARD_FRAMES 240
#define CARD_FADE_OUT 208
#define CARD_SKIP_FROM 32
// how many lines of the picture's background move together
#define BAND_LINES 24

/** The card's task: the zone, the act, the words over the times, the act's name, how the times are drawn, the fade, the
 *  three times' digits and their places, how far the name has slid, how long the card has been up, twice, one value
 *  nothing reads, and the digits' video memory. */
struct TimeAttackRecords {
  /* 0x000 */ struct Sprite sprites[3];
  /* 0x090 */ struct Sprite name;
  /* 0x0C0 */ struct GameOverB box;
  /* 0x0D8 */ struct StrcUi_805423C fade;
  /* 0x0E4 */ u8 digits[TIME_RECORDS_PER_COURSE][8];
  /* 0x0FC */ s8 places[4];
  /* 0x100 */ s32 qNameX;
  /* 0x104 */ s32 frame;
  /* 0x108 */ s32 slide;
  /* 0x10C */ s32 unk10C;
  /* 0x110 */ void *vram;
};

/** TimeAttackRecordsInitUI, 0x0806B374: the card's tiles and colours: the digits at `vram`, and the two layers of the
 *  character's picture. */
void TimeAttackRecordsInitUI(u8 *vram) {
  struct Strc_80528AC gfx;

  gfx.uiGfxID = UIGFX_TIMER_DIGITS;
  gfx.unk2B = 1;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x580;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 6;
  gfx.vramC = vram;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = UIGFX_OPTIONS;
  gfx.unk2B = 0;
  gfx.tiles = gUnknown_08684670[gSelectedCharacter][1].tiles;
  gfx.tilesSize = gUnknown_08684670[gSelectedCharacter][1].tilesSize;
  gfx.palette = gUnknown_08684670[gSelectedCharacter][1].palette;
  gfx.paletteSize = 0x200;
  gfx.layout = gUnknown_08684670[gSelectedCharacter][1].layout;
  gfx.layoutSize = 0x600;
  gfx.unk28 = 0;
  gfx.unk29 = 1;
  gfx.unk2A = 0x11;
  sub_80528AC(&gfx);

  gfx.uiGfxID = UIGFX_OPTIONS;
  gfx.unk2B = 2;
  gfx.tiles = gUnknown_08684670[gSelectedCharacter][0].tiles;
  gfx.tilesSize = gUnknown_08684670[gSelectedCharacter][0].tilesSize;
  gfx.palette = gUnknown_08684670[gSelectedCharacter][0].palette;
  gfx.paletteSize = 0x200;
  gfx.layout = gUnknown_08684670[gSelectedCharacter][0].layout;
  gfx.layoutSize = 0x600;
  gfx.unk28 = 0;
  gfx.unk29 = 0;
  gfx.unk2A = 0x15;
  sub_80528AC(&gfx);
}

/** CreateTimeAttackRecords, 0x0806B520: the card's screen and task, with the zone, the act, the words over the times
 *  and the act's name, the character's three best times, the first step of its fade, and the course select's song kept
 *  playing. */
void CreateTimeAttackRecords(void) {
  struct Task *t;
  struct GameOverB *box;
  struct Sprite *s;
  struct StrcUi_805423C *fade;
  u8 i;
  void *vram;
  struct TimeAttackRecords *card;

  sub_80535FC();
  UiGfxStackInit();
  gDispCnt = 0x1340;
  gBgCntRegs[0] = 0x1E83;
  gBgCntRegs[1] = 0x1C86;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  vram = VramMalloc(44);
  TimeAttackRecordsInitUI(vram);

  t = TaskCreate(CODE(Task_806BBC0), sizeof(struct TimeAttackRecords), 0x2000U, 0U, CODE(TaskDestructor_806BF38));
  card = TASK_DATA(t);
  fade = &card->fade;
  card->frame = 0;
  card->slide = 0;
  card->unk10C = 0;
  card->vram = vram;
  card->places[0] = 0x21;
  card->places[1] = 0x22;
  card->places[2] = 0x23;

  s = &card->sprites[0];
  s->graphics.dest = VramMalloc(gUnknown_086846F0[gCurrentLevel >> 1][0]);
  s->graphics.anim = gUnknown_086846F0[gCurrentLevel >> 1][1];
  s->variant = gUnknown_086846F0[gCurrentLevel >> 1][2];
  s->x = 25;
  s->y = 24;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = 0x480;
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  s = &card->sprites[1];
  s->graphics.dest = VramMalloc(gUnknown_08684714[gCurrentLevel & 1][0]);
  s->graphics.anim = gUnknown_08684714[gCurrentLevel & 1][1];
  s->variant = gUnknown_08684714[gCurrentLevel & 1][2];
  s->x = 93;
  s->y = 27;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = 0x480;
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  s = &card->sprites[2];
  s->graphics.dest = VramMalloc(12);
  s->graphics.anim = ANIM_TIME_ATTACK_WORDS;
  s->variant = 2;
  s->x = 25;
  s->y = 80;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = 0x480;
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  s = &card->name;
  s->graphics.dest = VramMalloc(gUnknown_08684720[gLoadedSaveGame.uiLanguage][gCurrentLevel][0]);
  s->graphics.anim = gUnknown_08684720[gLoadedSaveGame.uiLanguage][gCurrentLevel][1];
  s->variant = gUnknown_08684720[gLoadedSaveGame.uiLanguage][gCurrentLevel][2];
  card->qNameX = -(90 << 8);
  s->x = -90;
  s->y = 48;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = 0x480;
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  box = &card->box;
  box->qUnkA = 0xF0;
  box->unkC = 0x8C;
  box->unkE = 8;
  box->unk10 = 1;
  box->unk12 = 6;
  box->unk16 = 1;
  box->unk8 = 0x18;

  for (i = 0; i < TIME_RECORDS_PER_COURSE; i++) {
    sub_806BDC4(i, t);
  }

  fade->unk0 = 0;
  fade->unk2 = 1;
  fade->unk4 = 2;
  fade->unk6 = 0;
  fade->unk8 = 0x100;
  fade->unkA = 0x10;
  sub_805423C(fade);

  m4aSongNumStartOrContinue(MUS_COURSE_SELECTION);
}

/** Task_806BBC0, 0x0806B8C8: the card up: its background's bands of 24 lines slide by turns to each side, A or B brings
 *  the fade out on, and when it is over the act starts. */
void Task_806BBC0(void) {
  u8 line = 0;
  u32 height = DISPLAY_HEIGHT;
  s8 turn = 0;
  s32 zero = 0;
  struct TimeAttackRecords *card = TASK_DATA(gCurTask);
  struct StrcUi_805423C *fade = &card->fade;
  u32 frame;
  u32 n;
  s16 x;
  u16 *offsets;
  s32 slide;

  frame = card->frame;
  frame++;
  slide = card->slide;
  slide++;
  card->slide = slide;

  if (frame > CARD_FRAMES) {
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    m4aSongNumStop(MUS_COURSE_SELECTION);
    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    TaskDestroy(gCurTask);
    ApplyGameStageSettingsAndStart();
    return;
  }

  if (frame == CARD_FADE_OUT) {
    fade->unk4 = 1;
    fade->unk6 = 0;
  } else if ((gPressedKeys & (A_BUTTON | B_BUTTON)) && frame > CARD_SKIP_FROM && frame < CARD_FADE_OUT) {
    frame = CARD_FADE_OUT - 1;
  }

  x = slide & 0xFF;
  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)REG_ADDR_BG0HOFS;
  gHBlankCopySize = 4;
  offsets = (u16 *)&((u32 *)gBgOffsetsHBlankPrimary)[line];

  while (line < height) {
    n = 0;
    {
      // both kept in the top of a word over the band, as the original's compiler has them
      s32 turnHigh = turn << 24;
      s32 xHigh = x << 16;

      if (line < height) {
        u32 offset;

#ifdef MATCHING
        // the original's compiler left an addition of nothing here
        asm("add %0, #0" : "=r"(offset) : "0"(x));
#else
        offset = (u16)x;
#endif
        do {
          *offsets++ = offset & 0x1FF;
          *offsets++ = zero;
          line++;
          n++;
        } while (n < BAND_LINES && line < height);
      }
      {
        s32 by = turnHigh >> 24;
        s32 at = xHigh >> 16;

        at += by;
        x = -at;
        turn = -by;
      }
    }
  }

  card->frame = frame;
  sub_805423C(fade);
  sub_806BF04();
  sub_806BD24();
}

/** sub_806BD24, 0x0806BA2C: the card drawn: the zone, the act and the words over the times, the act's name again and
 *  again across the screen, and each of the three times with its place. */
void sub_806BD24(void) {
  struct GameOverB *box;
  struct Sprite *s;
  u8 i;
  struct TimeAttackRecords *card = TASK_DATA(gCurTask);

  box = &card->box;
  for (i = 0; i < 3; i++) {
    s = &card->sprites[i];
    DisplaySprite(s);
  }

  s = &card->name;
  s->x = card->qNameX >> 8;
  while (s->x < 500) {
    DisplaySprite(s);
    s->x += 200;
  }

  for (i = 0; i < TIME_RECORDS_PER_COURSE; i++) {
    box->unkE = 1;
    box->qUnkA = 44;
    box->unkC = i * 16 + 92;
    sub_8052F78((const char *)&card->places[i], box);

    box->unkE = 7;
    box->qUnkA = 80;
    sub_8052F78((const char *)&card->digits[i][0], box);
  }
}

/** sub_806BDC4, 0x0806BACC: one of the character's three best times of the act as digits, as the stage's clock draws
 *  them, or all nines from 10:00 on, with the two marks between them. */
void sub_806BDC4(u8 rank, struct Task *t) {
  s32 minutes;
  s32 frames;
  s32 seconds;
  u32 record;
  struct TimeAttackRecords *card = TASK_DATA(t);

  record = ((struct SaveTimeRecords *)&gLoadedSaveGame)->timeRecords.table[gSelectedCharacter][gCurrentLevel][rank];
  if (record >= MAX_COURSE_TIME) {
    card->digits[rank][6] = 0x29;
    card->digits[rank][5] = 0x29;
    card->digits[rank][3] = 0x29;
    card->digits[rank][2] = 0x25;
    card->digits[rank][0] = 0x29;
  } else {
    seconds = Div(record, 60);
    minutes = Div(seconds, 60);
    seconds = seconds - gUnknown_08657FE0[minutes];
    frames = (record - gUnknown_08657FE0[seconds] - gUnknown_0865805A[minutes]) * 2;

    card->digits[rank][6] = gUnknown_08657EF0[frames + 1];
    card->digits[rank][5] = gUnknown_08657EF0[frames + 0];
    card->digits[rank][3] = gUnknown_08657F68[seconds * 2 + 1];
    card->digits[rank][2] = gUnknown_08657F68[seconds * 2 + 0];
    card->digits[rank][0] = gUnknown_08657F68[minutes * 2 + 1];
  }
  card->digits[rank][1] = 0x2A;
  card->digits[rank][4] = 0x2A;
}

/** sub_806BF04, 0x0806BC0C: the act's name two pixels further to the left, back to the start of its loop every 200. */
void sub_806BF04(void) {
  struct TimeAttackRecords *card = TASK_DATA(gCurTask);

  card->qNameX -= 2 << 8;
  if (card->qNameX < -(200 << 8)) {
    card->qNameX += 200 << 8;
  }
}

/** TaskDestructor_806BF38, 0x0806BC40: the card's pictures and its digits' tiles freed. */
void TaskDestructor_806BF38(struct Task *t) {
  struct TimeAttackRecords *card = TASK_DATA(t);

  VramFree(card->sprites[0].graphics.dest);
  VramFree(card->sprites[1].graphics.dest);
  VramFree(card->sprites[2].graphics.dest);
  VramFree(card->name.graphics.dest);
  VramFree(card->vram);
}
