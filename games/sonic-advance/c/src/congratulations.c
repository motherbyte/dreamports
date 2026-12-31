// The normal ending's congratulations, after X Zone's results: the player falls through the sky, Tails catches them in
// the Tornado and pulls them up onto its wing, the Flickies fly past, and the player leaps off toward the screen as the
// congratulations come up over a close-up. One task counts each scene's frames, gives the count to every actor's task,
// and changes what each of them runs from scene to scene. The staff credits follow.
#include "congratulations.h"
#include "core.h"
#include "dma.h"
#include "save.h"
#include "staff_credits.h"
#include "stage_init.h"
#include "time.h"

#define SIN(angle) (gSineTable[(angle)])
#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)

#define MUS_TORNADO_RESCUE 38
#define NUM_CLOUDS 4
#define NUM_LINES 3
#define NUM_FLICKIES 8
#define NUM_STREAKS 15
#define WAVE_LENGTH 64

struct SpriteTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  /* 0x0A */ s16 unkA; // (the original's compiler rounds a structure up to whole words)
};

/** One of the scene's actors: its sprite, the scene's frame as the scene's task gives it, where it is and how fast it
 *  goes. The streaks keep their places in `xs` and `ys`, and the Flickies the last 64 heights of their wave. */
struct CongratsActor {
  /* 0x000 */ struct Sprite s;
  /* 0x030 */ struct SpriteTransform tf;
  /* 0x03C */ u16 frame;
  /* 0x040 */ s32 qX;
  /* 0x044 */ s32 qVelX;
  /* 0x048 */ s32 qY;
  /* 0x04C */ s32 qVelY;
  /* 0x050 */ s16 xs[67];
  /* 0x0D6 */ s16 ys[67];
  /* 0x15C */ s8 waveAt;
  /* 0x160 */ s32 unk160;
};

/** Tails, the same task's memory: `looks` is set when he is to look round, or back. */
struct CongratsTails {
  /* 0x000 */ struct Sprite s;
  /* 0x030 */ struct SpriteTransform tf;
  /* 0x03C */ u16 frame;
  /* 0x040 */ s32 qX;
  /* 0x044 */ s32 qVelX;
  /* 0x048 */ s32 qY;
  /* 0x04C */ s32 qVelY;
  /* 0x050 */ s16 looks;
};

/** One of the congratulations' three lines, the same task's memory: which line it is. */
struct CongratsLine {
  /* 0x000 */ struct Sprite s;
  /* 0x030 */ struct SpriteTransform tf;
  /* 0x03C */ u16 frame;
  /* 0x040 */ s32 unk40;
  /* 0x044 */ s32 line;
  /* 0x048 */ s32 unk48;
  /* 0x04C */ s32 unk4C;
};

/** One of the four clouds. */
struct CongratsCloud {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct SpriteTransform tf;
  /* 0x3C */ s32 frame;
  /* 0x40 */ s32 unk40;
  /* 0x44 */ s32 qX;
  /* 0x48 */ s32 qVelX;
  /* 0x4C */ s32 unk4C[2];
  /* 0x54 */ s32 qY;
  /* 0x58 */ s32 qVelY;
  /* 0x5C */ s32 unk5C[2];
};

/** The scene's own task: its fade, every actor's task, and the scene's frame. */
struct Congratulations {
  /* 0x00 */ struct StrcUi_805423C fade;
  /* 0x0C */ struct Task *closeUp;
  /* 0x10 */ struct Task *streaks;
  /* 0x14 */ struct Task *flickies;
  /* 0x18 */ struct Task *player;
  /* 0x1C */ struct Task *tornado;
  /* 0x20 */ struct Task *tails;
  /* 0x24 */ struct Task *lines[NUM_LINES];
  /* 0x30 */ struct Task *clouds[NUM_CLOUDS];
  /* 0x40 */ s16 frame;
  /* 0x42 */ u8 unk42;
  /* 0x44 */ u16 unk44;
  /* 0x46 */ u16 unk46;
};

extern const s16 gSineTable[];
// each character's animation and variant: falling, close up, Tails in the cockpit and looking round, caught by the
// Tornado in two steps and pulled up, standing on the wing, the leap's three, and the thumbs-up
extern const u16 gUnknown_086842D4[NUM_CHARACTERS][2];
extern const u16 gUnknown_086842E4[NUM_CHARACTERS][2];
extern const u16 gUnknown_086842F4[NUM_CHARACTERS][2];
extern const u16 gUnknown_08684304[NUM_CHARACTERS][2];
extern const u16 gUnknown_08684314[NUM_CHARACTERS][2];
extern const u16 gUnknown_08684324[NUM_CHARACTERS][2];
extern const u16 gUnknown_08684334[NUM_CHARACTERS][2];
extern const u16 gUnknown_08684344[NUM_CHARACTERS][2];
extern const u16 gUnknown_08684354[NUM_CHARACTERS][2];
extern const u16 gUnknown_08684364[NUM_CHARACTERS][2];
extern const u16 gUnknown_08684374[NUM_CHARACTERS][2];
extern const u16 gUnknown_086843A4[NUM_CHARACTERS][2];
// how far the leap's turned picture moves on its first two frames
extern const s8 gUnknown_08684384[2][NUM_CHARACTERS][2];
// the Flickies' places in their flock
extern const s8 gUnknown_08684394[NUM_FLICKIES][2];
// the height each line stops at, and the frame it starts up after
extern const s16 gUnknown_086843B4[NUM_LINES];
extern const s16 gUnknown_086843BA[NUM_LINES];
// the sky's tiles, colours and map
extern const u8 gUnknown_086B4D10[];
extern const u16 gUnknown_086B4B10[];
extern const u8 gUnknown_086B7690[];

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
void TransformSprite(struct Sprite *s, struct SpriteTransform *transform);
void m4aMPlayAllStop(void);
void m4aSoundVSyncOff(void);
void m4aSoundVSyncOn(void);

