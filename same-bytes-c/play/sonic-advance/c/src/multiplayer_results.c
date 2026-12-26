// The menu of a multiplayer game over several cartridges: a race or a Chao Hunt, one line each, which the first console
// picks for all of them.
#include "core.h"
#include "background.h"
#include "multiplayer.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"

void Task_801874C(void);
void LinkCommunicationError(void);
void CreateCharacterSelectionScreen(u8 selectedCharacter);
void m4aSongNumStartOrChange(u16 song);

extern u8 gMultiplayerConnections;

#define SONG_MULTIPLAYER_MENU 6
#define SE_SELECT 106
#define SE_MENU_CURSOR_MOVE 108
#define DPAD_UP 0x0040
#define DPAD_DOWN 0x0080
#define NUM_LANGUAGES 2
#define NUM_MODES 2
#define ANIM_BLACK_RECT 860
#define ANIM_WAIT 903
#define TILEMAP_MODE_MENU 84
/** How many frames in a row a console can miss before the game says the link is broken. */
#define MAX_MISSED_FRAMES 180

#define GAME_MODE_RACE 2
#define GAME_MODE_CHAO_HUNT 4

/** What the menu's packets say: the line picked so far, and that it's the one. */
#define PACKET_CHOOSING 0x30
#define PACKET_CHOSEN 0x31

#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)

/** The menu's task: its background, the words that run across the line picked, the black behind them, the sign the
 *  other consoles wait with, how far the words have run, the line, and whether it's been picked. */
struct ModeMenu {
  /* 0x000 */ struct Background bg;
  /* 0x040 */ struct Sprite words;
  /* 0x070 */ struct Sprite band;
  /* 0x0A0 */ u8 fillerA0[0x120];
  /* 0x1C0 */ struct Sprite wait;
  /* 0x1F0 */ u8 filler1F0[0xC];
  /* 0x1FC */ s32 qRun;
  /* 0x200 */ u16 unk200;
  /* 0x202 */ u8 unk202;
  /* 0x203 */ u8 line;
  /* 0x204 */ u8 filler204[0xF];
  /* 0x213 */ u8 picked;
  /* 0x214 */ u8 filler214[8];
};

/** The words' animation in each language, and how wide each line's are in it. */
extern const u16 gUnknown_080B8490[NUM_LANGUAGES];
extern const u8 gUnknown_080B8494[NUM_LANGUAGES][NUM_MODES];

/** sub_8018538, 0x080184EC: the menu's screen and song, and its task with its three sprites and its background. */
void sub_8018538(void) {
  struct ModeMenu *menu;
  struct Sprite *s;

  gMultiplayerMissingHeartbeats[3] = 0;
  gMultiplayerMissingHeartbeats[2] = 0;
  gMultiplayerMissingHeartbeats[1] = 0;
  gMultiplayerMissingHeartbeats[0] = 0;
  gDispCnt = 0x1141;
  gBgCntRegs[0] = 0x1E03;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;

  menu = TASK_DATA(TaskCreate(CODE(Task_801874C), sizeof(struct ModeMenu), 0x2000, 0, NULL));
  menu->unk200 = 0;
  menu->line = 0;
  menu->qRun = 0;
  menu->picked = 0;

  s = &menu->words;
  s->x = 232;
  s->y = 64;
  s->graphics.dest = (void *)OBJ_VRAM0;
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_080B8490[gLoadedSaveGame.uiLanguage];
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);

  s = &menu->band;
  s->x = 0;
  s->y = 64;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2C0);
  s->oamFlags = SPRITE_OAM_ORDER(16);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_BLACK_RECT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);

  s = &menu->wait;
  s->x = 120;
  s->y = 80;
  s->graphics.dest = (u8 *)menu->band.graphics.dest + 0x180;
  s->oamFlags = SPRITE_OAM_ORDER(2);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_WAIT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);

  menu->bg.graphics.dest = (void *)VRAM;
  menu->bg.graphics.anim = 0;
  menu->bg.layoutVram = (u16 *)(VRAM + 0xF000);
  menu->bg.unk18 = 0;
  menu->bg.unk1A = 0;
  menu->bg.tilemapId = gLoadedSaveGame.uiLanguage + TILEMAP_MODE_MENU;
  menu->bg.unk1E = 0;
  menu->bg.unk20 = 0;
  menu->bg.unk22 = 0;
  menu->bg.unk24 = 0;
  menu->bg.targetTilesX = 30;
  menu->bg.targetTilesY = 20;
  menu->bg.paletteOffset = 0;
  menu->bg.flags = 0;
  DrawBackground(&menu->bg);
  m4aSongNumStartOrChange(SONG_MULTIPLAYER_MENU);
}

