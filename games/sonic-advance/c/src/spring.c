// The springs: the plain ones that send a player up, down, left or right, and the big and small ones on a slope that
// send a player up and to one side. Amy's hammer bounces off them higher.
#include "core.h"
#include "animation.h"
#include "malloc.h"
#include "stage_objects.h"
#include "task.h"
#include "spring.h"
#include "time_objects.h"
#include "extra_hooks.h"
#include "time_calls.h"
#include "time_spring.h"
#include "time_spring_slanted.h"
#include "time_memcpy.h"
#include "time.h"
#include "time_told.h"

u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_AmyHammer_Spring(struct Sprite *s, s16 worldX, s16 worldY, struct StagePlayer *p);
u32 Coll_Player_Spring_Sideways(struct Sprite *s, s16 worldX, s16 worldY, struct StagePlayer *p);
void PlayerLand(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);

// how fast a spring sends a player, by its entity's first number: 7.5, 9, 10.5 and 12 pixels a frame
extern const s16 gUnknown_080B84FC[4];

// the springs' sprite, the tiles it takes, and its variants: each spring's at rest, and bouncing just after
#define ANIM_SPRING 455
#define TILES_SPRING 16
#define VARIANT_UP 0
#define VARIANT_SIDEWAYS 2
#define VARIANT_BIG 4
#define VARIANT_SMALL 6
// the colours of a red spring, the first kind, and where in the sprites' colours they go
#define PALETTE_RED_SPRING 288
#define PALETTE_SLOT_SPRING 8
#define FLAGS_UPDATE_SPRITE_PALETTES 0x2
// a sprite's flags: drawn flipped either way
#define SPRITE_X_FLIP 0x400
#define SPRITE_Y_FLIP 0x800
// the sound of a spring
#define SE_SPRING 170
// the games a spring behaves differently in
#define GAME_MODE_MULTI_PLAYER 3
#define GAME_MODE_TEAM_PLAY 5
#define GAME_MODE_COLLECT_RINGS 6
// the springs' entities, by which way they face, and those of the ring-collecting game
#define IA_SPRING_LEFT 10
#define IA_SPRING_RIGHT 11
#define IA_SPRING_BIG_UPLEFT 12
#define IA_SPRING_SMALL_UPLEFT 14
#define IA_MP_SPRING_LEFT 8
#define IA_MP_SPRING_RIGHT 9
#define IA_MP_SPRING_BIG_UPLEFT 10
// a player's state: facing left, in the air, curled up, standing on an object, turning with its run, pushing, dead,
// and held by an object
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_PUSHING 0x20
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IA_OVERRIDE 0x400000
// a player's poses: running, curled up, and the two of a spring's jump
#define CHARSTATE_WALK 4
#define CHARSTATE_SPIN 5
#define CHARSTATE_SPRING 17
#define CHARSTATE_SPRING_B 21
// what the solid checks say of a player: standing on it, under it, pushing it, and beside it on its left or its right
#define ON_TOP 0x8
#define UNDER 0x10000
#define PUSHED 0x20
#define BESIDE_LEFT 0x20000
#define BESIDE_RIGHT 0x40000
// the stage turned upside down
#define GRAVITY_IS_INVERTED (gStageFlags & 0x80)
// which console of a multiplayer game this is
#define SIO_ID ((REG_READ32(REG_SIOCNT) << 26) >> 30)

// a box's sides from where its sprite is
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
// whether two boxes touch: across, then down, each with either one first
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

/** A box's four sides, from its middle. */
struct Box {
  s8 left, top, right, bottom;
};

/** A spring's task: its entity and its sprite. */
struct Spring {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
};

/** A spring on a slope's task: the same, with room for the second box its animation gives its sprite, which a player
 *  touches to be sent off. */
struct SpringDiagonal {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Hitbox reserved;
};

/** Another console's player, as far as what it's doing. */
struct MultiplayerPlayerState {
  /* 0x00 */ u8 filler0[0x5C];
  /* 0x5C */ u32 unk5C;
};

/** CreateEntity_Spring_Normal_Up, 0x08021970: the task of a spring that points up, for its entity, and its sprite where
 *  it is in the stage, red when its entity's first number doesn't say yellow. */
void CreateEntity_Spring_Normal_Up(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
#ifndef MATCHING
  TIME(0x08021970, 0x080219A0, 0x08001589u);
#endif
  struct Task *t = TaskCreate(CODE(Task_Spring_Normal_Up), sizeof(struct Spring), 0x2000, 0, CODE(TaskDestructor_Spring));
  struct Spring *spring = TASK_DATA(t);
  struct Sprite *s = &spring->s;

  spring->base.regionX = regionX;
  spring->base.regionY = regionY;
  spring->base.me = me;
  spring->base.meX = me->x;
  spring->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  TIME(0x080219A2, 0x080219E6, 0x08006B55u, IW, IW, IW, IW, EW, IW, IW, EW, IW, EW, IW, EW);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SPRING);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SPRING;
  s->variant = VARIANT_UP;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;

  TIME(0x080219E8, 0x08021A32, me->d[0] & 0x2 ? 0x08021A99u : 0x08021A35u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       EW);
  if (!(me->d[0] & 0x2)) {
    TIME(0x08021A34, 0x08021A60, 0x08021A9Fu, IW, (u32)gRefSpriteTablesFull, DMA3, IW, IW, IW, IW);
    DMA3_COPY32(&gRefSpriteTablesFull->palettes[PALETTE_RED_SPRING * sizeof(u16)], &gObjPalette[PALETTE_SLOT_SPRING * 16],
                16 * sizeof(u16));
    gFlags |= FLAGS_UPDATE_SPRITE_PALETTES;
    s->frameFlags = SPRITE_PRIORITY(2) | SPRITE_FLAG_MASK_18;
    s->palId = 1;
  } else {
    TIME(0x08021A98, 0x08021A9C, 0x08021A9Fu, IW);
    s->frameFlags = SPRITE_PRIORITY(2);
  }

  TIME(0x08021A9E, 0x08021AA2, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x08021AA4, 0x08021AB2, BACK);
}

/** Task_Spring_Normal_Up, 0x08021AB4: a frame of a spring that points up: each player checked against it, from above
 *  or, with the stage upside down, from below, its bounce started when one is sent off, and the spring drawn. Off the
 *  screen it goes. */
void Task_Spring_Normal_Up(void) {
  struct Spring *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s32 i;
  struct Task **t;
  TaskMain func;

  i = 0;
  t = &gCurTask;
  func = CODE(Task_8021BC0);
  TIME(0x08021AB4, 0x08021AD4, 0x08021AD7u, IW, IW, IW);
  do {
    bool32 res;

    if (!GRAVITY_IS_INVERTED) {
      TIME(0x08021AD6, 0x08021AE0, 0x08021AE3u, IW);
      if (i == 0) TIME(0x08021AE2, 0x08021AE6, 0x08021AEBu);
      else TIME(0x08021AE2, 0x08021AE8, 0x08021AEBu);
      TIME(0x08021AEA, 0x08021AF2, 0x08022611u);
      res = sub_8022640(s, me, spring, PLAYER(i));
      TIME(0x08021AF4, 0x08021AF4, 0x08021B1Fu);
    } else {
      TIME(0x08021AD6, 0x08021AE0, 0x08021B0Du, IW);
      if (i == 0) TIME(0x08021B0C, 0x08021B10, 0x08021B15u);
      else TIME(0x08021B0C, 0x08021B12, 0x08021B15u);
      TIME(0x08021B14, 0x08021B1C, 0x080227D5u);
      res = sub_8022804(s, me, spring, PLAYER(i));
    }

    TIME(0x08021B1E, 0x08021B20, res ? 0x08021B23u : 0x08021B2Bu);
    if (res) {
      (*t)->main = func;
      TIME(0x08021B22, 0x08021B28, 0x08021B2Bu, IW, IW);
    }
    TIME(0x08021B2A, 0x08021B36, i + 1 < (s8)gUnknown_03005088 ? 0x08021AD7u : 0x08021B39u, IW);
  } while (++i < (s8)gUnknown_03005088);

#ifndef MATCHING
  TIME(0x08021B38, 0x08021B44, (u16)(s->x + 128) > 496 ? 0x08021B5Du : 0x08021B47u, IW);
  if ((u16)(s->x + 128) <= 496) {
    TIME(0x08021B46, 0x08021B4E, s->y + 128 < 0 ? 0x08021B5Du : 0x08021B51u, IW);
    if (s->y + 128 >= 0) TIME(0x08021B50, 0x08021B5A, s->y <= 288 ? 0x08021B7Du : 0x08021B5Du, IW);
  }
#endif
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TIME(0x08021B5C, 0x08021B66, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x08021B68, 0x08021B68, 0x08021B83u);
    TIME(0x08021B82, 0x08021B8C, BACK);
    return;
  }

  TIME(0x08021B7C, 0x08021B80, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08021B82, 0x08021B8C, BACK);
}

