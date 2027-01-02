// The menu of a multiplayer game over several cartridges: a race or a Chao Hunt, one line each, which the first console
// picks for all of them.
#include "core.h"
#include "background.h"
#include "multiplayer.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "time.h"
#include "time_link.h"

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

  TIME(0x080184EC, 0x0801852E, 0x08001589u, IW, IW, IW, IW, IW, IW, IW, IW);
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
  TIME(0x08018530, 0x080185A8, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW,
       IW);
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
  TIME(0x080185AA, 0x080185F0, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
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
  TIME(0x080185F2, 0x08018640, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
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
  TIME(0x08018642, 0x08018678, 0x080019C1u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(&menu->bg);
  TIME(0x0801867A, 0x0801867E, 0x08097811u);
  m4aSongNumStartOrChange(SONG_MULTIPLAYER_MENU);
  TIME(0x08018680, 0x0801868E, BACK);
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
#ifndef MATCHING
  bool32 moved = FALSE;
#endif

#ifndef MATCHING
  TIME(0x08018700, 0x0801871C, gGameMode <= 1 ? 0x080187B3u : 0x0801871Fu, IW, IW, IW);
  if (gGameMode > 1) TIME_LINK(0x0801871E, 0x0801879C, 0x080187B0, 0x080187B2);
#endif
  if (gGameMode > 1) {
    for (id = 0; id < MAX_PLAYERS && (gMultiplayerConnections >> id) & 1; id++) {
      if (!(gMultiSioStatusFlags & SIO_RECEIVED(id))) {
        if (gMultiplayerMissingHeartbeats[id]++ > MAX_MISSED_FRAMES) {
          TIME(0x0801874E, 0x08018754, 0x08001955u);
          TasksDestroyInPriorityRange(0, 0xFFFF);
          gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
          gBgSpritesCount = 0;
          gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
          TIME(0x08018756, 0x0801876C, 0x0801A6E5u, IW, IW, IW, IW, IW);
          LinkCommunicationError();
          return;
        }
      } else {
        gMultiplayerMissingHeartbeats[id] = 0;
      }
    }
  }

  TIME(0x080187B2, 0x080187B8, gSioRecv[0].menu.kind != PACKET_CHOOSING ? 0x080187EDu : 0x080187BBu, IW);
  if (gSioRecv[0].menu.kind == PACKET_CHOOSING) {
    TIME(0x080187BA, 0x080187C4, menu->line == gSioRecv[0].menu.value ? 0x08018891u : 0x080187C7u, IW, IW);
    if (menu->line != gSioRecv[0].menu.value) {
      TIME(0x080187C6, 0x080187CA, 0x080977E5u);
      m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      TIME(0x080187CC, 0x080187D6, gMultiSioStatusFlags & SIO_PARENT ? 0x0801889Fu : 0x080187D9u, IW);
#ifndef MATCHING
      moved = TRUE;
#endif
      if (!(gMultiSioStatusFlags & SIO_PARENT)) {
        TIME(0x080187D8, 0x080187DC, 0x08018891u, IW, IW);
        menu->line = gSioRecv[0].menu.value;
      }
    }
  } else if (gSioRecv[0].menu.kind == PACKET_CHOSEN) {
    TIME(0x080187EC, 0x080187EE, 0x080187F1u);
    TIME(0x080187F0, 0x080187FA, menu->line == gSioRecv[0].menu.value ? 0x08018807u : 0x080187FDu, IW, IW);
    if (menu->line != gSioRecv[0].menu.value) {
      TIME(0x080187FC, 0x08018800, 0x080977E5u);
      m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      menu->line = gSioRecv[0].menu.value;
      TIME(0x08018802, 0x08018804, 0x08018807u, IW, IW);
    }
    TIME(0x08018806, 0x0801880A, 0x080977E5u);
    m4aSongNumStart(SE_SELECT);
    TIME(0x0801880C, 0x08018810, menu->line != 0 ? 0x08018849u : 0x08018813u, IW);

    if (menu->line == 0) {
      gGameMode = GAME_MODE_RACE;
      TIME(0x08018812, 0x0801881E, 0x08001621u, IW, IW);
      TaskDestroy(gCurTask);
      TIME(0x08018820, 0x0801882C, 0x08018863u, IW, gPseudoRandom);
      TIME(0x08018862, 0x08018874, 0x080597A9u, IW, 0x04000128u);
      CreateCharacterSelectionScreen((PseudoRandom32() + SIO_ID()) % NUM_CHARACTERS);
    } else {
      gGameMode = GAME_MODE_CHAO_HUNT;
      TIME(0x08018848, 0x08018854, 0x08001621u, IW, IW);
      TaskDestroy(gCurTask);
      TIME(0x08018856, 0x08018860, 0x08018863u, IW, gPseudoRandom);
      TIME(0x08018862, 0x08018874, 0x080597A9u, IW, 0x04000128u);
      CreateCharacterSelectionScreen((PseudoRandom32() + SIO_ID()) % NUM_CHARACTERS);
    }
    TIME(0x08018876, 0x08018876, 0x08018A77u);
    TIME(0x08018A76, 0x08018A82, BACK);
    return;
  }
#ifndef MATCHING
  if (gSioRecv[0].menu.kind != PACKET_CHOOSING) TIME(0x080187EC, 0x080187EE, 0x08018891u);
  if (!moved || !(gMultiSioStatusFlags & SIO_PARENT)) TIME(0x08018890, 0x0801889A, gMultiSioStatusFlags & SIO_PARENT ?
                                                           0x0801889Fu : 0x0801889Du, IW);
#endif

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
    TIME(0x0801889E, 0x080188B0, picked != 0 ? 0x08018929u : 0x080188B3u, IW, IW);
    if (picked == 0) {
      TIME(0x080188B2, 0x080188C0, !(gRepeatedKeys & DPAD_UP) ? 0x080188FDu : 0x080188C3u, IW);
      if (gRepeatedKeys & DPAD_UP) {
        TIME(0x080188C2, 0x080188C6, 0x080977E5u);
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        TIME(0x080188C8, 0x080188D8, (u8)(menu->line - 1) <= NUM_MODES - 1 ? 0x080188DFu : 0x080188DBu, IW, IW);
        if (--menu->line > NUM_MODES - 1) {
          TIME(0x080188DA, 0x080188DC, 0x080188DFu, IW);
          menu->line = ready;
        }
        TIME(0x080188DE, 0x080188E6, 0x08018929u, IW);
        menu->qRun = 0;
      } else if (gRepeatedKeys & DPAD_DOWN) {
        TIME(0x080188FC, 0x08018902, 0x08018905u);
        TIME(0x08018904, 0x08018908, 0x080977E5u);
        m4aSongNumStart(SE_MENU_CURSOR_MOVE);
        TIME(0x0801890A, 0x0801891A, (u8)(menu->line + 1) <= NUM_MODES - 1 ? 0x08018921u : 0x0801891Du, IW, IW);
        if (++menu->line > NUM_MODES - 1) {
          TIME(0x0801891C, 0x0801891E, 0x08018921u, IW);
          menu->line = 0;
        }
        TIME(0x08018920, 0x08018926, 0x08018929u, IW);
        menu->qRun = 0;
      }
#ifndef MATCHING
      else TIME(0x080188FC, 0x08018902, 0x08018929u);
#endif
    }

    gSioSend.menu.value = menu->line;
#ifndef MATCHING
    TIME(0x08018928, 0x08018950, !((gMultiplayerConnections >> 1) & 1) ? 0x08018979u : 0x08018953u, IW, IW, IW);
    if ((gMultiplayerConnections >> 1) & 1) TIME(0x08018952, 0x0801895A, 0x0801895Du);
#endif
    for (i = 1; i < MAX_PLAYERS && (gMultiplayerConnections >> i) & 1; i++) {
      TIME(0x0801895C, 0x08018960, gSioRecv[i].menu.kind == PACKET_CHOOSING ? 0x08018967u : 0x08018963u, IW);
      if (gSioRecv[i].menu.kind != PACKET_CHOOSING) {
        TIME(0x08018962, 0x08018964, 0x08018967u);
        ready = FALSE;
      }
#ifndef MATCHING
      TIME(0x08018966, 0x0801896C, i + 1 > 3 ? 0x08018979u : 0x0801896Fu);
      if (i + 1 < MAX_PLAYERS) TIME(0x0801896E, 0x08018976, (gMultiplayerConnections >> (i + 1)) & 1 ? 0x0801895Du :
                                    0x08018979u, IW);
#endif
    }
#ifndef MATCHING
    TIME(0x08018978, 0x0801897C, !ready ? 0x0801898Bu : 0x0801897Fu);
    if (ready) TIME(0x0801897E, 0x08018988, gPressedKeys & A_BUTTON ? 0x08018995u : 0x0801898Bu, IW);
    if (!ready || !(gPressedKeys & A_BUTTON)) TIME(0x0801898A, 0x08018992, menu->picked == 0 ? 0x080189E5u :
                                                   0x08018995u, IW);
#endif

    if ((ready && (gPressedKeys & A_BUTTON)) || menu->picked != 0) {
      TIME(0x08018994, 0x080189A2, 0x080189E5u, IW, IW);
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
    TIME(0x0801889C, 0x0801889C, 0x080189BDu);
    TIME(0x080189BC, 0x080189CC, 0x080034CDu, IW);
    UpdateSpriteAnimation(s);
    TIME(0x080189CE, 0x080189D2, 0x08004159u);
    DisplaySprite(s);
    TIME(0x080189D4, 0x080189E2, 0x080189E5u);
  }

  s = &menu->words;
  width = gUnknown_080B8494[gLoadedSaveGame.uiLanguage][menu->line];
  menu->qRun += 0x80;
  TIME(0x080189E4, 0x08018A08, menu->qRun <= width << 8 ? 0x08018A0Fu : 0x08018A0Bu, IW, IW, ROM, IW, IW);
  if (menu->qRun > width << 8) {
    TIME(0x08018A0A, 0x08018A0C, 0x08018A0Fu, IW);
    menu->qRun -= width << 8;
  }
  s->y = menu->line * 24 + 64;
  s->variant = menu->line;
  TIME(0x08018A0E, 0x08018A24, 0x080034CDu, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  offset = (menu->qRun >> 8) - width;
#ifndef MATCHING
  TIME(0x08018A26, 0x08018A32, 232 - offset <= 0 ? 0x08018A53u : 0x08018A35u, IW);
  if (232 - offset > 0) TIME(0x08018A34, 0x08018A3A, 0x08018A3Du);
#endif
  while (232 - offset > 0) {
    s->x = 232 - offset;
    TIME(0x08018A3C, 0x08018A46, 0x08004159u, IW);
    DisplaySprite(s);
    offset += width;
    TIME(0x08018A48, 0x08018A50, 232 - offset > 0 ? 0x08018A3Du : 0x08018A53u);
  }

  s = &menu->band;
  s->y = menu->line * 24 + 54;
  TIME(0x08018A52, 0x08018A64, 0x08018A67u, IW, IW);
  for (i = 0; i < 8; i++) {
    s->x = i * 32;
    TIME(0x08018A66, 0x08018A6E, 0x08004159u, IW);
    DisplaySprite(s);
    TIME(0x08018A70, 0x08018A74, i + 1 < 8 ? 0x08018A67u : 0x08018A77u);
  }
}
