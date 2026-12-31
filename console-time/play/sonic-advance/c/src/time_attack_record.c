// Time Attack's records of an act: its three best times with each character, left and right going through the
// characters, whose picture, name and times change with them.
#include "core.h"
#include "save.h"
#include "sprite.h"
#include "task.h"
#include "ui.h"
#include "ui_draw.h"
#ifndef MATCHING
#include "stack.h"
#endif

int Div(int num, int denom);
void m4aSongNumStart(u16 n);
void m4aSongNumStop(u16 n);
void m4aSongNumStartOrContinue(u16 n);
void CreateCourseSelect(u8 backFromRecords);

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

/** Each character's picture, and the one behind it. */
extern const u8 sRecordSonicTiles[];
extern const u8 sRecordSonicLayout[];
extern const u8 sRecordSonicBackTiles[];
extern const u16 sRecordSonicBackPalette[];
extern const u8 sRecordSonicBackLayout[];
extern const u8 sRecordTailsTiles[];
extern const u8 sRecordTailsLayout[];
extern const u8 sRecordTailsBackTiles[];
extern const u16 sRecordTailsBackPalette[];
extern const u8 sRecordTailsBackLayout[];
extern const u8 sRecordKnucklesTiles[];
extern const u8 sRecordKnucklesLayout[];
extern const u8 sRecordKnucklesBackTiles[];
extern const u16 sRecordKnucklesBackPalette[];
extern const u8 sRecordKnucklesBackLayout[];
extern const u8 sRecordAmyTiles[];
extern const u8 sRecordAmyLayout[];
extern const u8 sRecordAmyBackTiles[];
extern const u16 sRecordAmyBackPalette[];
extern const u8 sRecordAmyBackLayout[];
/** The animation and variant of each zone's name, each act's and each character's, and how far the arrows are from their
 *  places as they move. */
extern const u16 sRecordZones[][2];
extern const u16 sRecordActs[][2];
extern const u8 sRecordArrowOffsets[8];
extern const u16 sRecordNames[][2];

// as the stage's clock reads a time (time_attack_results.c)
extern const s16 gUnknown_08657FE0[];
extern const u16 gUnknown_0865805A[];
extern const u8 gUnknown_08657EF0[];
extern const u8 gUnknown_08657F68[];

// the save's time records, as time_attack_records.c has them
#define TIME_RECORDS_PER_COURSE 3
#define NUM_LEVEL_IDS 18
struct TimeRecords {
  u32 table[NUM_CHARACTERS][NUM_LEVEL_IDS][TIME_RECORDS_PER_COURSE];
};
struct SaveTimeRecords {
  /* 0x000 */ u8 filler0[0x20];
  /* 0x020 */ struct TimeRecords timeRecords;
};

#define UIGFX_TIMER_DIGITS 32
#define UIGFX_OPTIONS 128
#define ANIM_TIME_ATTACK_WORDS 882
#define ANIM_ARROW 857
#define ANIM_CHARACTER_NAMES 879
#define MUS_RECORDS 10
#define SE_MOVE 108
#define SE_RETURN 107
#define B_BUTTON 0x0002
#define DPAD_RIGHT 0x0010
#define DPAD_LEFT 0x0020
#define SPRITE_FLAG_X_FLIP 0x400
#define OBJ_VRAM0 0x06010000
#define REG_ADDR_BG0HOFS 0x04000010
#define DISPLAY_HEIGHT 160
#define DISPLAY_WIDTH 240
// how many lines of the background move together
#define BAND_LINES 24

/** What draws the times, and what draws the character's name: how long the screen has been up, the character shown and
 *  the one before, the frames until the next can come, and the act. */
struct TimeAttackRecordPart {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct GameOverB box;
  /* 0x48 */ s32 frame;
  /* 0x4C */ s32 unk4C;
  /* 0x50 */ u8 character;
  /* 0x51 */ u8 before;
  /* 0x52 */ u8 wait;
  /* 0x53 */ u8 unk53;
  /* 0x54 */ u8 level;
};

/** The screen: its fade, the zone, the act, the words over the times and the arrow, the two parts above, and what they
 *  are told. */
struct TimeAttackRecord {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Sprite zone;
  /* 0x3C */ struct Sprite act;
  /* 0x6C */ struct Sprite words;
  /* 0x9C */ struct Sprite arrow;
  /* 0xCC */ struct Task *times;
  /* 0xD0 */ struct Task *name;
  /* 0xD4 */ s32 frame;
  /* 0xD8 */ s32 unkD8;
  /* 0xDC */ u8 character;
  /* 0xDD */ u8 before;
  /* 0xDE */ u8 wait;
  /* 0xDF */ u8 leaving;
  /* 0xE0 */ u8 level;
};

