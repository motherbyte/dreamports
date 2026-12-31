// The end of the game: GAME OVER comes in and the act goes dark behind it. With a continue left, which winning a special
// stage gives when its emerald is already held, it turns over into the question of going on, with a count down from 9
// that A answers and B hurries. Without one, the save is written and the game goes back to SEGA's logo.
#include "core.h"
#include "dma.h"
#include "logos.h"
#include "save.h"
#include "screen.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "task.h"
#include "time.h"
#include "ui_draw.h"
#include "game_over.h"
#ifndef MATCHING
#include "stack.h"
#endif

struct SpriteTurn;
void TransformSprite(struct Sprite *s, struct SpriteTurn *turn);
void UiDrawTextFade(const char *text, struct GameOverB *box);
void VramFree(void *addr);
void m4aSoundVSyncOn(void);
void m4aSongNumStart(u16 n);
s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);

extern const s16 gSineTable[];
// the next free of the console's sets of turn and stretch values
extern u8 gOamMatrixIndex;

// the UI's pictures and their colours, as the menus load them
struct GameOverGraphic {
  /* 0x00 */ const u8 *tiles;
  /* 0x04 */ const u16 *palette;
  /* 0x08 */ u32 unk8;
  /* 0x0C */ u32 unkC;
  /* 0x10 */ u32 unk10;
  /* 0x14 */ u32 unk14;
  /* 0x18 */ u32 unk18;
};
extern const struct GameOverGraphic gUiGraphics[];
#define UIGFX_TIMER_DIGITS 32
#define UIGFX_OK 33
#define UIGFX_BLACK_BOX 45
// the tiles each takes
#define TILES_DIGITS 40
#define TILES_OK 16
#define TILES_BLACK_BOX 16
#define TILE_SIZE_4BPP 32

// the sound engine's players and songs, as far as waiting for a song's end needs them
struct GameOverPlayerState {
  /* 0x00 */ const void *song;
  /* 0x04 */ u32 status;
};
struct GameOverPlayer {
  /* 0x00 */ struct GameOverPlayerState *info;
  /* 0x04 */ void *track;
  /* 0x08 */ u8 unk8;
  /* 0x0A */ u16 unkA;
};
struct GameOverSong {
  /* 0x00 */ const void *header;
  /* 0x04 */ u16 ms;
  /* 0x06 */ u16 me;
};
extern const struct GameOverPlayer gPausePlayers[];
extern const struct GameOverSong gPauseSongs[];
#define MUS_GAME_OVER 37
#define PLAYER_TRACKS 0xFFFF
#define PLAYER_PAUSED 0x80000000

// the voice of each number counted, and the tiles of the words under the count
extern const u16 gContinueVoices[10];
extern const char gContinueHint[];

// why the game is over: no lives left with a continue to spend, or with none, and a third way nothing asks for, which
// has the question up at once
#define OVER_CAUSE_ZERO_LIVES 1
#define OVER_CAUSE_TIME_UP 2
#define OVER_CAUSE_CONTINUE 4

// the words' sprite, and which each is
#define ANIM_GAME_OVER 715
#define TILES_GAME_OVER 64
#define WORD_GAME 0
#define WORD_OVER 1
#define WORD_CONTINUE_LEFT 2
#define WORD_CONTINUE_RIGHT 3
// Egg Rocket Zone, whose camera needs telling
#define LEVEL_EGG_ROCKET 10
#define CAMERA_STOPPED 0x2000
// a sprite's drawing: see-through, and turned and stretched
#define SPRITE_BLEND 0x80
#define SPRITE_TURNED 0x20
// the windows of the screen
#define DISPCNT_WINDOWS 0xE000
#define DISPCNT_WIN0_ON 0x2000
// the screen, and where the words stop on it
#define DISPLAY_WIDTH 240
#define WORDS_X 128
#define WORDS_Y 60
// a quarter of a turn, in the sine table's steps, and how thin a turned word gets
#define QUARTER_TURN 256
#define THINNEST 10
#define COS(angle) (gSineTable[(angle) + QUARTER_TURN] >> 6)
// how long each number of the count is up, its three parts, and the count's length
#define COUNT_FRAMES 120
#define COUNT_IN 20
#define COUNT_OUT 80

/** How a sprite is turned, stretched and placed. */
struct SpriteTurn {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  /* 0x0A */ u16 fillerA;   // the console's compiler ends it on a word
};

/** The words' task: GAME and OVER, the frames it has been up, why, and whether A was pressed. */
struct GameOverScreen {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 filler30[0xC];
  /* 0x3C */ struct Sprite s2;
  /* 0x6C */ u8 filler6C[0xC];
  /* 0x78 */ u32 frames;
  /* 0x7C */ u32 cause;
  /* 0x80 */ u8 goesOn;
};

/** The words under the count: their box, the frames they have been up, and their black box's tiles. */
struct ContinueHint {
  /* 0x00 */ struct GameOverB box;
  /* 0x18 */ u32 frames;
  /* 0x1C */ void *vram;
};

