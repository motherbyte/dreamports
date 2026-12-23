// Time Attack's result at an act's end: the time goes into the act's records where it beats one, a song says whether
// it was the best, and the time, its words and the character's picture come in.
#include "core.h"
#include "save.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "ui.h"
#include "ui_draw.h"

int Div(int num, int denom);
bool32 RegisterTimeRecord(u32 newRecord);
void Task_8069E50(void);
void TaskDestructor_806A124(struct Task *t);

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

extern const struct UiGraphics gUiGraphics[];

// as the stage's clock reads a time (stage_hud.c): how many seconds a count of minutes is, and how many frames a count
// of seconds is, each as 60 times the count; how many frames a count of minutes is; and the two digits of each count
// of hundredths and of seconds
extern const s16 gUnknown_08657FE0[];
extern const u16 gUnknown_0865805A[];
extern const u8 gUnknown_08657EF0[];
extern const u8 gUnknown_08657F68[];

// the music manager left alone while the result's song plays
#define MUSIC_MANAGER_OFF 0xFF
// the songs for a time that beat the act's best, and for any other
#define MUS_TIME_ATTACK_BEST 0x131
#define MUS_TIME_ATTACK_CLEAR 0x132
// the result's pictures and the time that shows as all nines, 10:00 and on
#define ANIM_TIME_ATTACK_RESULT 882
#define TIME_SHOWN_MAX 36000
// the tiles of a picture of 80 of them
#define TILE_SIZE_4BPP 32

/** The time's result's task: the character's picture and the words beside it, the three lines of words, the fade, the
 *  time's digits, how long it has run, whether the time beat the act's best, the words' video memory, and whether the
 *  best's song plays. */
struct TimeAttackResult {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct Sprite s2;
  /* 0x60 */ struct GameOverB strc60;
  /* 0x78 */ struct GameOverB strc78;
  /* 0x90 */ struct GameOverB strc90;
  /* 0xA8 */ struct StrcUi_805423C fade;
  /* 0xB4 */ u8 digits[8];
  /* 0xBC */ u32 unkBC;
  /* 0xC0 */ s32 unkC0;
  /* 0xC4 */ u32 best;
  /* 0xC8 */ u8 *vram;
  /* 0xCC */ u8 bestSong;
};

void sub_8069994(u8 *vram);
void sub_806A02C(u32 record, struct Task *t);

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
#define TIME_RECORD(character, level, i) (((struct SaveTimeRecords *)&gLoadedSaveGame)->timeRecords.table[character][level][i])

/** RegisterTimeRecord, 0x08012E58: the act's time put among the character's three records of the act where it beats
 *  one, the slower ones each moved one down and the last gone. Says whether it was the best. */
bool32 RegisterTimeRecord(u32 newRecord) {
  bool32 isFirstPlace = FALSE;
  u32 i, i2;

  for (i = 0; i < TIME_RECORDS_PER_COURSE; i++) {
#ifdef MATCHING
    // the register the original's compiler gave it
    register u32 record asm("r1");
#else
    u32 record;
#endif
    u32 moved;
    record = TIME_RECORD(gSelectedCharacter, gCurrentLevel, i);

    if (newRecord < record) {
      moved = record;
      TIME_RECORD(gSelectedCharacter, gCurrentLevel, i) = newRecord;

      // each slower record swapped one down, the pair swapped as three exclusive ors
      i2 = i;
      while (++i2 < TIME_RECORDS_PER_COURSE) {
        TIME_RECORD(gSelectedCharacter, gCurrentLevel, i2) ^= moved;
        moved ^= TIME_RECORD(gSelectedCharacter, gCurrentLevel, i2);
        TIME_RECORD(gSelectedCharacter, gCurrentLevel, i2) = moved ^ TIME_RECORD(gSelectedCharacter, gCurrentLevel, i2);
      }

      if (i == 0) {
        isFirstPlace = TRUE;
      }
      break;
    }
  }

  return isFirstPlace;
}

/** sub_8069994, 0x08069960: the result's tiles and colours, each set from the menus' graphics: its words' at `vram`,
 *  the digits', the act's name's, the first act's or the boss act's half of them, and the character's. */
void sub_8069994(u8 *vram) {
  struct Strc_80528AC gfx;

  UiGfxStackInit();

  gfx.uiGfxID = 32;
  gfx.unk2B = 15;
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

  gfx.uiGfxID = 16;
  gfx.unk2B = 16;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x200;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 12;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x1000;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  // a boss act's name is the second half of the set's tiles
  gfx.uiGfxID = 34;
  gfx.unk2B = 2;
  if (gCurrentLevel & 1) {
    gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 80 * TILE_SIZE_4BPP;
  } else {
    gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  }
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 11;
  gfx.tilesSize = 0xA00;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x1800;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  // the character's, one set each
  gfx.uiGfxID = 11 + gSelectedCharacter;
  gfx.unk2B = 2;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x600;
  gfx.paletteSize = 0xC;
  gfx.unk28 = 11;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x1200;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);
}

