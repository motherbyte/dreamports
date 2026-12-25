// Time Attack's lobby, after a run or from its pause menu: another try, another character, another course or the title
// screen, with the character below the four lines, who runs off once one is picked.
#include "core.h"
#include "malloc.h"
#include "save.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "ui.h"

void m4aSongNumStart(u16 n);
void m4aSongNumStop(u16 n);
void CreateTitleScreen(u8 mode);
void CreateCharacterSelectionScreen(u8 selectedCharacter);
void CreateCourseSelect(u8 records);

void Task_TimeAttackLobbyInput(void);
void Task_806A508(void);
void sub_806A5BC(void);
void TaskDestructor_806A698(struct Task *t);

#define SONG_TIME_ATTACK_LOBBY 155
#define SE_SELECT 106
#define SE_MENU_CURSOR_MOVE 108
#define A_BUTTON 0x0001
#define DPAD_UP 0x0040
#define DPAD_DOWN 0x0080
#define NUM_LANGUAGES 2
#define NUM_LOBBY_ITEMS 4
#define LOBBY_ITEM_TITLE 3
#define ANIM_LOBBY_CURSOR 857
#define DISPLAY_HEIGHT_Q8 (160 << 8)

/** The lobby's task: its four lines' words, the cursor, the character, the fade, how far the character has run and how
 *  fast, and the line picked. */
struct TimeAttackLobby {
  /* 0x000 */ struct Sprite lines[NUM_LOBBY_ITEMS];
  /* 0x0C0 */ struct Sprite cursor;
  /* 0x0F0 */ struct Sprite character;
  /* 0x120 */ struct StrcUi_805423C fade;
  /* 0x12C */ s32 qRun;
  /* 0x130 */ s32 qSpeed;
  /* 0x134 */ u8 item;
};

/** Each line's animation and picture in each language, and how many tiles it takes. */
extern const u16 gUnknown_08684580[NUM_LOBBY_ITEMS][NUM_LANGUAGES];
extern const u8 gUnknown_08684590[NUM_LOBBY_ITEMS][NUM_LANGUAGES];
extern const u8 gUnknown_08684598[NUM_LOBBY_ITEMS];
/** Each character's animations and pictures: coming in, waiting or running off, and one more. */
extern const u16 gUnknown_0868459C[NUM_CHARACTERS][3];
extern const u8 gUnknown_086845B4[NUM_CHARACTERS][3];
/** What each line opens. */
extern void (*const gUnknown_086845C0[NUM_LOBBY_ITEMS])(void);
/** The background's colours, tiles and layout. */
extern const u16 gUnknown_086C71D0[];
extern const u8 gUnknown_086C73D0[];
extern const u8 gUnknown_086C76D0[];

/** sub_806A150, 0x0806A11C: the lobby's background, with more tiles copied than its picture has, as the original
 *  does. */
void sub_806A150(void) {
  struct Strc_80528AC gfx;

  gfx.uiGfxID = 128;
  gfx.unk2B = 0;
  gfx.tiles = gUnknown_086C73D0;
  gfx.tilesSize = 0x500;
  gfx.layout = gUnknown_086C76D0;
  gfx.layoutSize = 0x500;
  gfx.palette = gUnknown_086C71D0;
  gfx.paletteSize = 0x200;
  gfx.unk28 = 0;
  gfx.unk29 = 0;
  gfx.unk2A = 21;
  sub_80528AC(&gfx);
}

/** CreateTimeAttackLobbyScreen, 0x0806A170: the lobby's screen and song, how fast a held key repeats, its task with
 *  the four lines, the cursor and the character, the first step of its fade, and its background. */
void CreateTimeAttackLobbyScreen(void) {
  struct Sprite *s;
  struct Task *t;
  struct TimeAttackLobby *lobby;
  struct StrcUi_805423C *fade;
  u8 i;

  m4aSongNumStart(SONG_TIME_ATTACK_LOBBY);

  for (i = 0; i < 10; i++) {
    gKeysFirstRepeatIntervals[i] = 20;
    gKeysContinuedRepeatIntervals[i] = 8;
  }

  sub_80535FC();
  gDispCnt = 0x1140;
  gBgCntRegs[0] = 0x1E83;
  UiGfxStackInit();
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;

  t = TaskCreate(CODE(Task_TimeAttackLobbyInput), sizeof(struct TimeAttackLobby), 0x2000, 0, CODE(TaskDestructor_806A698));
  lobby = TASK_DATA(t);

  fade = &lobby->fade;
  lobby->item = 0;
  lobby->qSpeed = 0;
  lobby->qRun = 0;

  for (i = 0; i < NUM_LOBBY_ITEMS; i++) {
    s = &lobby->lines[i];
    s->graphics.dest = VramMalloc(gUnknown_08684598[i]);
    s->graphics.anim = gUnknown_08684580[i][gLoadedSaveGame.uiLanguage];
    s->variant = gUnknown_08684590[i][gLoadedSaveGame.uiLanguage];
    s->x = 47;
    s->y = i * 16 + 33;
    s->graphics.size = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->oamFlags = 0x480;
    s->frameFlags = 0x2000;
    UpdateSpriteAnimation(s);
  }

  s = &lobby->cursor;
  s->graphics.dest = VramMalloc(4);
  s->graphics.anim = ANIM_LOBBY_CURSOR;
  s->variant = 0;
  s->x = 33;
  s->y = 25;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = 0x480;
  s->frameFlags = 0x2000;
  UpdateSpriteAnimation(s);

  s++;
  s->graphics.dest = VramMalloc(64);
  s->graphics.anim = gUnknown_0868459C[gSelectedCharacter][0];
  s->variant = gUnknown_086845B4[gSelectedCharacter][0];
  s->x = 120;
  s->y = 130;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->oamFlags = 0x480;
  s->frameFlags = 0x2400;

  fade->unk0 = 0;
  fade->unk2 = 1;
  fade->unk4 = 2;
  fade->unk6 = 0;
  fade->unk8 = 0x100;
  fade->unkA = 0x10;
  sub_805423C(fade);
  sub_806A150();
}