/** The fade: its state, the pictures' tiles it frees as it goes, and its frames. */
struct GameOverFade {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ void *ok;
  /* 0x10 */ void *digits;
  /* 0x14 */ void *blackBox;
  /* 0x18 */ u32 frames;
};

/** The count: the other tasks it moves on, its frames, and its pictures' tiles. */
struct ContinueCount {
  /* 0x00 */ u8 filler0[0x18];
  /* 0x18 */ struct GameOverScreen *screen;
  /* 0x1C */ struct ContinueHint *hint;
  /* 0x20 */ struct GameOverFade *fade;
  /* 0x24 */ u32 frames;
  /* 0x28 */ u16 unk28;
  /* 0x2C */ void *digits;
  /* 0x30 */ void *ok;
};

/** Where the three pictures go in video memory. */
struct ContinueVram {
  /* 0x00 */ void *ok;
  /* 0x04 */ void *digits;
  /* 0x08 */ void *blackBox;
};

/** GameOverLoadGfx, 0x08055C1C: the count's digits, the OK and the black box put in video memory. */
void GameOverLoadGfx(struct ContinueVram *vram) {
  struct Strc_80528AC gfx;

  UiGfxStackInit();

  gfx.uiGfxID = UIGFX_TIMER_DIGITS;
  gfx.unk2B = 4;
  gfx.tiles = gUiGraphics[UIGFX_TIMER_DIGITS].tiles;
  gfx.palette = gUiGraphics[UIGFX_TIMER_DIGITS].palette;
  gfx.tilesSize = TILES_DIGITS * TILE_SIZE_4BPP;
  gfx.paletteSize = 32;
  gfx.unk28 = 6;
  gfx.vramC = vram->digits;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[UIGFX_TIMER_DIGITS].unk8;
  gfx.unk0.unk8 = gUiGraphics[UIGFX_TIMER_DIGITS].unkC;
  gfx.unk0.unk9 = gUiGraphics[UIGFX_TIMER_DIGITS].unk10;
  gfx.unk0.unkA = gUiGraphics[UIGFX_TIMER_DIGITS].unk14;
  gfx.unk0.unkB = gUiGraphics[UIGFX_TIMER_DIGITS].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = UIGFX_OK;
  gfx.unk2B = 5;
  gfx.tiles = gUiGraphics[UIGFX_OK].tiles;
  gfx.palette = gUiGraphics[UIGFX_OK].palette;
  gfx.tilesSize = TILES_OK * TILE_SIZE_4BPP;
  gfx.paletteSize = 32;
  gfx.unk28 = 6;
  gfx.vramC = vram->ok;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[UIGFX_OK].unk8;
  gfx.unk0.unk8 = gUiGraphics[UIGFX_OK].unkC;
  gfx.unk0.unk9 = gUiGraphics[UIGFX_OK].unk10;
  gfx.unk0.unkA = gUiGraphics[UIGFX_OK].unk14;
  gfx.unk0.unkB = gUiGraphics[UIGFX_OK].unk18;
  sub_80528AC(&gfx);

  gfx.uiGfxID = UIGFX_BLACK_BOX;
  gfx.unk2B = 14;
  gfx.tiles = gUiGraphics[UIGFX_BLACK_BOX].tiles;
  gfx.palette = gUiGraphics[UIGFX_BLACK_BOX].palette;
  gfx.tilesSize = TILES_BLACK_BOX * TILE_SIZE_4BPP;
  gfx.paletteSize = 32;
  gfx.unk28 = 6;
  gfx.vramC = vram->blackBox;
  gfx.unk2A = 13;
  gfx.unk0.unk4 = gUiGraphics[UIGFX_BLACK_BOX].unk8;
  gfx.unk0.unk8 = gUiGraphics[UIGFX_BLACK_BOX].unkC;
  gfx.unk0.unk9 = gUiGraphics[UIGFX_BLACK_BOX].unk10;
  gfx.unk0.unkA = gUiGraphics[UIGFX_BLACK_BOX].unk14;
  gfx.unk0.unkB = gUiGraphics[UIGFX_BLACK_BOX].unk18;
  sub_80528AC(&gfx);
}

/** CreateGameOverScreen, 0x08055D9C: the game over: its two words, its song, the fade behind it, and with a continue
 *  to spend the count and the words under it. */
