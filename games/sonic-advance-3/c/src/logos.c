// The makers' logos, over the runners in their meadow: the first of the intro's scenes.
#include "background.h"
#include "core.h"
#include "screen.h"
#include "sprite.h"
#include "stage.h"
#include "task.h"
#include "time.h"

#define SCENE_SEGA 1
#define SCENE_SONIC_TEAM 2

#define MUS_INTRO 0
#define TM_MEADOW 424
#define TM_SEGA 425
#define TM_SONIC_TEAM 426
#define ANIM_SONIC_RUNS 161
#define ANIM_TAILS_RUNS 487

#ifdef MATCHING
#define DUE_FIRST()
#else
/** What the console does by itself before the next instruction, such as a line's copy, done before a store of it. */
#define DUE_FIRST() do { if (gba_clock_running()) gba_clock_vcount(); } while (0)
#endif

// how many lines the screen has, each with the meadow's layer at a scale of its own, and how many scales there are
#define NUM_LINES 160
#define NUM_SCALES 256
// the frames a logo shows, and those it fades in and out in
#define LOGO_FRAMES 150
#define FADE_FRAMES 8

/** How a sprite is turned, stretched and placed. */
struct SpriteTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX, scaleY;
  /* 0x06 */ s16 x, y;
  /* 0x0A */ s16 fillerA;        // (the console's compiler adds it by itself)
};

/** What the H-blank gives the meadow's layer for a line: its scale, and where it starts. */
struct MeadowLine {
  /* 0x00 */ s16 pa, pb, pc, pd;
  /* 0x08 */ u16 x, xHigh;
  /* 0x0C */ u16 y, yHigh;
};

/** A scene of the intro, as its task keeps it. */
struct IntroScene {
  /* 0x000 */ struct Sprite sonic;
  /* 0x028 */ struct Sprite tails;
  /* 0x050 */ struct SpriteTransform sonicTurn;
  /* 0x05C */ struct SpriteTransform tailsTurn;
  /* 0x068 */ struct Background meadow;
  /* 0x0A8 */ struct Background logo;
  /* 0x0E8 */ struct Background title;
  /* 0x128 */ s16 scene;
  /* 0x12C */ struct MeadowLine *lines;
  /* 0x130 */ u32 *scales;       // how far a line is stretched, by how many lines it is from the horizon
  /* 0x134 */ s16 meadowX;
  /* 0x136 */ s16 horizon;
  /* 0x138 */ u16 scrollX;
  /* 0x13A */ u16 scrollY;
  /* 0x13C */ s16 framesLeft;
  /* 0x13E */ s16 unk13E;
  /* 0x140 */ u16 speedX;
  /* 0x142 */ u16 speedY;
  /* 0x144 */ u16 unk144;
  /* 0x146 */ u16 unk146;
  /* 0x148 */ u16 unk148;
  /* 0x14A */ u16 unk14A;
  /* 0x14C */ u16 unk14C;
  /* 0x14E */ u16 unk14E[16];
};

void Task_LogosStart(void);
void Task_LogosBefore(void);
void Task_LogosShow(void);
void Task_LogosAfter(void);
void Task_IntroTitle(void);
void TaskDestructor_IntroScene(struct Task *t);
void LogosCreateBackgrounds(struct IntroScene *intro);
void LogosCreateRunners(struct IntroScene *intro);
void LogosSetLines(void);
void LogosShowRunners(void);
s16 LogosSkipped(void);
void CreateEmeraldHand(u8 from);
void CreateIntroSonic(void);
void CreateIntroEnd(u8 from);
void LeaveIntro(u8 to);
u16 ColorForScreen(u16 color);
void TransformSprite(struct Sprite *s, struct SpriteTransform *transform);
void *EwramMalloc(u32 size);
void EwramFree(void *space);
void *memset(void *, int, unsigned int);

/** CreateLogos, 0x080A1D14: the task of one of the intro's scenes that have the meadow, with the screen black until it
 *  starts. Start leaves the intro once the logos have been seen. */
