// The name entry, which the language screen opens at a first start, and the options and the races with others too.
#include "animation.h"
#include "background.h"
#include "core.h"
#include "dma.h"
#include "keys.h"
#include "save.h"
#include "screen.h"
#include "stage.h"
#include "task.h"
#include "time.h"

#define SE_SELECT 106
#define SE_ABORT 107
#define SE_DPAD_SELECT 108
#define TM_NAME_ENTRY_BEHIND 351
#define TM_NAME_ENTRY_LETTERS 352
#define GAME_MODE_MP_MULTI_PACK 6
#define GAME_MODE_MP_SINGLE_PACK 7
#define L_BUTTON 0x0200
#define DPAD_RIGHT 0x0010
#define DPAD_LEFT 0x0020
#define DPAD_ANY 0x00F0
#define DISPCNT_WIN1_ON 0x4000
#define SPRITE_FLAG_X_FLIP 0x400
#define SPRITE_FLAG_Y_FLIP 0x800
#define TILE_SIZE 32
#define Q(n) ((s32)((n) * 256))
#define I(n) ((s16)((n) >> 8))

// where the screen was opened from
enum { FROM_START, FROM_OPTIONS, FROM_MULTI_PACK, FROM_SINGLE_PACK };
// the menu beside the letters: keep the name, or move along it
enum { MENU_KEEP, MENU_L, MENU_R };

// the cursor's places on the screen, the letters' scroll at their end, and a letter's size
#define CURSOR_LEFT 0x1A
#define CURSOR_RIGHT 0xBA
#define CURSOR_TOP 0x34
#define CURSOR_BOTTOM 0x84
#define SCROLL_END 0x100
#define LETTER_STEP 0x10
#define NUM_HOLES 14
// the letter that is a space, which a name can't be made of alone
#define SPACE_ANIM 0x404
#define SPACE_VARIANT 0x4D
// the two letters that mark the one before them
#define LETTER_MARK 0xA
#define LETTER_OTHER_MARK 0x15
// the panel's height and top, open and shut
#define PANEL_OPEN Q(108)
#define PANEL_TOP_OPEN Q(42)
#define PANEL_TOP_SHUT Q(96)

/** One of the screen's pictures: its animation, and how many tiles it has. */
struct ScreenPicture {
  /* 0x00 */ u16 anim;
  /* 0x02 */ u8 variant;
  /* 0x04 */ u32 numTiles;
};

/** How a sprite is turned, stretched and placed (sprite.c). */
struct SpriteTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX, scaleY;
  /* 0x06 */ s16 x, y;
};

/** The screen, as its task keeps it. Its places on the screen are in 1/256ths of a pixel, but the cursor's. */
struct NameEntryScreen {
  /* 0x000 */ u8 language;
  /* 0x001 */ u8 from;
  /* 0x002 */ u8 letter;        // the one under the cursor
  /* 0x003 */ u8 shoulder;      // which of the menu's is lit
  /* 0x004 */ u8 titleStep;
  /* 0x005 */ u8 count;         // the name's letters
  /* 0x006 */ u8 caret;         // where the next is written
  /* 0x007 */ u8 atEdge;
  /* 0x008 */ u8 side;
  /* 0x00A */ u16 blink;
  /* 0x00C */ u16 panelHeight;
  /* 0x00E */ u16 menu;
  /* 0x010 */ u16 lettersX;
  /* 0x012 */ s16 lettersY;
  /* 0x014 */ s16 glowX;
  /* 0x016 */ s16 glowY;
  /* 0x018 */ u8 filler18[4];
  /* 0x01C */ u16 behindX;
  /* 0x01E */ u16 behindY;
  /* 0x020 */ u16 fade;
  /* 0x022 */ u16 fading;
  /* 0x024 */ u16 unk24;
  /* 0x026 */ u16 unk26;
  /* 0x028 */ u8 *tiles;        // where the next sprite's tiles go in video memory
  /* 0x02C */ s32 panelX;
  /* 0x030 */ s32 panelTop;
  /* 0x034 */ s32 litX, litY;
  /* 0x03C */ s32 cursorX, cursorY;
  /* 0x044 */ s32 nameX, nameY;
  /* 0x04C */ s32 titleX, titleY;
  /* 0x054 */ s32 menuX, menuY;
  /* 0x05C */ s32 bannerX, bannerY;
  /* 0x064 */ s32 arrowsX, arrowsY;
  /* 0x06C */ s32 moreX, moreY;
  /* 0x074 */ struct Sprite lit;
  /* 0x09C */ struct Sprite cursor[2];
  /* 0x0EC */ struct Sprite blank;
  /* 0x114 */ struct Sprite title;
  /* 0x13C */ struct Sprite menuWords;
  /* 0x164 */ struct Sprite banner;
  /* 0x18C */ struct Sprite arrows;
  /* 0x1B4 */ struct Sprite under;
  /* 0x1DC */ struct Sprite name[PLAYER_NAME_LENGTH];
  /* 0x2CC */ struct Sprite more;
  /* 0x2F4 */ struct SpriteTransform turn;
  /* 0x300 */ struct Background behind;
  /* 0x340 */ struct Background letters;
};

extern const struct ScreenPicture sNameEntryBanner;
extern const struct ScreenPicture sNameEntryTitles[NUM_LANGUAGES * 2];
extern const struct ScreenPicture sNameEntryArrows;
extern const struct ScreenPicture sNameEntryMenu;
extern const struct ScreenPicture sNameEntryLit;
extern const struct ScreenPicture sNameEntryCursor;
extern const struct ScreenPicture sNameEntryBlank;
extern const struct ScreenPicture sNameEntryLetters;
extern const struct ScreenPicture sNameEntryMoreLetters;
extern const struct ScreenPicture sNameEntryMore;
extern const u16 sNameEntryHoles[NUM_HOLES][2];
extern const u16 sNameEntryGlow[8];
extern const u8 sNameEntryRows[22];
extern const u16 sNameEntryCorners[][2];
extern const s32 sNameEntryTitleSpeeds[];

void CreateNameEntryScreen(u8 from);
void Task_NameEntryFadeIn(void);
void Task_NameEntryFadeOut(void);
void Task_NameEntryOpen(void);
void Task_NameEntryMenu(void);
void Task_NameEntryKeep(void);
void Task_NameEntryLetters(void);
void Task_NameEntryClose(void);
void TaskDestructor_NameEntryScreen(struct Task *t);
void NameEntryInit(struct NameEntryScreen *screen);
void NameEntryCreateSprites(struct NameEntryScreen *screen);
void NameEntryGlow(struct NameEntryScreen *screen);
void NameEntryCreateBackgrounds(struct NameEntryScreen *screen);
void NameEntryWriteLetter(struct NameEntryScreen *screen);
void NameEntryTakeLetter(struct NameEntryScreen *screen);
void NameEntryMarkLetter(struct NameEntryScreen *screen);
void NameEntryOtherMark(struct NameEntryScreen *screen);
bool32 NameEntryMoveCursor(struct NameEntryScreen *screen);
bool32 NameEntryJumpCursor(struct NameEntryScreen *screen);
void NameEntryStepRow(struct NameEntryScreen *screen, u8 down);
void NameEntryPanelLines(struct NameEntryScreen *screen);
void NameEntryScroll(struct NameEntryScreen *screen);
s32 NameEntryMovePanel(struct NameEntryScreen *screen, u8 shut);
void NameEntryShowGlow(struct NameEntryScreen *screen);
void NameEntryShowLit(struct NameEntryScreen *screen);
void NameEntryShowBlanks(struct NameEntryScreen *screen);
void NameEntryShowMore(struct NameEntryScreen *screen);
bool32 NameEntryMoveTitle(struct NameEntryScreen *screen);
void NameEntryMoveCaret(struct NameEntryScreen *screen);
void NameEntryShowTitle(struct NameEntryScreen *screen);
void NameEntryShowBanner(struct NameEntryScreen *screen);
void NameEntryShowMenu(struct NameEntryScreen *screen);
void NameEntryShowCursor(struct NameEntryScreen *screen);
void NameEntryShowArrows(struct NameEntryScreen *screen);
void NameEntryShowName(struct NameEntryScreen *screen);
void TransformSprite(struct Sprite *s, struct SpriteTransform *transform);
void ResetScreenRegisters(void);
s32 SaveIfChanged(void);
void LaunchGameIntro(void);
void CreateMultiPakConnectionCheck(u8 from);
void LaunchSinglePakConnect(u16 from);
void LaunchOptionsMenu(u16 from);