/** CreateTimeAttackResult, 0x08069C60: Time Attack's result for the act's time: the tiles loaded, the time put in the
 *  act's records, the best's song or the other one, and the task that shows it with its two pictures, its three lines
 *  of words and its fade, with the time's digits. */
void CreateTimeAttackResult(u32 courseTime) {
  struct Task *t;
  struct Sprite *s;
  struct Sprite *s2;
  struct StrcUi_805423C *fade;
  struct GameOverB *box;
  u8 *vram;
  s32 best;
  struct TimeAttackResult *result;

  sub_80535FC();
  vram = VramMalloc(44);
  sub_8069994(vram);
  t = TaskCreate(CODE(Task_8069E50), sizeof(struct TimeAttackResult), 0x2000, 0, CODE(TaskDestructor_806A124));
  result = TASK_DATA(t);
  fade = &result->fade;
  best = RegisterTimeRecord(courseTime);
  result->best = best;
  if (best != 0) {
    m4aSongNumStart(MUS_TIME_ATTACK_BEST);
    result->bestSong = 1;
  } else {
    m4aSongNumStart(MUS_TIME_ATTACK_CLEAR);
    result->bestSong = 0;
  }
  gUnknown_03005040[0] = MUSIC_MANAGER_OFF;
  result->unkBC = 0;
  result->unkC0 = 0;
  result->vram = vram;

  s = &result->s;
  s->graphics.dest = VramMalloc(24);
  s->graphics.anim = ANIM_TIME_ATTACK_RESULT;
  s->variant = 4;
  s->x = 120;
  s->y = 120;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = 0;
  s->frameFlags = 0;
  UpdateSpriteAnimation(s);

  s2 = &result->s2;
  s2->graphics.dest = VramMalloc(8);
  s2->graphics.anim = ANIM_TIME_ATTACK_RESULT;
  s2->variant = 3;
  s2->x = 40;
  s2->y = 88;
  s2->graphics.size = 0;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant = -1;
  s2->animSpeed = 0x10;
  s2->palId = 0;
  s2->hitboxes[0].index = -1;
  s2->oamFlags = 0x480;
  s2->frameFlags = 0x2000;
  UpdateSpriteAnimation(s2);

  box = &result->strc60;
  box->qUnkA = 0xF0;
  box->unkC = 0x8C;
  box->unkE = 8;
  box->unk10 = 0x10;
  box->unk12 = 0xC;
  box->unk16 = 1;
  box->unk8 = 0x18;
  box = &result->strc78;
  box->qUnkA = 0xF0;
  box->unkC = 0x8C;
  box->unkE = 9;
  box->unk10 = 2;
  box->unk12 = 0xB;
  box->unk16 = 1;
  box->unk8 = 0;
  box = &result->strc90;
  box->qUnkA = 0x50;
  box->unkC = 0x50;
  box->unkE = 7;
  box->unk10 = 0xF;
  box->unk12 = 6;
  box->unk16 = 1;
  box->unk8 = 0;

  fade->unk0 = 0;
  fade->unk2 = 1;
  fade->unk4 = 1;
  fade->unk6 = 0;
  fade->unk8 = 0x100;
  fade->unkA = 0x10;
  sub_806A02C(courseTime, t);
}

/** sub_806A02C, 0x08069FF8: the time's digits in the result's task, minutes, seconds and hundredths, as the stage's
 *  clock draws them, or all nines from 10:00 on, with the two marks between them. */
void sub_806A02C(u32 record, struct Task *t) {
  s32 minutes;
  s32 frames;
  struct TimeAttackResult *result = TASK_DATA(t);

  if (record >= TIME_SHOWN_MAX) {
    result->digits[6] = 0x29;
    result->digits[5] = 0x29;
    result->digits[3] = 0x29;
    result->digits[2] = 0x25;
    result->digits[0] = 0x29;
  } else {
#ifdef MATCHING
    // the registers the original's compiler gave them
    register const u8 *tens asm("r1");
    register const s16 *secondsIn asm("r2");
    register s32 seconds asm("r5");
#else
    const u8 *tens;
    const s16 *secondsIn;
    s32 seconds;
#endif

    seconds = Div(record, 60);
    minutes = Div(seconds, 60);
    seconds = (seconds - gUnknown_08657FE0[minutes]) * 2;
    secondsIn = &gUnknown_08657FE0[seconds >> 1];
    frames = (record - *secondsIn - gUnknown_0865805A[minutes]) * 2;

    result->digits[6] = gUnknown_08657EF0[frames + 1];
    result->digits[5] = gUnknown_08657EF0[frames + 0];
    result->digits[3] = gUnknown_08657F68[seconds + 1];
    tens = &gUnknown_08657F68[seconds + 0];
    result->digits[2] = *tens;
    result->digits[0] = gUnknown_08657F68[minutes * 2 + 1];
  }

  result->digits[1] = 0x2A;
  result->digits[4] = 0x2A;
}