/** Task_8021BC0, 0x08021B90: a frame of a spring that points up while it bounces: the players checked against it the
 *  same way, and once its bounce is over, the spring at rest again. */
void Task_8021BC0(void) {
  struct Spring *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s32 i;

  TIME(0x08021B90, 0x08021BA4, 0x08021BA7u, IW, IW, IW);
  i = 0;
  do {
    TIME(0x08021BA6, 0x08021BB0, GRAVITY_IS_INVERTED ? 0x08021BD9u : 0x08021BB3u, IW);
    if (!GRAVITY_IS_INVERTED) {
#ifndef MATCHING
      TIME(0x08021BB2, 0x08021BB6, i == 0 ? 0x08021BBBu : 0x08021BB9u);
      if (i != 0) TIME(0x08021BB8, 0x08021BB8, 0x08021BBBu);
      TIME(0x08021BBA, 0x08021BC2, 0x08022611u);
#endif
      sub_8022640(s, me, spring, PLAYER(i));
      TIME(0x08021BC4, 0x08021BC4, 0x08021BEBu);
    } else {
#ifndef MATCHING
      TIME(0x08021BD8, 0x08021BDC, i == 0 ? 0x08021BE1u : 0x08021BDFu);
      if (i != 0) TIME(0x08021BDE, 0x08021BDE, 0x08021BE1u);
      TIME(0x08021BE0, 0x08021BE8, 0x080227D5u);
#endif
      sub_8022804(s, me, spring, PLAYER(i));
    }
    TIME(0x08021BEA, 0x08021BF6, i + 1 < (s8)gUnknown_03005088 ? 0x08021BA7u : 0x08021BF9u, IW);
  } while (++i < (s8)gUnknown_03005088);

#ifndef MATCHING
  TIME(0x08021BF8, 0x08021C04, (u16)(s->x + 128) > 240 + 256 ? 0x08021C1Du : 0x08021C07u, IW);
  if ((u16)(s->x + 128) <= 240 + 256) {
    TIME(0x08021C06, 0x08021C0E, s->y + 128 < 0 ? 0x08021C1Du : 0x08021C11u, IW);
    if (s->y + 128 >= 0) TIME(0x08021C10, 0x08021C1A, s->y <= 160 + 128 ? 0x08021C3Du : 0x08021C1Du, IW);
  }
#endif
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TIME(0x08021C1C, 0x08021C26, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x08021C28, 0x08021C28, 0x08021C63u);
    TIME(0x08021C62, 0x08021C66, BACK);
    return;
  }

  TIME(0x08021C3C, 0x08021C40, 0x080034CDu);
  if (TOLD(UpdateSpriteAnimation(s), TIME(0x08021C42, 0x08021C46, told != 0 ? 0x08021C5Du : 0x08021C49u);) == 0) {
    s->variant = VARIANT_UP;
    TIME(0x08021C48, 0x08021C52, 0x080034CDu, IW);
    UpdateSpriteAnimation(s);
    TIME(0x08021C54, 0x08021C5A, 0x08021C5Du, IW, IW);

    gCurTask->main = CODE(Task_Spring_Normal_Up);
  }
  TIME(0x08021C5C, 0x08021C60, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08021C62, 0x08021C66, BACK);
}

/** CreateEntity_Spring_Normal_Down, 0x08021C70: the task of a spring that points down, for its entity, and its sprite,
 *  flipped, where it is in the stage. */
void CreateEntity_Spring_Normal_Down(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
#ifndef MATCHING
  TIME(0x08021C70, 0x08021CA4, 0x08001589u);
#endif
  struct Task *t = TaskCreate(CODE(Task_Spring_Normal_Down), sizeof(struct Spring), 0x2000, 0, CODE(TaskDestructor_Spring));
  struct Spring *spring = TASK_DATA(t);
  struct Sprite *s = &spring->s;

  spring->base.regionX = regionX;
  spring->base.regionY = regionY;
  spring->base.me = me;
  spring->base.meX = me->x;
  spring->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  TIME(0x08021CA6, 0x08021CEC, 0x08006B55u, IW, IW, IW, IW, EW, IW, IW, EW, IW, EW, IW, EW);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SPRING);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SPRING;
  s->variant = VARIANT_UP;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;

  s->frameFlags = SPRITE_PRIORITY(2) | SPRITE_Y_FLIP;

  TIME(0x08021CEE, 0x08021D32, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x08021D34, 0x08021D42, BACK);
}

/** Task_Spring_Normal_Down, 0x08021D64: a frame of a spring that points down: each player checked against it, from
 *  below or, with the stage upside down, from above, its bounce started when one is sent off, and the spring drawn. */
void Task_Spring_Normal_Down(void) {
  struct Spring *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s32 i;
  struct Task **t;
  TaskMain func;

  i = 0;
  t = &gCurTask;
  func = CODE(Task_8021E70);
  TIME_WALK_FROM(at, 0x08021D64);
  do {
    bool32 res;

    TIME_WALK(springDownRuns, at, TIME_IF(TIME_FIRST, i == 0) | TIME_IF(SPRING_DOWN_INVERTED, GRAVITY_IS_INVERTED));
    if (!GRAVITY_IS_INVERTED) {
      res = sub_8022804(s, me, spring, PLAYER(i));
    } else {
      res = sub_8022640(s, me, spring, PLAYER(i));
    }

    TIME_WALK(springDownRuns, at,
              TIME_IF(SPRING_DOWN_BOUNCED, res) | TIME_IF(TIME_MORE, i + 1 < (s8)gUnknown_03005088)
                  | TIME_PLACE(s->x, s->y, s->x, s->y));
    if (res) {
      (*t)->main = func;
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(springDownRuns, at, 0);
    return;
  }

  DisplaySprite(s);
  TIME_WALK(springDownRuns, at, 0);
}

/** Task_8021E70, 0x08021E40: a frame of a spring that points down while it bounces, at rest again once it's over. */
void Task_8021E70(void) {
  struct Spring *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s32 i;

  TIME(0x08021E40, 0x08021E54, 0x08021E57u, IW, IW, IW);
  i = 0;
  do {
    TIME(0x08021E56, 0x08021E60, GRAVITY_IS_INVERTED ? 0x08021E89u : 0x08021E63u, IW);
    if (!GRAVITY_IS_INVERTED) {
#ifndef MATCHING
      TIME(0x08021E62, 0x08021E66, i == 0 ? 0x08021E6Bu : 0x08021E69u);
      if (i != 0) TIME(0x08021E68, 0x08021E68, 0x08021E6Bu);
      TIME(0x08021E6A, 0x08021E72, 0x080227D5u);
#endif
      sub_8022804(s, me, spring, PLAYER(i));
      TIME(0x08021E74, 0x08021E74, 0x08021E9Bu);
    } else {
#ifndef MATCHING
      TIME(0x08021E88, 0x08021E8C, i == 0 ? 0x08021E91u : 0x08021E8Fu);
      if (i != 0) TIME(0x08021E8E, 0x08021E8E, 0x08021E91u);
      TIME(0x08021E90, 0x08021E98, 0x08022611u);
#endif
      sub_8022640(s, me, spring, PLAYER(i));
    }
    TIME(0x08021E9A, 0x08021EA6, i + 1 < (s8)gUnknown_03005088 ? 0x08021E57u : 0x08021EA9u, IW);
  } while (++i < (s8)gUnknown_03005088);

#ifndef MATCHING
  TIME(0x08021EA8, 0x08021EB4, (u16)(s->x + 128) > 240 + 256 ? 0x08021ECDu : 0x08021EB7u, IW);
  if ((u16)(s->x + 128) <= 240 + 256) {
    TIME(0x08021EB6, 0x08021EBE, s->y + 128 < 0 ? 0x08021ECDu : 0x08021EC1u, IW);
    if (s->y + 128 >= 0) TIME(0x08021EC0, 0x08021ECA, s->y <= 160 + 128 ? 0x08021EEDu : 0x08021ECDu, IW);
  }
#endif
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TIME(0x08021ECC, 0x08021ED6, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x08021ED8, 0x08021ED8, 0x08021F13u);
    TIME(0x08021F12, 0x08021F16, BACK);
    return;
  }

  TIME(0x08021EEC, 0x08021EF0, 0x080034CDu);
  if (TOLD(UpdateSpriteAnimation(s), TIME(0x08021EF2, 0x08021EF6, told != 0 ? 0x08021F0Du : 0x08021EF9u);) == 0) {
    s->variant = VARIANT_UP;
    TIME(0x08021EF8, 0x08021F02, 0x080034CDu, IW);
    UpdateSpriteAnimation(s);
    TIME(0x08021F04, 0x08021F0A, 0x08021F0Du, IW, IW);

    gCurTask->main = CODE(Task_Spring_Normal_Down);
  }
  TIME(0x08021F0C, 0x08021F10, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08021F12, 0x08021F16, BACK);
}

