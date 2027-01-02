// The results at the end of an act: a white band slides in with the words of the character getting through the act
// scrolling on it, the ring and time bonuses grow in letter by letter and count down into the score, and the screen
// then fades out to the next act.
#include "core.h"
#include "save.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "ui.h"
#include "ui_draw.h"
#include "time.h"
#include "extra_hooks.h"

#ifdef MATCHING
void *memcpy(void *, const void *, unsigned int);
#else
void *memcpy(void *dest, const void *src, unsigned long n);
#endif

int Div(int num, int denom);
int Mod(int num, int denom);
void VramFree(void *addr);
void UiDrawTextFade(const char *text, struct GameOverB *box);
void SetAffineParams(u16 angle, s16 scaleX, s16 scaleY, u16 set);
void CreateTimeAttackResult(u32 courseTime);
void GoToNextLevel(void);
void CreateCongratulationsAnimation(void);

extern s8 gMultiplayerCurrentLevel;
// the clock as it was at the last checkpoint passed
#define gCheckpointTime gUnknown_03004FE4
// the Chaos Emeralds the save has, a bit each, and all seven: the USA copy reads them at 0x1C, the byte save.h names
// after the decompilation's European save, where they are a byte later
#define SAVE_CHAOS_EMERALDS (gLoadedSaveGame.btnConfig)
#define ALL_ZONE_CHAOS_EMERALDS 0x7F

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

// the ring bonus's and the time bonus's names, the band's tiles and the words that scroll on it, 8 letters of them
// on screen at a time
extern const u8 gUnknown_08681300[11];
extern const u8 gUnknown_0868130B[11];
extern const u8 gUnknown_08681318[12];
extern const u8 gUnknown_08681324[0x19];

/** One of the results' four lines: where and how it's drawn, the bonus it shows, how long the results have run, how
 *  far its words have scrolled, its letters, and how long the bonuses take to count down. */
struct ResultsLine {
  /* 0x00 */ struct GameOverB box;
  /* 0x18 */ s32 bonus;
  /* 0x1C */ u16 frames;
  /* 0x1E */ u16 scroll;
  /* 0x20 */ u8 text[16];
  /* 0x30 */ s32 countLength;
};

/** The video memory the results' words and digits are put in. */
struct ResultsVram {
  /* 0x00 */ void *words;
  /* 0x04 */ void *digits;
};

/** The results' own task: its fade, its four lines, its video memory, how long it has run and how long the bonuses
 *  take to count down, the bonuses left to count, how long it waits at the end, and whether the act was the last
 *  before the Moon opens. */
struct StageResults {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Task *ringLine;
  /* 0x10 */ struct Task *gotThrough;
  /* 0x14 */ struct Task *band;
  /* 0x18 */ struct Task *timeLine;
  /* 0x1C */ struct ResultsVram vram;
  /* 0x24 */ s16 frames;
  /* 0x28 */ s32 countLength;
  /* 0x2C */ s32 ringBonus;
  /* 0x30 */ s32 timeBonus;
  /* 0x34 */ u16 wait;
  /* 0x36 */ u8 finalStage;
};

void sub_8056FE4(struct ResultsVram *vram);
void Task_8057888(void);
void Task_8057B74(void);
void Task_8057C3C(void);
void Task_8057D30(void);
void Task_805803C(void);
void TaskDestructor_8058344(struct Task *t);

/** A time of the clock, in frames. */
#define CLOCK(minutes, seconds) (((minutes) * 60 + (seconds)) * 60)

// the levels the results go another way in: Egg Rocket, the X zone and the Moon
#define LEVEL_EGG_ROCKET 10
#define LEVEL_X_ZONE 12
#define LEVEL_MOON 13
#define IS_FINAL_STAGE(level) ((level) == LEVEL_X_ZONE)
#define IS_EXTRA_STAGE(level) ((level) == LEVEL_MOON)
#define IS_FINAL_OR_EXTRA_STAGE(level) (IS_FINAL_STAGE(level) || IS_EXTRA_STAGE(level))
// a zone's boss act
#define IS_BOSS_ACT(level) ((level) & 1)
#define CHARACTER_SONIC 0
// the results' songs, the counter's tick, and its end
#define MUS_ACT_CLEAR 33
#define MUS_BOSS_CLEAR 34
#define MUS_FINAL_CLEAR 35
#define MUS_EXTRA_CLEAR 36
#define SE_STAGE_RESULT_COUNTER 140
#define SE_STAGE_RESULT_COUNTER_DONE 141
// the pause menu shut while the results run
#define STAGE_FLAG_DISABLE_PAUSE_MENU 0x20
// the camera's background stopped, in Egg Rocket
#define CAMERA_STOP_BACKGROUND 0x2000
// the music manager switched off
#define MUSIC_MANAGER_OFF 0xFF
#define MOVESTATE_IGNORE_INPUT 0x200000
#define MOVESTATE_IA_OVERRIDE 0x400000
#define MOVESTATE_800000 0x800000
// a life for each 50000 points
#define SCORE_PER_LIFE 50000
// what the bonuses count down by each frame
#define COUNT_STEP 100
// how long the results last past the count's length, and how long they wait at the end, after an act or before the
// ending
#define RESULTS_TAIL 285
#define WAIT_NEXT_ACT 45
#define WAIT_ENDING 135
// when the count starts, when the turn and stretch values stop being set, and when the lines slide out, after the
// count's length
#define COUNT_START 181
#define GROW_FRAMES 135
#define SLIDE_OUT 230
// the twelve sets of the console's turn and stretch values the bonuses' letters grow through
#define GROW_FIRST_SET 20
#define GROW_SETS 12
// the letter that stands for nothing, in place of a bonus's leading zeros
#define DIGIT_BLANK 0x2B
#define DIGIT_ZERO 0x20
// a bonus's 16 places: its name's 11, then 5 digits, of which the first 4 may be blank
#define TEXT_NAME 11
#define TEXT_LENGTH 16