void TimeAttackRecordInitUI(void);
void Task_TimeAttackRecord(void);
void DrawTimeAttackRecord(void);
void Task_TimeAttackRecordTimes(void);
void TaskDestructor_TimeAttackRecord(struct Task *t);
void Task_TimeAttackRecordName(void);

/** TimeAttackRecordInitUI, 0x08060C54: Sonic's picture, the one behind it, and the digits. */
void TimeAttackRecordInitUI(void) {
  struct Strc_80528AC gfx;

  UiGfxStackInit();

  gfx.uiGfxID = UIGFX_OPTIONS;
  gfx.unk2B = 1;
  gfx.tiles = sRecordSonicTiles;
  gfx.tilesSize = 0x1900;
  gfx.layout = sRecordSonicLayout;
  gfx.layoutSize = 0x500;
  gfx.unk29 = 1;
  gfx.unk2A = 0x11;
  gfx.unk0.unk4 = 0;
  gfx.unk0.unk8 = 0;
  gfx.unk0.unk9 = 0;
  gfx.unk0.unkA = 0;
  gfx.unk0.unkB = 0;
  sub_80528AC(&gfx);

  gfx.uiGfxID = UIGFX_OPTIONS;
  gfx.unk2B = 0;
  gfx.tiles = sRecordSonicBackTiles;
  gfx.tilesSize = 0x9C0;
  gfx.palette = sRecordSonicBackPalette;
  gfx.paletteSize = 0x200;
  gfx.layout = sRecordSonicBackLayout;
  gfx.layoutSize = 0x500;
  gfx.unk28 = 0;
  gfx.unk29 = 0;
  gfx.unk2A = 0x15;
  sub_80528AC(&gfx);

  gfx.uiGfxID = UIGFX_TIMER_DIGITS;
  gfx.unk2B = 2;
  gfx.tiles = gUiGraphics[UIGFX_TIMER_DIGITS].tiles;
  gfx.palette = gUiGraphics[UIGFX_TIMER_DIGITS].palette;
  gfx.tilesSize = 0x580;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 2;
  gfx.vramC = (void *)(OBJ_VRAM0 + 0x20);
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[UIGFX_TIMER_DIGITS].unk8;
  gfx.unk0.unk8 = gUiGraphics[UIGFX_TIMER_DIGITS].unkC;
  gfx.unk0.unk9 = gUiGraphics[UIGFX_TIMER_DIGITS].unk10;
  gfx.unk0.unkA = gUiGraphics[UIGFX_TIMER_DIGITS].unk14;
  gfx.unk0.unkB = gUiGraphics[UIGFX_TIMER_DIGITS].unk18;
  sub_80528AC(&gfx);
}

