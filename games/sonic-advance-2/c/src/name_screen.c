// The player's name's screen, at a first start and from the options.
#include "core.h"
#include "keys.h"
#include "options_screen.h"
#include "task.h"

#define TM_OPTIONS_ENTER_NAME 135
#define TM_OPTIONS_ENTER_NAME_CHARACTERS 136
#define TM_OPTIONS_TIME_RECORD_BG0 137
// everything on the screen blended towards black
#define BLEND_ALL_DARKEN 0x00FF

// the characters to pick from: 22 rows of 11, 7 rows seen at a time, and beside them a column of controls
#define NAME_CHAR_COLUMNS 11
#define NAME_CHAR_ROWS 22
#define CONTROLS_COLUMN 11
#define CHAR_WIDTH 16
#define CHAR_HEIGHT 16
#define NAME_CHAR_WIDTH 12

extern const struct ScreenText sProfileNameScreenNewTitleText[NUM_LANGUAGES];
extern const struct ScreenText sProfileNameScreenEditTitleText[NUM_LANGUAGES];
extern const struct ScreenText sProfileNameScreenArrowTiles[2];
extern const struct ScreenText sProfileNameScreenEndButtonText[NUM_LANGUAGES];
extern const struct ScreenText sProfileNameScreenScrollArrowTiles[2];

void ProfileNameScreenInitRegisters(s16 language);
void ProfileNameScreenCreateUIBackgrounds(struct ProfileNameScreen *screen);
void ProfileNameScreenCreateUIText(struct ProfileNameScreen *screen);
void ProfileNameScreenCreateUIContextElements(struct ProfileNameScreen *screen);
void ProfileNameScreenCreateInputDisplayUI(struct ProfileNameScreen *screen);
void ProfileNameScreenRenderUI(void);
void Task_ProfileNameScreenFadeIn(void);
void Task_ProfileNameScreenMain(void);
struct NameCharTile sub_806B908(u16 character);

/** CreateNewProfileNameScreen, 0x08063A00: the name's screen with no name yet, at a first start or before a game for
 *  several, as `mode` says. Its characters start at the alphabet's, or at the kana in Japanese. */
void CreateNewProfileNameScreen(s16 mode) {
  struct Task *t = TaskCreate(CODE(Task_ProfileNameScreenFadeIn), sizeof(struct ProfileNameScreen), 0x2000, TASK_RUNS_PAUSED, NULL);
  struct ProfileNameScreen *screen = TASK_DATA(t);
  s16 i;

  screen->playerDataMenu = NULL;
  screen->language = gLoadedSaveGame->language - 1;

  screen->onCompleteAction
      = mode == NEW_PROFILE_NAME_START_GAME ? NAME_SCREEN_COMPLETE_ACTION_START_GAME : NAME_SCREEN_COMPLETE_ACTION_MULTIPLAYER;
  screen->cursorCol = 0;

  if (screen->language == LANG_JAPANESE - 1) {
    screen->matrixCursorIndex = 0;
    screen->cursorRow = 0;
    screen->matrixPageIndex = 0;
  } else {
    screen->matrixCursorIndex = 99;
    screen->cursorRow = 0;
    screen->matrixPageIndex = 99;
  }

  if (screen->language > NUM_LANGUAGES - 1) screen->language = LANG_ENGLISH - 1;

  for (i = 0; i < PLAYER_NAME_LENGTH; i++) screen->nameInput.buffer[i] = PLAYER_NAME_END;

  screen->nameInput.cursor = 0;
  ResetProfileScreensVram();

  ProfileNameScreenInitRegisters(screen->language);
  ProfileNameScreenCreateUIBackgrounds(screen);
  ProfileNameScreenCreateUIText(screen);
  ProfileNameScreenCreateUIContextElements(screen);
  ProfileNameScreenCreateInputDisplayUI(screen);
}

/** ProfileNameScreenInitRegisters, 0x08067420: the display set for the screen, its characters scrolled to the first
 *  ones the language starts at. */
void ProfileNameScreenInitRegisters(s16 language) {
  gDispCnt = 0x1740;
  gBgCntRegs[0] = 0x701;
  gBgCntRegs[1] = 0x9606;
  gBgCntRegs[2] = 0x1F0F;

  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[1][0] = 0xFFE8;

  if (language == LANG_JAPANESE - 1) gBgScrollRegs[1][1] = 0xFFD9;
  else gBgScrollRegs[1][1] = 0x69;

  gBgScrollRegs[2][0] = 0;
  gBgScrollRegs[2][1] = 0;
  gBgScrollRegs[3][0] = 0;
  gBgScrollRegs[3][1] = 0;
}

