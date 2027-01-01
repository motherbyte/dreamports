// Stage setup, main stage loop, music manager, water init, and input history in C.
#include "stage_init.h"
#include "screen.h"
#include "time.h"
#include "bg_triangles.h"
#include "pause_menu.h"
#include "dma.h"
#include "time_calls.h"
#include "time_stage_setup.h"

// the VCount interrupt's place in the interrupt table
#define INTR_INDEX_VCOUNT 3

void m4aSongNumStop(u16 n);

// External functions called by stage setup / loop (addresses in addresses.json)
void TaskDestructor_GameStage(struct Task *t);
void StageInitCounters(void);
struct Task *CreateStageUI(void);
void CreateChaoHuntHUD(void);
void CreateStageRingsManager(void);
void CreateEntitiesManager(void);
bool32 CreateSpotlightsManager(void);
void StageInitCollectRings(void);
struct Task *CreateMultiplayerReceiveEventMgr(void);
struct Task *CreateMultiplayerSendEventMgr(void);
void CreateMultiplayerPlayer(u8 id);
void CreateOpponentPositionIndicator(u8 id);
struct Task *CreateMultiplayerChao(u8 place, u8 id);
struct Task *CreateScreenShake(u32 strength, u32 fade, u32 speed, u32 frames, u32 flags);
void CreateMultiplayerFinishHandler(void);
void StageMusicResume(void);
void Task_WaterUpdate(void);
void TaskDestructor_Water(struct Task *t);
void WaterVBlankCallback(void);
void WaterVCountIntr(void);
struct Task *PlayerCreateEffect(s16 x, s16 y, u8 flags, s8 playerId, void (*main)(void),
                                void (*destructor)(struct Task *));
void TransformSprite(struct Sprite *s, struct SpriteTransform *transform);
extern u8 gOamMatrixIndex;
extern const s16 gSineTable[];

typedef void (*VoidFunc)(void);
extern const VoidFunc gUnknown_084A6A18[];
extern const u16 gUnknown_084A6A08[];
extern const u16 gUnknown_084A69E4[];

struct StageMPlayInfo {
  /* 0x00 */ const void *songHeader;
  /* 0x04 */ union {
    u32 status;
    vu16 statusLo;
  } u;
};

struct StageMPlayEntry {
  /* 0x00 */ struct StageMPlayInfo *info;
  /* 0x04 */ void *track;
  /* 0x08 */ u8 unk8;
  /* 0x0A */ u16 unkA;
};

struct StageSongEntry {
  /* 0x00 */ const void *header;
  /* 0x04 */ u16 ms;
  /* 0x06 */ u16 me;
};

extern const struct StageMPlayEntry gStageMPlayTable[];
extern const struct StageSongEntry gStageSongTable[];
extern struct StageMPlayInfo gStageMPlayInfo_BGM;

// the sound engine's player controls, from the kit (kit/gba/c/lib/m4a/)
struct MP2KPlayerState;
void m4aMPlayImmInit(struct MP2KPlayerState *mplayInfo);
void m4aMPlayVolumeControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, u16 volume);
void m4aMPlayFadeIn(struct MP2KPlayerState *mplayInfo, u16 speed);
void m4aMPlayTempoControl(struct MP2KPlayerState *mplayInfo, u16 tempo);

/** StageMusicResume, 0x0803CB4C: the stage's song with its tracks set afresh, every one at full volume and fading
 *  in, and twice as fast while the speed shoes last. */
void StageMusicResume(void) {
  struct MP2KPlayerState *bgm = (struct MP2KPlayerState *)&gStageMPlayInfo_BGM;

  m4aMPlayImmInit(bgm);
  m4aMPlayVolumeControl(bgm, 0xFF, 4);
  m4aMPlayFadeIn(bgm, 4);
  if (gStagePlayer.itemEffect & 4) {
    m4aMPlayTempoControl(bgm, 0x200);
  }
}

/** InitPlayerWrapper, 0x08046C84: forwards player initialization to InitPlayer. */
void InitPlayerWrapper(s32 character, s32 level, u32 id, struct StagePlayer *player) {
  TIME(0x08046C84, 0x08046C88, 0x080421E9);
  InitPlayer(character, level, id, player);
  TIME(0x08046C8A, 0x08046C8C, BACK);
}

/** RecordInputHistory, 0x0804D108: shifts the 60-frame input and pressed-key history rings and inserts the latest keys. */
void RecordInputHistory(u16 keys) {
  u16 *heldDst = &gUnknown_030060F0[59];
  u16 *pressedDst = &gUnknown_03006170[59];
  s32 i = 58;
  u16 *heldSrc;
  u16 *pressedSrc;

  TIME(0x0804D108, 0x0804D112, 0x0804D115u);
  do {
    heldSrc = heldDst - 1;
    *heldDst = *heldSrc;
    heldDst = heldSrc;

    pressedSrc = pressedDst - 1;
    *pressedDst = *pressedSrc;
    pressedDst = pressedSrc;

    i--;
    TIME(0x0804D114, 0x0804D128, i >= 0 ? 0x0804D115u : 0x0804D12Bu, IW, IW, IW, IW);
  } while (i >= 0);

  *heldSrc = keys;
  *pressedSrc = keys & ~heldSrc[1];
  TIME(0x0804D12A, 0x0804D138, BACK, IW, IW, IW);
}

/** TaskDestructor_SmallAirBubble, 0x0804C3C8: a small air bubble gone, and one fewer rising. */
void TaskDestructor_SmallAirBubble(struct Task *t) {
  gSmallAirBubbleCount--;
  TIME(0x0804C3C8, 0x0804C3D0, BACK, IW, IW);
}

/** How a sprite is turned, stretched and placed: TransformSprite's second value (sprite.c). */
struct SpriteTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
};

#define MAX_SMALL_BUBBLE_COUNT 11
#define BUBBLE_TILES_SMALL ((void *)0x06012A20)
#define BUBBLE_TILES_GROUP ((void *)0x06012AA0)
#define ANIM_BUBBLE_SMALL 0x2F1
#define ANIM_BUBBLE_GROUP 0x2F2

/** A bubble rising from under the water: where it is in 8.8ths of a pixel, how fast across and up, its frames,
 *  how it is turned by the random flips it was made with, and its sprite and transform. */
struct SmallAirBubble {
  /* 0x00 */ s32 x;
  /* 0x04 */ s32 y;
  /* 0x08 */ s16 dx;
  /* 0x0A */ s16 dy;
  /* 0x0C */ u8 fillerC[4];
  /* 0x10 */ s16 t;
  /* 0x12 */ s16 unk12;
  /* 0x14 */ u16 flips;
  /* 0x16 */ s8 playerId;
  /* 0x17 */ u8 filler17;
  /* 0x18 */ struct Sprite s;
  /* 0x48 */ struct SpriteTransform transform;
};

/** Task_SmallAirBubble, 0x0804C18C: a small bubble rising: swaying sideways, rising half a pixel a frame and
 *  growing to full size over its first 16 frames, its speed across falling off by an eighth each frame, turned
 *  by the flips it was made with. It bursts at the water line, after 481 frames, or off the screen. */
