// The record of games over the link, from the player's data: how many this player has won, lost and drawn, and against
// each of the last ten players met.
#include "core.h"
#include "dma.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "time.h"
#include "ui.h"
#include "ui_draw.h"

void m4aSongNumStart(u16 n);
void m4aSongNumStop(u16 n);
void CreatePlayerDataMenu(void);
void sub_805345C(const u8 *text, struct GameOverB *box);
s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);

#define MUS_VS_RECORD 10
#define MUS_PLAYER_DATA 48
#define SE_RETURN 107
#define B_BUTTON 0x0002
#define DPAD_UP 0x0040
#define DPAD_DOWN 0x0080
#define NAME_LENGTH 6
#define NUM_RECORDS 10
#define ROWS_SHOWN 9
#define OPTIONS_PICTURES 128
// how far down the list goes, in 256ths of a pixel
#define LIST_END 0x4200
// the letters that hang lower than the rest, and the mark after a number under two
#define IS_LOW_LETTER(c) ((u8)((c) - 112) < 26)
#define NO_PLURAL 0x8A

/** The screen's task: its fade, the arrow at the list's ends, the list's task, the frames it has been open and how far
 *  the list is scrolled. */
struct VsRecordScreen {
  /* 0x00 */ struct StrcUi_805423C strc;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Task *task3C;
  /* 0x40 */ s32 unk40;
  /* 0x44 */ s32 unk44;
};

/** The list's task: the players met, where a text goes, the word that covers a plural, the frames and the scroll. */
struct VsRecordList {
  /* 0x00 */ struct MultiplayerScore records[NUM_RECORDS];
  /* 0xA0 */ struct GameOverB unkA0;
  /* 0xB8 */ struct Sprite s;
  /* 0xE8 */ s32 unkE8;
  /* 0xEC */ s32 unkEC;
};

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
/** The screen's two layers, each its colours, tiles and layout, the frame's then the list's, in Japanese and in
 *  English. */
extern const u16 gUnknown_086847B0[16];
extern const u8 gUnknown_086847D0[0x7C0];
extern const u8 gUnknown_08684F90[0x500];
extern const u16 gUnknown_08685490[16];
extern const u8 gUnknown_086854B0[0x940];
extern const u8 gUnknown_08685DF0[0x500];
extern const u16 gUnknown_086862F0[16];
extern const u8 gUnknown_08686310[0x620];
extern const u8 gUnknown_08686930[0x580];
extern const u16 gUnknown_08686EB0[16];
extern const u8 gUnknown_08686ED0[0x600];
extern const u8 gUnknown_086874D0[0x580];

void SwapRecords(struct MultiplayerScore *a, struct MultiplayerScore *b);
void Task_VsRecordInit(void);
void Task_8060874(void);
void TaskDestructor_VsRecord(struct Task *t);

/** SwapRecords, 0x08060054: two players' records, each put where the other was. */
void SwapRecords(struct MultiplayerScore *a, struct MultiplayerScore *b) {
  struct MultiplayerScore temp;
  u8 i;

  temp.playerId = a->playerId;
  temp.wins = a->wins;
  temp.losses = a->losses;
  temp.draws = a->draws;
  for (i = 0; i < 8; i++) temp.playerName[i] = a->playerName[i];

  a->playerId = b->playerId;
  a->wins = b->wins;
  a->losses = b->losses;
  a->draws = b->draws;
  for (i = 0; i < 8; i++) a->playerName[i] = b->playerName[i];

  b->playerId = temp.playerId;
  b->wins = temp.wins;
  b->losses = temp.losses;
  b->draws = temp.draws;
  for (i = 0; i < 8; i++) b->playerName[i] = temp.playerName[i];
}