void CreateLogos(s16 scene) {
  struct IntroScene *intro;

  TIME(0x080A1D14, 0x080A1D2E, 0x080BCB6D);
  intro = TASK_DATA(TaskCreate(CODE(Task_LogosStart), sizeof(struct IntroScene), 0x1000, 0, CODE(TaskDestructor_IntroScene)));
  TIME(0x080A1D30, 0x080A1D44, scene != SCENE_SEGA && scene != SCENE_SONIC_TEAM ? 0x080A1D5D : 0x080A1D47, IW);
  if (scene == SCENE_SEGA || scene == SCENE_SONIC_TEAM) {
    gStageData.unk7 = 0;
    TIME(0x080A1D46, 0x080A1D4A, 0x080A1D61);
  } else {
    gStageData.unk7 = 1;
    TIME(0x080A1D5C, 0x080A1D5E, 0x080A1D61);
  }
  intro->meadowX = -240;
  intro->horizon = 140;
  intro->scrollX = 0;
  intro->scrollY = 0;
  intro->framesLeft = 0;
  intro->unk13E = 0;
  intro->speedX = 0;
  intro->speedY = -48;
  intro->unk144 = 16;
  intro->unk146 = 16;
  intro->unk148 = 0;
  intro->unk14A = 0;
  intro->scene = scene;
  gBldRegs.bldCnt = 0xFF;
  gBldRegs.bldAlpha = 0;
  gBldRegs.bldY = 0x10;
  TIME(0x080A1D60, 0x080A1DE2, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** LogosCreateBackgrounds, 0x080A1DF4: the display set for the scene, the meadow, and the scene's logo or the title's
 *  picture before it. */
void LogosCreateBackgrounds(struct IntroScene *intro) {
  struct Background *bg = &intro->meadow;

  gDispCnt = 0x42;
  gBgCntRegs[0] = 0x1F0C;
  gBgCntRegs[1] = 0x1708;
  gBgCntRegs[2] = 0x6B81;
  gBgScrollRegs[0][0] = 0;
  gBgScrollRegs[0][1] = 0;
  gBgScrollRegs[1][0] = 16;
  gBgScrollRegs[1][1] = 116;
  gBgScrollRegs[2][0] = 0;
  gBgScrollRegs[2][1] = 0;
  gBgScrollRegs[3][0] = 0;
  gBgScrollRegs[3][1] = 0;

  bg->graphics.dest = (void *)VRAM;
  bg->graphics.anim = 0;
  bg->layoutVram = (u16 *)(VRAM + 11 * 0x800);
  bg->unk18 = 0;
  bg->unk1A = 0;
  bg->tilemapId = TM_MEADOW;
  bg->unk1E = 0;
  bg->unk20 = 0;
  bg->unk22 = 0;
  bg->unk24 = 0;
  bg->targetTilesX = 32;
  bg->targetTilesY = 32;
  bg->paletteOffset = 0;
  bg->animFrameCounter = 0;
  bg->animDelayCounter = 0;
  bg->flags = 6;
  bg->scrollX = 0;
  bg->scrollY = 0;
  TIME(0x080A1DF4, 0x080A1E64, 0x080BCFFD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  DrawBackground(bg);
  TIME(0x080A1E66, 0x080A1E72, intro->scene == 3 ? 0x080A1E79 : 0x080A1E75, IW);
#ifndef MATCHING
  if (intro->scene != 3) TIME(0x080A1E74, 0x080A1E76, intro->scene == 5 ? 0x080A1E79 : 0x080A1EBB);
#endif

  if (intro->scene == 3 || intro->scene == 5) {
    struct Background *bg = &intro->title;
    bg->graphics.dest = (void *)(VRAM + 0x8000);
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)(VRAM + 23 * 0x800);
    bg->unk18 = 0;
    bg->unk1A = 0;
    bg->tilemapId = 423;
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 32;
    bg->targetTilesY = 32;
    bg->paletteOffset = 0;
    bg->animFrameCounter = 0;
    bg->animDelayCounter = 0;
    bg->flags = 0x11;
    bg->scrollX = 0;
    bg->scrollY = 0;
    TIME(0x080A1E78, 0x080A1EB8, 0x080BCFFD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    DrawBackground(bg);
  }

  TIME(0x080A1EBA, 0x080A1ECA, intro->scene == SCENE_SEGA || intro->scene == SCENE_SONIC_TEAM ? 0x080A1ECD : 0x080A1F53, IW);
  if (intro->scene == SCENE_SEGA || intro->scene == SCENE_SONIC_TEAM) {
    struct Background *bg = &intro->logo;
    bg->graphics.dest = (void *)(VRAM + 0xC000);
    bg->graphics.anim = 0;
    bg->layoutVram = (u16 *)(VRAM + 31 * 0x800);
    bg->unk18 = 0;
    bg->unk1A = 0;
    TIME(0x080A1ECC, 0x080A1EE6, intro->scene == SCENE_SEGA ? 0x080A1EE9 : 0x080A1F21, IW, IW, IW, IW, IW, IW);
    if (intro->scene == SCENE_SEGA) {
      bg->tilemapId = TM_SEGA;
      TIME(0x080A1EE8, 0x080A1EEA, 0x080A1F25);
    } else {
      bg->tilemapId = TM_SONIC_TEAM;
      TIME(0x080A1F20, 0x080A1F22, 0x080A1F25);
    }
    bg->unk1E = 0;
    bg->unk20 = 0;
    bg->unk22 = 0;
    bg->unk24 = 0;
    bg->targetTilesX = 32;
    bg->targetTilesY = 32;
    bg->paletteOffset = 0;
    bg->animFrameCounter = 0;
    bg->animDelayCounter = 0;
    bg->flags = 0;
    bg->scrollX = 0;
    bg->scrollY = 0;
    TIME(0x080A1F24, 0x080A1F50, 0x080BCFFD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    DrawBackground(bg);
  }
  TIME(0x080A1F52, 0x080A1F56, BACK);
}

/** LogosCreateRunners, 0x080A1F58: Sonic and Tails, running towards the camera, each with the turn that stretches and
 *  places them. */
void LogosCreateRunners(struct IntroScene *intro) {
  struct Sprite *s = &intro->sonic;
  struct SpriteTransform *turn = &intro->sonicTurn;

  s->tiles = (u8 *)OBJ_VRAM0;
  s->frameFlags = 0x1020;
  s->anim = ANIM_SONIC_RUNS;
  s->x = 130;
  s->y = 140;
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->qAnimDelay = 0;
  s->prevAnim = -1;
  s->variant = 3;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  turn->rotation = 0;
  turn->scaleX = -0xE0;
  turn->scaleY = 0xE0;
  turn->x = s->x;
  turn->y = s->y;

  s = &intro->tails;
  turn = &intro->tailsTurn;
  s->tiles = (u8 *)(OBJ_VRAM0 + 64 * 32);
  s->frameFlags = 0x1021;
  s->anim = ANIM_TAILS_RUNS;
  s->x = 100;
  s->y = 140;
  s->oamFlags = SPRITE_OAM_ORDER(16);
  s->qAnimDelay = 0;
  s->prevAnim = -1;
  s->variant = 4;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 1;
  s->hitboxes[0].index = -1;
  turn->rotation = 0;
  turn->scaleX = -0x100;
  turn->scaleY = 0x100;
  turn->x = s->x;
  turn->y = s->y;
  TIME(0x080A1F58, 0x080A2000, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
}

/** LogosSetLines, 0x080A201C: the meadow a frame nearer, with what the H-blank gives its layer for each line. The sky
 *  is the lines above the horizon, and the further a line is from it the larger it's drawn. */
void LogosSetLines(void) {
  struct IntroScene *intro = TASK_DATA(gCurTask);
  struct MeadowLine *line;
  s16 i;

  gHBlankCopySize = sizeof(struct MeadowLine);
  gHBlankCopyTarget = (void *)(0x04000000 + REG_BG2PA);
  gBgOffsetsHBlankPrimary = line = intro->lines;
  gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

  intro->scrollX += intro->speedX;
  intro->scrollX &= 0xFFF;
  intro->scrollY += intro->speedY;
  intro->scrollY &= 0x7FF;
  intro->unk148 += intro->unk144;
  intro->unk14A += intro->unk146;
  TIME(0x080A201C, 0x080A20AA, 0x080A20AD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);

  for (i = 0; i < NUM_LINES; i++, line++) {
    s16 from = i - intro->horizon >= 0 ? i - intro->horizon : intro->horizon - i;
    u16 y = from * intro->scales[from] * 2 + intro->scrollY * 16;

    TIME(0x080A20AC, 0x080A20BA, i < intro->horizon ? 0x080A2109 : 0x080A20BD, IW);
#ifndef MATCHING
    if (i < intro->horizon) TIME(0x080A2108, 0x080A210A, 0x080A210D, IW);
    else TIME(0x080A20BC, 0x080A20C0, 0x080A210D, IW);
#endif
    TIME(0x080A210C, 0x080A2138, i < intro->horizon ? 0x080A213B : 0x080A214D, IW, EW, from, IW, IW);
    if (i < intro->horizon) {
      TIME(0x080A213A, 0x080A213E, (s16)y < 0 ? 0x080A2141 : 0x080A215D);
      if ((s16)y < 0) {
        y -= 0x8000;
        TIME(0x080A2140, 0x080A2144, 0x080A2159);
        TIME(0x080A2158, 0x080A215A, 0x080A215D);
      }
    } else {
      TIME(0x080A214C, 0x080A2150, (s16)y < 0 ? 0x080A215D : 0x080A2153);
      if ((s16)y >= 0) {
        y += 0x8000;
        TIME(0x080A2152, 0x080A2156, 0x080A2159);
        TIME(0x080A2158, 0x080A215A, 0x080A215D);
      }
    }
    // (a line's copy reads the list a few cycles into its H-blank, which can be between two of these, so each has its time)
    TIME(0x080A215C, 0x080A2168, 0x080A216B, IW, EW);
    DUE_FIRST();
    line->pa = intro->scales[from] >> 2;
    TIME(0x080A216A, 0x080A218A, 0x080A218D, EW, IW, IW, EW, intro->meadowX, IW);
    DUE_FIRST();
    line->x = (intro->scales[from] * intro->meadowX >> 2) + intro->scrollX * 16;
    TIME(0x080A218C, 0x080A218C, 0x080A218F, EW);
    DUE_FIRST();
    line->y = y;
    TIME(0x080A218E, 0x080A219E, i < NUM_LINES - 1 ? 0x080A20AD : 0x080A21A1, EW);
  }
  TIME(0x080A21A0, 0x080A21AA, BACK);
}

/** Task_LogosStart, 0x080A21AC: the scene's first frame: its layers, the runners, room for its lines and their scales,
 *  and the song with the first logo. */
void Task_LogosStart(void) {
  struct IntroScene *intro = TASK_DATA(gCurTask);
  struct MeadowLine line;
  struct MeadowLine *first = &line;
  struct MeadowLine *lines;
  s16 i;

  TIME(0x080A21AC, 0x080A21C6, 0x080CA089, IW, IW);
  memset(first, 0, sizeof(line));
  // (memset's way for these 16 bytes)
  TIME(0x080CA088, 0x080CA0AC, 0x080CA0AF);
  TIME(0x080CA0AE, 0x080CA0BA, 0x080CA0BD, IW, IW, IW, IW);
  TIME(0x080CA0BC, 0x080CA0BC, 0x080CA0C3);
  TIME(0x080CA0C2, 0x080CA0C4, 0x080CA0C7);
  TIME(0x080CA0C6, 0x080CA0C8, 0x080CA0CF);
  TIME(0x080CA0CE, 0x080CA0D4, 0x080CA0D7);
  TIME(0x080CA0D6, 0x080CA0D8, BACK);
  first->pa = 0x100;
  first->pd = 0x100;
  gDispCnt = 0x42;
  TIME(0x080A21C8, 0x080A21DA, 0x080A1DF5, IW, IW, IW);
  LogosCreateBackgrounds(intro);
  TIME(0x080A21DC, 0x080A21E0, 0x080A1F59);
  LogosCreateRunners(intro);

  TIME(0x080A21E2, 0x080A21E8, 0x080C6751);
  intro->lines = EwramMalloc(NUM_LINES * sizeof(struct MeadowLine));
  lines = intro->lines;
  TIME(0x080A21EA, 0x080A21F2, 0x080A21F5, IW);
  for (i = 0; i < NUM_LINES; i++, lines++) {
    TIME(0x080A21F4, 0x080A21FC, 0x080C7199);
    CpuSet(&line, lines, sizeof(line) / 2);
    TIME(0x080C719A, 0x080C719A, BACK);
    TIME(0x080A21FE, 0x080A220E, i < NUM_LINES - 1 ? 0x080A21F5 : 0x080A2211);
  }

  TIME(0x080A2210, 0x080A2216, 0x080C6751);
  intro->scales = EwramMalloc(NUM_SCALES * sizeof(u32));
  TIME(0x080A2218, 0x080A2220, 0x080A2223, IW);
  for (i = 0; i < NUM_SCALES; i++) {
    TIME(0x080A2222, 0x080A2240, 0x080C85D9, IW);
    intro->scales[i] = 0x100000 / (i * 0x10 + 0x400);
#ifndef MATCHING
    gba_clock_divsi3(0x080C85D8, 0x100000, i * 0x10 + 0x400, BACK);
#endif
    TIME(0x080A2242, 0x080A224E, i < NUM_SCALES - 1 ? 0x080A2223 : 0x080A2251, EW);
  }

  TIME(0x080A2250, 0x080A2252, 0x080A2255);
  for (i = 0; i < 16; i++) {
    TIME(0x080A2254, 0x080A2258, 0x080C4885);
    gBgPalette[0x50 + i] = ColorForScreen(0);
    TIME(0x080A225A, 0x080A2272, i < 15 ? 0x080A2255 : 0x080A2275, IW);
  }
  gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES;

  gBldRegs.bldCnt = 0x1D42;
  gBldRegs.bldAlpha = 0x1010;
  gBldRegs.bldY = 0;
  intro->unk14C = 0;
  TIME(0x080A2274, 0x080A229C, 0x080A229F, IW, IW, IW, IW, IW, IW);
  for (i = 0; i < 16; i++) {
    intro->unk14E[i] = 0;
    TIME(0x080A229E, 0x080A22B2, i < 15 ? 0x080A229F : 0x080A22B5, IW);
  }

  TIME(0x080A22B4, 0x080A22C0, (u32)intro->scene > 5 ? 0x080A2367 : 0x080A22C3, IW);
#ifndef MATCHING
  if ((u32)intro->scene <= 5) {
    static const u32 cases[] = { 0x080A2309, 0x080A2319, 0x080A2323, 0x080A233D, 0x080A2345, 0x080A2355 };
    TIME(0x080A22C2, 0x080A22CA, cases[intro->scene], ROM);
  }
#endif
  switch (intro->scene) {
    case 0:
      gCurTask->main = CODE(Task_LogosBefore);
      TIME(0x080A2308, 0x080A230E, 0x080A2365, IW);
      break;
    case SCENE_SEGA:
      TIME(0x080A2318, 0x080A231A, 0x080BA329);
      m4aMPlayAllStop();
      TIME(0x080A231C, 0x080A2320, 0x080BA1F5);
      m4aSongNumStart(MUS_INTRO);
      // fall through
    case SCENE_SONIC_TEAM:
      intro->framesLeft = 10;
      gCurTask->main = CODE(Task_LogosBefore);
      TIME(0x080A2322, 0x080A2332, 0x080A2365, IW, IW);
      break;
    case 3:
      intro->framesLeft = 0;
      gCurTask->main = CODE(Task_IntroTitle);
      TIME(0x080A233C, 0x080A2342, 0x080A235B);
      TIME(0x080A235A, 0x080A2362, 0x080A2365, IW, IW);
      break;
    case 4:
      gCurTask->main = CODE(Task_LogosBefore);
      TIME(0x080A2344, 0x080A234A, 0x080A2365, IW);
      break;
    case 5:
      intro->framesLeft = 0;
      gCurTask->main = CODE(Task_IntroTitle);
      TIME(0x080A2354, 0x080A2358, 0x080A235B);
      TIME(0x080A235A, 0x080A2362, 0x080A2365, IW, IW);
      break;
  }
#ifndef MATCHING
  if ((u32)intro->scene <= 5) TIME(0x080A2364, 0x080A2364, 0x080A2367, IW);
#endif
  TIME(0x080A2366, 0x080A236C, BACK);
}

/** Task_LogosBefore, 0x080A2714: the runners in the meadow, until the logo starts to show. */
void Task_LogosBefore(void) {
  struct IntroScene *intro = TASK_DATA(gCurTask);

  gDispCnt = 0x1441;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldAlpha = 0;
  gBldRegs.bldY = 0;
  intro->framesLeft--;
  TIME(0x080A2714, 0x080A2740, 0x080A2A51, IW, IW, IW, IW, IW, IW, IW, IW);
  if (!LogosSkipped()) {
    TIME(0x080A2742, 0x080A2746, 0x080A2749);
    TIME(0x080A2748, 0x080A274A, 0x080A29F9);
    LogosShowRunners();
    TIME(0x080A274C, 0x080A274E, 0x080A201D);
    LogosSetLines();
    TIME(0x080A2750, 0x080A2756, intro->framesLeft > 0 ? 0x080A27A1 : 0x080A2759, IW);
    if (intro->framesLeft <= 0) {
      intro->framesLeft = LOGO_FRAMES;
      TIME(0x080A2758, 0x080A2766, intro->scene == 0 ? 0x080A2773 : 0x080A2769, IW, IW);
#ifndef MATCHING
      if (intro->scene != 0) TIME(0x080A2768, 0x080A276A, intro->scene > 3 ? 0x080A2773 : 0x080A276D);
#endif
      if (intro->scene != 0 && intro->scene <= 3) {
        gDispCnt = 0x1541;
        TIME(0x080A276C, 0x080A2770, 0x080A2773, IW);
      }
      TIME(0x080A2772, 0x080A277E, intro->scene != 5 ? 0x080A2789 : 0x080A2781, IW);
      if (intro->scene == 5) {
        gDispCnt = 0x1541;
        TIME(0x080A2780, 0x080A2786, 0x080A2789, IW);
      }
      gBldRegs.bldCnt = 0x3F41;
      gBldRegs.bldAlpha = 0x1000;
      gBldRegs.bldY = 0;
      gCurTask->main = CODE(Task_LogosShow);
      TIME(0x080A2788, 0x080A279E, 0x080A27A1, IW, IW, IW, IW, IW);
    }
  } else {
    TIME(0x080A2742, 0x080A2746, 0x080A27A1);
  }
  TIME(0x080A27A0, 0x080A27A4, BACK);
}

/** Task_LogosShow, 0x080A27CC: the logo, which fades in and, at the end, out. Start leaves the intro once the last one
 *  has gone. */
void Task_LogosShow(void) {
  struct IntroScene *intro = TASK_DATA(gCurTask);
  s16 shown;

  intro->framesLeft--;
  TIME(0x080A27CC, 0x080A27EA, intro->framesLeft >= LOGO_FRAMES - FADE_FRAMES ? 0x080A27ED : 0x080A2811, IW, IW, IW, IW);
  if (intro->framesLeft >= LOGO_FRAMES - FADE_FRAMES) {
    shown = (LOGO_FRAMES - intro->framesLeft) << 1;
    gBldRegs.bldAlpha = (16 - shown) << 8 | shown;
    TIME(0x080A27EC, 0x080A2800, 0x080A2833, IW);
  } else if (intro->framesLeft <= FADE_FRAMES) {
    shown = intro->framesLeft << 1;
    gBldRegs.bldAlpha = (16 - shown) << 8 | shown;
    TIME(0x080A2810, 0x080A2812, 0x080A2815);
    TIME(0x080A2814, 0x080A2824, 0x080A2833, IW);
  } else {
    gBldRegs.bldAlpha = 16;
    TIME(0x080A2810, 0x080A2812, 0x080A282D);
    TIME(0x080A282C, 0x080A2830, 0x080A2833, IW);
  }

  TIME(0x080A2832, 0x080A2834, 0x080A2A51);
  if (!LogosSkipped()) {
    TIME(0x080A2836, 0x080A283A, 0x080A283D);
    TIME(0x080A283C, 0x080A283E, 0x080A29F9);
    LogosShowRunners();
    TIME(0x080A2840, 0x080A2842, 0x080A201D);
    LogosSetLines();
    TIME(0x080A2844, 0x080A2850, intro->framesLeft > 0 ? 0x080A28C3 : 0x080A2853, IW);
    if (intro->framesLeft <= 0) {
      TIME(0x080A2852, 0x080A285C, (u32)intro->scene > 5 ? 0x080A28A9 : 0x080A285F, IW);
#ifndef MATCHING
      if ((u32)intro->scene <= 5) {
        static const u32 cases[] = { 0x080A28B3, 0x080A2889, 0x080A2893, 0x080A28A9, 0x080A28A9, 0x080A28A9 };
        TIME(0x080A285E, 0x080A2866, cases[intro->scene], ROM);
      }
#endif
      switch (intro->scene) {
        case 0:
          break;
        case SCENE_SEGA:
          intro->framesLeft = 10;
          TIME(0x080A2888, 0x080A2890, 0x080A28B1);
          TIME(0x080A28B0, 0x080A28B0, 0x080A28B3, IW);
          break;
        case SCENE_SONIC_TEAM:
          intro->framesLeft = 120;
          gStageData.unk7 = 1;
          TIME(0x080A2892, 0x080A28A2, 0x080A28B3, IW, IW);
          break;
        case 3:
        case 4:
        case 5:
        default:
          intro->framesLeft = 1;
          TIME(0x080A28A8, 0x080A28AE, 0x080A28B1);
          TIME(0x080A28B0, 0x080A28B0, 0x080A28B3, IW);
          break;
      }
      gDispCnt = 0x1441;
      gCurTask->main = CODE(Task_LogosAfter);
      TIME(0x080A28B2, 0x080A28C0, 0x080A28C3, IW, IW, IW);
    }
  } else {
    TIME(0x080A2836, 0x080A283A, 0x080A28C3);
  }
  TIME(0x080A28C2, 0x080A28C6, BACK);
}

/** Task_LogosAfter, 0x080A28D8: the runners once the logo has gone, then the intro's next scene. */
void Task_LogosAfter(void) {
  struct IntroScene *intro = TASK_DATA(gCurTask);

  intro->framesLeft--;
  TIME(0x080A28D8, 0x080A28EC, 0x080A2A51, IW, IW, IW, IW);
  if (!LogosSkipped()) {
    TIME(0x080A28EE, 0x080A28F4, 0x080A28F7);
    TIME(0x080A28F6, 0x080A28FC, intro->framesLeft > 0 ? 0x080A28FF : 0x080A2911, IW);
    if (intro->framesLeft > 0) {
      TIME(0x080A28FE, 0x080A2900, 0x080A29F9);
      LogosShowRunners();
      TIME(0x080A2902, 0x080A2904, 0x080A201D);
      LogosSetLines();
      TIME(0x080A2906, 0x080A2906, 0x080A296B);
    } else {
      gBldRegs.bldCnt = 0xFF;
      gBldRegs.bldAlpha = 0;
      gBldRegs.bldY = 16;
      TIME(0x080A2910, 0x080A2926, intro->scene == SCENE_SEGA ? 0x080A294F : 0x080A2929, IW, IW, IW, IW);
#ifndef MATCHING
      if (intro->scene != SCENE_SEGA) {
        TIME(0x080A2928, 0x080A292A, intro->scene > SCENE_SEGA ? 0x080A293D : 0x080A292D);
        if (intro->scene < SCENE_SEGA) {
          TIME(0x080A292C, 0x080A292E, intro->scene == 0 ? 0x080A2947 : 0x080A2931);
          if (intro->scene != 0) TIME(0x080A2930, 0x080A2930, 0x080A2963);
        } else {
          TIME(0x080A293C, 0x080A293E, intro->scene == SCENE_SONIC_TEAM ? 0x080A2957 : 0x080A2941);
          if (intro->scene != SCENE_SONIC_TEAM) {
            TIME(0x080A2940, 0x080A2942, intro->scene == 4 ? 0x080A295D : 0x080A2945);
            if (intro->scene != 4) TIME(0x080A2944, 0x080A2944, 0x080A2963);
          }
        }
      }
#endif
      switch (intro->scene) {
        case 0:
          TIME(0x080A2946, 0x080A294A, 0x080A2AB1);
          CreateEmeraldHand(1);
          TIME(0x080A294C, 0x080A294C, 0x080A2963);
          break;
        case SCENE_SEGA:
          TIME(0x080A294E, 0x080A2952, 0x080A2AB1);
          CreateEmeraldHand(0);
          TIME(0x080A2954, 0x080A2954, 0x080A2963);
          break;
        case SCENE_SONIC_TEAM:
          TIME(0x080A2956, 0x080A2958, 0x080A3B91);
          CreateIntroSonic();
          TIME(0x080A295A, 0x080A295A, 0x080A2963);
          break;
        case 4:
          TIME(0x080A295C, 0x080A2960, 0x080A2D85);
          CreateIntroEnd(1);
          break;
      }
      TIME(0x080A2962, 0x080A2968, 0x080BCC05, IW);
      TaskDestroy(gCurTask);
    }
  } else {
    TIME(0x080A28EE, 0x080A28F4, 0x080A296B);
  }
  TIME(0x080A296A, 0x080A296E, BACK);
}

/** TaskDestructor_IntroScene, 0x080A2974: the scene's memory given back, with the H-blank's copies stopped. */
void TaskDestructor_IntroScene(struct Task *t) {
  struct IntroScene *intro = TASK_DATA(t);

  TIME(0x080A2974, 0x080A2980, 0x080C67B5, IW, IW);
  EwramFree(intro->lines);
  TIME(0x080A2982, 0x080A298A, 0x080C67B5, IW);
  EwramFree(intro->scales);
  gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
  TIME(0x080A298C, 0x080A299C, BACK, IW, IW);
}

/** LogosShowRunners, 0x080A29F8: Sonic and Tails on the sprites' list, each a frame further in their run. */
void LogosShowRunners(void) {
  struct IntroScene *intro = TASK_DATA(gCurTask);
  struct Sprite *s = &intro->sonic;

  TIME(0x080A29F8, 0x080A2A0A, 0x080BF0C5, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x080A2A0C, 0x080A2A14, 0x080BF56D);
  TransformSprite(s, &intro->sonicTurn);
  TIME(0x080A2A16, 0x080A2A1A, 0x080BFFB5);
  DisplaySprite(s);

  s = &intro->tails;
  TIME(0x080A2A1C, 0x080A2A24, 0x080BF0C5);
  UpdateSpriteAnimation(s);
  TIME(0x080A2A26, 0x080A2A30, 0x080BF56D);
  TransformSprite(s, &intro->tailsTurn);
  TIME(0x080A2A32, 0x080A2A36, 0x080BFFB5);
  DisplaySprite(s);
  TIME(0x080A2A38, 0x080A2A3C, BACK);
}

/** LogosSkipped, 0x080A2A50: whether Start was pressed in a scene it leaves, and then the title screen next. */
s16 LogosSkipped(void) {
  struct IntroScene *intro = TASK_DATA(gCurTask);

#ifndef MATCHING
  TIME(0x080A2A50, 0x080A2A5E, gStageData.unk7 ? 0x080A2A61 : 0x080A2AA9, IW, IW, IW);
  if (gStageData.unk7) {
    TIME(0x080A2A60, 0x080A2A6A, intro->scene != 0 ? 0x080A2A6D : 0x080A2AA9, IW);
    if (intro->scene != 0) {
      TIME(0x080A2A6C, 0x080A2A6E, intro->scene <= 3 ? 0x080A2A71 : 0x080A2AA9);
      if (intro->scene <= 3) TIME(0x080A2A70, 0x080A2A7A, (gPressedKeys & START_BUTTON) ? 0x080A2A7D : 0x080A2AA9, IW);
    }
  }
#endif
  if (gStageData.unk7 && intro->scene != 0 && intro->scene <= 3 && (gPressedKeys & START_BUTTON)) {
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    TIME(0x080A2A7C, 0x080A2A8C, 0x0808AA69, IW, IW);
    LeaveIntro(2);
    TIME(0x080A2A8E, 0x080A2A90, 0x080A2AAB);
    TIME(0x080A2AAA, 0x080A2AAC, BACK);
    return TRUE;
  }
  TIME(0x080A2AA8, 0x080A2AA8, 0x080A2AAB);
  TIME(0x080A2AAA, 0x080A2AAC, BACK);
  return FALSE;
}
