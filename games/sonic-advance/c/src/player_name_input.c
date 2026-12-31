// The name entry: the letters to pick from, the cursor over them, and the six letters of the player's name, which the
// save keeps and a game over the link shows the others.
#include "core.h"
#include "division_time.h"
#include "dma.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "time.h"
#include "ui.h"
#include "ui_draw.h"

#define NAME_LENGTH 6
#define LETTERS_ACROSS 10
#define ROWS_SHOWN 6
#define MUS_NAME_ENTRY 48
#define SE_SELECT 106
#define SE_RETURN 107
#define SE_MENU_CURSOR_MOVE 108
#define GAME_MODE_MULTI_PLAYER 2
#define DPAD_RIGHT 0x0010
#define DPAD_LEFT 0x0020
#define DPAD_UP 0x0040
#define DPAD_DOWN 0x0080
#define DPAD_ANY (DPAD_RIGHT | DPAD_LEFT | DPAD_UP | DPAD_DOWN)
#define R_BUTTON 0x0100
#define L_BUTTON 0x0200

// a letter in a background's layout is two entries of two, side by side, the lower two this far after the upper ones,
// and its colours are picked by the entry's highest four bits
#define LOWER_HALF 20
#define NAME_COLOURS 0x1000
#define TYPED_COLOURS 0x2000
// a space's entry, and three of the letters' places that are not letters: a place back, a place on, and the end
#define SPACE_ENTRY 0x20DB
#define CELL_BACK 0x126
#define CELL_FORWARD 0x128
#define CELL_END 0x12A

/** The name entry's task: the cursor's box, the fade, where the cursor is among the letters shown, how the cursor and
 *  the colours move, how far the letters are scrolled, how long each way has been held, the eight pieces of layout to
 *  copy, the name's letters as layout entries, how many there are, and the frames since the last change. */
struct NameEntry {
  /* 0x00 */ union {
    struct UiTurnedText turned;
    struct GameOverB plain;
  } box;
  /* 0x18 */ struct StrcUi_805423C fade;
  /* 0x24 */ s16 column;
  /* 0x26 */ u8 filler26[2];
  /* 0x28 */ s16 row;
  /* 0x2A */ u8 filler2A[2];
  /* 0x2C */ s16 pulse;
  /* 0x2E */ u8 filler2E[2];
  /* 0x30 */ s16 glow;
  /* 0x32 */ u8 filler32[2];
  /* 0x34 */ u16 colours[16];
  /* 0x54 */ s16 scroll;
  /* 0x56 */ u8 filler56[2];
  /* 0x58 */ s16 heldRight;
  /* 0x5A */ u8 filler5A[2];
  /* 0x5C */ s16 heldLeft;
  /* 0x5E */ u8 filler5E[2];
  /* 0x60 */ s16 heldDown;
  /* 0x62 */ u8 filler62[2];
  /* 0x64 */ s16 heldUp;
  /* 0x66 */ u8 filler66[2];
  /* 0x68 */ struct GraphicsData litUpper;
  /* 0x74 */ struct GraphicsData litLower;
  /* 0x80 */ struct GraphicsData unlitUpper;
  /* 0x8C */ struct GraphicsData unlitLower;
  /* 0x98 */ struct GraphicsData nameUpper;
  /* 0xA4 */ struct GraphicsData nameLower;
  /* 0xB0 */ struct GraphicsData scrolledUpper;
  /* 0xBC */ struct GraphicsData scrolledLower;
  /* 0xC8 */ s16 upper[NAME_LENGTH][2];
  /* 0xE0 */ s16 lower[NAME_LENGTH][2];
  /* 0xF8 */ s16 length;
  /* 0xFA */ u8 fillerFA[2];
  /* 0xFC */ s16 frames;
  /* 0xFE */ u8 fillerFE[2];
};

/** A number of the name entry's, read from its task again at each use. */
#define ENTRY(t, type, member) TASK_MEMBER(NameEntry, t, type, member)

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
extern const s16 gSineTable[];
/** The screen's two layouts: its frame, and the letters, with the same letters lit after them. */
extern const u8 gUnknown_0867DC38[];
extern const u8 gUnknown_0867EC38[];
extern const u8 gUnknown_0867F438[];
/** The letters, in the order they are shown, and where each is in the layout, from the space on. */
extern const u8 gUnknown_08681340[];
extern const u16 gUnknown_0868138E[];
/** The cursor's two pictures: over the letters, and over the name. */
extern const u8 gUnknown_08681464[4];
extern const u8 gUnknown_08681468[4];

