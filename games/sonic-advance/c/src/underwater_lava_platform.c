// Ice Mountain's underwater lava platforms: a platform over a lava vent, solid to stand on, that every 102 frames the
// lava spurts up under, throwing the platform up and letting it fall and bounce back down three times, carrying
// whoever stands on it, while the lava hurts whoever touches it.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/underwater_lava_platform.c.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "underwater_lava_platform.h"

// the lava's sprite and the platform's: their tiles, and the animations of the lava spurting and at rest
#define TILES_LAVA 16
#define TILES_PLATFORM 18
#define ANIM_LAVA_SPURT 560
#define ANIM_LAVA 561
#define ANIM_PLATFORM 525
// the sound of the lava spurting
#define SE_LAVA_PLATFORM_SPURT 182
// the frames between one spurt and the next
#define SPURT_EVERY 102
// how fast the platform is thrown up, in 256ths of a pixel a frame, how much it slows each frame, and how many times
// it lands before it stays down
#define PLATFORM_THROW 0x500
#define PLATFORM_GRAVITY 37
#define PLATFORM_LANDINGS 3
// what a landing's speed is divided down by for the next bounce: two fifths of it
#define BOUNCE_DIVISOR 5
// the frames a spurt lasts, counted down: the lava hurts while the count is from 49 up to under 96, settles at 48,
// and ends with its animation
#define SPURT_FRAMES 102
#define LAVA_SETTLES 48
#define LAVA_HURTS_FROM 49
#define LAVA_HURTS_TO 96
// how far above its place the lava is drawn, and how far above the platform's place a character on it stands
#define LAVA_ABOVE 3
#define STAND_HEIGHT 27
// what the solid check says of a character standing on a sprite
#define SOLID_ON_TOP 0x8
#define MOVESTATE_IN_AIR 0x2
// a character walking
#define CHARSTATE_WALK_A 4
// a hitbox that isn't there
#define HITBOX_INACTIVE -1
// the frames in the stage so far, and how many characters the player's game has
#define gStageTime gUnknown_03005120
#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)

/** The platform's task: its entity, the lava's sprite with the second box it hurts with, the platform's sprite, which
 *  characters stand on the platform as it flies, a bit for each, the platform's speed and how far it is from its
 *  place, in 256ths of a pixel, the landings it has left, and the frames left of the spurt. */
struct UnderwaterLavaPlatform {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Hitbox reserved;   // the lava's second box, s.hitboxes[1]
  /* 0x44 */ struct Sprite s2;
  /* 0x74 */ u8 standing;
  /* 0x78 */ s32 qSpeedY;
  /* 0x7C */ s32 qOffsetY;
  /* 0x80 */ s32 landings;
  /* 0x84 */ s32 spurtFrames;
};

// the player's body sprite and the partner's
extern struct PlayerSpriteInfo gUnknown_03005BE0;
extern struct PlayerSpriteInfo gUnknown_03005C30;

// the player's body sprite or the partner's, picked at each use as the original does, never through a pointer
#ifdef MATCHING
#define BODY_AT(i) ((i) != 0 ? gUnknown_03005C30 : gUnknown_03005BE0)
#else
#define BODY_AT(i) (*((i) != 0 ? &gUnknown_03005C30 : &gUnknown_03005BE0))
#endif

// whether a character is on the platform, each a bit of its number
#define GET_BIT(x, n) (((x) >> (n)) & 1)
#define SET_BIT(x, n) ((x) |= (1 << (n)))
#define CLEAR_BIT(x, n) ((x) &= ~(1 << (n)))

// a box's sides from where its sprite is, and whether two boxes touch: across, then down, each with either one first
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
void VramFree(void *addr);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_DamagePlayer(struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);

/** CreateEntity_UnderwaterLavaPlatform, 0x08092308: the platform's task for its entity on the map, the platform down
 *  and still, and its two sprites: the lava at rest, and the platform. */
void CreateEntity_UnderwaterLavaPlatform(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_UnderwaterLavaPlatform), sizeof(struct UnderwaterLavaPlatform), 0x2000, 0,
                              CODE(TaskDestructor_UnderwaterLavaPlatform));
  struct UnderwaterLavaPlatform *platform = TASK_DATA(t);
  struct Sprite *s = &platform->s;
  struct Sprite *s2 = &platform->s2;

  platform->base.regionX = regionX;
  platform->base.regionY = regionY;
  platform->base.me = me;
  platform->base.meX = me->x;
  platform->base.id = id;

  platform->qSpeedY = 0;
  platform->qOffsetY = 0;
  platform->standing = 0;
  platform->landings = 0;
  platform->spurtFrames = 0;

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_LAVA);
  s->graphics.anim = ANIM_LAVA;
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);

  s2->graphics.dest = VramMalloc(TILES_PLATFORM);
  s2->graphics.anim = ANIM_PLATFORM;
  s2->variant = 0;
  s2->oamFlags = SPRITE_OAM_ORDER(17);
  s2->graphics.size = 0;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant = 0xFF;
  s2->animSpeed = SPRITE_ANIM_SPEED_1;
  s2->palId = 0;
  s2->hitboxes[0].index = HITBOX_INACTIVE;
  s2->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_UnderwaterLavaPlatform, 0x08092468: the platform at rest. Each character is solid against the platform, kept
 *  where they were across, and set on its top and out of the air when standing on it, and solid against the lava. It
 *  goes once far off, and every 102 frames of the stage the lava spurts: the platform thrown up, the lava's animation
 *  of the spurt, and its sound. */