/** `points` added to the score, with a life for each 50000 passed, in the single-player game. */
#define ADD_SCORE(points)                                                                    \
  {                                                                                          \
    s32 before = gUnknown_03005030;                                                          \
    gUnknown_03005030 += (points);                                                           \
    if (Div(gUnknown_03005030, SCORE_PER_LIFE) != Div(before, SCORE_PER_LIFE) && gGameMode == 0) { \
      gUnknown_03005024++;                                                                   \
    }                                                                                        \
  }

/** A picture of the UI's put in video memory at `dest`: `size` bytes of its tiles from `offset`, its palette's
 *  `paletteSize` bytes in palette `palette`, kept in slot `slot`. */
#define LOAD_UI_GFX(gfx, id, slot, offset, size, paletteSize, palette, dest)  \
  {                                                                            \
    (gfx).uiGfxID = (id);                                                      \
    (gfx).unk2B = (slot);                                                      \
    (gfx).tiles = gUiGraphics[(gfx).uiGfxID].tiles + (offset);                 \
    (gfx).palette = gUiGraphics[(gfx).uiGfxID].palette;                        \
    (gfx).tilesSize = (size);                                                  \
    (gfx).paletteSize = (paletteSize);                                         \
    (gfx).unk28 = (palette);                                                   \
    (gfx).vramC = (dest);                                                      \
    (gfx).unk2A = 13;                                                          \
    (gfx).unk0.unk4 = gUiGraphics[(gfx).uiGfxID].unk8;                         \
    (gfx).unk0.unk8 = gUiGraphics[(gfx).uiGfxID].unkC;                         \
    (gfx).unk0.unk9 = gUiGraphics[(gfx).uiGfxID].unk10;                        \
    (gfx).unk0.unkA = gUiGraphics[(gfx).uiGfxID].unk14;                        \
    (gfx).unk0.unkB = gUiGraphics[(gfx).uiGfxID].unk18;                        \
    sub_80528AC(&(gfx));                                                       \
  }

// the UI's pictures the results use: the band, the words of getting through, each character's name, and the letters
// and digits
#define UIGFX_STGRESULT_HEADLINE_BACK 16
#define UIGFX_34 34
#define UIGFX_STGRESULT_SONIC 11
#define UIGFX_ASCII_CHARS 0
#define TILE_SIZE_4BPP 32

/** 0x08056FB0, sub_8056FE4: the results' pictures put in video memory: the band, the act's words, the character's
 *  name, and the letters and digits of the bonuses. */
void sub_8056FE4(struct ResultsVram *vram) {
  struct Strc_80528AC gfx;

  gfx.uiGfxID = UIGFX_STGRESULT_HEADLINE_BACK;
  gfx.unk2B = 8;
  gfx.tiles = gUiGraphics[UIGFX_STGRESULT_HEADLINE_BACK].tiles;
  gfx.palette = gUiGraphics[UIGFX_STGRESULT_HEADLINE_BACK].palette;
  gfx.tilesSize = (8 * 2) * TILE_SIZE_4BPP;
  gfx.paletteSize = 32;
  gfx.unk28 = 6;
  gfx.vramC = (u8 *)0x06011000;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[UIGFX_STGRESULT_HEADLINE_BACK].unk8;
  gfx.unk0.unk8 = gUiGraphics[UIGFX_STGRESULT_HEADLINE_BACK].unkC;
  gfx.unk0.unk9 = gUiGraphics[UIGFX_STGRESULT_HEADLINE_BACK].unk10;
  gfx.unk0.unkA = gUiGraphics[UIGFX_STGRESULT_HEADLINE_BACK].unk14;
  gfx.unk0.unkB = gUiGraphics[UIGFX_STGRESULT_HEADLINE_BACK].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = UIGFX_34;
  gfx.unk2B = 2;

  // the Moon's words, the X zone's, a boss act's, or an act's
  if (gCurrentLevel == LEVEL_MOON) {
    gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 0x1E00;
  } else if (gCurrentLevel == LEVEL_X_ZONE) {
    gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 0x1400;
  } else if (IS_BOSS_ACT(gCurrentLevel)) {
    gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 0xA00;
  } else {
    gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  }

  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.paletteSize = 32;
  gfx.unk28 = 12;
  gfx.tilesSize = 0xA00;
  gfx.vramC = (u8 *)vram->words + 0x600;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = gSelectedCharacter + UIGFX_STGRESULT_SONIC;
  gfx.unk2B = 2;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = (8 * 6) * TILE_SIZE_4BPP;
  gfx.paletteSize = 12;
  gfx.unk28 = 12;
  gfx.vramC = vram->words;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = UIGFX_ASCII_CHARS;
  gfx.unk2B = 4;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 0x9C0;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 2 * TILE_SIZE_4BPP;
  gfx.paletteSize = 32;
  gfx.unk28 = 6;
  gfx.vramC = (u8 *)vram->digits + 0x240;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 0xB40;
  gfx.vramC = (u8 *)vram->digits + 0x100;
  gfx.tilesSize = 6 * TILE_SIZE_4BPP;
  sub_80528AC(&gfx);

  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 0x880;
  gfx.vramC = (u8 *)vram->digits + 0x1C0;
  gfx.tilesSize = 2 * TILE_SIZE_4BPP;
  sub_80528AC(&gfx);

  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 0x940;
  gfx.vramC = (u8 *)vram->digits + 0x200;
  sub_80528AC(&gfx);

  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 0xA40;
  gfx.vramC = (u8 *)vram->digits + 0x280;
  sub_80528AC(&gfx);

  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 0x1240;
  gfx.vramC = (u8 *)vram->digits + 0x2C0;
  sub_80528AC(&gfx);

  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles + 0xC80;
  gfx.vramC = (u8 *)vram->digits + 0;
  gfx.tilesSize = 8 * TILE_SIZE_4BPP;
  sub_80528AC(&gfx);
}