/** CreateEntity_Spring_Horizontal, 0x08021F20: the task of a spring that points left or right, for its entity, and its
 *  sprite where it is in the stage, flipped for one that points left. */
void CreateEntity_Spring_Horizontal(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Spring_Horizontal), sizeof(struct Spring), 0x2000, 0, CODE(TaskDestructor_Spring));
  struct Spring *spring = TASK_DATA(t);
  struct Sprite *s = &spring->s;

  spring->base.regionX = regionX;
  spring->base.regionY = regionY;
  spring->base.me = me;
  spring->base.meX = me->x;
  spring->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SPRING);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SPRING;
  s->variant = VARIANT_SIDEWAYS;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  if (gGameMode == GAME_MODE_COLLECT_RINGS) {
    if (me->index == IA_MP_SPRING_LEFT) {
      s->frameFlags = SPRITE_PRIORITY(2);
      s->frameFlags |= SPRITE_X_FLIP;
    }
  } else {
    if (me->index == IA_SPRING_LEFT) {
      s->frameFlags = SPRITE_PRIORITY(2);
      s->frameFlags |= SPRITE_X_FLIP;
    }
  }

  UpdateSpriteAnimation(s);
}

/** Task_Spring_Horizontal, 0x08022038: a frame of a spring that points left or right: each player checked against it,
 *  its bounce started when one is sent off, and the spring drawn. Off the screen it goes. */
void Task_Spring_Horizontal(void) {
  struct Spring *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s32 i;

  i = 0;
  do {
    bool32 res;

#ifndef MATCHING
    if (i == 0) {
      TIME(0x08022038, 0x08022052, 0x08022057u, IW, IW, IW);
      TIME(0x08022056, 0x0802205E, 0x080228A1u);
    } else {
      TIME(0x0802204E, 0x0802205E, 0x080228A1u);
    }
#endif
    res = sub_80228D0(s, me, spring, PLAYER(i));

    if (res) {
      gCurTask->main = CODE(Task_80220FC);
      TIME(0x08022060, 0x0802206A, 0x0802206Du, IW, IW);
    }
#ifndef MATCHING
    else {
      TIME(0x08022060, 0x08022062, 0x0802206Du);
    }
    TIME(0x0802206C, 0x08022078, i + 1 < (s8)gUnknown_03005088 ? 0x0802204Fu : 0x0802207Bu, IW);
#endif
  } while (++i < (s8)gUnknown_03005088);

  TIME(0x0802207A, 0x08022086, (u16)(s->x + 128) > 496 ? 0x0802209Fu : 0x08022089u, IW);
#ifndef MATCHING
  if ((u16)(s->x + 128) <= 496) {
    TIME(0x08022088, 0x08022090, s->y + 128 < 0 ? 0x0802209Fu : 0x08022093u, IW);
    if (s->y + 128 >= 0) TIME(0x08022092, 0x0802209C, s->y <= 288 ? 0x080220C1u : 0x0802209Fu, IW);
  }
#endif
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TIME(0x0802209E, 0x080220A8, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x080220AA, 0x080220AA, 0x080220C7u);
    TIME(0x080220C6, 0x080220CA, BACK);
    return;
  }

  TIME(0x080220C0, 0x080220C4, 0x08004159u);
  DisplaySprite(s);
  TIME(0x080220C6, 0x080220CA, BACK);
}

/** Task_80220FC, 0x080220CC: a frame of a spring that points left or right while it bounces, at rest again once it's
 *  over. */
void Task_80220FC(void) {
  struct Spring *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s32 i;

  i = 0;
  TIME_WALK_FROM(at, 0x080220CC);
  do {
    TIME_WALK(springSidewaysRuns, at, TIME_IF(TIME_FIRST, i == 0));
    sub_80228D0(s, me, spring, PLAYER(i));
    TIME_WALK(springSidewaysRuns, at,
              TIME_IF(TIME_MORE, i + 1 < (s8)gUnknown_03005088) | TIME_PLACE(s->x, s->y, s->x, s->y));
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(springSidewaysRuns, at, 0);
    return;
  }

  if (TOLD(UpdateSpriteAnimation(s), TIME_WALK(springSidewaysRuns, at, TIME_IF(SPRING_SIDEWAYS_MOVING, told))) == 0) {
    s->variant = VARIANT_SIDEWAYS;
    UpdateSpriteAnimation(s);
    TIME_WALK(springSidewaysRuns, at, 0);

    gCurTask->main = CODE(Task_Spring_Horizontal);
  }
  DisplaySprite(s);
  TIME_WALK(springSidewaysRuns, at, 0);
}

/** CreateEntity_Spring_Big_Up, 0x08022178: the task of a big spring on a slope, for its entity, and its sprite where it
 *  is in the stage, flipped for one that points up and left. */
void CreateEntity_Spring_Big_Up(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t =
      TaskCreate(CODE(Task_Spring_Big_Up), sizeof(struct SpringDiagonal), 0x2000, 0, CODE(TaskDestructor_Spring));
  struct SpringDiagonal *spring = TASK_DATA(t);
  struct Sprite *s = &spring->s;

  spring->base.regionX = regionX;
  spring->base.regionY = regionY;
  spring->base.me = me;
  spring->base.meX = me->x;
  spring->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SPRING);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SPRING;
  s->variant = VARIANT_BIG;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  if (gGameMode == GAME_MODE_COLLECT_RINGS) {
    if (me->index == IA_MP_SPRING_BIG_UPLEFT) {
      s->frameFlags = SPRITE_PRIORITY(2);
      s->frameFlags |= SPRITE_X_FLIP;
    }
  } else {
    if (me->index == IA_SPRING_BIG_UPLEFT) {
      s->frameFlags = SPRITE_PRIORITY(2);
      s->frameFlags |= SPRITE_X_FLIP;
    }
  }

  UpdateSpriteAnimation(s);
}

/** Task_Spring_Big_Up, 0x08022290: a frame of a big spring on a slope: each player checked against it, its bounce
 *  started when one is sent off, and the spring drawn. Off the screen it goes. */