s32 Div(s32 num, s32 denom);
void m4aSongNumStartOrChange(u16 song);
void m4aMPlayAllStop(void);
void m4aSoundVSyncOff(void);
void m4aSoundVSyncOn(void);
void sub_8052D64(const u8 *text, struct UiTurnedText *box);
void CreateMultiplayerModeSelectScreen(void);
void CreatePlayerDataMenu(void);

void CreatePlayerNameInputMenu(void);
void sub_8058830(void);
void Task_80595DC(void);

/** The colour `at` bytes into the lit letters' own. */
#define GLOW_COLOUR(at) (*(const u16 *)((u32)gUiGraphics[37].palette + (at)))

/** Where background 1's layout is in the video memory, from its start. */
#define LETTERS_LAYOUT ((gBgCntRegs[1] & 0x1F00) << 3)

/** The next piece of layout to copy when the frame is drawn. */
#define COPY_LAYOUT(gfx)                                                  \
  gVramGraphicsCopyQueue[gVramGraphicsCopyQueueIndex] = (gfx);            \
  gVramGraphicsCopyQueueIndex = (gVramGraphicsCopyQueueIndex + 1) % 32u

/** The place in the layout the letter under the cursor has, on the `line`th of the letters' lines. */
#define CELL_ENTRY(line) (u16)(((u16)((line) * 20) + ENTRY(gCurTask, u16, column)) * 2)

/** The place `letter` has in the letters' layout. */
#define LETTER_ENTRY(letter) gUnknown_0868138E[(letter) - ' ']

/** CreatePlayerNameInputMenu, 0x0805832C: the name entry made: its screen, its task, the name the save has put into
 *  layout entries, with a space for every letter that isn't one, the screen's pictures, its fade and its song. */
void CreatePlayerNameInputMenu(void) {
  struct Strc_80528AC gfx;
  struct Task *t = NULL;
  struct UiTurnedText *box;
  struct StrcUi_805423C *fade;
  s32 i;

  gDispCnt = 0x1600; // backgrounds 1 and 2, and the sprites
  gBgCntRegs[1] = 0x1C06;
  gBgCntRegs[2] = 0x1A09;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  gBgScrollRegs[2][0] = 0;
  gBgScrollRegs[2][1] = 0;
  gDispCnt |= 0x2000; // the first window
  gDispCnt |= 0x40; // the sprites' tiles in a row
  gBldRegs.bldCnt = 0x1F;
  gWinRegs[0] = 1;
  gWinRegs[2] = 1;

  sub_80535FC();
  t = TaskCreate(CODE(sub_8058830), sizeof(struct NameEntry), 0x2000, 0, NULL);
  ENTRY(t, s16, column) = 0;
  ENTRY(t, s16, row) = 0;
  ENTRY(t, s16, pulse) = 0;
  ENTRY(t, s16, glow) = 0;
  ENTRY(t, s16, scroll) = 0;
  ENTRY(t, s16, frames) = 0;

  box = &ENTRY(t, struct UiTurnedText, box);
  box->x = 30;
  box->y = 30;
  box->length = 1;
  box->order = 0;
  box->slot = 3;
  box->unk16 = 1;
  box->palette = 0;

  fade = &ENTRY(t, struct StrcUi_805423C, fade);
  fade->unk0 = 0;
  fade->unk2 = 1;
  fade->unk4 = 2;
  fade->unk6 = 0;
  fade->unk8 = 0x100;
  fade->unkA = 1;

  for (i = 0; i < NAME_LENGTH; i++) {
    if (gLoadedSaveGame.playerName[i] >= ' ' && gLoadedSaveGame.playerName[i] <= 0x89) {
      ENTRY(t, s16, upper[i][0]) = LETTER_ENTRY(gLoadedSaveGame.playerName[i]) + NAME_COLOURS + 1;
      ENTRY(t, s16, upper[i][1]) = LETTER_ENTRY(gLoadedSaveGame.playerName[i]) + NAME_COLOURS + 2;
      ENTRY(t, s16, lower[i][0]) = LETTER_ENTRY(gLoadedSaveGame.playerName[i]) + NAME_COLOURS + LOWER_HALF + 1;
      ENTRY(t, s16, lower[i][1]) = LETTER_ENTRY(gLoadedSaveGame.playerName[i]) + NAME_COLOURS + LOWER_HALF + 2;
    } else {
      gLoadedSaveGame.playerName[i] = ' ';
      ENTRY(t, s16, upper[i][0]) = LETTER_ENTRY(gLoadedSaveGame.playerName[i]) + NAME_COLOURS + 1;
      ENTRY(t, s16, upper[i][1]) = LETTER_ENTRY(gLoadedSaveGame.playerName[i]) + NAME_COLOURS + 2;
      ENTRY(t, s16, lower[i][0]) = LETTER_ENTRY(gLoadedSaveGame.playerName[i]) + NAME_COLOURS + LOWER_HALF + 1;
      ENTRY(t, s16, lower[i][1]) = LETTER_ENTRY(gLoadedSaveGame.playerName[i]) + NAME_COLOURS + LOWER_HALF + 2;
    }
  }

  for (i = NAME_LENGTH - 1; i >= 0; i--) {
    if (gLoadedSaveGame.playerName[i] != ' ') {
      break;
    }
  }
  ENTRY(t, s16, length) = i + 1;

  UiGfxStackInit();

  gfx.uiGfxID = 35;
  gfx.unk2B = 0;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x5000;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0;
  gfx.unk29 = 2;
  gfx.layout = gUnknown_0867DC38;
  gfx.layoutSize = 0x500;
  gfx.unk2A = 21;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 36;
  gfx.unk2B = 1;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x2800;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0;
  gfx.unk29 = 1;
  gfx.layout = gUnknown_0867EC38;
  gfx.layoutSize = 0x800;
  gfx.unk2A = 21;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 37;
  gfx.unk2B = 1;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 2;
  gfx.unk29 = 1;
  gfx.unk2A = 4;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = 38;
  gfx.unk2B = 3;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x100;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0;
  gfx.vramC = (u8 *)OBJ_VRAM0 + 0x2000;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  sub_805423C(fade);
  m4aSongNumStartOrChange(MUS_NAME_ENTRY);
}