/** A bonus written into `line`'s last 5 places as digits, its leading zeros but the last blank, after its name. */
#define WRITE_BONUS(line, bonus, name, i, tenth)                    \
  {                                                                 \
    for (i = TEXT_LENGTH - 1; i >= 0; i--) {                        \
      tenth = Div(bonus, 10);                                       \
      (line)->text[i] = (bonus - tenth * 10) + DIGIT_ZERO;          \
      bonus = tenth;                                                \
    }                                                               \
                                                                    \
    for (i = TEXT_NAME; i < TEXT_LENGTH - 1; i++) {                 \
      if ((line)->text[i] == DIGIT_ZERO) {                          \
        (line)->text[i] = DIGIT_BLANK;                              \
      } else {                                                      \
        break;                                                      \
      }                                                             \
    }                                                               \
                                                                    \
    for (i = 0; i < TEXT_NAME; i++) {                               \
      (line)->text[i] = (name)[i];                                  \
    }                                                               \
  }

/** CreateStageResults, 0x080573A0: the act's results started, for its rings and its time: the rings go into the
 *  save's score, the act counts as cleared, the song plays, and the band, its words and the two bonuses' lines are
 *  set up. Gives back how long the results last. In Time Attack the time's result shows instead. */
u32 CreateStageResults(u32 ringCount, u32 courseTime) {
  struct ResultsLine *line;
  struct StageResults *results;
  struct Task *band;
  struct Task *gotThrough;
  struct Task *ringLine;
  struct Task *timeLine;
  struct Task *t;
  s32 countLength;
  u32 timeBonusStart;
  u32 ringBonusStart;
  s32 finalStage;
  u16 unlocked;
  s32 next;
  s32 tenth;
  u32 timeBonus;
  u32 ringBonus;
  s16 i;
  s16 rings = ringCount;
  bool32 isFinalStage;

  ringBonus = 100 * ringCount;
  gLoadedSaveGame.score += rings;
  gStageFlags |= STAGE_FLAG_DISABLE_PAUSE_MENU;
  if (gCurrentLevel == LEVEL_EGG_ROCKET) {
    gStageCamera.unk26 |= CAMERA_STOP_BACKGROUND;
  }
  if (gGameMode == 1) {
    CreateTimeAttackResult(courseTime);
    return 0;
  }
#ifndef MATCHING
  {
    extern void sa_ach_act_cleared(u32 raw_course_time);
    sa_ach_act_cleared(gUnknown_03005034);
  }
#endif

  // Sonic, with every emerald, every act of the other characters cleared, and past the X zone
  isFinalStage = FALSE;
  if (gSelectedCharacter == CHARACTER_SONIC && gCurrentLevel >= LEVEL_X_ZONE
      && SAVE_CHAOS_EMERALDS == ALL_ZONE_CHAOS_EMERALDS && gLoadedSaveGame.unlockedLevels[0] > 12
      && gLoadedSaveGame.unlockedLevels[1] > 12 && gLoadedSaveGame.unlockedLevels[2] > 12
      && gLoadedSaveGame.unlockedLevels[3] > 12
      && (gLoadedSaveGame.unlockedLevels[0] != 15 || gMultiplayerCurrentLevel != LEVEL_X_ZONE)) {
    isFinalStage = TRUE;
  }

  finalStage = isFinalStage;
  if (isFinalStage == FALSE) {
    unlocked = gLoadedSaveGame.unlockedLevels[gStagePlayer.character];
    next = gCurrentLevel + 1;

    if (next < unlocked) {
      next = unlocked;
    }
    gLoadedSaveGame.unlockedLevels[gStagePlayer.character] = next;
  }

  // Egg Rocket's time goes by the checkpoints' clock past 3:00
  if (gCurrentLevel == LEVEL_EGG_ROCKET) {
    if (gCheckpointTime <= CLOCK(3, 0)) {
      courseTime = 1;
    } else {
      courseTime = gCheckpointTime - CLOCK(3, 0);
    }
  }
  if (gCurrentLevel == LEVEL_MOON) {
    m4aSongNumStart(MUS_EXTRA_CLEAR);
  } else if (gCurrentLevel == LEVEL_X_ZONE) {
    m4aSongNumStart(MUS_FINAL_CLEAR);
  } else if (IS_BOSS_ACT(gCurrentLevel)) {
    m4aSongNumStart(MUS_BOSS_CLEAR);
  } else {
    m4aSongNumStart(MUS_ACT_CLEAR);
  }

  gUnknown_03005040[0] = MUSIC_MANAGER_OFF;

  if (courseTime >= CLOCK(6, 0)) {
    timeBonus = 0;
  } else if (courseTime >= CLOCK(5, 0)) {
    timeBonus = 500;
  } else if (courseTime >= CLOCK(4, 0)) {
    timeBonus = 1000;
  } else if (courseTime >= CLOCK(3, 0)) {
    timeBonus = 2000;
  } else if (courseTime >= CLOCK(2, 0)) {
    timeBonus = 3000;
  } else if (courseTime >= CLOCK(1, 30)) {
    timeBonus = 4000;
  } else if (courseTime >= CLOCK(1, 0)) {
    timeBonus = 5000;
  } else if (courseTime >= CLOCK(0, 50)) {
    timeBonus = 10000;
  } else if (courseTime >= CLOCK(0, 30)) {
    timeBonus = 50000;
  } else {
    timeBonus = 80000;
  }

  if (ringBonus > timeBonus) {
    countLength = Div(ringBonus, COUNT_STEP) + 75;
  } else {
    countLength = Div(timeBonus, COUNT_STEP) + 75;
  }

  ringBonusStart = ringBonus;
  timeBonusStart = timeBonus;
  UiGfxStackInit();

  band = TaskCreate(CODE(Task_8057B74), sizeof(struct ResultsLine), 0x2120, 0, NULL);
  line = TASK_DATA(band);
  line->frames = 0;
  line->countLength = countLength;
  line->scroll = 0;
  line->box.qUnkA = 240;
  line->box.unkC = 126;
  line->box.unkE = 8;
  line->box.unk10 = 8;
  line->box.unk12 = 6;
  line->box.unk16 = 1;
  line->box.unk8 = 10;

  gotThrough = TaskCreate(CODE(Task_8057C3C), sizeof(struct ResultsLine), 0x2120, 0, NULL);
  line = TASK_DATA(gotThrough);
  line->frames = 0;
  line->countLength = countLength;
  line->scroll = 0;
  line->box.qUnkA = 256;
  line->box.unkC = 128;
  line->box.unkE = 9;
  line->box.unk10 = 2;
  line->box.unk12 = 12;
  line->box.unk16 = 1;
  line->box.unk8 = 0;

  ringLine = TaskCreate(CODE(Task_8057D30), sizeof(struct ResultsLine), 0x2120, 0, NULL);
  line = TASK_DATA(ringLine);
  line->bonus = ringBonus;
  line->frames = 0;
  line->countLength = countLength;
  line->scroll = 0;
  line->box.qUnkA = 256;
  line->box.unkC = 102;
  line->box.unkE = 16;
  line->box.unk10 = 4;
  line->box.unk12 = 6;
  line->box.unk16 = 1;
  line->box.unk8 = 0;
  WRITE_BONUS(line, ringBonus, gUnknown_08681300, i, tenth);

  timeLine = TaskCreate(CODE(Task_805803C), sizeof(struct ResultsLine), 0x2120, 0, NULL);
  line = TASK_DATA(timeLine);
  line->bonus = timeBonus;
  line->frames = 0;
  line->countLength = countLength;
  line->scroll = 0;
  line->box.qUnkA = 256;
  line->box.unkC = 80;
  line->box.unkE = 16;
  line->box.unk10 = 4;
  line->box.unk12 = 6;
  line->box.unk16 = 1;
  line->box.unk8 = 0;
  WRITE_BONUS(line, timeBonus, gUnknown_0868130B, i, tenth);

  t = TaskCreate(CODE(Task_8057888), sizeof(struct StageResults), 0x2100, 0, CODE(TaskDestructor_8058344));
  results = TASK_DATA(t);
  results->frames = 0;
  results->ringBonus = ringBonusStart;
  results->timeBonus = timeBonusStart;
  results->wait = WAIT_NEXT_ACT;
  results->countLength = countLength;
  results->band = band;
  results->timeLine = timeLine;
  results->gotThrough = gotThrough;
  results->ringLine = ringLine;
  results->fade.unk0 = 0;
  results->fade.unk2 = 0;
  results->fade.unk4 = 1;
  results->fade.unk6 = 0;
  results->fade.unk8 = 0x100;
  results->fade.unkA = 1;
  results->finalStage = finalStage;

  results->vram.words = VramMalloc(0x80);
  results->vram.digits = VramMalloc(0x1E);
  sub_8056FE4(&results->vram);

  return countLength + RESULTS_TAIL;
}