void Task_Spring_Big_Up(void) {
  struct SpringDiagonal *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s32 i;

  i = 0;
  TIME(0x08022290, 0x080222A4, 0x080222A7u, IW, IW, IW);
  do {
    bool32 res;

    TIME_PICK(i, 0x080222A6, 0x080222AA);
    TIME(0x080222AE, 0x080222B6, 0x08022A85u);
    res = sub_8022AB4(s, me, spring, PLAYER(i));

    TIME(0x080222B8, 0x080222BA, res ? 0x080222BDu : 0x080222C5u);
    if (res) {
      gCurTask->main = CODE(Task_8022354);
      TIME(0x080222BC, 0x080222C2, 0x080222C5u, IW, IW);
    }
    TIME(0x080222C4, 0x080222D0, i + 1 < (s8)gUnknown_03005088 ? 0x080222A7u : 0x080222D3u, IW);
  } while (++i < (s8)gUnknown_03005088);

  TIME(0x080222D2, 0x080222DE, (u16)(s->x + 128) > 240 + 256 ? 0x080222F7u : 0x080222E1u, IW);
  TIME_RANGE(s->x, s->y, 0x080222E0, 0x080222E8, 1, 0x080222EA, 0x080222F4, 1, 0x080222F7u, 0x08022319u);
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TIME(0x080222F6, 0x08022300, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x08022302, 0x08022302, 0x0802231Fu);
    TIME(0x0802231E, 0x08022322, BACK);
    return;
  }

  TIME(0x08022318, 0x0802231C, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0802231E, 0x08022322, BACK);
}

/** Task_8022354, 0x08022324: a frame of a big spring on a slope while it bounces, at rest again once it's over. */
void Task_8022354(void) {
  struct SpringDiagonal *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s32 i;

  i = 0;
  do {
    sub_8022AB4(s, me, spring, PLAYER(i));
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (UpdateSpriteAnimation(s) == 0) {
    s->variant = VARIANT_BIG;
    UpdateSpriteAnimation(s);

    gCurTask->main = CODE(Task_Spring_Big_Up);
  }
  DisplaySprite(s);
}

/** CreateEntity_Spring_Small_Up, 0x080223D0: the task of a small spring on a slope, for its entity, and its sprite
 *  where it is in the stage, flipped for one that points up and left. */
void CreateEntity_Spring_Small_Up(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t =
      TaskCreate(CODE(Task_Spring_Small_Up), sizeof(struct SpringDiagonal), 0x2000, 0, CODE(TaskDestructor_Spring));
  struct SpringDiagonal *spring = TASK_DATA(t);
  struct Sprite *s = &spring->s;

  spring->base.regionX = regionX;
  spring->base.regionY = regionY;
  spring->base.me = me;
  spring->base.meX = me->x;
  spring->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SPRING);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SPRING;
  s->variant = VARIANT_SMALL;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  if (me->index == IA_SPRING_SMALL_UPLEFT) {
    s->frameFlags = SPRITE_PRIORITY(2);
    s->frameFlags |= SPRITE_X_FLIP;
  }

  UpdateSpriteAnimation(s);
}

/** Task_Spring_Small_Up, 0x080224D0: a frame of a small spring on a slope: each player checked against it, its bounce
 *  started when one is sent off, and the spring drawn. Off the screen it goes. */
void Task_Spring_Small_Up(void) {
  struct SpringDiagonal *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s32 i;

  i = 0;
  TIME_WALK_FROM(at, 0x080224D0);
  do {
    bool32 res;

    TIME_WALK(springSlantedRuns, at, TIME_IF(TIME_FIRST, i == 0));
    res = sub_8022E14(s, me, spring, PLAYER(i));

    TIME_WALK(springSlantedRuns, at,
              TIME_IF(SPRING_SLANTED_BOUNCED, res) | TIME_IF(TIME_MORE, i + 1 < (s8)gUnknown_03005088)
                  | TIME_PLACE(s->x, s->y, s->x, s->y));
    if (res) {
      gCurTask->main = CODE(Task_8022594);
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(springSlantedRuns, at, 0);
    return;
  }

  DisplaySprite(s);
  TIME_WALK(springSlantedRuns, at, 0);
}

/** Task_8022594, 0x08022564: a frame of a small spring on a slope while it bounces, at rest again once it's over. */
void Task_8022594(void) {
  struct SpringDiagonal *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s32 i;

  TIME(0x08022564, 0x08022578, 0x0802257Bu, IW, IW, IW);
  i = 0;
  do {
#ifndef MATCHING
    TIME(0x0802257A, 0x0802257E, i == 0 ? 0x08022583u : 0x08022581u);
    if (i != 0) TIME(0x08022580, 0x08022580, 0x08022583u);
    TIME(0x08022582, 0x0802258A, 0x08022DE5u);
#endif
    sub_8022E14(s, me, spring, PLAYER(i));
    TIME(0x0802258C, 0x08022598, i + 1 < (s8)gUnknown_03005088 ? 0x0802257Bu : 0x0802259Bu, IW);
  } while (++i < (s8)gUnknown_03005088);

#ifndef MATCHING
  TIME(0x0802259A, 0x080225A6, (u16)(s->x + 128) > 240 + 256 ? 0x080225BFu : 0x080225A9u, IW);
  if ((u16)(s->x + 128) <= 240 + 256) {
    TIME(0x080225A8, 0x080225B0, s->y + 128 < 0 ? 0x080225BFu : 0x080225B3u, IW);
    if (s->y + 128 >= 0) TIME(0x080225B2, 0x080225BC, s->y <= 160 + 128 ? 0x080225DDu : 0x080225BFu, IW);
  }
#endif
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TIME(0x080225BE, 0x080225C8, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x080225CA, 0x080225CA, 0x08022603u);
    TIME(0x08022602, 0x08022606, BACK);
    return;
  }

  TIME(0x080225DC, 0x080225E0, 0x080034CDu);
  if (TOLD(UpdateSpriteAnimation(s), TIME(0x080225E2, 0x080225E4, told != 0 ? 0x080225FDu : 0x080225E7u);) == 0) {
    s->variant = VARIANT_SMALL;
    TIME(0x080225E6, 0x080225F2, 0x080034CDu, IW);
    UpdateSpriteAnimation(s);
    TIME(0x080225F4, 0x080225FA, 0x080225FDu, IW, IW);

    gCurTask->main = CODE(Task_Spring_Small_Up);
  }
  TIME(0x080225FC, 0x08022600, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08022602, 0x08022606, BACK);
}

/** sub_8022640, 0x08022610: a spring that points up against a player: one standing on it, or hit by Amy's hammer, sent
 *  up as fast as the spring's entity says, half as fast again by the hammer, curled into a spring's jump, with the
 *  spring's bounce and sound. In a multiplayer game it works even on a player an object holds, while another
 *  console's is held too. It says whether the player was sent off. */