void Task_SmallAirBubble(void) {
  struct SmallAirBubble *b = TASK_DATA(gCurTask);
  struct Sprite *s = &b->s;
  struct SpriteTransform *tf = &b->transform;
  s16 t = b->t;
  s32 x = b->x;
  s32 y = b->y;
  s32 scale;

  tf->x = ((x + (gSineTable[(t & 0xFF) * 4] >> 4)) >> 8) - gStageCamera.x;
  tf->y = (y >> 8) - gStageCamera.y;
  scale = (t + 1) << 4;
  TIME(0x0804C18C, 0x0804C1DC, scale <= 256 ? 0x0804C1E1u : 0x0804C1DFu,
       IW, IW, IW, IW, IW, ROM, IW, IW, IW, IW);
  if (scale > 256) {
    scale = 256;
    TIME(0x0804C1DE, 0x0804C1DE, 0x0804C1E1u);
  }
  tf->scaleX = scale;
  tf->scaleY = scale;
  TIME(0x0804C1E0, 0x0804C1EC, (b->flips & 1) ? 0x0804C1EFu : 0x0804C1F3u, IW, IW, IW);
  if (b->flips & 1) tf->scaleX = -scale;
  TIME(0x0804C1F2, 0x0804C1FA, (b->flips & 2) ? 0x0804C1FDu : 0x0804C203u, IW);
  if (b->flips & 2) tf->scaleY = -tf->scaleY;

#ifndef MATCHING
  TIME(0x0804C202, 0x0804C20E, (u16)(tf->x + 32) > 304 ? 0x0804C23Bu : 0x0804C211u, IW);
  if ((u16)(tf->x + 32) <= 304) {
    TIME(0x0804C210, 0x0804C21A, (u16)(tf->y + 32) > 224 ? 0x0804C23Bu : 0x0804C21Du, IW);
    if ((u16)(tf->y + 32) <= 224) {
      TIME(0x0804C21C, 0x0804C224, gStageWater.currentWaterLevel < 0 ? 0x0804C23Bu : 0x0804C227u, IW);
      if (gStageWater.currentWaterLevel >= 0) {
        TIME(0x0804C226, 0x0804C22A, (y >> 8) - 3 < gStageWater.currentWaterLevel ? 0x0804C23Bu : 0x0804C22Du);
        if ((y >> 8) - 3 >= gStageWater.currentWaterLevel) {
          TIME(0x0804C22C, 0x0804C238, b->t > 480 ? 0x0804C23Bu : 0x0804C259u, IW, IW);
        }
      }
    }
  }
#endif
  if ((u16)(tf->x + 32) > 304 || (u16)(tf->y + 32) > 224 || gStageWater.currentWaterLevel < 0
      || (y >> 8) - 3 < gStageWater.currentWaterLevel || b->t > 480) {
    TIME(0x0804C23A, 0x0804C23E, 0x08001621u, IW);
    TaskDestroy(gCurTask);
    TIME(0x0804C240, 0x0804C240, 0x0804C2ABu);
    TIME(0x0804C2AA, 0x0804C2AE, BACK);
    return;
  }

  b->x += b->dx;
  b->y += b->dy;
  b->dx -= b->dx >> 3;
  b->t++;

  s->frameFlags = SPRITE_PRIORITY(2);
  s->frameFlags |= gOamMatrixIndex++ | 0x20;
  TIME(0x0804C258, 0x0804C29A, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x0804C29C, 0x0804C2A2, 0x080037D1u);
  TransformSprite(s, tf);
  TIME(0x0804C2A4, 0x0804C2A8, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0804C2AA, 0x0804C2AE, BACK);
}

/** CreateAirBubble, 0x0804BFF8: a bubble rising from where it is told, in 8.8ths of a pixel, with the speed
 *  across it is told: a small one, or a group of them turned by the game's random numbers. While 12 are rising
 *  no more are made, and it gives back nothing then. */
struct Task *CreateAirBubble(s32 x, s32 y, s32 dx, s32 group) {
  struct Task *t;
  struct SmallAirBubble *b;
  struct Sprite *s;
  struct SpriteTransform *tf;

  TIME(0x0804BFF8, 0x0804C014, (s8)gSmallAirBubbleCount > MAX_SMALL_BUBBLE_COUNT ? 0x0804C017u : 0x0804C021u, IW,
       IW);
  if ((s8)gSmallAirBubbleCount > MAX_SMALL_BUBBLE_COUNT) {
    TIME(0x0804C016, 0x0804C018, 0x0804C0D3u);
    TIME(0x0804C0D2, 0x0804C0DE, BACK);
    return NULL;
  }
  gSmallAirBubbleCount++;

  TIME(0x0804C020, 0x0804C036, 0x080403A9u, IW);
  t = PlayerCreateEffect(0, 0, 0, 0, CODE(Task_SmallAirBubble), CODE(TaskDestructor_SmallAirBubble));
  b = TASK_DATA(t);
  s = &b->s;
  tf = &b->transform;

  b->x = x;
  b->y = y;
  b->dx = dx;
  b->dy = -128;
  b->t = 0;
  b->unk12 = 256;
  b->flips = 0;

  TIME(0x0804C038, 0x0804C068, group != 0 ? 0x0804C099u : 0x0804C06Bu, IW, IW, IW, IW, IW, IW, IW, IW);
  if (group == 0) {
    s->graphics.dest = BUBBLE_TILES_SMALL;
    s->graphics.anim = ANIM_BUBBLE_SMALL;
    s->variant = 0;
    TIME(0x0804C06A, 0x0804C078, 0x0804C0BFu, IW, IW, IW);
    TIME(0x0804C0BE, 0x0804C0DE, BACK, IW, IW, IW, IW, IW, IW);
  } else {
    s->graphics.dest = BUBBLE_TILES_GROUP;
    s->graphics.anim = ANIM_BUBBLE_GROUP;
    s->variant = 0;
    b->flips = ((gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F) & 0x30000) >> 16;
    TIME(0x0804C098, 0x0804C0DE, BACK, IW, IW, IW, IW, 0x00196225u, IW, IW, IW, IW, IW, IW, IW, IW);
  }

  s->oamFlags = SPRITE_OAM_ORDER(9);
  tf->rotation = 0;
  tf->scaleX = 0;
  tf->scaleY = 0;
  tf->x = 0;
  tf->y = 0;
  return t;
}

/** The bubbles of a player who has drowned: whose they are. */
struct DrownedBubbles {
  /* 0x00 */ struct StagePlayer *p;
};

// a player's bit for being dead, and how far above their middle the bubbles come from
#define MOVESTATE_DEAD 0x80
#define DROWNED_BUBBLES_UP 0xC00
#define NEXT_RANDOM() (gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F)

/** Task_DrownedBubbles, 0x0804C2B4: while the player is drowned, every fourth frame has one chance in four of one or two
 *  bubbles by their mouth, each somewhere within four pixels. It goes once they live again. */
void Task_DrownedBubbles(void) {
  struct DrownedBubbles *bubbles = TASK_DATA(gCurTask);
  struct StagePlayer *p = bubbles->p;

  if (!(p->moveState & MOVESTATE_DEAD)) {
    TaskDestroy(gCurTask);
    return;
  } else if (!(gUnknown_03005120 & 3)) {
    if ((NEXT_RANDOM() & 0x300) == 0) {
      s32 more = ((u32)NEXT_RANDOM() & 0x100) >> 8;

      do {
        u32 group, y, x = ((u32)NEXT_RANDOM() & 0x7FF00) >> 8;
        x -= 0x400;

        y = ((u32)NEXT_RANDOM() & 0x7FF00) >> 8;
        y -= 0x400;

        group = ((u32)NEXT_RANDOM() & 0x100) >> 8;

        CreateAirBubble(p->x + x, p->y + y - DROWNED_BUBBLES_UP, 0, group);
      } while (more-- != 0);
    }
  }
}

/** PlayerDrown, 0x0804C398: the bubbles of a player who has just drowned, in a task of their own. */
struct Task *PlayerDrown(struct StagePlayer *p) {
  struct Task *t;
  struct DrownedBubbles *bubbles;

  TIME(0x0804C398, 0x0804C3AC, 0x08001589u);
  t = TaskCreate(CODE(Task_DrownedBubbles), sizeof(struct DrownedBubbles), 0x4001, 0, NULL);
  bubbles = TASK_DATA(t);

  bubbles->p = p;
  TIME(0x0804C3AE, 0x0804C3BE, BACK, IW, IW);

  return t;
}

/** One colour of the palette under water: half of it, word by word, and the water's blend for the other half. */
#define WATER_TINT_COLOUR(colour, blend)                                                                 \
  ((((colour) & 0x7BDE7BDE) + (((colour) & 0x739C739C) + (blend) >> 1)) >> 1)

/** StageWaterPaletteUpdate, 0x0804C3D8: the sprites' and backgrounds' colours in the water's blend, into the
 *  water's own palettes, 128 colours each, by their blue, green and red halves averaged with the blend's. */