/** ProfileNameScreenCreateUIBackgrounds, 0x08067484: the start of its fade in, and its three background pictures. */
void ProfileNameScreenCreateUIBackgrounds(struct ProfileNameScreen *screen) {
  struct ScreenFade *fade = &screen->fade;

  fade->window = SCREEN_FADE_USE_WINDOW_0;
  fade->flags = SCREEN_FADE_FLAG_DARKEN | SCREEN_FADE_FLAG_2;
  fade->brightness = 0;
  fade->speed = 0x100;
  fade->bldAlpha = 0;
  fade->bldCnt = BLEND_ALL_DARKEN;

  OptionsInitBackground(&screen->background, 0, 7, TM_OPTIONS_ENTER_NAME, 30, 20, 0, 0, 0, 0);
  OptionsInitBackground(&screen->charMatrixBackground, 3, 31, TM_OPTIONS_TIME_RECORD_BG0, 30, 20, 0, 2, 0, 0);
  OptionsInitBackground(&screen->charMatrix, 1, 22, TM_OPTIONS_ENTER_NAME_CHARACTERS, 22, 44, 0, 1, 0, 0);
}

/** ProfileNameScreenCreateUIText, 0x0806751C: the title, which says whether a name is there already, the two arrows
 *  and the button that ends it. */
void ProfileNameScreenCreateUIText(struct ProfileNameScreen *screen) {
  struct Sprite *title = &screen->title;
  struct Sprite *control = screen->controls;
  u8 *language = &screen->language;
  const struct ScreenText *arrow = sProfileNameScreenArrowTiles;
  const struct ScreenText *endButton = &sProfileNameScreenEndButtonText[*language];
  const struct ScreenText *titleText;

  if (screen->nameInput.cursor > 0) titleText = &sProfileNameScreenEditTitleText[*language];
  else titleText = &sProfileNameScreenNewTitleText[*language];

  sub_806A568(title, RENDER_TARGET_SCREEN, titleText->tiles, titleText->anim, 0x1000, 3, 21, 13, titleText->variant, 0);

  sub_806A568(control, RENDER_TARGET_SCREEN, arrow->tiles, arrow->anim, 0x1000, 219, 112, 13, arrow->variant, 0);
  control++;
  arrow++;
  sub_806A568(control, RENDER_TARGET_SCREEN, arrow->tiles, arrow->anim, 0x1000, 219, 128, 13, arrow->variant, 0);
  control++;
  sub_806A568(control, RENDER_TARGET_SCREEN, endButton->tiles, endButton->anim, 0x1000, 219, 143, 13, endButton->variant, 0);
}

/** ProfileNameScreenCreateUIContextElements, 0x08067610: the frame around the character under the cursor, that
 *  character lit, and the arrows that say there are more above and below. */
void ProfileNameScreenCreateUIContextElements(struct ProfileNameScreen *screen) {
  struct Sprite *focused = screen->focusedCell;
  struct Sprite *arrow = screen->scrollArrows;
  const struct ScreenText *arrowText = sProfileNameScreenScrollArrowTiles;
  struct NameCharTile tile;

  sub_806A568(focused, RENDER_TARGET_SCREEN, 10, 0x3BA, 0x1000, 33, 47, 8, 7, 0);
  focused++;

  tile = sub_806B908(screen->matrixCursorIndex);
  sub_806A568(focused, RENDER_TARGET_SCREEN, tile.tiles, tile.anim, 0x1000, 33, 47, 7, tile.variant, 0);

  sub_806A568(arrow, RENDER_TARGET_SCREEN, arrowText->tiles, arrowText->anim, 0x1000, 8, 44, 13, arrowText->variant, 0);
  arrow++;
  arrowText++;
  sub_806A568(arrow, RENDER_TARGET_SCREEN, arrowText->tiles, arrowText->anim, 0x1000, 8, 130, 13, arrowText->variant, 0);
}

/** ProfileNameScreenCreateInputDisplayUI, 0x08067710: the name so far, a blank for each character not given yet, and
 *  the mark under the next one. */