/** 0x08057854, Task_8057888: the results' frame: each line told how long they've run, the bonuses' letters' twelve
 *  sets of turn and stretch values set while they grow, then 100 a frame of each bonus counted into the score with
 *  a tick every fourth frame of the stage's clock. Once both are counted the characters stop off the right of the
 *  screen, and past the count the screen fades and the results end, going to the next act, or to the ending. */
void Task_8057888(void) {
  u8 i;
  struct ResultsLine *ringLine;
  struct ResultsLine *gotThrough;
  struct ResultsLine *band;
  struct ResultsLine *timeLine;
  u8 finalStage;
  struct StagePlayer *p = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;
  struct StageResults *results;
#ifndef MATCHING
  u16 preWait;
  s32 isGoToNext;
#endif

  results = TASK_DATA(gCurTask);

  band = TASK_DATA(results->band);
  timeLine = TASK_DATA(results->timeLine);
  gotThrough = TASK_DATA(results->gotThrough);
  ringLine = TASK_DATA(results->ringLine);
  band->frames = results->frames;
  timeLine->frames = results->frames;
  gotThrough->frames = results->frames;
  ringLine->frames = results->frames;

#ifndef MATCHING
  isGoToNext = results->frames >= GROW_FRAMES && results->frames >= COUNT_START && results->ringBonus == 0
               && results->timeBonus == 0;
  if (isGoToNext) {
    TIME(0x08057854, 0x080578AA, 0x080578F5, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
         IW);
    TIME(0x080578F4, 0x080578FA, 0x080578FF, IW);
    TIME(0x080578FE, 0x0805790A, 0x08057A25, IW, IW);
  }
#endif

  if (results->frames < GROW_FRAMES) {
    for (i = 0; i < GROW_SETS; i++) {
      if (i != 0) {
        SetAffineParams(0, 0x100, Div(i << 8, GROW_SETS), i + GROW_FIRST_SET);
      } else {
        SetAffineParams(0, 0x100, 1, GROW_FIRST_SET);
      }
    }
  }

  if (results->frames >= COUNT_START) {
    if (results->ringBonus == 0) {
      if (results->timeBonus == 0) {
        goto counted;
      }
    } else {
      results->ringBonus -= COUNT_STEP;
#ifndef MATCHING
      // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js, the results' addScore)
      {
        u8 livesBefore = gUnknown_03005024;
#endif
      ADD_SCORE(COUNT_STEP);
#ifndef MATCHING
        if (sa_fixes_on() && livesBefore == 255 && gUnknown_03005024 == 0) {
          gUnknown_03005024 = 255;
        }
      }
#endif
      ringLine->bonus = results->ringBonus;
    }

    if (results->timeBonus != 0) {
      results->timeBonus -= COUNT_STEP;
#ifndef MATCHING
      // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js, the results' addScore)
      {
        u8 livesBefore = gUnknown_03005024;
#endif
      ADD_SCORE(COUNT_STEP);
#ifndef MATCHING
        if (sa_fixes_on() && livesBefore == 255 && gUnknown_03005024 == 0) {
          gUnknown_03005024 = 255;
        }
      }
#endif
      timeLine->bonus = results->timeBonus;
    }

    if (results->ringBonus == 0 && results->timeBonus == 0) {
      if (!IS_BOSS_ACT(gCurrentLevel)) {
        p->moveState &= ~MOVESTATE_800000;
      }
      cam->shiftX = 0;
      cam->shiftY = 0;
      if (gSelectedCharacter == CHARACTER_SONIC) {
        if (results->finalStage == FALSE && gCurrentLevel >= LEVEL_X_ZONE) {
          results->wait = WAIT_ENDING;
        } else {
          results->wait = WAIT_NEXT_ACT;
        }
      } else if (IS_FINAL_STAGE(gCurrentLevel)) {
        results->wait = WAIT_ENDING;
      } else {
        results->wait = WAIT_NEXT_ACT;
      }

      m4aSongNumStart(SE_STAGE_RESULT_COUNTER_DONE);
    } else if (Mod(gUnknown_03005120, 4) == 0) {
      m4aSongNumStart(SE_STAGE_RESULT_COUNTER);
    }
  }
  goto next;

counted : {
  cam->shiftX = 0;
  cam->shiftY = 0;

#ifndef MATCHING
  TIME(0x08057A24, 0x08057A40, (((u32)(p->x >> 8) - cam->x) + 64 > 240 + 128) ? 0x08057A43 : 0x08057A83, IW, IW, IW, IW);
#endif
  // the characters stop once off the right of the screen
  if (((u32)(p->x >> 8) - cam->x) + 64 > 240 + 128) {
    gStagePlayer.speedAirX = 0;
    gStagePlayer.speedGroundX = 0;
#ifndef MATCHING
    if ((s8)gUnknown_03005088 != 2) TIME(0x08057A42, 0x08057A52, 0x08057A83, IW, IW, IW);
    else {
      TIME(0x08057A42, 0x08057A52, 0x08057A55, IW, IW, IW);
      TIME(0x08057A54, 0x08057A68, ((gStagePartner.x >> 8) - cam->x) > 240 + 64 ? 0x08057A6B : 0x08057A83, IW, IW);
      if (((gStagePartner.x >> 8) - cam->x) > 240 + 64) TIME(0x08057A6A, 0x08057A80, 0x08057A83, IW, IW, IW, IW, IW, IW);
    }
#endif

    if ((s8)gUnknown_03005088 == 2) {
      if (((gStagePartner.x >> 8) - cam->x) > 240 + 64) {
        gStagePartner.moveState |= MOVESTATE_IA_OVERRIDE;
        gStagePartner.moveState |= MOVESTATE_IGNORE_INPUT;
        gStagePartner.unk38 = 0;
        gStagePartner.unk3A = 0;
        gStagePartner.speedAirX = 0;
        gStagePartner.speedGroundX = 0;
      }
    }
  }

  if (results->countLength + 240 < (u32)results->frames) {
#ifndef MATCHING
    TIME(0x08057A82, 0x08057A8C, 0x08057A8F, IW, IW);
    if (!IS_FINAL_OR_EXTRA_STAGE(gCurrentLevel)) TIME(0x08057A8E, 0x08057AA0, 0x08054209, IW);
    else TIME(0x08057A8E, 0x08057A9A, 0x08057AA3, IW);
#endif
    if (!IS_FINAL_OR_EXTRA_STAGE(gCurrentLevel)) {
      sub_805423C(&results->fade);
    }

#ifndef MATCHING
    preWait = results->wait;
#endif
    if (results->wait == 0 || --results->wait == 0) {
#ifndef MATCHING
      if (preWait == 0) TIME(0x08057AA2, 0x08057AA6, 0x08057AB3, IW);
      else TIME(0x08057AA2, 0x08057AB0, 0x08057AB3, IW, IW);
#endif
      results->wait = 0;
      finalStage = results->finalStage;

      TIME(0x08057AB2, 0x08057AC0, 0x08001621, IW, IW, IW);
      TaskDestroy(results->ringLine);
      TIME(0x08057AC2, 0x08057AC6, 0x08001621, IW);
      TaskDestroy(results->gotThrough);
      TIME(0x08057AC8, 0x08057ACC, 0x08001621, IW);
      TaskDestroy(results->band);
      TIME(0x08057ACE, 0x08057AD2, 0x08001621, IW);
      TaskDestroy(results->timeLine);
      TIME(0x08057AD4, 0x08057ADA, 0x08001621, IW);
      TaskDestroy(gCurTask);

      if (gSelectedCharacter == CHARACTER_SONIC) {
        if (finalStage == FALSE) {
          if (gCurrentLevel < LEVEL_X_ZONE) {
            TIME(0x08057ADC, 0x08057AF6, 0x0803D6F1, IW, IW);
            GoToNextLevel();
            TIME(0x08057AF8, 0x08057AF8, 0x08057B2F);
            TIME(0x08057B2E, 0x08057B3C, BACK);
            return;
          }
          if (!IS_EXTRA_STAGE(gCurrentLevel)) {
            TIME(0x08057ADC, 0x08057AF2, 0x08057B15, IW, IW);
            TIME(0x08057B14, 0x08057B1A, 0x08065851);
            CreateCongratulationsAnimation();
            TIME(0x08057B1C, 0x08057B1C, 0x08057B2F);
            TIME(0x08057B2E, 0x08057B3C, BACK);
          }
        }
        return;
      } else {
        if (IS_FINAL_STAGE(gCurrentLevel)) {
          TIME(0x08057ADC, 0x08057AE6, 0x08057B1F, IW);
          TIME(0x08057B1E, 0x08057B24, 0x08057B19, IW);
          TIME(0x08057B18, 0x08057B1A, 0x08065851);
          CreateCongratulationsAnimation();
          TIME(0x08057B1C, 0x08057B1C, 0x08057B2F);
          TIME(0x08057B2E, 0x08057B3C, BACK);
          return;
        } else {
          TIME(0x08057ADC, 0x08057AE6, 0x08057B1F, IW);
          TIME(0x08057B1E, 0x08057B24, 0x08057B27, IW);
          TIME(0x08057B26, 0x08057B26, 0x08057AF5);
          TIME(0x08057AF4, 0x08057AF6, 0x0803D6F1);
          GoToNextLevel();
          TIME(0x08057AF8, 0x08057AF8, 0x08057B2F);
          TIME(0x08057B2E, 0x08057B3C, BACK);
          return;
        }
      }
    }
  }
}

next:
  results->frames++;
}