void StageWaterPaletteUpdate(void) {
  struct StageWater *water = &gStageWater;
  u32 blend = water->unkC & 0x739C739C;
  u32 *waterObj = (u32 *)0x03005C80;
  s32 i;

  // (for the console's time: the water's blend read, then each of the 16 palettes' eight words, a load and a store
  // each, and the loop's test, the last one going on)
  TIME(0x0804C3D8, 0x0804C3FC, 0x0804C3FFu, IW);
  for (i = 0; i < 16; i++) {
    u32 *src = (u32 *)&gObjPalette[i * 16];
    u32 *dst = waterObj + i * 8;

    dst[0] = WATER_TINT_COLOUR(src[0], blend);
    dst[1] = WATER_TINT_COLOUR(src[1], blend);
    dst[2] = WATER_TINT_COLOUR(src[2], blend);
    dst[3] = WATER_TINT_COLOUR(src[3], blend);
    dst[4] = WATER_TINT_COLOUR(src[4], blend);
    dst[5] = WATER_TINT_COLOUR(src[5], blend);
    dst[6] = WATER_TINT_COLOUR(src[6], blend);
    dst[7] = WATER_TINT_COLOUR(src[7], blend);
    TIME(0x0804C3FE, 0x0804C494, i < 15 ? 0x0804C3FFu : 0x0804C497u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
         IW, IW, IW, IW);
  }

  {
    u32 *waterBg = (u32 *)0x03005E80;
    TIME(0x0804C496, 0x0804C4A4, 0x0804C4A7u, IW);
    for (i = 0; i < 16; i++) {
      u32 *src = (u32 *)&gBgPalette[i * 16];
      u32 *dst = waterBg + i * 8;

      dst[0] = WATER_TINT_COLOUR(src[0], blend);
      dst[1] = WATER_TINT_COLOUR(src[1], blend);
      dst[2] = WATER_TINT_COLOUR(src[2], blend);
      dst[3] = WATER_TINT_COLOUR(src[3], blend);
      dst[4] = WATER_TINT_COLOUR(src[4], blend);
      dst[5] = WATER_TINT_COLOUR(src[5], blend);
      dst[6] = WATER_TINT_COLOUR(src[6], blend);
      dst[7] = WATER_TINT_COLOUR(src[7], blend);
      TIME(0x0804C4A6, 0x0804C53C, i < 15 ? 0x0804C4A7u : 0x0804C53Fu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
           IW, IW, IW, IW);
    }
  }
  TIME(0x0804C53E, 0x0804C548, BACK);
}

/** StageWaterPaletteInit, 0x0804C564: the water surface's sprite, turned to face left, with no box. */
void StageWaterPaletteInit(void) {
  struct Sprite s;

  s.graphics.dest = NULL;
  s.graphics.anim = 0x354;
  s.oamFlags = SPRITE_OAM_ORDER(15);
  s.hitboxes[0].index = -1;
  s.x = 0;
  s.y = 0;
  s.graphics.size = 0;
  s.variant = 0;
  s.animCursor = 0;
  s.qAnimDelay = 0;
  s.prevVariant = 0xFF;
  s.animSpeed = SPRITE_ANIM_SPEED_1;
  s.palId = 0;
  s.frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(&s);
}

