// The menus', the special stage's and the endings' functions that nothing in the game calls: a list of numbers and
// words to write on a background, which the game never uses, and the copies the compiler kept of small functions that
// it had written into the ones around them. They run only if something is changed to call them, so none keeps the
// console's time.
#include "core.h"
#include "malloc.h"
#include "save.h"
#include "special_stage.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_goal.h"
#include "task.h"
#include "ui.h"
#include "ui_draw.h"

#define SE_SELECT 106
#define SE_MENU_CURSOR_MOVE 108
#ifndef DPAD_LEFT
#define DPAD_LEFT 0x20
#define DPAD_RIGHT 0x10
#endif

void m4aSongNumStart(u16 song);
void DrawOptionsMenu(void);
void Task_OptionsMenuMain(void);
void LoadStageHudGfx(void);
s32 Div(s32 num, s32 denom);
void ListText(const u8 *text, s32 x, s32 y, u8 bg, u8 slot);

/** Task_OptionsTextLanguage, 0x08010F90: left and right set the language of the menus, English or Japanese, until A or
 *  B. */
void Task_OptionsTextLanguage(void) {
  if (gRepeatedKeys & DPAD_LEFT) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    gLoadedSaveGame.uiLanguage = 1;
  } else if (gRepeatedKeys & DPAD_RIGHT) {
    m4aSongNumStart(SE_MENU_CURSOR_MOVE);
    gLoadedSaveGame.uiLanguage = 0;
  }

  DrawOptionsMenu();

  if (gPressedKeys & (A_BUTTON | B_BUTTON)) {
    m4aSongNumStart(SE_SELECT);
    gCurTask->main = CODE(Task_OptionsMenuMain);
  }
}

/** SpecialStageShowAll, 0x0802D278: the special stage's sprites and its last three backgrounds shown. */
void SpecialStageShowAll(void) { gDispCnt |= 0x1000 | 0xE00; }

/** SpecialStageNothing, 0x0802D2C0: nothing at all. */
void SpecialStageNothing(void) {}

/** SpecialStagePlayerSpeedUp, 0x0802D684: the special stage's player speeds up while jump is held, and slows down
 *  once hurt. */
void SpecialStagePlayerSpeedUp(struct SpStagePlayer *p) {
  if ((p->held & gUnknown_030060E0[0]) && !(1 & p->flags)) {
    p->accel = 0x100;
  } else {
    if (!(2 & p->flags)) {
      p->accel = 0;
    } else {
      p->accel = 0xFF00;
    }
  }
}

/** SpecialStageObjectSprite, 0x0802D6CC: an object's sprite started, on the tiles its kind has. */
void SpecialStageObjectSprite(struct SpStageObject *obj, struct Sprite *s) {
  s->graphics.dest = (void *)(OBJ_VRAM0 + (gUnknown_084801C4[obj->kind] << 5));
  s->graphics.size = 0;
  s->graphics.anim = obj->anim;
  s->variant = obj->variant;
  s->prevVariant = -1;
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
}

/** The memory of a task with room for tiles, as far as it is read here. */
struct TilesTask {
  /* 0x00 */ u8 unk0[16];
  /* 0x10 */ void *tiles;
};

/** TaskDestructor_Tiles, 0x0805238C: a task's room for tiles given back. */
void TaskDestructor_Tiles(struct Task *t) {
  struct TilesTask *task = TASK_DATA(t);
  VramFree(task->tiles);
}

/** A row of letters to write on a background, in a list. ui.h has it without what it holds. */
struct ListedText {
  /* 0x00 */ struct ListedText *next;
  /* 0x04 */ u8 letters[12];
  /* 0x10 */ s32 x;
  /* 0x14 */ s32 y;
  /* 0x18 */ s32 bg;
  /* 0x1C */ s32 slot;
  /* 0x20 */ u8 length;
};

#define FREE_TEXTS (*(struct ListedText **)&gUnknown_030063F0)
#define LISTED_TEXTS (*(struct ListedText *)&gUnknown_030063C0)

/** WriteListedTexts, 0x08052A70: every row of the list written on its background, and the list emptied. */
void WriteListedTexts(void) {
  struct ListedText *text = &LISTED_TEXTS;

  while (text->next != NULL) {
    struct Strc0 *slot;
    u32 map;
    u32 letter, col, row;

    text = text->next;
    slot = TASK_DATA(gTask_03006240);
    slot = &slot[text->slot];
    map = 0x06000000 + (text->y * 64 + (text->x + text->length) * 2 + ((gBgCntRegs[text->bg] & 0x1F00) << 3));

    for (letter = 0, col = 0; col < text->length; col++, letter++) {
      for (row = 0; row < slot->unkB; row++) {
        *(u16 *)(map + col * slot->unk4 + row * 64) = (text->letters[letter] - 0x20) * slot->unk4 + row;
      }
    }
  }

  text->next = FREE_TEXTS;
  FREE_TEXTS = LISTED_TEXTS.next;
  LISTED_TEXTS.next = NULL;
}

