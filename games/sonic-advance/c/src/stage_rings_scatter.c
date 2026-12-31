// The rings a hit scatters, in normal gravity: their flight, their bounces, catching them again and drawing them, in C.
#include "stage_init.h"
#include "time.h"
#include "extra_hooks.h"
#include "time_stage_rings_scatter.h"
#ifndef MATCHING
#include "stack.h"
#endif
#include "wide.h"

int Div(int num, int denom);
int Mod(int num, int denom);
extern const s16 gSineTable[1280];
struct OamData *OamMalloc(u8 order);
extern struct OamData *iwram_end;
void CreateCollectRingEffect(s16 x, s16 y);
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer);
s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32));

/** A hitbox's four sides, from the sprite's place, as its `left` begins them. */
struct HitboxSides {
  s8 left, top, right, bottom;
};

/** One of the scattered rings: where it is and how fast it goes, in 1/256 pixels, how long it has left, and its layer. */
struct ScatterRing {
  /* 0x00 */ s32 x;
  /* 0x04 */ s32 y;
  /* 0x08 */ s16 velX;
  /* 0x0A */ s16 velY;
  /* 0x0C */ u16 timer;
  /* 0x0E */ s16 layer;
};

/** The scattered rings' task: the ring sprite they share, the rings, how fast they fall, from when they can be caught
 *  again, and whether they bounce off the ceiling too. */
struct RingsScatterTask {
  /* 0x000 */ struct Sprite s;
  /* 0x030 */ struct ScatterRing rings[48];
  /* 0x330 */ s32 gravity;
  /* 0x334 */ u16 catchable;
  /* 0x336 */ u16 flags;
};

// a hitbox at x, y touching a ring at ringX, ringY, the ring 16 pixels wide and 16 tall from its foot
#define HITBOX_TOUCHES_RING(x, y, ringX, ringY, box)                                                                  \
  ((((ringX) - 8 <= (x) + (box)->left && (ringX) + 8 >= (x) + (box)->left)                                           \
    || ((ringX) - 8 >= (x) + (box)->left && (x) + (box)->left + ((box)->right - (box)->left) >= (ringX) - 8))        \
   && ((((ringY) - 16 <= (y) + (box)->top && (ringY) >= (y) + (box)->top)                                            \
        || ((ringY) - 16 >= (y) + (box)->top && (y) + (box)->top + ((box)->bottom - (box)->top) >= (ringY) - 16))))

/** A ring caught: one more ring, and in the story a life at each hundred, with its jingle. */
#define COLLECT_ONE_RING()                                                                                            \
  {                                                                                                                  \
    u16 before = gUnknown_03004FEC;                                                                                  \
    gUnknown_03004FEC = before + 1;                                                                                  \
    if (gCurrentLevel != 13) {                                                                                       \
      if (Div(gUnknown_03004FEC, 100) != Div(before, 100) && gGameMode == 0) {                                       \
        gUnknown_03005024++;                                                                                         \
        gUnknown_03005040[3] = 16;                                                                                   \
      }                                                                                                              \
    }                                                                                                                \
    if (gGameMode == 6 && gUnknown_03004FEC > 255) {                                                                 \
      gUnknown_03004FEC = 255;                                                                                       \
    }                                                                                                                \
  }

/** A ring a frame further on: where its floor is looked for, where it is and how high, in pixels. */
#define RING_MOVE(ring, floorX, ringX, ringY)                                                                         \
  do {                                                                                                               \
    (ring)->x += (ring)->velX;                                                                                       \
    (ring)->y += (ring)->velY;                                                                                       \
    (floorX) = (ring)->x >> 8;                                                                                       \
    (ringX) = (ring)->x >> 8;                                                                                        \
    (ringY) = (ring)->y >> 8;                                                                                        \
  } while (0)

#ifndef MATCHING
// (for the console's time: a player's hitbox against a ring, across then down, as the original tests it from `at`,
// where its test across starts, going to `fail` when they don't touch; whether they touch)
static int RingTouchTime(u32 at, u32 fail, const struct StagePlayer *p, s32 ringX, s32 ringY) {
  const struct HitboxSides *box = (const struct HitboxSides *)&p->bodySprite->s.hitboxes[0].left;
  s32 xLeft = (p->x >> 8) + box->left, xRight = xLeft + (box->right - box->left);
  s32 yTop = (p->y >> 8) + box->top, yBottom = yTop + (box->bottom - box->top);

  TIME(at, at + 0x14, ringX - 8 > xLeft ? at + 0x23 : at + 0x17, IW, IW);
  if (ringX - 8 <= xLeft) {
    TIME(at + 0x16, at + 0x1C, ringX + 8 >= xLeft ? at + 0x2F : at + 0x1F);
    if (ringX + 8 < xLeft) {
      TIME(at + 0x1E, at + 0x20, fail + 1);
      return 0;
    }
  } else {
    TIME(at + 0x22, at + 0x2C, xRight < ringX - 8 ? fail + 1 : at + 0x2F, IW);
    if (xRight < ringX - 8) return 0;
  }
  TIME(at + 0x2E, at + 0x3E, ringY - 16 > yTop ? at + 0x49 : at + 0x41, IW, IW);
  if (ringY - 16 <= yTop) {
    TIME(at + 0x40, at + 0x42, ringY >= yTop ? at + 0x55 : at + 0x45);
    if (ringY < yTop) {
      TIME(at + 0x44, at + 0x46, fail + 1);
      return 0;
    }
  } else {
    TIME(at + 0x48, at + 0x52, yBottom < ringY - 16 ? fail + 1 : at + 0x55, IW);
    if (yBottom < ringY - 16) return 0;
  }
  return 1;
}

