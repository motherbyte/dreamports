// The rings that burst out of the last boss's capsule.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"

#define SCATTERED_RINGS 48
#define MAX_RINGS 48
#define MAX_RINGS_MULTIPLAYER 32
#define RING_FRAMES 256
#define STAGE_FLAG_GRAVITY_INVERTED 0x80

/** One of the scattered rings: where it is and how fast it goes, in 1/256 pixels, how long it has left, and its layer. */
struct ScatterRing {
  /* 0x00 */ s32 x;
  /* 0x04 */ s32 y;
  /* 0x08 */ s16 velX;
  /* 0x0A */ s16 velY;
  /* 0x0C */ u16 timer;
  /* 0x0E */ s16 layer;
};

/** The scattered rings' task, as far as its rings. */
struct RingsScatterTask {
  /* 0x000 */ struct Sprite s;
  /* 0x030 */ struct ScatterRing rings[SCATTERED_RINGS];
};

extern struct Task *gRingsScatterTask;
extern const s16 gSineTable[1280];

// the original's next 32-bit random number
#define RANDOM() ((u32)(gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F))

/** CreateSuperExplosion, 0x08040BE8: sends rings out from a place, each its own way and speed by chance. */
void CreateSuperExplosion(s32 x, s32 y, s32 rings) {
  struct RingsScatterTask *rs = TASK_DATA(gRingsScatterTask);
  struct ScatterRing *ring = &rs->rings[0];
  struct StagePlayer *p = &gStagePlayer;
  s32 i;
  s32 made;
  s32 slower, angle;
  s32 velX = 0, velY = 0;

  if (rings == 0) return;
  if (rings > MAX_RINGS) rings = MAX_RINGS;
  if (gGameMode > 1 && rings > MAX_RINGS_MULTIPLAYER) rings = MAX_RINGS_MULTIPLAYER;

  angle = ((RANDOM() & 0xFF000) >> 12) | 0x10;

  for (i = 0, made = 0; i < SCATTERED_RINGS; ring++, i++) {
    if (ring->timer == 0) {
      ring->timer = RING_FRAMES;
      ring->layer = p->unk27;
      ring->x = x << 8;
      ring->y = y << 8;

      slower = ((RANDOM() & 0x1000) >> 12) + 5;
      {
        s32 turn = (angle & 0xFF) * 4;
        velX = gSineTable[turn];
        velX >>= slower;
        velY = gSineTable[turn + 256];
        velY >>= slower;
      }
      velX -= velX >> 2;
      velY -= velY >> 2;

      if (gStageFlags & STAGE_FLAG_GRAVITY_INVERTED) velY = -velY;
      ring->velX = velX;
      ring->velY = velY;

      {
        u32 random = RANDOM();
        angle += ((random & 0x3F000) >> 12) + 16;
      }
      velX = -velX;

      if (++made >= rings) return;
    }
  }
}
