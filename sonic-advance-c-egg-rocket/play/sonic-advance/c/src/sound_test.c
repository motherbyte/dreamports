// The sound test, from the Options menu: Amy dances with maracas on a drum to the song picked with left and
// right, whose number is on a star that grows and shrinks to it.
#include "core.h"
#include "save.h"
#include "screen.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "time.h"
#include "ui.h"
#include "ui_draw.h"

struct MP2KPlayerState {
  /* 0x00 */ void *songHeader;
  /* 0x04 */ u32 status;
};
extern struct MP2KPlayerState gMPlayInfo_BGM;
extern struct MP2KPlayerState gMPlayInfo_SE1;
extern struct MP2KPlayerState gMPlayInfo_SE2;
extern struct MP2KPlayerState gMPlayInfo_SE3;
void m4aMPlayFadeOut(struct MP2KPlayerState *mplayInfo, u16 speed);
void m4aMPlayContinue(struct MP2KPlayerState *mplayInfo);
void m4aSongNumStart(u16 n);

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
void CreateOptionsMenu(void);

/** How a sprite is turned, stretched and placed, as TransformSprite takes it. */
struct SpriteTransform {
  /* 0x00 */ u16 rotation;
  /* 0x02 */ s16 qScaleX;
  /* 0x04 */ s16 qScaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  /* 0x0A */ u16 filler0A; // (the console's compiler rounds a struct up to a word, and others don't)
};
void TransformSprite(struct Sprite *s, struct SpriteTransform *transform);

#define SE_RETURN 107
#define A_BUTTON 0x0001
#define B_BUTTON 0x0002
#define DPAD_RIGHT 0x0010
#define DPAD_LEFT 0x0020
// how many songs there are, and how many more once the save has them all
#define NUM_SONGS 39
#define NUM_SONGS_ALL 42
// Amy's animations: waving, waiting, dancing and blowing a kiss
#define ANIM_AMY_BYE 0x355
#define ANIM_AMY_IDLE 0x356
#define ANIM_AMY_SHAKE 0x357
#define ANIM_AMY_KISS 0x358
// and what she does, the frames each lasts for, and the frame she's done waving
#define AMY_WAVES 0
#define AMY_WAITS 1
#define AMY_DANCES 2
#define AMY_KISSES 3
#define AMY_FRAMES 120
#define SPRITE_FLAG_X_FLIP 0x400
// the star's middle
#define STAR_X 76
#define STAR_Y 92
#define DIGIT_ZERO 0x20

#define SIN(angle) (gSineTable[(angle)])
#define SHIFT_RIGHT(x, n) ((x) >> (n))
#define GET_BIT(x, n) (SHIFT_RIGHT((x), (n)) & 1)

/** The sound test's task: its fade, the tasks of what it shows, how many frames it has gone, the song picked, whether
 *  one plays, a bit for each player of songs that does, which way the song last went, and the frames until B stops
 *  another. */
struct SoundTest {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Task *number;
  /* 0x10 */ struct Task *amy;
  /* 0x14 */ struct Task *buttonB;
  /* 0x18 */ struct Task *star;
  /* 0x1C */ struct Task *scenery;
  /* 0x20 */ struct Task *arrows;
  /* 0x24 */ s32 frames;
  /* 0x28 */ u8 song;
  /* 0x29 */ u8 playing;
  /* 0x2A */ u8 players;
  /* 0x2B */ u8 moved;
  /* 0x2C */ u8 stopWait;
};

/** What one of the sound test's tasks shows: up to four sprites, each turned its own way, the song's number, and what
 *  the sound test tells it: its frames, the song, what to do, and how far along it is. */