/** sub_806012C, 0x080600F8: the screen's pictures loaded: its two layers in the save's language, and the letters. */
void sub_806012C(void) {
  struct SaveGame *save = &gLoadedSaveGame;
  struct Strc_80528AC sp00;

  UiGfxStackInit();

  if (save->uiLanguage == 0) {
    sp00.uiGfxID = OPTIONS_PICTURES;
    sp00.unk2B = 0;
    sp00.tiles = gUnknown_086847D0;
    sp00.tilesSize = sizeof(gUnknown_086847D0);
    sp00.palette = gUnknown_086847B0;
    sp00.paletteSize = sizeof(gUnknown_086847B0);
    sp00.layout = gUnknown_08684F90;
    sp00.layoutSize = sizeof(gUnknown_08684F90);
    sp00.unk28 = 0;
    sp00.unk29 = 0;
    sp00.unk2A = 21;
    sp00.unk0.unk4 = gUiGraphics[sp00.uiGfxID].unk8;
    sp00.unk0.unk8 = gUiGraphics[sp00.uiGfxID].unkC;
    sp00.unk0.unk9 = gUiGraphics[sp00.uiGfxID].unk10;
    sp00.unk0.unkA = gUiGraphics[sp00.uiGfxID].unk14;
    sp00.unk0.unkB = gUiGraphics[sp00.uiGfxID].unk18;
    sub_80528AC(&sp00);

    sp00.uiGfxID = OPTIONS_PICTURES;
    sp00.unk2B = 1;
    sp00.tiles = gUnknown_08686310;
    sp00.tilesSize = sizeof(gUnknown_08686310);
    sp00.palette = gUnknown_086862F0;
    sp00.paletteSize = sizeof(gUnknown_086862F0);
    sp00.layout = gUnknown_08686930;
    sp00.layoutSize = sizeof(gUnknown_08686930);
    sp00.unk28 = 1;
    sp00.unk29 = 1;
    sp00.unk2A = 21;
    sp00.unk0.unk4 = gUiGraphics[sp00.uiGfxID].unk8;
    sp00.unk0.unk8 = gUiGraphics[sp00.uiGfxID].unkC;
    sp00.unk0.unk9 = gUiGraphics[sp00.uiGfxID].unk10;
    sp00.unk0.unkA = gUiGraphics[sp00.uiGfxID].unk14;
    sp00.unk0.unkB = gUiGraphics[sp00.uiGfxID].unk18;
    sub_80528AC(&sp00);
  } else {
    sp00.uiGfxID = OPTIONS_PICTURES;
    sp00.unk2B = 0;
    sp00.tiles = gUnknown_086854B0;
    sp00.tilesSize = sizeof(gUnknown_086854B0);
    sp00.palette = gUnknown_08685490;
    sp00.paletteSize = sizeof(gUnknown_08685490);
    sp00.layout = gUnknown_08685DF0;
    sp00.layoutSize = sizeof(gUnknown_08685DF0);
    sp00.unk28 = 0;
    sp00.unk29 = 0;
    sp00.unk2A = 21;
    sp00.unk0.unk4 = gUiGraphics[sp00.uiGfxID].unk8;
    sp00.unk0.unk8 = gUiGraphics[sp00.uiGfxID].unkC;
    sp00.unk0.unk9 = gUiGraphics[sp00.uiGfxID].unk10;
    sp00.unk0.unkA = gUiGraphics[sp00.uiGfxID].unk14;
    sp00.unk0.unkB = gUiGraphics[sp00.uiGfxID].unk18;
    sub_80528AC(&sp00);

    sp00.uiGfxID = OPTIONS_PICTURES;
    sp00.unk2B = 1;
    sp00.tiles = gUnknown_08686ED0;
    sp00.tilesSize = sizeof(gUnknown_08686ED0);
    sp00.palette = gUnknown_08686EB0;
    sp00.paletteSize = sizeof(gUnknown_08686EB0);
    sp00.layout = gUnknown_086874D0;
    sp00.layoutSize = sizeof(gUnknown_086874D0);
    sp00.unk28 = 1;
    sp00.unk29 = 1;
    sp00.unk2A = 21;
    sp00.unk0.unk4 = gUiGraphics[sp00.uiGfxID].unk8;
    sp00.unk0.unk8 = gUiGraphics[sp00.uiGfxID].unkC;
    sp00.unk0.unk9 = gUiGraphics[sp00.uiGfxID].unk10;
    sp00.unk0.unkA = gUiGraphics[sp00.uiGfxID].unk14;
    sp00.unk0.unkB = gUiGraphics[sp00.uiGfxID].unk18;
    sub_80528AC(&sp00);
  }

  sp00.uiGfxID = 0;
  sp00.unk2B = 2;
  sp00.tiles = gUiGraphics[0].tiles;
  sp00.palette = gUiGraphics[0].palette;
  sp00.vramC = (u8 *)OBJ_VRAM0;
  sp00.tilesSize = 0x1B80;
  sp00.paletteSize = 0x20;
  sp00.unk28 = 2;
  sp00.unk2A = 13;
  sp00.unk0.unk4 = gUiGraphics[0].unk8;
  sp00.unk0.unk8 = gUiGraphics[0].unkC;
  sp00.unk0.unk9 = gUiGraphics[0].unk10;
  sp00.unk0.unkA = gUiGraphics[0].unk14;
  sp00.unk0.unkB = gUiGraphics[0].unk18;
  sub_80528AC(&sp00);

  sp00.uiGfxID = 60;
  sp00.unk2B = 3;
  sp00.tiles = gUiGraphics[sp00.uiGfxID].tiles;
  sp00.palette = gUiGraphics[sp00.uiGfxID].palette;
  sp00.vramC = (u8 *)OBJ_VRAM0;
  sp00.tilesSize = 0x20;
  sp00.paletteSize = 0x20;
  sp00.unk28 = 2;
  sp00.unk2A = 12;
  sp00.unk0.unk4 = gUiGraphics[sp00.uiGfxID].unk8;
  sp00.unk0.unk8 = gUiGraphics[sp00.uiGfxID].unkC;
  sp00.unk0.unk9 = gUiGraphics[sp00.uiGfxID].unk10;
  sp00.unk0.unkA = gUiGraphics[sp00.uiGfxID].unk14;
  sp00.unk0.unkB = gUiGraphics[sp00.uiGfxID].unk18;
  sub_80528AC(&sp00);
}

