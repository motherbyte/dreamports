// The true ending, after the Moon Zone: the save gets every act, the earth is seen from the moon with the results over
// it, "A few days later" shows on black, Tails flies the Tornado over the sea, and four pictures follow, the third
// turning from its old colours to its own and the last under three lines of congratulations. Then the staff credits.
//
// One task counts each scene's frames and fades it in and out, and hands its count to the tasks of what's on screen.
// Sources: SAT-R/sa1 at fdd8956, src/game/extra_stage_results.c.
#include "true_ending.h"
#include "core.h"
#include "dma.h"
#include "save.h"
#include "stage_init.h"
#include "time.h"

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
void m4aMPlayAllStop(void);
void m4aSoundVSyncOff(void);
void m4aSoundVSyncOn(void);
void LoadStageHudGfx(void);
u32 CreateStageResults(u32 ringCount, u32 courseTime);
void CreateStaffCredits(void);

extern const s16 gSineTable[];
#define SIN(angle) gSineTable[angle]

// the frames a fade takes, at 0x80 a frame
#define FADE_FRAMES Div(0x2000, 0x80)
// how long after the results the night scene goes on, and how long the Tornado's flight and each picture last
#define NIGHT_FRAMES 540
#define FLIGHT_FRAMES 822
#define PICTURE_FRAMES 400

// the sky the Tornado flies over, and the night scene's three layers: each its colours, tiles and map
extern const u16 gUnknown_086B8690[];
extern const u8 gUnknown_086B8890[];
extern const u8 gUnknown_086BE050[];
extern const u16 gUnknown_086BEA50[];
extern const u8 gUnknown_086BEC50[];
extern const u8 gUnknown_086C0B10[];
extern const u16 gUnknown_086C1510[];
extern const u8 gUnknown_086C1710[];
extern const u8 gUnknown_086C4C50[];
extern const u16 gUnknown_086B4B10[];
extern const u8 gUnknown_086B4D10[];
extern const u8 gUnknown_086B7690[];
// the third picture's colours, old and then its own
extern const u16 gUnknown_0867CED8[16];
extern const u16 gUnknown_0867CF18[16];

// where each line of congratulations stops, and the frame after which it rises
extern const s16 gUnknown_086843B4[3];
extern const s16 gUnknown_086843BA[3];

/** How a sprite is turned and stretched, and where. */
struct SpriteTransform {
  /* 0x00 */ u16 rotation;
  /* 0x02 */ s16 qScaleX;
  /* 0x04 */ s16 qScaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
};

void TransformSprite(struct Sprite *s, struct SpriteTransform *transform);

/** One thing on screen: its sprite, the scene's frame, how long the results last, and up to four places, in 256ths of a
 *  pixel but for the twinkles', or its place and its speed. */
struct EndingActor {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct SpriteTransform transform;
  /* 0x3C */ u32 frame;
  /* 0x40 */ s32 resultsFrames;
  /* 0x44 */ s32 qX[4];
  /* 0x54 */ s32 qY[4];
};

/** One of the three lines of congratulations: its sprite, its frame, and which it is. */
struct CongratulationsLine {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct SpriteTransform transform;
  /* 0x3C */ u16 frame;
  /* 0x40 */ s32 unk40;
  /* 0x44 */ s32 line;
  /* 0x48 */ s32 unk48;
  /* 0x4C */ s32 unk4C;
  /* 0x50 */ u8 filler50[0x114];
};

/** The ending: its fade, the tasks of what's on screen, the scene's frame, and how long the results last. */
struct TrueEnding {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Task *picture;   // the night scene's scroll, then the caption, then each picture
  /* 0x10 */ struct Task *twinkles;
  /* 0x14 */ struct Task *sparkle;
  /* 0x18 */ struct Task *tornado;
  /* 0x1C */ struct Task *tails;
  /* 0x20 */ struct Task *clouds[3];   // then the three lines of congratulations
  /* 0x2C */ struct Task *lastCloud[3];
  /* 0x38 */ s32 frame;
  /* 0x3C */ s32 resultsFrames;
  /* 0x40 */ u8 unk40;
  /* 0x44 */ s32 unk44;
  /* 0x48 */ s32 unk48;
  /* 0x4C */ u8 filler4C[8];
};

/** CreateTrueEnding, 0x080670C4: opens every act for Sonic and saves, clears the screen, makes the sprites of the night
 *  scene and of the Tornado's flight and the ending's own task, and loads the night scene's three layers. */