/** CreateCongratulationsAnimation, 0x08065850: every task gone and the save written with the sound stopped and the
 *  interrupts held, then the sky, every actor of the scene in a task of its own, the scene's task, which fades in from
 *  white, and its song. */
void CreateCongratulationsAnimation(void) {
  struct Task *lines[NUM_LINES];
  struct Strc_80528AC gfx;
  struct Task *flickies, *player, *tornado, *tails, *closeUp, *streaks;
  struct CongratsActor *actor;
  struct Congratulations *scene;
  struct Sprite *s;
  u8 i;

  TIME(0x08065850, 0x08065862, 0x08001955);
  TasksDestroyInPriorityRange(0, 0xFFFF);
  TIME(0x08065864, 0x0806587C, 0x08097919, IW, IW, IW, IW, IW);
  gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
  gBgSpritesCount = 0;
  gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
  m4aMPlayAllStop();
  TIME(0x0806587E, 0x08065880, 0x08097DE9);
  m4aSoundVSyncOff();

  {
    u16 irqEnable;
    // each held as a word, as the compiler holds them, which its debugging records then place
    u32 irqMasterEnable, dispStat;

    gFlags |= FLAGS_8000;
    irqEnable = REG_READ16(REG_IE);
    irqMasterEnable = REG_READ16(REG_IME);
    // (for the console's time: the instructions before DISPSTAT's read, whose H-blank bit the time decides)
    TIME(0x08065882, 0x0806589C, 0x0806589F, IW, 0x04000200, 0x04000208);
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
    TIME(0x0806589E, 0x0806591E, 0x08012D4D, 0x04000004, 0x04000200, 0x04000200, 0x04000208, 0x04000208, 0x04000004,
         0x04000004, IW, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000BA, 0x040000C6,
         0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000C6, 0x040000D2, 0x040000D2, 0x040000D2,
         0x040000D2, 0x040000D2, 0x040000D2, 0x040000D2, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE, 0x040000DE,
         0x040000DE, 0x040000DE);
    WriteSaveGame();

    REG_WRITE16(REG_IE, irqEnable);
    REG_READ16(REG_IE);
    REG_WRITE16(REG_IME, irqMasterEnable);
    REG_READ16(REG_IME);
    REG_WRITE16(REG_DISPSTAT, dispStat);
    REG_READ16(REG_DISPSTAT);
    // (the first load is the stack's, through a register)
    TIME(0x08065920, 0x08065936, 0x08097E65, IW, 0x04000200, 0x04000200, 0x04000208, 0x04000208, 0x04000004, 0x04000004);

    m4aSoundVSyncOn();
    gFlags &= ~FLAGS_8000;
    TIME(0x08065938, 0x08065944, 0x080535C9, IW, IW);
  }

  sub_80535FC();
  TIME(0x08065946, 0x08065948, 0x08053641);
  UiGfxStackInit();

  gDispCnt = 0x1140;
  gBgCntRegs[0] = 0x9D86;
  gBgCntRegs[1] = 0x1B8B;
  gBgCntRegs[2] = 0x9880;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[1][0] = 0;
  gBgScrollRegs[1][1] = 0;
  gBgScrollRegs[2][0] = 0;
  gBgScrollRegs[2][1] = 0;

  TIME(0x0806594A, 0x08065980, 0x08001589, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  player = TaskCreate(CODE(Task_CongratsPlayerFall), sizeof(struct CongratsActor), 0x2120, 0, NULL);
  actor = TASK_DATA(player);
  s = &actor->s;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x20);
  s->graphics.anim = gUnknown_086842D4[gSelectedCharacter][0];
  s->variant = gUnknown_086842D4[gSelectedCharacter][1];
  s->x = 120;
  s->y = 80;
  s->oamFlags = SPRITE_OAM_ORDER(6);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x1000;
  TIME(0x08065982, 0x080659EE, 0x080034CD, IW, IW, IW, ROM, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW);
  UpdateSpriteAnimation(s);
  actor->frame = 0;
  actor->qVelX = 0x780;
  actor->qX = 120 << 8;
  actor->qVelY = 0;
  actor->qY = 80 << 8;

  TIME(0x080659F0, 0x08065A14, 0x08001589, IW, IW, IW, IW, IW);
  tails = TaskCreate(CODE(Task_CongratsTailsWait), sizeof(struct CongratsActor), 0x2120, 0, NULL);
  actor = TASK_DATA(tails);
  s = &actor->s;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x7D00);
  s->graphics.anim = gUnknown_086842F4[gSelectedCharacter][0];
  s->variant = gUnknown_086842F4[gSelectedCharacter][1];
  s->x = 300;
  s->y = 108;
  s->oamFlags = SPRITE_OAM_ORDER(9);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x1000;
  TIME(0x08065A16, 0x08065A8E, 0x080034CD, IW, IW, IW, ROM, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW);
  UpdateSpriteAnimation(s);
  actor->frame = 0;
  actor->qVelX = 0x780;
  actor->qX = 300 << 8;
  actor->qVelY = 0;
  actor->qY = 108 << 8;

  TIME(0x08065A90, 0x08065AB2, 0x08001589, IW, IW, IW, IW, IW);
  tornado = TaskCreate(CODE(Task_CongratsTornadoWait), sizeof(struct CongratsActor), 0x2120, 0, NULL);
  actor = TASK_DATA(tornado);
  s = &actor->s;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0xBA0);
  s->graphics.anim = 736;
  s->variant = 0;
  s->x = 300;
  s->y = 108;
  s->oamFlags = SPRITE_OAM_ORDER(12);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x1000;
  TIME(0x08065AB4, 0x08065B0E, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  actor->frame = 0;
  actor->qVelX = 0x780;
  actor->qX = 300 << 8;
  actor->qVelY = 0;
  actor->qY = 108 << 8;

  TIME(0x08065B10, 0x08065B2A, 0x08001589, IW, IW, IW, IW, IW);
  flickies = TaskCreate(CODE(Task_CongratsFlickiesUnseen), sizeof(struct CongratsActor), 0x2120, 0, NULL);
  actor = TASK_DATA(flickies);
  s = &actor->s;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x940);
  s->graphics.anim = 788;
  s->variant = 0;
  s->x = 248;
  s->y = 80;
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x1000;
  TIME(0x08065B2C, 0x08065B86, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  actor->frame = 0;
  actor->qVelX = 0x100;
  actor->qX = 248 << 8;
  actor->qVelY = 0;
  actor->qY = 80 << 8;
  actor->waveAt = 0;

  TIME(0x08065B88, 0x08065BB4, 0x08001589, IW, IW, IW, IW, IW, IW);
  closeUp = TaskCreate(CODE(Task_CongratsSkyScroll), sizeof(struct CongratsActor), 0x2120, 0, NULL);
  actor = TASK_DATA(closeUp);
  s = &actor->s;
  actor->frame = 0;
  actor->qVelY = 0;
  actor->qY = 0;
  actor->qVelX = 0;
  actor->qX = 0;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x4020);
  s->graphics.anim = gUnknown_086842E4[gSelectedCharacter][0];
  s->variant = gUnknown_086842E4[gSelectedCharacter][1];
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
  s->frameFlags = 0x1000;
  TIME(0x08065BB6, 0x08065C2A, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, ROM, IW, IW, ROM, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  TIME(0x08065C2C, 0x08065C38, 0x08065CE5);
  TIME(0x08065CE4, 0x08065CE6, 0x08001589);
  streaks = TaskCreate(CODE(Task_CongratsStreaks), sizeof(struct CongratsActor), 0x2120, 0, NULL);
  actor = TASK_DATA(streaks);
  s = &actor->s;
  actor->frame = 0;
  actor->qVelY = 15;
  actor->qY = 0;
  actor->qVelX = 0;
  actor->qX = 0;
  s->graphics.dest = (void *)(OBJ_VRAM0 + 0x9C0);
  s->graphics.anim = 776;
  s->variant = 0;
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
  s->frameFlags = 0x1000;
  TIME(0x08065CE8, 0x08065D4A, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW);
  UpdateSpriteAnimation(s);

  TIME(0x08065D4C, 0x08065D70, 0x08065D73);
  for (i = 0; i < NUM_LINES; i++) {
    struct CongratsLine *line;

    TIME(0x08065D72, 0x08065D80, 0x08001589);
    lines[i] = TaskCreate(CODE(Task_CongratsLineWait), sizeof(struct CongratsActor), 0x2120, 0, NULL);
    line = TASK_DATA(lines[i]);
    s = &line->s;
    line->frame = 0;
    line->unk4C = 15;
    line->unk48 = 0;
    line->line = i;
    line->unk40 = 0;

    TIME(0x08065D82, 0x08065DA0, i != 0 ? 0x08065DD9 : 0x08065DA3, IW, IW, IW, IW, IW, IW, IW);
    if (i == 0) {
      s->graphics.dest = (void *)(OBJ_VRAM0 + 0x1AA0);
      s->graphics.anim = 785;
      s->variant = 0;
      TIME(0x08065DA2, 0x08065DB0, 0x08065E05, IW, IW, IW);
    } else if (i == 1) {
      s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2340);
      s->graphics.anim = 785;
      s->variant = 1;
      TIME(0x08065DD8, 0x08065DDA, 0x08065DDD);
      TIME(0x08065DDC, 0x08065DEA, 0x08065E05, IW, IW, IW);
    } else {
      s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2820);
      s->graphics.anim = 785;
      s->variant = 2;
      TIME(0x08065DD8, 0x08065DDA, 0x08065DF5);
      TIME(0x08065DF4, 0x08065E02, 0x08065E05, IW, IW, IW);
    }
    s->x = 180;
    s->y = 80;
    s->oamFlags = SPRITE_OAM_ORDER(0);
    s->graphics.size = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = 0x1000;
    TIME(0x08065E04, 0x08065E3E, i + 1 < NUM_LINES ? 0x08065D73 : 0x08065E41, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
         IW);
  }

  TIME(0x08065E40, 0x08065E50, 0x08001589);
  scene = TASK_DATA(TaskCreate(CODE(Task_CongratulationsFall), sizeof(struct Congratulations), 0x2100, 0, NULL));
  scene->frame = 0;
  scene->unk42 = 1;
  scene->closeUp = closeUp;
  scene->lines[0] = lines[0];
  scene->lines[1] = lines[1];
  scene->lines[2] = lines[2];
  scene->player = player;
  scene->streaks = streaks;
  scene->flickies = flickies;
  scene->tornado = tornado;
  scene->tails = tails;
  scene->unk44 = 0;
  scene->unk46 = 0;

  scene->fade.unk0 = 0;
  scene->fade.unk2 = 1;
  scene->fade.unk4 = 8;
  scene->fade.unk6 = 0;
  scene->fade.unk8 = 0x80;
  scene->fade.unkA = 1;
  TIME(0x08065E52, 0x08065EAE, 0x08054371, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW);
  sub_80543A4(&scene->fade);

  gfx.uiGfxID = 0x80;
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
  TIME(0x08065EB0, 0x08065EE6, 0x08052879, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  sub_80528AC(&gfx);

  TIME(0x08065EE8, 0x08065EEC, 0x080977E5);
  m4aSongNumStart(MUS_TORNADO_RESCUE);
  TIME(0x08065EEE, 0x08065EFC, BACK);
}