/** Task_801874C, 0x08018700: the menu. The first console moves between the two lines and picks one once every console
 *  is here, and the others follow what it sends. The line picked opens the character select, on a character at
 *  random. A console not heard from for three seconds ends it all with the link's error. */
void Task_801874C(void) {
  struct ModeMenu *menu = TASK_DATA(gCurTask);
  struct Sprite *s;
  s32 offset;
  u32 id;
  u32 i;
  bool32 ready;
  u8 width;

  if (gGameMode > 1) {
    for (id = 0; id < MAX_PLAYERS && (gMultiplayerConnections >> id) & 1; id++) {
      if (!(gMultiSioStatusFlags & SIO_RECEIVED(id))) {
        if (gMultiplayerMissingHeartbeats[id]++ > MAX_MISSED_FRAMES) {
          TasksDestroyInPriorityRange(0, 0xFFFF);
          gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
          gBgSpritesCount = 0;
          gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
          LinkCommunicationError();
          return;
        }
      } else {
        gMultiplayerMissingHeartbeats[id] = 0;
      }
    }
  }

  if (gSioRecv[0].menu.kind == PACKET_CHOOSING) {
    if (menu->line != gSioRecv[0].menu.value) {
      m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      if (!(gMultiSioStatusFlags & SIO_PARENT)) {
        menu->line = gSioRecv[0].menu.value;
      }
    }
  } else if (gSioRecv[0].menu.kind == PACKET_CHOSEN) {
    if (menu->line != gSioRecv[0].menu.value) {
      m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      menu->line = gSioRecv[0].menu.value;
    }
    m4aSongNumStart(SE_SELECT);

    if (menu->line == 0) {
      gGameMode = GAME_MODE_RACE;
      TaskDestroy(gCurTask);
      CreateCharacterSelectionScreen((PseudoRandom32() + SIO_ID()) % NUM_CHARACTERS);
    } else {
      gGameMode = GAME_MODE_CHAO_HUNT;
      TaskDestroy(gCurTask);
      CreateCharacterSelectionScreen((PseudoRandom32() + SIO_ID()) % NUM_CHARACTERS);
    }
    return;
  }

  if (gMultiSioStatusFlags & SIO_PARENT) {
    s32 kind;
    u8 picked;

    ready = TRUE;
    kind = PACKET_CHOOSING;
    gSioSend.menu.kind = kind;
#ifdef MATCHING
    {
      // r2 kept busy here, so the original's compiler works through r0, r1 and r3 in the rest of the menu, as it did
      register u32 held asm("r2");
      asm("" : "=r"(held));
      picked = menu->picked;
      asm("" : : "r"(held));
    }
#else
    picked = menu->picked;
#endif
    if (picked == 0) {
      if (gRepeatedKeys & DPAD_UP) {
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        if (--menu->line > NUM_MODES - 1) {
          menu->line = ready;
        }
        menu->qRun = 0;
      } else if (gRepeatedKeys & DPAD_DOWN) {
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        if (++menu->line > NUM_MODES - 1) {
          menu->line = 0;
        }
        menu->qRun = 0;
      }
    }

    gSioSend.menu.value = menu->line;
    for (i = 1; i < MAX_PLAYERS && (gMultiplayerConnections >> i) & 1; i++) {
      if (gSioRecv[i].menu.kind != PACKET_CHOOSING) {
        ready = FALSE;
      }
    }

    if ((ready && (gPressedKeys & A_BUTTON)) || menu->picked != 0) {
      menu->picked = 1;
      gSioSend.menu.kind = PACKET_CHOSEN;
    }
  } else {
#ifdef MATCHING
    // r0 to r2 kept busy while the sign's place is worked out, which the original did in r3
    register s32 kind asm("r0") = PACKET_CHOOSING;
    register u32 held1 asm("r1");
    register u32 held2 asm("r2");

    gSioSend.menu.kind = kind;
    asm("" : "=r"(held1), "=r"(held2));
    s = &menu->wait;
    asm("" : : "r"(kind), "r"(held1), "r"(held2));
#else
    gSioSend.menu.kind = PACKET_CHOOSING;
    s = &menu->wait;
#endif
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }

  s = &menu->words;
  width = gUnknown_080B8494[gLoadedSaveGame.uiLanguage][menu->line];
  menu->qRun += 0x80;
  if (menu->qRun > width << 8) {
    menu->qRun -= width << 8;
  }
  s->y = menu->line * 24 + 64;
  s->variant = menu->line;
  UpdateSpriteAnimation(s);

  offset = (menu->qRun >> 8) - width;
  while (232 - offset > 0) {
    s->x = 232 - offset;
    DisplaySprite(s);
    offset += width;
  }

  s = &menu->band;
  s->y = menu->line * 24 + 54;
  for (i = 0; i < 8; i++) {
    s->x = i * 32;
    DisplaySprite(s);
  }
}
