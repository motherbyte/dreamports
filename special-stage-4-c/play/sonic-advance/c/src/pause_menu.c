// The pause menu: the act stops with its sound, the word PAUSE over it, until Start is pressed again. In Time Attack the
// word takes turns with what A does, which leaves for its lobby.
#include "core.h"
#include "malloc.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "task.h"
#include "pause_menu.h"

void CreateTimeAttackLobbyScreen(void);
void m4aSongNumStart(u16 n);
void m4aMPlayAllContinue(void);

// the sound engine's players and songs, as far as the pause needs them
struct MP2KPlayerState;
void MPlayStop(struct MP2KPlayerState *player);
struct PausePlayer {
  /* 0x00 */ struct MP2KPlayerState *info;
  /* 0x04 */ void *track;
  /* 0x08 */ u8 unk8;
  /* 0x0A */ u16 unkA;
};
struct PauseSong {
  /* 0x00 */ const void *header;
  /* 0x04 */ u16 ms;
  /* 0x06 */ u16 me;
};
extern const struct PausePlayer gPausePlayers[];
extern const struct PauseSong gPauseSongs[];
#define NUM_PLAYERS 4

#define GAME_MODE_TIME_ATTACK 1
// the stage's flag that keeps the pause menu shut
#define STAGE_FLAG_DISABLE_PAUSE_MENU 0x20
// the sounds of the pause, and of something chosen
#define SE_PAUSE 142
#define SE_SELECT 106
// the sprites: the word, what A does in Time Attack by language, and what's behind each
#define ANIM_PAUSE 718
// (with room for what A does, which takes its place in Time Attack, and without)
#define TILES_PAUSE 64
#define TILES_PAUSE_ALONE 20
#define ANIM_PAUSE_TA 810
#define ANIM_PAUSE_BACKGROUND 720
#define TILES_PAUSE_BACKGROUND 48
#define ANIM_PAUSE_BACKGROUND_TA 809
#define TILES_PAUSE_BACKGROUND_TA 96
// the frames each of Time Attack's two is up for
#define PAUSE_TURN_FRAMES 60
// the middle of the screen
#define DISPLAY_CENTER_X 120
#define DISPLAY_CENTER_Y 80
// a sprite's drawing mode: see-through, and any
#define SPRITE_BLEND 0x80
#define SPRITE_MODE_MASK 0x180

/** The pause menu's task: what's behind, the word, and the frames the word has been up in Time Attack. */
struct PauseMenu {
  /* 0x00 */ struct Sprite back;
  /* 0x30 */ struct Sprite word;
  /* 0x60 */ u16 frames;
};

/** CreatePauseMenu, 0x0801A348: the pause menu's task and its two sprites in the middle of the screen, unless the stage
 *  keeps it shut. */
void CreatePauseMenu(void) {
  struct Task *t;
  struct PauseMenu *menu;
  struct Sprite *s;

  if (gStageFlags & STAGE_FLAG_DISABLE_PAUSE_MENU) return;

  t = TaskCreate(CODE(Task_PauseMenuInit), sizeof(struct PauseMenu), 0xFFFE, 4, CODE(TaskDestructor_PauseMenu));
  menu = TASK_DATA(t);
  menu->frames = 0;

  if (gGameMode == GAME_MODE_TIME_ATTACK) {
    s = &menu->back;
    s->graphics.dest = VramMalloc(TILES_PAUSE_BACKGROUND_TA);
    s->oamFlags = SPRITE_OAM_ORDER(1);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_PAUSE_BACKGROUND_TA;
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->x = DISPLAY_CENTER_X;
    s->y = DISPLAY_CENTER_Y;
    s->frameFlags = SPRITE_PRIORITY(0);
    UpdateSpriteAnimation(s);

    s = &menu->word;
    s->graphics.dest = VramMalloc(TILES_PAUSE);
    s->oamFlags = SPRITE_OAM_ORDER(1);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_PAUSE;
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->x = DISPLAY_CENTER_X;
    s->y = DISPLAY_CENTER_Y;
    s->frameFlags = SPRITE_PRIORITY(0);
    UpdateSpriteAnimation(s);
  } else {
    s = &menu->back;
    s->graphics.dest = VramMalloc(TILES_PAUSE_BACKGROUND);
    s->oamFlags = SPRITE_OAM_ORDER(1);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_PAUSE_BACKGROUND;
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->x = DISPLAY_CENTER_X;
    s->y = DISPLAY_CENTER_Y;
    s->frameFlags = SPRITE_PRIORITY(0);
    UpdateSpriteAnimation(s);

    s = &menu->word;
    s->graphics.dest = VramMalloc(TILES_PAUSE_ALONE);
    s->oamFlags = SPRITE_OAM_ORDER(1);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_PAUSE;
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->x = DISPLAY_CENTER_X;
    s->y = DISPLAY_CENTER_Y;
    s->frameFlags = SPRITE_PRIORITY(0);
    UpdateSpriteAnimation(s);
  }
}