/** Task_CongratulationsFall, 0x08065F28: the fall. The four clouds come up from below at frame 180 and leave over the
 *  top from frame 360, and past frame 400 the streaks go and the Tornado comes. */
void Task_CongratulationsFall(void) {
  struct Congratulations *scene = TASK_DATA(gCurTask);
  struct CongratsActor *closeUp = TASK_DATA(scene->closeUp);
  struct CongratsActor *player = TASK_DATA(scene->player);
  struct CongratsActor *tornado = TASK_DATA(scene->tornado);
  struct CongratsActor *tails = TASK_DATA(scene->tails);
  u32 frame = scene->frame + 1;

  sub_805423C(&scene->fade);

  if (frame == 180) {
    struct Task *clouds[NUM_CLOUDS];
    u8 i;

    for (i = 0; i < NUM_CLOUDS; i++) {
      struct CongratsCloud *cloud;
      struct Sprite *s;

      clouds[i] = TaskCreate(CODE(Task_CongratsCloudRise), sizeof(struct CongratsCloud), 0x2120, 0, NULL);
      cloud = TASK_DATA(clouds[i]);
      s = &cloud->s;
      cloud->frame = 0;

      if (i == 0) {
        cloud->qY = 200 << 8;
        cloud->qX = 60 << 8;
        cloud->qVelX = 0x80;
        cloud->qVelY = -0x3C0;
        s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2E80);
        s->graphics.anim = 790;
        s->variant = 0;
        s->oamFlags = SPRITE_OAM_ORDER(19);
      } else if (i == 1) {
        cloud->qY = 200 << 8;
        cloud->qX = 0;
        cloud->qVelX = 0x40;
        cloud->qVelY = -0x400;
        s->graphics.dest = (void *)(OBJ_VRAM0 + 0x2FC0);
        s->graphics.anim = 791;
        s->variant = 0;
        s->oamFlags = SPRITE_OAM_ORDER(18);
      } else if (i == 2) {
        cloud->qY = 200 << 8;
        cloud->qX = 120 << 8;
        cloud->qVelX = 0x100;
        cloud->qVelY = -0x380;
        s->graphics.dest = (void *)(OBJ_VRAM0 + 0x3260);
        s->graphics.anim = 792;
        s->variant = 0;
        s->oamFlags = SPRITE_OAM_ORDER(17);
      } else {
        cloud->qY = 200 << 8;
        cloud->qX = 180 << 8;
        cloud->qVelX = 0xC0;
        cloud->qVelY = -0x480;
        s->graphics.dest = (void *)(OBJ_VRAM0 + 0x3620);
        s->graphics.anim = 793;
        s->variant = 0;
        s->oamFlags = SPRITE_OAM_ORDER(16);
      }
      s->x = 180;
      s->y = 80;
      s->graphics.size = 0;
      s->animCursor = 0;
      s->qAnimDelay = 0;
      s->prevVariant = 0xFF;
      s->animSpeed = SPRITE_ANIM_SPEED_1;
      s->palId = 0;
#ifndef MATCHING
      // with the bugs fixed the third keeps its own colours, in a row nothing else uses until the close-up, where on
      // the cartridge the fourth's go over them (congratulations.js)
      {
        extern int sa_fixes_on(void);
        if (sa_fixes_on() && i == 2) s->palId = 2;
      }
#endif
      s->hitboxes[0].index = -1;
      s->frameFlags = 0x1000;
      scene->clouds[i] = clouds[i];
    }
  }

  if (frame == 360) {
    scene->clouds[0]->main = CODE(Task_CongratsCloudLeave);
    scene->clouds[1]->main = CODE(Task_CongratsCloudLeave);
    scene->clouds[2]->main = CODE(Task_CongratsCloudLeave);
    scene->clouds[3]->main = CODE(Task_CongratsCloudLeave);
  }

  if (frame > 400) {
    frame = 0;
    TaskDestroy(scene->streaks);
    scene->tails->main = CODE(Task_CongratsTailsFlyIn);
    scene->tornado->main = CODE(Task_CongratsTornadoFlyIn);
    scene->player->main = CODE(Task_CongratsPlayerCaught);
    scene->closeUp->main = CODE(Task_CongratsCloseUpWait);
    gCurTask->main = CODE(Task_CongratulationsCatch);
  }

  scene->frame = frame;
  closeUp->frame = frame;
  player->frame = frame;
  tornado->frame = frame;
  tails->frame = frame;
}