// (for the console's time: whether the player, or its partner, can catch a ring yet, and touches it, as the original
// tests it; whether it's caught)
static int RingCatchTime(const struct StagePlayer *p, int partner, s32 timer, s32 catchable, s32 ringX, s32 ringY) {
  int can = timer <= catchable, pose = (s8)p->unk40, still = (s16)p->unk1C == 0;

  if (!partner) {
    TIME(0x080411EC, can ? 0x0804120C : 0x0804120E, can ? 0x08041211u : 0x08041325u, IW, IW, IW, IW);
    if (!can) return 0;
    TIME(0x08041210, 0x0804121A, pose == 15 ? 0x0804121Du : 0x08041227u, IW);
    if (pose == 15) {
      TIME(0x0804121C, 0x08041222, still ? 0x08041227u : 0x08041225u, IW);
      if (!still) {
        TIME(0x08041224, 0x08041224, 0x08041325u);
        return 0;
      }
    }
    TIME(0x08041226, 0x08041228, pose == 40 ? 0x0804122Bu : 0x0804122Du);
    if (pose == 40) {
      TIME(0x0804122A, 0x0804122A, 0x08041325u);
      return 0;
    }
    TIME(0x0804122C, 0x08041234, (p->moveState & 0x80) ? 0x08041325u : 0x08041237u, IW);
    if (p->moveState & 0x80) return 0;
    return RingTouchTime(0x08041236, 0x08041324, p, ringX, ringY);
  }
  TIME(0x08041332, can ? 0x0804133A : 0x0804133C, can ? 0x0804133Fu : 0x08041439u, IW);
  if (!can) return 0;
  TIME(0x0804133E, 0x08041348, pose == 15 ? 0x0804134Bu : 0x08041353u, IW);
  if (pose == 15) {
    TIME(0x0804134A, 0x08041350, still ? 0x08041353u : 0x08041439u, IW);
    if (!still) return 0;
  }
  TIME(0x08041352, 0x08041354, pose == 40 ? 0x08041439u : 0x08041357u);
  if (pose == 40) return 0;
  TIME(0x08041356, 0x0804135E, (p->moveState & 0x80) ? 0x08041439u : 0x08041361u, IW);
  if (p->moveState & 0x80) return 0;
  return RingTouchTime(0x08041360, 0x08041438, p, ringX, ringY);
}