void Task_UnderwaterLavaPlatform(void) {
  s16 worldX, worldY;
  struct UnderwaterLavaPlatform *platform;
  struct MapEntity *me;
  struct Sprite *s;
  struct Sprite *s2;
  s32 i;

  platform = TASK_DATA(gCurTask);
  me = platform->base.me;
  s = &platform->s;
  s2 = &platform->s2;

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y - LAVA_ABOVE;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y;

  i = 0;
  do {
    s32 qPrevX = PLAYER_AT(i).x;

    if (Coll_Player_PlatformCrumbling(s2, worldX, worldY, &PLAYER_AT(i)) & SOLID_ON_TOP) {
      PLAYER_AT(i).y = (worldY - STAND_HEIGHT) << 8;
      PLAYER_AT(i).moveState &= ~MOVESTATE_IN_AIR;
    }

    PLAYER_AT(i).x = qPrevX;

    sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));
  } while (++i < gNumSingleplayerCharacters);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Mod(gStageTime, SPURT_EVERY) == 0) {
    platform->spurtFrames = SPURT_FRAMES;
    platform->standing = 0;
    platform->qSpeedY = -PLATFORM_THROW;
    platform->qOffsetY = 0;
    platform->landings = PLATFORM_LANDINGS;

    s->graphics.anim = ANIM_LAVA_SPURT;
    s->variant = 0;
    s->prevVariant = 0xFF;

    m4aSongNumStart(SE_LAVA_PLATFORM_SPURT);

    gCurTask->main = CODE(Task_80929A0);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);
}

/** Task_80929A0, 0x080926A8: the lava spurting. The platform flies and falls, carrying whoever stands on it until
 *  they're off it; a character landing on it is set on its top, noted as standing on it unless in the air, and made
 *  to walk when not falling. Each time it's back down it bounces again at two fifths of its speed, until its third
 *  landing puts it back at rest. For most of the spurt the lava hurts each character whose body touches its second
 *  box; then it settles, and once its animation ends it shows the lava at rest again. */
void Task_80929A0(void) {
  s16 worldX, worldY;
  struct UnderwaterLavaPlatform *platform;
  struct MapEntity *me;
  struct Sprite *s;
  struct Sprite *s2;
  s32 i;

  platform = TASK_DATA(gCurTask);
  me = platform->base.me;
  s = &platform->s;
  s2 = &platform->s2;

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  platform->qSpeedY += PLATFORM_GRAVITY;
  platform->qOffsetY += platform->qSpeedY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y - LAVA_ABOVE;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y + (platform->qOffsetY >> 8);

  i = 0;
  do {
    if (GET_BIT(platform->standing, i)) {
      if (!Coll_Player_Entity_Intersection(s2, worldX, worldY + (platform->qOffsetY >> 8), &PLAYER_AT(i))) {
        CLEAR_BIT(platform->standing, i);
      } else {
        PLAYER_AT(i).y += platform->qSpeedY;
      }
    } else {
      if (Coll_Player_PlatformCrumbling(s2, worldX, worldY + (platform->qOffsetY >> 8), &PLAYER_AT(i))) {
        PLAYER_AT(i).y = (worldY + (platform->qOffsetY >> 8) - STAND_HEIGHT) << 8;
        SET_BIT(platform->standing, i);

        if (PLAYER_AT(i).moveState & MOVESTATE_IN_AIR) {
          CLEAR_BIT(platform->standing, i);
        }

        if (PLAYER_AT(i).speedAirY == 0) {
          if ((s8)PLAYER_AT(i).unk40 != CHARSTATE_WALK_A) {
            Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
            PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
          }
        }
      } else {
        CLEAR_BIT(platform->standing, i);
      }
    }
  } while (++i < gNumSingleplayerCharacters);

  if (--platform->spurtFrames == LAVA_SETTLES) {
    s->prevVariant = 0xFF;
    s->graphics.anim = ANIM_LAVA;
    s->variant = 0;

    UpdateSpriteAnimation(s);
  } else if ((platform->spurtFrames >= LAVA_HURTS_FROM) && (platform->spurtFrames < LAVA_HURTS_TO)) {
    s32 i = 0;
    do {
      struct Hitbox *hb = &BODY_AT(i).s.hitboxes[0];
      if (hb->index != HITBOX_INACTIVE
          && BOXES_TOUCH(worldX, worldY, s->hitboxes[1], PLAYER_AT(i).x >> 8, PLAYER_AT(i).y >> 8,
                         BODY_AT(i).s.hitboxes[0])) {
        Coll_DamagePlayer(&PLAYER_AT(i));
      }
    } while (++i < gNumSingleplayerCharacters);

    UpdateSpriteAnimation(s);
  } else if (platform->spurtFrames < LAVA_SETTLES) {
    if (UpdateSpriteAnimation(s) == 0) {
      s->prevVariant = 0xFF;
      s->graphics.anim = ANIM_LAVA;
      s->variant = 0;
    }

    UpdateSpriteAnimation(s);
  }

  if (platform->qOffsetY >= 0) {
    if (--platform->landings != 0) {
      platform->qSpeedY = -Div(platform->qSpeedY * 2, BOUNCE_DIVISOR);
      platform->standing = 0;
      platform->qOffsetY = 0;
    } else {
      s->prevVariant = 0xFF;
      s->graphics.anim = ANIM_LAVA;
      s->variant = 0;
      gCurTask->main = CODE(Task_UnderwaterLavaPlatform);
    }
  }

  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);
}

/** TaskDestructor_UnderwaterLavaPlatform, 0x08092C1C: the platform gone, the tiles of its two sprites given back. */
void TaskDestructor_UnderwaterLavaPlatform(struct Task *t) {
  struct UnderwaterLavaPlatform *platform = TASK_DATA(t);
  VramFree(platform->s.graphics.dest);
  VramFree(platform->s2.graphics.dest);
}