/** Task_CongratulationsCatch, 0x08066174: the Tornado catches the player and pulls them up. The clouds come back from
 *  the top left at frame 208, and past frame 280 everyone comes down into the middle. */
void Task_CongratulationsCatch(void) {
  struct Congratulations *scene = TASK_DATA(gCurTask);
  struct CongratsActor *player = TASK_DATA(scene->player);
  struct CongratsActor *tornado = TASK_DATA(scene->tornado);
  struct CongratsActor *tails = TASK_DATA(scene->tails);
  u32 frame = scene->frame + 1;

  if (frame == 208) {
    struct CongratsCloud *cloud;

    cloud = TASK_DATA(scene->clouds[0]);
    cloud->qX = -(30 << 8);
    cloud->qY = -(120 << 8);
    cloud->qVelX = 0x80;
    cloud->qVelY = 0;

    cloud = TASK_DATA(scene->clouds[1]);
    cloud->qX = -(60 << 8);
    cloud->qY = -(90 << 8);
    cloud->qVelX = 0x140;
    cloud->qVelY = 0;

    cloud = TASK_DATA(scene->clouds[2]);
    cloud->qX = -(90 << 8);
    cloud->qY = -(60 << 8);
    cloud->qVelX = 0x100;
    cloud->qVelY = 0;

    cloud = TASK_DATA(scene->clouds[3]);
    cloud->qX = -(120 << 8);
    cloud->qY = -(30 << 8);
    cloud->qVelX = 0xC0;
    cloud->qVelY = 0;

    scene->clouds[0]->main = CODE(Task_CongratsCloudFall);
    scene->clouds[1]->main = CODE(Task_CongratsCloudFall);
    scene->clouds[2]->main = CODE(Task_CongratsCloudFall);
    scene->clouds[3]->main = CODE(Task_CongratsCloudFall);
  }

  if (frame > 280) {
    frame = 0;
    scene->tails->main = CODE(Task_CongratsTailsComeDown);
    scene->tornado->main = CODE(Task_CongratsTornadoComeDown);
    scene->player->main = CODE(Task_CongratsPlayerLand);
    gCurTask->main = CODE(Task_CongratulationsLand);
  }

  scene->frame = frame;
  player->frame = frame;
  tornado->frame = frame;
  tails->frame = frame;
}