// (for the console's time: a ring caught, from `at`, where the original's count starts after the sparkle, with the
// count of rings as it was before; the two divisions by the BIOS's stub, a life at a hundred in the story, the count
// kept at 255 in the chao garden's race, and on to where the ring's time is set to 0)
static void RingCaughtTime(u32 at, u16 before) {
  u16 now = before + 1;

  TIME(at + 0x0E, at + 0x20, gCurrentLevel == 13 ? at + 0x4F : at + 0x23, IW, IW, IW);
  if (gCurrentLevel != 13) {
    int same = now / 100 == before / 100;

    TIME(at + 0x22, at + 0x28, 0x080997E5u, IW);
    if (gba_clock_swi(0x080997E4, 6, now, 100, 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK);
    TIME(at + 0x2A, at + 0x32, 0x080997E5u);
    if (gba_clock_swi(0x080997E4, 6, before, 100, 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK);
    TIME(at + 0x34, at + 0x36, same ? at + 0x4F : at + 0x39);
    if (!same) {
      TIME(at + 0x38, at + 0x3E, gGameMode != 0 ? at + 0x4F : at + 0x41, IW);
      if (gGameMode == 0) TIME(at + 0x40, at + 0x4C, at + 0x4F, IW, IW, IW);
    }
  }
  TIME(at + 0x4E, at + 0x54, gGameMode != 6 ? at + 0x63 : at + 0x57, IW);
  if (gGameMode == 6) {
    TIME(at + 0x56, at + 0x5C, now <= 255 ? at + 0x63 : at + 0x5F, IW);
    if (now > 255) TIME(at + 0x5E, at + 0x60, at + 0x63, IW);
  }
  TIME(at + 0x62, at + 0x64, 0x0804158Bu);
}

// (for the console's time: a place in the sprites' list for a copy of the ring, and whether there was one)
static struct OamData *OamMallocTimed(u8 order) {
  struct OamData *copy;

  TIME(0x08041518, 0x08041530, 0x080047FDu, IW, IW);
  copy = OamMalloc(order);
  TIME(0x08041532, 0x0804153A, iwram_end == copy ? 0x08041587u : 0x0804153Du, IW);
  return copy;
}
#define OAM_MALLOC(order) OamMallocTimed(order)
#else
#define OAM_MALLOC(order) OamMalloc(order)
#endif

/** PlayerCollisionHelperA, 0x08040D28: the task of the rings a hit scatters, in flipped gravity: each flies and falls
 *  upward, bounces on the ceiling and, when the task says so, on the floor, is caught again by the player or its
 *  partner, and is drawn, the first as the ring sprite and the rest as copies of it, blinking as its time runs out. */
void PlayerCollisionHelperA(void) {
  // a ring's move in flipped gravity, in a block of its own as the original's compiler counted it
#define RING_MOVE_FLIPPED(ring, ringX, ringY)                                                                         \
  do {                                                                                                               \
    (ring)->x += (ring)->velX;                                                                                       \
    (ring)->y += (ring)->velY;                                                                                       \
    (ringX) = (ring)->x >> 8;                                                                                        \
    (ringY) = (ring)->y >> 8;                                                                                        \
  } while (0)

  struct RingsScatterTask *rs = TASK_DATA(gCurTask);
  struct ScatterRing *ring = &rs->rings[0];
  struct Sprite *s = &rs->s;
  s32 gravity = rs->gravity;
  s32 catchable = rs->catchable;
  s32 drawn = 0;
  s32 i;
  struct StageCamera *camera = &gStageCamera;

  UpdateSpriteAnimation(s);

  for (i = 47; i >= 0; ring++, i--) {
    s32 ringX, ringY, screenX, screenY;
    struct StagePlayer *p;
    struct Hitbox *hb;

    if (ring->timer == 0) {
      continue;
    }

    RING_MOVE_FLIPPED(ring, ringX, ringY);

    screenX = ringX - camera->x;
    screenY = ringY - camera->y;

    p = &gStagePlayer;
    hb = &p->bodySprite->s.hitboxes[0];
    if (ring->timer <= catchable && ((s8)p->unk40 != 15 || (s16)p->unk1C == 0) && (s8)p->unk40 != 40
        && !(p->moveState & 0x80)) {
      struct HitboxSides *sides = (struct HitboxSides *)&hb->left;

      if (HITBOX_TOUCHES_RING(p->x >> 8, p->y >> 8, ringX, ringY, sides)) {
        CreateCollectRingEffect(ringX, ringY);
        COLLECT_ONE_RING();
        ring->timer = 0;
        continue;
      }
    }

    if ((s8)gUnknown_03005088 == 2) {
      p = &gStagePartner;
      hb = &p->bodySprite->s.hitboxes[0];
      if (ring->timer <= catchable && ((s8)p->unk40 != 15 || (s16)p->unk1C == 0) && (s8)p->unk40 != 40
          && !(p->moveState & 0x80)) {
        struct HitboxSides *sides = (struct HitboxSides *)&hb->left;

        if (HITBOX_TOUCHES_RING(p->x >> 8, p->y >> 8, ringX, ringY, sides)) {
          CreateCollectRingEffect(ringX, ringY);
          COLLECT_ONE_RING();
          ring->timer = 0;
          continue;
        }
      }
    }

    // the ceiling is this gravity's floor
    if (ring->velY < 0) {
      s32 res = sa2__sub_801F100(ringY - 16, ringX, ring->layer, -8, CODE(sa2__sub_801EC3C));
      if (res <= 0) {
        ring->y -= res << 8;
        ring->velY = (ring->velY >> 2) - ring->velY;
      }
    }

    if ((rs->flags & 1) && ring->velY > 0) {
      s32 res = sa2__sub_801F100(ringY, ringX, ring->layer, 8, CODE(sa2__sub_801EC3C));
      if (res <= 0) {
        ring->y += res << 8;
        ring->velY = (ring->velY >> 2) - ring->velY;
      }
    }

    ring->velY -= gravity;

    // (the widescreen view's margins, all 0 without it)
    if (screenX + 8 > -WIDE_LEFT && screenX + 8 < 256 + WIDE_RIGHT && screenY > -8 - WIDE_TOP && screenY < 168 + WIDE_BOTTOM) {
      if (ring->timer > 31 || !(gUnknown_03005120 & 2)) {
        if (!drawn || s->oamBaseIndex == 0xFF) {
          s->oamBaseIndex = 0xFF;
          s->x = screenX;
          s->y = screenY;
          DisplaySprite(s);
          drawn = 1;
        } else {
          struct OamData *first = &gOamMallocBuffer[s->oamBaseIndex];
          struct OamData *copy = OamMalloc((s->oamFlags & 0x7C0) >> 6);

          if (iwram_end != copy) {
            DMA3_COPY16(first, copy, 6);
            copy->attr0 &= 0xFF00;
            copy->attr0 += (screenY - (u16)s->dimensions->offsetY) & 0xFF;
            copy->attr1 &= 0xFE00;
            copy->attr1 += (screenX - (u16)s->dimensions->offsetX) & 0x1FF;
#ifndef MATCHING
            WideSpriteAt(screenX - (s16)s->dimensions->offsetX, screenY - (s16)s->dimensions->offsetY);
#endif
          }
        }
      }
    }

    ring->timer--;
  }
#undef RING_MOVE_FLIPPED
}

/** PlayerCollisionHelperB, 0x08041154: the task of the rings a hit scatters, in normal gravity: each flies and falls,
 *  bounces on the floor and, when the task says so, on the ceiling, is caught again by the player or its partner, and is
 *  drawn, the first as the ring sprite and the rest as copies of it, blinking as its time runs out. */
void PlayerCollisionHelperB(void) {
  struct RingsScatterTask *rs = TASK_DATA(gCurTask);
  struct ScatterRing *ring = &rs->rings[0];
  struct Sprite *s = &rs->s;
  s32 gravity = rs->gravity;
  s32 catchable = rs->catchable;
  s32 drawn = 0;
  s32 i;
  struct StageCamera *camera = &gStageCamera;

  TIME(0x08041154, 0x0804118E, 0x080034CD, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x08041190, 0x08041192, 0x08041195);

  for (i = 47; i >= 0; ring++, i--) {
    s32 ringX, ringY, floorX, screenX, screenY;
    struct StagePlayer *p;
    struct Hitbox *hb;

    if (ring->timer == 0) {
      TIME(0x08041194, 0x0804119A, 0x0804158D, IW);
      TIME(0x0804158C, 0x08041596, i > 0 ? 0x08041599 : 0x0804159B);
#ifndef MATCHING
      if (i > 0) TIME(0x08041598, 0x08041598, 0x08041195);
#endif
      continue;
    }
    TIME(0x08041194, 0x08041198, 0x0804119Du, IW);

    RING_MOVE(ring, floorX, ringX, ringY);
#ifndef MATCHING
    TIME(0x0804119C, 0x080411C4, gCurrentLevel == 13 ? 0x080411C7u : 0x080411EDu, IW, IW, IW, IW, IW, IW, IW);
#endif

    // the extra stage scrolls on its own, and its floor is a strip that repeats every 2,688 pixels
    if (gCurrentLevel == 13) {
      s32 along = floorX + gUnknown_03005120 * 8;
      if (along - 72 > 2687) {
        along -= 72;
        along = Mod(along, 2688) + 72;
      }
      floorX = along;
    }

    screenX = ringX - camera->x;
    screenY = ringY - camera->y;

    p = &gStagePlayer;
    hb = &p->bodySprite->s.hitboxes[0];
#ifndef MATCHING
    RingCatchTime(p, 0, ring->timer, catchable, ringX, ringY);
#endif
    if (ring->timer <= catchable && ((s8)p->unk40 != 15 || (s16)p->unk1C == 0) && (s8)p->unk40 != 40
        && !(p->moveState & 0x80)) {
      struct HitboxSides *sides = (struct HitboxSides *)&hb->left;

      if (HITBOX_TOUCHES_RING(p->x >> 8, p->y >> 8, ringX, ringY, sides)) {
        TIME(0x0804128A, 0x08041296, 0x0801E43Du);
        CreateCollectRingEffect(ringX, ringY);
#ifndef MATCHING
        RingCaughtTime(0x0804128A, gUnknown_03004FEC);
        // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js addRings)
        {
          u8 livesBefore = gUnknown_03005024;
#endif
        COLLECT_ONE_RING();
#ifndef MATCHING
          if (sa_fixes_on() && livesBefore == 255 && gUnknown_03005024 == 0) {
            gUnknown_03005024 = 255;
          }
        }
#endif
        ring->timer = 0;
#ifndef MATCHING
        TIME(0x0804158A, 0x08041596, i > 0 ? 0x08041599u : 0x0804159Bu, IW);
        if (i > 0) TIME(0x08041598, 0x08041598, 0x08041195u);
#endif
        continue;
      }
    }

#ifndef MATCHING
    TIME(0x08041324, 0x0804132E, (s8)gUnknown_03005088 == 2 ? 0x08041333u : 0x08041331u, IW);
    if ((s8)gUnknown_03005088 != 2) TIME(0x08041330, 0x08041330, 0x08041439u);
#endif
    if ((s8)gUnknown_03005088 == 2) {
      p = &gStagePartner;
      hb = &p->bodySprite->s.hitboxes[0];
#ifndef MATCHING
      RingCatchTime(p, 1, ring->timer, catchable, ringX, ringY);
#endif
      if (ring->timer <= catchable && ((s8)p->unk40 != 15 || (s16)p->unk1C == 0) && (s8)p->unk40 != 40
          && !(p->moveState & 0x80)) {
        struct HitboxSides *sides = (struct HitboxSides *)&hb->left;

        if (HITBOX_TOUCHES_RING(p->x >> 8, p->y >> 8, ringX, ringY, sides)) {
          TIME(0x080413B4, 0x080413C0, 0x0801E43Du);
          CreateCollectRingEffect(ringX, ringY);
#ifndef MATCHING
          RingCaughtTime(0x080413B4, gUnknown_03004FEC);
          // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js addRings)
          {
            u8 livesBefore = gUnknown_03005024;
#endif
          COLLECT_ONE_RING();
#ifndef MATCHING
            if (sa_fixes_on() && livesBefore == 255 && gUnknown_03005024 == 0) {
              gUnknown_03005024 = 255;
            }
          }
#endif
          ring->timer = 0;
#ifndef MATCHING
          TIME(0x0804158A, 0x08041596, i > 0 ? 0x08041599u : 0x0804159Bu, IW);
          if (i > 0) TIME(0x08041598, 0x08041598, 0x08041195u);
#endif
          continue;
        }
      }
    }

#ifndef MATCHING
    TIME(0x08041438, 0x0804143E, ring->velY > 0 ? 0x08041441u : 0x08041469u, IW);
#endif
    if (ring->velY > 0) {
#ifndef MATCHING
      TIME(0x08041440, 0x08041450, 0x080401E9u, IW);
#endif
      s32 res = sa2__sub_801F100(ringY, floorX, ring->layer, 8, CODE(sa2__sub_801EC3C));
#ifndef MATCHING
      TIME(0x08041452, 0x08041454, res > 0 ? 0x08041469u : 0x08041457u);
#endif
      if (res <= 0) {
        ring->y += res << 8;
        ring->velY = (ring->velY >> 2) - ring->velY;
        TIME(0x08041456, 0x08041466, 0x08041469u, IW, IW, IW, IW);
      }
    }

#ifndef MATCHING
    TIME(0x08041468, 0x08041476, (rs->flags & 1) ? 0x08041479u : 0x080414ADu, IW);
    if (rs->flags & 1) TIME(0x08041478, 0x0804147E, ring->velY < 0 ? 0x08041481u : 0x080414ADu, IW);
#endif
    if ((rs->flags & 1) && ring->velY < 0) {
#ifndef MATCHING
      TIME(0x08041480, 0x08041494, 0x080401E9u, IW);
#endif
      s32 res = sa2__sub_801F100(ringY - 16, floorX, ring->layer, -8, CODE(sa2__sub_801EC3C));
#ifndef MATCHING
      TIME(0x08041496, 0x08041498, res > 0 ? 0x080414ADu : 0x0804149Bu);
#endif
      if (res <= 0) {
        ring->y -= res << 8;
        ring->velY = (ring->velY >> 2) - ring->velY;
        TIME(0x0804149A, 0x080414AA, 0x080414ADu, IW, IW, IW, IW);
      }
    }

    ring->velY += gravity;
#ifndef MATCHING
    // (for the console's time: the original's tests one at a time, across the screen, down it, the ring's time and
    // its blink, then whether the ring sprite is drawn yet)
    if ((u32)(screenX + 7) > 254) {
      TIME(0x080414AC, 0x080414BA, 0x08041587u, IW, IW);
    } else {
      TIME(0x080414AC, 0x080414C4, screenY <= -8 ? 0x08041587u : 0x080414C7u, IW, IW);
      if (screenY > -8) {
        TIME(0x080414C6, 0x080414C8, screenY > 167 ? 0x08041587u : 0x080414CBu);
        if (screenY <= 167) {
          TIME(0x080414CA, 0x080414CE, ring->timer > 31 ? 0x080414DDu : 0x080414D1u, IW);
          if (ring->timer <= 31) TIME(0x080414D0, 0x080414DA, (gUnknown_03005120 & 2) ? 0x08041587u : 0x080414DDu, IW);
          if (ring->timer > 31 || !(gUnknown_03005120 & 2)) {
            TIME(0x080414DC, 0x080414E4, drawn ? 0x080414E7u : 0x080414EFu);
            if (drawn) TIME(0x080414E6, 0x080414EC, s->oamBaseIndex != 0xFF ? 0x08041519u : 0x080414EFu, IW);
          }
        }
      }
    }
#endif

    // (the widescreen view's margins, all 0 without it)
    if (screenX + 8 > -WIDE_LEFT && screenX + 8 < 256 + WIDE_RIGHT && screenY > -8 - WIDE_TOP && screenY < 168 + WIDE_BOTTOM) {
      if (ring->timer > 31 || !(gUnknown_03005120 & 2)) {
        if (!drawn || s->oamBaseIndex == 0xFF) {
          s->oamBaseIndex = 0xFF;
          s->x = screenX;
          s->y = screenY;
          TIME(0x080414EE, 0x08041504, 0x08004159u, IW, IW, IW, IW, IW);
          DisplaySprite(s);
          drawn = 1;
          TIME(0x08041506, 0x0804150A, 0x08041587u);
        } else {
          struct OamData *first = &gOamMallocBuffer[s->oamBaseIndex];
          struct OamData *copy = OAM_MALLOC((s->oamFlags & 0x7C0) >> 6);

          if (iwram_end != copy) {
            DMA3_COPY16(first, copy, 6);
            copy->attr0 &= 0xFF00;
            copy->attr0 += (screenY - (u16)s->dimensions->offsetY) & 0xFF;
            copy->attr1 &= 0xFE00;
            copy->attr1 += (screenX - (u16)s->dimensions->offsetX) & 0x1FF;
#ifndef MATCHING
            WideSpriteAt(screenX - (s16)s->dimensions->offsetX, screenY - (s16)s->dimensions->offsetY);
#endif
            TIME(0x0804153C, 0x08041584, 0x08041587u, DMA3, IW, IW, IW, ROM, IW, IW, IW, IW, ROM, IW);
          }
        }
      }
    }

    ring->timer--;
#ifndef MATCHING
    TIME(0x08041586, 0x08041596, i > 0 ? 0x08041599u : 0x0804159Bu, IW, IW);
    if (i > 0) TIME(0x08041598, 0x08041598, 0x08041195u);
#endif
  }
  TIME(0x0804159A, 0x080415A8, BACK);
}

/** sa2__sub_801F100, 0x080401E8: how far a point is from the ground the tile under it has, by its height there as
 *  `func` gives it, looking down (`step` above 0) or up: past a tile with no ground, to the next, and a full one, out. */
s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32)) {
  s32 result;
#ifndef MATCHING
  // (for the console's time: the call through the veneer at 0x08099850, a bx to `func`)
  TIME(0x080401E8, 0x080401F2, 0x08099851);
  TIME(0x08099850, 0x08099850, (u32)func);
#endif
  s32 height = CALL(func)(y, x, layer);

#ifndef MATCHING
  // (for the console's time: which way the height sends it, then `step` or the height's sign)
  TIME(0x080401F4, 0x080401F8, height == 0 ? 0x080401FB : 0x08040211);
  if (height == 0) {
    TIME(0x080401FA, 0x080401FC, step > 0 ? 0x080401FF : 0x08040209);
    if (step > 0) TIME(0x080401FE, 0x08040206, 0x0804023D);
    else TIME(0x08040208, 0x0804020E, 0x0804023D);
  } else {
    TIME(0x08040210, 0x08040212, height == 8 ? 0x08040215 : 0x08040229);
    if (height == 8) {
      TIME(0x08040214, 0x08040216, step > 0 ? 0x08040219 : 0x08040221);
      if (step > 0) TIME(0x08040218, 0x0804021E, 0x0804023D);
      else TIME(0x08040220, 0x08040226, 0x0804023D);
    } else {
      TIME(0x08040228, 0x0804022A, height > 0 ? 0x0804022D : 0x08040237);
      if (height > 0) TIME(0x0804022C, 0x08040234, 0x0804023D);
      else TIME(0x08040236, 0x0804023A, 0x0804023D);
    }
  }
#endif
  if (height == 0) {
    if (step > 0) {
      result = 8 - (y % 8u);
    } else {
      result = (y % 8u) + 1;
    }
  } else if (height == 8) {
    if (step > 0) {
      result = ~(y % 8u);
    } else {
      result = -8 | y;
    }
  } else if (height > 0) {
    height--;
    result = height - (y % 8u);
  } else {
    result = height + (y % 8u);
  }
  TIME(0x0804023C, 0x08040240, BACK);
  return result;
}