void ProfileNameScreenCreateInputDisplayUI(struct ProfileNameScreen *screen) {
  struct NameCharTile tile;
  struct Sprite *shown = screen->nameInput.characterDisplay;
  struct Sprite *mark = &screen->nameInput.displayCursor;
  s16 i, x;
  u16 character;
  // (a number of its own, as the console's compiler keeps it)
  u32 y = 22;

  for (i = 0, x = 160; i < PLAYER_NAME_LENGTH; i++, shown++, x += NAME_CHAR_WIDTH) {
    character = screen->nameInput.buffer[i];
    if (character == PLAYER_NAME_END) character = 17;

    tile = sub_806B908(character);
    sub_806A568(shown, RENDER_TARGET_SCREEN, tile.tiles, tile.anim, 0x1000, x, y, 8, tile.variant, 0);
  }

  sub_806A568(mark, RENDER_TARGET_SCREEN, 2, 0x3BA, 0x1000, screen->nameInput.cursor * NAME_CHAR_WIDTH + 161, 21, 5, 6, 0);
}

/** ProfileNameScreenRenderUI, 0x08067F84: the screen drawn: the frame around the character under the cursor and that
 *  character lit, or the frame around a control, the arrows where there are more rows, and the name so far. */
void ProfileNameScreenRenderUI(void) {
  struct ProfileNameScreen *screen = TASK_DATA(gCurTask);
  struct Sprite *title = &screen->title;
  struct Sprite *controls = screen->controls;
  struct Sprite *focused = screen->focusedCell;
  struct Sprite *arrow = screen->scrollArrows;
  struct Sprite *shown = screen->nameInput.characterDisplay;
  struct Sprite *mark = &screen->nameInput.displayCursor;
  struct NameCharTile cursorTile;
  struct NameCharTile tile;
  s16 i;
  u16 *character;

  DisplaySprite(title);
  for (i = 0; i < 3; i++, controls++) DisplaySprite(controls);

  if (screen->cursorCol < CONTROLS_COLUMN) {
    focused->graphics.anim = 0x3BA;
    focused->variant = 7;
    focused->x = screen->cursorCol * CHAR_WIDTH + 32;
    focused->y = screen->cursorRow * CHAR_HEIGHT + 47;
    UpdateSpriteAnimation(focused);
    DisplaySprite(focused);
    focused++;

    screen->matrixCursorIndex = screen->matrixPageIndex + screen->cursorRow * NAME_CHAR_COLUMNS + screen->cursorCol;

    cursorTile = sub_806B908(screen->matrixCursorIndex);
    focused->graphics.anim = cursorTile.anim;
    focused->variant = cursorTile.variant;
    focused->x = screen->cursorCol * CHAR_WIDTH + 32;
    focused->y = screen->cursorRow * CHAR_HEIGHT + 47;
    UpdateSpriteAnimation(focused);
    DisplaySprite(focused);
  } else {
    focused->graphics.anim = 0x3BA;
    focused->variant = 8;
    focused->x = 203;
    focused->y = screen->cursorRow * CHAR_HEIGHT + 39;
    UpdateSpriteAnimation(focused);
    DisplaySprite(focused);
  }

  UpdateSpriteAnimation(arrow);
  arrow++;
  UpdateSpriteAnimation(arrow);

  if (screen->cursorCol < CONTROLS_COLUMN) {
    arrow = screen->scrollArrows;
    if (screen->matrixCursorIndex > NAME_CHAR_COLUMNS - 1) DisplaySprite(arrow);
    arrow++;
    if (screen->matrixCursorIndex < NAME_CHAR_COLUMNS * (NAME_CHAR_ROWS - 1)) DisplaySprite(arrow);
  }

  if (screen->nameInput.cursor < PLAYER_NAME_LENGTH) {
    mark->x = screen->nameInput.cursor * NAME_CHAR_WIDTH + 161;
    DisplaySprite(mark);
  }

  for (i = 0, character = screen->nameInput.buffer; i < PLAYER_NAME_LENGTH && *character != PLAYER_NAME_END;
       i++, shown++, character++) {
    tile = sub_806B908(*character);
    shown->graphics.anim = tile.anim;
    shown->variant = tile.variant;
    UpdateSpriteAnimation(shown);
    DisplaySprite(shown);
  }
}

/** Task_ProfileNameScreenFadeIn, 0x0806B354: the screen as it fades in, then the one that takes the buttons. */
void Task_ProfileNameScreenFadeIn(void) {
  struct ProfileNameScreen *screen = TASK_DATA(gCurTask);
  struct ScreenFade *fade = &screen->fade;

  ProfileNameScreenRenderUI();

  if (UpdateScreenFade(fade)) {
    screen->matrixCursorIndex = 0;
    gCurTask->main = CODE(Task_ProfileNameScreenMain);
  }
}
