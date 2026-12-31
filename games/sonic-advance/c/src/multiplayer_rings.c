// The rings of a multiplayer game: the ring rush stage's own start, and the rings a hit scatters, which any of the
// linked players may catch.
#include "stage_init.h"
#include "multiplayer.h"

int Div(int num, int denom);
struct OamData *OamMalloc(u8 order);
extern struct OamData *iwram_end;
void CreateCollectRingEffect(s16 x, s16 y);
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer);
s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32));

#define GAME_MODE_COLLECT_RINGS 6
#define SONG_RING_RUSH 12
#define SCATTERED_RINGS 48

/** A hitbox's four sides, from the sprite's place, as its `left` begins them. */
struct HitboxSides {
  s8 left, top, right, bottom;
};

/** One of the scattered rings: where it is and how fast it goes, in 1/256 pixels, how long it has left, and its
 *  layer. */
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
  /* 0x030 */ struct ScatterRing rings[SCATTERED_RINGS];
  /* 0x330 */ s32 gravity;
  /* 0x334 */ u16 catchable;
  /* 0x336 */ u16 flags;
};

extern const u16 gPlayerCharacterIdleAnims[];

void RingsScatterMultipak_FlippedGravity(void);
void RingsScatterMultipak_NormalGravity(void);

// a hitbox at x, y touching a ring at ringX, ringY, the ring 16 pixels wide and 16 tall from its foot
#define HITBOX_TOUCHES_RING(x, y, ringX, ringY, box)                                                                  \
  ((((ringX) - 8 <= (x) + (box)->left && (ringX) + 8 >= (x) + (box)->left)                                           \
    || ((ringX) - 8 >= (x) + (box)->left && (x) + (box)->left + ((box)->right - (box)->left) >= (ringX) - 8))        \
   && ((((ringY) - 16 <= (y) + (box)->top && (ringY) >= (y) + (box)->top)                                            \
        || ((ringY) - 16 >= (y) + (box)->top && (y) + (box)->top + ((box)->bottom - (box)->top) >= (ringY) - 16))))

// whether one of this console's players can catch the ring now
#define PLAYER_CAN_CATCH(p, ring)                                                                                     \
  ((ring)->timer <= catchable && ((s8)(p)->unk40 != 15 || (s16)(p)->unk1C == 0) && (s8)(p)->unk40 != 40              \
   && !((p)->moveState & 0x80))

// a ring caught: its sparkle, one more ring, kept at 255 in the ring rush, and in the story a life at each hundred
#define CATCH_RING(ring, ringX, ringY)                                                                                \
  {                                                                                                                  \
    u16 before;                                                                                                      \
                                                                                                                     \
    CreateCollectRingEffect(ringX, ringY);                                                                           \
    before = gUnknown_03004FEC;                                                                                      \
    gUnknown_03004FEC = before + 1;                                                                                  \
    if (gCurrentLevel != 13) {                                                                                       \
      if (Div(gUnknown_03004FEC, 100) != Div(before, 100) && gGameMode == 0) {                                       \
        gUnknown_03005024++;                                                                                         \
        gUnknown_03005040[3] = 16;                                                                                   \
      }                                                                                                              \
    }                                                                                                                \
    if (gGameMode == GAME_MODE_COLLECT_RINGS && gUnknown_03004FEC > 255) gUnknown_03004FEC = 255;                    \
    (ring)->timer = 0;                                                                                               \
  }

/** StageInit_MPCollectRings, 0x0803DF3C: the ring rush stage's own start: its four background animations, and its
 *  song. */
void StageInit_MPCollectRings(void) {
  sub_800CF04(0x2000, 0x32E, 0, NULL);
  sub_800CF04(0x2000, 0x32F, 0, NULL);
  sub_800CF04(0x2000, 0x334, 1, NULL);
  sub_800CF04(0x2000, 0x334, 0, NULL);
  m4aSongNumStart(SONG_RING_RUSH);
}