void CreateGameOverScreen(u8 cause) {
  struct Task *t = NULL;
  struct Task *t2;
  struct GameOverScreen *screen;
  struct Sprite *s;
  struct ContinueVram vram;

  if ((s8)gCurrentLevel == LEVEL_EGG_ROCKET) {
    gStageCamera.unk26 |= CAMERA_STOPPED;
  }

  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;
  gWinRegs[0] = 0;
  gWinRegs[2] = 0;
  gWinRegs[1] = 0;
  gWinRegs[3] = 0;

  t2 = TaskCreate(CODE(Task_GameOverScreenInit), sizeof(struct GameOverScreen), 0x2000, 0,
                  CODE(TaskDestructor_GameOverScreen));
  screen = TASK_DATA(t2);
  screen->frames = 0;
  screen->cause = cause;
  screen->goesOn = 0;

  s = &screen->s;
  s->graphics.dest = VramMalloc(TILES_GAME_OVER);
  s->graphics.size = 0;
  s->frameFlags = SPRITE_BLEND;
  s->x = DISPLAY_WIDTH + 16;
  s->y = 0;
  s->oamFlags = 3;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;

  m4aSongNumStart(MUS_GAME_OVER);

  if (cause & (OVER_CAUSE_ZERO_LIVES | OVER_CAUSE_TIME_UP)) {
    s->graphics.anim = ANIM_GAME_OVER;
    s->variant = WORD_GAME;
  } else if (cause & OVER_CAUSE_CONTINUE) {
    s->graphics.anim = ANIM_GAME_OVER;
    s->variant = WORD_CONTINUE_LEFT;
  }

  s = &screen->s2;
  s->graphics.dest = VramMalloc(TILES_GAME_OVER);
  s->graphics.size = 0;
  s->frameFlags = SPRITE_BLEND;
  s->x = 20;
  s->y = 120;
  s->oamFlags = 3;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;

  if (cause & (OVER_CAUSE_ZERO_LIVES | OVER_CAUSE_TIME_UP)) {
    s->graphics.anim = ANIM_GAME_OVER;
    s->variant = WORD_OVER;
  } else if (cause & OVER_CAUSE_CONTINUE) {
    s->graphics.anim = ANIM_GAME_OVER;
    s->variant = WORD_CONTINUE_RIGHT;
  }

  {
    struct ContinueHint *hint;
    struct GameOverFade *fade;
    struct ContinueCount *count;

    if (cause & (OVER_CAUSE_ZERO_LIVES | OVER_CAUSE_CONTINUE)) {
      t2 = TaskCreate(CODE(Task_ContinueHintWait), sizeof(struct ContinueHint), 0x2000, 0, NULL);
      hint = TASK_DATA(t2);
      hint->frames = 0;
      hint->box.qUnkA = -0x100;
      hint->box.unkC = 90;
      hint->box.unkE = 8;
      hint->box.unk10 = 14;
      hint->box.unk12 = 6;
      hint->box.unk16 = 1;
      hint->box.unk8 = 10;
      hint->vram = VramMalloc(TILES_BLACK_BOX);

      t = TaskCreate(CODE(Task_ContinueFadeWait), sizeof(struct GameOverFade), 0x2000, 0,
                     CODE(TaskDestructor_GameOverFade));
      fade = TASK_DATA(t);
      fade->frames = 0;
      fade->fade.unk0 = 0;
      fade->fade.unk2 = 1;
      fade->fade.unk4 = 1;
      fade->fade.unk6 = 0;
      fade->fade.unk8 = 64;
      fade->fade.unkA = 1;

      t2 = TaskCreate(CODE(Task_ContinueCountdownWait), sizeof(struct ContinueCount), 0x2000, 0, NULL);
      count = TASK_DATA(t2);
      count->frames = 0;
      count->unk28 = 9;
      count->digits = VramMalloc(TILES_DIGITS);
      count->ok = VramMalloc(TILES_OK);
      count->hint = hint;
      count->screen = screen;
      count->fade = fade;
      vram.blackBox = hint->vram;
      vram.ok = count->ok;
      vram.digits = count->digits;
      fade->blackBox = vram.blackBox;
      fade->ok = vram.ok;
      fade->digits = vram.digits;
    } else if (cause & OVER_CAUSE_TIME_UP) {
      t = TaskCreate(CODE(Task_GameOverFadeWait), sizeof(struct GameOverFade), 0x2000, 0,
                     CODE(TaskDestructor_GameOverFade));
      fade = TASK_DATA(t);
      fade->frames = 0;
      fade->fade.unk0 = 0;
      fade->fade.unk2 = 1;
      fade->fade.unk4 = 1;
      fade->fade.unk6 = 0;
      fade->fade.unk8 = 96;
      fade->fade.unkA = 1;
      vram.blackBox = VramMalloc(TILES_BLACK_BOX);
      vram.ok = VramMalloc(TILES_OK);
      vram.digits = VramMalloc(TILES_DIGITS);
      fade->blackBox = vram.blackBox;
      fade->ok = vram.ok;
      fade->digits = vram.digits;
    }
  }

#ifndef MATCHING
  // with the bugs fixed the HUD keeps its colours on this frame too, where on the cartridge the count's pictures put
  // theirs in the same row until the words load the row's next (gameover.js hudPalette)
  {
    extern int sa_fixes_on(void);
    if (sa_fixes_on()) {
      u16 row[16];
      s32 i;
      for (i = 0; i < 16; i++) row[i] = gObjPalette[6 * 16 + i];
      GameOverLoadGfx(&vram);
      for (i = 0; i < 16; i++) gObjPalette[6 * 16 + i] = row[i];
      return;
    }
  }
#endif
  GameOverLoadGfx(&vram);
}