/** sub_8058830, 0x080587FC: the name entry on each frame: the cursor moved among the letters, or held to go on moving,
 *  the letter picked put in the name, one taken off or the name left, the cursor's pulse and the colours' glow, and the
 *  pieces of the layouts that changed copied. */
void sub_8058830(void) {
  struct Strc_80528AC gfx;
  struct StrcUi_805423C *fade;
  struct UiTurnedText *box;
  struct GraphicsData *copy;
  s16 column, row, scroll;
  u16 i, place;
  u32 glow;
  u32 pressed = gPressedKeys;

  fade = &ENTRY(gCurTask, struct StrcUi_805423C, fade);

  ENTRY(gCurTask, s16, pulse)++;
  if (ENTRY(gCurTask, s16, pulse) > 32) {
    ENTRY(gCurTask, s16, pulse) = 0;
  }
  ENTRY(gCurTask, s16, glow)++;
  if (ENTRY(gCurTask, s16, glow) > 46) {
    ENTRY(gCurTask, s16, glow) = 0;
  }

  if (++ENTRY(gCurTask, s16, frames) < 60) {
    sub_805423C(fade);
  } else {
    ENTRY(gCurTask, s16, frames) = 60;
  }

  if (gInput & DPAD_RIGHT) {
    ENTRY(gCurTask, s16, heldRight)++;
  } else {
    ENTRY(gCurTask, s16, heldRight) = 0;
  }
  if (gInput & DPAD_LEFT) {
    ENTRY(gCurTask, s16, heldLeft)++;
  } else {
    ENTRY(gCurTask, s16, heldLeft) = 0;
  }
  if (gInput & DPAD_UP) {
    ENTRY(gCurTask, s16, heldUp)++;
  } else {
    ENTRY(gCurTask, s16, heldUp) = 0;
  }
  if (gInput & DPAD_DOWN) {
    ENTRY(gCurTask, s16, heldDown)++;
  } else {
    ENTRY(gCurTask, s16, heldDown) = 0;
  }

  column = ENTRY(gCurTask, s16, column);
  row = ENTRY(gCurTask, s16, row);
  scroll = ENTRY(gCurTask, s16, scroll);

  if ((gPressedKeys & DPAD_RIGHT) || ENTRY(gCurTask, s16, heldRight) > 15) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    ENTRY(gCurTask, s16, heldRight) -= 5;
    ENTRY(gCurTask, s16, column)++;
    if (ENTRY(gCurTask, s16, column) > LETTERS_ACROSS - 1) {
      ENTRY(gCurTask, s16, column) = 0;
    }
    pressed |= DPAD_RIGHT;
  } else if ((gPressedKeys & DPAD_LEFT) || ENTRY(gCurTask, s16, heldLeft) > 15) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    ENTRY(gCurTask, s16, heldLeft) -= 5;
    ENTRY(gCurTask, s16, column)--;
    if (ENTRY(gCurTask, s16, column) < 0) {
      ENTRY(gCurTask, s16, column) = LETTERS_ACROSS - 1;
    }
    pressed |= DPAD_LEFT;
  }

  if ((gPressedKeys & DPAD_DOWN) || ENTRY(gCurTask, s16, heldDown) > 15) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    ENTRY(gCurTask, s16, heldDown) -= 5;
    ENTRY(gCurTask, s16, row)++;
    if (ENTRY(gCurTask, s16, row) > ROWS_SHOWN - 1) {
      ENTRY(gCurTask, s16, row) = ROWS_SHOWN - 1;
      ENTRY(gCurTask, s16, scroll)++;
      if (ENTRY(gCurTask, s16, scroll) > 2) {
        ENTRY(gCurTask, s16, row) = 0;
        ENTRY(gCurTask, s16, scroll) = 0;
      }
    }
    pressed |= DPAD_DOWN;
  } else if ((gPressedKeys & DPAD_UP) || ENTRY(gCurTask, s16, heldUp) > 15) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    ENTRY(gCurTask, s16, heldUp) -= 5;
    ENTRY(gCurTask, s16, row)--;
    if (ENTRY(gCurTask, s16, row) < 0) {
      ENTRY(gCurTask, s16, row) = 0;
      ENTRY(gCurTask, s16, scroll)--;
      if (ENTRY(gCurTask, s16, scroll) < 0) {
        ENTRY(gCurTask, s16, row) = ROWS_SHOWN - 1;
        ENTRY(gCurTask, s16, scroll) = 2;
      }
    }
    pressed |= DPAD_UP;
  }

  box = &ENTRY(gCurTask, struct UiTurnedText, box);
  if (ENTRY(gCurTask, s16, pulse) < 16) {
    box->scaleX = (16 - ENTRY(gCurTask, s16, pulse)) * 6 + 0x100;
    box->scaleY = (16 - ENTRY(gCurTask, s16, pulse)) * 6 + 0x100;
  } else {
    box->scaleX = (ENTRY(gCurTask, s16, pulse) - 15) * 6 + 0x100;
    box->scaleY = (ENTRY(gCurTask, s16, pulse) - 15) * 6 + 0x100;
  }
  box->x = ENTRY(gCurTask, u16, column) * 16 + 32;
  box->y = ENTRY(gCurTask, u16, row) * 16 + 40;
  box->x -= ((u16)box->scaleX - 240) >> 7;
  box->y -= ((u16)box->scaleY - 240) >> 7;
  box->rotation = 0;
  box->set = 2;
  sub_8052D64(gUnknown_08681464, box);

  // the letter the cursor leaves goes back to its own colours
  if ((gPrevInput | pressed) & (A_BUTTON | START_BUTTON | DPAD_ANY)) {
    u32 upper, lower;

    copy = &ENTRY(gCurTask, struct GraphicsData, unlitUpper);
    upper = column * 4 + 10;
    upper += (row + scroll) << 7;
    upper &= 0x7FF;
    copy->dest = (void *)upper;
    copy->src = &gUnknown_0867EC38[upper & 0x3FF];
    upper += VRAM;
    upper += LETTERS_LAYOUT;
    copy->dest = (void *)upper;
    copy->size = 4;
    COPY_LAYOUT(copy);

    copy = &ENTRY(gCurTask, struct GraphicsData, unlitLower);
    lower = column * 4 + 74;
    lower += (row + scroll) << 7;
    lower &= 0x7FF;
    copy->dest = (void *)lower;
    copy->src = &gUnknown_0867EC38[lower & 0x3FF];
    lower += VRAM;
    lower += LETTERS_LAYOUT;
    copy->dest = (void *)lower;
    copy->size = 4;
    COPY_LAYOUT(copy);
  }

  i = ENTRY(gCurTask, u16, row) + ENTRY(gCurTask, u16, scroll);
  i &= 7;
  i = CELL_ENTRY(i);

  // the one it's over is lit
  if (gPressedKeys == 0 && ENTRY(gCurTask, s16, length) < NAME_LENGTH) {
    u32 upper, lower;

    copy = &ENTRY(gCurTask, struct GraphicsData, litUpper);
    copy->dest = (void *)10;
    upper = ENTRY(gCurTask, s16, column) * 4 + (u32)copy->dest;
    copy->dest = (void *)upper;
    upper += (ENTRY(gCurTask, s16, row) + ENTRY(gCurTask, s16, scroll)) << 7;
    upper &= 0x7FF;
    copy->dest = (void *)upper;
    copy->src = &gUnknown_0867F438[upper & 0x3FF];
    upper += VRAM;
    upper += LETTERS_LAYOUT;
    copy->dest = (void *)upper;
    copy->size = 4;
    COPY_LAYOUT(copy);

    copy = &ENTRY(gCurTask, struct GraphicsData, litLower);
    copy->dest = (void *)74;
    lower = ENTRY(gCurTask, s16, column) * 4 + (u32)copy->dest;
    copy->dest = (void *)lower;
    lower += (ENTRY(gCurTask, s16, row) + ENTRY(gCurTask, s16, scroll)) << 7;
    lower &= 0x7FF;
    copy->dest = (void *)lower;
    copy->src = &gUnknown_0867F438[lower & 0x3FF];
    lower += VRAM;
    lower += LETTERS_LAYOUT;
    copy->dest = (void *)lower;
    copy->size = 4;
    COPY_LAYOUT(copy);
  }

  if (gPressedKeys & (L_BUTTON | R_BUTTON)) {
    if (gPressedKeys & L_BUTTON) {
      if (ENTRY(gCurTask, s16, length) != 0) {
        ENTRY(gCurTask, s16, length)--;
      }
    } else {
      if (ENTRY(gCurTask, s16, length) < NAME_LENGTH - 1) {
        ENTRY(gCurTask, s16, length)++;
      }
    }
  }

  if ((gPressedKeys & A_BUTTON) && !(gPressedKeys & B_BUTTON)) {
    if (i == CELL_BACK) {
      if (ENTRY(gCurTask, s16, length) != 0) {
        ENTRY(gCurTask, s16, length)--;
      }
    } else if (i == CELL_FORWARD) {
      if (ENTRY(gCurTask, s16, length) < NAME_LENGTH) {
        ENTRY(gCurTask, s16, length)++;
      }
    } else if (i == CELL_END) {
      u8 named = FALSE;

      // a name of spaces alone isn't taken
      for (i = 0; i < NAME_LENGTH; i++) {
        if (ENTRY(gCurTask, s16, upper[i][0]) - NAME_COLOURS != SPACE_ENTRY - NAME_COLOURS) {
          named |= TRUE;
        }
      }
      if (named) {
        fade->unk6 = 0;
        fade->unk4 = 1;
        ENTRY(gCurTask, s16, frames) = 0;
        gCurTask->main = CODE(Task_80595DC);
      }
    } else {
      if (ENTRY(gCurTask, s16, length) < NAME_LENGTH) {
        place = ENTRY(gCurTask, u16, length);
        ENTRY(gCurTask, s16, length) = place + 1;
        ENTRY(gCurTask, s16, upper[place][0]) = i + TYPED_COLOURS + 1;
        ENTRY(gCurTask, s16, upper[place][1]) = i + TYPED_COLOURS + 2;
        ENTRY(gCurTask, s16, lower[place][0]) = i + TYPED_COLOURS + LOWER_HALF + 1;
        ENTRY(gCurTask, s16, lower[place][1]) = i + TYPED_COLOURS + LOWER_HALF + 2;
      }
    }
    m4aSongNumStart(SE_SELECT);
  }

  // Start, or a name with no room left, takes the cursor to the end
  if ((gPressedKeys & START_BUTTON) || ((gPressedKeys & A_BUTTON) && ENTRY(gCurTask, s16, length) == NAME_LENGTH)) {
    i = ENTRY(gCurTask, s16, scroll) & 7;

    if (i < 2) {
      ENTRY(gCurTask, s16, scroll) = 2;
      ENTRY(gCurTask, s16, column) = LETTERS_ACROSS - 1;
      ENTRY(gCurTask, s16, row) = ROWS_SHOWN - 1;
    } else {
      ENTRY(gCurTask, s16, column) = LETTERS_ACROSS - 1;
      ENTRY(gCurTask, s16, row) = 7 - i;
    }
  }

  // B takes off the letter before the cursor, and those after it move back
  if ((gPressedKeys & (A_BUTTON | B_BUTTON)) == B_BUTTON) {
    if (ENTRY(gCurTask, s16, length) > 0) {
      ENTRY(gCurTask, s16, length)--;
      for (i = ENTRY(gCurTask, s16, length); i < NAME_LENGTH - 1; i++) {
        ENTRY(gCurTask, s16, upper[i][0]) = ENTRY(gCurTask, s16, upper[i + 1][0]);
        ENTRY(gCurTask, s16, upper[i][1]) = ENTRY(gCurTask, s16, upper[i + 1][1]);
        ENTRY(gCurTask, s16, lower[i][0]) = ENTRY(gCurTask, s16, lower[i + 1][0]);
        ENTRY(gCurTask, s16, lower[i][1]) = ENTRY(gCurTask, s16, lower[i + 1][1]);
      }
      ENTRY(gCurTask, s16, upper[i][0]) = SPACE_ENTRY;
      ENTRY(gCurTask, s16, upper[i][1]) = SPACE_ENTRY + 1;
      ENTRY(gCurTask, s16, lower[i][0]) = SPACE_ENTRY + LOWER_HALF;
      ENTRY(gCurTask, s16, lower[i][1]) = SPACE_ENTRY + LOWER_HALF + 1;
      m4aSongNumStart(SE_RETURN);
    }
  }

  UiGfxStackInit();

  // the lit letter's colours glow, brighter and darker again
  if (ENTRY(gCurTask, s16, glow) < 23) {
    glow = ((23 - ENTRY(gCurTask, s16, glow)) * 32) / 23;
  } else {
    glow = ((ENTRY(gCurTask, s16, glow) - 23) * 32) / 23;
  }
  glow = 31 - (gSineTable[glow * 32 / 60] >> 7);
  if (glow > 31) {
    glow = 31;
  }
  for (i = 0; i < 16; i++) {
    u32 at = i * sizeof(u16);

    ENTRY(gCurTask, u16, colours[i]) = (Div(((GLOW_COLOUR(at) & 0x7C00) >> 10) * glow, 32) << 10) +
                                       (Div(((GLOW_COLOUR(at) & 0x3E0) >> 5) * glow, 32) << 5) +
                                       Div((GLOW_COLOUR(at) & 0x1F) * glow, 32);
  }

  gfx.uiGfxID = 37;
  gfx.unk2B = 1;
  gfx.palette = &ENTRY(gCurTask, u16, colours[0]);
  gfx.paletteSize = 0x20;
  gfx.unk28 = 1;
  gfx.unk29 = 1;
  gfx.unk2A = 4;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  sub_80528AC(&gfx);

  // the mark under the name's next letter, unless the cursor is over the end
  {
    u16 length = ENTRY(gCurTask, u16, length);

    if ((s16)length < NAME_LENGTH) {
      i = ENTRY(gCurTask, u16, row) + ENTRY(gCurTask, u16, scroll);
      i &= 7;
      if (CELL_ENTRY(i) != CELL_END) {
        box = &ENTRY(gCurTask, struct UiTurnedText, box);
        box->x = length * 16 + 120;
        if (ENTRY(gCurTask, s16, pulse) > 16) {
          box->y = 13 - ((16 - ENTRY(gCurTask, s16, pulse)) >> 2);
        } else {
          box->y = 13 - ((ENTRY(gCurTask, s16, pulse) - 16) >> 2);
        }
        sub_805321C(gUnknown_08681468, (struct GameOverB *)box);
      }
    }
  }

  // the name, over the letters, wherever they are scrolled to
  {
    u32 upper, lower;

    copy = &ENTRY(gCurTask, struct GraphicsData, nameUpper);
    copy->src = &ENTRY(gCurTask, s16, upper[0][0]);
    copy->dest = (void *)30;
    upper = ((ENTRY(gCurTask, s16, scroll) - 2) << 7) + (u32)copy->dest;
    upper &= 0x7FF;
    copy->dest = (void *)upper;
    upper += VRAM;
    upper += LETTERS_LAYOUT;
    copy->dest = (void *)upper;
    copy->size = 24;
    COPY_LAYOUT(copy);

    copy = &ENTRY(gCurTask, struct GraphicsData, nameLower);
    copy->src = &ENTRY(gCurTask, s16, lower[0][0]);
    copy->dest = (void *)94;
    lower = ((ENTRY(gCurTask, s16, scroll) - 2) << 7) + (u32)copy->dest;
    lower &= 0x7FF;
    copy->dest = (void *)lower;
    lower += VRAM;
    lower += LETTERS_LAYOUT;
    copy->dest = (void *)lower;
    copy->size = 24;
    COPY_LAYOUT(copy);
  }

  // where it was before they scrolled gets its own layout back
  if (scroll != ENTRY(gCurTask, s16, scroll)) {
    u32 upper, lower;

    copy = &ENTRY(gCurTask, struct GraphicsData, scrolledUpper);
    copy->src = &gUnknown_0867EC38[(((scroll + 6) << 7) & 0x7FF) + 30];
    upper = ((scroll - 2) << 7) + 30;
    upper &= 0x7FF;
    copy->dest = (void *)upper;
    upper += VRAM;
    upper += LETTERS_LAYOUT;
    copy->dest = (void *)upper;
    copy->size = 24;
    COPY_LAYOUT(copy);

    copy = &ENTRY(gCurTask, struct GraphicsData, scrolledLower);
    if (ENTRY(gCurTask, s16, row) == 0) {
      copy->src = (void *)(((scroll - 2) << 7) + 64);
    } else {
      copy->src = (void *)(((scroll + 6) << 7) + 64);
    }
    copy->src = &gUnknown_0867EC38[((u32)copy->src & 0x7FF) + 30];
    lower = (scroll << 7) - 162;
    lower &= 0x7FF;
    copy->dest = (void *)lower;
    lower += VRAM;
    lower += LETTERS_LAYOUT;
    copy->dest = (void *)lower;
    copy->size = 24;
    COPY_LAYOUT(copy);
  }

  gBgScrollRegs[1][1] = (ENTRY(gCurTask, u16, scroll) * 16 - 48) & 0x1FF;
}