/** CreateTimeAttackRecord, 0x08060D78: the screen, on Sonic's times of the act, with its song and its fade in. */
void CreateTimeAttackRecord(u8 level) {
  struct Task *t;
  struct Sprite *s;
  struct TimeAttackRecord *record;
  struct TimeAttackRecordPart *part;

  sub_80535FC();
  gDispCnt = 0x1340;
  m4aSongNumStart(MUS_RECORDS);
  gBgCntRegs[0] = 0x1D83;
  gBgCntRegs[1] = 0x1886;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  TimeAttackRecordInitUI();

  record = TASK_DATA(TaskCreate(CODE(Task_TimeAttackRecord), sizeof(struct TimeAttackRecord), 0x2000, 0,
                                CODE(TaskDestructor_TimeAttackRecord)));
  record->frame = 0;
  record->wait = 8;
  record->unkD8 = 0;
  record->fade.unk0 = 0;
  record->fade.unk2 = 1;
  record->fade.unk4 = 2;
  record->fade.unk6 = 0;
  record->fade.unk8 = 0x100;
  record->fade.unkA = 8;
  record->character = 0;
  record->before = 0;
  record->leaving = 0;
  record->level = level;

  s = &record->zone;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0xC80);
  s->graphics.anim = sRecordZones[level >> 1][0];
  s->variant = sRecordZones[level >> 1][1];
  s->graphics.size = 0;
  s->x = 17;
  s->y = 24;
  s->oamFlags = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  s = &record->act;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x1900);
  s->graphics.anim = sRecordActs[level & 1][0];
  s->variant = sRecordActs[level & 1][1];
  s->graphics.size = 0;
  s->x = 85;
  s->y = 27;
  s->oamFlags = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  s = &record->words;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2580);
  s->graphics.anim = ANIM_TIME_ATTACK_WORDS;
  s->variant = 2;
  s->graphics.size = 0;
  s->x = 21;
  s->y = 81;
  s->oamFlags = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  s = &record->arrow;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x3200);
  s->graphics.anim = ANIM_ARROW;
  s->variant = 0;
  s->graphics.size = 0;
  s->x = 20;
  s->y = 80;
  s->oamFlags = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  t = TaskCreate(CODE(Task_TimeAttackRecordTimes), sizeof(struct TimeAttackRecordPart), 0x2030, 0, NULL);
  part = TASK_DATA(t);
  part->unk4C = 0;
  part->box.qUnkA = 0;
  part->box.unkC = 0;
  part->box.unkE = 0;
  part->box.unk10 = 2;
  part->box.unk12 = 2;
  part->box.unk16 = 1;
  part->box.unk8 = 0;
  part->frame = 0;
  part->character = 0;
  part->wait = 0;
  part->unk53 = 0;
  part->level = level;
  record->times = t;

  t = TaskCreate(CODE(Task_TimeAttackRecordName), sizeof(struct TimeAttackRecordPart), 0x2080, 0, NULL);
  part = TASK_DATA(t);
  part->unk4C = 0;
  part->frame = 0;
  part->character = 0;
  part->wait = 0;
  part->unk53 = 0;
  part->level = level;
  record->name = t;

  s = &part->s;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x8E0);
  s->graphics.anim = ANIM_CHARACTER_NAMES;
  s->variant = 8;
  s->graphics.size = 0;
  s->x = 20;
  s->y = 61;
  s->oamFlags = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  sub_805423C(&record->fade);
  m4aSongNumStartOrContinue(MUS_RECORDS);
}

/** Task_TimeAttackRecord, 0x08061110: left and right change the character, B leaves for the course select once the
 *  screen has faded out, and the background's bands of 24 lines slide by turns to each side. */