/** Task_GameOverScreenInit, 0x08056050: the words kept off the screen's right for a second. */
void Task_GameOverScreenInit(void) {
  struct GameOverScreen *screen = TASK_DATA(gCurTask);
  s16 frames = screen->frames;
  struct Sprite *s;

  screen->s.x = DISPLAY_WIDTH + 64;
  screen->s.y = WORDS_Y;
  screen->s2.x = DISPLAY_WIDTH + 64;
  screen->s2.y = WORDS_Y;

  screen->frames = ++frames;

  if (frames >= 60) {
    screen->s.frameFlags = 0;
    screen->s2.frameFlags = 0;
    gCurTask->main = CODE(Task_GameOverSlideIn);
  }

  s = &screen->s;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s = &screen->s2;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_GameOverSlideIn, 0x080560CC: the words come in from the right over half a second. */
void Task_GameOverSlideIn(void) {
  struct GameOverScreen *screen = TASK_DATA(gCurTask);
  s16 frames = screen->frames;
  u16 since;
  struct Sprite *s;
  s16 x;

  since = frames - 60;
  x = DISPLAY_WIDTH - ((184 * since) / 30);
  screen->s.x = x + 64;
  screen->s.y = WORDS_Y;
  screen->s2.x = x + 64;
  screen->s2.y = WORDS_Y;

  screen->frames = ++frames;

  if (frames >= 90) {
    gCurTask->main = CODE(Task_GameOverHeld);
  }

  s = &screen->s;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  s = &screen->s2;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_GameOverHeld, 0x08056158: the words held for half a second, and then what follows by why the game is over. */
void Task_GameOverHeld(void) {
  struct GameOverScreen *screen = TASK_DATA(gCurTask);
  s16 frames = screen->frames;
  struct Sprite *s = &screen->s;
  struct Sprite *s2 = &screen->s2;

  s->x = WORDS_X;
  s->y = WORDS_Y;
  s2->x = WORDS_X;
  s2->y = WORDS_Y;

  screen->frames = ++frames;

  if (frames >= 120) {
    s->frameFlags = SPRITE_BLEND;
    s2->frameFlags = SPRITE_BLEND;

    if (screen->cause & OVER_CAUSE_ZERO_LIVES) {
      gCurTask->main = CODE(Task_GameOverTurnOut);
    } else if (screen->cause & OVER_CAUSE_TIME_UP) {
      gCurTask->main = CODE(Task_GameOverTurnAway);
    } else {
      gCurTask->main = CODE(Task_ContinueHeld);
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);
}

/** Task_GameOverTurnAway, 0x080561E4: no continue left: the words stay a while, turn away, and the screen is left. */
void Task_GameOverTurnAway(void) {
  struct GameOverScreen *screen = TASK_DATA(gCurTask);
  s16 frames = screen->frames;
  struct Sprite *s = &screen->s;
  struct Sprite *s2 = &screen->s2;
  struct SpriteTurn turn;

  screen->frames = ++frames;

  if (frames >= 217) {
    s16 angle;
    u16 since;

    s2->frameFlags = SPRITE_BLEND | SPRITE_TURNED | gOamMatrixIndex++;
    s->frameFlags = SPRITE_BLEND | SPRITE_TURNED | gOamMatrixIndex++;

    since = frames - 248;
    angle = 32 - since;

    turn.rotation = 0;
    turn.scaleX = COS(angle * 16);
    if (turn.scaleX < THINNEST) turn.scaleX = THINNEST;
    turn.scaleY = 0x100;
    turn.x = WORDS_X - 1;
    turn.y = WORDS_Y;
    TransformSprite(s, &turn);

    turn.rotation = 0;
    turn.scaleX = COS(angle * 16);
    if (turn.scaleX < THINNEST) turn.scaleX = THINNEST;
    turn.scaleY = 0x100;
    turn.x = turn.x;
    turn.y = WORDS_Y;
    TransformSprite(s2, &turn);
  }

  if (frames >= 233) {
    if (frames >= 248) {
      gCurTask->main = CODE(Task_GameOverLeave);
    }
  } else {
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
    UpdateSpriteAnimation(s2);
    DisplaySprite(s2);
  }
}

/** Task_GameOverTurnOut, 0x08056314: a continue to spend: the words turn a quarter over 16 frames, until they're seen
 *  from the side, and become the question's. */
void Task_GameOverTurnOut(void) {
  struct GameOverScreen *screen = TASK_DATA(gCurTask);
  s16 frames = screen->frames;
  struct Sprite *s = &screen->s;
  struct Sprite *s2 = &screen->s2;
  struct SpriteTurn turn;
  u16 since;
  s32 scaled;
  s16 angle;

  since = frames - 120;
  scaled = since * QUARTER_TURN;
  angle = scaled / 16;

  s->frameFlags = SPRITE_TURNED | gOamMatrixIndex++;
  s->frameFlags |= SPRITE_BLEND;

  turn.rotation = 0;
  turn.scaleX = COS(angle);
  if (turn.scaleX < THINNEST) turn.scaleX = THINNEST;
  turn.scaleY = 0x100;
  turn.x = WORDS_X - 1;
  turn.y = WORDS_Y;
  TransformSprite(s, &turn);

  s2->frameFlags = SPRITE_TURNED | gOamMatrixIndex++;
  s2->frameFlags |= SPRITE_BLEND;

  turn.rotation = 0;
  turn.scaleX = COS(angle);
  if (turn.scaleX < THINNEST) turn.scaleX = THINNEST;
  turn.scaleY = 0x100;
  turn.x = turn.x;
  turn.y = WORDS_Y;
  TransformSprite(s2, &turn);

  screen->frames = ++frames;

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  if (frames >= 136) {
    s->graphics.anim = ANIM_GAME_OVER;
    s->variant = WORD_CONTINUE_LEFT;
    s2->graphics.anim = ANIM_GAME_OVER;
    s2->variant = WORD_CONTINUE_RIGHT;

    gCurTask->main = CODE(Task_ContinueTurnIn);
  }
}

/** Task_ContinueTurnIn, 0x08056458: the question turns to the front over the next 16 frames. */
void Task_ContinueTurnIn(void) {
  struct GameOverScreen *screen = TASK_DATA(gCurTask);
  s16 frames = screen->frames;
  struct Sprite *s = &screen->s;
  struct Sprite *s2 = &screen->s2;
  struct SpriteTurn turn;
  u16 since;
  s32 scaled;
  s16 angle;

  since = frames - 136;
  scaled = since * QUARTER_TURN;
  angle = scaled / 16;

  s->frameFlags = SPRITE_TURNED | gOamMatrixIndex++;
  s->frameFlags |= SPRITE_BLEND;

  turn.rotation = 0;
  angle = QUARTER_TURN - angle;
  turn.scaleX = COS(angle);
  turn.scaleX = turn.scaleX + 1;
  if (turn.scaleX < THINNEST) turn.scaleX = THINNEST;
  turn.scaleY = 0x100;
  turn.x = WORDS_X - 1;
  turn.y = WORDS_Y;
  TransformSprite(s, &turn);

  s2->frameFlags = SPRITE_TURNED | gOamMatrixIndex++;
  s2->frameFlags |= SPRITE_BLEND;

  turn.rotation = 0;
  turn.scaleX = COS(angle);
  turn.scaleX = turn.scaleX + 1;
  if (turn.scaleX < THINNEST) turn.scaleX = THINNEST;
  turn.scaleY = 0x100;
  turn.x = WORDS_X;
  turn.y = WORDS_Y;
  TransformSprite(s2, &turn);

  screen->frames = ++frames;

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  if (frames >= 152) {
    gCurTask->main = CODE(Task_ContinueHeld);
  }
}

/** Task_ContinueHeld, 0x08056590: the question up while the count runs, and then turning away. */
void Task_ContinueHeld(void) {
  struct GameOverScreen *screen = TASK_DATA(gCurTask);
  s16 frames = screen->frames;
  struct Sprite *s = &screen->s;
  struct Sprite *s2 = &screen->s2;
  struct SpriteTurn turn;

  s->x = WORDS_X;
  s->y = WORDS_Y;
  s->frameFlags = SPRITE_BLEND;

  s2->x = WORDS_X;
  s2->y = WORDS_Y;
  s2->frameFlags = SPRITE_BLEND;

  screen->frames = ++frames;

  if (frames >= 1433) {
    s16 angle;
    u16 since;

    s2->frameFlags = SPRITE_BLEND | SPRITE_TURNED | gOamMatrixIndex++;
    s->frameFlags = SPRITE_BLEND | SPRITE_TURNED | gOamMatrixIndex++;

    since = frames - 1464;
    angle = 32 - since;

    turn.rotation = 0;
    turn.scaleX = COS(angle * 16);
    if (turn.scaleX < THINNEST) turn.scaleX = THINNEST;
    turn.scaleY = 0x100;
    turn.x = WORDS_X - 1;
    turn.y = WORDS_Y;
    TransformSprite(s, &turn);

    turn.rotation = 0;
    turn.scaleX = COS(angle * 16);
    if (turn.scaleX < THINNEST) turn.scaleX = THINNEST;
    turn.scaleY = 0x100;
    turn.x = turn.x;
    turn.y = WORDS_Y;
    TransformSprite(s2, &turn);
  }

  if (frames >= 1449) {
    if (frames >= 1464) {
      m4aMPlayAllStop();
      m4aSoundVSyncOff();
      gCurTask->main = CODE(Task_GameOverLeave);
    }
  } else {
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
    UpdateSpriteAnimation(s2);
    DisplaySprite(s2);
  }
}

/** Task_ContinueHintSlideIn, 0x080566E0: the words under the count come in from the left. */
void Task_ContinueHintSlideIn(void) {
  struct ContinueHint *hint = TASK_DATA(gCurTask);
  s16 frames = hint->frames;

  hint->frames = ++frames;
  hint->box.qUnkA += 12;
  if (hint->box.qUnkA > 0) hint->box.qUnkA = 0;

  UiDrawTextFade(gContinueHint, &hint->box);

  if (frames >= 182) {
    gCurTask->main = CODE(Task_ContinueHintHeld);
    hint->box.qUnkA = 0;
    hint->frames = 0;
  }
}

/** Task_ContinueCountdown, 0x08056738: a frame of the count from 9: each number comes in from the left, grows for a
 *  second and leaves to the right, with its voice. B goes to the next number, A goes on with the game, and the count
 *  over ends it. */
void Task_ContinueCountdown(void) {
  struct ContinueCount *count = TASK_DATA(gCurTask);
  s16 frames = count->frames;
  struct UiTurnedText box;
  u8 *letter;
  u8 text[1];
  s16 part;
  u8 number;

  box.y = 91;
  box.palette = 6;
  box.order = 0;
  box.slot = 4;
  box.length = sizeof(text);
  box.unk16 = 1;

  part = frames / COUNT_FRAMES;
  number = ')' - (u16)part;
  letter = &text[0];
  *letter = number;
  part = frames % COUNT_FRAMES;

  if (part > COUNT_OUT) {
    part -= COUNT_OUT;
    box.x = ((part * 116) / 18) + 116;

    if (*letter >= ' ') {
      box.scaleX = 0x100;
      box.scaleY = 0x100;
      box.rotation = 0;
      box.set = gOamMatrixIndex++;
      UiDrawTextTurned(letter, &box);
    }
  } else if (part > COUNT_IN) {
    part -= COUNT_IN;
    box.scaleX = 497 - part * 4;
    box.scaleY = box.scaleX;
    box.rotation = 0;
    box.set = gOamMatrixIndex++;
    box.x = 104;
    box.y = 83;
    UiDrawTextTurned(letter, &box);
  } else {
    box.x = (part * 116) / 20;

    if (*letter >= ' ') {
      box.scaleX = 0x100;
      box.scaleY = 0x100;
      box.rotation = 0;
      box.set = gOamMatrixIndex++;
      UiDrawTextTurned(letter, &box);
    }
  }

  if (frames >= 10 * COUNT_FRAMES) {
    gCurTask->main = CODE(Task_DestroyContinueCountdown);
  }

  if (gPressedKeys & B_BUTTON) {
    struct ContinueHint *hint;
    s32 whole;
    s16 next;

    part = Div(frames, COUNT_FRAMES);
    part++;
    frames = part * COUNT_FRAMES;

    hint = count->hint;
    whole = 10 * COUNT_FRAMES;
    next = part;
    hint->frames = whole - (10 - next) * COUNT_FRAMES;
    count->fade->frames = 1382 - (10 - next) * COUNT_FRAMES;
    count->screen->frames = 1382 - (10 - next) * COUNT_FRAMES;
  }

  if (gPressedKeys & A_BUTTON) {
    gCurTask->main = CODE(Task_ContinueChosen);
    count->frames = 0;
    count->screen->goesOn = 1;
  } else {
    part = frames + 1;
    count->frames = part;
  }

  if (Mod(count->frames, COUNT_FRAMES) == 60) {
    m4aSongNumStart(gContinueVoices[Div(count->frames, COUNT_FRAMES)]);
  }
}

/** Task_ContinueChosen, 0x0805693C: A pressed: the OK comes in, grows and leaves as a number does, and then the fade
 *  and the words are sent to their ends. */
void Task_ContinueChosen(void) {
  struct ContinueCount *count = TASK_DATA(gCurTask);
  s16 frames = count->frames;
  struct UiTurnedText box;
  u8 *letter;
  u8 text[1];
  s16 part;

  box.y = 84;
  box.palette = 6;
  box.order = 0;
  box.slot = 5;
  box.length = sizeof(text);
  box.unk16 = 1;

  letter = &text[0];
  *letter = ' ';
  part = frames;

  if (part > COUNT_OUT) {
    part -= COUNT_OUT;
    box.x = ((part * 116) / 18) + 116;

    if (*letter >= ' ') {
      box.scaleX = 0x100;
      box.scaleY = 0x100;
      box.rotation = 0;
      box.set = gOamMatrixIndex++;
      UiDrawTextTurned(letter, &box);
    }
  } else if (part > COUNT_IN) {
    part -= COUNT_IN;
    box.scaleX = 497 - part * 4;
    box.scaleY = box.scaleX;
    box.rotation = 0;
    box.set = gOamMatrixIndex++;
    box.x = 88;
    box.y = 68;
    UiDrawTextTurned(letter, &box);
  } else {
    box.x = (part * 116) / 20;

    if (*letter >= ' ') {
      box.scaleX = 0x100;
      box.scaleY = 0x100;
      box.rotation = 0;
      box.set = gOamMatrixIndex++;
      UiDrawTextTurned(letter, &box);
    }
  }

  if (frames >= COUNT_FRAMES) {
    gCurTask->main = CODE(Task_DestroyContinueCountdown);
    count->fade->frames = 1382;
    count->screen->frames = 1464;
  }

  part = frames + 1;
  count->frames = part;
}

/** Every task goes, and the backgrounds and pictures waiting to be copied are dropped. */
#define LEAVE_THE_ACT()                                         \
  {                                                             \
    TasksDestroyInPriorityRange(0, 0xFFFF);                     \
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;   \
    gBgSpritesCount = 0;                                        \
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;      \
  }

/** Task_GameOverLeave, 0x08056A94: the screen white until the song ends or is stopped. Then the save is written with
 *  the sound stopped and the interrupts held, and the act starts again, or the game goes back to SEGA's logo. */
void Task_GameOverLeave(void) {
  struct GameOverScreen *screen = TASK_DATA(gCurTask);
  struct GameOverPlayerState *player = gPausePlayers[gPauseSongs[MUS_GAME_OVER].ms].info;

  gBldRegs.bldCnt = 0xFF;
  gBldRegs.bldY = 0x10;

  TIME(0x08056A94, 0x08056AD4, (player->status & PLAYER_TRACKS) == 0 ? 0x08056ADD : 0x08056AD7, IW, IW, ROM, ROM, IW, IW,
       IW);
#ifndef MATCHING
  if ((player->status & PLAYER_TRACKS) != 0) {
    TIME(0x08056AD6, 0x08056AD8, (player->status & PLAYER_PAUSED) ? 0x08056ADD : 0x08056ADB);
    if (!(player->status & PLAYER_PAUSED)) TIME(0x08056ADA, 0x08056ADA, 0x08056C5B);
  }
#endif
  if ((player->status & PLAYER_TRACKS) == 0 || (player->status & PLAYER_PAUSED)) {
    u16 irqEnable;
    // (words, as the registers that hold them, which the save's writing leaves on the stack)
    u32 irqMasterEnable, dispStat;

    TIME(0x08056ADC, 0x08056ADE, 0x08097919);
    m4aMPlayAllStop();
    TIME(0x08056AE0, 0x08056AE2, 0x08097DE9);
    m4aSoundVSyncOff();

    gFlags |= FLAGS_8000;
    irqEnable = REG_READ16(REG_IE);
#ifndef MATCHING
    // (the original keeps it on the stack)
    gba_stack_store(4, irqEnable, 4);
#endif
    irqMasterEnable = REG_READ16(REG_IME);
    // (for the console's time: the instructions before DISPSTAT's read, whose H-blank bit the time decides)
    TIME(0x08056AE4, 0x08056AFC, 0x08056AFF, IW, 0x04000200, IW, 0x04000208);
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
    TIME(0x08056AFE, 0x08056B7C, 0x08012D4D, 0x04000004, 0x04000200, 0x04000200, 0x04000208, 0x04000208, 0x04000004,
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

    TIME(0x08056B7E, 0x08056B96, 0x08097E65, IW, 0x04000200, 0x04000200, 0x04000208, 0x04000208, 0x04000004, 0x04000004);
    m4aSoundVSyncOn();
    gFlags &= ~FLAGS_8000;
    gDispCnt &= ~DISPCNT_WINDOWS;

    TIME(0x08056B98, 0x08056BB8, screen->goesOn ? 0x08056BBB : 0x08056C39, IW, IW, IW, IW, IW);
    if (screen->goesOn) {
      TIME(0x08056BBA, 0x08056BC0, 0x08001955);
      LEAVE_THE_ACT();
      TIME(0x08056BC2, 0x08056BDA, 0x0803DBA1, IW, IW, IW, IW, IW);
      ApplyGameStageSettingsAndStart();
      TIME(0x08056BDC, 0x08056BDC, 0x08056C5B);
    } else {
      TIME(0x08056C38, 0x08056C3E, 0x08001955);
      LEAVE_THE_ACT();
      TIME(0x08056C40, 0x08056C58, 0x0800CFB9, IW, IW, IW, IW, IW);
      CreateSegaLogo();
    }
  }
  TIME(0x08056C5A, 0x08056C68, BACK);
}

/** TaskDestructor_GameOverScreen, 0x08056C80: the words' tiles given back, and the screen left white. */
void TaskDestructor_GameOverScreen(struct Task *t) {
  struct GameOverScreen *screen = TASK_DATA(t);

  VramFree(screen->s.graphics.dest);
  VramFree(screen->s2.graphics.dest);

  gBldRegs.bldCnt = 0xFF;
  gBldRegs.bldY = 0x10;
}

/** Task_ContinueFadeWait, 0x08056CAC: the fade waiting two seconds, with the windows off. */
void Task_ContinueFadeWait(void) {
  struct GameOverFade *fade = TASK_DATA(gCurTask);
  s16 frames = fade->frames;

  fade->frames = ++frames;

  if (frames >= 120) {
    gDispCnt &= ~DISPCNT_WINDOWS;
    gDispCnt |= DISPCNT_WIN0_ON;
    gDispCnt &= ~DISPCNT_WINDOWS;

    gCurTask->main = CODE(Task_ContinueFadeStart);
  }
}

/** Task_ContinueFadeStart, 0x08056CFC: the act darkens while GAME OVER turns. */
void Task_ContinueFadeStart(void) {
  struct GameOverFade *fade = TASK_DATA(gCurTask);
  s16 frames = fade->frames;

  sub_805423C(&fade->fade);
  gDispCnt |= DISPCNT_WIN0_ON;

  fade->frames = ++frames;

  if (frames >= 136) {
    gCurTask->main = CODE(Task_ContinueFadeOn);
  }
}

/** Task_ContinueFadeOn, 0x08056D4C: the act goes on darkening while the question turns in. */
void Task_ContinueFadeOn(void) {
  struct GameOverFade *fade = TASK_DATA(gCurTask);
  s16 frames = fade->frames;

  sub_805423C(&fade->fade);
  gDispCnt |= DISPCNT_WIN0_ON;

  fade->frames = ++frames;

  if (frames >= 152) {
    gCurTask->main = CODE(Task_ContinueFadeHeld);
  }
}

/** Task_ContinueFadeHeld, 0x08056D9C: the act kept as dark as it is while the count runs. */
void Task_ContinueFadeHeld(void) {
  struct GameOverFade *fade = TASK_DATA(gCurTask);
  s16 frames = fade->frames;

  fade->frames = ++frames;

  sub_80543A4(&fade->fade);
  gDispCnt |= DISPCNT_WIN0_ON;

  if (frames >= 1382) {
    gCurTask->main = CODE(Task_ContinueFadeOut);
  }
}

/** Task_GameOverFadeWait, 0x08056DF0: with no continue, the fade waiting two seconds. */
void Task_GameOverFadeWait(void) {
  struct GameOverFade *fade = TASK_DATA(gCurTask);
  s16 frames = fade->frames;

  fade->frames = ++frames;

  if (frames >= 120) {
    gDispCnt &= ~DISPCNT_WINDOWS;
    gCurTask->main = CODE(Task_GameOverFadeOut);
  }
}

/** Task_GameOverFadeOut, 0x08056E30: with no continue, the fade to the end, a third of a step a frame. */
void Task_GameOverFadeOut(void) {
  struct GameOverFade *fade = TASK_DATA(gCurTask);
  s16 frames = fade->frames;
  u16 since;
  u16 step;
  s32 steps;

  since = frames - 120;
  steps = since * 32;
  step = steps / 96;

  sub_805423C(&fade->fade);
  gDispCnt |= DISPCNT_WIN0_ON;

  fade->frames = ++frames;

  if (step >= 96) {
    gCurTask->main = CODE(Task_DestroyGameOverFade);
  }
}

/** Task_ContinueFadeOut, 0x08056E90: the count over, the fade to the end. */
void Task_ContinueFadeOut(void) {
  struct GameOverFade *fade = TASK_DATA(gCurTask);
  s16 frames = fade->frames;

  fade->frames = ++frames;

  sub_805423C(&fade->fade);
  gDispCnt |= DISPCNT_WIN0_ON;

  if (frames + 14 >= 1478) {
    gCurTask->main = CODE(Task_DestroyGameOverFade);
  }
}

/** Task_DestroyGameOverFade, 0x08056EE8: the fade's last frame. */
void Task_DestroyGameOverFade(void) { TaskDestroy(gCurTask); }

/** TaskDestructor_GameOverFade, 0x08056EFC: the three pictures' tiles given back. */
void TaskDestructor_GameOverFade(struct Task *t) {
  struct GameOverFade *fade = TASK_DATA(t);

  VramFree(fade->ok);
  VramFree(fade->blackBox);
  VramFree(fade->digits);
}

/** Task_ContinueHintWait, 0x08056F20: the words under the count waiting for it. */
void Task_ContinueHintWait(void) {
  struct ContinueHint *hint = TASK_DATA(gCurTask);
  s16 frames = hint->frames;

  hint->frames = ++frames;

  if (frames >= 162) {
    gCurTask->main = CODE(Task_ContinueHintSlideIn);
  }
}

/** Task_ContinueHintHeld, 0x08056F4C: the words under the count, up. */
void Task_ContinueHintHeld(void) {
  struct ContinueHint *hint = TASK_DATA(gCurTask);

  UiDrawTextFade(gContinueHint, &hint->box);
}

/** Task_ContinueCountdownWait, 0x08056F6C: the count waiting for the question to have turned in. */
void Task_ContinueCountdownWait(void) {
  struct ContinueCount *count = TASK_DATA(gCurTask);
  s16 frames = count->frames;

  count->frames = ++frames;

  if (frames >= 182) {
    count->frames = 0;
    gCurTask->main = CODE(Task_ContinueCountdown);
  }
}

/** Task_DestroyContinueCountdown, 0x08056F9C: the count's last frame. */
void Task_DestroyContinueCountdown(void) { TaskDestroy(gCurTask); }