bool32 sub_8022640(struct Sprite *s, struct MapEntity *me, struct Spring *spring, struct StagePlayer *p) {
  bool32 hitWithHammer = FALSE;
#ifdef MATCHING
  // the register the original's compiler gave it
  register bool32 otherHeld asm("r6") = FALSE;
#else
  bool32 otherHeld = FALSE;
#endif
  s16 worldX, worldY;
  u8 i;

  worldX = TO_WORLD_POS(spring->base.meX, spring->base.regionX);
  worldY = TO_WORLD_POS(me->y, spring->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
#ifdef MATCHING
    // the same loop as below, with its jump back written out: the console's compiler keeps the table of players in
    // one register only when it isn't told this is a loop (as in itembox.c)
    i = 0;
    if (gMultiplayerPlayerTasks[0] != NULL) {
      struct Task **tasks = gMultiplayerPlayerTasks;
    next:
      if (i != SIO_ID) {
        struct MultiplayerPlayerState *mpp = TASK_DATA(tasks[i]);

        if (mpp->unk5C & 0x4) {
          otherHeld = TRUE;
        }
      }
      i++;
      asm("" ::"r"(i));
      if (i < 4 && tasks[i] != NULL) goto next;
    }
#else
    u32 at = 0x08022610, teams = TIME_IF(SPRING_ROUND_TEAM_RACE, gGameMode == GAME_MODE_MULTI_PLAYER)
        | TIME_IF(SPRING_ROUND_TEAM_HUNT, gGameMode == GAME_MODE_TEAM_PLAY);

    if (gMultiplayerPlayerTasks[0] == NULL) TIME_WALK(springRoundRuns, at, teams);
    for (i = 0; i < 4 && gMultiplayerPlayerTasks[i] != NULL; i++) {
      struct MultiplayerPlayerState *mpp = TASK_DATA(gMultiplayerPlayerTasks[i]);

      TIME_WALK(springRoundRuns, at,
                teams | TIME_IF(SPRING_ROUND_ANYONE, TRUE) | TIME_IF(SPRING_ROUND_OWN, i == SIO_ID)
                    | TIME_IF(SPRING_ROUND_HOLDS, mpp->unk5C & 0x4) | TIME_IF(SPRING_ROUND_LAST, i + 1 >= 4)
                    | TIME_IF(SPRING_ROUND_ANOTHER, i + 1 < 4 && gMultiplayerPlayerTasks[i + 1] != NULL));
      if (i != SIO_ID) {
        if (mpp->unk5C & 0x4) {
          otherHeld = TRUE;
        }
      }
    }
#endif
  }

#ifndef MATCHING
  if (gGameMode != GAME_MODE_MULTI_PLAYER && gGameMode != GAME_MODE_TEAM_PLAY) {
    TIME(0x08022610, 0x08022662, 0x08022665u, IW, IW, EW, IW, IW, IW, IW, IW, IW);
    TIME(0x08022664, 0x08022668, 0x080226B3u, IW);
  }
  TIME(0x080226B2, 0x080226BA, !(p->moveState & MOVESTATE_IA_OVERRIDE) ? 0x080226C3u : 0x080226BDu);
  if (p->moveState & MOVESTATE_IA_OVERRIDE) {
    TIME(0x080226BC, 0x080226BE, otherHeld ? 0x080226C3u : 0x080226C1u);
    if (!otherHeld) TIME(0x080226C0, 0x080226C0, 0x080227C3u);
  }
#endif
  if (!(p->moveState & MOVESTATE_IA_OVERRIDE) || otherHeld) {
    TIME(0x080226C2, 0x080226D8, 0x080096B1u);
    if (!(sub_80096B0(s, worldX, worldY, p) & ON_TOP)) {
#ifdef MATCHING
      asm("" ::"r"((s32)worldX));
#endif
      TIME(0x080226DA, 0x080226E0, 0x080226E3u);
      TIME(0x080226E2, 0x080226EC, 0x0800A769u);
      hitWithHammer = Coll_AmyHammer_Spring(s, worldX, worldY, p);

      TIME(0x080226EE, 0x080226F2, hitWithHammer ? 0x080226F5u : 0x080227C3u);
      if (!hitWithHammer) {
        TIME(0x080227C2, 0x080227D0, BACK);
        return FALSE;
      }
    }

    if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
      p->unk1C = 2;
    }

    PlayerLand(p);

    p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    p->moveState |= MOVESTATE_IN_AIR;
    p->moveState &= ~MOVESTATE_100;
    p->unk3D = 0;

    if ((s8)me->d[0] >= 4) {
      p->speedAirY = -(me->d[1] << 4);
    } else {
      p->speedAirY = -(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
    }

    if (hitWithHammer) {
      // half as fast again
      s16 speed = (p->speedAirY >> 1);
      speed += p->speedAirY;
      p->speedAirY = speed;
    }

    // the body's animation starts again in both ways, which the console's compiler joins into one
    if ((s8)me->d[0] & 0x1) {
      Player_TransitionCancelFlyingAndBoost(p);
      p->unk40 = CHARSTATE_SPRING_B;
      p->bodySprite->s.prevVariant = 0xFF;
    } else {
      Player_TransitionCancelFlyingAndBoost(p);
      p->unk40 = CHARSTATE_SPRING;
      p->bodySprite->s.prevVariant = 0xFF;
    }

    s->variant = VARIANT_UP + 1;
    s->prevVariant = 0xFF;

    PlayerSetHeight(p, 14);
    p->unkE = 6;
    p->unkF = 14;

#ifndef MATCHING
    // (declared where it's called, so the file's other twins are built as they were)
    void sa_trick_spring(struct StagePlayer *p, int d0);
    sa_trick_spring(p, me->d[0]);
#endif
    m4aSongNumStart(SE_SPRING);

    return TRUE;
  }

  TIME(0x080227C2, 0x080227D0, BACK);
  return FALSE;
}

/** sub_8022804, 0x080227D4: a spring that points down against a player: one who hits it from below sent down as fast as
 *  the spring's entity says, with the spring's bounce and sound, and one who stands on it or pushes it landed. It says
 *  whether the player was sent off. */