/** Task_TimeAttackLobbyInput, 0x0806A3CC: the lobby, taking keys once it has faded in: up and down move the cursor
 *  round the four lines, and A picks one, which starts the character running unless it is the title screen. */
void Task_TimeAttackLobbyInput(void) {
  struct TimeAttackLobby *lobby = TASK_DATA(gCurTask);
  struct StrcUi_805423C *fade = &lobby->fade;

  if (sub_805423C(fade)) {
    if (gRepeatedKeys & DPAD_DOWN) {
      m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      if (lobby->item < NUM_LOBBY_ITEMS - 1) {
        lobby->item++;
      } else {
        lobby->item = 0;
      }
    } else if (gRepeatedKeys & DPAD_UP) {
      m4aSongNumStart(SE_MENU_CURSOR_MOVE);
      if (lobby->item != 0) {
        lobby->item--;
      } else {
        lobby->item = NUM_LOBBY_ITEMS - 1;
      }
    }

    if (gPressedKeys & A_BUTTON) {
      m4aSongNumStart(SE_SELECT);
      if (lobby->item != LOBBY_ITEM_TITLE) {
        struct Sprite *s = &lobby->character;
        s->graphics.anim = gUnknown_0868459C[gSelectedCharacter][1];
        s->variant = gUnknown_086845B4[gSelectedCharacter][1];
        s->prevVariant = 0xFF;
      }

      fade->unk4 = 1;
      fade->unk6 = 0;
      gCurTask->main = CODE(Task_806A508);
    }
  }

  sub_806A5BC();
}

/** Task_806A508, 0x0806A4D4: the lobby being left: the character runs off, ever faster, then the screen fades out and
 *  the line picked opens. The title screen's line fades at once. */
void Task_806A508(void) {
  struct TimeAttackLobby *lobby = TASK_DATA(gCurTask);
  struct StrcUi_805423C *fade = &lobby->fade;

  if (lobby->qRun < DISPLAY_HEIGHT_Q8 && lobby->item != LOBBY_ITEM_TITLE) {
    lobby->qSpeed += 0x20;
    lobby->qRun += lobby->qSpeed;
  } else if (sub_805423C(fade)) {
    u8 item;

    gDispCnt &= 0x1FFF;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;

    item = lobby->item;
    m4aSongNumStop(SONG_TIME_ATTACK_LOBBY);
    TaskDestroy(gCurTask);
    CALL(gUnknown_086845C0[item])();
    return;
  }

  sub_806A5BC();
}

/** sub_806A5BC, 0x0806A588: the lobby drawn: the four lines, the cursor by the one picked, and the character as far as
 *  it has run, waiting once it has come in. */
void sub_806A5BC(void) {
  struct Sprite *s;
  u8 i;
  struct TimeAttackLobby *lobby = TASK_DATA(gCurTask);

  for (i = 0; i < NUM_LOBBY_ITEMS; i++) {
    s = &lobby->lines[i];
    DisplaySprite(s);
  }

  s = &lobby->cursor;
  s->y = lobby->item * 16 + 25;
  DisplaySprite(s);

  s++;
  s->x = (lobby->qRun >> 8) + 120;
  if (UpdateSpriteAnimation(s) == 0) {
    s->graphics.anim = gUnknown_0868459C[gSelectedCharacter][1];
    s->variant = gUnknown_086845B4[gSelectedCharacter][1];
    s->prevVariant = -1;
  }
  DisplaySprite(s);
}

/** sub_806A66C, 0x0806A638: the lobby's line for another character: the character select, on the one played. */
void sub_806A66C(void) {
  CreateCharacterSelectionScreen(gSelectedCharacter);
}

/** sub_806A680, 0x0806A64C: the lobby's line for another course: the course select. */
void sub_806A680(void) {
  CreateCourseSelect(0);
}

/** sub_806A68C, 0x0806A658: the lobby's line for the title screen. */
void sub_806A68C(void) {
  CreateTitleScreen(1);
}

/** TaskDestructor_806A698, 0x0806A664: the lobby's pictures freed: the four lines', the cursor's and the
 *  character's. */
void TaskDestructor_806A698(struct Task *t) {
  struct TimeAttackLobby *lobby = TASK_DATA(t);
  u8 i;

  for (i = 0; i < NUM_LOBBY_ITEMS; i++) {
    VramFree(lobby->lines[i].graphics.dest);
  }

  VramFree(lobby->cursor.graphics.dest);
  VramFree(lobby->character.graphics.dest);
}