/** sa2__sub_801EC3C, 0x0803FD28: how high the ground is in the column of the tile at a place, with the tile flipped as its
 *  metatile says, and the platforms one passes through left out when asked: GetTileHeightAndRotation's height alone. */
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer) {
  u32 tile, index;
  s32 column, height;

#ifndef MATCHING
  // (for the console's time: each place kept inside the level, from 0 to its width or height less one)
  if (x < 0) {
    TIME(0x0803FD28, 0x0803FD36, 0x0803FD51);
    TIME(0x0803FD50, 0x0803FD50, 0x0803FD53);
  } else {
    TIME(0x0803FD28, 0x0803FD44, x > gRefCollision->pxWidth - 1 ? 0x0803FD47 : 0x0803FD53, IW, (u32)gRefCollision);
    if (x > gRefCollision->pxWidth - 1) TIME(0x0803FD46, 0x0803FD48, 0x0803FD53);
  }
#endif
  x = (x < 0) ? 0 : ((x > gRefCollision->pxWidth - 1) ? gRefCollision->pxWidth - 1 : x);
#ifndef MATCHING
  if (y < 0) {
    TIME(0x0803FD52, 0x0803FD56, 0x0803FD71);
    TIME(0x0803FD70, 0x0803FD70, 0x0803FD73);
  } else {
    TIME(0x0803FD52, 0x0803FD64, y > gRefCollision->pxHeight - 1 ? 0x0803FD67 : 0x0803FD73, IW, (u32)gRefCollision);
    if (y > gRefCollision->pxHeight - 1) TIME(0x0803FD66, 0x0803FD68, 0x0803FD73);
  }
#endif
  y = (y < 0) ? 0 : ((y > gRefCollision->pxHeight - 1) ? gRefCollision->pxHeight - 1 : y);

  TIME(0x0803FD72, 0x0803FD82, 0x08040081);
  tile = GetMetatileId(x, y, layer & 1);
  TIME(0x0803FD84, 0x0803FD98, (tile & 0x400) ? 0x0803FD9B : 0x0803FD9D);
  index = tile & 0x3FF;
  column = x & 7;
  if (tile & 0x400) {
    TIME(0x0803FD9A, 0x0803FD9A, 0x0803FD9D);
    column = 7 - column;
  }

  // each column's height is the top half of a signed byte
  height = ((const s8 *)gRefCollision->heightMap)[(index << 3) + column];
  TIME(0x0803FD9C, 0x0803FDB4, (height >> 4) == -8 ? 0x0803FDB7 : 0x0803FDB9, IW, (u32)gRefCollision,
       (u32)&gRefCollision->heightMap[(index << 3) + column]);
  if ((height >>= 4) == -8) {
    TIME(0x0803FDB6, 0x0803FDB6, 0x0803FDB9);
    height = 8;
  }

  TIME(0x0803FDB8, 0x0803FDBE, (layer & 0x80) ? 0x0803FDC1 : 0x0803FDDB);
  if (layer & 0x80) {
    TIME(0x0803FDC0, 0x0803FDD6,
         ((gRefCollision->flags[index >> 3] >> ((index & 7) * 2)) & 1) ? 0x0803FDD9 : 0x0803FDDB,
         (u32)gRefCollision, (u32)&gRefCollision->flags[index >> 3]);
    if ((gRefCollision->flags[index >> 3] >> ((index & 7) * 2)) & 1) {
      TIME(0x0803FDD8, 0x0803FDD8, 0x0803FDDB);
      height = 0;
    }
  }

  // upside down, a column's ground hangs from the tile's top
  TIME(0x0803FDDA, 0x0803FDE2, (tile & 0x800) ? 0x0803FDE5 : 0x0803FE05);
  if (tile & 0x800) {
    s32 flipped;
#ifndef MATCHING
    // (for the console's time: 8 and 0 kept as they are, and the rest moved by 8 toward 0's other side)
    if (height == 8) {
      TIME(0x0803FDE4, 0x0803FDE6, 0x0803FE01);
    } else if (height == 0) {
      TIME(0x0803FDE4, 0x0803FDEA, 0x0803FE01);
    } else {
      TIME(0x0803FDE4, 0x0803FDF2, height > 0 ? 0x0803FDF5 : 0x0803FE03);
      if (height > 0) TIME(0x0803FDF4, 0x0803FDF6, 0x0803FE03);
    }
    if (height == 8 || height == 0) TIME(0x0803FE00, 0x0803FE00, 0x0803FE03);
    TIME(0x0803FE02, 0x0803FE02, 0x0803FE05);
#endif
    if (height != 8 && height != 0) {
      flipped = height + 8;
      flipped = (height > 0) ? height - 8 : flipped;
    } else {
      flipped = height;
    }
    height = flipped;
  }
  TIME(0x0803FE04, 0x0803FE0E, BACK);
  return height;
}

