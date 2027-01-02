// The spikes: pointing up, down or to a side, solid to stand beside, and a hurt for a player who lands on their
// points. Some hide in the ground and come up once every 128 frames.
#include "core.h"
#include "malloc.h"
#include "stage_objects.h"
#include "task.h"
#include "stage_goal.h"
#include "time_memcpy.h"
#include "time_objects.h"

u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_DamagePlayer(struct StagePlayer *p);

// their sprite, where their tiles always are for those that never hide, and how many tiles the others take
#define ANIM_SPIKES 454
#define VRAM_SPIKES ((void *)0x06011B00)
#define TILES_SPIKES 16
// the sound of a player hurt by them
#define SE_SPIKES 171
// the game where players collect rings against each other, where spikes come and go
#define GAME_MODE_COLLECT_RINGS 6
// what the solid check says of a player: standing on them, or under them, or against their left or right side
#define ON_TOP 0x8
#define PUSHED 0x20
#define UNDER 0x10000
#define AT_LEFT 0x20000
#define AT_RIGHT 0x40000
// what the box check says of a player whose box meets theirs
#define TOUCHING 0x80000
// a player in the air
#define IN_AIR 0x2
// the sprite turned over, left to right or top to bottom
#define X_FLIP 0x400
#define Y_FLIP 0x800
// the stage turned upside down
#define GRAVITY_IS_INVERTED (gStageFlags & 0x80)
// the stage's clock, in frames
#define gStageTime gUnknown_03005120

/** The spikes' task: their entity and sprite, and what the solid check last said of each player. */
struct Spikes {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u32 touched[2];
};

void CreateEntity_Spikes_Up(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_Spikes_Up(void);
bool32 SpikesHurtFromAbove(struct Sprite *s, struct MapEntity *me, struct Spikes *spikes, struct StagePlayer *p);
bool32 SpikesHurtFromBelow(struct Sprite *s, struct MapEntity *me, struct Spikes *spikes, struct StagePlayer *p);

/** Hidden spikes let go of a player who stood on them or pushed them. */
#define SPIKES_LET_GO(p, s, spikes, playerId)                  \
  {                                                            \
    if (((p)->moveState & ON_TOP) && (p)->unk28 == (u32)(s)) { \
      (p)->moveState &= ~ON_TOP;                               \
      (p)->moveState |= IN_AIR;                                \
    }                                                          \
                                                               \
    if ((spikes)->touched[playerId] & PUSHED) {                \
      (p)->moveState &= ~PUSHED;                               \
      (spikes)->touched[playerId] = 0;                         \
    }                                                          \
  }

// (for the console's time: the runs Task_Spikes_Up and Task_Spikes_Down share, `at` how far the second's are after the
// first's, and whether spikes of the ring-collecting game are away)
#define SPIKES_AWAY(me) (gGameMode == GAME_MODE_COLLECT_RINGS && (s8)(me)->d[0] == 0 && gUnknown_03004FE0 == 0)
#ifdef MATCHING
#define SPIKES_START_TIME(at, me) ((void)0)
#define SPIKES_PLAYER_TIME(at, i, above, callee) ((void)0)
#define SPIKES_NEXT_TIME(at, i, above) ((void)0)
#define SPIKES_LET_GO_TIME(at, me) ((void)0)
#define SPIKES_LEAVE_TIME(at) ((void)0)
#define SPIKES_DRAW_TIME(at, me) ((void)0)
#define SPIKES_RANGE_TIME(at, s) ((void)0)
#define SPIKES_END_TIME(at, from) ((void)0)
#else
#define SPIKES_START_TIME(at, me)                                                                                     \
  do {                                                                                                                \
    int collects = gGameMode == GAME_MODE_COLLECT_RINGS, back = (s8)(me)->d[0] != 0;                                  \
    TIME(0x08020160 + (at), 0x080201B0 + (at), (collects ? 0x080201B3u : 0x080201C5u) + (at), IW, IW, IW, IW, IW, EW, \
         IW, IW, IW, IW, IW, IW);                                                                                     \
    if (collects) TIME(0x080201B2 + (at), 0x080201BA + (at), (back ? 0x080201C5u : 0x080201BDu) + (at), EW);          \
    if (collects && !back)                                                                                            \
      TIME(0x080201BC + (at), 0x080201C2 + (at), (gUnknown_03004FE0 == 0 ? 0x08020225u : 0x080201C5u) + (at), IW);    \
    if (!SPIKES_AWAY(me)) TIME(0x080201C4 + (at), 0x080201C4 + (at), 0x080201C7u + (at));                             \
  } while (0)
// one player's check: `above` when it's the first of the two ways, with the stage the right way up
#define SPIKES_PLAYER_TIME(at, i, above, callee)                                                                      \
  do {                                                                                                                \
    u32 way = (above) ? 0x080201D2 + (at) : 0x08020204 + (at);                                                        \
    TIME(0x080201C6 + (at), 0x080201D0 + (at), way + 1, IW);                                                          \
    TIME(way, way + 4, (i) == 0 ? way + 9 : way + 7);                                                                 \
    if ((i) != 0) TIME(way + 6, way + 6, way + 9);                                                                    \
    TIME(way + 8, way + 16, (callee) + 1);                                                                            \
  } while (0)
#define SPIKES_NEXT_TIME(at, i, above)                                                                                \
  do {                                                                                                                \
    if (above) TIME(0x080201E4 + (at), 0x080201E4 + (at), 0x08020217u + (at));                                        \
    TIME(0x08020216 + (at), 0x08020222 + (at), ((i) + 1 < (s8)gUnknown_03005088 ? 0x080201C7u : 0x08020225u) + (at),  \
         IW);                                                                                                         \
  } while (0)
#define SPIKES_LET_GO_TIME(at, me)                                                                                    \
  do {                                                                                                                \
    int collects = gGameMode == GAME_MODE_COLLECT_RINGS, back = (s8)(me)->d[0] != 0;                                  \
    TIME(0x08020224 + (at), 0x0802022A + (at), (collects ? 0x0802022Du : 0x080202BBu) + (at), IW);                    \
    if (collects) TIME(0x0802022C + (at), 0x08020234 + (at), (back ? 0x080202BBu : 0x08020237u) + (at), EW);          \
    if (collects && !back)                                                                                            \
      TIME(0x08020236 + (at), 0x0802023C + (at), (gUnknown_03004FE0 != 0 ? 0x080202BBu : 0x0802023Fu) + (at), IW);    \
  } while (0)
#define SPIKES_RANGE_TIME(at, s)                                                                                      \
  do {                                                                                                                \
    int beside = (u16)((s)->x + 128) > 496, over = (s)->y + 128 < 0;                                                  \
    TIME(0x080202BA + (at), 0x080202C6 + (at), (beside ? 0x080202DFu : 0x080202C9u) + (at), IW);                      \
    if (!beside) TIME(0x080202C8 + (at), 0x080202D0 + (at), (over ? 0x080202DFu : 0x080202D3u) + (at), IW);           \
    if (!beside && !over)                                                                                             \
      TIME(0x080202D2 + (at), 0x080202DC + (at), ((s)->y <= 288 ? 0x080202F5u : 0x080202DFu) + (at), IW);             \
  } while (0)
#define SPIKES_LEAVE_TIME(at) TIME(0x080202DE + (at), 0x080202EA + (at), 0x08001621u, IW, EW, IW)
#define SPIKES_DRAW_TIME(at, me)                                                                                      \
  do {                                                                                                                \
    int collects = gGameMode == GAME_MODE_COLLECT_RINGS, back = (s8)(me)->d[0] != 0;                                  \
    TIME(0x080202F4 + (at), 0x080202FA + (at), (collects ? 0x080202FDu : 0x0802030Fu) + (at), IW);                    \
    if (collects) TIME(0x080202FC + (at), 0x08020304 + (at), (back ? 0x0802030Fu : 0x08020307u) + (at), EW);          \
    if (collects && !back)                                                                                            \
      TIME(0x08020306 + (at), 0x0802030C + (at), (gUnknown_03004FE0 == 0 ? 0x08020315u : 0x0802030Fu) + (at), IW);    \
    if (!SPIKES_AWAY(me)) TIME(0x0802030E + (at), 0x08020312 + (at), 0x08004159u);                                    \
  } while (0)
#define SPIKES_END_TIME(at, from)                                                                                     \
  do {                                                                                                                \
    if (from) TIME(0x080202EC + (at), 0x080202EC + (at), 0x08020315u + (at));                                         \
    TIME(0x08020314 + (at), 0x08020320 + (at), BACK);                                                                 \
  } while (0)
#endif

/** CreateEntity_Spikes_Up, 0x0801FF94: the task of spikes that point up, for their entity, and their sprite where
 *  they are in the stage. */
void CreateEntity_Spikes_Up(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Spikes_Up), sizeof(struct Spikes), 0x2000, 0, NULL);
  struct Spikes *spikes = TASK_DATA(t);
  struct Sprite *s = &spikes->s;

  spikes->touched[1] = 0;
  spikes->touched[0] = 0;

  spikes->base.regionX = regionX;
  spikes->base.regionY = regionY;
  spikes->base.me = me;
  spikes->base.meX = me->x;
  spikes->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VRAM_SPIKES;
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SPIKES;
  s->variant = 2;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** CreateEntity_Spikes_Down, 0x08020080: the task of spikes that point down, for their entity, and their sprite
 *  where they are in the stage, upside down. Unlike the others, they leave their tiles' size as it was. */
