// Time Attack's result at an act's end: the time goes into the act's records where it beats one, a song says whether
// it was the best, and the time, its words and the character's picture come in.
#include "core.h"
#include "save.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "time_memcpy.h"
#include "ui.h"
#include "ui_draw.h"

#ifdef MATCHING
void *memcpy(void *, const void *, unsigned int);
#else
void *memcpy(void *dest, const void *src, unsigned long n);
#endif

int Div(int num, int denom);
int Mod(int num, int denom);
void VramFree(void *addr);
void GoToNextLevel(void);
void UiDrawTextFade(const char *text, struct GameOverB *box);
bool32 RegisterTimeRecord(u32 newRecord);
void Task_8069E50(void);
void sub_8069EE4(u32 fading);
void sub_8069FDC(void);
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
// how many frames the result stays, after the best's song and after the other, and how many before the end its fade
// out starts
#define RESULT_FRAMES_BEST 600
#define RESULT_FRAMES 330
#define RESULT_FADE_FRAMES 60

// the letters of the band under the result's words, three rounds of its eight pictures, and the band's eight blanks
#define BAND_LETTERS_SIZE 25
extern const u8 gUnknown_08684558[BAND_LETTERS_SIZE];
extern const char gUnknown_08684574[];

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

/** Task_8069E50, 0x08069E1C: the result up, longer when its song is the best's: it fades out over its last second, and
 *  then the game goes on to what comes after the act. */
void Task_8069E50(void) {
  u32 frame;
  u32 end;
  u32 fadeFrom;
  bool32 fading = FALSE;
  struct TimeAttackResult *result = TASK_DATA(gCurTask);
  struct StrcUi_805423C *fade = &result->fade;

  frame = result->unkBC;
  frame++;
  result->unkBC = frame;

  TIME(0x08069E1C, 0x08069E3E, result->bestSong != 0 ? 0x08069E41u : 0x08069E5Du, IW, IW, IW, IW, IW);
  if (result->bestSong != 0) {
    end = RESULT_FRAMES_BEST;
    fadeFrom = RESULT_FRAMES_BEST - RESULT_FADE_FRAMES;
    TIME(0x08069E40, 0x08069E48, 0x08069E65u);
  } else {
    end = RESULT_FRAMES;
    fadeFrom = RESULT_FRAMES - RESULT_FADE_FRAMES;
    TIME(0x08069E5C, 0x08069E62, 0x08069E65u);
  }

  TIME(0x08069E64, 0x08069E66, frame > end ? 0x08069E69u : 0x08069E95u);
  if (frame > end) {
    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
    TIME(0x08069E68, 0x08069E7E, 0x08001621u, IW, IW, IW, IW, IW);
    TaskDestroy(gCurTask);
    TIME(0x08069E80, 0x08069E82, 0x0803D6F1u);
    GoToNextLevel();
    TIME(0x08069E84, 0x08069E84, 0x08069EABu);
    TIME(0x08069EAA, 0x08069EAE, BACK);
    return;
  }

  TIME(0x08069E94, 0x08069E96, frame > fadeFrom ? 0x08069E99u : 0x08069EA1u);
  if (frame > fadeFrom) {
    TIME(0x08069E98, 0x08069E9C, 0x08054209u);
    sub_805423C(fade);
    fading = TRUE;
    TIME(0x08069E9E, 0x08069E9E, 0x08069EA1u);
  }

  TIME(0x08069EA0, 0x08069EA2, 0x08069FA9u);
  sub_8069FDC();
  TIME(0x08069EA4, 0x08069EA8, 0x08069EB1u);
  sub_8069EE4(fading);
  TIME(0x08069EAA, 0x08069EAE, BACK);
}

