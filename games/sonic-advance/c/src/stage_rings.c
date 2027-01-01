// The rings manager's task each frame: the rings the players touch, and every ring on the screen drawn, in C.
#include "stage_init.h"
#include "time.h"
#include "wide.h"
#include "extra_hooks.h"
#include "time_calls.h"
#include "time_stage_rings.h"

int Div(int num, int denom);
struct OamData *OamMalloc(u8 order);
extern struct OamData *iwram_end;
void CreateCollectRingEffect(s16 x, s16 y);
void CreateMagneticRing(s16 x, s16 y);
extern const u16 gPlayerCharacterIdleAnims[];

/** Where a ring sits in its region of the map, in tiles of 8 pixels from the region's corner. An x of 0xFF ends a
 *  region's list, and 0xFE is a ring already collected. */
struct RingPlace {
  /* 0x00 */ u8 x;
  /* 0x01 */ u8 y;
} __attribute__((packed));

#define RING_LIST_END 0xFF
#define RING_COLLECTED 0xFE

/** The box a player touches rings with, around its place. */
struct RingBox {
  /* 0x00 */ s8 left;
  /* 0x01 */ s8 top;
  /* 0x02 */ s8 right;
  /* 0x03 */ s8 bottom;
};

/** What the rings manager reads of another player's task in multiplayer. */
struct RingsOtherPlayer {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 filler30[0x20];
  /* 0x50 */ s16 x;
  /* 0x52 */ s16 y;
  /* 0x54 */ u16 flags;
  /* 0x56 */ u8 id;
};

#ifdef MATCHING
struct RingsSioBits {
  u16 baudRate : 2;
  u16 si : 1;
  u16 sd : 1;
  u16 id : 2;
  u16 error : 1;
  u16 enable : 1;
  u16 unused_11_8 : 4;
  u16 mode : 2;
  u16 ifEnable : 1;
  u16 unused_15 : 1;
  u16 data;
};
#define RINGS_SIO_ID (((volatile struct RingsSioBits *)0x04000128)->id)
// the player or its partner, as the original picks it
#define RINGS_PLAYER(who) (&(((who) != 0) ? gStagePartner : gStagePlayer))
#else
#define RINGS_SIO_ID ((u32)((REG_READ16(REG_SIOCNT) >> 4) & 3))
#define RINGS_PLAYER(who) (((who) != 0) ? &gStagePartner : &gStagePlayer)
#endif

// the region of 256 pixels a box's edge is in, the edge `edge` pixels from `pos` and moved by `offset`
#define REGION_OF(pos, edge, offset)                                                                                  \
  ({                                                                                                                 \
    s32 place = (pos);                                                                                               \
    s32 toEdge = (edge);                                                                                             \
    (place + toEdge + (offset)) >> 8;                                                                                \
  })
// the first word of a region's list of rings, in the table of regions that follows the map's two counts
#define RING_LIST(rings, across, regionX, regionY) (*(u32 *)((u8 *)(rings) + ((across) * (regionY)) * 4 + (regionX) * 4))
// a box at x, y touching a ring at ringX, ringY, the ring 16 pixels wide and 16 tall from its foot
#define BOX_TOUCHES_RING(x, y, ringX, ringY, box)                                                                     \
  ((((ringX) - 8 <= (x) + (box)->left && (ringX) + 8 >= (x) + (box)->left)                                           \
    || ((ringX) - 8 >= (x) + (box)->left && (x) + (box)->left + ((box)->right - (box)->left) >= (ringX) - 8))        \
   && ((((ringY) - 16 <= (y) + (box)->top && (ringY) >= (y) + (box)->top)                                            \
        || ((ringY) - 16 >= (y) + (box)->top && (y) + (box)->top + ((box)->bottom - (box)->top) >= (ringY) - 16))))

/** Task_RingsManager, 0x08007E3C to 0x08008744: the rings the player and its partner touch are collected, and those
 *  other players touch in multiplayer, then every ring on the screen is drawn, the first as the ring sprite and the
 *  rest as copies of its entry in the sprites' list, or pulled in by the magnetic shield. */