void CreateEntity_Spikes_Down(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Spikes_Down), sizeof(struct Spikes), 0x2000, 0, NULL);
  struct Spikes *spikes = TASK_DATA(t);
  struct Sprite *s = &spikes->s;

  spikes->touched[1] = 0;
  spikes->touched[0] = 0;

  spikes->base.regionX = regionX;
  spikes->base.regionY = regionY;
  spikes->base.me = me;
  spikes->base.meX = me->x;
  spikes->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VRAM_SPIKES;
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->graphics.anim = ANIM_SPIKES;
  s->variant = 2;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2) | Y_FLIP;
  UpdateSpriteAnimation(s);
}

/** Task_Spikes_Up, 0x08020160: a frame of the spikes: each player checked against them, from above or, with the
 *  stage upside down, from below, and the spikes drawn. In the ring-collecting game spikes whose entity's first
 *  number is 0 are away while the game's counter is 0, and let go of whoever stood on them. Off the screen they go. */
void Task_Spikes_Up(void) {
  struct Spikes *spikes = TASK_DATA(gCurTask);
  struct Sprite *s = &spikes->s;
  struct MapEntity *me = spikes->base.me;
  s16 worldX, worldY;
  s32 i, j;

  worldX = TO_WORLD_POS(spikes->base.meX, spikes->base.regionX);
  worldY = TO_WORLD_POS(me->y, spikes->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  SPIKES_START_TIME(0, me);

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    i = 0;
    do {
      if (!GRAVITY_IS_INVERTED) {
        SPIKES_PLAYER_TIME(0, i, 1, 0x08020D14);
        SpikesHurtFromAbove(s, me, spikes, PLAYER(i));
        SPIKES_NEXT_TIME(0, i, 1);
      } else {
        SPIKES_PLAYER_TIME(0, i, 0, 0x08020E68);
        SpikesHurtFromBelow(s, me, spikes, PLAYER(i));
        SPIKES_NEXT_TIME(0, i, 0);
      }
    } while (++i < (s8)gUnknown_03005088);
  }

  SPIKES_LET_GO_TIME(0, me);
  if (gGameMode == GAME_MODE_COLLECT_RINGS && (s8)me->d[0] == 0 && gUnknown_03004FE0 == 0) {
    j = 0;
    do {
      if (spikes->touched[j] & PUSHED) {
        PLAYER_AT(j).moveState &= ~PUSHED;
      }

      if (spikes->touched[j] & ON_TOP) {
        PLAYER_AT(j).moveState &= ~ON_TOP;
      }
    } while (++j < (s8)gUnknown_03005088);
  }

  SPIKES_RANGE_TIME(0, s);
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spikes->base.meX);
    SPIKES_LEAVE_TIME(0);
    TaskDestroy(gCurTask);
    SPIKES_END_TIME(0, 1);
    return;
  }

  SPIKES_DRAW_TIME(0, me);

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    DisplaySprite(s);
  }
  SPIKES_END_TIME(0, 0);
}

/** Task_Spikes_Down, 0x0802032C: a frame of the spikes that point down, as Task_Spikes_Up does it, the other way
 *  up: each player checked against them from below or, with the stage upside down, from above. */