/** Which of the letters' holes the cursor is on, or NUM_HOLES when it's on a letter. */
static inline u8 HoleUnder(struct NameEntryScreen *screen) {
  u8 row = ((screen->cursorY - CURSOR_TOP) >> 4) + (screen->lettersY >> 4);
  u8 column = (screen->cursorX - CURSOR_LEFT) >> 4;
  u8 i = 0;

  while (sNameEntryHoles[i][0] != column || sNameEntryHoles[i][1] != row) {
    if (++i >= NUM_HOLES) break;
  }
  return i;
}

/** Whether the cursor is on a letter. */
static inline bool32 OnLetter(struct NameEntryScreen *screen) {
  return HoleUnder(screen) == NUM_HOLES;
}

/** The cursor a row up, the letters under it scrolling when it's at their top, and round to their end. */
static inline void RowUp(struct NameEntryScreen *screen) {
  if (screen->cursorY == CURSOR_TOP) {
    if (screen->lettersY == 0) {
      screen->cursorY = CURSOR_BOTTOM;
      screen->lettersY = SCROLL_END;
    } else {
      screen->lettersY -= LETTER_STEP;
    }
  } else {
    screen->cursorY -= LETTER_STEP;
  }
}

/** The same a row down. */
static inline void RowDown(struct NameEntryScreen *screen) {
  if (screen->cursorY == CURSOR_BOTTOM) {
    if (screen->lettersY == SCROLL_END) {
      screen->cursorY = CURSOR_TOP;
      screen->lettersY = 0;
    } else {
      screen->lettersY += LETTER_STEP;
    }
  } else {
    screen->cursorY += LETTER_STEP;
  }
}

/** The game's random numbers rolled on: one, then as many more as its four lowest bits say. */
#define ROLL_RANDOM()                                                     \
  {                                                                       \
    vu32 random;                                                          \
    s16 times;                                                            \
    random = gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;       \
    times = random & 0xF;                                                 \
    while (times != 0) {                                                  \
      random = gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;     \
      times--;                                                            \
    }                                                                     \
    gPseudoRandom = random;                                               \
  }