/** RingsScatterMultipak_NormalGravity, 0x08041AA8: the rings a hit scatters in a multiplayer game, in normal gravity:
 *  each flies and falls, bounces on the floor and, when the task says so, on the ceiling, is caught again by this
 *  console's player or its partner, or is gone once another console's player touches it, and is drawn, the first as
 *  the ring sprite and the rest as copies of it, blinking as its time runs out. */
void RingsScatterMultipak_NormalGravity(void) {
  struct RingsScatterTask *rs = TASK_DATA(gCurTask);
  struct ScatterRing *ring = &rs->rings[0];
  struct Sprite *s = &rs->s;
  s32 gravity = rs->gravity;
  s32 catchable = rs->catchable;
  s32 drawn = 0;
  s32 i;

  UpdateSpriteAnimation(s);

  for (i = 0; i < SCATTERED_RINGS; i++) {
    s32 ringX, ringY, floorX, screenX, screenY;
    struct StagePlayer *p;
    struct PlayerSpriteInfo *body;

    if (ring->timer == 0) {
      ring++;
      continue;
    }

    ring->x += ring->velX;
    ring->y += ring->velY;
    floorX = ring->x >> 8;
    ringX = floorX;
    ringY = ring->y >> 8;
    screenX = ringX - gStageCamera.x;
    screenY = ringY - gStageCamera.y;

    p = &gStagePlayer;
    body = p->bodySprite;
    if (PLAYER_CAN_CATCH(p, ring)) {
      struct HitboxSides *sides = (struct HitboxSides *)&body->s.hitboxes[0].left;

      if (HITBOX_TOUCHES_RING(p->x >> 8, p->y >> 8, ringX, ringY, sides)) {
        CATCH_RING(ring, ringX, ringY);
        ring++;
        continue;
      }
    }

    if ((s8)gUnknown_03005088 == 2) {
      p = &gStagePartner;
      body = p->bodySprite;
      if (PLAYER_CAN_CATCH(p, ring)) {
        struct HitboxSides *sides = (struct HitboxSides *)&body->s.hitboxes[0].left;

        if (HITBOX_TOUCHES_RING(p->x >> 8, p->y >> 8, ringX, ringY, sides)) {
          CATCH_RING(ring, ringX, ringY);
          ring++;
          continue;
        }
      }
    }

    // the other consoles' players: whoever touches it, its own console counts it
    if (ring->timer <= catchable) {
      u8 id;

      for (id = 0; id < MAX_PLAYERS; id++) {
        if (id != SIO_ID() && gMultiplayerPlayerTasks[id] != NULL) {
          struct MpPlayer *mpp = TASK_DATA(gMultiplayerPlayerTasks[id]);
          u8 pose;

          if (gGameMode == GAME_MODE_COLLECT_RINGS) {
            pose = mpp->s.graphics.anim;
          } else {
            pose = mpp->s.graphics.anim - gPlayerCharacterIdleAnims[(s8)gMultiplayerCharacters[mpp->unk56]];
          }

          // not one just hurt
          if ((pose != 19 && pose != 21) || !(mpp->unk54 & 4)) {
            if (HITBOX_TOUCHES_RING(mpp->x, mpp->y, ringX, ringY, (struct HitboxSides *)&mpp->s.hitboxes[0].left)) {
              CreateCollectRingEffect(ringX, ringY);
              ring->timer = 0;
              goto next;
            }
          }
        }
      }
    }

    if (ring->velY > 0) {
      s32 res = sa2__sub_801F100(ringY, floorX, ring->layer, 8, CODE(sa2__sub_801EC3C));
      if (res <= 0) {
        ring->y += res << 8;
        ring->velY = (ring->velY >> 2) - ring->velY;
      }
    }

    if ((rs->flags & 1) && ring->velY < 0) {
      s32 res = sa2__sub_801F100(ringY - 16, floorX, ring->layer, -8, CODE(sa2__sub_801EC3C));
      if (res <= 0) {
        ring->y -= res << 8;
        ring->velY = (ring->velY >> 2) - ring->velY;
      }
    }

    ring->velY += gravity;

    if (screenX + 8 > 0 && screenX + 8 < 256 && screenY > -8 && screenY < 168) {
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
          }
        }
      }
    }

    ring->timer--;
  next:
    ring++;
  }
}