void Task_Spikes_Down(void) {
  struct Spikes *spikes = TASK_DATA(gCurTask);
  struct Sprite *s = &spikes->s;
  struct MapEntity *me = spikes->base.me;
  s16 worldX, worldY;
  s32 i, j;

  worldX = TO_WORLD_POS(spikes->base.meX, spikes->base.regionX);
  worldY = TO_WORLD_POS(me->y, spikes->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  SPIKES_START_TIME(0x1CC, me);

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    i = 0;
    do {
      if (!GRAVITY_IS_INVERTED) {
        SPIKES_PLAYER_TIME(0x1CC, i, 1, 0x08020E68);
        SpikesHurtFromBelow(s, me, spikes, PLAYER(i));
        SPIKES_NEXT_TIME(0x1CC, i, 1);
      } else {
        SPIKES_PLAYER_TIME(0x1CC, i, 0, 0x08020D14);
        SpikesHurtFromAbove(s, me, spikes, PLAYER(i));
        SPIKES_NEXT_TIME(0x1CC, i, 0);
      }
    } while (++i < (s8)gUnknown_03005088);
  }

  SPIKES_LET_GO_TIME(0x1CC, me);
  if (gGameMode == GAME_MODE_COLLECT_RINGS && (s8)me->d[0] == 0 && gUnknown_03004FE0 == 0) {
    j = 0;
    do {
      if (spikes->touched[j] & PUSHED) {
        PLAYER_AT(j).moveState &= ~PUSHED;
      }

      if (spikes->touched[j] & ON_TOP) {
        PLAYER_AT(j).moveState &= ~ON_TOP;
      }
    } while (++j < (s8)gUnknown_03005088);
  }

  SPIKES_RANGE_TIME(0x1CC, s);
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spikes->base.meX);
    SPIKES_LEAVE_TIME(0x1CC);
    TaskDestroy(gCurTask);
    SPIKES_END_TIME(0x1CC, 1);
    return;
  }

  SPIKES_DRAW_TIME(0x1CC, me);

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    DisplaySprite(s);
  }
  SPIKES_END_TIME(0x1CC, 0);
}

/** CreateEntity_Spikes_Horizontal, 0x080204F8 to 0x08020500: the task of spikes that point to a side, for their
 *  entity, with tiles of their own and their sprite where they are in the stage, turned the other way for the
 *  entity that points them left. */
void CreateEntity_Spikes_Horizontal(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Spikes_Horizontal), sizeof(struct Spikes), 0x2000, 0,
                              CODE(TaskDestructor_Spikes));
  struct Spikes *spikes = TASK_DATA(t);
  struct Sprite *s = &spikes->s;

  spikes->touched[1] = 0;
  spikes->touched[0] = 0;

  spikes->base.regionX = regionX;
  spikes->base.regionY = regionY;
  spikes->base.me = me;
  spikes->base.meX = me->x;
  spikes->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SPIKES);
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SPIKES;
  s->variant = 3;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  if (gGameMode == GAME_MODE_COLLECT_RINGS) {
    if (me->index == 2) {
      s->frameFlags |= X_FLIP;
    }
  } else {
    if (me->index == 3) {
      s->frameFlags |= X_FLIP;
    }
  }
  UpdateSpriteAnimation(s);
}

// (for the console's time: a player done, and whether another comes)
#define SPIKES_SIDE_NEXT_TIME(i)                                                                             \
  TIME(0x08020818, 0x08020824, (i) + 1 >= (s8)gUnknown_03005088 ? 0x08020829u : 0x08020827u, IW);            \
  if ((i) + 1 < (s8)gUnknown_03005088) TIME(0x08020826, 0x08020826, 0x08020699u)

/** Task_Spikes_Horizontal, 0x08020614: a frame of the spikes that point to a side: solid for each player, hurting
 *  one who runs into their points, and putting one against their other side beside them. In the ring-collecting game
 *  they come and go as the spikes that point up do. Off the screen they go. */
