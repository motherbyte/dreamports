// The spikes: pointing up, down or to a side, solid to stand beside, and a hurt for a player who lands on their
// points. Some hide in the ground and come up once every 128 frames.
#include "core.h"
#include "malloc.h"
#include "stage_objects.h"
#include "task.h"
#include "stage_goal.h"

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

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    i = 0;
    do {
      if (!GRAVITY_IS_INVERTED) {
        SpikesHurtFromAbove(s, me, spikes, PLAYER(i));
      } else {
        SpikesHurtFromBelow(s, me, spikes, PLAYER(i));
      }
    } while (++i < (s8)gUnknown_03005088);
  }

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

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spikes->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    DisplaySprite(s);
  }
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

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    i = 0;
    do {
      if (!GRAVITY_IS_INVERTED) {
        SpikesHurtFromBelow(s, me, spikes, PLAYER(i));
      } else {
        SpikesHurtFromAbove(s, me, spikes, PLAYER(i));
      }
    } while (++i < (s8)gUnknown_03005088);
  }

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

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spikes->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    DisplaySprite(s);
  }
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

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    i = 0;
    do {
      u32 res = sub_80096B0(s, worldX, worldY, PLAYER(i));
      s32 pointsLeft;

      if (res & (ON_TOP | UNDER)) {
        continue;
      }

      // the entity that points them left: its points are at the side a player at their left touches
      pointsLeft = 3;
      if (gGameMode == GAME_MODE_COLLECT_RINGS) {
        pointsLeft = 2;
      }

      if (res & AT_LEFT) {
        if (pointsLeft == me->index) {
          if (Coll_DamagePlayer(PLAYER(i))) {
            m4aSongNumStart(SE_SPIKES);
          }
        } else {
          s8 box[4] = { -(PLAYER_AT(i).unkE + 5), -(PLAYER_AT(i).unkF + 1), +(PLAYER_AT(i).unkE + 5),
                        +(PLAYER_AT(i).unkF + 1) };

          PLAYER_AT(i).x = (worldX + s->hitboxes[0].right - box[0] + 1) << 8;
        }
      } else if (res & AT_RIGHT) {
        if (pointsLeft + 1 == me->index) {
          if (Coll_DamagePlayer(PLAYER(i))) {
            m4aSongNumStart(SE_SPIKES);
          }
        } else {
          s8 box[4] = { -(PLAYER_AT(i).unkE + 5), -(PLAYER_AT(i).unkF + 1), +(PLAYER_AT(i).unkE + 5),
                        +(PLAYER_AT(i).unkF + 1) };

          PLAYER_AT(i).x = (worldX + s->hitboxes[0].left - box[2] - 1) << 8;
        }
      }
    } while (++i < (s8)gUnknown_03005088);
  }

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

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spikes->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (gGameMode != GAME_MODE_COLLECT_RINGS || (s8)me->d[0] != 0 || gUnknown_03004FE0 != 0) {
    DisplaySprite(s);
  }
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

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spikes->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  {
    bool32 shown;
    i = 0;
    do {
      if (!GRAVITY_IS_INVERTED) {
        shown = HidingSpikesHurtFromAbove(s, me, spikes, PLAYER(i), &risen);
      } else {
        shown = HidingSpikesHurtFromBelow(s, me, spikes, PLAYER(i), &risen);
      }
    } while (++i < (s8)gUnknown_03005088);

    if (shown) {
      DisplaySprite(s);
    }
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

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spikes->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  {
    bool32 shown;
    i = 0;
    do {
      if (!GRAVITY_IS_INVERTED) {
        shown = HidingSpikesHurtFromBelow(s, me, spikes, PLAYER(i), &risen);
      } else {
        shown = HidingSpikesHurtFromAbove(s, me, spikes, PLAYER(i), &risen);
      }
    } while (++i < (s8)gUnknown_03005088);

    if (shown) {
      DisplaySprite(s);
    }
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

  touched = sub_80096B0(s, worldX, worldY, p);
  spikes->touched[playerId] = touched;

  if (touched & ON_TOP) {
    if (Coll_DamagePlayer(p)) {
      m4aSongNumStart(SE_SPIKES);
      return TRUE;
    }
  }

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

  if (!(p->moveState & 0x400000)) {
    touched = sub_80096B0(s, worldX, worldY, p);
    spikes->touched[playerId] = touched;

    if (touched & UNDER) {
      if (Coll_DamagePlayer(p)) {
        m4aSongNumStart(SE_SPIKES);
        return TRUE;
      }
    }
  }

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
          p->y = (worldY + s->hitboxes[0].top - box[3]) << 8;
        } else {
          p->y = (worldY + s->hitboxes[0].bottom + box[3]) << 8;
        }

        if (Coll_DamagePlayer(p)) {
          m4aSongNumStart(SE_SPIKES);
        }
      } else {
        res = sub_80096B0(s, worldX, worldY, p);

        if (res & ON_TOP) {
          if (Coll_DamagePlayer(p)) {
            m4aSongNumStart(SE_SPIKES);
          }
        }
      }
    } else {
      res = sub_80096B0(s, worldX, worldY, p);
      spikes->touched[playerId] = res;

      if (res & ON_TOP) {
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
  VramFree(spikes->s.graphics.dest);
}