// (for the console's time: a remainder by the BIOS's stub at 0x080997E8, its swi and its way back)
#ifdef MATCHING
#define MOD_TIME(num, denom)
#else
#define MOD_TIME(num, denom)                                                                                      \
  do {                                                                                                            \
    if (gba_clock_swi(0x080997E8, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997EA, 0x080997EC, BACK); \
  } while (0)
#endif

/** sub_8069EE4, 0x08069EB0: the result drawn, see-through while it fades: from its second second the time with its
 *  words, and the words for a best time, then the band and the letters that slide along it. */
void sub_8069EE4(u32 fading) {
  struct GameOverB *box;
  s16 y;
  struct TimeAttackResult *result;
  u8 letters[BAND_LETTERS_SIZE];

  TIME(0x08069EB0, 0x08069EBE, 0x0809B2C5u);
  memcpy(letters, gUnknown_08684558, sizeof(letters));
  TIME_MEMCPY(IW, ROM, sizeof(letters));
  result = TASK_DATA(gCurTask);

  TIME(0x08069EC0, 0x08069ED4, result->unkBC > 60 ? 0x08069ED7u : 0x08069F27u, IW, IW, IW);
  if (result->unkBC > 60) {
    TIME(0x08069ED6, 0x08069EDE, result->best != 0 ? 0x08069EE1u : 0x08069EE7u, IW);
    if (result->best != 0) {
      TIME(0x08069EE0, 0x08069EE4, 0x08004159u);
      DisplaySprite(&result->s);
    }
    TIME(0x08069EE6, 0x08069EEC, 0x08004159u);
    DisplaySprite(&result->s2);
    box = &result->strc90;
    TIME(0x08069EEE, 0x08069EF4, fading ? 0x08069EF7u : 0x08069F1Du);
    if (fading) {
      TIME(0x08069EF6, 0x08069EFE, 0x08052F45u);
      sub_8052F78((const char *)result->digits, box);
      TIME(0x08069F00, 0x08069F00, 0x08069F27u);
    } else {
      TIME(0x08069F1C, 0x08069F24, 0x08053099u);
      UiDrawTextFade((const char *)result->digits, box);
    }
  }

  box = &result->strc60;
  y = (u16)box->unkC;
  TIME(0x08069F26, 0x08069F2E, fading ? 0x08069F31u : 0x08069F45u, IW);
  if (fading) {
    TIME(0x08069F30, 0x08069F36, 0x08052F45u);
    sub_8052F78(gUnknown_08684574, box);
    TIME(0x08069F38, 0x08069F38, 0x08069F4Du);
  } else {
    TIME(0x08069F44, 0x08069F4A, 0x08053099u);
    UiDrawTextFade(gUnknown_08684574, box);
  }

  // the letters start again a picture further on each time one has gone off the left
  box = &result->strc78;
  box->unkC = y + 2;
  box->qUnkA -= 2;
  TIME(0x08069F4C, 0x08069F6C, box->qUnkA < -31 ? 0x08069F6Fu : 0x08069F81u, IW, IW, IW);
  if (box->qUnkA < -31) {
    box->qUnkA += 32;
    TIME(0x08069F6E, 0x08069F7C, 0x080997E9u, IW, IW);
    MOD_TIME(result->unkC0 + 1, 8);
    result->unkC0 = Mod(result->unkC0 + 1, 8);
    TIME(0x08069F7E, 0x08069F7E, 0x08069F81u, IW);
  }
  TIME(0x08069F80, 0x08069F82, fading ? 0x08069F85u : 0x08069F95u);
  if (fading) {
    TIME(0x08069F84, 0x08069F8C, 0x08052F45u, IW);
    sub_8052F78((const char *)&letters[result->unkC0], box);
    TIME(0x08069F8E, 0x08069F8E, 0x08069F9Fu);
    TIME(0x08069F9E, 0x08069FA4, BACK);
    return;
  }

  TIME(0x08069F94, 0x08069F9C, 0x08053099u, IW);
  UiDrawTextFade((const char *)&letters[result->unkC0], box);
  TIME(0x08069F9E, 0x08069FA4, BACK);
}

/** sub_8069FDC, 0x08069FA8: the band coming in from the right, then going up to the top. */
void sub_8069FDC(void) {
  struct TimeAttackResult *result = TASK_DATA(gCurTask);
  struct GameOverB *box = &result->strc60;

  TIME(0x08069FA8, 0x08069FBE, result->unkBC > 30 && result->unkBC < 40 ? 0x08069FC1u : 0x08069FDDu, IW, IW, IW);
  if (result->unkBC > 30 && result->unkBC < 40) {
    box->unkC -= 12;
    TIME(0x08069FC0, 0x08069FCC, box->unkC <= 19 ? 0x08069FCFu : 0x08069FF5u, IW, IW);
    if (box->unkC <= 19) {
      box->unkC = 20;
      TIME(0x08069FCE, 0x08069FD2, 0x08069FF5u, IW);
    }
  } else {
    TIME(0x08069FDC, 0x08069FDE, result->unkBC < 21 ? 0x08069FE1u : 0x08069FF5u);
    if (result->unkBC < 21) {
      TIME(0x08069FE0, 0x08069FE2, result->unkBC > 10 ? 0x08069FE5u : 0x08069FF5u);
      if (result->unkBC > 10) {
        box->qUnkA -= 24;
        TIME(0x08069FE4, 0x08069FEE, box->qUnkA < 0 ? 0x08069FF1u : 0x08069FF5u, IW, IW);
        if (box->qUnkA < 0) {
          box->qUnkA = 0;
          TIME(0x08069FF0, 0x08069FF2, 0x08069FF5u, IW);
        }
      }
    }
  }
  TIME(0x08069FF4, 0x08069FF4, BACK);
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

/** TaskDestructor_806A124, 0x0806A0F0: the result's pictures and its words' tiles freed. */
void TaskDestructor_806A124(struct Task *t) {
  struct TimeAttackResult *result = TASK_DATA(t);

  TIME(0x0806A0F0, 0x0806A0FE, 0x08006C35u, IW, IW);
  VramFree(result->s.graphics.dest);
  TIME(0x0806A100, 0x0806A104, 0x08006C35u, IW);
  VramFree(result->s2.graphics.dest);
  TIME(0x0806A106, 0x0806A10E, 0x08006C35u, IW);
  VramFree(result->vram);
  TIME(0x0806A110, 0x0806A114, BACK);
}