void Task_Spikes_Horizontal(void) {
  struct Spikes *spikes = TASK_DATA(gCurTask);
  struct Sprite *s = &spikes->s;
  struct MapEntity *me = spikes->base.me;
  s16 worldX, worldY;
  s32 i, j;

  worldX = TO_WORLD_POS(spikes->base.meX, spikes->base.regionX);
  worldY = TO_WORLD_POS(me->y, spikes->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
#ifndef MATCHING
  {
    int collects = gGameMode == GAME_MODE_COLLECT_RINGS, back = (s8)me->d[0] != 0;
    TIME(0x08020614, 0x08020674, collects ? 0x08020677u : 0x0802068Bu, IW, IW, IW, IW, IW, EW, IW, IW, IW, IW, IW, IW);
    if (collects) TIME(0x08020676, 0x0802067E, back ? 0x0802068Bu : 0x08020681u, EW);
    if (collects && !back) TIME(0x08020680, 0x08020686, gUnknown_03004FE0 != 0 ? 0x0802068Bu : 0x08020689u, IW);
    if (SPIKES_AWAY(me)) TIME(0x08020688, 0x08020688, 0x08020829u);
    else TIME(0x0802068A, 0x08020696, 0x08020699u);
  }
#endif

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    i = 0;
    do {
      u32 res;
      s32 pointsLeft;

      TIME(0x08020698, 0x080206A0, i == 0 ? 0x080206A5u : 0x080206A3u);
      if (i != 0) TIME(0x080206A2, 0x080206A2, 0x080206A5u);
      TIME(0x080206A4, 0x080206AA, 0x080096B1u);
      res = sub_80096B0(s, worldX, worldY, PLAYER(i));
      TIME(0x080206AC, 0x080206B4, res & (ON_TOP | UNDER) ? 0x080206B7u : 0x080206B9u);

      if (res & (ON_TOP | UNDER)) {
        TIME(0x080206B6, 0x080206B6, 0x08020819u);
        SPIKES_SIDE_NEXT_TIME(i);
        continue;
      }

      // the entity that points them left: its points are at the side a player at their left touches
      pointsLeft = 3;
      if (gGameMode == GAME_MODE_COLLECT_RINGS) {
        pointsLeft = 2;
      }
#ifndef MATCHING
      TIME(0x080206B8, 0x080206C0, pointsLeft == 2 ? 0x080206C3u : 0x080206C5u, IW);
      if (pointsLeft == 2) TIME(0x080206C2, 0x080206C2, 0x080206C5u);
      TIME(0x080206C4, 0x080206CC, !(res & AT_LEFT) ? 0x0802076Bu : 0x080206CFu);
      if (res & AT_LEFT) {
        TIME(0x080206CE, 0x080206D4, pointsLeft == me->index ? 0x0802077Fu : 0x080206D7u, EW);
      } else {
        TIME(0x0802076A, 0x08020772, !(res & AT_RIGHT) ? 0x08020819u : 0x08020775u);
        if (res & AT_RIGHT) TIME(0x08020774, 0x0802077C, pointsLeft + 1 == me->index ? 0x0802077Fu : 0x080207A1u, EW);
      }
      if (res & AT_LEFT ? pointsLeft == me->index : (res & AT_RIGHT) && pointsLeft + 1 == me->index) {
        TIME(0x0802077E, 0x08020782, i == 0 ? 0x08020787u : 0x08020785u);
        if (i != 0) TIME(0x08020784, 0x08020784, 0x08020787u);
        TIME(0x08020786, 0x08020788, 0x0800C559u);
      }
#endif

      if (res & AT_LEFT) {
        if (pointsLeft == me->index) {
          if (Coll_DamagePlayer(PLAYER(i))) {
            TIME(0x0802078A, 0x0802078C, 0x0802078Fu);
            TIME(0x0802078E, 0x08020792, 0x080977E5u);
            m4aSongNumStart(SE_SPIKES);
            TIME(0x08020794, 0x08020794, 0x08020819u);
          } else {
            TIME(0x0802078A, 0x0802078C, 0x08020819u);
          }
        } else {
          s8 box[4] = { -(PLAYER_AT(i).unkE + 5), -(PLAYER_AT(i).unkF + 1), +(PLAYER_AT(i).unkE + 5),
                        +(PLAYER_AT(i).unkF + 1) };

          PLAYER_AT(i).x = (worldX + s->hitboxes[0].right - box[0] + 1) << 8;
        }
      } else if (res & AT_RIGHT) {
        if (pointsLeft + 1 == me->index) {
          if (Coll_DamagePlayer(PLAYER(i))) {
            TIME(0x0802078A, 0x0802078C, 0x0802078Fu);
            TIME(0x0802078E, 0x08020792, 0x080977E5u);
            m4aSongNumStart(SE_SPIKES);
            TIME(0x08020794, 0x08020794, 0x08020819u);
          } else {
            TIME(0x0802078A, 0x0802078C, 0x08020819u);
          }
        } else {
          s8 box[4] = { -(PLAYER_AT(i).unkE + 5), -(PLAYER_AT(i).unkF + 1), +(PLAYER_AT(i).unkE + 5),
                        +(PLAYER_AT(i).unkF + 1) };

          PLAYER_AT(i).x = (worldX + s->hitboxes[0].left - box[2] - 1) << 8;
        }
      }
      SPIKES_SIDE_NEXT_TIME(i);
    } while (++i < (s8)gUnknown_03005088);
  }

#ifndef MATCHING
  {
    int collects = gGameMode == GAME_MODE_COLLECT_RINGS, back = (s8)me->d[0] != 0;
    TIME(0x08020828, 0x0802082E, collects ? 0x08020831u : 0x080208B5u, IW);
    if (collects) TIME(0x08020830, 0x08020838, back ? 0x080208B5u : 0x0802083Bu, EW);
    if (collects && !back) TIME(0x0802083A, 0x08020840, gUnknown_03004FE0 != 0 ? 0x080208B5u : 0x08020843u, IW);
  }
#endif
  if (gGameMode == GAME_MODE_COLLECT_RINGS && (s8)me->d[0] == 0 && gUnknown_03004FE0 == 0) {
    j = 0;
    do {
      if (spikes->touched[j] & PUSHED) {
        PLAYER_AT(j).moveState &= ~PUSHED;
      }

      if (spikes->touched[j] & ON_TOP) {
        PLAYER_AT(j).moveState &= ~ON_TOP;
      }
    } while (++j < (s8)gUnknown_03005088);
  }

#ifndef MATCHING
  {
    int beside = (u16)(s->x + 128) > 496, over = s->y + 128 < 0;
    TIME(0x080208B4, 0x080208C2, beside ? 0x080208DBu : 0x080208C5u, IW);
    if (!beside) TIME(0x080208C4, 0x080208CC, over ? 0x080208DBu : 0x080208CFu, IW);
    if (!beside && !over) TIME(0x080208CE, 0x080208D8, s->y <= 288 ? 0x080208F1u : 0x080208DBu, IW);
  }
#endif
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spikes->base.meX);
    TIME(0x080208DA, 0x080208E8, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x080208EA, 0x080208EA, 0x08020911u);
    TIME(0x08020910, 0x0802091E, BACK);
    return;
  }

#ifndef MATCHING
  {
    int collects = gGameMode == GAME_MODE_COLLECT_RINGS, back = (s8)me->d[0] != 0;
    TIME(0x080208F0, 0x080208F6, collects ? 0x080208F9u : 0x0802090Bu, IW);
    if (collects) TIME(0x080208F8, 0x08020900, back ? 0x0802090Bu : 0x08020903u, EW);
    if (collects && !back) TIME(0x08020902, 0x08020908, gUnknown_03004FE0 == 0 ? 0x08020911u : 0x0802090Bu, IW);
    if (!SPIKES_AWAY(me)) TIME(0x0802090A, 0x0802090E, 0x08004159u);
  }
#endif

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    DisplaySprite(s);
  }
  TIME(0x08020910, 0x0802091E, BACK);
}

/** CreateEntity_Spikes_HidingUp, 0x08020928: the task of spikes that point up and hide in the ground, for their
 *  entity, with tiles of their own and their sprite where they are in the stage, with no animation until they rise. */
void CreateEntity_Spikes_HidingUp(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Spikes_HidingUp), sizeof(struct Spikes), 0x2000, 0,
                              CODE(TaskDestructor_Spikes));
  struct Spikes *spikes = TASK_DATA(t);
  struct Sprite *s = &spikes->s;

  spikes->touched[1] = 0;
  spikes->touched[0] = 0;

  spikes->base.regionX = regionX;
  spikes->base.regionY = regionY;
  spikes->base.me = me;
  spikes->base.meX = me->x;
  spikes->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SPIKES);
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->graphics.size = 0;
  s->graphics.anim = 0xFFFF;
  s->variant = 0xFF;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
}

// (for the console's time: the runs Task_Spikes_HidingUp and Task_Spikes_HidingDown share, `at` how far the second's
// are after the first's, which checks from above first, and `first` and `second` what each calls with the stage the
// right way up and upside down)
#ifdef MATCHING
#define HIDING_START_TIME(at, s) ((void)0)
#define HIDING_LEAVE_TIME(at) ((void)0)
#define HIDING_LEFT_TIME(at) ((void)0)
#define HIDING_PLAYER_TIME(at, i, first, second) ((void)0)
#define HIDING_NEXT_TIME(at, i, shown) ((void)0)
#define HIDING_END_TIME(at) ((void)0)
#define SPIKES_FREE_TIME(at, second, p, s, spikes, playerId) ((void)0)
#else
#define HIDING_START_TIME(at, s)                                                                                   \
  do {                                                                                                             \
    TIME(0x08020A1C + (at), 0x08020A72 + (at), (time_off_across((s)->x) ? 0x08020A89u : 0x08020A75u) + (at), IW,   \
         IW, IW, IW, IW, EW, IW, IW, IW, IW, IW);                                                                  \
    TIME_RANGE((s)->x, (s)->y, 0x08020A74 + (at), 0x08020A7C + (at), 1, 0x08020A7E + (at), 0x08020A86 + (at), 0,   \
               0x08020A89u + (at), 0x08020AA1u + (at));                                                            \
    if (!IS_OUT_OF_CAM_RANGE((s)->x, (s)->y)) TIME(0x08020AA0 + (at), 0x08020AA2 + (at), 0x08020AA5u + (at));      \
  } while (0)