/** Task_80595DC, 0x080595A8: the name entry left: it fades out for a second, the name goes into the save, which is
 *  written if it changed, and the screen before comes back. */
void Task_80595DC(void) {
  u32 entry;
  u32 i, letter;
  bool32 changed = FALSE;

  TIME(0x080595A8, 0x080595C2, 0x08054209, IW, IW);
  sub_805423C(&ENTRY(gCurTask, struct StrcUi_805423C, fade));

  ENTRY(gCurTask, s16, frames)++;
  TIME(0x080595C4, 0x080595E0, ENTRY(gCurTask, s16, frames) > 60 ? 0x080595E5 : 0x080595E3, IW, IW, IW, IW, IW, IW, IW);
  if (ENTRY(gCurTask, s16, frames) > 60) {
    for (i = 0; i < NAME_LENGTH; i++) {
      entry = ENTRY(gCurTask, s16, upper[i][0]) - (TYPED_COLOURS + 1);
      TIME(i == 0 ? 0x080595E4 : 0x080595EE, 0x0805960A, 0x080999E9, IW, IW, IW);
#ifndef MATCHING
      UdivsiTime(entry, 40);
      TIME(0x0805960C, 0x08059618, 0x08099A61);
      UmodsiTime(entry, 40);
#endif
      letter = (entry / 40) * LETTERS_ACROSS + (entry % 40) / 2;

      TIME(0x0805961A, 0x0805962C, gLoadedSaveGame.playerName[i] != gUnknown_08681340[letter] ? 0x0805962F : 0x08059633, ROM,
           IW);
      if (gLoadedSaveGame.playerName[i] != gUnknown_08681340[letter]) {
        changed = TRUE;
        gLoadedSaveGame.playerName[i] = gUnknown_08681340[letter];
        TIME(0x0805962E, 0x08059630, 0x08059633, IW);
      }
      TIME(0x08059632, 0x08059636, i + 1 < NAME_LENGTH ? 0x080595EF : 0x08059639);
    }

    TIME(0x08059638, 0x0805963A, changed ? 0x0805963D : 0x0805970D);
    if (changed) {
      u16 irqEnable;
      // each held as a word, as the compiler holds them, which its debugging records then place
      u32 irqMasterEnable, dispStat;

      gLoadedSaveGame.unk4 = gFrameCount;
      TIME(0x0805963C, 0x08059646, 0x08097919, IW, IW);
      m4aMPlayAllStop();
      TIME(0x08059648, 0x0805964A, 0x08097DE9);
      m4aSoundVSyncOff();

      gFlags |= FLAGS_8000;
      irqEnable = REG_READ16(REG_IE);
      irqMasterEnable = REG_READ16(REG_IME);
      // (for the console's time: the instructions before DISPSTAT's read, whose H-blank bit the time decides)
      TIME(0x0805964C, 0x08059666, 0x08059669, IW, 0x04000200, 0x04000208);
      dispStat = REG_READ16(REG_DISPSTAT);
      REG_WRITE16(REG_IE, 0);
      REG_READ16(REG_IE);
      REG_WRITE16(REG_IME, 0);
      REG_READ16(REG_IME);
      REG_WRITE16(REG_DISPSTAT, 0);
      REG_READ16(REG_DISPSTAT);

      gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
      DMA_SLOW_STOP(0);
      DMA_SLOW_STOP(1);
      DMA_SLOW_STOP(2);
      DMA_SLOW_STOP(3);
      TIME(0x08059668, 0x080596E6, 0x08012D4D, 0x04000004, 0x04000200, 0x04000200, 0x04000208, 0x04000208, 0x04000004,
           0x04000004, IW, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA,
           0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6,
           0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2,
           0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE);
      WriteSaveGame();

      REG_WRITE16(REG_IE, irqEnable);
      REG_READ16(REG_IE);
      REG_WRITE16(REG_IME, irqMasterEnable);
      REG_READ16(REG_IME);
      REG_WRITE16(REG_DISPSTAT, dispStat);
      REG_READ16(REG_DISPSTAT);

      TIME(0x080596E8, 0x080596FE, 0x08097E65, 0x04000200, 0x04000200, 0x04000208, 0x04000208, 0x04000004, 0x04000004);
      m4aSoundVSyncOn();
      gFlags &= ~FLAGS_8000;
      TIME(0x08059700, 0x0805970A, 0x0805970D, IW, IW);
    }

    TIME(0x0805970C, 0x08059712, 0x08001621, IW);
    TaskDestroy(gCurTask);

    gBgSprites_Unknown1[1] = 0;
    gBgSprites_Unknown2[1][0] = 0;
    gBgSprites_Unknown2[1][1] = 0;
    gBgSprites_Unknown2[1][2] = -1;
    gBgSprites_Unknown2[1][3] = 0x20;
    gBgSprites_Unknown1[2] = 0;
    gBgSprites_Unknown2[2][0] = 0;
    gBgSprites_Unknown2[2][1] = 0;
    gBgSprites_Unknown2[2][2] = -1;
    gBgSprites_Unknown2[2][3] = 0x20;

    TIME(0x08059714, 0x0805973C, gGameMode == GAME_MODE_MULTI_PLAYER ? 0x0805973F : 0x08059795, IW, IW, IW, IW, IW, IW, IW,
         IW, IW, IW, IW);
    if (gGameMode == GAME_MODE_MULTI_PLAYER) {
      TIME(0x0805973E, 0x08059740, 0x0800E471);
      CreateMultiplayerModeSelectScreen();
      TIME(0x08059742, 0x08059742, 0x08059799);
    } else {
      TIME(0x08059794, 0x08059796, 0x0801175D);
      CreatePlayerDataMenu();
    }
  } else {
    TIME(0x080595E2, 0x080595E2, 0x08059799);
  }
  TIME(0x08059798, 0x080597A6, BACK);
}