/** 0x08057B40, Task_8057B74: the white band, sliding in from the right, then rising to its place, and after the
 *  count sliding out to the left in a boss act or the last zone's. */
void Task_8057B74(void) {
  s16 frames;
  struct ResultsLine *band = TASK_DATA(gCurTask);

  frames = band->frames;
  if (frames > (u32)(band->countLength + SLIDE_OUT)) {
    if (IS_BOSS_ACT(gCurrentLevel) || gCurrentLevel > 11) {
      if (band->box.qUnkA < -0x20) {
        band->box.qUnkA = band->box.qUnkA + 0x20;
        if (band->box.unkE != 0) {
          band->box.unkE = band->box.unkE - 1;
        }
      }
      band->box.qUnkA = band->box.qUnkA - 26;
    }
  } else if (frames >= 50) {
    band->box.unkE = 9;
    band->box.unkC = 42;
  } else if (frames >= 36) {
    band->box.unkC -= 6;
  } else if (frames >= 26) {
    band->box.qUnkA = -16;
  } else if (frames >= 16) {
    band->box.qUnkA -= 26;

    if (band->box.qUnkA < -16) {
      band->box.qUnkA = -16;
    }
  }

  if ((u32)(band->countLength + 240) < band->frames) {
    sub_8052F78((const char *)gUnknown_08681318, &band->box);
  } else {
    UiDrawTextFade((const char *)gUnknown_08681318, &band->box);
  }
}