/** Task_CongratulationsLand, 0x0806629C: 16 frames as the player comes down onto the Tornado's wing, and then they ride
 *  it, with the clouds drifting by. */
void Task_CongratulationsLand(void) {
  struct Congratulations *scene = TASK_DATA(gCurTask);
  struct CongratsActor *player = TASK_DATA(scene->player);
  struct CongratsActor *tornado = TASK_DATA(scene->tornado);
  struct CongratsActor *tails = TASK_DATA(scene->tails);
  u32 frame = scene->frame + 1;

  if (frame > 16) {
    frame = 0;
    scene->clouds[0]->main = CODE(Task_CongratsCloudDrift);
    scene->clouds[1]->main = CODE(Task_CongratsCloudDrift);
    scene->clouds[2]->main = CODE(Task_CongratsCloudDrift);
    scene->clouds[3]->main = CODE(Task_CongratsCloudDrift);
    scene->tails->main = CODE(Task_CongratsTailsPilot);
    scene->tornado->main = CODE(Task_CongratsTornadoBob);
    scene->player->main = CODE(Task_CongratsPlayerRide);
    gCurTask->main = CODE(Task_CongratulationsRide);
  }

  scene->frame = frame;
  player->frame = frame;
  tornado->frame = frame;
  tails->frame = frame;
}

/** Task_CongratulationsRide, 0x08066338: 400 frames riding the wing, Tails looking round at frame 300, and then the
 *  Flickies fly in. */
void Task_CongratulationsRide(void) {
  struct Congratulations *scene = TASK_DATA(gCurTask);
  struct CongratsActor *player = TASK_DATA(scene->player);
  struct CongratsActor *tornado = TASK_DATA(scene->tornado);
  struct CongratsTails *tails = TASK_DATA(scene->tails);
  u32 frame = scene->frame + 1;

  if (frame > 400) {
    frame = 0;
    scene->flickies->main = CODE(Task_CongratsFlickiesFlyIn);
    gCurTask->main = CODE(Task_CongratulationsFlickies);
  }
  if (frame == 300) tails->looks = 1;

  scene->frame = frame;
  player->frame = frame;
  tornado->frame = frame;
  tails->frame = frame;
}

/** Task_CongratulationsFlickies, 0x080663B8: the Flickies fly in for 60 frames and stay beside the Tornado, and past
 *  frame 200 the close-up shows. The player's own count goes on from 0x3FF. */
void Task_CongratulationsFlickies(void) {
  struct Congratulations *scene = TASK_DATA(gCurTask);
  struct CongratsActor *player = TASK_DATA(scene->player);
  struct CongratsActor *flickies = TASK_DATA(scene->flickies);
  struct CongratsActor *tornado = TASK_DATA(scene->tornado);
  struct CongratsActor *tails = TASK_DATA(scene->tails);
  u32 frame = scene->frame + 1;

  if (frame == 60) scene->flickies->main = CODE(Task_CongratsFlickiesStay);
  if (frame > 200) {
    frame = 0;
    scene->closeUp->main = CODE(Task_CongratsCloseUpStill);
    gCurTask->main = CODE(Task_CongratulationsCloseUp);
  }

  scene->frame = frame;
  player->frame = frame + 0x3FF;
  flickies->frame = frame;
  tornado->frame = frame;
  tails->frame = frame;
}

/** Task_CongratulationsCloseUp, 0x08066444: 240 frames of the close-up, Tails looking back at the first, and then the
 *  leap, with the lines and the thumbs-up. */
void Task_CongratulationsCloseUp(void) {
  struct Congratulations *scene = TASK_DATA(gCurTask);
  struct CongratsActor *player = TASK_DATA(scene->player);
  struct CongratsActor *flickies = TASK_DATA(scene->flickies);
  struct CongratsActor *tornado = TASK_DATA(scene->tornado);
  struct CongratsTails *tails = TASK_DATA(scene->tails);
  u32 frame = scene->frame + 1;

  if (frame > 240) {
    frame = 0;
    scene->lines[0]->main = CODE(Task_CongratsLine);
    scene->lines[1]->main = CODE(Task_CongratsLine);
    scene->lines[2]->main = CODE(Task_CongratsLine);
    scene->player->main = CODE(Task_CongratsPlayerLeap);
    scene->closeUp->main = CODE(Task_CongratsThumbsUp);
    gCurTask->main = CODE(Task_CongratulationsLeap);
  }
  if (frame == 1) tails->looks = frame;

  scene->frame = frame;
  player->frame = frame;
  flickies->frame = frame;
  tornado->frame = frame;
  tails->frame = frame;
}

/** Task_CongratulationsLeap, 0x080664EC: the leap, the lines and the thumbs-up, fading to black from frame 670, and past
 *  frame 700 the staff credits. */