struct SoundTestPart {
  /* 0x000 */ struct Sprite s;
  /* 0x030 */ struct SpriteTransform transform;
  /* 0x03C */ struct Sprite s2;
  /* 0x06C */ struct SpriteTransform transform2;
  /* 0x078 */ struct Sprite s3;
  /* 0x0A8 */ struct SpriteTransform transform3;
  /* 0x0B4 */ struct Sprite s4;
  /* 0x0E4 */ struct SpriteTransform transform4;
  /* 0x0F0 */ struct GameOverB box;
  /* 0x108 */ s32 frames;
  /* 0x10C */ u8 song;
  /* 0x10D */ u8 action;
  /* 0x10E */ u16 count;
  /* 0x110 */ s8 slide;
  /* 0x111 */ u8 filler111[3];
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

extern const s16 gSineTable[];
extern const struct UiGraphics gUiGraphics[];
/** The background's layout, the songs in their order, and how far the arrows are from the number, an eighth of a second
 *  at a time. */
extern const u8 sSoundTestLayout[0x800];
extern const u16 sSoundTestSongIds[NUM_SONGS_ALL];
extern const u8 sSoundTestArrowOffsets[8];

void *LoadSoundTestGraphics(void);
void Task_SoundTest(void);
void Task_SoundTestAmy(void);
void Task_SoundTestStar(void);
void Task_SoundTestNumber(void);
void Task_SoundTestToOptions(void);
void Task_SoundTestButtonB(void);
void Task_SoundTestScenery(void);
void Task_SoundTestArrows(void);

/** What Amy does next. */
static inline void SetAmy(u8 action) {
  struct SoundTest *test = TASK_DATA(gCurTask);
  struct SoundTestPart *amy = TASK_DATA(test->amy);
  amy->action = action;
  amy->count = AMY_FRAMES;
}

/** What Amy does next, dancing from the first frame of it. */
static inline void SetAmyDancing(u8 action) {
  struct SoundTest *test = TASK_DATA(gCurTask);
  struct SoundTestPart *amy = TASK_DATA(test->amy);
  amy->action = action;
  amy->count = AMY_FRAMES;

  {
    struct Sprite *s = &amy->s;
    s->prevVariant = 0xFF;
    s->graphics.anim = ANIM_AMY_SHAKE;
    s->variant = 0;
    UpdateSpriteAnimation(s);
  }
}

/** A part's own memory, before it's told anything. */
#define CLEAR_PART(part) \
  (part)->frames = 0;    \
  (part)->song = 0;      \
  (part)->action = 0;    \
  (part)->count = 0;     \
  (part)->slide = 0

/** A sprite of the sound test: its tiles, its animation, its place, its order and how it's drawn. */
#define SET_SPRITE(s, tiles, animation, picture, left, top, order, none, flags) \
  (s)->graphics.dest = (void *)(tiles);                                         \
  (s)->graphics.anim = (animation);                                             \
  (s)->variant = (picture);                                                     \
  (s)->graphics.size = 0;                                                       \
  (s)->x = (left);                                                              \
  (s)->y = (top);                                                               \
  (s)->oamFlags = (order);                                                      \
  (s)->qAnimDelay = 0;                                                          \
  (s)->prevVariant = (none);                                                    \
  (s)->animSpeed = 0x10;                                                        \
  (s)->palId = 0;                                                               \
  (s)->hitboxes[0].index = -1;                                                  \
  (s)->frameFlags = (flags)

/** (For the console's time.) The stores before a quarter of the star is turned. */
#define REC18 IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW
#define REC25 IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW

/** A quarter of the star, turned by a quarter more than the last. (For the console's time: the run of the
 *  original's before it's turned, from `from` to `to`, and its stores.) */
#define SET_STAR(s, tf, flags, from, to, stores)                                          \
  SET_SPRITE(s, 0x06010C80, 0x36C, 0, STAR_X, STAR_Y, SPRITE_OAM_ORDER(18), -1, (flags)); \
  (tf)->rotation = 0xC8;                                                                  \
  (tf)->qScaleX = 0x101;                                                                  \
  (tf)->qScaleY = 0x101;                                                                  \
  (tf)->x = STAR_X;                                                                       \
  (tf)->y = STAR_Y;                                                                       \
  TIME(from, to, 0x080037D1, stores);                                                     \
  TransformSprite(s, tf);                                                                 \
  TIME((to) + 2, (to) + 6, 0x080034CD);                                                   \
  UpdateSpriteAnimation(s);                                                               \
  TIME((to) + 8, (to) + 12, 0x08004159);                                                  \
  DisplaySprite(s)

/** LoadSoundTestGraphics, 0x0805E980: the background's tiles, colours and layout, and the digits' tiles, which it gives
 *  the place of. */
void *LoadSoundTestGraphics(void) {
  struct Strc_80528AC gfx;

  TIME(0x0805E980, 0x0805E98E, 0x08053641);
  UiGfxStackInit();

  gfx.uiGfxID = 0x3D;
  gfx.unk2B = 1;
  gfx.tiles = gUiGraphics[gfx.uiGfxID].tiles;
  gfx.palette = gUiGraphics[gfx.uiGfxID].palette;
  gfx.tilesSize = 0x800;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 0;
  gfx.unk29 = 0;
  gfx.layout = sSoundTestLayout;
  gfx.layoutSize = sizeof(sSoundTestLayout);
  gfx.unk2A = 0x15;
  gfx.unk0.unk4 = gUiGraphics[gfx.uiGfxID].unk8;
  gfx.unk0.unk8 = gUiGraphics[gfx.uiGfxID].unkC;
  gfx.unk0.unk9 = gUiGraphics[gfx.uiGfxID].unk10;
  gfx.unk0.unkA = gUiGraphics[gfx.uiGfxID].unk14;
  gfx.unk0.unkB = gUiGraphics[gfx.uiGfxID].unk18;
  TIME(0x0805E990, 0x0805EA4A, 0x08052879, IW, IW, IW, ROM, IW, ROM, IW, IW, IW, IW, ROM, IW, ROM, IW, IW, ROM, IW,
       IW, ROM, IW, IW, ROM, IW);
  sub_80528AC(&gfx);

  gfx.uiGfxID = 0;
  gfx.unk2B = 0;
  gfx.tiles = gUiGraphics[0].tiles + 0x400;
  gfx.palette = gUiGraphics[0].palette;
  gfx.vramC = (u8 *)0x06013480;
  gfx.tilesSize = 0x280;
  gfx.paletteSize = 0x20;
  gfx.unk28 = 15;
  gfx.unk2A = 0xD;
  gfx.unk0.unk4 = gUiGraphics[0].unk8;
  gfx.unk0.unk8 = gUiGraphics[0].unkC;
  gfx.unk0.unk9 = gUiGraphics[0].unk10;
  gfx.unk0.unkA = gUiGraphics[0].unk14;
  gfx.unk0.unkB = gUiGraphics[0].unk18;
  TIME(0x0805EA4C, 0x0805EA92, 0x08052879, IW, IW, ROM, ROM, IW, IW, ROM, ROM, IW, ROM, IW, ROM, IW, ROM, IW);
  sub_80528AC(&gfx);
  TIME(0x0805EA94, 0x0805EAA4, BACK);

  return gfx.vramC;
}

/** CreateSoundTest, 0x0805EAB4: the sound test's screen, its task and one for each thing on it: Amy, the star, the
 *  arrows, the B button's label, the song's number and what stays still, with the song that played faded out. */
void CreateSoundTest(void) {
  struct Sprite *s;
  struct SpriteTransform *tf;
  struct StrcUi_805423C *fade;
  struct Task *t;
  struct SoundTest *test;
  struct SoundTestPart *part;
  struct SoundTestPart *part2;
  u8 i;

  for (i = 0; i < 10; i++) {
    gKeysFirstRepeatIntervals[i] = 20;
    gKeysContinuedRepeatIntervals[i] = 8;
    TIME(i == 0 ? 0x0805EAB4 : 0x0805EACA, 0x0805EADA, i < 9 ? 0x0805EACB : 0x0805EADD, IW, IW);
  }

  TIME(0x0805EADC, 0x0805EADE, 0x080535C9);
  sub_80535FC();
  gDispCnt = 0x1140;
  gBgCntRegs[0] = 0x1E07;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;

  TIME(0x0805EAE0, 0x0805EB08, 0x08001589, IW, IW, IW, IW);
  test = TASK_DATA(TaskCreate(CODE(Task_SoundTest), sizeof(struct SoundTest), 0x2000U, 0U, NULL));
  fade = &test->fade;
  test->frames = 0;
  test->song = 0;
  test->playing = 0;
  test->players = 0;
  test->moved = 0;
  test->stopWait = 0;
  fade->unk0 = 0;
  fade->unk2 = 1;
  fade->unk4 = 2;
  fade->unk6 = 0;
  fade->unk8 = 0x100;
  fade->unkA = 1;

  TIME(0x0805EB0A, 0x0805EB58, 0x08001589, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  t = TaskCreate(CODE(Task_SoundTestAmy), sizeof(struct SoundTestPart), 0x2020U, 0U, NULL);
  part = TASK_DATA(t);
  part->frames = 0;
  part->song = 0;
  part->slide = 0;
  part->action = AMY_WAVES;
  part->count = 60;
  test->amy = t;

  s = &part->s;
  SET_SPRITE(s, 0x06010020, ANIM_AMY_SHAKE, 0, 180, 120, 0, 0xFF, 0x2000);
  TIME(0x0805EB5A, 0x0805EBCA, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
  UpdateSpriteAnimation(s);

  TIME(0x0805EBCC, 0x0805EBDA, 0x08001589);
  t = TaskCreate(CODE(Task_SoundTestStar), sizeof(struct SoundTestPart), 0x2020U, 0U, NULL);
  part2 = TASK_DATA(t);
  s = &part2->s;
  CLEAR_PART(part2);
  test->star = t;

  tf = &part2->transform;
  SET_STAR(s, tf, 0x3067, 0x0805EBDC, 0x0805EC70, REC25);
  s = &part2->s2;
  tf = &part2->transform2;
  SET_STAR(s, tf, 0x3068, 0x0805EC7E, 0x0805ECE2, REC18);
  s = &part2->s3;
  tf = &part2->transform3;
  SET_STAR(s, tf, 0x3069, 0x0805ECF0, 0x0805ED54, REC18);
  s = &part2->s4;
  tf = &part2->transform4;
  SET_STAR(s, tf, 0x307B, 0x0805ED62, 0x0805EDC6, REC18);

  TIME(0x0805EDD4, 0x0805EDE2, 0x08001589);
  t = TaskCreate(CODE(Task_SoundTestArrows), sizeof(struct SoundTestPart), 0x2020U, 0U, NULL);
  part = TASK_DATA(t);
  s = &part->s;
  CLEAR_PART(part);
  test->arrows = t;
  SET_SPRITE(s, 0x06011C80, 0x366, 2, 100, 93, 0, -1, 0);
  TIME(0x0805EDE4, 0x0805EE52, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x0805EE54, 0x0805EE58, 0x08004159);
  DisplaySprite(s);

  TIME(0x0805EE5A, 0x0805EE68, 0x08001589);
  t = TaskCreate(CODE(Task_SoundTestButtonB), sizeof(struct SoundTestPart), 0x2020U, 0U, NULL);
  part = TASK_DATA(t);
  CLEAR_PART(part);
  test->buttonB = t;

  s = &part->s;
  SET_SPRITE(s, 0x06012040, 0x366, 0, 98, 136, SPRITE_OAM_ORDER(4), -1, 0x2000);
  TIME(0x0805EE6A, 0x0805EEA6, 0x0805EF75, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  TIME(0x0805EF74, 0x0805EFAC, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  TIME(0x0805EFAE, 0x0805EFBE, 0x08001589);
  t = TaskCreate(CODE(Task_SoundTestNumber), sizeof(struct SoundTestPart), 0x2040U, 0U, NULL);
  part = TASK_DATA(t);
  CLEAR_PART(part);
  test->number = t;

  part->box.qUnkA = 0;
  part->box.unkC = 82;
  part->box.unkE = 1;
  part->box.unk10 = 0;
  part->box.unk12 = 15;
  part->box.unk16 = 1;
  part->box.unk8 = 0x40;

  TIME(0x0805EFC0, 0x0805F028, 0x08001589, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  t = TaskCreate(CODE(Task_SoundTestScenery), sizeof(struct SoundTestPart), 0x2020U, 0U, NULL);
  part2 = TASK_DATA(t);
  s = &part2->s;
  CLEAR_PART(part2);
  test->scenery = t;

  SET_SPRITE(s, 0x06012600, 0x36A, 0, 0, 0, SPRITE_OAM_ORDER(5), -1, 0x2000);
  TIME(0x0805F02A, 0x0805F09E, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
  UpdateSpriteAnimation(s);
  s = &part2->s2;
  SET_SPRITE(s, 0x06013200, 0x369, 0, 26, 136, SPRITE_OAM_ORDER(5), -1, 0x2000);
  TIME(0x0805F0A0, 0x0805F0EA, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  s = &part2->s3;
  SET_SPRITE(s, 0x06011CC0, 0x367, 0, 17, 24, SPRITE_OAM_ORDER(2), -1, 0x2000);
  TIME(0x0805F0EC, 0x0805F136, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  s = &part2->s4;
  SET_SPRITE(s, 0x06012380, 0x36B, 0, 180, 144, SPRITE_OAM_ORDER(4), -1, 0x2000);
  TIME(0x0805F138, 0x0805F182, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  TIME(0x0805F184, 0x0805F18A, 0x0809797D);
  m4aMPlayFadeOut(&gMPlayInfo_BGM, 1U);
  TIME(0x0805F18C, 0x0805F192, 0x0809797D);
  m4aMPlayFadeOut(&gMPlayInfo_SE1, 1U);
  TIME(0x0805F194, 0x0805F19A, 0x0809797D);
  m4aMPlayFadeOut(&gMPlayInfo_SE2, 1U);
  TIME(0x0805F19C, 0x0805F1A2, 0x0809797D);
  m4aMPlayFadeOut(&gMPlayInfo_SE3, 1U);

  TIME(0x0805F1A4, 0x0805F1A8, 0x08054371);
  sub_80543A4(&test->fade);
  TIME(0x0805F1AA, 0x0805F1AC, 0x0805E981);
  LoadSoundTestGraphics();
  TIME(0x0805F1AE, 0x0805F1BC, BACK);
}

/** One of the players of songs, whose bit is `bit`: whether it plays, with Amy's kiss as it stops. */
#define CHECK_PLAYER(player, bit)                                               \
  if ((player).status & 0xFFFF) {                                               \
    test->players |= (bit);                                                     \
  } else {                                                                      \
    if (((bit) & test->players) && (frames > 100U) && (test->fade.unk4 != 1)) { \
      SetAmy(AMY_KISSES);                                                       \
    }                                                                           \
    test->players &= ~(bit);                                                    \
  }

/** Task_SoundTest, 0x0805F254: a frame of the sound test: the background slides, left and right pick a song, A plays it
 *  and B stops it, or goes back to the Options menu when none plays, and each part is told of it. */
void Task_SoundTest(void) {
  struct SoundTestPart *number;
  struct SoundTestPart *amy;
  struct SoundTestPart *buttonB;
  struct SoundTestPart *star;
  struct SoundTestPart *scenery;
  struct SoundTestPart *arrows;
  struct Task *t;
  s32 next;
  s32 count;
  u32 frames;
  u8 i;
  u8 song;
  u32 scrollX, scrollY;

  struct SoundTest *test = TASK_DATA(gCurTask);

  t = test->number;
  number = TASK_DATA(t);
  amy = TASK_DATA(test->amy);
  buttonB = TASK_DATA(test->buttonB);
  star = TASK_DATA(test->star);
  scenery = TASK_DATA(test->scenery);
  arrows = TASK_DATA(test->arrows);
  frames = test->frames;
  frames++;
  if ((test->fade.unk4 == 1) && ((s32)test->fade.unk6 > 0x1FFF)) {
    TaskDestroy(t);
    TaskDestroy(test->amy);
    TaskDestroy(test->buttonB);
    TaskDestroy(test->star);
    TaskDestroy(test->scenery);
    TaskDestroy(test->arrows);
    gCurTask->main = CODE(Task_SoundTestToOptions);
    return;
  }
  scrollX = (u16)gBgScrollRegs[0][0] + 1;
  scrollY = (u16)gBgScrollRegs[0][1] + 1;
  gBgScrollRegs[0][0] = scrollX & 0xFF;
  gBgScrollRegs[0][1] = scrollY & 0xFF;
  song = test->song;
  if (DPAD_LEFT & gRepeatedKeys) {
    if (song == 0) {
      if (gLoadedSaveGame.unk424 != 0) {
        song = NUM_SONGS_ALL - 1;
      } else {
        song = NUM_SONGS - 1;
      }
    } else {
      song -= 1;
    }
    test->moved = 0xFF;
    number->slide = -1;
    number->count = 8;
  } else if (DPAD_RIGHT & gRepeatedKeys) {
    if (gLoadedSaveGame.unk424 != 0) {
      next = song + 1;
      count = NUM_SONGS_ALL;
    } else {
      next = song + 1;
      count = NUM_SONGS;
    }
    song = (u8)Mod(next, count);
    test->moved = 1;
    number->slide = 1;
    number->count = 0;
  }

  if (number->slide != 0) {
    if (number->slide > 0) {
      if (++number->count == 8) {
        number->slide = 0;
      }
    } else {
      if (number->count != 0) {
        number->count--;
      } else {
        number->slide = 0;
      }
    }
  }

  number->song = song;
  amy->song = song;
  buttonB->song = song;
  star->song = song;
  scenery->song = song;
  arrows->song = song;

  test->song = song;

  if (frames == 2) {
    m4aMPlayContinue(&gMPlayInfo_BGM);
    m4aMPlayContinue(&gMPlayInfo_SE1);
    m4aMPlayContinue(&gMPlayInfo_SE2);
    m4aMPlayContinue(&gMPlayInfo_SE3);
  }

  if (sub_805423C(&test->fade) && (A_BUTTON & gPressedKeys) && (frames <= 120U) && !(B_BUTTON & gPressedKeys)) {
    frames = 121;
    SetAmyDancing(AMY_DANCES);
  }

  if ((frames > 1U) && (A_BUTTON & gPressedKeys) && (test->fade.unk4 != 1) && (frames > 120U)
      && !(B_BUTTON & gPressedKeys)) {
    m4aMPlayFadeOut(&gMPlayInfo_BGM, 1U);
    m4aMPlayFadeOut(&gMPlayInfo_SE1, 1U);
    m4aMPlayFadeOut(&gMPlayInfo_SE2, 1U);
    m4aMPlayFadeOut(&gMPlayInfo_SE3, 1U);
    m4aSongNumStart(sSoundTestSongIds[song]);

    SetAmy(AMY_DANCES);
  } else {
    for (i = 0; i < 4; i++) {
      if (i == 0) {
        CHECK_PLAYER(gMPlayInfo_BGM, 1)
      } else if (i == 1) {
        CHECK_PLAYER(gMPlayInfo_SE1, 2)
      } else if (i == 2) {
        CHECK_PLAYER(gMPlayInfo_SE2, 4)
      } else {
        CHECK_PLAYER(gMPlayInfo_SE3, 8)
      }
    }
  }
  if ((test->players != 0) && (test->fade.unk4 != 1)) {
    if (frames > 120U) {
      SetAmy(AMY_DANCES);
      test->playing = 1;
    }
  } else {
    test->playing = 0;
  }

  if (B_BUTTON & gPressedKeys) {
    if ((test->fade.unk4 != 1) && (test->playing == 0) && (test->stopWait == 0) && (frames > 120)) {
      if (!(A_BUTTON & gPressedKeys)) {
        m4aSongNumStart(SE_RETURN);
        test->frames = 0;
        test->fade.unk4 = 1;
        test->fade.unk6 = 0x2000 - (u16)test->fade.unk6;
        test->fade.unk8 = 0xC0;

        SetAmy(AMY_WAVES);
        SetAmy(AMY_WAVES);
        SetAmy(AMY_WAVES);
      }
    }
    if ((B_BUTTON & gPressedKeys) && (test->fade.unk4 != 1) && (test->playing != 0)) {
      if (test->stopWait == 0) {
        for (i = 0; i < 4; i++) {
          if (i == 0) {
            if (GET_BIT(test->players, i)) {
              test->stopWait = 10;
              m4aMPlayFadeOut(&gMPlayInfo_BGM, 1U);
            }
          } else if (i == 1) {
            if (GET_BIT(test->players, i)) {
              test->stopWait = 10;
              m4aMPlayFadeOut(&gMPlayInfo_SE1, 1U);
            }
          } else if (GET_BIT(test->players, i)) {
            test->stopWait = 10;
            m4aMPlayFadeOut(&gMPlayInfo_SE3, 1U);
          }
        }

        goto tell;
      }
    }
  }
  if (test->stopWait != 0) {
    test->stopWait -= 1;
  }
tell:
  number->action = test->playing;
  buttonB->action = test->playing;
  star->action = test->playing;
  scenery->action = test->playing;
  arrows->action = test->playing;
  number->frames = frames;
  amy->frames = frames;
  buttonB->frames = frames;
  star->frames = frames;
  scenery->frames = frames;
  arrows->frames = frames;
  test->frames = frames;
}

/** Task_SoundTestAmy, 0x0805F91C: a frame of Amy: waving as the screen comes and goes, waiting, dancing to one side and
 *  then the other, or blowing a kiss as the song ends. */
void Task_SoundTestAmy(void) {
  s32 frames;

  struct SoundTestPart *amy = TASK_DATA(gCurTask);

  frames = amy->frames;
  if ((amy->action == AMY_WAVES) || ((u32)frames < AMY_FRAMES)) {
    amy->s.x = 180;
    amy->s.y = 120;
    amy->s.graphics.anim = ANIM_AMY_BYE;
    amy->s.variant = 0;
    if (frames == AMY_FRAMES - 1) {
      amy->s.prevVariant = 0xFF;
      amy->action = AMY_WAITS;
      amy->s.graphics.anim = ANIM_AMY_IDLE;
      amy->s.variant = 0;
    }
    amy->s.frameFlags &= ~SPRITE_FLAG_X_FLIP;
  } else if (amy->action == AMY_WAITS) {
    amy->s.x = 180;
    amy->s.y = 120;
    amy->s.graphics.anim = ANIM_AMY_IDLE;
    amy->s.variant = 0;
    amy->s.frameFlags &= ~SPRITE_FLAG_X_FLIP;
  } else if (amy->action == AMY_DANCES) {
    if (Mod(frames, 250) < 120) {
      amy->s.x = 164;
      amy->s.y = 120;
      amy->s.graphics.anim = ANIM_AMY_SHAKE;
      amy->s.variant = 0;
      amy->s.frameFlags &= ~SPRITE_FLAG_X_FLIP;
    } else if ((Mod(frames, 250) > 124) && (Mod(frames, 250) < 245)) {
      amy->s.x = 196;
      amy->s.y = 120;
      amy->s.graphics.anim = ANIM_AMY_SHAKE;
      amy->s.variant = 0;
      amy->s.frameFlags |= SPRITE_FLAG_X_FLIP;
    } else {
      amy->s.x = 180;
      amy->s.y = 120;
      amy->s.graphics.anim = ANIM_AMY_SHAKE;
      amy->s.variant = 1;
      amy->count = 5;
    }
  } else if (amy->action == AMY_KISSES) {
    amy->s.x = 180;
    amy->s.y = 120;
    amy->s.graphics.anim = ANIM_AMY_KISS;
    amy->s.variant = 0;

    if (--amy->count == 0) {
      amy->s.prevVariant = 0xFF;
      amy->action = AMY_WAITS;
      amy->s.graphics.anim = ANIM_AMY_IDLE;
      amy->s.variant = 0;
    }

    amy->s.frameFlags &= ~SPRITE_FLAG_X_FLIP;
  }
  UpdateSpriteAnimation(&amy->s);
  DisplaySprite(&amy->s);
}

/** A quarter of the star drawn, turned by `angle` and stretched by the beat. */
#define DRAW_STAR(s, tf, angle)                    \
  (tf)->rotation = (angle);                        \
  (tf)->qScaleX = (SIN(star->count) >> 8) + 0x100; \
  (tf)->qScaleY = (SIN(star->count) >> 8) + 0x100; \
  (tf)->x = STAR_X;                                \
  (s)->x = STAR_X;                                 \
  (tf)->y = STAR_Y;                                \
  (s)->y = STAR_Y;                                 \
  TransformSprite(s, tf);                          \
  DisplaySprite(s)

/** Task_SoundTestStar, 0x0805FAA0: a frame of the star, which grows and shrinks while a song plays, and goes on
 *  until it's back at its size once none does. */
void Task_SoundTestStar(void) {
  struct SoundTestPart *star = TASK_DATA(gCurTask);
  struct Sprite *s = &star->s;
  struct SpriteTransform *tf = &star->transform;

  if (star->action != 0) {
    star->count += 0x10;
    star->count &= 0x3FF;
  } else {
    if (star->count != 4) {
      if (star->count < 0x200) {
        star->count += 0x10;
        if (star->count > 0x200) {
          star->count = 4;
        }
      } else {
        star->count += 0x10;

        if (star->count > 0x3FF) {
          star->count = 4;
        }
      }
    }
  }

  DRAW_STAR(s, tf, 0);
  s = &star->s2;
  tf = &star->transform2;
  DRAW_STAR(s, tf, 0x100);
  s = &star->s3;
  tf = &star->transform3;
  DRAW_STAR(s, tf, 0x200);
  s = &star->s4;
  tf = &star->transform4;
  DRAW_STAR(s, tf, 0x300);
}

/** Task_SoundTestNumber, 0x0805FC54: a frame of the song's number, from 1, in as many digits as it takes, in the middle
 *  of its place. */
void Task_SoundTestNumber(void) {
  struct GameOverB *box;
  s16 *x;
  s32 left;
  u8 song;
  u8 digit;
  struct SoundTestPart *number = TASK_DATA(gCurTask);

  song = number->song + 1;
  left = 0;
  number->box.unkC = 82;
  if ((u32)song > 99U) {
    digit = Div((s32)song, 100) + DIGIT_ZERO;
    number->box.qUnkA = 64;
    sub_805321C(&digit, &number->box);
  } else {
    if (song >= 10) {
      left = 5;
    } else {
      left = 10;
    }
  }
  x = &number->box.qUnkA;
  box = &number->box;
  if ((u32)song > 9U) {
    digit = (s8)(Div(Mod(song, 100), 10) + DIGIT_ZERO);
    *x = 74 - left;
    sub_805321C(&digit, box);
  }
  digit = (s8)(Mod(song, 10) + DIGIT_ZERO);
  *x = 84 - left;
  sub_805321C(&digit, box);
}

/** SetSoundTestAmyDancing, 0x0805FD20: Amy starts to dance, from the first frame of it. */
void SetSoundTestAmyDancing(void) {
  struct SoundTest *test = TASK_DATA(gCurTask);
  struct SoundTestPart *amy = TASK_DATA(test->amy);
  amy->action = AMY_DANCES;
  amy->count = AMY_FRAMES;

  {
    struct Sprite *s = &amy->s;
    s->prevVariant = -1;
    s->graphics.anim = ANIM_AMY_SHAKE;
    s->variant = 0;
    UpdateSpriteAnimation(s);
  }
}

/** Task_SoundTestToOptions, 0x0805FD7C: the sound test gone, with its fade, and the Options menu back. */
void Task_SoundTestToOptions(void) {
  gDispCnt &= ~0xE000;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;
  TaskDestroy(gCurTask);

  CreateOptionsMenu();
}

/** Task_SoundTestButtonB, 0x0805FDB0: a frame of the B button's label: STOP while a song plays, and EXIT otherwise. */
void Task_SoundTestButtonB(void) {
  u32 frames;

  struct SoundTestPart *buttonB = TASK_DATA(gCurTask);

  frames = buttonB->frames;
  if ((buttonB->action != 0) && (frames > 24)) {
    buttonB->s.prevVariant = -1;
    buttonB->s.variant = 0;
  } else {
    buttonB->s.prevVariant = -1;
    buttonB->s.variant = 1;
  }
  UpdateSpriteAnimation(&buttonB->s);
  DisplaySprite(&buttonB->s);
}

/** Task_SoundTestScenery, 0x0805FE14: a frame of what stays still: the red corner, the A button's label, the
 *  screen's name and the drum Amy's on, a half of it and the same the other way round. */
void Task_SoundTestScenery(void) {
  struct SoundTestPart *scenery = TASK_DATA(gCurTask);
  struct Sprite *s = &scenery->s;

  s = &scenery->s;
  DisplaySprite(s);

  s = &scenery->s2;
  DisplaySprite(s);

  s = &scenery->s3;
  DisplaySprite(s);

  s = &scenery->s4;
  s->frameFlags &= ~SPRITE_FLAG_X_FLIP;
  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLAG_X_FLIP;
  DisplaySprite(s);
}

/** Task_SoundTestArrows, 0x0805FE78: a frame of the arrows either side of the number, going out and back. */
void Task_SoundTestArrows(void) {
  struct SoundTestPart *arrows = TASK_DATA(gCurTask);
  struct Sprite *s = &arrows->s;
  u8 out;
  u32 frames = arrows->frames;

  s->frameFlags &= ~SPRITE_FLAG_X_FLIP;
  out = sSoundTestArrowOffsets[(frames >> 3) % 8];
  s->x = out + 102;
  DisplaySprite(s);
  s->frameFlags |= SPRITE_FLAG_X_FLIP;
  s->x = 52 - out;
  DisplaySprite(s);
}

/** SetSoundTestAmy, 0x0805FED8: what Amy does next. */
void SetSoundTestAmy(u8 action) {
  struct SoundTest *test = TASK_DATA(gCurTask);
  struct SoundTestPart *amy = TASK_DATA(test->amy);
  amy->action = action;
  amy->count = AMY_FRAMES;
}