/** The sparkle a caught ring leaves: its sprite, and which side its jingle plays on. */
struct CollectRingEffect {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 panLeft;
  /* 0x31 */ u8 unk31;
};

struct MP2KPlayerState;
struct MP2KSongHeader;
void MPlayStart(struct MP2KPlayerState *mplayInfo, struct MP2KSongHeader *songHeader);
void m4aMPlayImmInit(struct MP2KPlayerState *mplayInfo);
void m4aMPlayVolumeControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, u16 volume);
void m4aMPlayPanpotControl(struct MP2KPlayerState *mplayInfo, u16 trackBits, s8 pan);
void Task_CollectRingEffect(void);

// how many sparkles are showing, the two sound players for effects, and the ring's jingle
extern u8 gUnknown_03004FFC;
extern struct MP2KPlayerState gUnknown_02002580;
extern struct MP2KPlayerState gUnknown_020025C0;
extern struct MP2KSongHeader gUnknown_087B66AC;

/** CreateCollectRingEffect, 0x0801E43C: a caught ring's sparkle where it was, up to eight at once, and its jingle, on the
 *  left for every other ring and on the right for the rest. */
void CreateCollectRingEffect(s16 x, s16 y) {
  TIME(0x0801E43C, gUnknown_03004FFC <= 7 ? 0x0801E468 : 0x0801E452, gUnknown_03004FFC <= 7 ? 0x08001589u : 0x0801E54Fu,
       IW);
  if (gUnknown_03004FFC <= 7) {
    struct Task *t = TaskCreate(CODE(Task_CollectRingEffect), sizeof(struct CollectRingEffect), 0x2000, 0, NULL);
    struct CollectRingEffect *re = TASK_DATA(t);
    struct Sprite *s = &re->s;

    re->unk31 = 0;
    s->x = x;
    s->y = y;
    s->graphics.dest = (void *)0x06011F00;
    s->oamFlags = 0x3C0;
    s->graphics.size = 0;
    s->graphics.anim = 708;
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = 16;
    s->palId = 0;
    s->frameFlags = 0x2000;

    re->panLeft = gUnknown_03004FEC & 1;
    TIME(0x0801E46A, re->panLeft ? 0x0801E4CC : 0x0801E4C2, re->panLeft ? 0x08097F19u : 0x0801E521u, IW, IW, IW, IW,
         IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    if (re->panLeft) {
      MPlayStart(&gUnknown_020025C0, &gUnknown_087B66AC);
      TIME(0x0801E4CE, 0x0801E4D2, 0x080979D5u);
      m4aMPlayImmInit(&gUnknown_020025C0);
      TIME(0x0801E4D4, 0x0801E4DE, 0x0809878Du);
      m4aMPlayVolumeControl(&gUnknown_020025C0, 0xFFFF, 128);
      TIME(0x0801E4E0, 0x0801E4EA, 0x08098869u);
      m4aMPlayPanpotControl(&gUnknown_020025C0, 0xFFFF, -64);
      TIME(0x0801E4EC, 0x0801E4EC, 0x0801E547u);
    } else {
      TIME(0x0801E520, 0x0801E528, 0x08097F19u);
      MPlayStart(&gUnknown_02002580, &gUnknown_087B66AC);
      TIME(0x0801E52A, 0x0801E52E, 0x080979D5u);
      m4aMPlayImmInit(&gUnknown_02002580);
      TIME(0x0801E530, 0x0801E53A, 0x0809878Du);
      m4aMPlayVolumeControl(&gUnknown_02002580, 0xFFFF, 128);
      TIME(0x0801E53C, 0x0801E544, 0x08098869u);
      m4aMPlayPanpotControl(&gUnknown_02002580, 0xFFFF, 64);
    }
    gUnknown_03004FFC++;
    TIME(0x0801E546, 0x0801E54C, 0x0801E54Fu, IW, IW);
  }
  TIME(0x0801E54E, 0x0801E558, BACK);
}

/** Task_CollectRingEffect, 0x0801E56C: a caught ring's sparkle, drawn where it was in the level until its animation
 *  is over, when it frees its place among the eight and goes. */
void Task_CollectRingEffect(void) {
  struct CollectRingEffect *re = TASK_DATA(gCurTask);
  struct Sprite *s = &re->s;
  u16 x = s->x;
  u16 y = s->y;

  s->x = x - gStageCamera.x;
  s->y = s->y - gStageCamera.y;

  TIME(0x0801E56C, 0x0801E59C, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  if (UpdateSpriteAnimation(s) == 0) {
    TIME(0x0801E59E, 0x0801E5A0, 0x0801E5A3u);
    TIME(0x0801E5A2, 0x0801E5A6, 0x08004159u);
    DisplaySprite(s);
    gUnknown_03004FFC--;
    TIME(0x0801E5A8, 0x0801E5B6, 0x08001621u, IW, IW, IW);
    TaskDestroy(gCurTask);
  } else {
    TIME(0x0801E59E, 0x0801E5A0, 0x0801E5B9u);
  }

  TIME(0x0801E5B8, 0x0801E5BC, 0x08004159u);
  DisplaySprite(s);
  s->x = x;
  s->y = y;
  TIME(0x0801E5BE, 0x0801E5CA, BACK, IW, IW);
}

// the most rings a hit scatters, and the most in a multiplayer game
#define MAX_SCATTERED_RINGS 48
#define MAX_SCATTERED_RINGS_MULTIPLAYER 32
#define SE_RINGS_LOST 118
// how long a scattered ring lasts, in frames
#define SCATTERED_RING_FRAMES 0x100
// the angle the first ring leaves at, of 1024 to the turn in its low byte, with how slow its ring is above it
#define FIRST_RING_ANGLE 0x488

// (for the console's time: what each choice came to for a ring, `busy` whether its place is taken)
#define LOST_TIME(busy)                                                                                         \
  TIME_WALK(ringsLostRuns, at,                                                                                  \
            TIME_IF(RINGS_LOST_NONE, rings == 0) | TIME_IF(RINGS_LOST_OVER_48, rings > MAX_SCATTERED_RINGS)     \
             | TIME_IF(RINGS_LOST_SEVERAL, gGameMode > 1)                                                       \
             | TIME_IF(RINGS_LOST_OVER_32, rings > MAX_SCATTERED_RINGS_MULTIPLAYER)                             \
             | TIME_IF(RINGS_LOST_BUSY, busy) | TIME_IF(RINGS_LOST_FRESH, angle >= 0)                           \
             | TIME_IF(RINGS_LOST_FAR_OUT, (angle >> 8) > 5) | TIME_IF(RINGS_LOST_INVERTED, gStageFlags & 0x80) \
             | TIME_IF(RINGS_LOST_ENOUGH, made + 1 >= rings) | TIME_IF(TIME_MORE, i + 1 < MAX_SCATTERED_RINGS))

/** InitScatteringRings, 0x08040ADC: the rings a hurt player drops, from a place, each in a free ring of the scattered
 *  rings' task: 48 at most, 32 in a multiplayer game, leaving in pairs to either side, each pair at a wider angle and
 *  each ring of rings slower than the last. */
void InitScatteringRings(s32 x, s32 y, s32 rings) {
  struct RingsScatterTask *rs = TASK_DATA(gRingsScatterTask);
  struct ScatterRing *ring = &rs->rings[0];
  struct StagePlayer *p = &gStagePlayer;
  s32 velY;
  s32 velX;
  s32 angle;
  s32 i;
  s32 made;

  velX = 0;
  velY = 0;

#ifndef MATCHING
  angle = i = made = 0;
#endif
  TIME_WALK_FROM(at, 0x08040ADC);
  LOST_TIME(FALSE);
  if (rings == 0) {
    return;
  }

  if (rings > MAX_SCATTERED_RINGS) {
    rings = MAX_SCATTERED_RINGS;
  }

  if (gGameMode > 1 && rings > MAX_SCATTERED_RINGS_MULTIPLAYER) {
    rings = MAX_SCATTERED_RINGS_MULTIPLAYER;
  }

#ifndef MATCHING
  // (what starting the song leaves on the stack of the original's r4, the first ring's place, and r8, the caller's)
  gba_stack_reg(4, gba_stack_address((uint32_t)(uintptr_t)ring));
  gba_stack_set(8, gba_stack_asm_caller(8));
#endif
  m4aSongNumStart(SE_RINGS_LOST);

  angle = FIRST_RING_ANGLE;
  i = 0;
  made = 0;
  for (; i < MAX_SCATTERED_RINGS; ring++, i++) {
    LOST_TIME(ring->timer != 0);
    if (ring->timer != 0) {
      continue;
    }

    ring->timer = SCATTERED_RING_FRAMES;
    ring->layer = p->unk27;
    ring->x = x << 8;
    ring->y = y << 8;

    if (angle >= 0) {
      s32 slower = angle >> 8;
      s32 turn = (angle & 0xFF) * 4;

      slower = slower > 5 ? -slower + 9 : slower;

      velX = gSineTable[turn] >> slower;
      velY = gSineTable[turn + 256] >> slower;
      velX -= velX >> 2;
      velY -= velY >> 2;

      angle += 16;
      angle |= 0x80;
    }

    ring->velX = velX;
    ring->velY = velY;
    if (gStageFlags & 0x80) {
      ring->velY = -velY;
    }

    angle = -angle;
    velX = -velX;

    if (++made >= rings) {
      break;
    }
  }
}