#define HIDING_LEAVE_TIME(at) TIME(0x08020A88 + (at), 0x08020A92 + (at), 0x08001621u, IW, EW, IW)
#define HIDING_LEFT_TIME(at)                                                                                       \
  do {                                                                                                             \
    TIME(0x08020A94 + (at), 0x08020A94 + (at), 0x08020B03u + (at));                                                \
    TIME(0x08020B02 + (at), 0x08020B0C + (at), BACK);                                                              \
  } while (0)
#define HIDING_PLAYER_TIME(at, i, first, second)                                                                   \
  do {                                                                                                             \
    TIME(0x08020AA4 + (at), 0x08020AAE + (at), (GRAVITY_IS_INVERTED ? 0x08020AD5u : 0x08020AB1u) + (at), IW);      \
    if (!GRAVITY_IS_INVERTED) {                                                                                    \
      TIME_PICK(i, 0x08020AB0 + (at), 0x08020AB4 + (at));                                                          \
      TIME(0x08020AB8 + (at), 0x08020AC2 + (at), (first));                                                         \
    } else {                                                                                                       \
      TIME_PICK(i, 0x08020AD4 + (at), 0x08020AD8 + (at));                                                          \
      TIME(0x08020ADC + (at), 0x08020AE6 + (at), (second));                                                        \
    }                                                                                                              \
  } while (0)
#define HIDING_NEXT_TIME(at, i, shown)                                                                             \
  do {                                                                                                             \
    int more_ = (i) + 1 < (s8)gUnknown_03005088;                                                                   \
    if (!GRAVITY_IS_INVERTED) TIME(0x08020AC4 + (at), 0x08020AC4 + (at), 0x08020AE9u + (at));                      \
    TIME(0x08020AE8 + (at), 0x08020AF6 + (at), (more_ ? 0x08020AA5u : 0x08020AF9u) + (at), IW);                    \
    if (!more_) TIME(0x08020AF8 + (at), 0x08020AFA + (at), ((shown) ? 0x08020AFDu : 0x08020B03u) + (at));          \
    if (!more_ && (shown)) TIME(0x08020AFC + (at), 0x08020B00 + (at), 0x08004159u);                                \
  } while (0)
#define HIDING_END_TIME(at) TIME(0x08020B02 + (at), 0x08020B0C + (at), BACK)
// SPIKES_LET_GO's, told before it: from `at`, and from `second` where it looks at who pushes them, which has the
// compiler's own way there when it isn't 0x1C on
#define SPIKES_FREE_TIME(at, second, p, s, spikes, playerId)                                                       \
  do {                                                                                                             \
    int on_ = ((p)->moveState & ON_TOP) != 0, here_ = (p)->unk28 == (u32)(s);                                      \
    int pushed_ = ((spikes)->touched[playerId] & PUSHED) != 0;                                                     \
    TIME((at), (at) + 8, on_ ? (at) + 0xB : (at) + 0x1D, IW);                                                      \
    if (on_) TIME((at) + 0xA, (at) + 0xE, here_ ? (at) + 0x11 : (at) + 0x1D, IW);                                  \
    if (on_ && here_) TIME((at) + 0x10, (at) + 0x1A, (at) + 0x1D, IW);                                             \
    if ((second) != (at) + 0x1C) {                                                                                 \
      TIME((at) + 0x1C, (at) + 0x1C + (((at) & 0xFF) == 0xFA ? 4 : 2), (second) + 1);                              \
      TIME((second), (second) + 0xE, pushed_ ? (second) + 0x11 : (second) + 0x1D, IW);                             \
      if (pushed_) TIME((second) + 0x10, (second) + 0x1A, (second) + 0x1D, IW, IW, IW);                            \
    } else {                                                                                                       \
      TIME((second), (second) + 0x12, pushed_ ? (second) + 0x15 : (second) + 0x21, IW);                            \
      if (pushed_) TIME((second) + 0x14, (second) + 0x1E, (second) + 0x21, IW, IW, IW);                            \
    }                                                                                                              \
  } while (0)
#endif

/** Task_Spikes_HidingUp, 0x08020A1C: a frame of the hiding spikes that point up: off the screen they go, and
 *  otherwise each player is checked against them, from above or, with the stage upside down, from below, and they're
 *  drawn while they're out of the ground. */
void Task_Spikes_HidingUp(void) {
  bool32 risen = FALSE;
  struct Spikes *spikes = TASK_DATA(gCurTask);
  struct Sprite *s = &spikes->s;
  struct MapEntity *me = spikes->base.me;
  s16 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(spikes->base.meX, spikes->base.regionX);
  worldY = TO_WORLD_POS(me->y, spikes->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  HIDING_START_TIME(0, s);
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spikes->base.meX);
    HIDING_LEAVE_TIME(0);
    TaskDestroy(gCurTask);
    HIDING_LEFT_TIME(0);
    return;
  }

  {
    bool32 shown;
    i = 0;
    do {
      HIDING_PLAYER_TIME(0, i, 0x08020EFDu, 0x080211D9u);
      if (!GRAVITY_IS_INVERTED) {
        shown = HidingSpikesHurtFromAbove(s, me, spikes, PLAYER(i), &risen);
      } else {
        shown = HidingSpikesHurtFromBelow(s, me, spikes, PLAYER(i), &risen);
      }
      HIDING_NEXT_TIME(0, i, shown);
    } while (++i < (s8)gUnknown_03005088);

    if (shown) {
      DisplaySprite(s);
    }
    HIDING_END_TIME(0);
  }
}

/** CreateEntity_Spikes_HidingDown, 0x08020B1C: the same for hiding spikes that point down, upside down. */
void CreateEntity_Spikes_HidingDown(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Spikes_HidingDown), sizeof(struct Spikes), 0x2000, 0,
                              CODE(TaskDestructor_Spikes));
  struct Spikes *spikes = TASK_DATA(t);
  struct Sprite *s = &spikes->s;

  spikes->touched[1] = 0;
  spikes->touched[0] = 0;

  spikes->base.regionX = regionX;
  spikes->base.regionY = regionY;
  spikes->base.me = me;
  spikes->base.meX = me->x;
  spikes->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SPIKES);
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->graphics.size = 0;
  s->graphics.anim = 0xFFFF;
  s->variant = 0xFF;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2) | Y_FLIP;
}