/** Task_PauseMenuUpdate, 0x0801A530: a frame of the pause. Start goes on with the act and its sound. In Time Attack A
 *  leaves for its lobby, and the word and what A does take turns. Both are see-through while the screen is faded. */
void Task_PauseMenuUpdate(void) {
  struct PauseMenu *menu = TASK_DATA(gCurTask);

  if (gPressedKeys & START_BUTTON) {
    gFlags &= ~FLAGS_PAUSE_GAME;
    m4aMPlayAllContinue();
    TaskDestroy(gCurTask);
    return;
  }

  if (gGameMode == GAME_MODE_TIME_ATTACK && (gPressedKeys & A_BUTTON)) {
    gFlags &= ~FLAGS_PAUSE_GAME;
    m4aSongNumStart(SE_SELECT);

    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;

    CreateTimeAttackLobbyScreen();
  } else {
    if (gBldRegs.bldY > 0) {
      menu->word.frameFlags |= SPRITE_BLEND;
      menu->back.frameFlags |= SPRITE_BLEND;
    } else {
      menu->word.frameFlags &= ~SPRITE_MODE_MASK;
      menu->back.frameFlags &= ~SPRITE_MODE_MASK;
    }

    if (gGameMode == GAME_MODE_TIME_ATTACK) {
      if (++menu->frames >= PAUSE_TURN_FRAMES) {
        menu->frames = 0;

        if (menu->word.graphics.anim == ANIM_PAUSE) {
          menu->word.graphics.anim = ANIM_PAUSE_TA;
          menu->word.variant = gLoadedSaveGame.uiLanguage;
        } else {
          menu->word.graphics.anim = ANIM_PAUSE;
          menu->word.variant = 0;
        }

        UpdateSpriteAnimation(&menu->word);
      }
    }

    DisplaySprite(&menu->word);
    DisplaySprite(&menu->back);
  }
}

/** Task_PauseMenuInit, 0x0801A674: the pause's first frame: every player of the sound engine stops but the one the
 *  pause's own sound plays on, and the game's other tasks are held. */
void Task_PauseMenuInit(void) {
  u32 i;

  for (i = 0; i < NUM_PLAYERS; i++) {
    if (i != gPauseSongs[SE_PAUSE].ms) {
      MPlayStop(gPausePlayers[i].info);
    }
  }

  m4aSongNumStart(SE_PAUSE);

  gFlags |= FLAGS_PAUSE_GAME;

  gCurTask->main = CODE(Task_PauseMenuUpdate);
}

/** TaskDestructor_PauseMenu, 0x0801A6C8: the pause menu gone, its sprites' tiles given back. */
void TaskDestructor_PauseMenu(struct Task *t) {
  struct PauseMenu *menu = TASK_DATA(t);

  VramFree(menu->word.graphics.dest);
  VramFree(menu->back.graphics.dest);
}