/** RingsScatterMultipak_FlippedGravity, 0x080415C0: the same in flipped gravity: the rings fall upward, and bounce on the
 *  ceiling and, when the task says so, on the floor. */
void RingsScatterMultipak_FlippedGravity(void) {
  struct RingsScatterTask *rs = TASK_DATA(gCurTask);
  struct ScatterRing *ring = &rs->rings[0];
  struct Sprite *s = &rs->s;
  s32 gravity = rs->gravity;
  s32 catchable = rs->catchable;
  s32 drawn = 0;
  s32 i;

  UpdateSpriteAnimation(s);

  for (i = 0; i < SCATTERED_RINGS; i++) {
    s32 ringX, ringY, screenX, screenY;
    struct StagePlayer *p;
    struct PlayerSpriteInfo *body;

    if (ring->timer == 0) {
      ring++;
      continue;
    }

    ring->x += ring->velX;
    ring->y += ring->velY;
    ringX = ring->x >> 8;
    ringY = ring->y >> 8;
    screenX = ringX - gStageCamera.x;
    screenY = ringY - gStageCamera.y;

    p = &gStagePlayer;
    body = p->bodySprite;
    if (PLAYER_CAN_CATCH(p, ring)) {
      struct HitboxSides *sides = (struct HitboxSides *)&body->s.hitboxes[0].left;

      if (HITBOX_TOUCHES_RING(p->x >> 8, p->y >> 8, ringX, ringY, sides)) {
        CATCH_RING(ring, ringX, ringY);
        ring++;
        continue;
      }
    }

    if ((s8)gUnknown_03005088 == 2) {
      p = &gStagePartner;
      body = p->bodySprite;
      if (PLAYER_CAN_CATCH(p, ring)) {
        struct HitboxSides *sides = (struct HitboxSides *)&body->s.hitboxes[0].left;

        if (HITBOX_TOUCHES_RING(p->x >> 8, p->y >> 8, ringX, ringY, sides)) {
          CATCH_RING(ring, ringX, ringY);
          ring++;
          continue;
        }
      }
    }

    // the other consoles' players: whoever touches it, its own console counts it
    if (ring->timer <= catchable) {
      u8 id;

      for (id = 0; id < MAX_PLAYERS; id++) {
        if (id != SIO_ID() && gMultiplayerPlayerTasks[id] != NULL) {
          struct MpPlayer *mpp = TASK_DATA(gMultiplayerPlayerTasks[id]);
          u8 pose;

          if (gGameMode == GAME_MODE_COLLECT_RINGS) {
            pose = mpp->s.graphics.anim;
          } else {
            pose = mpp->s.graphics.anim - gPlayerCharacterIdleAnims[(s8)gMultiplayerCharacters[mpp->unk56]];
          }

          // not one just hurt
          if ((pose != 19 && pose != 21) || !(mpp->unk54 & 4)) {
            if (HITBOX_TOUCHES_RING(mpp->x, mpp->y, ringX, ringY, (struct HitboxSides *)&mpp->s.hitboxes[0].left)) {
              CreateCollectRingEffect(ringX, ringY);
              ring->timer = 0;
              goto next;
            }
          }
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

    if (screenX + 8 > 0 && screenX + 8 < 256 && screenY > -8 && screenY < 168) {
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
          }
        }
      }
    }

    ring->timer--;
  next:
    ring++;
  }
}

/** Task_RingsScatter_MP_Multipak, 0x08041FCC: the scattered rings of a multiplayer game, a frame on, by which way
 *  gravity pulls. */
void Task_RingsScatter_MP_Multipak(void) {
  if (gStageFlags & 0x80) {
    RingsScatterMultipak_FlippedGravity();
  } else {
    RingsScatterMultipak_NormalGravity();
  }
}