void CreateTrueEnding(void) {
  struct Task *clouds[4];
  struct Strc_80528AC gfx;
  struct Task *sparkle;
  struct Task *tornado;
  struct Task *tails;
  struct Task *twinkles;
  struct Task *picture;
  struct Task *t;
  struct TrueEnding *ending;
  struct EndingActor *actor;
  struct Sprite *s;
  u8 i, j;

  i = 0;
  gLoadedSaveGame.unlockedLevels[0] = 15;
  gLoadedSaveGame.unk424 = 1;
  {
    u16 irqMasterEnable, irqEnable, dispStat;

    TIME(0x080670C4, 0x080670E0, 0x08097919, IW, IW);
    m4aMPlayAllStop();
    TIME(0x080670E4, 0x080670E4, 0x08097DE9);
    m4aSoundVSyncOff();
    gFlags |= FLAGS_8000;
    irqEnable = REG_READ16(REG_IE);
    irqMasterEnable = REG_READ16(REG_IME);
    // (for the console's time: the instructions before DISPSTAT's read, whose H-blank bit the time decides)
    TIME(0x080670E8, 0x08067100, 0x08067103, IW, 0x04000200, 0x04000208);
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
    TIME(0x08067102, 0x08067186, 0x08012D4D, 0x04000004, IW, 0x04000200, 0x04000200, 0x04000208,
         0x04000208, 0x04000004, 0x04000004, IW, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA,
         0x040000BA, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000D2,
         0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000DE, 0x040000DE, 0x040000DE,
         0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE);
    WriteSaveGame();
    // (written before their stores are timed, which take them as they run)
    REG_WRITE16(REG_IE, irqEnable);
    REG_READ16(REG_IE);
    REG_WRITE16(REG_IME, irqMasterEnable);
    REG_READ16(REG_IME);
    REG_WRITE16(REG_DISPSTAT, dispStat);
    REG_READ16(REG_DISPSTAT);
    TIME(0x0806718A, 0x080671A8, 0x08097E65, IW, 0x04000200, 0x04000200, IW, 0x04000208, 0x04000208, IW, 0x04000004,
         0x04000004);
    m4aSoundVSyncOn();
    gFlags &= ~FLAGS_8000;
  }

  TIME(0x080671AC, 0x080671B8, 0x08001955, IW, IW);
  TasksDestroyInPriorityRange(0, 0xFFFF);
  gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
  gBgSpritesCount = 0;
  gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
  TIME(0x080671BC, 0x080671D2, 0x080535C9, IW, IW, IW, IW, IW);
  sub_80535FC();
  TIME(0x080671D6, 0x080671D6, 0x08053641);
  UiGfxStackInit();

  gDispCnt = 0x1740;
  gBgCntRegs[0] = 0x8583;
  gBgCntRegs[1] = 0x9E86;
  gBgCntRegs[2] = 0x9B89;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  gBgScrollRegs[2][0] = 0;
  gBgScrollRegs[2][1] = 0;

  TIME(0x080671DA, 0x0806720A, 0x08001589, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  sparkle = TaskCreate(CODE(Task_TrueEndingSparkleWaits), sizeof(struct EndingActor), 0x2120, 0, NULL);
  actor = TASK_DATA(sparkle);
  s = &actor->s;
  actor->frame = 0;
  actor->qX[0] = 160 << 8;
  actor->qY[0] = -(32 << 8);
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2560);
  s->graphics.anim = 732;
  s->variant = 0;
  // (the original gives the sprite 256ths of a pixel here, which don't fit; its task sets its place before it's drawn)
  s->x = (s16)(160 << 8);
  s->y = -(32 << 8);
  s->oamFlags = SPRITE_OAM_ORDER(3);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x1000;

  TIME(0x0806720E, 0x0806727C, 0x08001589, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  tails = TaskCreate(CODE(Task_TrueEndingTailsWaits), sizeof(struct EndingActor), 0x2120, 0, NULL);
  actor = TASK_DATA(tails);
  s = &actor->s;
  actor->frame = 0;
  actor->qX[0] = 120 << 8;
  actor->qY[0] = 90 << 8;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x440);
  s->graphics.anim = 805;
  s->variant = 1;
  s->x = 120;
  s->y = 80;
  s->oamFlags = SPRITE_OAM_ORDER(3);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0;

  TIME(0x08067280, 0x080672EE, 0x08001589, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  tornado = TaskCreate(CODE(Task_TrueEndingTornadoWaits), sizeof(struct EndingActor), 0x2120, 0, NULL);
  actor = TASK_DATA(tornado);
  s = &actor->s;
  actor->frame = 0;
  actor->qX[0] = 120 << 8;
  actor->qY[0] = 90 << 8;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x560);
  s->graphics.anim = 736;
  s->variant = 0;
  s->x = 120;
  s->y = 80;
  s->oamFlags = SPRITE_OAM_ORDER(6);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x1000;

  TIME(0x080672F2, 0x0806735C, 0x08001589, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  twinkles = TaskCreate(CODE(Task_TrueEndingTwinkles), sizeof(struct EndingActor), 0x2120, 0, NULL);
  actor = TASK_DATA(twinkles);
  s = &actor->s;
  actor->frame = 0;
  actor->qX[0] = 105;
  actor->qY[0] = 17;
  actor->qX[1] = 47;
  actor->qY[1] = 95;
  actor->qX[2] = 213;
  actor->qY[2] = 69;
  actor->qX[3] = 168;
  actor->qY[3] = 95;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x20);
  s->graphics.anim = 731;
  s->variant = 0;
  s->x = 120;
  s->y = 80;
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  TIME(0x08067360, 0x080673FA, 0x080673FD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW, IW);
  for (j = 0; j < 4; j++) {
    struct Task *cloud;

    TIME(0x080673FC, 0x08067406, 0x08001589);
    cloud = TaskCreate(CODE(Task_TrueEndingCloudWaits), sizeof(struct EndingActor), 0x2120, 0, NULL);
    clouds[j] = cloud;
    actor = TASK_DATA(cloud);
    s = &actor->s;
    actor->frame = 0;
    TIME(0x0806740A, 0x08067420, j == 0 ? 0x08067423 : 0x080674E5, IW, IW, IW);
    if (j != 0) TIME(0x080674E4, 0x080674E6, j == 1 ? 0x080674E9 : 0x0806750D);
    if (j > 1) TIME(0x0806750C, 0x0806750E, j == 2 ? 0x08067511 : 0x08067531);
    if (j == 0) {
      TIME(0x08067422, 0x0806743A, 0x0806754B, IW, IW, IW, IW, IW);
      actor->qY[0] = 50 << 8;
      actor->qX[0] = 80 << 8;
      actor->qX[1] = 0x80;
      actor->qY[1] = 0;
      s->graphics.dest = (void *)(OBJ_VRAM0 + 0x6060);
      s->graphics.anim = 790;
      s->variant = 0;
    } else if (j == 1) {
      TIME(0x080674E8, 0x08067502, 0x0806754B, IW, IW, IW, IW, IW);
      actor->qY[0] = 100 << 8;
      actor->qX[0] = 40 << 8;
      actor->qX[1] = 0x40;
      actor->qY[1] = 0;
      s->graphics.dest = (void *)(OBJ_VRAM0 + 0x61A0);
      s->graphics.anim = 791;
      s->variant = 0;
    } else if (j == 2) {
      TIME(0x08067510, 0x0806752A, 0x0806754B, IW, IW, IW, IW, IW);
      actor->qY[0] = 120 << 8;
      actor->qX[0] = 120 << 8;
      actor->qX[1] = 0x100;
      actor->qY[1] = 0;
      s->graphics.dest = (void *)(OBJ_VRAM0 + 0x6440);
      s->graphics.anim = 792;
      s->variant = 0;
    } else {
      TIME(0x08067530, 0x08067548, 0x0806754B, IW, IW, IW, IW, IW);
      actor->qY[0] = 20 << 8;
      actor->qX[0] = 160 << 8;
      actor->qX[1] = 0xC0;
      actor->qY[1] = 0;
      s->graphics.dest = (void *)(OBJ_VRAM0 + 0x70A0);
      s->graphics.anim = 793;
      s->variant = 0;
    }
    TIME(0x0806754A, 0x08067590, j == 3 ? 0x08067595 : 0x08067593, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    if (j != 3) TIME(0x08067592, 0x08067592, 0x080673FD);
    s->x = 180;
    s->y = 80;
    s->oamFlags = SPRITE_OAM_ORDER(12);
    s->graphics.size = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x1000;
  }

  TIME(0x08067594, 0x080675A0, 0x08001589);
  picture = TaskCreate(CODE(Task_TrueEndingNightScroll), sizeof(struct EndingActor), 0x2120, 0, NULL);
  actor = TASK_DATA(picture);
  s = &actor->s;
  actor->frame = 0;
  actor->qY[0] = 0;
  actor->qX[0] = 0;
  actor->qY[1] = 0;
  actor->qX[1] = 0;
  actor->qY[2] = 0;
  actor->qX[2] = 0;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0xA0);
  TIME(0x080675A4, 0x080675CA, gLoadedSaveGame.uiLanguage == 0 ? 0x080675F5 : 0x080675CD, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW);
  if (gLoadedSaveGame.uiLanguage != 0) {
    TIME(0x080675CC, 0x080675D0, 0x080675FB);
    s->graphics.anim = 783;
    s->variant = 0;
  } else {
    TIME(0x080675F4, 0x080675F8, 0x080675FB);
    s->graphics.anim = 786;
    s->variant = 0;
  }
  s->x = 120;
  s->y = 80;
  s->oamFlags = SPRITE_OAM_ORDER(0);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x80;

  TIME(0x080675FA, 0x08067644, 0x08001589, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  t = TaskCreate(CODE(Task_TrueEndingNight), sizeof(struct TrueEnding), 0x2100, 0, NULL);
  ending = TASK_DATA(t);
  ending->frame = 0;
  ending->resultsFrames = 60;
  ending->unk40 = 1;
  ending->picture = picture;
  ending->sparkle = sparkle;
  ending->twinkles = twinkles;
  ending->tornado = tornado;
  ending->tails = tails;
  ending->clouds[0] = clouds[0];
  ending->clouds[1] = clouds[1];
  ending->clouds[2] = clouds[2];
  ending->lastCloud[0] = clouds[3];
  ending->unk44 = 0;
  ending->unk48 = 0;
  ending->fade.unk0 = 0;
  ending->fade.unk2 = 1;
  ending->fade.unk4 = 8;
  ending->fade.unk6 = 0;
  ending->fade.unk8 = 0x80;
  ending->fade.unkA = 1;
  TIME(0x08067648, 0x08067694, 0x08054371, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
  sub_80543A4(&ending->fade);

  gfx.uiGfxID = 128;
  gfx.unk2B = 2;
  gfx.tiles = gUnknown_086BEC50;
  gfx.tilesSize = 0x1EC0;
  gfx.palette = gUnknown_086BEA50;
  gfx.paletteSize = 0x200;
  gfx.layout = gUnknown_086C0B10;
  gfx.layoutSize = 0xA00;
  gfx.unk28 = 0;
  gfx.unk29 = 0;
  gfx.unk2A = 0x15;
  TIME(0x08067698, 0x080676D4, 0x08052879, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  sub_80528AC(&gfx);

  gfx.uiGfxID = 128;
  gfx.unk2B = 0;
  gfx.tiles = gUnknown_086B8890;
  gfx.tilesSize = 0x57C0;
  gfx.palette = gUnknown_086B8690;
  gfx.paletteSize = 0x200;
  gfx.layout = gUnknown_086BE050;
  gfx.layoutSize = 0xA00;
  gfx.unk28 = 0;
  gfx.unk29 = 2;
  gfx.unk2A = 0x15;
  TIME(0x080676D8, 0x0806770A, 0x08052879, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  sub_80528AC(&gfx);

  gfx.uiGfxID = 128;
  gfx.unk2B = 1;
  gfx.tiles = gUnknown_086C1710;
  gfx.tilesSize = 0x3540;
  gfx.palette = gUnknown_086C1510;
  gfx.paletteSize = 0x200;
  gfx.layout = gUnknown_086C4C50;
  gfx.layoutSize = 0xA00;
  gfx.unk28 = 0;
  gfx.unk29 = 1;
  gfx.unk2A = 0x15;
  TIME(0x0806770E, 0x08067744, 0x08052879, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  sub_80528AC(&gfx);
  TIME(0x08067748, 0x08067756, BACK);
}

/** TrueEndingLoadSky, 0x08067790: on the flight's first frame, loads the sky and the sea. */
void TrueEndingLoadSky(s32 frame) {
  struct Strc_80528AC gfx;

  if (frame == 1) {
    UiGfxStackInit();
    gfx.uiGfxID = 128;
    gfx.unk2B = 0;
    gfx.tiles = gUnknown_086B4D10;
    gfx.tilesSize = 0x2980;
    gfx.palette = gUnknown_086B4B10;
    gfx.paletteSize = 0x200;
    gfx.layout = gUnknown_086B7690;
    gfx.layoutSize = 0x1000;
    gfx.unk28 = 0;
    gfx.unk29 = 0;
    gfx.unk2A = 0x15;
    sub_80528AC(&gfx);
  }
}

/** On the night scene's frame 25 the results' letters are loaded, and on its 30th the results come up. */
static inline void TrueEndingShowResults(s32 frame) {
  struct TrueEnding *ending = TASK_DATA(gCurTask);

  if (frame == 25) {
    UiGfxStackInit();
    LoadStageHudGfx();
  } else if (frame == 30) {
    ending->resultsFrames = CreateStageResults(gUnknown_03004FEC, gUnknown_03005034);
    return;
  }
}

/** Task_TrueEndingNight, 0x080677F0: the night scene, with the results over it; once they're counted its layers scroll
 *  and it fades out to "A few days later". */
void Task_TrueEndingNight(void) {
  struct TrueEnding *ending = TASK_DATA(gCurTask);
  struct EndingActor *scroll = TASK_DATA(ending->picture);
  struct EndingActor *twinkles = TASK_DATA(ending->twinkles);
  s32 fadeFrames, end;
  u32 frame = ending->frame + 1;

  TrueEndingShowResults(frame);
  if (frame == ending->resultsFrames) m4aSongNumStart(39);

  fadeFrames = FADE_FRAMES;
  end = ending->resultsFrames;
  end += NIGHT_FRAMES;
  if (fadeFrames + end < frame) {
    frame = 0;
    ending->frame = frame;
    scroll->frame = frame;
    TaskDestroy(ending->twinkles);
    ending->picture->main = CODE(Task_TrueEndingCaption);
    gCurTask->main = CODE(Task_TrueEndingFewDaysLater);
  } else {
    s32 whole = FADE_FRAMES;
    s32 fadeFrames = FADE_FRAMES;
    s32 end = ending->resultsFrames;

    end += NIGHT_FRAMES;
    if (whole + end - fadeFrames == frame) {
      ending->fade.unk0 = 0;
      ending->fade.unk2 = 1;
      ending->fade.unk4 = 1;
      ending->fade.unk6 = 0;
      ending->fade.unk8 = 0x80;
      ending->fade.unkA = 1;
    }
    sub_805423C(&ending->fade);
    ending->frame = frame;
    scroll->frame = frame;
    twinkles->frame = frame;
    scroll->resultsFrames = ending->resultsFrames;
    twinkles->resultsFrames = ending->resultsFrames;
  }
}

/** Task_TrueEndingFewDaysLater, 0x080678F4: "A few days later" on black, and then the Tornado's flight begins. */
void Task_TrueEndingFewDaysLater(void) {
  struct TrueEnding *ending = TASK_DATA(gCurTask);
  struct EndingActor *caption = TASK_DATA(ending->picture);
  u32 frame = ending->frame + 1;

  if ((u32)(FADE_FRAMES + 600) < frame) {
    gDispCnt = 0x1140;
    gBgCntRegs[0] = 0x9B83;
    ending->fade.unk0 = 0;
    ending->fade.unk2 = 1;
    ending->fade.unk4 = 2;
    ending->fade.unk6 = 0;
    ending->fade.unk8 = 0x80;
    ending->fade.unkA = 1;
    sub_805423C(&ending->fade);
    frame = 0;
    ending->clouds[0]->main = CODE(Task_EndingCloud);
    ending->clouds[1]->main = CODE(Task_EndingCloud);
    ending->clouds[2]->main = CODE(Task_EndingCloud);
    ending->lastCloud[0]->main = CODE(Task_EndingCloud);
    ending->sparkle->main = CODE(Task_TrueEndingSparkle);
    ending->tornado->main = CODE(Task_TrueEndingTornado);
    ending->tails->main = CODE(Task_TrueEndingTails);
    ending->picture->main = CODE(Task_TrueEndingCaptionDone);
    gCurTask->main = CODE(Task_TrueEndingFlight);
  }
  ending->frame = frame;
  caption->frame = frame;
}

/** Task_TrueEndingFlight, 0x080679B0: Tails flies the Tornado over the sea and off into the distance. */
void Task_TrueEndingFlight(void) {
  struct EndingActor *tails;
  struct EndingActor *sparkle;
  struct EndingActor *picture;
  struct EndingActor *tornado;
  u32 frame;
  struct TrueEnding *ending = TASK_DATA(gCurTask);

  picture = TASK_DATA(ending->picture);
  tails = TASK_DATA(ending->tails);
  sparkle = TASK_DATA(ending->sparkle);
  tornado = TASK_DATA(ending->tornado);
  frame = ending->frame + 1;
  TrueEndingLoadSky(frame);
  gBgScrollRegs[0][1] = 0x128;
  if (frame > FLIGHT_FRAMES) {
    frame = 0;
    ending->frame = 0;
    picture->frame = 0;
    TaskDestroy(ending->clouds[0]);
    TaskDestroy(ending->clouds[1]);
    TaskDestroy(ending->clouds[2]);
    TaskDestroy(ending->lastCloud[0]);
    TaskDestroy(ending->tails);
    TaskDestroy(ending->sparkle);
    TaskDestroy(ending->tornado);
    ending->picture->main = CODE(Task_TrueEndingShowPicture1);
    gCurTask->main = CODE(Task_TrueEndingPicture1);
    gBgSprites_Unknown1[0] = 0;
    gBgSprites_Unknown2[0][0] = 0;
    gBgSprites_Unknown2[0][1] = 0;
    gBgSprites_Unknown2[0][2] = 0xFF;
    gBgSprites_Unknown2[0][3] = 0x14;
    gBgScrollRegs[0][1] = 0;
    ending->fade.unk0 = 0;
    ending->fade.unk2 = 1;
    ending->fade.unk4 = 2;
    ending->fade.unk6 = 0;
    ending->fade.unk8 = 0x80;
    ending->fade.unkA = 1;
  } else {
    if (FLIGHT_FRAMES - FADE_FRAMES == frame) {
      ending->fade.unk0 = 0;
      ending->fade.unk2 = 1;
      ending->fade.unk4 = 1;
      ending->fade.unk6 = 0;
      ending->fade.unk8 = 0x80;
      ending->fade.unkA = 1;
    }
    sub_805423C(&ending->fade);
    ending->frame = frame;
    picture->frame = frame;
    tails->frame = frame;
    sparkle->frame = frame;
    tornado->frame = frame;
  }
}

/** Task_TrueEndingPicture1, 0x08067AE0: the first picture, faded in and out. */
void Task_TrueEndingPicture1(void) {
  struct EndingActor *tails;
  struct EndingActor *sparkle;
  struct EndingActor *picture;
  struct EndingActor *tornado;
  u32 frame;
  struct TrueEnding *ending = TASK_DATA(gCurTask);

  // (the original still works out where the flight's sprites were, and does nothing with them)
  picture = TASK_DATA(ending->picture);
  tails = TASK_DATA(ending->tails);
  sparkle = TASK_DATA(ending->sparkle);
  tornado = TASK_DATA(ending->tornado);
  frame = ending->frame + 1;
  if (frame > PICTURE_FRAMES) {
    frame = 0;
    ending->frame = 0;
    picture->frame = 0;
    ending->fade.unk0 = 0;
    ending->fade.unk2 = 1;
    ending->fade.unk4 = 2;
    ending->fade.unk6 = 0;
    ending->fade.unk8 = 0x80;
    ending->fade.unkA = 1;
    ending->picture->main = CODE(Task_TrueEndingShowPicture2);
    gCurTask->main = CODE(Task_TrueEndingPicture2);
  } else {
    if (PICTURE_FRAMES - FADE_FRAMES == frame) {
      ending->fade.unk0 = 0;
      ending->fade.unk2 = 1;
      ending->fade.unk4 = 1;
      ending->fade.unk6 = 0;
      ending->fade.unk8 = 0x80;
      ending->fade.unkA = 1;
    }
    sub_805423C(&ending->fade);
    ending->frame = frame;
    picture->frame = frame;
  }
}

/** Task_TrueEndingPicture2, 0x08067B68: the second picture, faded in and out. */
void Task_TrueEndingPicture2(void) {
  struct EndingActor *tails;
  struct EndingActor *sparkle;
  struct EndingActor *picture;
  struct EndingActor *tornado;
  u32 frame;
  struct TrueEnding *ending = TASK_DATA(gCurTask);

  // (the original still works out where the flight's sprites were, and does nothing with them)
  picture = TASK_DATA(ending->picture);
  tails = TASK_DATA(ending->tails);
  sparkle = TASK_DATA(ending->sparkle);
  tornado = TASK_DATA(ending->tornado);
  frame = ending->frame + 1;
  if (frame > PICTURE_FRAMES) {
    frame = 0;
    ending->frame = 0;
    picture->frame = 0;
    ending->fade.unk0 = 0;
    ending->fade.unk2 = 1;
    ending->fade.unk4 = 2;
    ending->fade.unk6 = 0;
    ending->fade.unk8 = 0x80;
    ending->fade.unkA = 1;
    ending->picture->main = CODE(Task_TrueEndingShowPicture3);
    gCurTask->main = CODE(Task_TrueEndingPicture3);
  } else {
    if (PICTURE_FRAMES - FADE_FRAMES == frame) {
      ending->fade.unk0 = 0;
      ending->fade.unk2 = 1;
      ending->fade.unk4 = 1;
      ending->fade.unk6 = 0;
      ending->fade.unk8 = 0x80;
      ending->fade.unkA = 1;
    }
    sub_805423C(&ending->fade);
    ending->frame = frame;
    picture->frame = frame;
  }
}

/** Task_TrueEndingPicture3, 0x08067BF0: the third picture, whose old colours turn to its own an eighth at a time, and
 *  then the last one, with the three lines of congratulations. */
void Task_TrueEndingPicture3(void) {
  struct Task *lines[3];
  u32 frame;
  struct EndingActor *picture;
  struct TrueEnding *ending = TASK_DATA(gCurTask);
  u32 since;
  u16 i;

  picture = TASK_DATA(ending->picture);
  since = ending->frame;
  frame = since + 1;
  since -= 179;
  if (since <= 128) {
    u32 eighths = since >> 4;
    u32 mask;   // a colour part's five bits

    for (i = 2, mask = 0x1F; i < 16; i++) {
      u32 red, green, blue, toRed, toGreen, toBlue;
      s32 mixed;

      red = gUnknown_0867CED8[i] & 0x1F;
      green = (gUnknown_0867CED8[i] & 0x3E0) >> 5;
      blue = (gUnknown_0867CED8[i] & 0x7C00) >> 10;
      toRed = gUnknown_0867CF18[i] & 0x1F;
      toGreen = (gUnknown_0867CF18[i] & 0x3E0) >> 5;
      toBlue = (gUnknown_0867CF18[i] & 0x7C00) >> 10;
      if (red > toRed) {
        red = (red - (((red - toRed) * eighths) >> 3)) & mask;
      } else {
        red = (red + (((toRed - red) * eighths) >> 3)) & mask;
      }
      if (green > toGreen) {
        green = ((green - (((green - toGreen) * eighths) >> 3)) & mask) << 5;
      } else {
        green = ((green + (((toGreen - green) * eighths) >> 3)) & mask) << 5;
      }
      if (blue > toBlue) {
        mixed = (blue - (((blue - toBlue) * eighths) >> 3)) & mask;
      } else {
        mixed = (blue + (((toBlue - blue) * eighths) >> 3)) & mask;
      }
      blue = mixed << 10;
      red |= green;
      blue |= red;
      gObjPalette[14 * 16 + i] = blue;
    }
    gFlags |= 2;
  }

  if (frame > PICTURE_FRAMES) {
    frame = 0;
    for (i = 0; i < 3; i++) {
      struct CongratulationsLine *line;
      struct Sprite *s;

      lines[i] = TaskCreate(CODE(Task_CongratulationsLine), sizeof(struct CongratulationsLine), 0x2120, 0, NULL);
      line = TASK_DATA(lines[i]);
      s = &line->s;
      line->frame = 0;
      line->unk4C = 15;
      line->unk48 = 0;
      line->line = i;
      line->unk40 = 0;
      if (i == 0) {
        s->graphics.dest = (void *)(OBJ_VRAM0 + 0x6060);
        s->graphics.anim = 785;
        s->variant = 0;
      } else if (i == 1) {
        s->graphics.dest = (void *)(OBJ_VRAM0 + 0x6920);
        s->graphics.anim = 785;
        s->variant = 1;
      } else {
        s->graphics.dest = (void *)(OBJ_VRAM0 + 0x6E20);
        s->graphics.anim = 785;
        s->variant = 2;
      }
      s->x = 180;
      s->y = 80;
      s->oamFlags = SPRITE_OAM_ORDER(0);
      s->graphics.size = 0;
      s->animCursor = 0;
      s->qAnimDelay = 0;
      s->prevVariant = -1;
      s->animSpeed = SPRITE_ANIM_SPEED_1;
      s->palId = 0;
      s->hitboxes[0].index = -1;
      s->frameFlags = 0x1000;
      UpdateSpriteAnimation(s);
      ending->lastCloud[i] = lines[i];
    }
    ending->picture->main = CODE(Task_TrueEndingShowPicture4);
    gCurTask->main = CODE(Task_TrueEndingPicture4);
  }
  sub_805423C(&ending->fade);
  ending->frame = frame;
  picture->frame = frame;
}

/** Task_TrueEndingPicture4, 0x08067E34: the last picture, faded out, and then the staff credits. */
void Task_TrueEndingPicture4(void) {
  struct CongratulationsLine *lines[3];
  struct EndingActor *picture;
  s32 last;
  u32 frame;
  struct TrueEnding *ending = TASK_DATA(gCurTask);

  picture = TASK_DATA(ending->picture);
  lines[0] = TASK_DATA(ending->lastCloud[0]);
  lines[1] = TASK_DATA(ending->lastCloud[1]);
  lines[2] = TASK_DATA(ending->lastCloud[2]);
  last = ending->frame;
  frame = last + 1;
  if (frame > PICTURE_FRAMES) {
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
    CreateStaffCredits();
    return;
  } else {
    if (PICTURE_FRAMES - FADE_FRAMES == frame) {
      ending->fade.unk0 = 0;
      ending->fade.unk2 = 1;
      ending->fade.unk4 = 1;
      ending->fade.unk6 = 0;
      ending->fade.unk8 = 0x80;
      ending->fade.unkA = 1;
    }
    sub_805423C(&ending->fade);
    ending->frame = frame;
    picture->frame = frame;
    lines[0]->frame = last + 331;
    lines[1]->frame = last + 331;
    lines[2]->frame = last + 331;
  }
}

/** Task_TrueEndingNightScroll, 0x08067F04: from a second after the results, the night scene's three layers slide down,
 *  each at its own speed and to its own stop. */
void Task_TrueEndingNightScroll(void) {
  struct EndingActor *scroll = TASK_DATA(gCurTask);
  u32 frame = scroll->frame;

  if (scroll->resultsFrames + 60 <= frame) {
    scroll->qY[0] += 85;
    gBgScrollRegs[0][1] = scroll->qY[0] >> 8;
    if (gBgScrollRegs[0][1] > 71) gBgScrollRegs[0][1] = 71;
    scroll->qY[1] += 96;
    gBgScrollRegs[1][1] = scroll->qY[1] >> 8;
    if (gBgScrollRegs[1][1] > 80) gBgScrollRegs[1][1] = 80;
    scroll->qY[2] += 192;
    gBgScrollRegs[2][1] = scroll->qY[2] >> 8;
    if (gBgScrollRegs[2][1] > 160) gBgScrollRegs[2][1] = 160;
  }
}

/** Task_TrueEndingShowPicture3, 0x08067F68: shows the third picture, set up on its first frame. */
void Task_TrueEndingShowPicture3(void) {
  struct EndingActor *actor = TASK_DATA(gCurTask);

  if (actor->frame == 0) {
    actor->s.prevVariant = -1;
    actor->s.graphics.dest = (void *)(OBJ_VRAM0 + 0x26E0);
    actor->s.graphics.anim = 734;
    actor->s.variant = 0;
    actor->s.x = 120;
    actor->s.y = 80;
    actor->s.oamFlags = SPRITE_OAM_ORDER(15);
    actor->s.frameFlags = 0x2000;
  }
  UpdateSpriteAnimation(&actor->s);
  DisplaySprite(&actor->s);
}

/** Task_TrueEndingShowPicture4, 0x08067FD0: shows the last picture, set up on its first frame. */
void Task_TrueEndingShowPicture4(void) {
  struct EndingActor *actor = TASK_DATA(gCurTask);

  if (actor->frame == 0) {
    actor->s.prevVariant = -1;
    actor->s.graphics.dest = (void *)(OBJ_VRAM0 + 0x26E0);
    actor->s.graphics.anim = 734;
    actor->s.variant = 1;
    actor->s.x = 120;
    actor->s.y = 80;
    actor->s.oamFlags = SPRITE_OAM_ORDER(15);
    actor->s.frameFlags = 0x2000;
  }
  UpdateSpriteAnimation(&actor->s);
  DisplaySprite(&actor->s);
}

/** Task_TrueEndingTwinkles, 0x08068038: once the results are counted, stars twinkle one after another, 16 frames each:
 *  one, then two at once, then one. */
void Task_TrueEndingTwinkles(void) {
  u8 since;
  u8 turn;
  s32 frame;
  s32 *place;
  struct EndingActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s;

  frame = actor->frame;
  if (frame > (u32)actor->resultsFrames) {
    turn = Div(frame - actor->resultsFrames, 16);
    since = Mod(frame - actor->resultsFrames, 16);
    if (turn == 0 || turn == 2) {
      if (turn == 2) turn = 3;
      s = &actor->s;
      if (since == 0) s->prevVariant = -1;
      s->x = actor->qX[turn];
      s->y = actor->qY[turn];
      UpdateSpriteAnimation(&actor->s);
      DisplaySprite(&actor->s);
    } else if (turn == 1) {
      s = &actor->s;
      if (since == 0) s->prevVariant = -1;
      place = &actor->qX[1];
      s->x = *place;
      place = &actor->qY[1];
      s->y = *place;
      UpdateSpriteAnimation(s);
      DisplaySprite(s);
      place = &actor->qX[2];
      s->x = *place;
      place = &actor->qY[2];
      s->y = *place;
      DisplaySprite(s);
    }
  }
}

/** Task_TrueEndingTails, 0x08068114: Tails at the Tornado's controls bobs with it and turns his head twice. */
void Task_TrueEndingTails(void) {
  u32 frame;
  struct EndingActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  frame = actor->frame;
  if (frame == 120) {
    s->graphics.anim = 191;
    s->variant = 0;
    s->prevVariant = -1;
  } else if (frame == 480) {
    s->graphics.anim = 191;
    s->variant = 1;
    s->prevVariant = -1;
  }
  if (frame <= 599) {
    int angle = frame & 0xFF;
    actor->qY[0] += SIN(angle * 4) >> 9;
  } else if (frame < 663) {
    actor->qY[0] += Div(SIN((frame - 600) * 4), 26);
  } else {
    actor->qX[0] = 140 << 8;
  }
  s->x = actor->qX[0] >> 8;
  s->y = actor->qY[0] >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_TrueEndingTornado, 0x080681E0: the Tornado bobs in the air, leaves the screen, and comes back from the front,
 *  turning and shrinking as it flies away. */
void Task_TrueEndingTornado(void) {
  s16 speed;
  s32 since;
  u32 frame;
  s32 bob;
  struct SpriteTransform *transform;
  struct EndingActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  transform = &actor->transform;
  frame = actor->frame;
  if (frame <= 599) {
    frame &= 0xFF;
    bob = SIN(frame * 4) >> 9;
    actor->qY[0] += bob;
    s->x = actor->qX[0] >> 8;
    s->y = actor->qY[0] >> 8;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  } else if (frame <= 662) {
    bob = Div(SIN((frame - 600) * 4), 26);
    actor->qY[0] += bob;
    s->x = actor->qX[0] >> 8;
    s->y = actor->qY[0] >> 8;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  } else if (frame <= 699) {
    actor->qX[0] = 180 << 8;
    actor->qY[0] = 180 << 8;
    if (frame == 699) {
      s->graphics.anim = 735;
      s->variant = 0;
      s->prevVariant = -1;
      s->frameFlags = 0x106B;
      UpdateSpriteAnimation(s);
    }
  } else {
    speed = SIN((955 - frame) * 4);
    actor->qY[0] += Div(speed, 36);
    actor->qX[0] += Div(speed, 18);
    since = frame - 700;
    transform->rotation = 0x3FF & ~(since * 2);
    transform->qScaleX = 0x180 - since * 3;
    transform->qScaleY = 0x180 - since * 3;
    transform->x = actor->qX[0] >> 8;
    transform->y = actor->qY[0] >> 8;
    s->x = actor->qX[0] >> 8;
    s->y = actor->qY[0] >> 8;
    TransformSprite(s, transform);
    DisplaySprite(s);
  }
}

/** Task_TrueEndingCloudWaits, 0x08068414: a cloud, until the flight begins: nothing. */
void Task_TrueEndingCloudWaits(void) {}

/** Task_EndingCloud, 0x0806832C: a cloud drifts by its speed, and comes back in on the other side of the screen. */
void Task_EndingCloud(void) {
  struct EndingActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  actor->qX[0] += actor->qX[1];
  if (actor->qX[0] > 272 << 8) actor->qX[0] = -(120 << 8);
  if (actor->qX[0] < -(120 << 8)) actor->qX[0] = 272 << 8;
  actor->qY[0] += actor->qY[1];
  if (actor->qY[0] > 172 << 8) actor->qY[0] = -(16 << 8);
  if (actor->qY[0] < -(16 << 8)) actor->qY[0] = 172 << 8;
  s->x = actor->qX[0] >> 8;
  s->y = actor->qY[0] >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratulationsLine, 0x08066D30: from its own frame on, a line rises 3 pixels a frame to its place. */
void Task_CongratulationsLine(void) {
  struct CongratulationsLine *line = TASK_DATA(gCurTask);
  struct Sprite *s = &line->s;
  u32 frame = line->frame;

  if (frame > gUnknown_086843BA[line->line]) {
    frame -= gUnknown_086843BA[line->line];
    frame *= 3;
    s->x = 120;
    s->y = 180 - frame;
    if (s->y < gUnknown_086843B4[line->line]) s->y = gUnknown_086843B4[line->line];
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** Task_TrueEndingCaption, 0x08068508: "A few days later", for 600 frames. */
void Task_TrueEndingCaption(void) {
  struct EndingActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  if (actor->frame < 600) {
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** Task_TrueEndingCaptionDone, 0x08068538: the caption, while the Tornado flies: nothing. */
void Task_TrueEndingCaptionDone(void) {}

/** Task_TrueEndingShowPicture1, 0x0806853C: shows the first picture, set up on its first frame. */
void Task_TrueEndingShowPicture1(void) {
  struct EndingActor *actor = TASK_DATA(gCurTask);

  if (actor->frame == 0) {
    actor->s.prevVariant = -1;
    actor->s.graphics.dest = (void *)(OBJ_VRAM0 + 0x26E0);
    actor->s.graphics.anim = 733;
    actor->s.variant = 0;
    actor->s.x = 120;
    actor->s.y = 80;
    actor->s.frameFlags = 0;
  }
  UpdateSpriteAnimation(&actor->s);
  DisplaySprite(&actor->s);
}

/** Task_TrueEndingShowPicture2, 0x08068594: shows the second picture, set up on its first frame. */
void Task_TrueEndingShowPicture2(void) {
  struct EndingActor *actor = TASK_DATA(gCurTask);

  if (actor->frame == 0) {
    actor->s.prevVariant = -1;
    actor->s.graphics.dest = (void *)(OBJ_VRAM0 + 0x26E0);
    actor->s.graphics.anim = 733;
    actor->s.variant = 1;
    actor->s.x = 120;
    actor->s.y = 80;
    actor->s.frameFlags = 0;
  }
  UpdateSpriteAnimation(&actor->s);
  DisplaySprite(&actor->s);
}

/** Task_TrueEndingTailsWaits, 0x080685EC: Tails, until the flight begins: nothing. */
void Task_TrueEndingTailsWaits(void) {}

/** Task_TrueEndingTornadoWaits, 0x080685F0: the Tornado, until the flight begins: nothing. */
void Task_TrueEndingTornadoWaits(void) {}

/** Task_TrueEndingSparkleWaits, 0x080685F4: the sparkle, until the flight begins: nothing. */
void Task_TrueEndingSparkleWaits(void) {}

/** Task_TrueEndingSparkle, 0x080685F8: three seconds into the flight, the sparkle comes down to the left and stops. */
void Task_TrueEndingSparkle(void) {
  struct EndingActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  if (actor->frame > 180) {
    actor->qX[0] -= 96;
    if (actor->qX[0] < -(64 << 8)) actor->qX[0] = -(64 << 8);
    actor->qY[0] += 48;
    if (actor->qY[0] > 32 << 8) actor->qY[0] = 32 << 8;
    s->x = actor->qX[0] >> 8;
    s->y = actor->qY[0] >> 8;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}