void Task_RingsManager(void) {
  struct RingsManager *mgr;
  u16 regionX, regionY;
  u32 across, down;
  u32 *rings;
  struct Sprite *s;
  u8 drawn = 0;
  s16 ringX, ringY;
  const struct SpriteDimensions *dims;
  struct RingPlace *ring;
  s8 box[4] = { -gStagePlayer.unkE, -gStagePlayer.unkF, gStagePlayer.unkE, gStagePlayer.unkF };
  s32 who = 0;

  TIME(0x08007E3C, 0x08007E6E, 0x0809B2C5, IW, IW, IW, IW, IW, IW);
  TIME(0x0809B2C4, 0x0809B2CE, 0x0809B305);
  TIME(0x0809B304, 0x0809B30E, 0x0809B311);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B311, IW, IW);
  TIME(0x0809B310, 0x0809B31C, 0x0809B31F, IW, IW);
  TIME(0x0809B31E, 0x0809B320, BACK);
  if (gStageFlags & 2) {
    TIME(0x08007E70, 0x08007E80, 0x08008745, IW);
    TIME(0x08008744, 0x08008752, BACK);
    return;
  }
  TIME(0x08007E70, 0x08007E7C, 0x08007E83u, IW);

  {
    struct StagePlayer *p;

    rings = *(u32 **)((u8 *)TASK_DATA(gCurTask) + 0x30);
    mgr = TASK_DATA(gCurTask);
    s = &mgr->s;
    TIME(0x08007E82, 0x08007E9C, 0x080034CDu, IW, IW, IW);
    UpdateSpriteAnimation(s);

    dims = s->dimensions;
    rings++;
    across = (u16)*rings++;
    down = (u16)*rings++;
    TIME(0x08007E9E, 0x08007EBC, 0x08007EBFu, IW, EW, EW);

    do {
      p = RINGS_PLAYER(who);
#ifndef MATCHING
      TIME(0x08007EBE, 0x08007EC4, who == 0 ? 0x08007ECBu : 0x08007EC7u);
      if (who != 0) TIME(0x08007EC6, 0x08007EC8, 0x08007ECBu);

      TIME(0x08007ECA, 0x08007EF2,
           REGION_OF(p->y >> 8, box[1], 0) <= REGION_OF(p->y >> 8, box[3], -16) ? 0x08007EF7u : 0x08007EF5u, IW);
      if (REGION_OF(p->y >> 8, box[1], 0) > REGION_OF(p->y >> 8, box[3], -16)) {
        TIME(0x08007EF4, 0x08007EF4, 0x080080CFu);
      } else {
        TIME(0x08007EF6, 0x08007EFA, (u32)REGION_OF(p->y >> 8, box[1], 0) < down ? 0x08007EFFu : 0x08007EFDu);
        if ((u32)REGION_OF(p->y >> 8, box[1], 0) >= down)
          TIME(0x08007EFC, 0x08007EFC, 0x080080CFu);
      }
#endif
      for (regionY = REGION_OF(p->y >> 8, box[1], 0); regionY <= REGION_OF(p->y >> 8, box[3], -16) && regionY < down;
           regionY++) {
#ifndef MATCHING
        TIME(0x08007EFE, 0x08007F26,
             REGION_OF(p->x >> 8, box[0], -8) <= REGION_OF(p->x >> 8, box[2], -8) ? 0x08007F2Bu : 0x08007F29u, IW);
        if (REGION_OF(p->x >> 8, box[0], -8) > REGION_OF(p->x >> 8, box[2], -8)) {
          TIME(0x08007F28, 0x08007F28, 0x080080ABu);
        } else {
          TIME(0x08007F2A, 0x08007F2E, (u32)REGION_OF(p->x >> 8, box[0], -8) < across ? 0x08007F33u : 0x08007F31u);
          if ((u32)REGION_OF(p->x >> 8, box[0], -8) >= across)
            TIME(0x08007F30, 0x08007F30, 0x080080ABu);
        }
#endif
        for (regionX = REGION_OF(p->x >> 8, box[0], -8);
             regionX <= REGION_OF(p->x >> 8, box[2], -8) && regionX < across; regionX++) {
          u32 offset = RING_LIST(rings, across, regionX, regionY);
          TIME(0x08007F32, 0x08007F4E, offset != 0 ? 0x08007F53u : 0x08007F51u, regionY, EW);
#ifndef MATCHING
          if (!offset) {
            TIME(0x08007F50, 0x08007F50, 0x08008089u);
          }
#endif
          if (offset) {
            ring = (struct RingPlace *)((u8 *)rings - 8 + offset);
#ifndef MATCHING
            TIME(0x08007F52, 0x08007F5C, ring->x != RING_LIST_END ? 0x08007F61u : 0x08007F5Fu, EW);
            if (ring->x == RING_LIST_END) {
              TIME(0x08007F5E, 0x08007F5E, 0x08008089u);
            } else {
              TIME(0x08007F60, 0x08007F62, 0x08007F65u);
            }
#endif

            while (ring->x != RING_LIST_END) {
              bool32 there = ring->x != RING_COLLECTED;
#ifndef MATCHING
              if (!there) {
                TIME(0x08007F64, 0x08007F66, 0x08007F69u);
                TIME(0x08007F68, 0x08007F68, 0x08008077u);
              }
#endif
              if (there) {
                ringX = ring->x * 8 + regionX * 256;
                ringY = ring->y * 8 + regionY * 256;
                TIME(0x08007F64, 0x08007F66, 0x08007F6Bu);
                TIME(0x08007F6A, 0x08007F92, (p->moveState & 0x80) ? 0x08008077u : 0x08007F95u, EW, EW, IW);

#ifndef MATCHING
                if (!(p->moveState & 0x80)) {
                  TIME(0x08007F94, 0x08007FA0, (s8)p->unk40 != 15 ? 0x08007FABu : 0x08007FA3u, IW);
                  if ((s8)p->unk40 == 15)
                    TIME(0x08007FA2, 0x08007FA8, (s16)p->unk1C != 0 ? 0x08008077u : 0x08007FABu, IW);
                }
#endif
                if (!(p->moveState & 0x80) && ((s8)p->unk40 != 15 || (s16)p->unk1C == 0)) {
#ifndef MATCHING
                  {
                    s32 px = p->x >> 8, py = p->y >> 8;
                    s32 xOk = 0, yOk = 0;
                    if (ringX - 8 <= px + box[0]) {
                      if (ringX + 8 >= px + box[0]) {
                        TIME(0x08007FAA, 0x08007FCE, 0x08007FE3u, IW);
                        xOk = 1;
                      } else if (ringX - 8 < px + box[0]) {
                        TIME(0x08007FAA, 0x08007FD2, 0x08008077u, IW);
                      } else {
                        TIME(0x08007FAA, 0x08007FD2, 0x08007FD5u, IW);
                        xOk = (px + box[0] + (box[2] - box[0]) >= ringX - 8);
                        TIME(0x08007FD4, 0x08007FE0, xOk ? 0x08007FE3u : 0x08008077u);
                      }
                    } else {
                      TIME(0x08007FAA, 0x08007FC6, 0x08007FD5u, IW);
                      xOk = (px + box[0] + (box[2] - box[0]) >= ringX - 8);
                      TIME(0x08007FD4, 0x08007FE0, xOk ? 0x08007FE3u : 0x08008077u);
                    }
                    if (xOk) {
                      if (ringY - 16 <= py + box[1]) {
                        if (ringY >= py + box[1]) {
                          TIME(0x08007FE2, 0x08008000, 0x08008015u, IW);
                          yOk = 1;
                        } else if (ringY - 16 < py + box[1]) {
                          TIME(0x08007FE2, 0x08008004, 0x08008077u, IW);
                        } else {
                          TIME(0x08007FE2, 0x08008004, 0x08008007u, IW);
                          yOk = (py + box[1] + (box[3] - box[1]) >= ringY - 16);
                          TIME(0x08008006, 0x08008012, yOk ? 0x08008015u : 0x08008077u);
                        }
                      } else {
                        TIME(0x08007FE2, 0x08007FFC, 0x08008007u, IW);
                        yOk = (py + box[1] + (box[3] - box[1]) >= ringY - 16);
                        TIME(0x08008006, 0x08008012, yOk ? 0x08008015u : 0x08008077u);
                      }
                    }
                    (void)yOk;
                  }
#endif
                  if (BOX_TOUCHES_RING(p->x >> 8, p->y >> 8, ringX, ringY, (struct RingBox *)box)) {
                    u16 before = gUnknown_03004FEC;
                    gUnknown_03004FEC = before + 1;
                    TIME(0x08008014, 0x08008026, gCurrentLevel == 13 ? 0x08008055u : 0x08008029u, IW, IW, IW);
                    // a hundred rings is a life, but on the Moon
                    if (gCurrentLevel != 13) {
#ifdef MATCHING
                      s32 hundreds = Div(gUnknown_03004FEC, 100);
                      s32 hundredsBefore = Div(before, 100);
#else
                      s32 hundreds, hundredsBefore;
                      TIME(0x08008028, 0x0800802E, 0x080997E5u, IW);
                      hundreds = Div(gUnknown_03004FEC, 100);
                      if (gba_clock_swi(0x080997E4, 6, gUnknown_03004FEC, 100, 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK);
                      TIME(0x08008030, 0x08008038, 0x080997E5u);
                      hundredsBefore = Div(before, 100);
                      if (gba_clock_swi(0x080997E4, 6, before, 100, 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK);
                      TIME(0x0800803A, 0x0800803C, hundreds == hundredsBefore ? 0x08008055u : 0x0800803Fu);
                      if (hundreds != hundredsBefore)
                        TIME(0x0800803E, 0x08008044, gGameMode != 0 ? 0x08008055u : 0x08008047u, IW);
#endif
                      if (hundreds != hundredsBefore && gGameMode == 0) {
                        u16 lives = gUnknown_03005024 + 1;
                        gUnknown_03005024 = lives;
#ifndef MATCHING
                        // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js
                        // addRings)
                        if (sa_fixes_on() && lives > 255) {
                          gUnknown_03005024 = 255;
                        }
#endif
                        // the music manager plays the extra life's tune
                        gUnknown_03005040[3] = 0x10;
                        TIME(0x08008046, 0x08008052, 0x08008055u, IW, IW, IW);
                      }
                    }

                    TIME(0x08008054, 0x0800805A, gGameMode != 6 ? 0x08008069u : 0x0800805Du, IW);
                    if (gGameMode == 6) {
                      TIME(0x0800805C, 0x08008062, gUnknown_03004FEC <= 255 ? 0x08008069u : 0x08008065u, IW);
                      if (gUnknown_03004FEC > 255) {
                        gUnknown_03004FEC = 255;
                        TIME(0x08008064, 0x08008066, 0x08008069u, IW);
                      }
                    }

                    TIME(0x08008068, 0x08008070, 0x0801E43Du);
                    CreateCollectRingEffect(ringX, ringY);
                    ring->x = RING_COLLECTED;
                    TIME(0x08008072, 0x08008074, 0x08008077u, EW);
                  }
                }
              }
              ring++;
#ifndef MATCHING
              TIME(0x08008076, 0x08008084, ring->x == RING_LIST_END ? 0x08008089u : 0x08008087u, EW, IW, IW);
              if (ring->x != RING_LIST_END) TIME(0x08008086, 0x08008086, 0x08007F65u);
#endif
            }
          }
#ifndef MATCHING
          TIME(0x08008088, 0x080080A0,
               (u16)(regionX + 1) > REGION_OF(p->x >> 8, box[2], -8) ? 0x080080ABu : 0x080080A3u);
          if ((u16)(regionX + 1) <= REGION_OF(p->x >> 8, box[2], -8)) {
            TIME(0x080080A2, 0x080080A6, (u16)(regionX + 1) >= across ? 0x080080ABu : 0x080080A9u);
            if ((u16)(regionX + 1) < across) TIME(0x080080A8, 0x080080A8, 0x08007F33u);
          }
#endif
        }
#ifndef MATCHING
        TIME(0x080080AA, 0x080080C4,
             (u16)(regionY + 1) > REGION_OF(p->y >> 8, box[3], -16) ? 0x080080CFu : 0x080080C7u);
        if ((u16)(regionY + 1) <= REGION_OF(p->y >> 8, box[3], -16)) {
          TIME(0x080080C6, 0x080080CA, (u16)(regionY + 1) >= down ? 0x080080CFu : 0x080080CDu);
          if ((u16)(regionY + 1) < down) TIME(0x080080CC, 0x080080CC, 0x08007EFFu);
        }
#endif
      }
#ifndef MATCHING
      TIME(0x080080CE, 0x080080DA, (who + 1) >= (s8)gUnknown_03005088 ? 0x080080DFu : 0x080080DDu, IW);
      if (who + 1 < (s8)gUnknown_03005088) TIME(0x080080DC, 0x080080DC, 0x08007EBFu);
#endif
    } while (++who < (s8)gUnknown_03005088);

#ifndef MATCHING
    TIME(0x080080DE, 0x080080E4, gGameMode > 1 ? 0x080080E9u : 0x080080E7u, IW);
    if (gGameMode <= 1) TIME(0x080080E6, 0x080080E6, 0x0800833Fu);
#endif

    if (gGameMode > 1) {
      u8 i;
      TIME_WALK_FROM(at, 0x080080E8);
      TIME_WALK(otherRingsRuns, at, 0);
      for (i = 0; i < 4; i++) {
        s32 id = RINGS_SIO_ID;
#ifndef MATCHING
        struct RingsOtherPlayer *who_ = gMultiplayerPlayerTasks[i] != NULL ? TASK_DATA(gMultiplayerPlayerTasks[i]) : NULL;
        s32 row = who_ == NULL ? 0 : REGION_OF(who_->y, who_->s.hitboxes[0].top, 0), firstColumn = 0;

        TIME_WALK(otherRingsRuns, at,
                  TIME_IF(OTHER_RINGS_OWN, i == id) | TIME_IF(OTHER_RINGS_THERE, who_ != NULL)
                      | TIME_IF(OTHER_RINGS_ROWS,
                                who_ != NULL && (u16)row <= REGION_OF(who_->y, who_->s.hitboxes[0].bottom, -16))
                      | TIME_IF(OTHER_RINGS_IN_ROWS, (u16)row < down));
#endif
        if (i != id && gMultiplayerPlayerTasks[i] != NULL) {
          struct RingsOtherPlayer *other = TASK_DATA(gMultiplayerPlayerTasks[i]);

          for (regionY = REGION_OF(other->y, other->s.hitboxes[0].top, 0);
               regionY <= REGION_OF(other->y, other->s.hitboxes[0].bottom, -16) && regionY < down; regionY++) {
#ifndef MATCHING
            firstColumn = (u16)REGION_OF(other->x, other->s.hitboxes[0].left, -8);
            TIME_WALK(otherRingsRuns, at,
                      TIME_IF(OTHER_RINGS_COLUMNS, firstColumn <= REGION_OF(other->x, other->s.hitboxes[0].right, -8))
                          | TIME_IF(OTHER_RINGS_IN_COLUMNS, (u32)firstColumn < across));
#endif
            for (regionX = REGION_OF(other->x, other->s.hitboxes[0].left, -8);
                 regionX <= REGION_OF(other->x, other->s.hitboxes[0].right, -8) && regionX < across; regionX++) {
              u32 offset = RING_LIST(rings, across, regionX, regionY);
              TIME_WALK(otherRingsRuns, at,
                        TIME_IF(OTHER_RINGS_LIST, offset != 0)
                            | TIME_IF(OTHER_RINGS_RING, ((struct RingPlace *)((u8 *)rings - 8 + offset))->x != RING_LIST_END),
                        regionY);
              if (offset != 0) {
                ring = (struct RingPlace *)((u8 *)rings - 8 + offset);

                while (ring->x != RING_LIST_END) {
#ifndef MATCHING
                  {
                    u8 pose = other->s.graphics.anim - (u8)gPlayerCharacterIdleAnims[(s8)gMultiplayerCharacters[other->id]];

                    ringX = ring->x * 8 + regionX * 256;
                    ringY = ring->y * 8 + regionY * 256;
                    TIME_WALK(otherRingsRuns, at,
                              TIME_IF(OTHER_RINGS_TAKEN, ring->x == RING_COLLECTED)
                                  | TIME_ALONG(OTHER_RINGS_ACROSS, ringX, -8, 8, other->x, other->s.hitboxes[0].left,
                                               other->s.hitboxes[0].right)
                                  | TIME_ALONG(OTHER_RINGS_DOWN, ringY, -16, 0, other->y, other->s.hitboxes[0].top,
                                               other->s.hitboxes[0].bottom)
                                  | TIME_IF(OTHER_RINGS_HIT, pose == 19) | TIME_IF(OTHER_RINGS_DYING, pose == 21)
                                  | TIME_IF(OTHER_RINGS_UNABLE, other->flags & 4)
                                  | TIME_IF(OTHER_RINGS_RING, ring[1].x != RING_LIST_END));
                  }
#endif
                  if (ring->x == RING_COLLECTED) {
                    ring++;
                    continue;
                  }

                  ringX = ring->x * 8 + regionX * 256;
                  ringY = ring->y * 8 + regionY * 256;
                  if (BOX_TOUCHES_RING(other->x, other->y, ringX, ringY,
                                       (struct RingBox *)&other->s.hitboxes[0].left)) {
                    u8 anim = other->s.graphics.anim;
                    u8 idle = gPlayerCharacterIdleAnims[(s8)gMultiplayerCharacters[other->id]];
                    u8 move = anim - idle;
                    // one hit or dying, and not able to collect, doesn't take it
                    if (!(move == 19 || move == 21) || !(other->flags & 4)) {
                      CreateCollectRingEffect(ringX, ringY);
                      ring->x = RING_COLLECTED;
                      TIME_WALK(otherRingsRuns, at, TIME_IF(OTHER_RINGS_RING, ring[1].x != RING_LIST_END));
                    }
                  }
                  ring++;
                }
              }
              TIME_WALK(otherRingsRuns, at,
                        TIME_IF(OTHER_RINGS_LAST_COLUMN,
                                (u16)(regionX + 1) > REGION_OF(other->x, other->s.hitboxes[0].right, -8))
                            | TIME_IF(OTHER_RINGS_OFF_COLUMNS, (u16)(regionX + 1) >= across));
            }
            TIME_WALK(otherRingsRuns, at,
                      TIME_IF(OTHER_RINGS_LAST_ROW,
                              (u16)(regionY + 1) > REGION_OF(other->y, other->s.hitboxes[0].bottom, -16))
                          | TIME_IF(OTHER_RINGS_OFF_ROWS, (u16)(regionY + 1) >= down));
          }
        }
        TIME_WALK(otherRingsRuns, at, TIME_IF(OTHER_RINGS_LAST, i + 1 >= 4));
      }
    }

    // (WIDE_*: how far past the original screen's edges the widescreen view draws the rings too, 0 with it off)
    regionY = WIDE_TOP ? (gStageCamera.y - WIDE_TOP < 0 ? 0 : (gStageCamera.y - WIDE_TOP) >> 8) : gStageCamera.y >> 8;
#ifndef MATCHING
    TIME(0x0800833E, 0x08008358, (gStagePlayer.itemEffect & 8) ? 0x0800835Du : 0x0800835Bu, IW, IW);
    if (gStagePlayer.itemEffect & 8) {
      TIME(0x0800835C, 0x08008362, gGameMode != 6 ? 0x08008367u : 0x08008365u, IW);
      if (gGameMode == 6) TIME(0x08008364, 0x08008364, 0x080085A5u);
    } else {
      TIME(0x0800835A, 0x0800835A, 0x080085A5u);
    }
#endif
    if ((gStagePlayer.itemEffect & 8) && gGameMode != 6) {
#ifndef MATCHING
      TIME(0x08008366, 0x08008374, regionY * 256 < gStageCamera.y + 160 ? 0x08008379u : 0x08008377u, IW);
      if (regionY * 256 >= gStageCamera.y + 160) {
        TIME(0x08008376, 0x08008376, 0x08008745u);
      } else {
        TIME(0x08008378, 0x0800837C, regionY < down ? 0x08008381u : 0x0800837Fu);
        if (regionY >= down) TIME(0x0800837E, 0x0800837E, 0x08008745u);
      }
#endif
      for (; regionY * 256 < gStageCamera.y + 160 + WIDE_BOTTOM && regionY < down; regionY++) {
        // an empty loop, which keeps the compiler from holding the camera's place for the whole loop, as the
        // original's code reads it again each time
        while (0)
          ;
        for (regionX = WIDE_LEFT ? (gStageCamera.x - WIDE_LEFT < 0 ? 0 : (gStageCamera.x - WIDE_LEFT) >> 8) : gStageCamera.x >> 8;
             regionX * 256 < gStageCamera.x + 240 + WIDE_RIGHT; regionX++) {
          u32 offset = RING_LIST(rings, across, regionX, regionY);
          if (regionX >= across) {
            break;
          }
#ifndef MATCHING
          if (regionX == (gStageCamera.x >> 8)) {
            TIME(0x08008380, 0x0800839A, regionX * 256 < gStageCamera.x + 240 ? 0x0800839Fu : 0x0800839Du, IW, IW);
            if (regionX * 256 >= gStageCamera.x + 240) {
              TIME(0x0800839C, 0x0800839C, 0x08008565u);
              break;
            }
            TIME(0x0800839E, 0x080083B8, regionX < across ? 0x080083BDu : 0x080083BBu, regionY, EW);
            if (regionX >= across) {
              TIME(0x080083BA, 0x080083BA, 0x08008565u);
              break;
            }
          }
          TIME(0x080083BC, 0x080083BE, offset != 0 ? 0x080083C3u : 0x080083C1u);
#endif
#ifndef MATCHING
          if (offset == 0) {
            TIME(0x080083C0, 0x080083C0, 0x08008535u);
          }
#endif
          if (offset != 0) {
            ring = (struct RingPlace *)((u8 *)rings - 8 + offset);
#ifndef MATCHING
            TIME(0x080083C2, 0x080083CE, ring->x != RING_LIST_END ? 0x080083D3u : 0x080083D1u, EW);
            if (ring->x == RING_LIST_END) {
              TIME(0x080083D0, 0x080083D0, 0x08008535u);
            } else {
              TIME(0x080083D2, 0x080083D4, 0x080083D7u);
            }
#endif
            while (ring->x != RING_LIST_END) {
              if (ring->x == RING_COLLECTED) {
                TIME(0x080083D6, 0x080083D8, 0x08008459u);
                TIME(0x08008458, 0x0800845A, 0x0800852Bu);
                ring++;
#ifndef MATCHING
                TIME(0x0800852A, 0x08008530, ring->x == RING_LIST_END ? 0x08008535u : 0x08008533u, EW);
                if (ring->x != RING_LIST_END) TIME(0x08008532, 0x08008532, 0x080083D7u);
#endif
                continue;
              }

              ringX = ring->x * 8 + regionX * 256;
              ringY = ring->y * 8 + regionY * 256;
#ifndef MATCHING
              TIME(0x080083D6, 0x080083D8, 0x080083DBu);
              TIME(0x080083DA, 0x0800840A,
                   (ringX - gStageCamera.x < -8 || (ringX - gStageCamera.x) + 8 > 256) ? 0x08008459u : 0x0800840Du,
                   EW, EW, IW);
              if (!(ringX - gStageCamera.x < -8 || (ringX - gStageCamera.x) + 8 > 256)) {
                TIME(0x0800840C, 0x0800841A, (ringY - gStageCamera.y < 0) ? 0x08008459u : 0x0800841Du, IW);
                if (ringY - gStageCamera.y >= 0)
                  TIME(0x0800841C, 0x08008420, (ringY - gStageCamera.y - 16 > 160) ? 0x08008459u : 0x08008423u);
              }
#endif
              if (ringX - gStageCamera.x < -8 - WIDE_LEFT || (ringX - gStageCamera.x) + 8 > 256 + WIDE_RIGHT
                  || ringY - gStageCamera.y < -WIDE_TOP
                  || (ringY - gStageCamera.y) - 16 > 160 + WIDE_BOTTOM) {
                TIME(0x08008458, 0x0800845A, 0x0800852Bu);
                ring++;
#ifndef MATCHING
                TIME(0x0800852A, 0x08008530, ring->x == RING_LIST_END ? 0x08008535u : 0x08008533u, EW);
                if (ring->x != RING_LIST_END) TIME(0x08008532, 0x08008532, 0x080083D7u);
#endif
                continue;
              }

              // near enough to the player, the shield pulls it in
#ifndef MATCHING
              {
                s32 px = gStagePlayer.x >> 8, py = gStagePlayer.y >> 8;
                if (ringX - 64 > px) {
                  TIME(0x08008422, 0x0800842E, 0x08008471u, IW);
                } else if (ringX + 64 < px) {
                  TIME(0x08008422, 0x08008436, 0x08008471u, IW);
                } else if (ringY - 72 > py) {
                  TIME(0x08008422, 0x08008442, 0x08008471u, IW, IW);
                } else if (ringY + 56 < py) {
                  TIME(0x08008422, 0x0800844A, 0x08008471u, IW, IW);
                } else {
                  TIME(0x08008422, 0x0800844E, 0x08008455u, IW, IW);
                }
              }
#endif
              if (ringX - 64 <= (gStagePlayer.x >> 8) && ringX + 64 >= (gStagePlayer.x >> 8)
                  && ringY - 72 <= (gStagePlayer.y >> 8) && ringY + 56 >= (gStagePlayer.y >> 8)) {
                CreateMagneticRing(ringX, ringY);
                ring->x = RING_COLLECTED;
                ring++;
                TIME(0x08008454, 0x0800845A, 0x0800852Bu, EW);
              } else {
                ring++;

#ifndef MATCHING
                TIME(0x08008470, 0x0800847A, drawn == 0 ? 0x08008483u : 0x0800847Du);
                if (drawn != 0)
                  TIME(0x0800847C, 0x08008480, s->oamBaseIndex != 0xFF ? 0x080084A7u : 0x08008483u, IW);
#endif
                if (drawn == 0 || s->oamBaseIndex == 0xFF) {
                  s->oamBaseIndex = 0xFF;
                  s->x = ringX - gStageCamera.x;
                  s->y = ringY - gStageCamera.y;
                  TIME(0x08008482, 0x080084A2, 0x08004159u, IW, IW, IW, IW, IW);
                  DisplaySprite(s);
                  TIME(0x080084A4, 0x080084A4, 0x08008521u);
                } else {
                  struct OamData *first = &gOamMallocBuffer[s->oamBaseIndex];
                  struct OamData *copy;
                  TIME(0x080084A6, 0x080084BE, 0x080047FDu, IW, IW);
                  copy = OamMalloc((s->oamFlags & 0x7C0) >> 6);
                  TIME(0x080084C0, 0x080084C8, iwram_end == copy ? 0x080084CBu : 0x080084CDu, IW);

                  if (iwram_end == copy) {
                    TIME(0x080084CA, 0x080084CA, 0x08008745u);
                    TIME(0x08008744, 0x08008752, BACK);
                    return;
                  }

                  DMA3_COPY16(first, copy, 6);
                  copy->attr1 &= 0xFE00;
                  copy->attr0 &= 0xFF00;
                  copy->attr0 += ((ringY - gStageCamera.y) - dims->offsetY) & 0xFF;
                  copy->attr1 += ((ringX - gStageCamera.x) - dims->offsetX) & 0x1FF;
                  TIME(0x080084CC, 0x0800851E, 0x08008521u, DMA3, IW, IW, IW, IW, IW, ROM, IW, IW, ROM, IW);
                }

                drawn++;
                TIME(0x08008520, 0x08008528, 0x0800852Bu);
              }
#ifndef MATCHING
              TIME(0x0800852A, 0x08008530, ring->x == RING_LIST_END ? 0x08008535u : 0x08008533u, EW);
              if (ring->x != RING_LIST_END) TIME(0x08008532, 0x08008532, 0x080083D7u);
#endif
            }
          }
#ifndef MATCHING
          TIME(0x08008534, 0x0800854A, (u16)(regionX + 1) * 256 >= gStageCamera.x + 240 ? 0x08008565u : 0x0800854Du,
               IW);
          if ((u16)(regionX + 1) * 256 < gStageCamera.x + 240) {
            TIME(0x0800854C, 0x08008560, (u16)(regionX + 1) >= across ? 0x08008565u : 0x08008563u, EW);
            if ((u16)(regionX + 1) < across) TIME(0x08008562, 0x08008562, 0x080083BDu);
          }
#endif
        }
#ifndef MATCHING
        TIME(0x08008564, 0x0800857A, (u16)(regionY + 1) * 256 < gStageCamera.y + 160 ? 0x0800857Fu : 0x0800857Du,
             IW);
        if ((u16)(regionY + 1) * 256 >= gStageCamera.y + 160) {
          TIME(0x0800857C, 0x0800857C, 0x08008745u);
        } else {
          TIME(0x0800857E, 0x08008584, (u16)(regionY + 1) >= down ? 0x08008589u : 0x08008587u);
          if ((u16)(regionY + 1) < down) TIME(0x08008586, 0x08008586, 0x08008381u);
          else TIME(0x08008588, 0x08008588, 0x08008745u);
        }
#endif
      }
    } else {
#ifndef MATCHING
      TIME(0x080085A4, 0x080085B2, regionY * 256 < gStageCamera.y + 160 ? 0x080085B7u : 0x080085B5u, IW);
      if (regionY * 256 >= gStageCamera.y + 160) {
        TIME(0x080085B4, 0x080085B4, 0x08008745u);
      } else {
        TIME(0x080085B6, 0x080085BA, regionY < down ? 0x080085BFu : 0x080085BDu);
        if (regionY >= down) TIME(0x080085BC, 0x080085BC, 0x08008745u);
      }
#endif
      for (; regionY * 256 < gStageCamera.y + 160 + WIDE_BOTTOM && regionY < down; regionY++) {
        while (0)
          ;
#ifndef MATCHING
        regionX = WIDE_LEFT ? (gStageCamera.x - WIDE_LEFT < 0 ? 0 : (gStageCamera.x - WIDE_LEFT) >> 8) : gStageCamera.x >> 8;
        TIME(0x080085BE, 0x080085C6, 0x08008707u, IW);
        TIME(0x08008706, 0x08008718, regionX * 256 >= gStageCamera.x + 240 ? 0x08008723u : 0x0800871Bu, IW);
        if (regionX * 256 < gStageCamera.x + 240) {
          TIME(0x0800871A, 0x0800871E, regionX >= across ? 0x08008723u : 0x08008721u);
          if (regionX < across) TIME(0x08008720, 0x08008720, 0x080085CDu);
        }
#endif
        for (regionX = WIDE_LEFT ? (gStageCamera.x - WIDE_LEFT < 0 ? 0 : (gStageCamera.x - WIDE_LEFT) >> 8) : gStageCamera.x >> 8;
             regionX * 256 < gStageCamera.x + 240 + WIDE_RIGHT && regionX < across; regionX++) {
          u32 offset = RING_LIST(rings, across, regionX, regionY);
#ifndef MATCHING
          TIME(0x080085CC, 0x080085E4, offset != 0 ? 0x080085E9u : 0x080085E7u, regionY, EW);
          if (offset == 0) {
            TIME(0x080085E6, 0x080085E6, 0x08008703u);
          }
#endif
          if (offset != 0) {
            ring = (struct RingPlace *)((u8 *)rings - 8 + offset);
#ifndef MATCHING
            TIME(0x080085E8, 0x080085EC, 0x080086F9u);
            TIME(0x080086F8, 0x080086FE, ring->x == RING_LIST_END ? 0x08008703u : 0x08008701u, EW);
            if (ring->x != RING_LIST_END) TIME(0x08008700, 0x08008700, 0x080085EFu);
#endif
            while (ring->x != RING_LIST_END) {
              if (ring->x == RING_COLLECTED) {
                TIME(0x080085EE, 0x080085F0, 0x0800863Bu);
                TIME(0x0800863A, 0x0800863C, 0x080086F9u);
                ring++;
#ifndef MATCHING
                TIME(0x080086F8, 0x080086FE, ring->x == RING_LIST_END ? 0x08008703u : 0x08008701u, EW);
                if (ring->x != RING_LIST_END) TIME(0x08008700, 0x08008700, 0x080085EFu);
#endif
                continue;
              }

              ringX = ring->x * 8 + regionX * 256;
              ringY = ring->y * 8 + regionY * 256;
#ifndef MATCHING
              TIME(0x080085EE, 0x080085F0, 0x080085F3u);
              TIME(0x080085F2, 0x08008622,
                   (ringX - gStageCamera.x < -8 || (ringX - gStageCamera.x) + 8 > 256) ? 0x0800863Bu : 0x08008625u,
                   EW, EW, IW);
              if (!(ringX - gStageCamera.x < -8 || (ringX - gStageCamera.x) + 8 > 256)) {
                TIME(0x08008624, 0x08008632, (ringY - gStageCamera.y < 0) ? 0x0800863Bu : 0x08008635u, IW);
                if (ringY - gStageCamera.y >= 0)
                  TIME(0x08008634, 0x08008638, (ringY - gStageCamera.y - 16 <= 160) ? 0x08008645u : 0x0800863Bu);
              }
#endif

              if (ringX - gStageCamera.x < -8 - WIDE_LEFT || (ringX - gStageCamera.x) + 8 > 256 + WIDE_RIGHT
                  || ringY - gStageCamera.y < -WIDE_TOP
                  || (ringY - gStageCamera.y) - 16 > 160 + WIDE_BOTTOM) {
                TIME(0x0800863A, 0x0800863C, 0x080086F9u);
                ring++;
              } else {
                ring++;

#ifndef MATCHING
                TIME(0x08008644, 0x0800864E, drawn == 0 ? 0x08008659u : 0x08008651u);
                if (drawn != 0)
                  TIME(0x08008650, 0x08008656, s->oamBaseIndex != 0xFF ? 0x0800867Du : 0x08008659u, IW);
#endif
                if (drawn == 0 || s->oamBaseIndex == 0xFF) {
                  s->oamBaseIndex = 0xFF;
                  s->x = ringX - gStageCamera.x;
                  s->y = ringY - gStageCamera.y;
                  TIME(0x08008658, 0x08008672, 0x08004159u, IW, IW, IW, IW, IW);
                  DisplaySprite(s);
                  TIME(0x08008674, 0x08008674, 0x080086EFu);
                } else {
                  struct OamData *first = &gOamMallocBuffer[s->oamBaseIndex];
                  struct OamData *copy;
                  TIME(0x0800867C, 0x08008694, 0x080047FDu, IW, IW);
                  copy = OamMalloc((s->oamFlags & 0x7C0) >> 6);
                  TIME(0x08008696, 0x0800869E, iwram_end == copy ? 0x08008745u : 0x080086A1u, IW);

                  if (iwram_end == copy) {
                    TIME(0x08008744, 0x08008752, BACK);
                    return;
                  }

                  DMA3_COPY16(first, copy, 6);
                  copy->attr1 &= 0xFE00;
                  copy->attr0 &= 0xFF00;
                  copy->attr0 += ((ringY - gStageCamera.y) - dims->offsetY) & 0xFF;
                  copy->attr1 += ((ringX - gStageCamera.x) - dims->offsetX) & 0x1FF;
                  TIME(0x080086A0, 0x080086EC, 0x080086EFu, DMA3, IW, IW, IW, IW, IW, ROM, IW, IW, ROM, IW);
                }

                drawn++;
                TIME(0x080086EE, 0x080086F6, 0x080086F9u);
              }
#ifndef MATCHING
              TIME(0x080086F8, 0x080086FE, ring->x == RING_LIST_END ? 0x08008703u : 0x08008701u, EW);
              if (ring->x != RING_LIST_END) TIME(0x08008700, 0x08008700, 0x080085EFu);
#endif
            }
          }
#ifndef MATCHING
          TIME(0x08008702, 0x08008718, (u16)(regionX + 1) * 256 >= gStageCamera.x + 240 ? 0x08008723u : 0x0800871Bu,
               IW);
          if ((u16)(regionX + 1) * 256 < gStageCamera.x + 240) {
            TIME(0x0800871A, 0x0800871E, (u16)(regionX + 1) >= across ? 0x08008723u : 0x08008721u);
            if ((u16)(regionX + 1) < across) TIME(0x08008720, 0x08008720, 0x080085CDu);
          }
#endif
        }
#ifndef MATCHING
        TIME(0x08008722, 0x08008738, (u16)(regionY + 1) * 256 >= gStageCamera.y + 160 ? 0x08008745u : 0x0800873Bu,
             IW);
        if ((u16)(regionY + 1) * 256 < gStageCamera.y + 160) {
          TIME(0x0800873A, 0x08008740, (u16)(regionY + 1) >= down ? 0x08008745u : 0x08008743u);
          if ((u16)(regionY + 1) < down) TIME(0x08008742, 0x08008742, 0x080085BFu);
        }
#endif
      }
    }
    TIME(0x08008744, 0x08008752, BACK);
  }
}