void Task_CongratulationsLeap(void) {
  struct Congratulations *scene = TASK_DATA(gCurTask);
  struct CongratsActor *closeUp = TASK_DATA(scene->closeUp);
  struct CongratsLine *lines[NUM_LINES];
  struct CongratsActor *player, *flickies, *tornado, *tails;
  u32 frame;

  lines[0] = TASK_DATA(scene->lines[0]);
  lines[1] = TASK_DATA(scene->lines[1]);
  lines[2] = TASK_DATA(scene->lines[2]);
  player = TASK_DATA(scene->player);
  flickies = TASK_DATA(scene->flickies);
  tornado = TASK_DATA(scene->tornado);
  tails = TASK_DATA(scene->tails);
  frame = scene->frame + 1;

  if (frame > 700) {
    TasksDestroyInPriorityRange(0, 0xFFFF);
    gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
    gBgSpritesCount = 0;
    gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
    CreateStaffCredits();
    return;
  }

  if (frame >= 670) {
    if (frame == 670) {
      scene->fade.unk0 = 0;
      scene->fade.unk2 = 1;
      scene->fade.unk4 = 1;
      scene->fade.unk6 = 0;
      scene->fade.unk8 = 0xC0;
      scene->fade.unkA = 1;
    }
    sub_805423C(&scene->fade);
  }

  scene->frame = frame;
  closeUp->frame = frame;
  lines[0]->frame = frame;
  lines[1]->frame = frame;
  lines[2]->frame = frame;
  player->frame = frame;
  flickies->frame = frame;
  tornado->frame = frame;
  tails->frame = frame;
}

/** Task_CongratsPlayerCaught, 0x080665F4: the player caught by the Tornado, changing picture at frames 15, 20 and 30,
 *  and pulled up and off to the left past frame 20. */