/** CreateVsRecord, 0x080604B8: the screen made: its layers, its task and the list's, the arrow, and the players met,
 *  those won against most first. */
void CreateVsRecord(void) {
  struct Sprite *s;
  struct MultiplayerScore *temp_r2;
  struct MultiplayerScore *temp_r5;
  struct Task *t;
  u8 i, j;

  struct VsRecordScreen *record48;
  struct VsRecordList *recordF0;

  sub_80535FC();
  gDispCnt = 0x1340;
  m4aSongNumStop(MUS_PLAYER_DATA);
  m4aSongNumStart(MUS_VS_RECORD);
  gBgCntRegs[0] = 0x1F00;
  gBgCntRegs[1] = 0x1E07;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  sub_806012C();

  record48 = TASK_DATA(
    TaskCreate(CODE(Task_VsRecordInit), sizeof(struct VsRecordScreen), 0x2000U, 0U, CODE(TaskDestructor_VsRecord)));
  record48->unk40 = 0;
  record48->unk44 = 0;
  record48->strc.unk0 = 0;
  record48->strc.unk2 = 1;
  record48->strc.unk4 = 2;
  record48->strc.unk6 = 0;
  record48->strc.unk8 = 0x100;
  record48->strc.unkA = 8;

  t = TaskCreate(CODE(Task_8060874), sizeof(struct VsRecordList), 0x2030U, 0U, NULL);
  recordF0 = TASK_DATA(t);
  recordF0->unkEC = 0;
  recordF0->unkA0.qUnkA = 0;
  recordF0->unkA0.unkC = 0;
  recordF0->unkA0.unkE = 0;
  recordF0->unkA0.unk10 = 2;
  recordF0->unkA0.unk12 = 2;
  recordF0->unkA0.unk16 = 1;
  recordF0->unkA0.unk8 = 0;
  recordF0->unkE8 = 0;
  record48->task3C = t;

  s = &recordF0->s;
  s->graphics.dest = (void *)0x06017080;
  s->graphics.anim = 0x368;
  s->variant = 0;
  s->oamFlags = 0;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0;
  UpdateSpriteAnimation(s);

  s = &record48->s;
  s->graphics.dest = (void *)0x06016400;
  s->graphics.anim = 0x2E9;
  s->variant = 0;
  s->oamFlags = 0;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0;
  UpdateSpriteAnimation(s);

  DMA_COPY16(3, gLoadedSaveGame.multiplayerScores, recordF0, 0xA0);

  for (i = 0; i < NUM_RECORDS - 1; i++) {
    for (j = i + 1; j < NUM_RECORDS; j++) {
      temp_r5 = &recordF0->records[i];
      temp_r2 = &recordF0->records[j];

      if ((s8)temp_r5->wins < (s8)temp_r2->wins) {
        SwapRecords(temp_r5, temp_r2);
      }
    }
  }

  sub_805423C(&record48->strc);
  m4aSongNumStart(MUS_VS_RECORD);
}

/** Task_VsRecordInit, 0x080606D8: up and down scroll the list, B fades the screen out, and then back to the player's
 *  data, and an arrow at each end of the list that has more past it. */