/** The words scrolled on by a step of 2 pixels, a letter on each 32 pixels. */
#define SCROLL(line, step)                                  \
  {                                                         \
    (line)->box.qUnkA -= (step);                            \
                                                            \
    if ((line)->box.qUnkA < -0x1F) {                        \
      (line)->box.qUnkA += 0x20;                            \
      (line)->scroll = Mod((line)->scroll + 1, 8);          \
    }                                                       \
  }

/** 0x08057C08, Task_8057C3C: the words of getting through the act, scrolling in with the band and on along it, and
 *  after the count out to the left. */
void Task_8057C3C(void) {
  u8 text[0x19];
  s16 frames;
  struct ResultsLine *line;

  memcpy(text, gUnknown_08681324, sizeof(text));
  line = TASK_DATA(gCurTask);

  frames = line->frames;
  if ((u32)frames > (line->countLength + SLIDE_OUT)) {
    line->box.qUnkA -= 28;

    if (line->box.qUnkA < -0x1F) {
      if (line->box.unkE != 0) {
        line->box.unkE = line->box.unkE - 1;
      }
      line->box.qUnkA = line->box.qUnkA + 0x20;
      line->scroll = Mod(line->scroll + 1, 8);
    }
    UiDrawTextFade((const char *)&text[line->scroll], &line->box);
  } else if (frames >= 50) {
    line->box.unkC = 44;
    SCROLL(line, 2);
    UiDrawTextFade((const char *)&text[line->scroll], &line->box);
  } else if (frames >= 36) {
    line->box.unkC -= 6;
    SCROLL(line, 2);
    UiDrawTextFade((const char *)&text[line->scroll], &line->box);
  } else if (frames >= 26) {
    line->box.qUnkA -= 2;
    line->box.unkE = 9;

    if (line->box.qUnkA < -0x1F) {
      line->box.qUnkA += 0x20;
      line->scroll = Mod(line->scroll + 1, 8);
    }

    UiDrawTextFade((const char *)&text[line->scroll], &line->box);
  } else if (frames >= 16) {
    line->box.qUnkA -= 28;

    if (line->box.qUnkA < 240) {
      line->box.unkE = 9 - (line->box.qUnkA >> 5);
      if (line->box.qUnkA < -0x1F) {
        line->box.qUnkA += 0x20;
        line->scroll = Mod(line->scroll + 1, 8);
      }
      UiDrawTextFade((const char *)&text[line->scroll], &line->box);
    }
  }
}

