// The rings of a multiplayer game: the ring rush stage's own start, and the rings a hit scatters, which any of the
// linked players may catch.
#include "stage_init.h"
#include "multiplayer.h"
#include "time_calls.h"
#include "time_multiplayer_rings.h"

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

  TIME_WALK_FROM(at, 0x08041AA8);
  TIME_WALK(scatterOwnRuns, at, 0);
  UpdateSpriteAnimation(s);
  TIME_WALK(scatterOwnRuns, at, 0);

  for (i = 0; i < SCATTERED_RINGS; i++) {
    s32 ringX, ringY, floorX, screenX, screenY;
    struct StagePlayer *p;
    struct PlayerSpriteInfo *body;

#define RING_NEXT                                                                                                     \
  TIME_WALK_TO(0x08041F66, scatterOwnRuns, at, 0);                                                                   \
  TIME_WALK(scatterOwnRuns, at, TIME_IF(SCATTER_OWN_LAST, i + 1 >= SCATTERED_RINGS))
    if (ring->timer == 0) {
      TIME_WALK(scatterOwnRuns, at, 0);
      RING_NEXT;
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
#ifndef MATCHING
    {
      struct HitboxSides *box = (struct HitboxSides *)&body->s.hitboxes[0].left;
      u16 rings = gUnknown_03004FEC;

      TIME_WALK(scatterOwnRuns, at,
                TIME_IF(SCATTER_OWN_ALIVE, TRUE) | TIME_IF(SCATTER_OWN_TOO_SOON, ring->timer > catchable)
                    | TIME_IF(SCATTER_OWN_HELD, (s8)p->unk40 == 15) | TIME_IF(SCATTER_OWN_HURT, (s16)p->unk1C != 0)
                    | TIME_IF(SCATTER_OWN_AWAY, (s8)p->unk40 == 40) | TIME_IF(SCATTER_OWN_DEAD, p->moveState & 0x80)
                    | TIME_ALONG(SCATTER_OWN_ACROSS, ringX, -8, 8, p->x >> 8, box->left, box->right)
                    | TIME_ALONG(SCATTER_OWN_DOWN, ringY, -16, 0, p->y >> 8, box->top, box->bottom)
                    | TIME_IF(SCATTER_OWN_PARTNER, (s8)gUnknown_03005088 == 2));
      if (at == 0x08041C68) {
        u32 caught = TIME_IF(SCATTER_OWN_RING_RUSH, gCurrentLevel == 13)
            | TIME_IF(SCATTER_OWN_SAME_HUNDRED, Div((u16)(rings + 1), 100) == Div(rings, 100))
            | TIME_IF(SCATTER_OWN_STORY, gGameMode == 0) | TIME_IF(SCATTER_OWN_COLLECTING, gGameMode == GAME_MODE_COLLECT_RINGS)
            | TIME_IF(SCATTER_OWN_OVER, (u16)(rings + 1) > 255);

        TIME_WALK(scatterOwnRuns, at, caught);
        if (gCurrentLevel != 13) {
          TIME_DIV((u16)(rings + 1), 100);
          TIME_WALK(scatterOwnRuns, at, caught);
          TIME_DIV(rings, 100);
          TIME_WALK(scatterOwnRuns, at, caught);
        }
      }
    }
#endif
    if (PLAYER_CAN_CATCH(p, ring)) {
      struct HitboxSides *sides = (struct HitboxSides *)&body->s.hitboxes[0].left;

      if (HITBOX_TOUCHES_RING(p->x >> 8, p->y >> 8, ringX, ringY, sides)) {
        CATCH_RING(ring, ringX, ringY);
        RING_NEXT;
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
    TIME_WALK(scatterOthersRuns, at, TIME_IF(SCATTER_OTHERS_TOO_SOON, ring->timer > catchable));
    if (ring->timer <= catchable) {
      u8 id;

      TIME_WALK(scatterOthersRuns, at, 0);
      for (id = 0; id < MAX_PLAYERS; id++) {
#ifndef MATCHING
        struct MpPlayer *other = gMultiplayerPlayerTasks[id] != NULL ? TASK_DATA(gMultiplayerPlayerTasks[id]) : NULL;
        u8 look = other == NULL ? 0 : other->s.graphics.anim;

        if (other != NULL && gGameMode != GAME_MODE_COLLECT_RINGS)
          look -= gPlayerCharacterIdleAnims[(s8)gMultiplayerCharacters[other->unk56]];
        TIME_WALK(scatterOthersRuns, at,
                  TIME_IF(SCATTER_OTHERS_OWN, id == SIO_ID()) | TIME_IF(SCATTER_OTHERS_THERE, other != NULL)
                      | TIME_IF(SCATTER_OTHERS_COLLECTING, gGameMode == GAME_MODE_COLLECT_RINGS)
                      | TIME_IF(SCATTER_OTHERS_HIT, look == 19) | TIME_IF(SCATTER_OTHERS_DYING, look == 21)
                      | (other == NULL ? 0
                                       : TIME_IF(SCATTER_OTHERS_UNABLE, other->unk54 & 4)
                                 | TIME_ALONG(SCATTER_OTHERS_ACROSS, ringX, -8, 8, other->x, other->s.hitboxes[0].left,
                                              other->s.hitboxes[0].right)
                                 | TIME_ALONG(SCATTER_OTHERS_DOWN, ringY, -16, 0, other->y, other->s.hitboxes[0].top,
                                              other->s.hitboxes[0].bottom)));
#endif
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
              TIME_WALK(scatterOthersRuns, at, 0);
              goto next;
            }
          }
        }
        TIME_WALK(scatterOthersRuns, at, TIME_IF(SCATTER_OTHERS_LAST, id + 1 >= MAX_PLAYERS));
      }
    }

    TIME_WALK(scatterFallsRuns, at, TIME_IF(SCATTER_FALLS_FALLING, ring->velY > 0));
    if (ring->velY > 0) {
      s32 res = sa2__sub_801F100(ringY, floorX, ring->layer, 8, CODE(sa2__sub_801EC3C));
      TIME_WALK(scatterFallsRuns, at, TIME_IF(SCATTER_FALLS_ON_FLOOR, res <= 0));
      if (res <= 0) {
        ring->y += res << 8;
        ring->velY = (ring->velY >> 2) - ring->velY;
      }
    }

    TIME_WALK(scatterFallsRuns, at,
              TIME_IF(SCATTER_FALLS_BOUNCES_BACK, rs->flags & 1) | TIME_IF(SCATTER_FALLS_RISING, ring->velY < 0));
    if ((rs->flags & 1) && ring->velY < 0) {
      s32 res = sa2__sub_801F100(ringY - 16, floorX, ring->layer, -8, CODE(sa2__sub_801EC3C));
      TIME_WALK(scatterFallsRuns, at, TIME_IF(SCATTER_FALLS_ON_CEILING, res <= 0));
      if (res <= 0) {
        ring->y -= res << 8;
        ring->velY = (ring->velY >> 2) - ring->velY;
      }
    }

    ring->velY += gravity;
    TIME_WALK(scatterFallsRuns, at,
              TIME_IF(SCATTER_FALLS_OFF_ACROSS, !(screenX + 8 > 0 && screenX + 8 < 256))
                  | TIME_IF(SCATTER_FALLS_ABOVE, screenY <= -8) | TIME_IF(SCATTER_FALLS_BELOW, screenY >= 168)
                  | TIME_IF(SCATTER_FALLS_LASTING, ring->timer > 31) | TIME_IF(SCATTER_FALLS_BLINKS, gUnknown_03005120 & 2)
                  | TIME_IF(SCATTER_FALLS_FIRST_DRAWN, !drawn) | TIME_IF(SCATTER_FALLS_COPIES, s->oamBaseIndex != 0xFF));

    if (screenX + 8 > 0 && screenX + 8 < 256 && screenY > -8 && screenY < 168) {
      if (ring->timer > 31 || !(gUnknown_03005120 & 2)) {
        if (!drawn || s->oamBaseIndex == 0xFF) {
          s->oamBaseIndex = 0xFF;
          s->x = screenX;
          s->y = screenY;
          DisplaySprite(s);
          TIME_WALK(scatterFallsRuns, at, 0);
          drawn = 1;
        } else {
          struct OamData *first = &gOamMallocBuffer[s->oamBaseIndex];
          struct OamData *copy = OamMalloc((s->oamFlags & 0x7C0) >> 6);
          TIME_WALK(scatterFallsRuns, at, TIME_IF(SCATTER_FALLS_FULL, iwram_end == copy), DMA3);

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
    RING_NEXT;
    ring++;
  }
#undef RING_NEXT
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

  TIME_WALK_FROM(at, 0x080415C0);
  TIME_WALK(scatterUpOwnRuns, at, 0);
  UpdateSpriteAnimation(s);
  TIME_WALK(scatterUpOwnRuns, at, 0);

  for (i = 0; i < SCATTERED_RINGS; i++) {
    s32 ringX, ringY, screenX, screenY;
    struct StagePlayer *p;
    struct PlayerSpriteInfo *body;

    if (ring->timer == 0) {
      TIME_WALK(scatterUpOwnRuns, at, 0);
      TIME_WALK_TO(0x08041A7A, scatterUpOwnRuns, at, 0);
      TIME_WALK(scatterUpOwnRuns, at, TIME_IF(SCATTER_UP_OWN_LAST, i + 1 >= SCATTERED_RINGS));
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
#ifndef MATCHING
    {
      struct HitboxSides *box = (struct HitboxSides *)&body->s.hitboxes[0].left;
      u16 rings = gUnknown_03004FEC;

      TIME_WALK(scatterUpOwnRuns, at,
                TIME_IF(SCATTER_UP_OWN_ALIVE, TRUE) | TIME_IF(SCATTER_UP_OWN_TOO_SOON, ring->timer > catchable)
                    | TIME_IF(SCATTER_UP_OWN_HELD, (s8)p->unk40 == 15) | TIME_IF(SCATTER_UP_OWN_HURT, (s16)p->unk1C != 0)
                    | TIME_IF(SCATTER_UP_OWN_AWAY, (s8)p->unk40 == 40) | TIME_IF(SCATTER_UP_OWN_DEAD, p->moveState & 0x80)
                    | TIME_ALONG(SCATTER_UP_OWN_ACROSS, ringX, -8, 8, p->x >> 8, box->left, box->right)
                    | TIME_ALONG(SCATTER_UP_OWN_DOWN, ringY, -16, 0, p->y >> 8, box->top, box->bottom)
                    | TIME_IF(SCATTER_UP_OWN_PARTNER, (s8)gUnknown_03005088 == 2));
      if (at == 0x08041770) {
        u32 caught = TIME_IF(SCATTER_UP_OWN_RING_RUSH, gCurrentLevel == 13)
            | TIME_IF(SCATTER_UP_OWN_SAME_HUNDRED, Div((u16)(rings + 1), 100) == Div(rings, 100))
            | TIME_IF(SCATTER_UP_OWN_STORY, gGameMode == 0) | TIME_IF(SCATTER_UP_OWN_COLLECTING, gGameMode == GAME_MODE_COLLECT_RINGS)
            | TIME_IF(SCATTER_UP_OWN_OVER, (u16)(rings + 1) > 255);

        TIME_WALK(scatterUpOwnRuns, at, caught);
        if (gCurrentLevel != 13) {
          TIME_DIV((u16)(rings + 1), 100);
          TIME_WALK(scatterUpOwnRuns, at, caught);
          TIME_DIV(rings, 100);
          TIME_WALK(scatterUpOwnRuns, at, caught);
        }
      }
    }
#endif
    if (PLAYER_CAN_CATCH(p, ring)) {
      struct HitboxSides *sides = (struct HitboxSides *)&body->s.hitboxes[0].left;

      if (HITBOX_TOUCHES_RING(p->x >> 8, p->y >> 8, ringX, ringY, sides)) {
        CATCH_RING(ring, ringX, ringY);
        TIME_WALK_TO(0x08041A7A, scatterUpOwnRuns, at, 0);
        TIME_WALK(scatterUpOwnRuns, at, TIME_IF(SCATTER_UP_OWN_LAST, i + 1 >= SCATTERED_RINGS));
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
    TIME_WALK(scatterUpOthersRuns, at, TIME_IF(SCATTER_UP_OTHERS_TOO_SOON, ring->timer > catchable));
    if (ring->timer <= catchable) {
      u8 id;

      for (id = 0; id < MAX_PLAYERS; id++) {
#ifndef MATCHING
        struct MpPlayer *other = gMultiplayerPlayerTasks[id] != NULL ? TASK_DATA(gMultiplayerPlayerTasks[id]) : NULL;
        u8 look = other == NULL ? 0 : other->s.graphics.anim;

        if (other != NULL && gGameMode != GAME_MODE_COLLECT_RINGS)
          look -= gPlayerCharacterIdleAnims[(s8)gMultiplayerCharacters[other->unk56]];
        TIME_WALK(scatterUpOthersRuns, at,
                  TIME_IF(SCATTER_UP_OTHERS_OWN, id == SIO_ID()) | TIME_IF(SCATTER_UP_OTHERS_THERE, other != NULL)
                      | TIME_IF(SCATTER_UP_OTHERS_COLLECTING, gGameMode == GAME_MODE_COLLECT_RINGS)
                      | TIME_IF(SCATTER_UP_OTHERS_HIT, look == 19) | TIME_IF(SCATTER_UP_OTHERS_DYING, look == 21)
                      | (other == NULL ? 0
                                       : TIME_IF(SCATTER_UP_OTHERS_UNABLE, other->unk54 & 4)
                                 | TIME_ALONG(SCATTER_UP_OTHERS_ACROSS, ringX, -8, 8, other->x, other->s.hitboxes[0].left,
                                              other->s.hitboxes[0].right)
                                 | TIME_ALONG(SCATTER_UP_OTHERS_DOWN, ringY, -16, 0, other->y, other->s.hitboxes[0].top,
                                              other->s.hitboxes[0].bottom)));
#endif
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
              TIME_WALK(scatterUpOthersRuns, at, 0);
              goto next;
            }
          }
        }
        TIME_WALK(scatterUpOthersRuns, at, TIME_IF(SCATTER_UP_OTHERS_LAST, id + 1 >= MAX_PLAYERS));
      }
    }

    // the ceiling is this gravity's floor
    TIME_WALK(scatterUpFallsRuns, at, TIME_IF(SCATTER_UP_FALLS_RISING, ring->velY < 0));
    if (ring->velY < 0) {
      s32 res = sa2__sub_801F100(ringY - 16, ringX, ring->layer, -8, CODE(sa2__sub_801EC3C));
      TIME_WALK(scatterUpFallsRuns, at, TIME_IF(SCATTER_UP_FALLS_ON_CEILING, res <= 0));
      if (res <= 0) {
        ring->y -= res << 8;
        ring->velY = (ring->velY >> 2) - ring->velY;
      }
    }

    TIME_WALK(scatterUpFallsRuns, at,
              TIME_IF(SCATTER_UP_FALLS_BOUNCES_BACK, rs->flags & 1) | TIME_IF(SCATTER_UP_FALLS_FALLING, ring->velY > 0));
    if ((rs->flags & 1) && ring->velY > 0) {
      s32 res = sa2__sub_801F100(ringY, ringX, ring->layer, 8, CODE(sa2__sub_801EC3C));
      TIME_WALK(scatterUpFallsRuns, at, TIME_IF(SCATTER_UP_FALLS_ON_FLOOR, res <= 0));
      if (res <= 0) {
        ring->y += res << 8;
        ring->velY = (ring->velY >> 2) - ring->velY;
      }
    }

    ring->velY -= gravity;
    TIME_WALK(scatterUpFallsRuns, at,
              TIME_IF(SCATTER_UP_FALLS_OFF_ACROSS, !(screenX + 8 > 0 && screenX + 8 < 256))
                  | TIME_IF(SCATTER_UP_FALLS_ABOVE, screenY <= -8) | TIME_IF(SCATTER_UP_FALLS_BELOW, screenY >= 168)
                  | TIME_IF(SCATTER_UP_FALLS_LASTING, ring->timer > 31) | TIME_IF(SCATTER_UP_FALLS_BLINKS, gUnknown_03005120 & 2)
                  | TIME_IF(SCATTER_UP_FALLS_FIRST_DRAWN, !drawn) | TIME_IF(SCATTER_UP_FALLS_COPIES, s->oamBaseIndex != 0xFF));

    if (screenX + 8 > 0 && screenX + 8 < 256 && screenY > -8 && screenY < 168) {
      if (ring->timer > 31 || !(gUnknown_03005120 & 2)) {
        if (!drawn || s->oamBaseIndex == 0xFF) {
          s->oamBaseIndex = 0xFF;
          s->x = screenX;
          s->y = screenY;
          DisplaySprite(s);
          TIME_WALK(scatterUpFallsRuns, at, 0);
          drawn = 1;
        } else {
          struct OamData *first = &gOamMallocBuffer[s->oamBaseIndex];
          struct OamData *copy = OamMalloc((s->oamFlags & 0x7C0) >> 6);
          TIME_WALK(scatterUpFallsRuns, at, TIME_IF(SCATTER_UP_FALLS_FULL, iwram_end == copy), DMA3);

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
    TIME_WALK_TO(0x08041A7A, scatterUpOwnRuns, at, 0);
    TIME_WALK(scatterUpOwnRuns, at, TIME_IF(SCATTER_UP_OWN_LAST, i + 1 >= SCATTERED_RINGS));
    ring++;
  }
}

/** Task_RingsScatter_MP_Multipak, 0x08041FCC: the scattered rings of a multiplayer game, a frame on, by which way
 *  gravity pulls. */
void Task_RingsScatter_MP_Multipak(void) {
  TIME_WALK_FROM(at, 0x08041FCC);
  TIME_WALK(scatterWayRuns, at, TIME_IF(SCATTER_WAY_FLIPPED, gStageFlags & 0x80));
  if (gStageFlags & 0x80) {
    RingsScatterMultipak_FlippedGravity();
  } else {
    RingsScatterMultipak_NormalGravity();
  }
  TIME_WALK(scatterWayRuns, at, 0);
}