void Task_VsRecordInit(void) {
  struct Sprite *s;
  u32 var_r0;
  u32 var_r1;
  s32 var_r5;
  s32 unk40;

  struct VsRecordScreen *record48 = TASK_DATA(gCurTask);
  struct VsRecordList *recordF0 = TASK_DATA(record48->task3C);

  var_r5 = record48->unk44;
  unk40 = record48->unk40;
  unk40++;
  if ((var_r5 != 0) && (DPAD_UP & gInput)) {
    var_r1 = var_r5 - 0x100;
    var_r0 = var_r1 >> 8;
    var_r5 = 0;
    if (var_r0 != 0) {
      var_r5 = var_r1;
    }
  } else if (((u32)var_r5 < LIST_END) && (DPAD_DOWN & gInput)) {
    var_r1 = var_r5 + 0x100;
    var_r0 = var_r1 >> 8;
    var_r5 = LIST_END;
    if (var_r0 < LIST_END) {
      var_r5 = var_r1;
    }
  }

  record48->unk40 = unk40;
  recordF0->unkE8 = unk40;
  record48->unk44 = var_r5;
  recordF0->unkEC = var_r5;
  sub_805423C(&record48->strc);

  if (record48->strc.unk6 > 0x1800) {
    if ((B_BUTTON & gPressedKeys) && ((s16)record48->strc.unk4 != 1)) {
      m4aSongNumStart(SE_RETURN);
      record48->strc.unk4 = 1;
      record48->strc.unk6 = 0x2000 - (u16)record48->strc.unk6;
      m4aSongNumStart(SE_RETURN);
    }
    if ((record48->strc.unk6 > 0x1800) && ((s16)record48->strc.unk4 == 1)) {
      m4aSongNumStop(MUS_VS_RECORD);
      TaskDestroy(record48->task3C);
      TaskDestroy(gCurTask);
      gBgSprites_Unknown1[1] = 0;
      gBgSprites_Unknown2[1][0] = 0;
      gBgSprites_Unknown2[1][1] = 0;
      gBgSprites_Unknown2[1][2] = 0xFF;
      gBgSprites_Unknown2[1][3] = 0x20;
      gBgSprites_Unknown1[2] = 0;
      gBgSprites_Unknown2[2][0] = 0;
      gBgSprites_Unknown2[2][1] = 0;
      gBgSprites_Unknown2[2][2] = -1;
      gBgSprites_Unknown2[2][3] = 0x20;
      CreatePlayerDataMenu();
      return;
    }
  }

  s = &record48->s;
  UpdateSpriteAnimation(s);
  s->x = 233;
  if (var_r5 != 0) {
    s->y = 70;
    s->frameFlags &= 0xFFFFF7FF;
    DisplaySprite(s);
  }
  if (var_r5 != LIST_END) {
    s->y = 138;
    s->frameFlags |= 0x800;
    DisplaySprite(s);
  }
}

/** Task_8060874, 0x08060840: the numbers: this player's name, games won, lost and drawn, each word made singular under
 *  two, and nine rows of the list from where it's scrolled to, each the name and the same three. */