/** 0x08057CFC, Task_8057D30: the ring bonus's line: from frame 90 its letters grow in one after another through the
 *  console's turn and stretch values, then it stays, showing the bonus as it counts down, and after the count it
 *  slides out to the left. */
void Task_8057D30(void) {
  s16 shown;
  s32 tenth;
  s32 bonus;
  s16 out;
  s8 i;
  u16 frames;

  struct ResultsLine *line = TASK_DATA(gCurTask);

  bonus = line->bonus;
  frames = line->frames;
  if (frames > 90) {
    shown = frames - 90;
  } else {
    shown = 0;
  }

  if (line->frames > 133) {
    for (i = TEXT_LENGTH - 1; i >= 0; i--) {
      tenth = Div(bonus, 10);
      line->text[i] = (u8)((bonus - ((tenth * 8) + (tenth << 1))) + DIGIT_ZERO);
      bonus = tenth;
    }

    for (i = TEXT_NAME; i < TEXT_LENGTH - 1; i++) {
      if (line->text[i] == DIGIT_ZERO) {
        line->text[i] = DIGIT_BLANK;
        continue;
      }

      break;
    }

    for (i = 0; i < TEXT_NAME; i++) {
      line->text[i] = gUnknown_08681300[i];
    }
  }

  if (line->frames > (u32)(line->countLength + SLIDE_OUT)) {
    s32 v = (line->frames - SLIDE_OUT);
    out = (v - line->countLength) * 28;
  } else {
    out = 0;
  }

  if (shown > 150) {
    line->box.unk10 = 4;
    line->box.unk12 = 6;
    line->box.unkE = 10;
    line->box.qUnkA = 50 - out;
    line->box.unkC = 102;

    if (line->box.qUnkA >= -80) {
      UiDrawTextFade((const char *)line->text, &line->box);
    }

    line->box.unk10 = 0;
    line->box.unk12 = 6;
    line->box.unkE = 1;

    for (i = TEXT_NAME; i < TEXT_LENGTH; i++) {
      if (line->text[i] != DIGIT_BLANK) {
        s32 v = out - 50;
        line->box.qUnkA = (i * 8) - v;
        if (line->box.qUnkA >= -8) {
          UiDrawTextFade((const char *)&line->text[i], &line->box);
        }
      }
    }
  } else if (shown > 44) {
    line->box.unk10 = 4;
    line->box.unk12 = 6;
    line->box.unkE = 10;
    line->box.qUnkA = 50;
    line->box.unkC = 102;
    UiDrawTextFade((const char *)line->text, &line->box);

    for (i = TEXT_NAME; i < TEXT_LENGTH - 1; i++) {
      if (line->text[i] != DIGIT_BLANK) break;
    }

    line->box.unk10 = 0;
    line->box.unk12 = 6;
    line->box.unkE = TEXT_LENGTH - i;
    line->box.qUnkA = (i * 8) - (out -= 50);
    UiDrawTextFade((const char *)&line->text[i], &line->box);
  } else {
    s32 letters = (u8)Div(shown, 2);
    if ((u32)letters > TEXT_LENGTH) {
      letters = TEXT_LENGTH;
    }

    if (letters != 0) {
      s8 grown = 0;
      i = 0;

      if (grown < letters) {
        do {
          out = (shown - (i * 2));

          if (i < TEXT_NAME) {
            line->box.unk10 = 4;
            line->box.unk12 = 6;
          } else {
            line->box.unk10 = 0;
            line->box.unk12 = 6;
          }

          if (out > 12) {
            s8 v = ((grown << 24) + 0x01000000) >> 24;
            grown = v;
          } else {
            if (i < TEXT_NAME || line->text[i] != DIGIT_BLANK) {
              line->box.unkE = 1;
              line->box.unkC = Div(0x100 - (out * 21), 35) + 94;
              if (out == 12) {
                line->box.unk6 = 31;
              } else {
                line->box.unk6 = out + GROW_FIRST_SET;
              }

              line->box.qUnkA = (i * 8) + 46;
              sub_8052E40(&line->text[i], &line->box);
            }
          }
        } while (++i < (s32)letters);
      }

      if (grown > TEXT_NAME) {
        for (i = TEXT_NAME; i < TEXT_LENGTH - 1; i++) {
          if (line->text[i] != DIGIT_BLANK) break;
        }

        line->box.unk10 = 0;
        line->box.unk12 = 6;
        line->box.unkE = grown - i;
        line->box.unkC = 102;
        line->box.qUnkA = (i * 8) + 50;
        UiDrawTextFade((const char *)&line->text[i], &line->box);
        grown = TEXT_NAME;
      }

      line->box.unk10 = 4;
      line->box.unk12 = 6;
      line->box.unkE = grown;
      line->box.unkC = 102;
      line->box.qUnkA = 50;
      UiDrawTextFade((const char *)line->text, &line->box);
    }
  }
}