void Task_CongratsPlayerCaught(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  u32 frame = actor->frame;

  if (frame == 15) {
    s->graphics.anim = gUnknown_08684314[gSelectedCharacter][0];
    s->variant = gUnknown_08684314[gSelectedCharacter][1];
    s->prevVariant = 0xFF;
  } else if (frame == 20) {
    s->graphics.anim = gUnknown_08684324[gSelectedCharacter][0];
    s->variant = gUnknown_08684324[gSelectedCharacter][1];
    s->prevVariant = 0xFF;
  } else if (frame == 30) {
    s->graphics.anim = gUnknown_08684334[gSelectedCharacter][0];
    s->variant = gUnknown_08684334[gSelectedCharacter][1];
    s->prevVariant = 0xFF;
  }

  if (frame > 20) {
    actor->qY -= 0x800;
    if (actor->qY < -(64 << 8)) actor->qY = -(64 << 8);
    s->y = actor->qY >> 8;

    actor->qX -= actor->qVelX;
    if (actor->qX < 0) actor->qX = 0;
    s->x = actor->qX >> 8;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsPlayerRide, 0x080666AC: the player on the wing, bobbing with the Tornado, and standing up at frame
 *  300. */
void Task_CongratsPlayerRide(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  u32 frame = actor->frame;

  if (frame == 300) {
    s->graphics.anim = gUnknown_08684344[gSelectedCharacter][0];
    s->variant = gUnknown_08684344[gSelectedCharacter][1];
    s->prevVariant = 0xFF;
  }

  actor->qY += SIN((frame & 0xFF) * 4) >> 8;
  s->y = actor->qY >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsPlayerLeap, 0x08066734: the player bobbing on the wing, crouching at frame 240 and leaping at frame 300,
 *  up and then down toward the screen, larger each frame, and gone past frame 360. */
void Task_CongratsPlayerLeap(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  struct SpriteTransform *tf = &actor->tf;
  u32 frame = actor->frame;

  if (frame == 1) {
    s->graphics.anim = gUnknown_08684354[gSelectedCharacter][0];
    s->variant = gUnknown_08684354[gSelectedCharacter][1];
    s->prevVariant = 0xFF;
  } else if (frame == 240) {
    s->graphics.anim = gUnknown_08684364[gSelectedCharacter][0];
    s->variant = gUnknown_08684364[gSelectedCharacter][1];
    s->prevVariant = 0xFF;
    actor->qVelY = -0x400;
  }

  if (frame >= 300) {
    if (frame == 300) {
      s->graphics.anim = gUnknown_08684374[gSelectedCharacter][0];
      s->variant = gUnknown_08684374[gSelectedCharacter][1];
      s->prevVariant = 0xFF;
      tf->rotation = 0;
      tf->scaleX = Div(0x700, 10);
      tf->scaleY = tf->scaleX;
      tf->x = s->x;
      tf->y = s->y;
    }
    actor->qVelY += 30;
    actor->qY += actor->qVelY;
  } else {
    actor->qY += SIN((frame & 0xFF) * 4) >> 8;
  }
  s->y = actor->qY >> 8;

  if (frame >= 300) {
    if (frame == 300) {
      tf->x -= gUnknown_08684384[0][gSelectedCharacter][0];
      tf->y = s->y - gUnknown_08684384[0][gSelectedCharacter][0];
    } else if (frame == 301) {
      tf->x += gUnknown_08684384[1][gSelectedCharacter][0] + (SIN(44) >> 12);
      tf->y = gUnknown_08684384[1][gSelectedCharacter][0] + s->y;
    } else {
      tf->x += SIN((frame - 300) * 12 + 32) >> 12;
      tf->y = s->y;
    }

    tf->scaleX += 4;
    if (tf->scaleX > 0x180) tf->scaleX = 0x180;
    tf->scaleY += 4;
    if (tf->scaleY > 0x180) tf->scaleY = 0x180;
    s->frameFlags = 0x1061;
    TransformSprite(s, tf);
  } else {
    s->frameFlags = 0x1000;
  }

  UpdateSpriteAnimation(s);
  if (frame <= 360) DisplaySprite(s);
}

/** Task_CongratsTailsPilot, 0x0806696C: Tails in the cockpit, bobbing with the Tornado, looking round at frame 300 and
 *  back at frame 1 when the scene asks. */
void Task_CongratsTailsPilot(void) {
  struct CongratsTails *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  u32 frame = actor->frame;

  if (frame == 300) {
    if (actor->looks) {
      s->graphics.anim = gUnknown_08684304[gSelectedCharacter][0];
      s->variant = gUnknown_08684304[gSelectedCharacter][1];
      s->prevVariant = 0xFF;
      actor->looks = 0;
    }
  } else if (frame == 1) {
    if (actor->looks) {
      s->graphics.anim = gUnknown_086842F4[gSelectedCharacter][0];
      s->variant = gUnknown_086842F4[gSelectedCharacter][1];
      s->prevVariant = 0xFF;
      actor->looks = 0;
    }
  }

  actor->qY += SIN((frame & 0xFF) * 4) >> 8;
  s->y = actor->qY >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsFlickiesUnseen, 0x08066A28: the Flickies' wave goes on, its last 64 heights kept, before they are
 *  seen. */
void Task_CongratsFlickiesUnseen(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  s32 height;
  u32 frame = actor->frame;

  if (++actor->waveAt >= WAVE_LENGTH) actor->waveAt = 0;
  actor->xs[actor->waveAt] = height = SIN(Mod(frame, WAVE_LENGTH) * 8) >> 10;
  actor->ys[actor->waveAt] = height;
}

/** Task_CongratsFlickiesFlyIn, 0x08066A98: the eight Flickies flying in from the right, a pixel a frame, each a little
 *  further along the wave than the one before. */
void Task_CongratsFlickiesFlyIn(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  s32 height;
  u32 frame = actor->frame;
  s32 y, waveY;
  u8 i, at;

  if (++actor->waveAt >= WAVE_LENGTH) actor->waveAt = 0;
  actor->xs[actor->waveAt] = height = SIN(Mod(frame, WAVE_LENGTH) * 8) >> 10;
  actor->ys[actor->waveAt] = height;
  UpdateSpriteAnimation(s);

  for (i = 0; i < NUM_FLICKIES; i++) {
    s->x = gUnknown_08684394[i][0] + 248 - frame;
    at = (actor->waveAt + i * 8) & (WAVE_LENGTH - 1);
    y = gUnknown_08684394[i][1];
    waveY = (u16)actor->ys[at] + 80;
    s->y = y + waveY;
    DisplaySprite(s);
  }
}

/** Task_CongratsFlickiesStay, 0x08066B70: the eight Flickies beside the Tornado, going up and down on their wave. */
void Task_CongratsFlickiesStay(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  s32 height;
  u32 frame = actor->frame;
  s32 y, waveY;
  u8 i, at;

  if (++actor->waveAt >= WAVE_LENGTH) actor->waveAt = 0;
  actor->xs[actor->waveAt] = height = SIN(Mod(frame, WAVE_LENGTH) * 8) >> 10;
  actor->ys[actor->waveAt] = height;
  UpdateSpriteAnimation(s);

  for (i = 0; i < NUM_FLICKIES; i++) {
    s->x = gUnknown_08684394[i][0] + 188;
    at = (actor->waveAt + i * 8) & (WAVE_LENGTH - 1);
    y = gUnknown_08684394[i][1];
    waveY = (u16)actor->ys[at] + 80;
    s->y = y + waveY;
    DisplaySprite(s);
  }
}

/** Task_CongratsStreaks, 0x08066C44: the fall's 15 streaks of wind, rising 16 pixels a frame, each starting again from
 *  somewhere below every 16 frames. */
void Task_CongratsStreaks(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  u16 frame = ++actor->frame;
  u8 i;

  s->prevVariant = 0xFF;
  UpdateSpriteAnimation(s);

  for (i = 0; i < NUM_STREAKS; i++) {
    if ((frame + i) & 0xF) {
      actor->ys[i] -= 16;
    } else {
      actor->ys[i] = Mod(PseudoRandom32(), 40) + 140;
      actor->xs[i] = Mod(PseudoRandom32(), 220) + 20;
    }

    s->x = actor->xs[i];
    s->y = actor->ys[i];
    DisplaySprite(s);
  }
}

/** Task_CongratsLine, 0x08066D30: one of the congratulations' lines, coming up from below 3 pixels a frame once its frame
 *  comes, to its place. */
void Task_CongratsLine(void) {
  struct CongratsLine *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  u32 frame = actor->frame;

  if (frame > gUnknown_086843BA[actor->line]) {
    u32 rise;

    frame -= gUnknown_086843BA[actor->line];
    rise = frame * 3;
    s->x = 120;
    s->y = 180 - rise;
    if (s->y < gUnknown_086843B4[actor->line]) s->y = gUnknown_086843B4[actor->line];
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** Task_CongratsLineWait, 0x08066D94: a line before the leap does nothing. */
void Task_CongratsLineWait(void) {}

/** Task_CongratsPlayerFall, 0x08066D9C: the player falling, in the middle of the screen. */
void Task_CongratsPlayerFall(void) {
  struct Sprite *s = &((struct CongratsActor *)TASK_DATA(gCurTask))->s;

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsPlayerLand, 0x08066DC0: the player coming down from the top left onto the wing. */
void Task_CongratsPlayerLand(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  actor->qX += actor->qVelX;
  s->x = (actor->qX >> 8) - 20;
  actor->qY += 0x800;
  s->y = actor->qY >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsTailsWait, 0x08066E24: Tails before he comes does nothing. */
void Task_CongratsTailsWait(void) {}

/** Task_CongratsTailsFlyIn, 0x08066E28: Tails flying in from the right, and up past frame 20. */
void Task_CongratsTailsFlyIn(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  u32 frame = actor->frame;

  actor->qX -= actor->qVelX;
  if (actor->qX < 0) actor->qX = 0;
  s->x = actor->qX >> 8;

  if (frame > 20) {
    actor->qY -= 0x800;
    if (actor->qY < -(30 << 8)) actor->qY = -(30 << 8);
    s->y = actor->qY >> 8;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsTailsComeDown, 0x08066E88: Tails coming down into the middle with the Tornado. */
void Task_CongratsTailsComeDown(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  actor->qX += actor->qVelX;
  if (actor->qX < 0) actor->qX = 0;
  s->x = actor->qX >> 8;

  actor->qY += 0x800;
  if (actor->qY < -(30 << 8)) actor->qY = -(30 << 8);
  s->y = actor->qY >> 8;

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsTornadoWait, 0x08066EE0: the Tornado before it comes, its animation running unseen. */
void Task_CongratsTornadoWait(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);

  UpdateSpriteAnimation(&actor->s);
}

/** Task_CongratsTornadoFlyIn, 0x08066EFC: the Tornado flying in from the right, and up past frame 20. */
void Task_CongratsTornadoFlyIn(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  u32 frame = actor->frame;

  actor->qX -= actor->qVelX;
  if (actor->qX < 0) actor->qX = 0;
  s->x = actor->qX >> 8;

  if (frame > 20) {
    actor->qY -= 0x800;
    if (actor->qY < -(30 << 8)) actor->qY = -(30 << 8);
    s->y = actor->qY >> 8;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsTornadoComeDown, 0x08066F5C: the Tornado coming down into the middle. */
void Task_CongratsTornadoComeDown(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;

  actor->qX += actor->qVelX;
  if (actor->qX < 0) actor->qX = 0;
  s->x = actor->qX >> 8;

  actor->qY += 0x800;
  s->y = actor->qY >> 8;

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsTornadoBob, 0x08066FA8: the Tornado flying level, bobbing. */
void Task_CongratsTornadoBob(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  u32 frame = actor->frame;

  actor->qY += SIN((frame & 0xFF) * 4) >> 8;
  s->y = actor->qY >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsSkyScroll, 0x08066FEC: the close-up's task during the fall, moving the sky up a line every other
 *  frame. */
void Task_CongratsSkyScroll(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);

  if (Mod(actor->frame, 2) == 0) gBgScrollRegs[0][1]++;
}

/** Task_CongratsCloseUpWait, 0x0806701C: the close-up before it shows does nothing. */
void Task_CongratsCloseUpWait(void) {}

/** Task_CongratsCloseUpStill, 0x08067020: the close-up, held on its animation's first frame. */
void Task_CongratsCloseUpStill(void) {
  struct Sprite *s = &((struct CongratsActor *)TASK_DATA(gCurTask))->s;
#ifndef MATCHING
  // the close-up's 256 colours go over the clouds' own two rows, which no close-up uses: with the bugs fixed they stay
  // as they were (congratulations.js)
  extern int sa_fixes_on(void);
  u16 kept[2][16];
  int c;

  for (c = 0; c < 16; c++) {
    kept[0][c] = gObjPalette[12 * 16 + c];
    kept[1][c] = gObjPalette[14 * 16 + c];
  }
#endif

  s->prevVariant = 0xFF;
  UpdateSpriteAnimation(s);
#ifndef MATCHING
  for (c = 0; sa_fixes_on() && c < 16; c++) {
    gObjPalette[12 * 16 + c] = kept[0][c];
    gObjPalette[14 * 16 + c] = kept[1][c];
  }
#endif
  DisplaySprite(s);
}

/** Task_CongratsThumbsUp, 0x08067050: the close-up's thumbs-up, from frame 360. */
void Task_CongratsThumbsUp(void) {
  struct CongratsActor *actor = TASK_DATA(gCurTask);
  struct Sprite *s = &actor->s;
  u32 frame = actor->frame;

  if (frame >= 360) {
    if (frame == 360) {
      s->graphics.anim = gUnknown_086843A4[gSelectedCharacter][0];
      s->variant = gUnknown_086843A4[gSelectedCharacter][1];
      s->prevVariant = 0xFF;
    }
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** Task_CongratsCloudDrift, 0x0806832C: a cloud drifting by, coming back at the far side of the screen from the one it
 *  leaves by. */
void Task_CongratsCloudDrift(void) {
  struct CongratsCloud *cloud = TASK_DATA(gCurTask);
  struct Sprite *s = &cloud->s;

  cloud->qX += cloud->qVelX;
  if (cloud->qX > (272 << 8)) cloud->qX = -(120 << 8);
  if (cloud->qX < -(120 << 8)) cloud->qX = 272 << 8;

  cloud->qY += cloud->qVelY;
  if (cloud->qY > (172 << 8)) cloud->qY = -(16 << 8);
  if (cloud->qY < -(16 << 8)) cloud->qY = 172 << 8;

  s->x = cloud->qX >> 8;
  s->y = cloud->qY >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsCloudFall, 0x080683A4: a cloud going down and to the right as the Tornado climbs. */
void Task_CongratsCloudFall(void) {
  struct CongratsCloud *cloud = TASK_DATA(gCurTask);
  struct Sprite *s = &cloud->s;

  cloud->qX += 0x800;
  cloud->qY += 0x800;

  cloud->qX += cloud->qVelX;
  if (cloud->qX > (272 << 8)) cloud->qX -= 300 << 8;
  cloud->qY += cloud->qVelY;
  if (cloud->qY > (172 << 8)) cloud->qY -= 300 << 8;

  s->x = cloud->qX >> 8;
  s->y = cloud->qY >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsCloudRise, 0x08068418: a cloud rising past the fall, and from over the top back to the bottom, further
 *  right. */
void Task_CongratsCloudRise(void) {
  struct CongratsCloud *cloud = TASK_DATA(gCurTask);
  struct Sprite *s = &cloud->s;

  cloud->qY += cloud->qVelY;
  if (cloud->qY < -(16 << 8)) {
    cloud->qY = 172 << 8;
    cloud->qX += cloud->qVelX * 200;
    if (cloud->qX > (272 << 8)) cloud->qX -= 300 << 8;
  }

  s->x = cloud->qX >> 8;
  s->y = cloud->qY >> 8;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_CongratsCloudLeave, 0x08068480: a cloud rising until it is over the top, and gone. */
void Task_CongratsCloudLeave(void) {
  struct CongratsCloud *cloud = TASK_DATA(gCurTask);
  struct Sprite *s = &cloud->s;

  if (cloud->qY >= -(16 << 8)) {
    cloud->qY += cloud->qVelY;
    s->x = cloud->qX >> 8;
    s->y = cloud->qY >> 8;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}