void Task_8060874(void) {
  struct Sprite *s;
  u8 i;
  u8 row;
  u8 text[8];
  u8 *letter;
  struct SaveGame *save = &gLoadedSaveGame;
  struct VsRecordList *recordF0 = TASK_DATA(gCurTask);
  u32 scroll = recordF0->unkEC;

  gBgScrollRegs[1][1] = (((u32)scroll >> 8) - 0x30) & 0x1FF;
  recordF0->unkA0.unkE = 1;

  for (row = 0; row < NAME_LENGTH; row++) {
    recordF0->unkA0.qUnkA = (row * 8) + 27;
    recordF0->unkA0.unkC = 32;

    letter = &save->playerName[row];
    if (IS_LOW_LETTER(*letter)) {
      recordF0->unkA0.unkC = 40;
    }
    sub_805321C(letter, &recordF0->unkA0);
  }

  recordF0->unkA0.unkC = 32;
  if (save->unk425 > 9) {
    text[0] = Div(save->unk425, 10) + 48;
    text[1] = Mod(save->unk425, 10) + 48;
    if (save->uiLanguage != 0) {
      recordF0->unkA0.qUnkA = 91;
    } else {
      recordF0->unkA0.qUnkA = 89;
    }
    recordF0->unkA0.unkE = 2;
    sub_805321C(text, &recordF0->unkA0);
  } else {
    recordF0->unkA0.unkE = 1;
    text[0] = save->unk425 + 48;
    if (save->uiLanguage != 0) {
      recordF0->unkA0.qUnkA = 99;
    } else {
      recordF0->unkA0.qUnkA = 97;
    }

    if (save->unk425 < 2) {
      text[1] = NO_PLURAL;
      sub_805321C(text, &recordF0->unkA0);
      recordF0->unkA0.qUnkA = 126;
      sub_805321C(text + 1, &recordF0->unkA0);
    } else {
      text[0] = save->unk425 + 48;
      sub_805321C(text, &recordF0->unkA0);
    }
  }

  if (save->unk426 > 9) {
    recordF0->unkA0.unkE = 2;
    text[0] = Div(save->unk426, 10) + 48;
    text[1] = Mod(save->unk426, 10) + 48;
    if (save->uiLanguage != 0) {
      recordF0->unkA0.qUnkA = 136;
    } else {
      recordF0->unkA0.qUnkA = 137;
    }
    sub_805321C(text, &recordF0->unkA0);
  } else {
    recordF0->unkA0.unkE = 1;
    if (save->uiLanguage != 0) {
      recordF0->unkA0.qUnkA = 144;
    } else {
      recordF0->unkA0.qUnkA = 145;
    }
    text[0] = save->unk426 + 48;
    if ((save->unk426 < 2) && (save->uiLanguage != 0)) {
      s = &recordF0->s;
      s->x = 152;
      s->y = 32;
      s->frameFlags &= ~0x800;
      DisplaySprite(s);
      text[1] = NO_PLURAL;
      sub_805321C(text, &recordF0->unkA0);
      recordF0->unkA0.qUnkA = 177;
      sub_805321C(text + 1, &recordF0->unkA0);
    } else {
      sub_805321C(text, &recordF0->unkA0);
    }
  }

  if (save->unk427 > 9) {
    recordF0->unkA0.unkE = 2;
    text[0] = Div(save->unk427, 10) + 48;
    text[1] = Mod(save->unk427, 10) + 48;
    recordF0->unkA0.qUnkA = 185;
    sub_805321C(text, &recordF0->unkA0);
  } else {
    recordF0->unkA0.unkE = 1;
    recordF0->unkA0.qUnkA = 193;
    text[0] = save->unk427 + 48;
    if (save->unk427 < 2) {
      text[1] = NO_PLURAL;
      sub_805321C(text, &recordF0->unkA0);
      recordF0->unkA0.qUnkA = 226;
      sub_805321C(text + 1, &recordF0->unkA0);
    } else {
      sub_805321C(text, &recordF0->unkA0);
    }
  }

  for (row = 0; row < ROWS_SHOWN; row++) {
    u8 n = row + ((u32)scroll >> 12);
    if (n >= NUM_RECORDS) continue;
    recordF0->unkA0.unkE = 1;

    for (i = 0; i < NAME_LENGTH; i++) {
      recordF0->unkA0.qUnkA = (i * 8) + 60;
      recordF0->unkA0.unkC = (row * 16) - ((((u32)scroll >> 8) & 0xF) - 56);
      if (IS_LOW_LETTER(recordF0->records[n].playerName[i])) {
        recordF0->unkA0.unkC = 8 + ((row * 16) - ((((u32)scroll >> 8) & 0xF) - 56));
      }
      sub_805345C(&recordF0->records[n].playerName[i], &recordF0->unkA0);
    }

    recordF0->unkA0.unkC = (row * 16) - ((((u32)scroll >> 8) & 0xF) - 56);
    if (recordF0->records[n].wins == 0xFF) {
      text[0] = 32;
      text[1] = 48;
    } else if (recordF0->records[n].wins > 9) {
      text[0] = Div(recordF0->records[n].wins, 10) + 48;
      text[1] = Mod(recordF0->records[n].wins, 10) + 48;
    } else {
      text[0] = 32;
      text[1] = recordF0->records[n].wins + 48;
    }
    recordF0->unkA0.qUnkA = 128;
    recordF0->unkA0.unkE = 2;
    sub_805345C(text, &recordF0->unkA0);

    if (recordF0->records[n].losses > 9) {
      text[0] = Div(recordF0->records[n].losses, 10) + 48;
      text[1] = Mod(recordF0->records[n].losses, 10) + 48;
    } else {
      text[0] = 32;
      text[1] = recordF0->records[n].losses + 48;
    }
    recordF0->unkA0.qUnkA = 160;
    sub_805345C(text, &recordF0->unkA0);

    if (recordF0->records[n].draws > 9) {
      text[0] = Div(recordF0->records[n].draws, 10) + 48;
      text[1] = Mod(recordF0->records[n].draws, 10) + 48;
    } else {
      text[0] = 32;
      text[1] = recordF0->records[n].draws + 48;
    }
    recordF0->unkA0.qUnkA = 192;
    sub_805345C(text, &recordF0->unkA0);
  }
}

/** TaskDestructor_VsRecord, 0x08060C50: nothing to give back. */
void TaskDestructor_VsRecord(struct Task *t) {}