/** CreateNameEntryScreen, 0x0809198C: the screen's task, with its values, its backgrounds and its sprites. */
void CreateNameEntryScreen(u8 from) {
  struct NameEntryScreen *screen;

  gDispCnt = DISPCNT_BG0_ON | DISPCNT_BG1_ON | DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP;
  TIME(0x0809198C, 0x080919B0, 0x080BCB6D, IW);
  screen = TASK_DATA(TaskCreate(CODE(Task_NameEntryFadeIn), sizeof(struct NameEntryScreen), 0x101, 0, CODE(TaskDestructor_NameEntryScreen)));
  screen->from = from;
  TIME(0x080919B2, 0x080919C2, 0x08091A49, IW, IW);
  NameEntryInit(screen);

  DMA3_FILL32(0, (void *)(VRAM + ((gBgCntRegs[2] & 0xC) << 12)), 0x40);

  gBgSprites_Unknown1[0] = 0;
  gBgSprites_Unknown2[0][0] = 0;
  gBgSprites_Unknown2[0][1] = 0;
  gBgSprites_Unknown2[0][2] = 0xFF;
  gBgSprites_Unknown2[0][3] = 0x40;
  gBgSprites_Unknown1[1] = 0;
  gBgSprites_Unknown2[1][0] = 0;
  gBgSprites_Unknown2[1][1] = 0;
  gBgSprites_Unknown2[1][2] = -1;
  gBgSprites_Unknown2[1][3] = 0x40;
  gBgSprites_Unknown1[2] = 0;
  gBgSprites_Unknown2[2][0] = 0;
  gBgSprites_Unknown2[2][1] = 0;
  gBgSprites_Unknown2[2][2] = -1;
  gBgSprites_Unknown2[2][3] = 0x40;

  TIME(0x080919C4, 0x08091A12, 0x08091F99, 0x040000D4, IW, 0x040000D8, 0x040000DC, 0x040000DC, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  NameEntryCreateBackgrounds(screen);
  TIME(0x08091A14, 0x08091A18, 0x08091AFD);
  NameEntryCreateSprites(screen);
  TIME(0x08091A1A, 0x08091A20, BACK);
}

/** NameEntryInit, 0x08091A48: the screen's values as it opens: no letter, the panel shut and the title off to the
 *  left. */
void NameEntryInit(struct NameEntryScreen *screen) {
  screen->language = gLoadedSaveGame.language;
  screen->menu = 0;
  screen->blink = 0;
  screen->fade = 0;
  screen->fading = 0;
  screen->letter = 0;
  screen->shoulder = 0;
  screen->panelHeight = 0;
  screen->titleStep = 0;
  screen->count = 0;
  screen->caret = 0;
  screen->glowX = 0x100;
  screen->glowY = 0x100;
  screen->unk24 = 0x800;
  screen->unk26 = 0x800;
  screen->atEdge = 0;
  screen->behindX = 0;
  screen->behindY = 0;
  screen->lettersX = 0;
  screen->panelX = -Q(14);
  screen->panelTop = PANEL_TOP_SHUT;
  screen->bannerX = Q(150);
  screen->bannerY = Q(24);
  screen->cursorX = CURSOR_LEFT;
  screen->cursorY = CURSOR_TOP;
  screen->lettersY = 0x90;
  screen->nameX = screen->bannerX + Q(10);
  screen->nameY = screen->bannerY + Q(1);
  screen->titleX = -Q(140);
  screen->titleY = Q(16);
  screen->menuX = Q(217);
  screen->menuY = Q(140);
  screen->litX = Q(217);
  screen->litY = Q(140);
  screen->arrowsX = Q(217);
  screen->arrowsY = Q(140);
  screen->moreX = Q(5);
  screen->moreY = Q(42);
  screen->tiles = (u8 *)OBJ_VRAM0;
  TIME(0x08091A48, 0x08091AE4, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** NameEntryCreateSprites, 0x08091AFC: the screen's sprites, each with its tiles after the last one's, and the letters
 *  of the name the save has. */
void NameEntryCreateSprites(struct NameEntryScreen *screen) {
  s32 options = 0;
  u8 language = screen->language;
  struct Sprite *s;
  struct SpriteTransform *turn;
  u8 i;

  TIME(0x08091AFC, 0x08091B12, screen->from != FROM_OPTIONS ? 0x08091B17 : 0x08091B15, IW, IW);
  if (screen->from == FROM_OPTIONS) {
    options = 1;
    TIME(0x08091B14, 0x08091B14, 0x08091B17);
  }

  s = &screen->title;
  s->tiles = screen->tiles;
  screen->tiles += sNameEntryTitles[options + language * 2].numTiles * TILE_SIZE;
  s->anim = sNameEntryTitles[options + language * 2].anim;
  s->variant = sNameEntryTitles[options + language * 2].variant;
  s->prevVariant = -1;
  s->x = screen->titleX >> 8;
  s->y = screen->titleY >> 8;
  s->oamFlags = 0xC0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08091B16, 0x08091B70, 0x080BF0C5, IW, IW, ROM, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &screen->arrows;
  s->tiles = screen->tiles;
  screen->tiles += sNameEntryArrows.numTiles * TILE_SIZE;
  s->anim = sNameEntryArrows.anim;
  s->variant = sNameEntryArrows.variant;
  s->prevVariant = -1;
  s->x = screen->arrowsX >> 8;
  s->y = screen->arrowsY >> 8;
  s->oamFlags = 0xC0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08091B72, 0x08091BB6, 0x080BF0C5, IW, IW, ROM, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &screen->menuWords;
  s->tiles = screen->tiles;
  screen->tiles += sNameEntryMenu.numTiles * TILE_SIZE;
  s->anim = sNameEntryMenu.anim;
  s->variant = sNameEntryMenu.variant;
  s->prevVariant = -1;
  s->x = screen->menuX >> 8;
  s->y = screen->menuY >> 8;
  s->oamFlags = 0xC0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08091BB8, 0x08091BFC, 0x080BF0C5, IW, IW, ROM, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &screen->lit;
  s->tiles = screen->tiles;
  screen->tiles += sNameEntryLit.numTiles * TILE_SIZE;
  s->anim = sNameEntryLit.anim;
  s->variant = sNameEntryLit.variant;
  s->prevVariant = -1;
  s->x = screen->litX >> 8;
  s->y = screen->litY >> 8;
  s->oamFlags = 0x80;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08091BFE, 0x08091C3E, 0x080BF0C5, IW, IW, ROM, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &screen->banner;
  s->tiles = screen->tiles;
  screen->tiles += sNameEntryBanner.numTiles * TILE_SIZE;
  s->anim = sNameEntryBanner.anim;
  s->variant = sNameEntryBanner.variant;
  s->prevVariant = -1;
  s->x = screen->bannerX >> 8;
  s->y = screen->bannerY >> 8;
  s->oamFlags = 0xC0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08091C40, 0x08091C84, 0x080BF0C5, IW, IW, ROM, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  turn = &screen->turn;
  TIME(0x08091C86, 0x08091CA2, 0x08091CA5, ROM, ROM);
  for (i = 0; i < 2; i++) {
    s = &screen->cursor[i];
    s->tiles = screen->tiles;
    screen->tiles += sNameEntryCursor.numTiles * TILE_SIZE;
    s->anim = sNameEntryCursor.anim;
    s->variant = sNameEntryCursor.variant;
    s->prevVariant = -1;
    s->x = screen->cursorX >> 8;
    s->y = screen->cursorY >> 8;
    s->oamFlags = 0x80;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->animSpeed = 0x10;
    s->palId = 0;
    TIME(0x08091CA4, 0x08091CE4, i == 0 ? 0x08091D25 : 0x08091CE7, IW, IW, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    if (i != 0) {
      s->frameFlags = 0xE1;
      turn->rotation = 0;
      turn->scaleX = screen->glowX;
      turn->scaleY = screen->glowY;
      turn->x = s->x;
      turn->y = s->y;
      TIME(0x08091CE6, 0x08091D04, 0x080BF56D, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
      TransformSprite(s, turn);
      TIME(0x08091D06, 0x08091D08, 0x08091D27);
    } else {
      s->frameFlags = 0;
      TIME(0x08091D24, 0x08091D24, 0x08091D27, IW);
    }
    TIME(0x08091D26, 0x08091D2C, 0x080BF0C5);
    UpdateSpriteAnimation(s);
    TIME(0x08091D2E, 0x08091D38, i == 0 ? 0x08091CA5 : 0x08091D3B);
  }

  s = &screen->blank;
  s->tiles = screen->tiles;
  screen->tiles += sNameEntryBlank.numTiles * TILE_SIZE;
  s->anim = sNameEntryBlank.anim;
  s->variant = sNameEntryBlank.variant;
  s->prevVariant = -1;
  s->x = screen->nameX >> 8;
  s->y = screen->nameY >> 8;
  s->oamFlags = 0x80;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08091D3A, 0x08091D86, 0x080BF0C5, IW, IW, ROM, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &screen->under;
  s->tiles = screen->tiles;
  screen->tiles += sNameEntryLetters.numTiles * TILE_SIZE;
  s->anim = sNameEntryLetters.anim;
  s->variant = sNameEntryLetters.variant + screen->letter;
  s->prevVariant = -1;
  s->x = screen->cursorX >> 8;
  s->y = screen->cursorY >> 8;
  s->oamFlags = 0x40;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08091D88, 0x08091DD4, 0x080BF0C5, IW, IW, ROM, IW, IW, ROM, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  TIME(0x08091DD6, 0x08091DDE, 0x08091DE1);
  for (i = 0; i < PLAYER_NAME_LENGTH; i++) {
    s = &screen->name[i];
    s->tiles = screen->tiles;
    screen->tiles += sNameEntryLetters.numTiles * TILE_SIZE;
    TIME(0x08091DE0, 0x08091E08, gLoadedSaveGame.playerName[i] == PLAYER_NAME_END ? 0x08091E3B : 0x08091E0B, IW, IW, IW, IW, IW);
    if (gLoadedSaveGame.playerName[i] != PLAYER_NAME_END) {
      s->variant = gLoadedSaveGame.playerName[i];
      TIME(0x08091E0A, 0x08091E10, gLoadedSaveGame.playerName[i] <= 0xFF ? 0x08091E2D : 0x08091E13, IW, IW);
      if (gLoadedSaveGame.playerName[i] > 0xFF) {
        s->anim = sNameEntryMoreLetters.anim;
        TIME(0x08091E12, 0x08091E16, 0x08091E31, ROM);
      } else {
        s->anim = sNameEntryLetters.anim;
        TIME(0x08091E2C, 0x08091E2E, 0x08091E31, ROM);
      }
      screen->count += 1;
      TIME(0x08091E30, 0x08091E38, 0x08091E45, IW, IW, IW);
    } else {
      s->anim = sNameEntryLetters.anim;
      s->variant = 0;
      TIME(0x08091E3A, 0x08091E42, 0x08091E45, ROM, IW, IW);
    }
    s->prevVariant = -1;
    s->x = screen->nameX >> 8;
    s->y = screen->nameY >> 8;
    s->oamFlags = 0x40;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->frameFlags = 0;
    TIME(0x08091E44, 0x08091E7A, 0x080BF0C5, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);
    TIME(0x08091E7C, 0x08091E86, i < PLAYER_NAME_LENGTH - 1 ? 0x08091DE1 : 0x08091E89);
  }
  screen->caret = screen->count;

  s = &screen->more;
  s->tiles = screen->tiles;
  screen->tiles += sNameEntryMore.numTiles * TILE_SIZE;
  s->anim = sNameEntryMore.anim;
  s->variant = sNameEntryMore.variant;
  s->prevVariant |= -1;
  s->x = screen->moreX >> 8;
  s->y = screen->moreY >> 8;
  s->oamFlags = 0x40;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->frameFlags = 0;
  TIME(0x08091E88, 0x08091ED4, 0x080BF0C5, IW, IW, IW, IW, ROM, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x08091ED6, 0x08091EE4, BACK);
}

/** NameEntryGlow, 0x08091EEC: the cursor's glow grows a step, and its blending with it, and starts again at twice its
 *  size. */
void NameEntryGlow(struct NameEntryScreen *screen) {
  u8 restarted = 0;
  u16 scale = screen->glowX;

  if ((u16)(scale - 1) < 400) {
    screen->glowX = scale + 8;
  } else if ((s16)scale > 400) {
    screen->glowX = scale + 16;
  }
  if ((s16)screen->glowX >= 0x200) {
    screen->glowX = 0x100;
    restarted += 1;
  }

  scale = screen->glowY;
  if ((u32)(u16)(scale - 1) << 16 <= (399U << 16)) {
    screen->glowY = scale + 8;
  } else if (screen->glowY > 400) {
    screen->glowY = scale + 16;
  }
  if (screen->glowY >= 0x200) {
    screen->glowY = 0x100;
    restarted += 1;
  }

  if (restarted == 0) gBldRegs.bldAlpha = sNameEntryGlow[(screen->glowY >> 5) - 8];
}

/** NameEntryCreateBackgrounds, 0x08091F98: the picture that moves behind, the letters on the one over it, and the
 *  window the panel is. */
void NameEntryCreateBackgrounds(struct NameEntryScreen *screen) {
  struct Background *bg;
  struct Background *bg1;

  gBgCntRegs[0] = 0x602;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;

  bg = &screen->behind;
  bg->graphics.dest = (void *)VRAM;
  bg->graphics.anim = 0;
  bg->layoutVram = (u16 *)(VRAM + 6 * 0x800);
  bg->unk18 = 0;
  bg->unk1A = 0;
  bg->tilemapId = TM_NAME_ENTRY_BEHIND;
  bg->unk1E = 0;
  bg->unk20 = 0;
  bg->unk22 = 0;
  bg->unk24 = 0;
  bg->targetTilesX = 32;
  bg->targetTilesY = 32;
  bg->paletteOffset = 0;
  bg->flags = 0;
  TIME(0x08091F98, 0x08091FEE, 0x080BCFFD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(bg);

  gBgCntRegs[1] = 0x9007;
  gBgScrollRegs[1][0] = 22;
  gBgScrollRegs[1][1] = 36;

  bg1 = &screen->letters;
  bg1->graphics.dest = (void *)(VRAM + 0x4000);
  bg1->graphics.anim = 0;
  bg1->layoutVram = (u16 *)(VRAM + 16 * 0x800);
  bg1->unk18 = 0;
  bg1->unk1A = 0;
  bg1->tilemapId = TM_NAME_ENTRY_LETTERS;
  bg1->unk1E = 0;
  bg1->unk20 = 0;
  bg1->unk22 = 0;
  bg1->unk24 = 0;
  bg1->targetTilesX = 32;
  bg1->targetTilesY = 64;
  bg1->paletteOffset = 0;
  bg1->flags = 1;
  TIME(0x08091FF0, 0x08092034, 0x080BCFFD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(bg1);

  gWinRegs[2] = 0x2A2A + (screen->panelHeight >> 8);
  TIME(0x08092036, 0x08092050, BACK, IW, IW);
}

/** Task_NameEntryFadeIn, 0x08092084: the screen comes in from black. */
void Task_NameEntryFadeIn(void) {
  struct NameEntryScreen *screen = TASK_DATA(gCurTask);

  if (screen->fading == 0) {
    gBldRegs.bldCnt = 0x3FFF;
    gDispCnt |= DISPCNT_WIN0_ON | DISPCNT_WIN1_ON;
    gWinRegs[1] = 0xFF;
    gWinRegs[3] = 0xFF;
    gWinRegs[4] = 0x3D32;
    gWinRegs[5] = 0;
    gBldRegs.bldY = 0x10;
    screen->fade = Q(16);
    screen->fading = 1;
  }

  NameEntryPanelLines(screen);
  NameEntryScroll(screen);
  NameEntryShowTitle(screen);
  NameEntryShowBanner(screen);
  NameEntryShowMenu(screen);
  NameEntryShowBlanks(screen);
  NameEntryShowArrows(screen);
  NameEntryShowName(screen);

  gWinRegs[2] = 0x2A2A + screen->panelHeight;
  if (gBldRegs.bldY != 0) {
    gBldRegs.bldY = (u16)((u16)screen->fade >> 8);
    screen->fade -= Q(1);
    return;
  }
  gBldRegs.bldY = gBldRegs.bldY;
  gCurTask->main = CODE(Task_NameEntryOpen);
}

/** Task_NameEntryFadeOut, 0x08092154: the screen goes out, the save is written if it changed, and what comes next
 *  opens: the intro at a first start, or where the screen was opened from. */
void Task_NameEntryFadeOut(void) {
  struct NameEntryScreen *screen = TASK_DATA(gCurTask);
  s32 seed;

  TIME(0x08092154, 0x08092166, screen->fading == 0 ? 0x08092191 : 0x08092169, IW, IW, IW);
  if (screen->fading != 0) {
    gBldRegs.bldCnt = 0x3FFF;
    gDispCnt |= DISPCNT_WIN0_ON | DISPCNT_WIN1_ON;
    gWinRegs[1] = 0xFF;
    gWinRegs[3] = 0xFF;
    gWinRegs[4] = 0x3D32;
    gWinRegs[5] = 0;
    screen->fade = 0;
    screen->fading = 0;
    TIME(0x08092168, 0x0809218E, 0x08092191, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  }
  TIME(0x08092190, 0x08092194, 0x08093129);
  NameEntryScroll(screen);
  TIME(0x08092196, 0x0809219A, 0x08093485);
  NameEntryShowTitle(screen);
  TIME(0x0809219C, 0x080921A0, 0x080934A5);
  NameEntryShowBanner(screen);
  TIME(0x080921A2, 0x080921A6, 0x080934C5);
  NameEntryShowMenu(screen);
  TIME(0x080921A8, 0x080921AC, 0x0809352D);
  NameEntryShowArrows(screen);
  TIME(0x080921AE, 0x080921B2, 0x0809357D);
  NameEntryShowName(screen);
  TIME(0x080921B4, 0x080921BA, gBldRegs.bldY >= 0x10 ? 0x080921F1 : 0x080921BD, IW);
  if (gBldRegs.bldY < 0x10) {
    TIME(0x080921BC, 0x080921C0, 0x08093029);
    NameEntryPanelLines(screen);
    gBldRegs.bldY = (u16)((u16)screen->fade >> 8);
    screen->fade += 0x100;
    TIME(0x080921C2, 0x080921D4, 0x08092271, IW, IW, IW, IW);
    TIME(0x08092270, 0x08092274, BACK);
    return;
  }
  gBldRegs.bldY = 0x10;
  TIME(0x080921F0, 0x080921FA, gLoadedSaveGame.playerId != 0 ? 0x0809220D : 0x080921FD, IW, IW);
  if (gLoadedSaveGame.playerId == 0) {
#ifndef MATCHING
    u32 was = gPseudoRandom;
#endif
    seed = gPseudoRandom * 0x196225 + 0x3C6EF35F;
    gPseudoRandom = seed;
    gLoadedSaveGame.playerId = (u32)seed;
    TIME(0x080921FC, 0x0809220A, 0x0809220D, IW, was, IW, IW);
  }
  TIME(0x0809220C, 0x0809220E, 0x08001E59);
  SaveIfChanged();

  TIME(0x08092210, 0x08092214, screen->from != FROM_MULTI_PACK ? 0x0809223D : 0x08092217, IW);
  if (screen->from == FROM_MULTI_PACK) {
    gStageData.gameMode = GAME_MODE_MP_MULTI_PACK;
    TIME(0x08092216, 0x0809221E, 0x080003B9, IW);
    ResetScreenRegisters();
    TIME(0x08092220, 0x08092224, 0x0808CD69);
    CreateMultiPakConnectionCheck(0);
    TIME(0x08092226, 0x08092226, 0x08092269);
  } else if (screen->from == FROM_SINGLE_PACK) {
    TIME(0x0809223C, 0x0809223E, 0x08092241);
    gStageData.gameMode = GAME_MODE_MP_SINGLE_PACK;
    TIME(0x08092240, 0x08092248, 0x080003B9, IW);
    ResetScreenRegisters();
    TIME(0x0809224A, 0x0809224E, 0x08000341);
    LaunchSinglePakConnect(0);
    TIME(0x08092250, 0x08092250, 0x08092269);
  } else if (screen->from == FROM_OPTIONS) {
    TIME(0x0809223C, 0x0809223E, 0x08092259);
    TIME(0x08092258, 0x0809225A, 0x0809225D);
    TIME(0x0809225C, 0x08092260, 0x0800035D);
    LaunchOptionsMenu(8);
    TIME(0x08092262, 0x08092262, 0x08092269);
  } else {
    TIME(0x0809223C, 0x0809223E, 0x08092259);
    TIME(0x08092258, 0x0809225A, 0x08092265);
    TIME(0x08092264, 0x08092266, 0x08000301);
    LaunchGameIntro();
  }
  TIME(0x08092268, 0x0809226E, 0x080BCC05, IW);
  TaskDestroy(gCurTask);
  TIME(0x08092270, 0x08092274, BACK);
}

/** Task_NameEntryOpen, 0x0809227C: the panel opens from its middle while the title comes in from the left. */
void Task_NameEntryOpen(void) {
  u8 done = 0;
  struct NameEntryScreen *screen = TASK_DATA(gCurTask);

  NameEntryPanelLines(screen);
  NameEntryScroll(screen);
  if (NameEntryMoveTitle(screen) == 1) done += 1;
  if (NameEntryMovePanel(screen, 0) == 1) done += 1;
  NameEntryShowTitle(screen);
  NameEntryShowBanner(screen);
  NameEntryShowMenu(screen);
  NameEntryShowBlanks(screen);
  NameEntryShowArrows(screen);
  NameEntryShowName(screen);

  gWinRegs[2] = screen->panelTop + (screen->panelTop >> 8) + ((u16)screen->panelHeight >> 8);
  if (done == 2) gCurTask->main = CODE(Task_NameEntryLetters);
}

/** Task_NameEntryMenu, 0x08092308: the menu beside the letters. A does what the word lit says: keeps the name, when
 *  it has a letter that isn't a space, or moves the caret. Up and down light another, and left and right go back to
 *  the letters. */
void Task_NameEntryMenu(void) {
  struct NameEntryScreen *screen = TASK_DATA(gCurTask);

  ROLL_RANDOM();

  NameEntryPanelLines(screen);
  NameEntryScroll(screen);
  if (B_BUTTON & gPressedKeys) {
    m4aSongNumStart(SE_ABORT);
    NameEntryTakeLetter(screen);
  }
  if (L_BUTTON & gPressedKeys) {
    screen->shoulder = MENU_L;
    screen->menu = MENU_L;
    NameEntryMoveCaret(screen);
  }
  if (R_BUTTON & gPressedKeys) {
    screen->shoulder = MENU_R;
    screen->menu = MENU_R;
    NameEntryMoveCaret(screen);
  }
  NameEntryShowLit(screen);
  NameEntryShowTitle(screen);
  NameEntryShowBanner(screen);
  NameEntryShowMenu(screen);
  NameEntryShowBlanks(screen);
  NameEntryShowArrows(screen);
  NameEntryShowName(screen);

  if (A_BUTTON & gPressedKeys) {
    m4aSongNumStart(SE_SELECT);
    switch ((s16)screen->menu) {
      case MENU_KEEP: {
        u8 spaces = 0;
        u8 i;
        for (i = 0; i < screen->count; i++) {
          struct Sprite *s = &screen->name[i];
          if (s->variant == SPACE_VARIANT && s->anim == SPACE_ANIM) spaces++;
        }
        if (screen->count != 0 && spaces < screen->count) {
          gCurTask->main = CODE(Task_NameEntryKeep);
          return;
        }
        break;
      }
      case MENU_L:
        if (screen->caret == 0) {
          screen->caret = 0;
        } else {
          screen->caret -= 1;
        }
        break;
      case MENU_R:
        if (screen->caret == screen->count) {
          screen->caret = screen->count;
        } else {
          screen->caret += 1;
        }
        break;
    }
  }

  if (DPAD_ANY & gRepeatedKeys) {
    m4aSongNumStart(SE_DPAD_SELECT);
    if (DPAD_UP & gRepeatedKeys) {
      if ((s16)screen->menu == MENU_R) {
        screen->menu = MENU_KEEP;
      } else {
        screen->menu += 1;
      }
    }
    if (DPAD_DOWN & gRepeatedKeys) {
      if ((s16)screen->menu == MENU_KEEP) {
        screen->menu = MENU_R;
      } else {
        screen->menu -= 1;
      }
    }
    if (DPAD_LEFT & gRepeatedKeys) {
      bool32 done = FALSE;
      screen->cursorX = CURSOR_RIGHT;
      if (screen->side == 0) RowUp(screen);
      while (!done) {
        if (HoleUnder(screen) == NUM_HOLES) {
          done = TRUE;
        } else {
          done = FALSE;
          screen->cursorX -= LETTER_STEP;
        }
      }
      screen->atEdge = 0;
      gCurTask->main = CODE(Task_NameEntryLetters);
    } else if (DPAD_RIGHT & gRepeatedKeys) {
      bool32 done = FALSE;
      screen->cursorX = CURSOR_LEFT;
      if (screen->side == 1) RowDown(screen);
      while (!done) {
        if (HoleUnder(screen) == NUM_HOLES) {
          done = TRUE;
        } else {
          done = FALSE;
          screen->cursorX += LETTER_STEP;
        }
      }
      screen->atEdge = 0;
      gCurTask->main = CODE(Task_NameEntryLetters);
    } else {
      screen->shoulder = screen->menu;
    }
  }
}

/** Task_NameEntryKeep, 0x08092684: the name goes into the save. */
void Task_NameEntryKeep(void) {
  struct NameEntryScreen *screen = TASK_DATA(gCurTask);
  u8 i;

  NameEntryPanelLines(screen);
  NameEntryScroll(screen);
  NameEntryShowTitle(screen);
  NameEntryShowBanner(screen);
  NameEntryShowMenu(screen);
  NameEntryShowArrows(screen);
  NameEntryShowName(screen);

  for (i = 0; i < screen->count; i++) {
    struct Sprite *s = &screen->name[i];
    gLoadedSaveGame.playerName[i] = (u8)s->variant;
    if (s->anim != sNameEntryLetters.anim) gLoadedSaveGame.playerName[i] += 0x100;
  }
  for (i = screen->count; i < PLAYER_NAME_LENGTH; i++) gLoadedSaveGame.playerName[i] |= PLAYER_NAME_END;
  gCurTask->main = CODE(Task_NameEntryClose);
}

/** Task_NameEntryLetters, 0x08092740: the letters. The d-pad moves the cursor over them, further with L and R held, A
 *  writes the one under it, B takes one away, L and R move the caret, and Start goes to the menu. */
void Task_NameEntryLetters(void) {
  struct NameEntryScreen *screen = TASK_DATA(gCurTask);
  bool32 jumps;
  bool32 left;
  u8 row;
  u32 shoulders;

  ROLL_RANDOM();

  if (B_BUTTON & gPressedKeys) {
    m4aSongNumStart(SE_ABORT);
    NameEntryTakeLetter(screen);
  }
  NameEntryPanelLines(screen);
  NameEntryScroll(screen);
  NameEntryShowTitle(screen);
  NameEntryShowBanner(screen);
  NameEntryShowMenu(screen);
  NameEntryShowBlanks(screen);
  NameEntryShowArrows(screen);
  NameEntryShowName(screen);
  NameEntryShowMore(screen);

  jumps = FALSE;
  if (((L_BUTTON | R_BUTTON) & gInput) == (L_BUTTON | R_BUTTON)) jumps = TRUE;
  if (DPAD_ANY & gRepeatedKeys) {
    if (jumps) {
      left = NameEntryJumpCursor(screen);
    } else {
      m4aSongNumStart(SE_DPAD_SELECT);
      left = NameEntryMoveCursor(screen);
    }
    if (left == TRUE) return;
  }

  row = ((screen->cursorY - CURSOR_TOP) >> 4) + (screen->lettersY >> 4);
  {
    const u8 *rows = &sNameEntryRows[row];
    screen->letter = ((screen->cursorX - CURSOR_LEFT) >> 4) + *rows;
  }
  if (L_BUTTON & gPressedKeys) {
    screen->shoulder = MENU_L;
    NameEntryMoveCaret(screen);
  }
  if (R_BUTTON & gPressedKeys) {
    screen->shoulder = MENU_R;
    NameEntryMoveCaret(screen);
  }
  NameEntryShowCursor(screen);
  NameEntryShowGlow(screen);
  NameEntryGlow(screen);

  if ((A_BUTTON & gPressedKeys) && screen->caret <= PLAYER_NAME_LENGTH) {
    m4aSongNumStart(SE_SELECT);
    if (screen->letter == LETTER_MARK) {
      NameEntryMarkLetter(screen);
    } else if (screen->letter == LETTER_OTHER_MARK) {
      NameEntryOtherMark(screen);
    } else if (screen->caret < PLAYER_NAME_LENGTH) {
      NameEntryWriteLetter(screen);
    }
  }

  shoulders = (L_BUTTON | R_BUTTON) & gInput;
  if (shoulders != (L_BUTTON | R_BUTTON) && shoulders != 0) NameEntryShowLit(screen);
  if (START_BUTTON & gPressedKeys) {
    m4aSongNumStart(SE_SELECT);
    screen->shoulder = 0;
    screen->menu = MENU_KEEP;
    gCurTask->main = CODE(Task_NameEntryMenu);
  }
}

/** NameEntryWriteLetter, 0x08092940: the letter under the cursor written at the caret, which moves on. */
void NameEntryWriteLetter(struct NameEntryScreen *screen) {
  struct Sprite *s = &screen->name[screen->caret];

  screen->caret += 1;
  if (screen->caret > PLAYER_NAME_LENGTH) screen->caret = PLAYER_NAME_LENGTH;
  if ((u32)screen->caret > (u32)screen->count) {
    screen->count += 1;
    if (screen->count > PLAYER_NAME_LENGTH) screen->count = PLAYER_NAME_LENGTH;
  }
  s->anim = sNameEntryLetters.anim;
  s->variant = sNameEntryLetters.variant + screen->letter;
}

/** NameEntryTakeLetter, 0x08092994: the letter at the caret taken away, or the last one when the caret is after it. */
void NameEntryTakeLetter(struct NameEntryScreen *screen) {
  struct Sprite *s;
  u8 i;
  struct Sprite *next;

  screen->blink = 0;

  if (screen->caret != screen->count) {
    for (i = screen->caret; i < screen->count; i++) {
      s = &screen->name[i];
      next = &screen->name[i + 1];
      s->anim = next->anim;
      s->variant = next->variant;
      UpdateSpriteAnimation(s);
    }
  }

  if (screen->caret == screen->count) {
    if (--screen->caret > PLAYER_NAME_LENGTH) screen->caret = 0;
  }

  if (--screen->count > PLAYER_NAME_LENGTH) screen->count = 0;
}

/** NameEntryMarkLetter, 0x08092A0C: the first of the two marks, on the letter before the caret when it's one of those
 *  that take it. */
void NameEntryMarkLetter(struct NameEntryScreen *screen) {
  s32 marked = 0;
  u16 letter = screen->name[screen->caret - 1].variant - sNameEntryLetters.variant;

  if (screen->caret != 0) {
    if ((u32)(u16)(letter - 0xA) <= 5 && screen->name[screen->caret - 1].anim == sNameEntryLetters.anim) {
      screen->letter = letter - 0x19;
      marked = 1;
    } else if ((u32)(u16)(letter - 0x16) <= 4) {
      screen->letter = letter - 0x1F;
      marked = 1;
    } else if ((u32)(u16)(letter - 0x21) <= 3) {
      screen->letter = letter - 0x25;
      marked = 1;
    } else {
      if (letter == 0x25) {
        screen->letter = 0;
        marked = 2;
      } else if ((u32)(u16)(letter - 0x37) <= 4) {
        screen->letter = letter - 0x36;
        marked = 2;
      } else if ((u32)(u16)(letter - 6) <= 4 && screen->name[screen->caret - 1].anim == sNameEntryMoreLetters.anim) {
        screen->letter = letter - 5;
        marked = 2;
      } else if (letter == 2) {
        screen->letter = 0xB;
        marked = 2;
      }
    }
    if (marked == 1) {
      screen->name[screen->caret - 1].variant = screen->letter;
    } else if (marked == 2) {
      screen->name[screen->caret - 1].anim = sNameEntryMoreLetters.anim;
      screen->name[screen->caret - 1].variant = sNameEntryMoreLetters.variant + screen->letter;
    }
  }
}

/** NameEntryOtherMark, 0x08092B34: the other mark, the same way. */
void NameEntryOtherMark(struct NameEntryScreen *screen) {
  s8 marked = 0;
  u16 letter = screen->name[screen->caret - 1].variant - sNameEntryLetters.variant;

  if (screen->caret != 0) {
    if ((u32)(u16)(letter - 0x37) <= 4) {
      screen->letter = letter - 0x31;
      goto mark;
    } else if ((u32)(u16)(letter - 1) <= 4 && screen->name[screen->caret - 1].anim == sNameEntryMoreLetters.anim) {
      screen->letter = letter + 5;
      marked = 1;
    }
    if (marked) {
    mark:
      screen->name[screen->caret - 1].anim = sNameEntryMoreLetters.anim;
      screen->name[screen->caret - 1].variant = sNameEntryMoreLetters.variant + screen->letter;
    }
  }
}

/** NameEntryMoveCursor, 0x08092BD8: the cursor a letter on, past the holes. 1 when it left the letters for the menu. */
bool32 NameEntryMoveCursor(struct NameEntryScreen *screen) {
  if (DPAD_UP & gRepeatedKeys) {
    NameEntryStepRow(screen, 0);
  } else if (DPAD_DOWN & gRepeatedKeys) {
    NameEntryStepRow(screen, 1);
  } else if (DPAD_LEFT & gRepeatedKeys) {
    do {
      if (screen->cursorX == CURSOR_LEFT) {
        if (screen->atEdge == 0) {
          screen->atEdge = 1;
          screen->side = 0;
          gCurTask->main = CODE(Task_NameEntryMenu);
          return TRUE;
        }
      } else {
        screen->atEdge = 0;
        screen->cursorX -= LETTER_STEP;
      }
    } while (!OnLetter(screen));
  } else if (DPAD_RIGHT & gRepeatedKeys) {
    do {
      if (screen->cursorX == CURSOR_RIGHT) {
        if (screen->atEdge == 0) {
          screen->atEdge = 1;
          screen->side = 1;
          gCurTask->main = CODE(Task_NameEntryMenu);
          return TRUE;
        }
      } else {
        screen->atEdge = 0;
        screen->cursorX += LETTER_STEP;
      }
    } while (!OnLetter(screen));
  }
  return FALSE;
}

/** NameEntryJumpCursor, 0x08092D30: the cursor six rows up or down, or to its row's first or last letter. */
bool32 NameEntryJumpCursor(struct NameEntryScreen *screen) {
  bool32 done = FALSE;

  if (DPAD_UP & gRepeatedKeys) {
    screen->lettersY -= 6 * LETTER_STEP;
    if (screen->lettersY <= 0) {
      screen->cursorY = CURSOR_TOP;
      screen->lettersY = 0;
    }
    if (HoleUnder(screen) != NUM_HOLES) NameEntryStepRow(screen, 1);
  } else if (DPAD_DOWN & gRepeatedKeys) {
    screen->lettersY += 6 * LETTER_STEP;
    if (screen->lettersY >= SCROLL_END) {
      screen->cursorY = CURSOR_BOTTOM;
      screen->lettersY = SCROLL_END;
    }
    if (HoleUnder(screen) != NUM_HOLES) NameEntryStepRow(screen, 0);
  } else if (DPAD_LEFT & gRepeatedKeys) {
    screen->cursorX = CURSOR_LEFT;
    while (!done) {
      if (HoleUnder(screen) == NUM_HOLES) {
        done = TRUE;
      } else {
        screen->cursorX += LETTER_STEP;
      }
    }
  } else if (DPAD_RIGHT & gRepeatedKeys) {
    screen->cursorX = CURSOR_RIGHT;
    while (!done) {
      if (HoleUnder(screen) == NUM_HOLES) {
        done = TRUE;
      } else {
        screen->cursorX -= LETTER_STEP;
      }
    }
  }
  return FALSE;
}

/** NameEntryStepRow, 0x08092F58: the cursor up or down to the next letter in its column. */
void NameEntryStepRow(struct NameEntryScreen *screen, u8 down) {
  do {
    if (down == 0) {
      RowUp(screen);
    } else {
      if (screen->cursorY == CURSOR_BOTTOM) {
        s32 y = screen->lettersY;
        if (y == SCROLL_END) {
          screen->cursorY = CURSOR_TOP;
          screen->lettersY = 0;
        } else {
          screen->lettersY += LETTER_STEP;
        }
      } else {
        screen->cursorY += LETTER_STEP;
      }
    }
  } while (!OnLetter(screen));
}

/** NameEntryPanelLines, 0x08093028: where the panel's window starts and ends on each of the screen's lines, its
 *  corners cut, for the H-blank to give the console. */
void NameEntryPanelLines(struct NameEntryScreen *screen) {
  u16 height = screen->panelHeight >> 8;
  u8 top;
  u8 bottom;
  u8 lower;
  u16 x;
  u16 left;
  u16 right;
  u8 i;
  u16 *line;

  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
  top = screen->panelTop >> 8;
  bottom = top + height;
  lower = bottom - 24;
  x = screen->panelX >> 8;
  gHBlankCopyTarget = (void *)0x04000040;
  gHBlankCopySize = 2;
  line = gBgOffsetsHBlankPrimary;
  TIME(0x08093028, 0x0809308A, 0x0809308D, IW, IW, IW, IW, IW, IW, IW, IW);
  for (i = 0; i < DISPLAY_HEIGHT; i++) {
    TIME(0x0809308C, 0x0809308E, i < top ? 0x080930D1 : 0x08093091);
#ifndef MATCHING
    if (i >= top) TIME(0x08093090, 0x08093096, i >= top + 12 ? 0x080930D1 : 0x08093099);
    if (i < top || i >= top + 12) TIME(0x080930D0, 0x080930D6, i < bottom - 12 ? 0x080930FD : 0x080930D9);
    if ((i < top || i >= top + 12) && i >= bottom - 12) TIME(0x080930D8, 0x080930DA, i >= bottom ? 0x080930FD : 0x080930DD);
#endif
    if (i >= top && i < top + 12) {
      left = x + sNameEntryCorners[i - top][0];
      right = x + sNameEntryCorners[i - top][1];
      TIME(0x08093098, 0x080930B4, 0x08093103, ROM, ROM);
    } else if (i >= bottom - 12 && i < bottom) {
      left = x + sNameEntryCorners[i - lower][0];
      right = x + sNameEntryCorners[i - lower][1];
      TIME(0x080930DC, 0x080930FA, 0x08093103, ROM, ROM);
    } else {
      left = x + 30;
      right = x + 211;
      TIME(0x080930FC, 0x08093100, 0x08093103);
    }
    *line++ = right + (left << 8);
    TIME(0x08093102, 0x08093114, i < DISPLAY_HEIGHT - 1 ? 0x0809308D : 0x08093117, (u32)(line - 1));
  }
  TIME(0x08093116, 0x08093124, BACK);
}

/** NameEntryScroll, 0x08093128: the picture behind moves on, and the letters go where the cursor took them. */
void NameEntryScroll(struct NameEntryScreen *screen) {
  screen->behindX -= Q(1);
  screen->behindY += Q(1);
  gBgScrollRegs[0][0] = -I(screen->behindX);
  gBgScrollRegs[0][1] = -I(screen->behindY);
  gBgScrollRegs[1][0] = screen->lettersX + 22;
  gBgScrollRegs[1][1] = screen->lettersY + 36;
  TIME(0x08093128, 0x0809315C, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** NameEntryMovePanel, 0x08093168: the panel a step more open, or shut. 1 once it's all the way. */
s32 NameEntryMovePanel(struct NameEntryScreen *screen, u8 shut) {
  u8 done = 0;
  s32 shift = 11;

  if (shut == 0) {
    if (screen->panelHeight < PANEL_OPEN) {
      screen->panelHeight += Q(16);
      if (screen->panelHeight >= PANEL_OPEN) screen->panelHeight = PANEL_OPEN;
    } else {
      done = 1;
    }
    if (screen->panelTop > PANEL_TOP_OPEN) {
      screen->panelTop -= 1 << shift;
      if (screen->panelTop < PANEL_TOP_OPEN) screen->panelTop = PANEL_TOP_OPEN;
    } else {
      done += 1;
    }
  } else {
    if (screen->panelHeight != 0) {
      screen->panelHeight -= Q(16);
      if (screen->panelHeight >= PANEL_OPEN) screen->panelHeight = 0;
    } else {
      done = 1;
    }
    if (screen->panelTop < PANEL_TOP_SHUT) {
      screen->panelTop += 1 << shift;
      if (screen->panelTop > PANEL_TOP_SHUT) screen->panelTop = PANEL_TOP_SHUT;
    } else {
      done += 1;
    }
  }
  if (done != 2) return 0;
  return 1;
}

/** NameEntryShowGlow, 0x0809321C: the cursor's glow around the letter, at its size of the moment. */
void NameEntryShowGlow(struct NameEntryScreen *screen) {
  struct SpriteTransform *turn = &screen->turn;
  struct Sprite *s = &screen->cursor[1];

  s->x = (s16)screen->cursorX;
  s->y = (s16)screen->cursorY;
  s->frameFlags = 0xE1;
  turn->rotation = 0;
  turn->scaleX = screen->glowX;
  turn->scaleY = screen->glowY;
  turn->x = s->x;
  turn->y = s->y;
  TransformSprite(s, turn);
  DisplaySprite(s);
}

/** NameEntryShowLit, 0x0809325C: the one of the menu's words that's lit. */
void NameEntryShowLit(struct NameEntryScreen *screen) {
  u8 unused[2];
  struct Sprite *s = NULL;
  s32 y;
  u8 shoulder = screen->shoulder;

  unused[0] = 0;
  unused[1] = (u8)(unused[1] + 0xF);

  s = &screen->lit;
  s->x = I(screen->litX) - 1;
  switch (shoulder) {
    case MENU_KEEP:
      y = screen->litY >> 8;
      s->y = (s16)y;
      break;
    case MENU_L:
      y = (screen->litY >> 8) - 15;
      s->y = (s16)y;
      break;
    case MENU_R:
      y = (screen->litY >> 8) - 30;
      s->y = (s16)y;
      break;
  }
  DisplaySprite(s);
}

/** NameEntryShowBlanks, 0x080932B8: a line for each letter not written yet, the caret's going on and off. */
void NameEntryShowBlanks(struct NameEntryScreen *screen) {
  struct Sprite *s;
  u8 i;

  for (i = 0; i < PLAYER_NAME_LENGTH; i++) {
    s = &screen->blank;
    s->x = I(screen->nameX) + i * 8 + i * 4;
    s->y = I(screen->nameY);

    if (i == screen->caret) {
      if ((u32)screen->blink < 40) DisplaySprite(s);
    } else if (i > (u32)screen->caret) {
      DisplaySprite(s);
    }
  }

  if (++screen->blink >= 60) screen->blink = 0;
}

/** NameEntryShowMore, 0x08093318: the arrows that say there are more letters down and up. */
void NameEntryShowMore(struct NameEntryScreen *screen) {
  struct Sprite *s;
  s32 updated = 0;

  s = &screen->more;
  if (screen->lettersY <= 0xF0) {
    s->x = (s16)(screen->moreX >> 8);
    s->y = (screen->moreY >> 8) + 108;
    s->frameFlags |= SPRITE_FLAG_Y_FLIP;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
    updated = 1;
  }
  if (screen->lettersY > 0) {
    s->x = (s16)(screen->moreX >> 8);
    s->y = (s16)(screen->moreY >> 8);
    s->frameFlags &= ~SPRITE_FLAG_Y_FLIP;
    if (updated == 0) UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** Task_NameEntryClose, 0x08093388: the panel shuts. */
void Task_NameEntryClose(void) {
  u8 done = 0;
  struct NameEntryScreen *screen = TASK_DATA(gCurTask);

  NameEntryPanelLines(screen);
  NameEntryScroll(screen);
  if (NameEntryMovePanel(screen, 1) == 1) done = 1;
  NameEntryShowTitle(screen);
  NameEntryShowBanner(screen);
  NameEntryShowMenu(screen);
  NameEntryShowArrows(screen);
  NameEntryShowName(screen);

  gWinRegs[2] = screen->panelTop + (screen->panelTop >> 8) + ((u16)screen->panelHeight >> 8);
  if (done != 0) gCurTask->main = CODE(Task_NameEntryFadeOut);
}

/** NameEntryMoveTitle, 0x080933FC: the title a step on, past its place, back past it, and to it. 1 once it's there. */
bool32 NameEntryMoveTitle(struct NameEntryScreen *screen) {
  s32 step = screen->titleStep;

  screen->titleX += sNameEntryTitleSpeeds[screen->titleStep];
  if (step == 0 && screen->titleX >= Q(10)) {
    screen->titleStep += 1;
  } else if (step == 1 && screen->titleX <= -Q(10)) {
    screen->titleStep += 1;
  } else if (step == 2 && screen->titleX > 0) {
    screen->titleX = 0;
    return TRUE;
  }
  return FALSE;
}

/** NameEntryMoveCaret, 0x08093454: the caret a letter back for L, or on for R. */
void NameEntryMoveCaret(struct NameEntryScreen *screen) {
  if (screen->shoulder == MENU_L) {
    if (screen->caret == 0) {
      screen->caret = 0;
    } else {
      screen->caret -= 1;
    }
  } else if (screen->shoulder == MENU_R) {
    if (screen->caret == screen->count) {
      screen->caret = screen->count;
    } else {
      screen->caret += 1;
    }
  }
}

/** NameEntryShowTitle, 0x08093484: the screen's title. */
void NameEntryShowTitle(struct NameEntryScreen *screen) {
  struct Sprite *s = &screen->title;
  s->x = (s16)(screen->titleX >> 8);
  s->y = (s16)(screen->titleY >> 8);
  TIME(0x08093484, 0x0809349C, 0x080BFFB5, IW, IW, IW, IW);
  DisplaySprite(s);
  TIME(0x0809349E, 0x080934A0, BACK);
}

/** NameEntryShowBanner, 0x080934A4: what the name is written on. */
void NameEntryShowBanner(struct NameEntryScreen *screen) {
  struct Sprite *s = &screen->banner;
  s->x = (s16)(screen->bannerX >> 8);
  s->y = (s16)(screen->bannerY >> 8);
  TIME(0x080934A4, 0x080934BC, 0x080BFFB5, IW, IW, IW, IW);
  DisplaySprite(s);
  TIME(0x080934BE, 0x080934C0, BACK);
}

/** NameEntryShowMenu, 0x080934C4: the menu's words. */
void NameEntryShowMenu(struct NameEntryScreen *screen) {
  struct Sprite *s = &screen->menuWords;
  s->x = (s16)(screen->menuX >> 8);
  s->y = (s16)(screen->menuY >> 8);
  TIME(0x080934C4, 0x080934DC, 0x080BFFB5, IW, IW, IW, IW);
  DisplaySprite(s);
  TIME(0x080934DE, 0x080934E0, BACK);
}

/** NameEntryShowCursor, 0x080934E4: the cursor, and the letter under it over the background's. */
void NameEntryShowCursor(struct NameEntryScreen *screen) {
  struct Sprite *s = &screen->cursor[0];

  s->x = screen->cursorX;
  s->y = screen->cursorY;
  DisplaySprite(s);
  s = &screen->under;
  s->x = screen->cursorX;
  s->y = screen->cursorY;
  s->variant = sNameEntryLetters.variant + screen->letter;
  s->prevVariant = -1;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** NameEntryShowArrows, 0x0809352C: the menu's arrows, one way and the other. */
void NameEntryShowArrows(struct NameEntryScreen *screen) {
  struct Sprite *s = &screen->arrows;

  s->x = I(screen->arrowsX);
  s->y = I(screen->arrowsY) - 15;
  s->frameFlags |= SPRITE_FLAG_X_FLIP;
  TIME(0x0809352C, 0x08093552, 0x080BFFB5, IW, IW, IW, IW, IW, IW);
  DisplaySprite(s);
  s->x = I(screen->arrowsX);
  s->y = I(screen->arrowsY) - 30;
  s->frameFlags &= ~SPRITE_FLAG_X_FLIP;
  TIME(0x08093554, 0x0809356E, 0x080BFFB5, IW, IW, IW, IW, IW, IW);
  DisplaySprite(s);
  TIME(0x08093570, 0x08093574, BACK);
}

/** NameEntryShowName, 0x0809357C: the name's letters so far. */
void NameEntryShowName(struct NameEntryScreen *screen) {
  struct Sprite *s;
  u8 i;

  TIME(0x0809357C, 0x08093582, 0x080935BD);
  TIME(0x080935BC, 0x080935C0, screen->count > 0 ? 0x08093585 : 0x080935C3, IW);
  for (i = 0; i < screen->count; i++) {
    s = &screen->name[i];
    s->x = I(screen->nameX) + i * 8 + i * 4;
    s->y = I(screen->nameY) - 1;
    s->prevVariant = -1;
    TIME(0x08093584, 0x080935AE, 0x080BF0C5, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);
    TIME(0x080935B0, 0x080935B4, 0x080BFFB5);
    DisplaySprite(s);
    TIME(0x080935B6, 0x080935BA, 0x080935BD);
    TIME(0x080935BC, 0x080935C0, i + 1 < screen->count ? 0x08093585 : 0x080935C3, IW);
  }
  TIME(0x080935C2, 0x080935C6, BACK);
}

/** TaskDestructor_NameEntryScreen, 0x080935C8: nothing to give back when the screen ends. */
void TaskDestructor_NameEntryScreen(struct Task *t) {
  TIME(0x080935C8, 0x080935C8, BACK);
}