/** Task_Spikes_HidingDown, 0x08020C14: a frame of the hiding spikes that point down, as Task_Spikes_HidingUp does
 *  it, the other way up. */
void Task_Spikes_HidingDown(void) {
  bool32 risen = FALSE;
  struct Spikes *spikes = TASK_DATA(gCurTask);
  struct Sprite *s = &spikes->s;
  struct MapEntity *me = spikes->base.me;
  s16 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(spikes->base.meX, spikes->base.regionX);
  worldY = TO_WORLD_POS(me->y, spikes->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  HIDING_START_TIME(0x1F8, s);
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spikes->base.meX);
    HIDING_LEAVE_TIME(0x1F8);
    TaskDestroy(gCurTask);
    HIDING_LEFT_TIME(0x1F8);
    return;
  }

  {
    bool32 shown;
    i = 0;
    do {
      HIDING_PLAYER_TIME(0x1F8, i, 0x080211D9u, 0x08020EFDu);
      if (!GRAVITY_IS_INVERTED) {
        shown = HidingSpikesHurtFromBelow(s, me, spikes, PLAYER(i), &risen);
      } else {
        shown = HidingSpikesHurtFromAbove(s, me, spikes, PLAYER(i), &risen);
      }
      HIDING_NEXT_TIME(0x1F8, i, shown);
    } while (++i < (s8)gUnknown_03005088);

    if (shown) {
      DisplaySprite(s);
    }
    HIDING_END_TIME(0x1F8);
  }
}

/** SpikesHurtFromAbove, 0x08020D14: the spikes solid for a player, and hurting one who stands on them, with their
 *  sound. In the ring-collecting game, spikes just back, with the counter at 30, hurt a player they come up into, put
 *  on top of them first. It says whether the player was hurt. */