bool32 sub_8022804(struct Sprite *s, struct MapEntity *me, struct Spring *spring, struct StagePlayer *p) {
  s16 worldX, worldY;
  u32 collRes;

  worldX = TO_WORLD_POS(spring->base.meX, spring->base.regionX);
  worldY = TO_WORLD_POS(me->y, spring->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK_FROM(at, 0x080227D4);
  TIME_WALK(springUnderRuns, at, 0);
  collRes = sub_80096B0(s, worldX, worldY, p);
  TIME_WALK(springUnderRuns, at,
            TIME_IF(SPRING_UNDER_UNDER, collRes & UNDER) | TIME_IF(SPRING_UNDER_MULTI, gGameMode == GAME_MODE_MULTI_PLAYER)
                | TIME_IF(SPRING_UNDER_TEAM_PLAY, gGameMode == GAME_MODE_TEAM_PLAY)
                | TIME_IF(SPRING_UNDER_OWN_SPEED, (s8)me->d[0] >= 4)
                | TIME_IF(SPRING_UNDER_TOUCHED, collRes & (PUSHED | ON_TOP)));
  if (collRes & UNDER) {
    if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
      p->unk1C = 2;
    }

    p->moveState |= MOVESTATE_IN_AIR;
    p->moveState &= ~MOVESTATE_100;
    p->unk3D = 0;

    if ((s8)me->d[0] >= 4) {
      p->speedAirY = +(me->d[1] << 4);
    } else {
      p->speedAirY = +(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
    }

    s->variant = VARIANT_UP + 1;
    s->prevVariant = 0xFF;

#ifndef MATCHING
    // (declared where it's called, so the file's other twins are built as they were)
    void sa_trick_spring(struct StagePlayer *p, int d0);
    sa_trick_spring(p, me->d[0]);
#endif
    m4aSongNumStart(SE_SPRING);
    TIME_WALK(springUnderRuns, at, 0);

    return TRUE;
  } else if (collRes & (PUSHED | ON_TOP)) {
    PlayerLand(p);
    TIME_WALK(springUnderRuns, at, 0);
  }

  return FALSE;
}

/** sub_80228D0, 0x080228A0: a spring that points left or right against a player: one who runs into its face sent off
 *  that way as fast as the spring's entity says, running or still curled up, with the spring's bounce and sound, and
 *  one who runs into its back landed, and stopped against it while pushing it. It says whether the player was sent
 *  off. */
bool32 sub_80228D0(struct Sprite *s, struct MapEntity *me, struct Spring *spring, struct StagePlayer *p) {
  s16 worldX, worldY;
  u32 collRes;
  s32 iaIndex;

  worldX = TO_WORLD_POS(spring->base.meX, spring->base.regionX);
  worldY = TO_WORLD_POS(me->y, spring->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME(0x080228A0, 0x080228E6, 0x0800A851u, IW, IW, EW, IW, IW, IW, IW, IW);
  collRes = Coll_Player_Spring_Sideways(s, worldX, worldY, p);
  TIME(0x080228E8, 0x080228F2, (collRes & BESIDE_LEFT) ? 0x080228F5u : 0x080229A3u);
  if (collRes & BESIDE_LEFT) {
    iaIndex = IA_SPRING_LEFT;
    if (gGameMode == GAME_MODE_COLLECT_RINGS) {
      iaIndex = IA_MP_SPRING_LEFT;
    }
    TIME(0x080228F4, 0x080228FC, gGameMode == GAME_MODE_COLLECT_RINGS ? 0x080228FFu : 0x08022901u, IW);
#ifndef MATCHING
    if (gGameMode == GAME_MODE_COLLECT_RINGS) TIME(0x080228FE, 0x080228FE, 0x08022901u);
#endif
    TIME(0x08022900, 0x08022904, iaIndex == me->index ? 0x08022907u : 0x08022987u, EW);

    if (iaIndex == me->index) {
#ifndef MATCHING
      if (gGameMode == GAME_MODE_MULTI_PLAYER) TIME(0x08022906, 0x08022908, 0x0802290Fu);
      else TIME(0x08022906, 0x0802290C, gGameMode == GAME_MODE_TEAM_PLAY ? 0x0802290Fu : 0x08022913u);
#endif
      if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
        p->unk1C = 2;
        TIME(0x0802290E, 0x08022910, 0x08022913u, IW);
      }
      TIME(0x08022912, 0x0802291A, (s8)me->d[0] >= 4 ? 0x0802291Du : 0x08022935u, EW, EW);

      if ((s8)me->d[0] >= 4) {
        p->speedAirX = -(me->d[1] << 4);
        p->speedGroundX = -(me->d[1] << 4);
        TIME(0x0802291C, 0x08022928, 0x08022951u, EW, IW, EW);
      } else {
        p->speedAirX = -(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
        p->speedGroundX = -(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
        TIME(0x08022934, 0x0802294E, 0x08022951u, ROM, IW, EW, ROM);
      }
      TIME(0x08022950, 0x08022958, 0x08046CB9u, IW);
#ifndef MATCHING
      sa_boost_spring(p);
#endif

      Player_TransitionCancelFlyingAndBoost(p);

      TIME(0x0802295A, 0x08022962, (p->moveState & MOVESTATE_SPIN_ATTACK) ? 0x08022965u : 0x08022975u, IW);
      if (p->moveState & MOVESTATE_SPIN_ATTACK) {
        p->unk40 = CHARSTATE_SPIN;
        TIME(0x08022964, 0x0802296C, 0x0802297Bu, IW);
      } else {
        p->unk40 = CHARSTATE_WALK;
        TIME(0x08022974, 0x08022978, 0x0802297Bu, IW);
      }

      p->unk14 = 0;
      p->moveState |= MOVESTATE_FACING_LEFT;
      TIME(0x0802297A, 0x08022984, 0x08022A33u, IW, IW);

      s->variant = VARIANT_SIDEWAYS + 1;
      s->prevVariant = 0xFF;
      TIME(0x08022A32, 0x08022A46, 0x080977E5u, IW, IW, IW);
#ifndef MATCHING
      // (declared where it's called, so the file's other twins are built as they were)
      void sa_trick_spring(struct StagePlayer *p, int d0);
      sa_trick_spring(p, me->d[0]);
#endif
      m4aSongNumStart(SE_SPRING);

      TIME(0x08022A48, 0x08022A4A, 0x08022A77u);
      TIME(0x08022A76, 0x08022A80, BACK);
      return TRUE;
    } else {
      TIME(0x08022986, 0x0802298A, 0x08042815u);
      PlayerLand(p);

      TIME(0x0802298C, 0x08022992, (collRes & PUSHED) ? 0x08022995u : 0x08022A75u);
      if (!(collRes & PUSHED)) {
        TIME(0x08022A74, 0x08022A80, BACK);
        return FALSE;
      }

      p->moveState |= MOVESTATE_PUSHING;
      p->speedAirX = 0;
      p->speedGroundX = 0;
      TIME(0x08022994, 0x080229A0, 0x08022A65u, IW, IW, IW, IW);
    }
  } else {
    TIME(0x080229A2, 0x080229AA, (collRes & BESIDE_RIGHT) ? 0x080229ADu : 0x08022A75u);
    if (!(collRes & BESIDE_RIGHT)) {
      TIME(0x08022A74, 0x08022A80, BACK);
      return FALSE;
    }

    iaIndex = IA_SPRING_RIGHT;
    if (gGameMode == GAME_MODE_COLLECT_RINGS) {
      iaIndex = IA_MP_SPRING_RIGHT;
    }
    TIME(0x080229AC, 0x080229B4, gGameMode == GAME_MODE_COLLECT_RINGS ? 0x080229B7u : 0x080229B9u, IW);
#ifndef MATCHING
    if (gGameMode == GAME_MODE_COLLECT_RINGS) TIME(0x080229B6, 0x080229B6, 0x080229B9u);
#endif
    TIME(0x080229B8, 0x080229BC, iaIndex == me->index ? 0x080229BFu : 0x08022A4Du, EW);

    if (iaIndex == me->index) {
#ifndef MATCHING
      if (gGameMode == GAME_MODE_MULTI_PLAYER) TIME(0x080229BE, 0x080229C0, 0x080229C7u);
      else TIME(0x080229BE, 0x080229C4, gGameMode == GAME_MODE_TEAM_PLAY ? 0x080229C7u : 0x080229CBu);
#endif
      if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
        p->unk1C = 2;
        TIME(0x080229C6, 0x080229C8, 0x080229CBu, IW);
      }
      TIME(0x080229CA, 0x080229D2, (s8)me->d[0] >= 4 ? 0x080229D5u : 0x080229E5u, EW, EW);

      if ((s8)me->d[0] >= 4) {
        p->speedAirX = +(me->d[1] << 4);
        p->speedGroundX = +(me->d[1] << 4);
        TIME(0x080229D4, 0x080229DE, 0x080229FFu, EW, IW, EW);
      } else {
        p->speedAirX = +(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
        p->speedGroundX = +(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
        TIME(0x080229E4, 0x080229FC, 0x080229FFu, ROM, IW, EW, ROM);
      }
      TIME(0x080229FE, 0x08022A04, 0x08046CB9u, IW);
#ifndef MATCHING
      sa_boost_spring(p);
#endif

      Player_TransitionCancelFlyingAndBoost(p);

      TIME(0x08022A06, 0x08022A0E, (p->moveState & MOVESTATE_SPIN_ATTACK) ? 0x08022A11u : 0x08022A21u, IW);
      if (p->moveState & MOVESTATE_SPIN_ATTACK) {
        p->unk40 = CHARSTATE_SPIN;
        TIME(0x08022A10, 0x08022A18, 0x08022A27u, IW);
      } else {
        p->unk40 = CHARSTATE_WALK;
        TIME(0x08022A20, 0x08022A24, 0x08022A27u, IW);
      }

      p->unk14 = 0;
      p->moveState &= ~MOVESTATE_FACING_LEFT;

      s->variant = VARIANT_SIDEWAYS + 1;
      s->prevVariant = 0xFF;
      TIME(0x08022A26, 0x08022A46, 0x080977E5u, IW, IW, IW, IW, IW);
#ifndef MATCHING
      // (declared where it's called, so the file's other twins are built as they were)
      void sa_trick_spring(struct StagePlayer *p, int d0);
      sa_trick_spring(p, me->d[0]);
#endif
      m4aSongNumStart(SE_SPRING);

      TIME(0x08022A48, 0x08022A4A, 0x08022A77u);
      TIME(0x08022A76, 0x08022A80, BACK);
      return TRUE;
    } else {
      TIME(0x08022A4C, 0x08022A50, 0x08042815u);
      PlayerLand(p);

      TIME(0x08022A52, 0x08022A58, (collRes & PUSHED) ? 0x08022A5Bu : 0x08022A75u);
      if (!(collRes & PUSHED)) {
        TIME(0x08022A74, 0x08022A80, BACK);
        return FALSE;
      }

      p->moveState |= MOVESTATE_PUSHING;
      p->speedAirX = 0;
      p->speedGroundX = 0;
      TIME(0x08022A5A, 0x08022A62, 0x08022A65u, IW, IW, IW, IW);
    }
  }

  TIME(0x08022A64, 0x08022A6A, 0x08045139u);
  PlayerSetHeight(p, 14);
  p->unkE = 6;
  p->unkF = 14;

  TIME(0x08022A6C, 0x08022A80, BACK, IW, IW);
  return FALSE;
}

// what the two springs to one side ask of a player, for the clock: whether the boxes touch, where the player is, and the
// game and the spring they're in
#define SLANTED_TIME(N)                                                                                                \
  TIME_IF(N##_DEAD, p->moveState & MOVESTATE_DEAD) | TIME_IF(N##_HAMMER, hitWithHammer)                                \
      | TIME_IF(N##_AFTER, worldX + s->hitboxes[1].left > (p->x >> 8) + (s8)box[0])                                    \
      | TIME_IF(N##_REACHES, worldX + s->hitboxes[1].right >= (p->x >> 8) + (s8)box[0])                                \
      | TIME_IF(N##_LEVEL, worldX + s->hitboxes[1].left >= (p->x >> 8) + (s8)box[0])                                   \
      | TIME_IF(N##_MEETS, (p->x >> 8) + (s8)box[2] >= worldX + s->hitboxes[1].left)                                   \
      | TIME_IF(N##_BELOW, worldY + s->hitboxes[1].top > (p->y >> 8) + (s8)box[1])                                     \
      | TIME_IF(N##_REACHES_DOWN, worldY + s->hitboxes[1].bottom >= (p->y >> 8) + (s8)box[1])                          \
      | TIME_IF(N##_LEVEL_DOWN, worldY + s->hitboxes[1].top >= (p->y >> 8) + (s8)box[1])                               \
      | TIME_IF(N##_MEETS_DOWN, (p->y >> 8) + (s8)box[3] >= worldY + s->hitboxes[1].top)                               \
      | TIME_IF(N##_NOT_LEFT, worldX - ((p->x >> 8) + 20) <= 0) | TIME_IF(N##_NOT_RIGHT, worldX - (p->x >> 8) + 20 >= 0) \
      | TIME_IF(N##_MULTI, gGameMode == GAME_MODE_MULTI_PLAYER) | TIME_IF(N##_TEAM_PLAY, gGameMode == GAME_MODE_TEAM_PLAY) \
      | TIME_IF(N##_OWN_SPEED, (s8)me->d[0] >= 4) | TIME_IF(N##_INVERTED, GRAVITY_IS_INVERTED)                         \
      | TIME_IF(N##_ODD, me->d[0] & 1)

/** sub_8022AB4, 0x08022A84: a big spring on a slope against a player who is alive: one who touches its second box, or
 *  hits it with Amy's hammer, sent up and off the way it points as fast as the spring's entity says, half as fast again
 *  by the hammer and down with the stage upside down, curled into a spring's jump, with the spring's bounce and sound.
 *  One who touches it from behind finds it solid. It says whether the player was sent off. */
bool32 sub_8022AB4(struct Sprite *s, struct MapEntity *me, struct SpringDiagonal *spring, struct StagePlayer *p) {
  // the player's own box: left, top, right and bottom of where it is
  u8 box[4] = { -(p->unkE + 6), -(p->unkF + 1), +(p->unkE + 6), +(p->unkF + 1) };
  s16 worldX, worldY;
  bool32 hitWithHammer;
  s32 iaIndex;

  TIME_WALK_FROM(at, 0x08022A84);
  TIME_WALK(springBigRuns, at, 0);
  TIME_MEMCPY(IW, IW, 4);
  worldX = TO_WORLD_POS(spring->base.meX, spring->base.regionX);
  worldY = TO_WORLD_POS(me->y, spring->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK(springBigRuns, at, TIME_IF(SPRING_BIG_DEAD, p->moveState & MOVESTATE_DEAD));
  if (p->moveState & MOVESTATE_DEAD) {
    return FALSE;
  }

  hitWithHammer = Coll_AmyHammer_Spring(s, worldX, worldY, p);
  TIME_WALK(springBigRuns, at,
            SLANTED_TIME(SPRING_BIG) | TIME_IF(SPRING_BIG_HUNT, gGameMode == GAME_MODE_COLLECT_RINGS)
                | TIME_IF(SPRING_BIG_OTHER,
                          me->index != (gGameMode == GAME_MODE_COLLECT_RINGS ? IA_MP_SPRING_BIG_UPLEFT : IA_SPRING_BIG_UPLEFT)));

  // the sprite's second box is the one its task keeps just after it
  if (hitWithHammer
      || BOXES_TOUCH(worldX, worldY, s->hitboxes[1], p->x >> 8, p->y >> 8, (*((struct Box *)&box)))) {
    iaIndex = IA_SPRING_BIG_UPLEFT;

    p->moveState &= ~MOVESTATE_SPIN_ATTACK;
    p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;

    if (gGameMode == GAME_MODE_COLLECT_RINGS) {
      iaIndex = IA_MP_SPRING_BIG_UPLEFT;
    }

    if ((iaIndex == me->index) && (hitWithHammer || (worldX - ({ (p->x >> 8) + 20; })) > 0)) {
      if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
        p->unk1C = 2;
      }

      p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      p->moveState |= MOVESTATE_IN_AIR;
      p->moveState &= ~MOVESTATE_100;
      p->unk3D = 0;

      if ((s8)me->d[0] >= 4) {
        p->speedAirY = -(me->d[1] << 4);
        p->speedAirX = -(me->d[1] << 4);
      } else {
        p->speedAirY = -(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
        p->speedAirX = -(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
      }

      if (hitWithHammer) {
        // half as fast again
        p->speedAirX = p->speedAirX + (p->speedAirX >> 1);
        p->speedAirY = p->speedAirY + (p->speedAirY >> 1);
      }

      if (GRAVITY_IS_INVERTED) {
        p->speedAirY = -p->speedAirY;
      }

      if ((s8)me->d[0] & 0x1) {
        Player_TransitionCancelFlyingAndBoost(p);
        TIME_WALK(springBigRuns, at, 0);
        p->unk40 = CHARSTATE_SPRING_B;
      } else {
        Player_TransitionCancelFlyingAndBoost(p);
        TIME_WALK(springBigRuns, at, 0);
        p->unk40 = CHARSTATE_SPRING;
      }

      p->bodySprite->s.prevVariant = 0xFF;
      s->variant = VARIANT_BIG + 1;
      PlayerSetHeight(p, 14);
      TIME_WALK(springBigRuns, at, 0);
      p->unkE = 6;
      p->unkF = 14;
#ifndef MATCHING
      // (declared where it's called, so the file's other twins are built as they were)
      void sa_trick_spring(struct StagePlayer *p, int d0);
      sa_trick_spring(p, me->d[0]);
#endif
      m4aSongNumStart(SE_SPRING);
      TIME_WALK(springBigRuns, at, 0);

      return TRUE;
    } else if (hitWithHammer || worldX - (p->x >> 8) + 20 < 0) {
      if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
        p->unk1C = 2;
      }

      p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      p->moveState |= MOVESTATE_IN_AIR;
      p->moveState &= ~MOVESTATE_100;
      p->unk3D = 0;

      if ((s8)me->d[0] >= 4) {
        p->speedAirY = -(me->d[1] << 4);
        p->speedAirX = +(me->d[1] << 4);
      } else {
        p->speedAirY = -(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
        p->speedAirX = +(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
      }

      if (hitWithHammer) {
        // half as fast again
        p->speedAirX = p->speedAirX + (p->speedAirX >> 1);
        p->speedAirY = p->speedAirY + (p->speedAirY >> 1);
      }

      if (GRAVITY_IS_INVERTED) {
        p->speedAirY = -p->speedAirY;
      }

      if ((s8)me->d[0] & 0x1) {
        Player_TransitionCancelFlyingAndBoost(p);
        TIME_WALK(springBigRuns, at, 0);
        p->unk40 = CHARSTATE_SPRING_B;
      } else {
        Player_TransitionCancelFlyingAndBoost(p);
        TIME_WALK(springBigRuns, at, 0);
        p->unk40 = CHARSTATE_SPRING;
      }

      p->bodySprite->s.prevVariant = 0xFF;
      s->variant = VARIANT_BIG + 1;
      PlayerSetHeight(p, 14);
      TIME_WALK(springBigRuns, at, 0);
      p->unkE = 6;
      p->unkF = 14;
#ifndef MATCHING
      // (declared where it's called, so the file's other twins are built as they were)
      void sa_trick_spring(struct StagePlayer *p, int d0);
      sa_trick_spring(p, me->d[0]);
#endif
      m4aSongNumStart(SE_SPRING);
      TIME_WALK(springBigRuns, at, 0);

      return TRUE;
    } else {
      sub_80096B0(s, worldX, worldY, p);
      TIME_WALK(springBigRuns, at, 0);
    }
  } else {
    sub_80096B0(s, worldX, worldY, p);
    TIME_WALK(springBigRuns, at, 0);
  }

  return FALSE;
}

/** sub_8022E14, 0x08022DE4: the same for a small spring on a slope, which works the same in every game. */
bool32 sub_8022E14(struct Sprite *s, struct MapEntity *me, struct SpringDiagonal *spring, struct StagePlayer *p) {
  // the player's own box: left, top, right and bottom of where it is
  u8 box[4] = { -(p->unkE + 6), -(p->unkF + 1), +(p->unkE + 6), +(p->unkF + 1) };
  s16 worldX, worldY;
  bool32 hitWithHammer;
  s32 iaIndex;

  TIME_WALK_FROM(at, 0x08022DE4);
  TIME_WALK(springSmallRuns, at, 0);
  TIME_MEMCPY(IW, IW, 4);
  worldX = TO_WORLD_POS(spring->base.meX, spring->base.regionX);
  worldY = TO_WORLD_POS(me->y, spring->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME_WALK(springSmallRuns, at, TIME_IF(SPRING_SMALL_DEAD, p->moveState & MOVESTATE_DEAD));
  if (p->moveState & MOVESTATE_DEAD) {
    return FALSE;
  }

  hitWithHammer = Coll_AmyHammer_Spring(s, worldX, worldY, p);
  TIME_WALK(springSmallRuns, at,
            SLANTED_TIME(SPRING_SMALL) | TIME_IF(SPRING_SMALL_OTHER, me->index != IA_SPRING_SMALL_UPLEFT));

  // the sprite's second box is the one its task keeps just after it
  if (hitWithHammer
      || BOXES_TOUCH(worldX, worldY, s->hitboxes[1], p->x >> 8, p->y >> 8, (*((struct Box *)&box)))) {
    p->moveState &= ~MOVESTATE_SPIN_ATTACK;
    p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;

    iaIndex = IA_SPRING_SMALL_UPLEFT;

    if ((iaIndex == me->index) && (hitWithHammer || (worldX - ({ (p->x >> 8) + 20; })) > 0)) {
      if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
        p->unk1C = 2;
      }

      p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      p->moveState |= MOVESTATE_IN_AIR;
      p->moveState &= ~MOVESTATE_100;
      p->unk3D = 0;

      if ((s8)me->d[0] >= 4) {
        p->speedAirY = -(me->d[1] << 4);
        p->speedAirX = -(me->d[1] << 4);
      } else {
        p->speedAirY = -(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
        p->speedAirX = -(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
      }

      if (hitWithHammer) {
        // half as fast again
        p->speedAirX = p->speedAirX + (p->speedAirX >> 1);
        p->speedAirY = p->speedAirY + (p->speedAirY >> 1);
      }

      if (GRAVITY_IS_INVERTED) {
        p->speedAirY = -p->speedAirY;
      }

      if ((s8)me->d[0] & 0x1) {
        Player_TransitionCancelFlyingAndBoost(p);
        TIME_WALK(springSmallRuns, at, 0);
        p->unk40 = CHARSTATE_SPRING_B;
      } else {
        Player_TransitionCancelFlyingAndBoost(p);
        TIME_WALK(springSmallRuns, at, 0);
        p->unk40 = CHARSTATE_SPRING;
      }

      p->bodySprite->s.prevVariant = 0xFF;
      s->variant = VARIANT_SMALL + 1;
      PlayerSetHeight(p, 14);
      TIME_WALK(springSmallRuns, at, 0);
      p->unkE = 6;
      p->unkF = 14;
#ifndef MATCHING
      // (declared where it's called, so the file's other twins are built as they were)
      void sa_trick_spring(struct StagePlayer *p, int d0);
      sa_trick_spring(p, me->d[0]);
#endif
      m4aSongNumStart(SE_SPRING);
      TIME_WALK(springSmallRuns, at, 0);

      return TRUE;
    } else if (hitWithHammer || worldX - (p->x >> 8) + 20 < 0) {
      if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
        p->unk1C = 2;
      }

      p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      p->moveState |= MOVESTATE_IN_AIR;
      p->moveState &= ~MOVESTATE_100;
      p->unk3D = 0;

      if ((s8)me->d[0] >= 4) {
        p->speedAirY = -(me->d[1] << 4);
        p->speedAirX = +(me->d[1] << 4);
      } else {
        p->speedAirY = -(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
        p->speedAirX = +(gUnknown_080B84FC[(s8)me->d[0] & 0x3]);
      }

      if (hitWithHammer) {
        // half as fast again
        p->speedAirX = p->speedAirX + (p->speedAirX >> 1);
        p->speedAirY = p->speedAirY + (p->speedAirY >> 1);
      }

      if (GRAVITY_IS_INVERTED) {
        p->speedAirY = -p->speedAirY;
      }

      if ((s8)me->d[0] & 0x1) {
        Player_TransitionCancelFlyingAndBoost(p);
        TIME_WALK(springSmallRuns, at, 0);
        p->unk40 = CHARSTATE_SPRING_B;
      } else {
        Player_TransitionCancelFlyingAndBoost(p);
        TIME_WALK(springSmallRuns, at, 0);
        p->unk40 = CHARSTATE_SPRING;
      }

      p->bodySprite->s.prevVariant = 0xFF;
      s->variant = VARIANT_SMALL + 1;
      PlayerSetHeight(p, 14);
      TIME_WALK(springSmallRuns, at, 0);
      p->unkE = 6;
      p->unkF = 14;
#ifndef MATCHING
      // (declared where it's called, so the file's other twins are built as they were)
      void sa_trick_spring(struct StagePlayer *p, int d0);
      sa_trick_spring(p, me->d[0]);
#endif
      m4aSongNumStart(SE_SPRING);
      TIME_WALK(springSmallRuns, at, 0);

      return TRUE;
    } else {
      sub_80096B0(s, worldX, worldY, p);
      TIME_WALK(springSmallRuns, at, 0);
    }
  } else {
    sub_80096B0(s, worldX, worldY, p);
    TIME_WALK(springSmallRuns, at, 0);
  }

  return FALSE;
}

/** TaskDestructor_Spring, 0x0802313C: a spring gone, its tiles given back. */
void TaskDestructor_Spring(struct Task *t) {
  struct Spring *spring = TASK_DATA(t);
  TIME(0x0802313C, 0x0802314A, 0x08006C35u, IW, IW);
  VramFree(spring->s.graphics.dest);
  TIME(0x0802314C, 0x0802314E, BACK);
}