/** 0x08058008, Task_805803C: the time bonus's line, as the ring bonus's, below it and from frame 60. */
void Task_805803C(void) {
  s16 shown;
  s32 tenth;
  s32 bonus;
  s16 out;
  s8 i;
  u16 frames;

  struct ResultsLine *line = TASK_DATA(gCurTask);

  bonus = line->bonus;
  frames = line->frames;
  if (frames > 60) {
    shown = frames - 60;
  } else {
    shown = 0;
  }

  if (line->frames > 133) {
    for (i = TEXT_LENGTH - 1; i >= 0; i--) {
      tenth = Div(bonus, 10);
      line->text[i] = (u8)((bonus - ((tenth * 8) + (tenth << 1))) + DIGIT_ZERO);
      bonus = tenth;
    }

    for (i = TEXT_NAME; i < TEXT_LENGTH - 1; i++) {
      if (line->text[i] == DIGIT_ZERO) {
        line->text[i] = DIGIT_BLANK;
        continue;
      }

      break;
    }

    for (i = 0; i < TEXT_NAME; i++) {
      line->text[i] = gUnknown_0868130B[i];
    }
  }

  if (line->frames > (u32)(line->countLength + SLIDE_OUT)) {
    s32 v = (line->frames - SLIDE_OUT);
    out = (v - line->countLength) * 28;
  } else {
    out = 0;
  }

  if (shown > 180) {
    line->box.unk10 = 4;
    line->box.unk12 = 6;
    line->box.unkE = 10;
    line->box.qUnkA = 50 - out;
    line->box.unkC = 80;

    if (line->box.qUnkA >= -80) {
      UiDrawTextFade((const char *)line->text, &line->box);
    }

    line->box.unk10 = 0;
    line->box.unk12 = 6;
    line->box.unkE = 1;

    for (i = TEXT_NAME; i < TEXT_LENGTH; i++) {
      if (line->text[i] != DIGIT_BLANK) {
        s32 v = out - 50;
        line->box.qUnkA = (i * 8) - v;
        if (line->box.qUnkA >= -8) {
          UiDrawTextFade((const char *)&line->text[i], &line->box);
        }
      }
    }
  } else if (shown > 44) {
    line->box.unk10 = 4;
    line->box.unk12 = 6;
    line->box.unkE = 10;
    line->box.qUnkA = 50;
    line->box.unkC = 80;
    UiDrawTextFade((const char *)line->text, &line->box);

    for (i = TEXT_NAME; i < TEXT_LENGTH - 1; i++) {
      if (line->text[i] != DIGIT_BLANK) break;
    }

    line->box.unk10 = 0;
    line->box.unk12 = 6;
    line->box.unkE = TEXT_LENGTH - i;
    line->box.qUnkA = (i * 8) - (out -= 50);
    UiDrawTextFade((const char *)&line->text[i], &line->box);
  } else {
    s32 letters = (u8)Div(shown, 2);
    if ((u32)letters > TEXT_LENGTH) {
      letters = TEXT_LENGTH;
    }

    if (letters != 0) {
      s8 grown = 0;
      i = 0;

      if (grown < letters) {
        do {
          out = (shown - (i * 2));

          if (i < TEXT_NAME) {
            line->box.unk10 = 4;
            line->box.unk12 = 6;
          } else {
            line->box.unk10 = 0;
            line->box.unk12 = 6;
          }

          if (out > 11) {
            s8 v = ((grown << 24) + 0x01000000) >> 24;
            grown = v;
          } else {
            if (i < TEXT_NAME || line->text[i] != DIGIT_BLANK) {
              line->box.unkE = 1;
              line->box.unkC = Div(0x100 - (out * 21), 35) + 72;

              line->box.unk6 = out + GROW_FIRST_SET;

              line->box.qUnkA = (i * 8) + 46;
              sub_8052E40(&line->text[i], &line->box);
            }
          }
        } while (++i < (s32)letters);
      }

      if (grown > TEXT_NAME) {
        for (i = TEXT_NAME; i < TEXT_LENGTH - 1; i++) {
          if (line->text[i] != DIGIT_BLANK) break;
        }

        line->box.unk10 = 0;
        line->box.unk12 = 6;
        line->box.unkE = grown - i;
        line->box.unkC = 80;
        line->box.qUnkA = (i * 8) + 50;
        UiDrawTextFade((const char *)&line->text[i], &line->box);
        grown = TEXT_NAME;
      }

      line->box.unk10 = 4;
      line->box.unk12 = 6;
      line->box.unkE = grown;
      line->box.unkC = 80;
      line->box.qUnkA = 50;
      UiDrawTextFade((const char *)line->text, &line->box);
    }
  }
}

/** 0x08058310, TaskDestructor_8058344: the results gone, their video memory given back. */
void TaskDestructor_8058344(struct Task *t) {
  struct StageResults *results = TASK_DATA(t);

  TIME(0x08058310, 0x0805831E, 0x08006C35, IW, IW);
  VramFree(results->vram.words);
  TIME(0x08058320, 0x08058324, 0x08006C35, IW);
  VramFree(results->vram.digits);
  TIME(0x08058326, 0x0805832A, BACK);
}