bool32 SpikesHurtFromAbove(struct Sprite *s, struct MapEntity *me, struct Spikes *spikes, struct StagePlayer *p) {
  s32 playerId = p->playerId;
  s16 worldX, worldY;
  u32 touched;

  worldX = TO_WORLD_POS(spikes->base.meX, spikes->base.regionX);
  worldY = TO_WORLD_POS(me->y, spikes->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
#ifndef MATCHING
  {
    int collects = gGameMode == GAME_MODE_COLLECT_RINGS, back = (s8)me->d[0] != 0;
    TIME(0x08020D14, 0x08020D70, collects ? 0x08020D73u : 0x08020E19u, IW, IW, IW, EW, IW, IW, IW, IW, IW, IW);
    if (collects) TIME(0x08020D72, 0x08020D78, back ? 0x08020E19u : 0x08020D7Bu, EW);
    if (collects && !back) TIME(0x08020D7A, 0x08020D80, gUnknown_03004FE0 != 30 ? 0x08020E19u : 0x08020D83u, IW);
    if (collects && !back && gUnknown_03004FE0 == 30) TIME(0x08020D82, 0x08020D8C, 0x0800CE35u);
  }
#endif

  if (gGameMode == GAME_MODE_COLLECT_RINGS && (s8)me->d[0] == 0 && gUnknown_03004FE0 == 30
      && Coll_Player_Entity_Intersection(s, worldX, worldY, p) == 0x80000) {
    // the player's own box: left, top, right and bottom of where it is
    s8 box[4] = { -(p->unkE + 5), 1 - p->unkF, p->unkE + 5, p->unkF - 1 };

    if (!GRAVITY_IS_INVERTED) {
      p->y = (worldY + s->hitboxes[0].top - box[3]) << 8;
    } else {
      p->y = (worldY + s->hitboxes[0].bottom + box[3]) << 8;
    }

    if (Coll_DamagePlayer(p)) {
      m4aSongNumStart(SE_SPIKES);
      return TRUE;
    }
  }

  TIME(0x08020E18, 0x08020E2A, 0x080096B1u);
  touched = sub_80096B0(s, worldX, worldY, p);
  spikes->touched[playerId] = touched;
  TIME(0x08020E2C, 0x08020E3E, touched & ON_TOP ? 0x08020E41u : 0x08020E55u, IW);

  if (touched & ON_TOP) {
    TIME(0x08020E40, 0x08020E44, 0x0800C559u);
    if (Coll_DamagePlayer(p)) {
      TIME(0x08020E46, 0x08020E48, 0x08020E4Bu);
      TIME(0x08020E4A, 0x08020E4E, 0x080977E5u);
      m4aSongNumStart(SE_SPIKES);
      TIME(0x08020E50, 0x08020E52, 0x08020E57u);
      TIME(0x08020E56, 0x08020E64, BACK);
      return TRUE;
    }
    TIME(0x08020E46, 0x08020E48, 0x08020E55u);
  }

  TIME(0x08020E54, 0x08020E64, BACK);
  return FALSE;
}

/** SpikesHurtFromBelow, 0x08020E68: the same with the stage upside down, where the spikes hurt a player under
 *  them, unless something else holds the player. */
bool32 SpikesHurtFromBelow(struct Sprite *s, struct MapEntity *me, struct Spikes *spikes, struct StagePlayer *p) {
  s32 playerId = p->playerId;
  s16 worldX, worldY;
  u32 touched;

  worldX = TO_WORLD_POS(spikes->base.meX, spikes->base.regionX);
  worldY = TO_WORLD_POS(me->y, spikes->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  TIME(0x08020E68, 0x08020EB4, p->moveState & 0x400000 ? 0x08020EF1u : 0x08020EB7u, IW, IW, IW, EW, IW, IW, IW, IW, IW,
       IW);

  if (!(p->moveState & 0x400000)) {
    TIME(0x08020EB6, 0x08020EBE, 0x080096B1u);
    touched = sub_80096B0(s, worldX, worldY, p);
    spikes->touched[playerId] = touched;
    TIME(0x08020EC0, 0x08020ED4, touched & UNDER ? 0x08020ED7u : 0x08020EF1u, IW);

    if (touched & UNDER) {
      TIME(0x08020ED6, 0x08020EDA, 0x0800C559u);
      if (Coll_DamagePlayer(p)) {
        TIME(0x08020EDC, 0x08020EDE, 0x08020EE1u);
        TIME(0x08020EE0, 0x08020EE4, 0x080977E5u);
        m4aSongNumStart(SE_SPIKES);
        TIME(0x08020EE6, 0x08020EE8, 0x08020EF3u);
        TIME(0x08020EF2, 0x08020EFA, BACK);
        return TRUE;
      }
      TIME(0x08020EDC, 0x08020EDE, 0x08020EF1u);
    }
  }

  TIME(0x08020EF0, 0x08020EFA, BACK);
  return FALSE;
}

/** HidingSpikesHurtFromAbove, 0x08020EFC: hiding spikes that point up, by the stage's clock out of every 128
 *  frames: hidden for 60, rising for 4, up for 60, and sinking for 4. Hidden, rising or sinking, they let go of a
 *  player who stood on them or pushed them. Up, they're solid, and hurt a player who stands on them, with their
 *  sound. In the frame they come up, they hurt a player they come up into, put on top of them first, and so for the
 *  partner too once the player has seen them come up (*risen). It says whether they're to be drawn. */
bool32 HidingSpikesHurtFromAbove(struct Sprite *s, struct MapEntity *me, struct Spikes *spikes, struct StagePlayer *p,
                                 bool32 *risen) {
  s16 worldX, worldY;
  u32 frame;
  s32 playerId;

  frame = gStageTime % 128u;
  playerId = p->playerId;

  worldX = TO_WORLD_POS(spikes->base.meX, spikes->base.regionX);
  worldY = TO_WORLD_POS(me->y, spikes->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

#ifndef MATCHING
  // (the same as `frame`, as the console's stack can't move a local that a macro names)
  u32 clock = frame;
#endif

  TIME(0x08020EFC, 0x08020F5E, clock < 60 ? 0x08020F61u : 0x08020FA9u, IW, IW, IW, IW, EW, IW, IW, IW, IW, IW);
#ifndef MATCHING
  if (frame >= 60) TIME(0x08020FA8, 0x08020FAA, clock < 62 ? 0x08020FADu : 0x08020FF7u);
  if (frame >= 62) TIME(0x08020FF6, 0x08020FF8, clock < 64 ? 0x08020FFBu : 0x0802101Du);
  if (frame >= 64) TIME(0x0802101C, 0x0802101E, clock < 124 ? 0x08021023u : 0x08021021u);
  if (frame >= 124) TIME(0x08021020, 0x08021020, 0x0802111Fu);
  if (frame >= 124) TIME(0x0802111E, 0x08021122, clock < 126 ? 0x08021125u : 0x08021177u);
#endif
  if (frame < 60) {
    SPIKES_FREE_TIME(0x08020F60u, 0x08020F7Cu, p, s, spikes, playerId);
    SPIKES_LET_GO(p, s, spikes, playerId);
    TIME(0x08020F9C, 0x08020F9E, 0x080211C9u);
    TIME(0x080211C8, 0x080211D6, BACK);
    return FALSE;
  } else if (frame < 62) {
    SPIKES_FREE_TIME(0x08020FACu, 0x08020FC8u, p, s, spikes, playerId);
    SPIKES_LET_GO(p, s, spikes, playerId);
    s->graphics.anim = ANIM_SPIKES;
    s->variant = 0;
    TIME(0x08020FE8, 0x08020FF4, 0x0802116Du, IW);
    TIME(0x0802116C, 0x08021172, 0x080034CDu, IW);
    UpdateSpriteAnimation(s);
    TIME(0x08021174, 0x08021174, 0x080211C7u);
  } else if (frame < 64) {
    SPIKES_FREE_TIME(0x08020FFAu, 0x08021144u, p, s, spikes, playerId);
    SPIKES_LET_GO(p, s, spikes, playerId);
    s->graphics.anim = ANIM_SPIKES;
    s->variant = 1;
    TIME(0x08021160, 0x08021172, 0x080034CDu, IW, IW);
    UpdateSpriteAnimation(s);
    TIME(0x08021174, 0x08021174, 0x080211C7u);
  } else if (frame < 124) {
#ifdef MATCHING
    // the console's compiler keeps what the solid check says in the register it answers in
    register u32 res asm("r0");
#else
    u32 res;
#endif
    u8 variant = s->variant;
    u8 pid = p->playerId;

    TIME(0x08021022, 0x0802102E, variant != 2 ? 0x0802103Du : 0x08021031u, IW, IW);
#ifndef MATCHING
    if (variant == 2) TIME(0x08021030, 0x08021032, pid == 0 ? 0x080210E7u : 0x08021035u);
    if (variant == 2 && pid != 0) TIME(0x08021034, 0x0802103A, *risen ? 0x0802103Du : 0x080210E7u, IW);
#endif
    if (variant != 2 || (pid != 0 && *risen)) {
      TIME(0x0802103C, 0x0802103E, pid != 0 ? 0x08021047u : 0x08021041u);
      if (pid == 0) {
        *risen = TRUE;
        TIME(0x08021040, 0x08021044, 0x08021047u, IW);
      }

      s->graphics.anim = ANIM_SPIKES;
      s->variant = 2;
      TIME(0x08021046, 0x08021054, 0x080034CDu, IW, IW);
      UpdateSpriteAnimation(s);

      TIME(0x08021056, 0x08021060, 0x0800CE35u);
      if (Coll_Player_Entity_Intersection(s, worldX, worldY, p) == TOUCHING) {
        // the player's own box: left, top, right and bottom of where it is
        s8 box[4] = { -(p->unkE + 5), 1 - p->unkF, p->unkE + 5, p->unkF - 1 };

        TIME(0x08021062, 0x08021068, 0x0802106Bu);
        TIME(0x0802106A, 0x08021092, 0x0809B2C5u, IW, IW, IW, IW, IW, IW);
        TIME_MEMCPY(IW, IW, 4);
        TIME(0x08021094, 0x0802109E, GRAVITY_IS_INVERTED ? 0x080210BDu : 0x080210A1u, IW);
        if (!GRAVITY_IS_INVERTED) {
          p->y = (worldY + s->hitboxes[0].top - box[3]) << 8;
          TIME(0x080210A0, 0x080210B6, 0x080210D3u, IW, IW);
        } else {
          p->y = (worldY + s->hitboxes[0].bottom + box[3]) << 8;
          TIME(0x080210BC, 0x080210D0, 0x080210D3u, IW, IW);
        }

        TIME(0x080210D2, 0x080210D6, 0x0802110Du, IW);
        TIME(0x0802110C, 0x08021110, 0x0800C559u);
        if (Coll_DamagePlayer(p)) {
          TIME(0x08021112, 0x08021114, 0x08021117u);
          TIME(0x08021116, 0x0802111A, 0x080977E5u);
          m4aSongNumStart(SE_SPIKES);
          TIME(0x0802111C, 0x0802111C, 0x080211C7u);
        }
#ifndef MATCHING
        else {
          TIME(0x08021112, 0x08021114, 0x080211C7u);
        }
#endif
      } else {
        TIME(0x08021062, 0x08021068, 0x080210D9u);
        TIME(0x080210D8, 0x080210E2, 0x080096B1u);
        res = sub_80096B0(s, worldX, worldY, p);

        TIME(0x080210E4, 0x080210E4, 0x08021105u);
        TIME(0x08021104, 0x0802110A, (res & ON_TOP) ? 0x0802110Du : 0x080211C7u);
        if (res & ON_TOP) {
          TIME(0x0802110C, 0x08021110, 0x0800C559u);
          if (Coll_DamagePlayer(p)) {
            TIME(0x08021112, 0x08021114, 0x08021117u);
            TIME(0x08021116, 0x0802111A, 0x080977E5u);
            m4aSongNumStart(SE_SPIKES);
            TIME(0x0802111C, 0x0802111C, 0x080211C7u);
          }
#ifndef MATCHING
          else {
            TIME(0x08021112, 0x08021114, 0x080211C7u);
          }
#endif
        }
      }
    } else {
      TIME(0x080210E6, 0x080210F6, 0x080096B1u);
      res = sub_80096B0(s, worldX, worldY, p);
      spikes->touched[playerId] = res;

      TIME(0x080210F8, 0x08021102, 0x08021105u, IW);
      TIME(0x08021104, 0x0802110A, (res & ON_TOP) ? 0x0802110Du : 0x080211C7u);
      if (res & ON_TOP) {
        TIME(0x0802110C, 0x08021110, 0x0800C559u);
        if (Coll_DamagePlayer(p)) {
          TIME(0x08021112, 0x08021114, 0x08021117u);
          TIME(0x08021116, 0x0802111A, 0x080977E5u);
          m4aSongNumStart(SE_SPIKES);
          TIME(0x0802111C, 0x0802111C, 0x080211C7u);
        }
#ifndef MATCHING
        else {
          TIME(0x08021112, 0x08021114, 0x080211C7u);
        }
#endif
      }
    }
  } else if (frame < 126) {
    SPIKES_FREE_TIME(0x08021124u, 0x08021144u, p, s, spikes, playerId);
    SPIKES_LET_GO(p, s, spikes, playerId);
    s->graphics.anim = ANIM_SPIKES;
    s->variant = 1;
    TIME(0x08021160, 0x08021172, 0x080034CDu, IW, IW);
    UpdateSpriteAnimation(s);
    TIME(0x08021174, 0x08021174, 0x080211C7u);
  } else {
    SPIKES_FREE_TIME(0x08021176u, 0x08021192u, p, s, spikes, playerId);
    SPIKES_LET_GO(p, s, spikes, playerId);
    s->graphics.anim = ANIM_SPIKES;
    s->variant = 0;
    TIME(0x080211B2, 0x080211C4, 0x080034CDu, IW, IW);
    UpdateSpriteAnimation(s);
  }

  TIME(0x080211C6, 0x080211D6, BACK);
  return TRUE;
}

/** HidingSpikesHurtFromBelow, 0x080211D8: the same for hiding spikes that point down: up, they hurt a player
 *  under them, and in the frame they come up, a player they come down into, put under them first. */
bool32 HidingSpikesHurtFromBelow(struct Sprite *s, struct MapEntity *me, struct Spikes *spikes, struct StagePlayer *p,
                                 bool32 *risen) {
  s16 worldX, worldY;
  u32 frame;
  s32 playerId;

  frame = gStageTime % 128u;
  playerId = p->playerId;

  worldX = TO_WORLD_POS(spikes->base.meX, spikes->base.regionX);
  worldY = TO_WORLD_POS(me->y, spikes->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (frame < 60) {
    SPIKES_LET_GO(p, s, spikes, playerId);
    return FALSE;
  } else if (frame < 62) {
    SPIKES_LET_GO(p, s, spikes, playerId);
    s->graphics.anim = ANIM_SPIKES;
    s->variant = 0;
    UpdateSpriteAnimation(s);
  } else if (frame < 64) {
    SPIKES_LET_GO(p, s, spikes, playerId);
    s->graphics.anim = ANIM_SPIKES;
    s->variant = 1;
    UpdateSpriteAnimation(s);
  } else if (frame < 124) {
#ifdef MATCHING
    // the console's compiler keeps what the solid check says in the register it answers in
    register u32 res asm("r0");
#else
    u32 res;
#endif
    u8 variant = s->variant;
    u8 pid = p->playerId;

    if (variant != 2 || (pid != 0 && *risen)) {
      if (pid == 0) {
        *risen = TRUE;
      }

      s->graphics.anim = ANIM_SPIKES;
      s->variant = 2;
      UpdateSpriteAnimation(s);

      if (Coll_Player_Entity_Intersection(s, worldX, worldY, p) == TOUCHING) {
        // the player's own box: left, top, right and bottom of where it is
        s8 box[4] = { -(p->unkE + 5), 1 - p->unkF, p->unkE + 5, p->unkF - 1 };

        if (!GRAVITY_IS_INVERTED) {
          p->y = (worldY + s->hitboxes[0].bottom - box[1]) << 8;
        } else {
          p->y = (worldY + s->hitboxes[0].top + box[1]) << 8;
        }

        if (Coll_DamagePlayer(p)) {
          m4aSongNumStart(SE_SPIKES);
        }
      }
    } else {
      res = sub_80096B0(s, worldX, worldY, p);
      spikes->touched[playerId] = res;

      if (res & UNDER) {
        if (Coll_DamagePlayer(p)) {
          m4aSongNumStart(SE_SPIKES);
        }
      }
    }
  } else if (frame < 126) {
    SPIKES_LET_GO(p, s, spikes, playerId);
    s->graphics.anim = ANIM_SPIKES;
    s->variant = 1;
    UpdateSpriteAnimation(s);
  } else {
    SPIKES_LET_GO(p, s, spikes, playerId);
    s->graphics.anim = ANIM_SPIKES;
    s->variant = 0;
    UpdateSpriteAnimation(s);
  }

  return TRUE;
}

/** TaskDestructor_Spikes, 0x080214A8: spikes with tiles of their own gone, their tiles given back. */
void TaskDestructor_Spikes(struct Task *t) {
  struct Spikes *spikes = TASK_DATA(t);
  TIME(0x080214A8, 0x080214B6, 0x08006C35u, IW, IW);
  VramFree(spikes->s.graphics.dest);
  TIME(0x080214B8, 0x080214BA, BACK);
}