/** InitWater, 0x0804C5A4: initializes stage water state and spawns the water surface task when height is non-negative. */
void InitWater(s32 height, u32 unkC, u32 flags) {
  struct StageWater *water = &gStageWater;

  water->currentWaterLevel = height;
  water->targetWaterLevel = height;
  water->unk1 = 0xFF;
  water->unk0 = -1;
  water->isActive = flags & 0x100;
  water->unkC = unkC;
  TIME(0x0804C5A4, 0x0804C5CA, height >= 0 ? 0x0804C5CD : 0x0804C613, IW, IW, IW, IW, IW, IW);

  if (height >= 0) {
    struct Sprite *s = &water->s;

    s->graphics.dest = (void *)0x06012660;
    s->graphics.size = 0;
    s->graphics.anim = 0x233;
    s->variant = 0;
    s->prevVariant |= -1;
    s->oamFlags = 0;
    s->qAnimDelay = 0;
    s->animSpeed = 0x10;
    s->palId = 0;
    s->frameFlags = 0;
    TIME(0x0804C5CC, 0x0804C5FE, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(&water->s);

    TIME(0x0804C600, 0x0804C60E, 0x08001589);
    water->t = TaskCreate(CODE(Task_WaterUpdate), 0, 0xFFFE, 0, CODE(TaskDestructor_Water));
    TIME(0x0804C610, 0x0804C618, BACK, IW);
  }
#ifndef MATCHING
  if (height < 0) TIME(0x0804C612, 0x0804C618, BACK);
#endif
}

/** Task_WaterUpdate, 0x0804C634: the water each frame. Its level steps toward its target every other frame,
 *  its line on the screen is worked out, and the end-of-frame callback that keeps that line for the next
 *  frame is asked for. While that line was on the screen last frame, its surface is drawn 17 times 16 pixels
 *  apart on the frames with bit 1 of the clock set, its waves moving left with the camera and a pixel every
 *  4 frames. The VCount interrupt is turned on to the water line, or back to its own handler below it. Above
 *  the screen, the H-blank copy is left off; on it, the background's waves under the water are worked out and
 *  the copy that tiles them is set going, unless the line is at the top, where the VBlank handler starts it. */
void Task_WaterUpdate(void) {
  struct StageWater *water = &gStageWater;
  struct StageCamera *camera = &gStageCamera;

  if (gUnknown_03005120 & 1) {
    TIME(0x0804C634, 0x0804C64C, 0x0804C64Fu, IW);
    if (water->currentWaterLevel != water->targetWaterLevel) {
      if (water->currentWaterLevel < water->targetWaterLevel) {
        water->currentWaterLevel++;
        TIME(0x0804C64E, 0x0804C662, 0x0804C677u, IW, IW, IW);
        TIME(0x0804C676, 0x0804C676, 0x0804C679u, IW);
      } else if (water->currentWaterLevel > water->targetWaterLevel) {
        water->currentWaterLevel--;
        TIME(0x0804C64E, 0x0804C65E, 0x0804C671u, IW, IW, IW);
        TIME(0x0804C670, 0x0804C676, 0x0804C679u, IW);
      } else {
        TIME(0x0804C64E, 0x0804C65E, 0x0804C671u, IW, IW, IW);
        TIME(0x0804C670, 0x0804C672, 0x0804C679u);
      }
    } else {
      TIME(0x0804C64E, 0x0804C65A, 0x0804C679u, IW, IW, IW);
    }
  } else {
    TIME(0x0804C634, 0x0804C64C, 0x0804C679u, IW);
  }

  if (water->currentWaterLevel <= camera->y) {
    water->unk1 = 0;
    TIME(0x0804C678, 0x0804C68A, 0x0804C6A1u, IW, IW, IW, IW);
  } else if (water->currentWaterLevel < camera->y + 160) {
    water->unk1 = water->currentWaterLevel - camera->y;
    TIME(0x0804C678, 0x0804C686, 0x0804C68Du, IW, IW, IW, IW);
    TIME(0x0804C68C, 0x0804C69C, 0x0804C6A1u, IW, IW);
  } else {
    water->unk1 = 255;
    TIME(0x0804C678, 0x0804C686, 0x0804C68Du, IW, IW, IW, IW);
    TIME(0x0804C68C, 0x0804C698, 0x0804C69Fu, IW, IW);
    TIME(0x0804C69E, 0x0804C69E, 0x0804C6A1u);
  }

  gVBlankCallbacks[gNumVBlankCallbacks++] = CODE(WaterVBlankCallback);
  gFlags |= FLAGS_EXECUTE_VBLANK_CALLBACKS;

  if ((u8)(water->unk0 - 1) <= 158) {
    struct Sprite *s = &water->s;
    s32 i;

    s->x = -((((gUnknown_03005120 + 1) >> 2) + camera->x) & 15);
    s->y = water->unk1 + 1;
    s->frameFlags |= 0xC0000;
    TIME(0x0804C6A0, 0x0804C6CA, 0x0804C6CDu, IW, IW, IW, IW, IW, IW, IW);
    TIME(0x0804C6CC, 0x0804C6F6, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);

    if ((gUnknown_03005120 & 2) && (u16)(s->y - 1) <= 238) {
      TIME(0x0804C6F8, 0x0804C70E, 0x0804C711u, IW, IW);
      for (i = 16; i >= 0; i--) {
        TIME(0x0804C710, 0x0804C714, 0x08004159u);
        DisplaySprite(s);
        s->x += 16;
        TIME(0x0804C716, 0x0804C720, i - 1 >= 0 ? 0x0804C711u : 0x0804C723u, IW, IW);
      }
    } else if (!(gUnknown_03005120 & 2)) {
      TIME(0x0804C6F8, 0x0804C700, 0x0804C723u, IW);
    } else {
      TIME(0x0804C6F8, 0x0804C70C, 0x0804C723u, IW, IW);
    }
  } else {
    TIME(0x0804C6A0, 0x0804C6CA, 0x0804C723u, IW, IW, IW, IW, IW, IW, IW);
  }

  if ((u8)(water->unk1 - 1) <= 158) {
    gIntrTable[INTR_INDEX_VCOUNT] = CODE(WaterVCountIntr);
    gUnknown_03002114 = water->unk1 - 1;
    gFlags |= FLAGS_40;
    TIME(0x0804C722, 0x0804C744, 0x0804C777u, IW, IW, IW, IW);
  } else {
    gIntrTable[INTR_INDEX_VCOUNT] = gIntrTableTemplate[INTR_INDEX_VCOUNT];
    gFlags &= ~FLAGS_40;
    TIME(0x0804C722, 0x0804C72E, 0x0804C765u, IW);
    TIME(0x0804C764, 0x0804C774, 0x0804C777u, ROM, IW, IW);
  }

  if ((u8)water->unk1 > 159) {
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    TIME(0x0804C776, 0x0804C78A, 0x0804C839u, IW, IW, IW);
    TIME(0x0804C838, 0x0804C842, BACK);
    return;
  }
  TIME(0x0804C776, 0x0804C77E, 0x0804C799u, IW);

  {
    u32 clock;
    s32 scrollY4;
    s32 scrollY7;

    clock = gUnknown_03005120;
    TIME(0x0804C798, 0x0804C7F4, 0x08006681u, IW, IW, IW, IW, IW, IW, IW);
    sub_8007738(3, 0, 32,
                (4 * clock + ((((scrollY4 = gBgScrollRegs[3][1]) + water->unk1) & 31) << 6)) & 1023, 2, 64,
                (2 * clock + ((((scrollY7 = gBgScrollRegs[3][1]) + water->unk1) & 31) << 5) + 256) & 1023, 10, 32,
                gBgScrollRegs[3][0], gBgScrollRegs[3][1]);
  }

#ifdef MATCHING
  {
    s32 control;
    u32 i;
    vu32 *dmaRegs;
    void *primary;
    u8 size;
    void *dest;
    s32 step;

    i = 32;
    dmaRegs = (vu32 *)0x040000D4;
    primary = gBgOffsetsHBlankPrimary;
    size = gHBlankCopySize;
    dest = (void *)((size << 5) + (u32)primary);
    control = 0x84000000;
    step = size << 5;

    do {
      dmaRegs[0] = (vu32)primary;
      dmaRegs[1] = (vu32)dest;
      dmaRegs[2] = (vu32)control | ((size << 5) / 4);
      dmaRegs[2];
      dest = (u8 *)dest + step;
    } while ((i += 32) <= 159);
  }
#else
  {
    u32 i = 32;
    void *dest = (u8 *)gBgOffsetsHBlankPrimary + (gHBlankCopySize << 5);

    TIME(0x0804C7F6, 0x0804C80C, 0x0804C80Fu, IW, IW);
    do {
      DMA_SET(3, gBgOffsetsHBlankPrimary, dest, 0x84000000 | ((gHBlankCopySize << 5) / 4));
      TIME(0x0804C80E, 0x0804C824, i + 32 <= 159 ? 0x0804C80Fu : 0x0804C827u, DMA3);
      dest = (u8 *)dest + (gHBlankCopySize << 5);
    } while ((i += 32) <= 159);
  }
#endif

  if (water->unk1 != 0) {
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    TIME(0x0804C826, 0x0804C836, 0x0804C839u, IW, IW, IW);
  } else {
    TIME(0x0804C826, 0x0804C82A, 0x0804C839u, IW);
  }
  TIME(0x0804C838, 0x0804C842, BACK);
}

/** TaskDestructor_Water, 0x0804C8DC: the water gone: its flag that turns the VCount interrupt on cleared, the
 *  VCount interrupt back to its own handler, the water's task gone, and the colours under the water cleared. */
void TaskDestructor_Water(struct Task *t) {
  struct StageWater *water = &gStageWater;

  gFlags &= ~FLAGS_40;
  gIntrTable[INTR_INDEX_VCOUNT] = gIntrTableTemplate[INTR_INDEX_VCOUNT];
  water->t = NULL;
  DMA3_FILL32(0, (void *)0x03005C80, 960);
  TIME(0x0804C8DC, 0x0804C90C, BACK, IW, IW, ROM, IW, IW, DMA3);
}

/** WaterVBlankCallback, 0x0804C92C: at the end of the frame, the line the water was drawn with becomes the one the next
 *  frame's tasks see, and while the water is up, its flag that turns it off is cleared. While that line is above
 *  the screen the whole screen is under the water, so the backgrounds' and sprites' colours in the water's blend
 *  go to the palette the console shows, the snow is taken off the display, and both palettes are asked to be
 *  loaded there. */
void WaterVBlankCallback(void) {
  u32 *waterBg = (u32 *)0x03005E80;

  gStageWater.unk0 = gStageWater.unk1;
  gStageWater.isActive &= ~1;
  if (gStageWater.unk1 != 0) {
    TIME(0x0804C92C, 0x0804C940, 0x0804C97B, IW, IW, IW, IW);
    TIME(0x0804C97A, 0x0804C97A, BACK);
    return;
  }
  TIME(0x0804C92C, 0x0804C940, 0x0804C943, IW, IW, IW, IW);

  DMA3_COPY32(waterBg, (void *)BG_PLTT, 0x1D0);
  DMA3_COPY32(waterBg - 128, (void *)OBJ_PLTT, 512);
  REG_WRITE16(REG_DISPCNT, REG_READ16(REG_DISPCNT) & 0xFEFF);
  gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES | FLAGS_UPDATE_SPRITE_PALETTES;
  TIME(0x0804C942, 0x0804C97A, BACK, DMA3, DMA3, 0x04000000, 0x04000000, IW, IW);
}

/** WaterVCountIntr, 0x0804C9A0: at the water line, the colours under the water go to the palette the console
 *  shows, the snow is taken off the display, both palettes are asked to be loaded there, and the H-blank copy
 *  starts from the water's own offsets, repeating. */
void WaterVCountIntr(void) {
  u32 *waterBg;

  DMA_SET(0, (u32 *)0x03005E80, (void *)BG_PLTT, 0x84000074);
  TIME(0x0804C9A0, 0x0804C9B0, 0x0804C9B3u, 0x040000B0, 0x040000B4, 0x040000B8, 0x040000B8);
  waterBg = (u32 *)0x03005E80;
  DMA_SET(0, waterBg - 128, (void *)OBJ_PLTT, 0x84000080);
  TIME(0x0804C9B2, 0x0804C9C0, 0x0804C9C3u, 0x040000B0, 0x040000B4, 0x040000B8, 0x040000B8);
  REG_WRITE16(REG_DISPCNT, REG_READ16(REG_DISPCNT) & 0xFEFF);
  TIME(0x0804C9C2, 0x0804C9CC, 0x0804C9CFu, 0x04000000, 0x04000000);
  gFlags |= FLAGS_UPDATE_BACKGROUND_PALETTES | FLAGS_UPDATE_SPRITE_PALETTES;
  TIME(0x0804C9CE, 0x0804C9D6, 0x0804C9D9u, IW, IW);
  TIME(0x0804C9D8, 0x0804C9EA, 0x0804C9EDu, IW, 0x040000B0, 0x040000B4, IW);
  DMA_SET(0, gBgOffsetsHBlankSecondary, (void *)0x0400001C, 0xA2600000 | (gHBlankCopySize >> 1));
  REG_WRITE16(REG_IF, INTR_FLAG_VCOUNT);
  // back to the BIOS, which called the game's interrupt code
  TIME(0x0804C9EC, 0x0804C9F6, BIOS_BACK, 0x040000B8, 0x040000B8, 0x04000202);
}

/** Task_StageMusicManager, 0x0803C944: arbitrates stage BGM, drowning, invincibility, boss, and extra-life jingles. */
void Task_StageMusicManager(void) {
  const void *header = gStageMPlayTable[0].info->songHeader;

  if (gUnknown_03005040[0] != 0) {
    TIME(0x0803C944, 0x0803C956, 0x0803CB09u, ROM, IW, IW);
    TIME(0x0803CB08, 0x0803CB0C, BACK);
    return;
  }
  if (gStagePlayer.moveState & 0x80) {
    TIME(0x0803C944, 0x0803C954, 0x0803C959u, ROM, IW, IW);
    TIME(0x0803C958, 0x0803C966, 0x0803CB09u, IW);
    TIME(0x0803CB08, 0x0803CB0C, BACK);
    return;
  }
  TIME(0x0803C944, 0x0803C954, 0x0803C959u, ROM, IW, IW);
  TIME(0x0803C958, 0x0803C964, 0x0803C969u, IW);

  if (header == gStageSongTable[27].header) {
    u32 status = gStageMPlayInfo_BGM.u.status;
    if (gStageMPlayInfo_BGM.u.statusLo != 0 && !(status & 0x80000000)) {
      gUnknown_03005040[2] = 0;
      gUnknown_03005040[3] = 0;
      TIME(0x0803C968, 0x0803C98E, 0x0803CB09u, ROM, IW, IW, IW, IW);
      TIME(0x0803CB08, 0x0803CB0C, BACK);
      return;
    }
#ifndef MATCHING
    if (gStageMPlayInfo_BGM.u.statusLo != 0)
      TIME(0x0803C968, 0x0803C988, 0x0803C9A5u, ROM, IW, IW);
    else
      TIME(0x0803C968, 0x0803C97E, 0x0803C9A5u, ROM, IW, IW);
#endif
  }
#ifndef MATCHING
  else {
    TIME(0x0803C968, 0x0803C974, 0x0803C9A5u, ROM);
  }
#endif

  if (gUnknown_03005040[4] != 0) {
    gUnknown_03005040[4] = 0;
    TIME(0x0803C9A4, 0x0803C9AE, 0x0803C9B5u, IW, IW);
    m4aSongNumStart(27);
    TIME(0x0803C9B4, 0x0803C9B4, 0x0803CB09u);
    TIME(0x0803CB08, 0x0803CB0C, BACK);
    return;
  }
  TIME(0x0803C9A4, 0x0803C9A8, 0x0803C9B7u, IW);

  if (header == gStageSongTable[28].header) {
    s32 status = gStageMPlayInfo_BGM.u.status;
    if (gStageMPlayInfo_BGM.u.statusLo != 0 && status >= 0) {
      if (!(gStagePlayer.itemEffect & 2)) {
        TIME(0x0803C9B6, 0x0803C9E0, 0x080978B1u, ROM, IW, IW, IW);
        m4aSongNumStop(28);
        TIME(0x0803C9E2, 0x0803C9E2, 0x0803CB09u);
        TIME(0x0803CB08, 0x0803CB0C, BACK);
        return;
      }
      TIME(0x0803C9B6, 0x0803C9DA, 0x0803C9E9u, ROM, IW, IW, IW);
    }
#ifndef MATCHING
    else if (gStageMPlayInfo_BGM.u.statusLo != 0) {
      TIME(0x0803C9B6, 0x0803C9CC, 0x0803C9E9u, ROM, IW, IW);
    } else {
      TIME(0x0803C9B6, 0x0803C9C8, 0x0803C9E9u, ROM, IW, IW);
    }
#endif
  }
#ifndef MATCHING
  else {
    TIME(0x0803C9B6, 0x0803C9BE, 0x0803C9E9u, ROM);
  }
#endif

  if (header != gStageSongTable[0x133].header && header != gStageSongTable[28].header && (gStagePlayer.itemEffect & 2)) {
    TIME(0x0803C9E8, 0x0803CA0E, gUnknown_03005040[2] == 0 ? 0x0803CA11u : 0x0803CA25u, ROM, ROM, IW, IW);
    if (gUnknown_03005040[2] == 0) {
      gUnknown_03005040[2] = 0;
      TIME(0x0803CA10, 0x0803CA14, 0x0803CADFu, IW);
      TIME(0x0803CADE, 0x0803CAE6, 0x0803CB09u);
      TIME(0x0803CB08, 0x0803CB0C, BACK);
      m4aSongNumStart(28);
      StageMusicResume();
      return;
    }
    goto play28;
  }
#ifndef MATCHING
  else if (header == gStageSongTable[0x133].header) {
    TIME(0x0803C9E8, 0x0803C9F0, 0x0803CA1Du, ROM);
  } else if (header == gStageSongTable[28].header) {
    TIME(0x0803C9E8, 0x0803C9FA, 0x0803CA1Du, ROM, ROM);
  } else {
    TIME(0x0803C9E8, 0x0803CA08, 0x0803CA1Du, ROM, ROM, IW);
  }
#endif

  TIME(0x0803CA1C, 0x0803CA22, gUnknown_03005040[2] != 0 ? 0x0803CA25u : 0x0803CA31u, IW);
  if (gUnknown_03005040[2] != 0) {
  play28:
    gUnknown_03005040[2] = 0;
    TIME(0x0803CA24, 0x0803CA28, 0x0803CA2Fu, IW);
    m4aSongNumStart(28);
    TIME(0x0803CA2E, 0x0803CA2E, 0x0803CB09u);
    TIME(0x0803CB08, 0x0803CB0C, BACK);
    return;
  }

  if (gUnknown_03005040[3] != 0) {
    gUnknown_03005040[3] = 0;
    TIME(0x0803CA30, 0x0803CA38, 0x0803CA3Fu, IW, IW);
    m4aSongNumStart(0x133);
    TIME(0x0803CA3E, 0x0803CA3E, 0x0803CB09u);
    TIME(0x0803CB08, 0x0803CB0C, BACK);
    return;
  }
  TIME(0x0803CA30, 0x0803CA34, 0x0803CA45u, IW);

  if ((gUnknown_03005040[1] & 0xF0) == 0x10) {
    gUnknown_03005040[1] &= 0x0F;
    TIME(0x0803CA44, 0x0803CA5C, 0x0803CA63u, IW, IW, IW, ROM);
    m4aSongNumStart(gUnknown_084A6A08[gUnknown_03005040[1]]);
    gUnknown_03005040[1] |= 0x20;
    TIME(0x0803CA62, 0x0803CA6A, 0x0803CB09u, IW, IW);
    TIME(0x0803CB08, 0x0803CB0C, BACK);
    return;
  }
  TIME(0x0803CA44, 0x0803CA4C, 0x0803CA71u, IW);

  if ((gUnknown_03005040[1] & 0xF0) == 0x30) {
    gUnknown_03005040[1] &= 0x0F;
    TIME(0x0803CA70, 0x0803CA86, 0x080978B1u, IW, IW, ROM);
    m4aSongNumStop(gUnknown_084A6A08[gUnknown_03005040[1]]);
    TIME(0x0803CA88, 0x0803CA96, 0x0803CA9Du, IW, ROM);
    m4aSongNumStart(gUnknown_084A69E4[gCurrentLevel]);
    TIME(0x0803CA9C, 0x0803CA9E, 0x0803CAA1u);
    StageMusicResume();
    if ((u8)(gUnknown_03005040[1] - 4) > 1) {
      gUnknown_03005040[0] = 0xFF;
      TIME(0x0803CAA0, 0x0803CAAF - 1, 0x0803CAB1u, IW, IW);
    } else {
      TIME(0x0803CAA0, 0x0803CAAA, 0x0803CAB1u, IW);
    }
    gUnknown_03005040[1] = 0;
    TIME(0x0803CAB0, 0x0803CAB2, 0x0803CB09u, IW);
    TIME(0x0803CB08, 0x0803CB0C, BACK);
    return;
  }
  TIME(0x0803CA70, 0x0803CA72, 0x0803CAC1u);

  {
    s32 status = gStageMPlayInfo_BGM.u.status;
    if (gStageMPlayInfo_BGM.u.statusLo == 0 || status < 0) {
#ifndef MATCHING
      if (gStageMPlayInfo_BGM.u.statusLo == 0)
        TIME(0x0803CAC0, 0x0803CAC8, 0x0803CACFu, IW, IW);
      else
        TIME(0x0803CAC0, 0x0803CACC, 0x0803CACFu, IW, IW);
#endif
      if ((gUnknown_03005040[1] & 0xF0) == 0x20) {
        TIME(0x0803CACE, 0x0803CADC, 0x0803CADFu, ROM);
        TIME(0x0803CADE, 0x0803CAE6, 0x0803CB09u);
        m4aSongNumStart(gUnknown_084A6A08[gUnknown_03005040[1] & 0x0F]);
        StageMusicResume();
      } else {
        TIME(0x0803CACE, 0x0803CAD0, 0x0803CAF1u);
        TIME(0x0803CAF0, 0x0803CAFE, 0x0803CB01u, IW, ROM);
        m4aSongNumStart(gUnknown_084A69E4[gCurrentLevel]);
        TIME(0x0803CB00, 0x0803CB02, 0x0803CB05u);
        StageMusicResume();
      }
    }
#ifndef MATCHING
    else {
      TIME(0x0803CAC0, 0x0803CACC, 0x0803CB09u, IW, IW);
    }
#endif
  }
  TIME(0x0803CB08, 0x0803CB0C, BACK);
}

#ifdef MATCHING
struct StageSioBits {
  u32 baudRate : 2;
  u32 si : 1;
  u32 sd : 1;
  u32 id : 2;
  u32 error : 1;
  u32 enable : 1;
  u32 unused : 6;
  u32 intrEnable : 1;
};
#define STAGE_SIO_ID (((volatile struct StageSioBits *)0x04000128)->id)
#else
#define STAGE_SIO_ID ((u32)((REG_READ16(REG_SIOCNT) >> 4) & 3))
#endif

/** Task_GameStageMain, 0x0803D25C: the stage's own task each frame: the pause menu, the clocks, the multiplayer random
 *  numbers and spectator camera, and the end of the time. */
void Task_GameStageMain(void) {
  u16 sioId = STAGE_SIO_ID;
  u32 timeStep;
#ifndef MATCHING
  u32 roundAt = 0x0803D25C, round = 0;
#endif

  if (gGameMode <= 1) {
    TIME(0x0803D25C, 0x0803D26E, 0x0803D271u, 0x04000128u, IW);
    if (!(gStageFlags & 0x20) && (gPressedKeys & 8) && !(gStageFlags & 0x40)) {
      TIME(0x0803D270, 0x0803D28E, 0x0803D291u, IW, IW);
      CreatePauseMenu();
    }
#ifndef MATCHING
    else if (gStageFlags & 0x20) {
      TIME(0x0803D270, 0x0803D27A, 0x0803D295u, IW);
    } else if (!(gPressedKeys & 8)) {
      TIME(0x0803D270, 0x0803D286, 0x0803D295u, IW, IW);
    } else {
      TIME(0x0803D270, 0x0803D28E, 0x0803D295u, IW, IW);
    }
#endif
    gUnknown_03005120++;
    timeStep = 1;
    TIME(0x0803D294, 0x0803D2A0, 0x0803D401u, IW, IW);
  } else {
    u32 frames = gFrameCount - gUnknown_03005038;
    timeStep = frames - gUnknown_03005120;
    gUnknown_03005120 = frames;
#ifndef MATCHING
    {
      u32 before = frames - timeStep, buttons = gInput & 0x300;
      s32 left = (s32)(gUnknown_03005034 - timeStep), seen = sioId;

      if (gStageCamera.unk26 & 4) {
        if (buttons == 0x300) seen = sioId != 3 ? 3 : 2;
        else if (buttons == 0x200) seen = sioId == 0 ? 1 : 0;
        else if (buttons == 0x100) seen = sioId < 2 ? 2 : 1;
      }
      round = TIME_IF(ROUND_MAIN_MULTI, TRUE) | TIME_IF(ROUND_MAIN_HUNT, gGameMode > 3)
          | TIME_IF(ROUND_MAIN_TURN9, (frames & ~0x1FF) != (before & ~0x1FF))
          | TIME_IF(ROUND_MAIN_TURN12, (frames & ~0xFFF) != (before & ~0xFFF))
          | TIME_IF(ROUND_MAIN_TURN6, (frames & ~0x3F) != (before & ~0x3F))
          | TIME_IF(ROUND_MAIN_WATCHING, gStageCamera.unk26 & 4) | TIME_IF(ROUND_MAIN_BOTH, buttons == 0x300)
          | TIME_IF(ROUND_MAIN_IS_FOURTH, sioId == 3) | TIME_IF(ROUND_MAIN_LEFT, buttons & 0x200)
          | TIME_IF(ROUND_MAIN_IS_FIRST, sioId == 0) | TIME_IF(ROUND_MAIN_RIGHT, buttons & 0x100)
          | TIME_IF(ROUND_MAIN_IS_LATE, sioId > 1) | TIME_IF(ROUND_MAIN_LINKED, (gMultiplayerConnections >> seen) & 1)
          | TIME_IF(ROUND_MAIN_WAITING, gUnknown_03004FE0 != 0) | TIME_IF(ROUND_MAIN_OVER, gStageFlags & 1)
          | TIME_IF(ROUND_MAIN_COUNTDOWN, gStageFlags & 4) | TIME_IF(ROUND_MAIN_TIME_UP, left <= 0)
          | TIME_IF(ROUND_MAIN_TEN_MINUTES, gUnknown_03005034 + timeStep > 0x8CA0);
      TIME_WALK(roundMainRuns, roundAt, round, 0x196225);
    }
#endif

    if (gGameMode > 3) {
      if ((frames & ~0x1FF) != ((frames - timeStep) & ~0x1FF)) {
        u32 mask, rand;
        gUnknown_03005010 = gUnknown_03005010 * 0x196225 + 0x3C6EF35F;
        if ((frames & ~0xFFF) != ((frames - timeStep) & ~0xFFF)) {
          u32 value = (gUnknown_03005074 >> 4) + 1;
          gUnknown_03005074 = (gUnknown_03005074 & 0xF) | (value * 16);
        }
        rand = gUnknown_03005010;
        mask = 7;
        gUnknown_03005074 = (gUnknown_03005074 & 0xF8) | (rand & mask);
      }
    } else if ((frames & ~0x3F) != ((frames - timeStep) & ~0x3F)) {
      gUnknown_03005010 = gUnknown_03005010 * 0x196225 + 0x3C6EF35F;
    }

    if (gStageCamera.unk26 & 4) {
      if ((gInput & 0x300) == 0x300) {
        if (sioId != 3) {
          gStageCamera.unk3A = 3;
        } else {
          gStageCamera.unk3A = 2;
        }
      } else if (gInput & 0x200) {
        if (sioId == 0) {
          gStageCamera.unk3A = 1;
        } else {
          gStageCamera.unk3A = 0;
        }
      } else if (gInput & 0x100) {
        if (sioId < 2) {
          gStageCamera.unk3A = 2;
        } else {
          gStageCamera.unk3A = 1;
        }
      } else {
        gStageCamera.unk3A = sioId;
      }
    } else {
      gStageCamera.unk3A = sioId;
    }

    if (!((gMultiplayerConnections >> gStageCamera.unk3A) & 1)) {
      gStageCamera.unk3A = sioId;
    }

    if (gUnknown_03004FE0 != 0) {
      gUnknown_03004FE0--;
    }
  }

  gUnknown_0300502C = gStageFlags;

  if (gStageFlags & 1) {
#ifndef MATCHING
    if (gGameMode <= 1) {
      TIME(0x0803D400, 0x0803D412, 0x0803D553u, IW, IW);
      TIME(0x0803D552, 0x0803D558, BACK);
    }
#endif
    return;
  }
#ifndef MATCHING
  if (gGameMode <= 1) {
    TIME(0x0803D400, 0x0803D410, 0x0803D415u, IW, IW);
  }
#endif

  gUnknown_03004FE4 += timeStep;

  if (gStageFlags & 4) {
    gUnknown_03005034 -= timeStep;
    if ((s32)gUnknown_03005034 > 0) {
#ifndef MATCHING
      if (gGameMode <= 1) {
        TIME(0x0803D414, 0x0803D436, 0x0803D553u, IW, IW, IW, IW);
        TIME(0x0803D552, 0x0803D558, BACK);
      }
#endif
      return;
    }
#ifndef MATCHING
    if (gGameMode <= 1) {
      TIME(0x0803D414, 0x0803D434, 0x0803D439u, IW, IW, IW, IW);
    }
#endif

    if (gGameMode <= 1) {
      gStageFlags |= 1;
      // the save's byte at 0x1A, which turns the time limit off
      if (gLoadedSaveGame.language) return;

      gStagePlayer.itemEffect = 0;
      if (gStagePlayer.moveState & 0x40) {
        gStagePlayer.speedAirY = -0x2A0;
      } else {
        gStagePlayer.speedAirY = -0x4E0;
      }
      // when time runs out in the Egg Rocket, the screen shakes as well
      if (gCurrentLevel == 10) {
        CreateScreenShake(0x800, 8, 16, -1, 0xD0);
      }
      gStagePlayer.moveState |= 0x80;
      m4aSongNumStart(166);
    } else {
      gStageFlags |= 1;
      CreateMultiplayerFinishHandler();
      TIME_WALK(roundMainRuns, roundAt, round);
    }
  } else {
    gUnknown_03005034 += timeStep;
    if (gUnknown_03005034 <= 0x8CA0) {
#ifndef MATCHING
      if (gGameMode <= 1) {
        TIME(0x0803D414, 0x0803D426, 0x0803D4D9u, IW, IW);
        TIME(0x0803D4D8, 0x0803D4E4, 0x0803D553u, IW, IW);
        TIME(0x0803D552, 0x0803D558, BACK);
      }
#endif
      return;
    }

    if (gGameMode <= 1) {
      gStageFlags |= 1;
      if (gLoadedSaveGame.language && (gGameMode == 0 || gGameMode > 1)) return;

      gStagePlayer.itemEffect = 0;
      if (gStagePlayer.moveState & 0x40) {
        gStagePlayer.speedAirY = -0x2A0;
      } else {
        gStagePlayer.speedAirY = -0x4E0;
      }
      gStagePlayer.moveState |= 0x80;
      m4aSongNumStart(166);
    } else {
      gStageFlags |= 1;
      CreateMultiplayerFinishHandler();
      TIME_WALK(roundMainRuns, roundAt, round);
    }
  }
}

// the modes that keep the difficulty they were started with, and the demo's flag
#define GAME_MODE_TIME_ATTACK 1
#define GAME_MODE_RACE 2
#define GAME_MODE_MULTI_PLAYER 3
#define STAGE_FLAG_DEMO_RUNNING 0x40

void m4aMPlayAllStop(void);

/** TaskDestructor_GameStage, 0x0803DC50: the stage's own task gone: after Time Attack, a race, a multiplayer game or
 *  a demo, the save's difficulty goes back to the one the game was set to, none is kept, and the music stops. */
void TaskDestructor_GameStage(struct Task *t) {
  TIME(0x0803DC50, 0x0803DC5E, (u8)(gGameMode - 1) <= 2 ? 0x0803DC6D : 0x0803DC61, IW);
  if ((u8)(gGameMode - 1) > 2) {
    TIME(0x0803DC60, 0x0803DC6A, (gStageFlags & STAGE_FLAG_DEMO_RUNNING) ? 0x0803DC6D : 0x0803DC75, IW);
  }
  if ((gGameMode == GAME_MODE_TIME_ATTACK || gGameMode == GAME_MODE_RACE || gGameMode == GAME_MODE_MULTI_PLAYER)
      || (gStageFlags & STAGE_FLAG_DEMO_RUNNING)) {
    gLoadedSaveGame.difficultyLevel = gUnknown_03005080;
    TIME(0x0803DC6C, 0x0803DC72, 0x0803DC75, IW, IW);
  }
  gGameStageTask = NULL;
  TIME(0x0803DC74, 0x0803DC7C, 0x08097919, IW);
  m4aMPlayAllStop();
  TIME(0x0803DC7E, 0x0803DC80, BACK);
}

/** StageInit, 0x0803CF68: creates stage tasks, initializes players, camera, entities, rings, water, and multiplayer slots. */
void StageInit(void) {
  struct Task *uiTask;
  u8 i;
#ifndef MATCHING
  // (for the console's time: whether the spotlights were made, which the original tests in a run of its own)
  bool32 spotlights = FALSE;
#endif

  TIME(0x0803CF68, 0x0803CF7C, 0x08001589);
  gGameStageTask = TaskCreate(CODE(Task_GameStageMain), 0, 0xFF00, 0, CODE(TaskDestructor_GameStage));
  gUnknown_03004FFC = 0;
  gStageFlags |= 0x21;
  gStageFlags &= ~0x80;
  TIME(0x0803CF7E, 0x0803CF98, 0x0804012D, IW, IW, IW, IW);

  StageInitCounters();
  TIME(0x0803CF9A, 0x0803CF9C, 0x0803CB19);
  sub_803CB18();

#ifndef MATCHING
  if (gGameMode == 6) TIME(0x0803CF9E, 0x0803CFA4, 0x0803CFAD, IW);
#endif
  if (gGameMode != 6) {
    TIME(0x0803CF9E, 0x0803CFA8, 0x080550C5, IW);
    uiTask = CreateStageUI();
  }

  gUnknown_03004FE0 = 0;
#ifndef MATCHING
  if (gGameMode != 6) TIME(0x0803CFAA, 0x0803CFB4, 0x0803CFBB, IW, IW);
  else TIME(0x0803CFAC, 0x0803CFB8, 0x0801B545, IW, IW);
#endif
  if (gGameMode == 6) {
    CreateChaoHuntHUD();
  }

  TIME(0x0803CFBA, 0x0803CFBE, gGameMode > 1 ? 0x0803CFC1 : 0x0803CFFD, IW);
  if (gGameMode > 1) {
    TIME(0x0803CFC0, 0x0803CFD0, 0x0803D013, IW, IW);
    TIME(0x0803D012, 0x0803D016, 0x08041FF9);
    InitPlayerSprite(gSelectedCharacter, gCurrentLevel, &gStagePlayer);
    TIME(0x0803D018, 0x0803D018, 0x0803D053);
  } else if (gCurrentLevel == 13) {
    TIME(0x0803CFFC, 0x0803D004, 0x0803D007, IW);
    TIME(0x0803D006, 0x0803D016, 0x08041FF9, IW, IW);
    InitPlayerSprite(gSelectedCharacter, gCurrentLevel, &gStagePlayer);
    TIME(0x0803D018, 0x0803D018, 0x0803D053);
  } else {
    TIME(0x0803CFFC, 0x0803D004, 0x0803D029, IW);
    TIME(0x0803D028, 0x0803D038, 0x08041FF9, IW, IW);
    InitPlayerSprite(gSelectedCharacter, gCurrentLevel, &gStagePlayer);
    TIME(0x0803D03A, 0x0803D044, (s8)gUnknown_03005088 == 2 ? 0x0803D047 : 0x0803D053, IW);
    if ((s8)gUnknown_03005088 == 2) {
      TIME(0x0803D046, 0x0803D050, 0x08041FF9, IW);
      InitPlayerSprite(1, gCurrentLevel, &gStagePartner);
    }
  }

  if (gGameMode != 6) {
    TIME(0x0803D052, 0x0803D064, 0x0803E0B1, IW, IW);
    InitCamera(gCurrentLevel);
    TIME(0x0803D066, 0x0803D066, 0x0803D087);
  } else {
    TIME(0x0803D052, 0x0803D058, 0x0803D081, IW);
    TIME(0x0803D080, 0x0803D084, 0x0803E0B1);
    InitCamera(0);
  }

  gStageFlags &= ~2;
  gStageFlags &= ~4;
  TIME(0x0803D086, 0x0803D09A, gGameMode > 3 ? 0x0803D09D : 0x0803D0A5, IW, IW, IW);
  if (gGameMode > 3) {
    gStageFlags |= 4;
    TIME(0x0803D09C, 0x0803D0A6, 0x08007D31, IW);
  }
#ifndef MATCHING
  if (gGameMode <= 3) TIME(0x0803D0A4, 0x0803D0A6, 0x08007D31);
#endif

  CreateStageRingsManager();
  TIME(0x0803D0A8, 0x0803D0AA, 0x08008785);
  CreateEntitiesManager();

  TIME(0x0803D0AC, (gCurrentLevel >> 1) != 3 ? 0x0803D0C2 : 0x0803D0B6,
       (gCurrentLevel >> 1) != 3 ? 0x0804C5A5 : 0x0803D0C5, IW);
  if ((gCurrentLevel >> 1) != 3) {
    InitWater(-1, 0, 0);
  }

  if (gGameMode != 6) {
    // the act's own start, called through the veneer
    TIME(0x0803D0C4, 0x0803D0D8, 0x08099845, IW, IW, ROM);
    TIME(0x08099844, 0x08099844, (u32)gUnknown_084A6A18[gCurrentLevel]);
    CALL(gUnknown_084A6A18[gCurrentLevel])();
    TIME(0x0803D0DA, gCurrentLevel == 2 ? 0x0803D0E4 : 0x0803D0E0, gCurrentLevel == 2 ? 0x080177B5 : 0x0803D119, IW);
    if (gCurrentLevel == 2 && CreateSpotlightsManager() != 0) {
      ((u8 *)TASK_DATA(uiTask))[0x27] = 1;
      TIME(0x0803D0E6, 0x0803D0F4, 0x0803D119, IW, IW);
#ifndef MATCHING
      spotlights = TRUE;
#endif
    }
#ifndef MATCHING
    if (gCurrentLevel == 2 && !spotlights) TIME(0x0803D0E6, 0x0803D0E8, 0x0803D119);
#endif
  } else {
    TIME(0x0803D0C4, 0x0803D0C8, 0x0803D115, IW);
    TIME(0x0803D114, 0x0803D116, 0x0803E061);
    StageInitCollectRings();
  }

  gUnknown_03001204 = 0;
  gUnknown_030010B0 = 0x100;
  gUnknown_03004C34 = 0x100;
  gUnknown_0300232C = 120;
  gUnknown_030045F4 = 80;
  gUnknown_0300120C = 120;
  gUnknown_030020C0 = 80;
  gUnknown_03004C38 = 0x80;
  TIME(0x0803D118, gGameMode > 1 ? 0x0803D150 : 0x0803D14C, gGameMode > 1 ? 0x08018231 : 0x0803D239, IW, IW, IW,
       IW, IW, IW, IW, IW, IW);

  if (gGameMode > 1) {
    CreateMultiplayerReceiveEventMgr();
    TIME(0x0803D152, 0x0803D154, 0x080181AD);
    CreateMultiplayerSendEventMgr();
    gUnknown_03005074 = 0;

    for (i = 0; i < 4; i++) {
      gUnknown_03004FE8[i] = 0;
#ifndef MATCHING
      if (i == 0) {
        TIME(0x0803D156, 0x0803D170, ((gMultiplayerConnections >> i) & 1) ? 0x0803D173 : 0x0803D18B, IW, IW, IW);
      } else {
        TIME(0x0803D15C, 0x0803D170, ((gMultiplayerConnections >> i) & 1) ? 0x0803D173 : 0x0803D18B, IW, IW);
      }
#endif
      if ((gMultiplayerConnections >> i) & 1) {
        TIME(0x0803D172, 0x0803D176, 0x080130A5);
        CreateMultiplayerPlayer(i);
        if (i != ((REG_READ32(REG_SIOCNT) << 26) >> 30)) {
          TIME(0x0803D178, 0x0803D188, 0x080157C5, 0x04000128u);
          CreateOpponentPositionIndicator(i);
        }
#ifndef MATCHING
        else TIME(0x0803D178, 0x0803D182, 0x0803D18B, 0x04000128u);
#endif
      }
      gMultiplayerRanks[i] = 0xFF;
      TIME(0x0803D18A, 0x0803D198, gGameMode == 6 ? 0x0803D19B : 0x0803D1A1, IW, IW);
      if (gGameMode == 6) {
        gMultiplayerCharacters[i] = i;
        TIME(0x0803D19A, 0x0803D19E, 0x0803D1A1, IW);
      }
      TIME(0x0803D1A0, 0x0803D1A8, i < 3 ? 0x0803D15D : 0x0803D1AB);
    }

    TIME(0x0803D1AA, (u8)(gGameMode - 4) <= 1 ? 0x0803D1BA : 0x0803D1B4,
         (u8)(gGameMode - 4) <= 1 ? 0x0803D201 : 0x0803D219, IW);
    if ((u8)(gGameMode - 4) <= 1) {
      u32 idx = 0;
      u32 *slot = gUnknown_03004FF0;
      while (idx <= 2) {
        TIME(idx == 0 ? 0x0803D200 : 0x0803D1FC, 0x0803D20C, 0x08028005, IW);
        *slot = (u32)CreateMultiplayerChao(*(u8 *)slot, (u8)idx);
        TIME(0x0803D20E, 0x0803D216, gGameMode != 4 ? 0x0803D1FD : 0x0803D219, IW, IW);
        if (gGameMode == 4) break;
        slot++;
        idx++;
      }
#ifndef MATCHING
      // after the third item, the count's own test ends the loop
      if (idx > 2) TIME(0x0803D1FC, 0x0803D202, 0x0803D219);
#endif
    }

    if (gGameMode != 6) {
      gStagePlayer.itemEffect |= 0x80;
      TIME(0x0803D218, 0x0803D22C, 0x0803D251, IW, IW, IW);
    }
#ifndef MATCHING
    if (gGameMode == 6) TIME(0x0803D218, 0x0803D21E, 0x0803D251, IW);
#endif
  } else {
    for (i = 0; i < 4; i++) {
      gMultiplayerRanks[i] |= 0xFF;
      TIME(i == 0 ? 0x0803D238 : 0x0803D23E, 0x0803D24E, i < 3 ? 0x0803D23F : 0x0803D251, IW, IW);
    }
  }
  TIME(0x0803D250, 0x0803D256, BACK);
}

/** PlayerDoubleTapDirection, 0x0804D02C: whether left or right, pressed now, was also pressed more than four frames
 *  back within the last `frames`, with no other direction held between: -1 for left, 1 for right, else 0. */
s32 PlayerDoubleTapDirection(s32 frames) {
  u16 *pressed = gUnknown_03006170;
  u16 *held = gUnknown_030060F0;
  u16 now = pressed[0] & 0x30;
  s32 i;

  TIME(0x0804D02C, 0x0804D03E, now != 0x20 ? 0x0804D08Bu : 0x0804D041u, IW);
  if (now == 0x20) {
    TIME(0x0804D040, 0x0804D044, frames <= 0 ? 0x0804D0C3u : 0x0804D047u);
    for (i = 0; i < frames; i++) {
      TIME(i == 0 ? 0x0804D046 : 0x0804D04E, 0x0804D056, (held[i] & 0xD0) ? 0x0804D0C3u : 0x0804D059u, IW);
      if (held[i] & 0xD0) break;
      TIME(0x0804D058, 0x0804D064, i <= 3 ? 0x0804D06Bu : 0x0804D067u, IW);
#ifndef MATCHING
      if (i > 3) TIME(0x0804D066, 0x0804D068, (u16)(pressed[i + 1] & 0x20) != 0 ? 0x0804D081u : 0x0804D06Bu);
#endif
      if (i > 3 && (u16)(pressed[i + 1] & 0x20) != 0) {
        TIME(0x0804D080, 0x0804D084, 0x0804D0C5u);
        TIME(0x0804D0C4, 0x0804D0C8, BACK);
        return -1;
      }
      TIME(0x0804D06A, 0x0804D072, i + 1 < frames ? 0x0804D04Fu : 0x0804D075u);
#ifndef MATCHING
      if (i + 1 >= frames) TIME(0x0804D074, 0x0804D074, 0x0804D0C3u);
#endif
    }
  } else if (now == 0x10) {
    TIME(0x0804D08A, 0x0804D08C, 0x0804D08Fu);
    TIME(0x0804D08E, 0x0804D092, frames <= 0 ? 0x0804D0C3u : 0x0804D095u);
    for (i = 0; i < frames; i++) {
      TIME(i == 0 ? 0x0804D094 : 0x0804D09C, 0x0804D0A4, (held[i] & 0xE0) ? 0x0804D0C3u : 0x0804D0A7u, IW);
      if (held[i] & 0xE0) break;
      TIME(0x0804D0A6, 0x0804D0B2, i <= 3 ? 0x0804D0B9u : 0x0804D0B5u, IW);
#ifndef MATCHING
      if (i > 3) TIME(0x0804D0B4, 0x0804D0B6, (u16)(pressed[i + 1] & 0x10) != 0 ? 0x0804D087u : 0x0804D0B9u);
#endif
      if (i > 3 && (u16)(pressed[i + 1] & 0x10) != 0) {
        TIME(0x0804D086, 0x0804D088, 0x0804D0C5u);
        TIME(0x0804D0C4, 0x0804D0C8, BACK);
        return 1;
      }
      TIME(0x0804D0B8, 0x0804D0C0, i + 1 < frames ? 0x0804D09Du : 0x0804D0C3u);
    }
  }
#ifndef MATCHING
  else {
    TIME(0x0804D08A, 0x0804D08C, 0x0804D0C3u);
  }
#endif
  TIME(0x0804D0C2, 0x0804D0C8, BACK);
  return 0;
}