/** The first free row of the list taken for a text, up to its first space, and put at the list's end. */
static inline void PutInList(const u8 *letters, s32 x, s32 y, u8 bg, u8 slot) {
  if (FREE_TEXTS) {
    struct ListedText *text = FREE_TEXTS;
    s32 i;

    for (i = 0; i < 10; i++) {
      if (letters[i] == ' ') break;
    }
    text->length = i;

    if (i > 0) {
      s32 j = 0;
      struct ListedText *last;

      for (; j < text->length; j++) text->letters[j] = letters[j];

      text->x = x;
      text->y = y;
      text->bg = bg;
      text->slot = slot;

      last = &LISTED_TEXTS;
      while (last->next != NULL) last = last->next;

      last->next = text;
      FREE_TEXTS = text->next;
      text->next = NULL;
    }
  }
}

/** ListNumber, 0x08052B50: a number put in the list, without the zeros before it. */
void ListNumber(s32 number, u16 x, u16 y, u8 bg, u8 slot) {
  u8 digits[10];
  s32 i, zeros;

  digits[9] = 0;
  for (i = 8; i >= 0; i--) {
    u32 tenth = Div(number, 10);
    digits[i] = number - ((tenth << 3) + (tenth << 1)) + '0';
    number = tenth;
  }

  zeros = 0;
  for (i = 0; i < 10; i++) {
    if (digits[i] == '0') {
      zeros++;
    } else {
      break;
    }
  }

  PutInList(&digits[zeros], x, y, bg, slot);
}

/** DrawNumberTurned, 0x08052EBC: a number drawn turned and stretched, its last digit where the box says. */
void DrawNumberTurned(s32 number, struct UiTurnedText *box) {
  u8 digits[10];
  s32 i;
  s32 zeros = 0;

  box->length = 0;
  for (i = 9; i >= 0; i--) {
    u32 tenth = (u16)Div(number, 10);
    digits[i] = number - ((tenth << 3) + (tenth << 1)) + '0';
    number = (s16)tenth;
    box->length++;
  }

  for (i = 0; i < 10; i++) {
    if (digits[i] == '0') {
      zeros++;
      box->length--;
    } else {
      break;
    }
  }

  box->x -= ((box->length - 1) * (u16)box->scaleX) >> 5;
  UiDrawTextTurned(&digits[zeros], box);
}

/** ListText, 0x080534EC: a text of up to ten letters put in the list, up to its first space. */
void ListText(const u8 *letters, s32 x, s32 y, u8 bg, u8 slot) { PutInList(letters, x, y, bg, slot); }

/** UiNothing, 0x08054204: nothing at all. */
void UiNothing(void) {}

/** CongratsNothing, 0x08066D98: nothing at all. */
void CongratsNothing(void) {}

/** Task_DrawSprite, 0x08066E00: a sprite's next frame, where it is. */
void Task_DrawSprite(void) {
  struct Sprite *s = TASK_DATA(gCurTask);

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** The memory of the congratulations' task, as far as it is read here. */
struct CongratsResults {
  /* 0x00 */ u8 unk0[0x3C];
  /* 0x3C */ u32 wait;
};

/** CongratsResultsStep, 0x080684C0: the act's results after the congratulations: the pictures at one frame, and the
 *  count five later. */
void CongratsResultsStep(s32 frame) {
  struct CongratsResults *state = TASK_DATA(gCurTask);

  if (frame == 25) {
    UiGfxStackInit();
    LoadStageHudGfx();
  } else if (frame == 30) {
    state->wait = CreateStageResults(gUnknown_03004FEC, gUnknown_03005034);
  }
}

/** CongratsLastNothing, 0x08068504: nothing at all. */
void CongratsLastNothing(void) {}

/** An actor of the Emerald's scene (special_stage_emerald.c). */
struct EmeraldActor {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 frame;
  /* 0x34 */ s32 speedY;
  /* 0x38 */ s32 qY;
  /* 0x3C */ s32 speedX;
  /* 0x40 */ s32 qX;
};

extern const u16 gUnknown_08684540[][2];

/** Task_EmeraldSceneFallAway, 0x08069430: the character without the Emerald, falling with a speed of its own from the
 *  bottom of the screen. */
void Task_EmeraldSceneFallAway(void) {
  struct EmeraldActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  if (actor->frame == 0) {
    s->graphics.anim = gUnknown_08684540[gSelectedCharacter][0];
    s->variant = gUnknown_08684540[gSelectedCharacter][1];
    s->prevVariant = -1;
    actor->qY = 180 << 8;
  }

  actor->qX += actor->speedX;
  actor->qY += actor->speedY;

  s->x = actor->qX >> 8;
  s->y = actor->qY >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** EmeraldSceneNothing, 0x08069564: nothing at all. */
void EmeraldSceneNothing(void) {}

/** Task_EmeraldSceneDriftCopy, 0x080695B4: an actor who moves to the left until off the screen. */
void Task_EmeraldSceneDriftCopy(void) {
  struct EmeraldActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  actor->qX -= 1 << 8;
  if (actor->qX < -(100 << 8)) actor->qX = -(100 << 8);

  s->x = actor->qX >> 8;
  s->y = actor->qY >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}