void Task_TimeAttackRecord(void) {
  u8 line = 0;
  u32 height = DISPLAY_HEIGHT;
  s8 turn = 0;
  s32 zero = 0;
  struct TimeAttackRecord *record = TASK_DATA(gCurTask);
  struct TimeAttackRecordPart *times = TASK_DATA(record->times);
  struct TimeAttackRecordPart *name = TASK_DATA(record->name);
  s32 unkD8 = record->unkD8;
  u32 frame = record->frame;
  u16 *offsets;
  u16 x;
  u8 n;

  frame++;
  record->frame = frame;
  times->frame = frame;
  name->frame = frame;
  record->unkD8 = unkD8;
  times->unk4C = unkD8;
  name->unk4C = unkD8;

  if (record->wait == 0 && record->leaving == 0) {
    if (gRepeatedKeys & DPAD_RIGHT) {
      m4aSongNumStart(SE_MOVE);
      record->wait = 2;
      record->before = record->character;
      record->character = (record->character + 1) & 3;
      m4aSongNumStart(SE_MOVE);
    } else if (gRepeatedKeys & DPAD_LEFT) {
      m4aSongNumStart(SE_MOVE);
      record->wait = 2;
      record->before = record->character;
      record->character = (record->character - 1) & 3;
      m4aSongNumStart(SE_MOVE);
    }

    if (gPressedKeys & B_BUTTON) {
      m4aSongNumStart(SE_RETURN);
      record->leaving = 1;
      record->fade.unk4 = 1;
      record->fade.unk6 = 0x2000 - record->fade.unk6;
      m4aSongNumStart(SE_RETURN);
    }
  } else if (record->wait != 0) {
    record->wait--;
  }

  sub_805423C(&record->fade);
  times->wait = record->wait;
  name->wait = record->wait;
  times->before = record->before;
  times->character = record->character;
  name->before = record->before;
  name->character = record->character;

  if (record->leaving != 0 && record->fade.unk6 > 0x1800 && (s16)record->fade.unk4 == 1) {
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    m4aSongNumStop(MUS_RECORDS);
    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    TaskDestroy(record->times);
    TaskDestroy(record->name);
    TaskDestroy(gCurTask);
    CreateCourseSelect(1);
#ifndef MATCHING
    // the original has `name` in r10 here, which the course select moves to r7 and sub_80528AC, called from
    // sub_8061894, saves last in this frame
    gba_stack_store(-188, gba_stack_address((uint32_t)(uintptr_t)name), 4);
#endif
    return;
  }

  x = frame & 0xFF;
  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  gHBlankCopyTarget = (void *)REG_ADDR_BG0HOFS;
  gHBlankCopySize = 4;
  offsets = (u16 *)&((u32 *)gBgOffsetsHBlankPrimary)[line];

  while (line < height) {
    n = 0;
    {
      // both kept in the top of a word over the band, as the original's compiler has them
      s32 xHigh;
      s32 turnHigh = turn << 24;

      xHigh = x << 16;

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

  DrawTimeAttackRecord();
}

/** DrawTimeAttackRecord, 0x0806139C: the zone, the act, the words over the times, and an arrow at each side of the
 *  character's name, moving out and in. */
void DrawTimeAttackRecord(void) {
  struct TimeAttackRecord *record = TASK_DATA(gCurTask);
  struct Sprite *s;
  u8 step;
  u8 offset;

  s = &record->zone;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s = &record->act;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s = &record->words;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s = &record->arrow;
  UpdateSpriteAnimation(s);
  step = Div(record->frame, 10);
  s->frameFlags |= SPRITE_FLAG_X_FLIP;
  offset = sRecordArrowOffsets[step % 8u];
  s->x = offset + 15;
  DisplaySprite(s);
  s->frameFlags &= ~SPRITE_FLAG_X_FLIP;
  s->x = DISPLAY_WIDTH - (offset + 15);
  DisplaySprite(s);
}

/** Task_TimeAttackRecordTimes, 0x0806144C: the picture of a character just come to, and the three times, drawn as the
 *  stage's clock draws them, or all nines from 10:00 on. */
void Task_TimeAttackRecordTimes(void) {
  struct Strc_80528AC gfx;
  u8 digits[8];
  struct TimeAttackRecordPart *part = TASK_DATA(gCurTask);
  u8 character;
  u8 i;

  if (part->wait < 2) {
    character = part->character;
  } else {
    character = part->before;
  }

  if (part->wait == 1) {
    UiGfxStackInit();
    if (part->character == 0) {
      gfx.uiGfxID = UIGFX_OPTIONS;
      gfx.unk2B = 1;
      gfx.tiles = sRecordSonicTiles;
      gfx.tilesSize = 0x1900;
      gfx.layout = sRecordSonicLayout;
      gfx.layoutSize = 0x500;
      gfx.unk29 = 1;
      gfx.unk2A = 0x11;
      gfx.unk0.unk4 = 0;
      gfx.unk0.unk8 = 0;
      gfx.unk0.unk9 = 0;
      gfx.unk0.unkA = 0;
      gfx.unk0.unkB = 0;
      sub_80528AC(&gfx);

      gfx.uiGfxID = UIGFX_OPTIONS;
      gfx.unk2B = 0;
      gfx.tiles = sRecordSonicBackTiles;
      gfx.tilesSize = 0x9C0;
      gfx.palette = sRecordSonicBackPalette;
      gfx.paletteSize = 0x200;
      gfx.layout = sRecordSonicBackLayout;
      gfx.layoutSize = 0x500;
      gfx.unk28 = 0;
      gfx.unk29 = 0;
      gfx.unk2A = 0x15;
      sub_80528AC(&gfx);
    } else if (part->character == 1) {
      gfx.uiGfxID = UIGFX_OPTIONS;
      gfx.unk2B = 1;
      gfx.tiles = sRecordTailsTiles;
      gfx.tilesSize = 0x1C40;
      gfx.layout = sRecordTailsLayout;
      gfx.layoutSize = 0x500;
      gfx.unk29 = 1;
      gfx.unk2A = 0x11;
      gfx.unk0.unk4 = 0;
      gfx.unk0.unk8 = 0;
      gfx.unk0.unk9 = 0;
      gfx.unk0.unkA = 0;
      gfx.unk0.unkB = 0;
      sub_80528AC(&gfx);

      gfx.uiGfxID = UIGFX_OPTIONS;
      gfx.unk2B = 0;
      gfx.tiles = sRecordTailsBackTiles;
      gfx.tilesSize = 0x680;
      gfx.palette = sRecordTailsBackPalette;
      gfx.paletteSize = 0x200;
      gfx.layout = sRecordTailsBackLayout;
      gfx.layoutSize = 0x500;
      gfx.unk28 = 0;
      gfx.unk29 = 0;
      gfx.unk2A = 0x15;
      sub_80528AC(&gfx);
    } else if (part->character == 2) {
      gfx.uiGfxID = UIGFX_OPTIONS;
      gfx.unk2B = 1;
      gfx.tiles = sRecordKnucklesTiles;
      gfx.tilesSize = 0x1800;
      gfx.layout = sRecordKnucklesLayout;
      gfx.layoutSize = 0x500;
      gfx.unk29 = 1;
      gfx.unk2A = 0x11;
      gfx.unk0.unk4 = 0;
      gfx.unk0.unk8 = 0;
      gfx.unk0.unk9 = 0;
      gfx.unk0.unkA = 0;
      gfx.unk0.unkB = 0;
      sub_80528AC(&gfx);

      gfx.uiGfxID = UIGFX_OPTIONS;
      gfx.unk2B = 0;
      gfx.tiles = sRecordKnucklesBackTiles;
      gfx.tilesSize = 0x7C0;
      gfx.palette = sRecordKnucklesBackPalette;
      gfx.paletteSize = 0x200;
      gfx.layout = sRecordKnucklesBackLayout;
      gfx.layoutSize = 0x500;
      gfx.unk28 = 0;
      gfx.unk29 = 0;
      gfx.unk2A = 0x15;
      sub_80528AC(&gfx);
    } else {
      gfx.uiGfxID = UIGFX_OPTIONS;
      gfx.unk2B = 1;
      gfx.tiles = sRecordAmyTiles;
      gfx.tilesSize = 0x1880;
      gfx.layout = sRecordAmyLayout;
      gfx.layoutSize = 0x500;
      gfx.unk29 = 1;
      gfx.unk2A = 0x11;
      gfx.unk0.unk4 = 0;
      gfx.unk0.unk8 = 0;
      gfx.unk0.unk9 = 0;
      gfx.unk0.unkA = 0;
      gfx.unk0.unkB = 0;
      sub_80528AC(&gfx);

      gfx.uiGfxID = UIGFX_OPTIONS;
      gfx.unk2B = 0;
      gfx.tiles = sRecordAmyBackTiles;
      gfx.tilesSize = 0x4C0;
      gfx.palette = sRecordAmyBackPalette;
      gfx.paletteSize = 0x200;
      gfx.layout = sRecordAmyBackLayout;
      gfx.layoutSize = 0x500;
      gfx.unk28 = 0;
      gfx.unk29 = 0;
      gfx.unk2A = 0x15;
      sub_80528AC(&gfx);
    }
  }

  for (i = 0; i < TIME_RECORDS_PER_COURSE; i++) {
    struct SaveTimeRecords *save = (struct SaveTimeRecords *)&gLoadedSaveGame;
    struct TimeRecords *records;
    u32 record;

#ifdef MATCHING
    asm("" : "=r"(save) : "0"(save));
#endif
    records = &save->timeRecords;

    part->box.unkE = 1;
    digits[0] = i + 0x21;
    part->box.qUnkA = 44;
    part->box.unkC = i * 16 + 92;
    sub_805321C(digits, &part->box);

    part->box.unkE = 7;
    part->box.qUnkA = 84;
    part->box.unkC = i * 16 + 92;
    record = records->table[character][part->level][i];
    if (record >= MAX_COURSE_TIME) {
      digits[6] = 0x29;
      digits[5] = 0x29;
      digits[3] = 0x29;
      digits[2] = 0x25;
      digits[0] = 0x29;
    } else {
      s32 seconds = Div(record, 60);
      s32 minutes = Div(seconds, 60);
      s32 frames;

      seconds = seconds - gUnknown_08657FE0[minutes];
      frames = (record - gUnknown_08657FE0[seconds] - gUnknown_0865805A[minutes]) * 2;
      digits[6] = gUnknown_08657EF0[frames + 1];
      digits[5] = gUnknown_08657EF0[frames + 0];
      digits[3] = gUnknown_08657F68[seconds * 2 + 1];
      digits[2] = gUnknown_08657F68[seconds * 2 + 0];
      digits[0] = gUnknown_08657F68[minutes * 2 + 1];
    }
    digits[1] = 0x2A;
    digits[4] = 0x2A;
    sub_805321C(digits, &part->box);
  }
}

/** TaskDestructor_TimeAttackRecord, 0x080617F8: nothing to free. */
void TaskDestructor_TimeAttackRecord(struct Task *t) { (void)t; }

/** Task_TimeAttackRecordName, 0x080617FC: the character's name. */
void Task_TimeAttackRecordName(void) {
  struct TimeAttackRecordPart *part = TASK_DATA(gCurTask);
  struct Sprite *s = &part->s;
  s32 i;

  if (part->wait < 2) {
    i = part->character;
  } else {
    i = part->before;
  }

  s->graphics.anim = sRecordNames[i][0];
  s->variant = sRecordNames[i][1];
  s->prevVariant = -1;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}
