// The rings the magnetic shield pulls in: each leaves its place and flies to the player, faster and faster, in C.
// Sources: SAT-R/sa1 at fdd8956, src/game/sa1_sa2_shared/magnetic_ring.c.
#include "stage_init.h"
#include "extra_hooks.h"
#include "magnetic_ring.h"

int Div(int num, int denom);
s16 sa2__sub_8004418(s16 x, s16 y);
extern const s16 gSineTable[1280];
void CreateCollectRingEffect(s16 x, s16 y);

// the player's own sprite, with the hitbox a ring is caught by
extern struct PlayerSpriteInfo gUnknown_03005BE0;

/** A ring on its way: its sprite, placed in the level between frames, and its speed. */
struct MagneticRing {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s16 speed;
};

// the ring's animation, its tiles, which every ring shares, and how much faster it goes each frame
#define ANIM_RING 707
#define RING_TILES ((void *)0x06011D00)
#define RING_SPEEDS_UP 0x40

// the player's hitbox at x, y touching a ring at ringX, ringY, the ring 16 pixels wide and 16 tall from its foot
#define HITBOX_TOUCHES_RING(x, y, ringX, ringY, box)                                                                  \
  ((((ringX) - 8 <= (x) + (box).left && (ringX) + 8 >= (x) + (box).left)                                           \
    || ((ringX) - 8 >= (x) + (box).left && (x) + (box).left + ((box).right - (box).left) >= (ringX) - 8))        \
   && ((((ringY) - 16 <= (y) + (box).top && (ringY) >= (y) + (box).top)                                            \
        || ((ringY) - 16 >= (y) + (box).top && (y) + (box).top + ((box).bottom - (box).top) >= (ringY) - 16))))

/** CreateMagneticRing, 0x08024B00: the task of a ring the magnetic shield pulls in, from its place in the level. */
void CreateMagneticRing(s16 x, s16 y) {
  struct Task *t = TaskCreate(CODE(Task_MagneticRing), sizeof(struct MagneticRing), 0x2000, 0, NULL);
  struct MagneticRing *ring = TASK_DATA(t);
  struct Sprite *s;

  ring->speed = 0;

  s = &ring->s;
  s->x = x;
  s->y = y;
  s->graphics.dest = RING_TILES;
  s->oamFlags = 0x3C0;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_RING;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = 16;
  s->palId = 0;
  s->frameFlags = 0xC2000;
}

/** Task_MagneticRing, 0x08024B98: a frame of a ring pulled in: it goes straight at the player, a little faster each
 *  frame, and is collected, with a life at each hundred in the story, once it touches them. */
void Task_MagneticRing(void) {
  struct MagneticRing *ring = TASK_DATA(gCurTask);
  struct StagePlayer *p = &gStagePlayer;
  s32 toPlayerX = (p->x >> 8) - (u16)ring->s.x;
  s32 toPlayerY = (p->y >> 8) - (u16)ring->s.y;
  s16 angle = sa2__sub_8004418(toPlayerY, toPlayerX);
  s16 ringX, ringY;

  ring->speed += RING_SPEEDS_UP;

  ring->s.x += (ring->speed * gSineTable[angle + 256]) >> 22;
  ring->s.y += (ring->speed * gSineTable[angle]) >> 22;

  ringY = ring->s.y;
  ringX = ring->s.x;

  if (HITBOX_TOUCHES_RING(gStagePlayer.x >> 8, gStagePlayer.y >> 8, ringX, ringY,
                          gUnknown_03005BE0.s.hitboxes[0])) {
    if (!(gStagePlayer.moveState & 0x80)) {
#ifndef MATCHING
      // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js addRings)
      u8 livesBefore = gUnknown_03005024;
#endif
      {
        u16 before = gUnknown_03004FEC;
        gUnknown_03004FEC = before + 1;
        // a hundred rings is a life, but on the Moon
        if (gCurrentLevel != 13) {
          if (Div(gUnknown_03004FEC, 100) != Div(before, 100) && gGameMode == 0) {
            gUnknown_03005024++;
            // the music manager plays the extra life's tune
            gUnknown_03005040[3] = 16;
          }
        }
        if (gGameMode == 6 && gUnknown_03004FEC > 255) {
          gUnknown_03004FEC = 255;
        }
      }
#ifndef MATCHING
      if (sa_fixes_on() && livesBefore == 255 && gUnknown_03005024 == 0) {
        gUnknown_03005024 = 255;
      }
#endif
      CreateCollectRingEffect(ringX, ringY);
    }
    TaskDestroy(gCurTask);
    return;
  }

  ring->s.x -= gStageCamera.x;
  ring->s.y -= gStageCamera.y;
  UpdateSpriteAnimation(&ring->s);
  DisplaySprite(&ring->s);
  ring->s.x = ringX;
  ring->s.y = ringY;
}
