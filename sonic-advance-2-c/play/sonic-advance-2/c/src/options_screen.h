// The options' screens, and the two a first start goes through: the language's and the player's name's.
#ifndef OPTIONS_SCREEN_H
#define OPTIONS_SCREEN_H
#include "background.h"
#include "save.h"
#include "screen_fade.h"
#include "sprite.h"

// where sub_806A568 puts a sprite's tiles: with the screen's own, or with those of a menu over it
#define RENDER_TARGET_SCREEN 0
#define RENDER_TARGET_SUB_MENU 1

#define NEW_PROFILE_NAME_MULTIPLAYER 0
#define NEW_PROFILE_NAME_START_GAME 1

// what the name's screen does once a name is given
#define NAME_SCREEN_COMPLETE_ACTION_BACK_TO_OPTIONS 0
#define NAME_SCREEN_COMPLETE_ACTION_MULTIPLAYER 1
#define NAME_SCREEN_COMPLETE_ACTION_START_GAME 2

/** Words or a picture on a screen: its animation, the variant of it, and how many tiles it takes. */
struct ScreenText {
  u16 anim;
  u16 variant;
  u16 tiles;
  u16 filler6;  // as the console's compiler fills every struct to four bytes
};

/** A character of a name: how many tiles it takes, and its animation and variant. */
struct NameCharTile {
  u32 tiles;
  u16 anim;
  u16 variant;
};

struct OptionsScreen;
struct PlayerDataMenu;

struct LanguageScreen {
  /* 0x000 */ struct Sprite headerFooter[2];
  /* 0x060 */ struct Sprite languageOptions[NUM_LANGUAGES];
  /* 0x180 */ struct Sprite optionOutline;
  /* 0x1B0 */ struct Background background;
  /* 0x1F0 */ struct ScreenFade fade;
  /* 0x1FC */ struct OptionsScreen *optionsScreen;
  /* 0x200 */ s8 menuCursor;
  /* 0x201 */ bool8 creatingNewProfile;
};

struct NameInputDisplay {
  /* 0x000 */ struct Sprite displayCursor;
  /* 0x030 */ struct Sprite characterDisplay[PLAYER_NAME_LENGTH];
  /* 0x150 */ u16 unk150;
  /* 0x152 */ u16 cursor;
  /* 0x154 */ u16 buffer[PLAYER_NAME_LENGTH];
};

struct ProfileNameScreen {
  /* 0x000 */ struct Sprite title;
  /* 0x030 */ struct Sprite controls[3];
  /* 0x0C0 */ struct Background background;
  /* 0x100 */ struct Background charMatrixBackground;
  /* 0x140 */ struct ScreenFade fade;
  /* 0x14C */ struct PlayerDataMenu *playerDataMenu;
  /* 0x150 */ struct Sprite focusedCell[2];
  /* 0x1B0 */ struct Sprite scrollArrows[2];
  /* 0x210 */ struct Background charMatrix;
  /* 0x250 */ u16 matrixPageIndex;
  /* 0x252 */ s8 cursorCol;
  /* 0x253 */ s8 cursorRow;
  /* 0x254 */ u8 filler254[4];
  /* 0x258 */ struct NameInputDisplay nameInput;
  /* 0x3B8 */ u16 matrixCursorIndex;
  /* 0x3BA */ u8 language;
  /* 0x3BB */ u8 onCompleteAction;
};

/** Where the next sprite's tiles go, a screen's and a menu's over it. */
extern void *gProfileScreenNextVramAddress;
extern void *gProfileScreenSubMenuNextVramAddress;
#define ResetProfileScreensVram()                       \
  ({                                                    \
    gProfileScreenNextVramAddress = (void *)0x06010000; \
    gProfileScreenSubMenuNextVramAddress = NULL;        \
  })

void CreateNewProfileScreen(void);
void CreateNewProfileNameScreen(s16 mode);
void sub_806A568(struct Sprite *obj, s8 target, u32 size, u16 anim, u32 frameFlags, s16 x, s16 y, u16 oamOrder, u8 variant, u8 palId);
void OptionsInitBackground(struct Background *background, u32 charBlock, u32 screenBlock, u8 tilemapId, u16 width, u16 height,
                           u16 paletteOffset, u8 bgId, u16 scrollX, u16 scrollY);

#endif
