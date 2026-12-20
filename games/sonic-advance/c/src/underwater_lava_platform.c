// Ice Mountain's underwater lava platforms: a platform over a lava vent, solid to stand on, that every 102 frames the
// lava spurts up under, throwing the platform up and letting it fall and bounce back down three times, carrying
// whoever stands on it, while the lava hurts whoever touches it.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/underwater_lava_platform.c.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"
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

  TIME(0x08092468, 0x080924E8, 0x08092509u, IW, IW, IW, IW, IW, EW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  i = 0;
  do {
    s32 qPrevX = PLAYER_AT(i).x;

    // each character's turn, the player's and the partner's each by its own pool word and branch
#ifndef MATCHING
    if (i == 0) {
      TIME(0x08092508, 0x0809251E, 0x08092523u, IW);
      TIME(0x08092522, 0x0809252A, 0x0800B2BDu);
    } else {
      TIME(0x080924E6, 0x080924EE, 0x0809250Bu, IW);
      TIME(0x0809250A, 0x0809252A, 0x0800B2BDu);
    }
#endif
    if (Coll_Player_PlatformCrumbling(s2, worldX, worldY, &PLAYER_AT(i)) & SOLID_ON_TOP) {
      PLAYER_AT(i).y = (worldY - STAND_HEIGHT) << 8;
      PLAYER_AT(i).moveState &= ~MOVESTATE_IN_AIR;
#ifndef MATCHING
      if (i != 0) {
        TIME(0x0809252C, 0x08092542, 0x0809254Fu, IW);
        TIME(0x0809254E, 0x08092560, 0x0809256Du, IW, IW);
      } else {
        TIME(0x0809252C, 0x0809253C, 0x0809254Du);
        TIME(0x0809254C, 0x08092550, 0x08092563u, IW);
        TIME(0x08092562, 0x0809256A, 0x0809256Du, IW, IW);
      }
#endif
    }
#ifndef MATCHING
    else {
      TIME(0x0809252C, 0x08092532, 0x0809256Du);
    }
#endif

    PLAYER_AT(i).x = qPrevX;

#ifndef MATCHING
    if (i != 0) {
      TIME(0x0809256C, 0x08092574, 0x08092579u, IW);
      TIME(0x08092578, 0x08092590, 0x080096B1u);
    } else {
      TIME(0x0809256C, 0x0809256E, 0x08092577u);
      TIME(0x08092576, 0x08092584, 0x08092589u, IW);
      TIME(0x08092588, 0x08092590, 0x080096B1u);
    }
#endif
    sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));
    TIME(0x08092592, 0x0809259E, i + 1 < gNumSingleplayerCharacters ? 0x080924E7u : 0x080925A1u, IW);
  } while (++i < gNumSingleplayerCharacters);

#ifndef MATCHING
  TIME(0x080925A0, 0x080925AE, worldX > gStageCamera.x + 368 ? 0x080925CFu : 0x080925B1u, IW);
  if (worldX <= gStageCamera.x + 368) {
    TIME(0x080925B0, 0x080925B6, worldX < gStageCamera.x - 128 ? 0x080925CFu : 0x080925B9u);
    if (worldX >= gStageCamera.x - 128) {
      TIME(0x080925B8, 0x080925C4, worldY > gStageCamera.y + 288 ? 0x080925CFu : 0x080925C7u, IW);
      if (worldY <= gStageCamera.y + 288)
        TIME(0x080925C6, 0x080925CC, worldY >= gStageCamera.y - 128 ? 0x0809261Du : 0x080925CFu);
    }
  }
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY)) {
    TIME(0x080925CE, 0x080925DC, (u16)(s->x + 128) > 496 ? 0x080925F5u : 0x080925DFu, IW);
    if ((u16)(s->x + 128) <= 496) {
      TIME(0x080925DE, 0x080925E6, s->y + 128 < 0 ? 0x080925F5u : 0x080925E9u, IW);
      if (s->y + 128 >= 0) TIME(0x080925E8, 0x080925F2, s->y <= 288 ? 0x0809261Du : 0x080925F5u, IW);
    }
  }
#endif
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TIME(0x080925F4, 0x08092602, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x08092604, 0x08092604, 0x08092687u);
    TIME(0x08092686, 0x08092694, BACK);
    return;
  }

  // the stage's frames divided by the frames between spurts, by the BIOS through its stub, and what's left over
  TIME(0x0809261C, 0x08092624, 0x080997E9u, IW);
#ifndef MATCHING
  if (gba_clock_swi(0x080997E8, 6, (u32)gStageTime, SPURT_EVERY, 0, NULL) == 0) TIME(0x080997EA, 0x080997EC, 0x08092627u);
#endif
  if (Mod(gStageTime, SPURT_EVERY) == 0) {
    platform->spurtFrames = SPURT_FRAMES;
    platform->standing = 0;
    platform->qSpeedY = -PLATFORM_THROW;
    platform->qOffsetY = 0;
    platform->landings = PLATFORM_LANDINGS;

    s->graphics.anim = ANIM_LAVA_SPURT;
    s->variant = 0;
    s->prevVariant = 0xFF;

    TIME(0x08092626, 0x08092664, 0x080977E5u, IW, IW, IW, IW, IW, IW, IW, IW);
    m4aSongNumStart(SE_LAVA_PLATFORM_SPURT);

    gCurTask->main = CODE(Task_80929A0);
    TIME(0x08092666, 0x0809266C, 0x0809266Fu, IW, IW);
  }
#ifndef MATCHING
  else {
    TIME(0x08092626, 0x0809262A, 0x0809266Fu);
  }
#endif

  TIME(0x0809266E, 0x08092672, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x08092674, 0x08092678, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0809267A, 0x0809267E, 0x080034CDu);
  UpdateSpriteAnimation(s2);
  TIME(0x08092680, 0x08092684, 0x08004159u);
  DisplaySprite(s2);
  TIME(0x08092686, 0x08092694, BACK);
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

  TIME(0x080926A8, 0x0809273A, 0x0809273Du, IW, IW, IW, IW, IW, EW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
  i = 0;
  do {
    TIME(0x0809273C, 0x08092748, GET_BIT(platform->standing, i) ? 0x0809274Bu : 0x080927D1u, IW);
    if (GET_BIT(platform->standing, i)) {
      // the player's and the partner's each by its own pool word and branch
#ifndef MATCHING
      if (i == 0) {
        TIME(0x0809274A, 0x0809276A, 0x0809276Fu, IW);
        TIME(0x0809276E, 0x08092778, 0x0800CE35u);
      } else {
        TIME(0x0809274A, 0x08092778, 0x0800CE35u, IW);
      }
#endif
      if (!Coll_Player_Entity_Intersection(s2, worldX, worldY + (platform->qOffsetY >> 8), &PLAYER_AT(i))) {
        TIME(0x0809277A, 0x0809278A, 0x080928EDu, IW, IW);
        CLEAR_BIT(platform->standing, i);
      } else {
#ifndef MATCHING
        TIME(0x0809277A, 0x0809277C, 0x080927A9u);
        if (i != 0) {
          TIME(0x080927A8, 0x080927B8, 0x080928EDu, IW, IW, IW);
        } else {
          TIME(0x080927A8, 0x080927AE, 0x080927C1u, IW);
          TIME(0x080927C0, 0x080927C8, 0x080928EDu, IW, IW);
        }
#endif
        PLAYER_AT(i).y += platform->qSpeedY;
      }
    } else {
#ifndef MATCHING
      if (i == 0) {
        TIME(0x080927D0, 0x080927F0, 0x080927F5u, IW);
        TIME(0x080927F4, 0x080927FE, 0x0800B2BDu);
      } else {
        TIME(0x080927D0, 0x080927FE, 0x0800B2BDu, IW);
      }
#endif
      if (Coll_Player_PlatformCrumbling(s2, worldX, worldY + (platform->qOffsetY >> 8), &PLAYER_AT(i))) {
#ifndef MATCHING
        u32 inAir = PLAYER_AT(i).moveState & MOVESTATE_IN_AIR;
        if (i != 0) {
          TIME(0x08092800, 0x08092818, 0x08092829u, IW, IW);
          TIME(0x08092828, 0x08092836, 0x08092839u, IW, IW);
          TIME(0x08092838, 0x08092842, inAir ? 0x0809285Du : 0x08092845u, IW);
          if (!inAir) TIME(0x08092844, 0x08092844, 0x08092869u);
        } else {
          TIME(0x08092800, 0x08092812, 0x08092825u, IW);
          TIME(0x08092824, 0x08092836, 0x08092851u, IW, IW, IW);
          TIME(0x08092850, 0x0809285A, inAir ? 0x0809285Du : 0x08092869u, IW);
        }
        if (inAir) TIME(0x0809285C, 0x08092866, 0x08092869u, IW, IW);
#endif
        PLAYER_AT(i).y = (worldY + (platform->qOffsetY >> 8) - STAND_HEIGHT) << 8;
        SET_BIT(platform->standing, i);

        if (PLAYER_AT(i).moveState & MOVESTATE_IN_AIR) {
          CLEAR_BIT(platform->standing, i);
        }

#ifndef MATCHING
        if (i != 0) {
          TIME(0x08092868, 0x08092872, 0x08092883u, IW);
        } else {
          TIME(0x08092868, 0x0809286A, 0x0809287Du);
          TIME(0x0809287C, 0x08092880, 0x08092883u, IW);
        }
        TIME(0x08092882, 0x08092884, PLAYER_AT(i).speedAirY != 0 ? 0x080928EDu : 0x08092887u);
        if (PLAYER_AT(i).speedAirY == 0) {
          if (i != 0) {
            TIME(0x08092886, 0x08092892, (s8)PLAYER_AT(i).unk40 != CHARSTATE_WALK_A ? 0x080928ABu : 0x08092895u, IW);
            if ((s8)PLAYER_AT(i).unk40 == CHARSTATE_WALK_A) TIME(0x08092894, 0x08092894, 0x080928EDu);
          } else {
            TIME(0x08092886, 0x08092888, 0x080928A1u);
            TIME(0x080928A0, 0x080928A8, (s8)PLAYER_AT(i).unk40 == CHARSTATE_WALK_A ? 0x080928EDu : 0x080928ABu, IW);
          }
        }
#endif
        if (PLAYER_AT(i).speedAirY == 0) {
          if ((s8)PLAYER_AT(i).unk40 != CHARSTATE_WALK_A) {
#ifndef MATCHING
            if (i == 0) {
              TIME(0x080928AA, 0x080928AE, 0x080928B3u);
              TIME(0x080928B2, 0x080928B4, 0x08046CB9u);
            } else {
              TIME(0x080928AA, 0x080928B4, 0x08046CB9u);
            }
#endif
            Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
            PLAYER_AT(i).unk40 = CHARSTATE_WALK_A;
#ifndef MATCHING
            if (i != 0) {
              TIME(0x080928B6, 0x080928C0, 0x080928EDu, IW);
            } else {
              TIME(0x080928B6, 0x080928B8, 0x080928D5u);
              TIME(0x080928D4, 0x080928DA, 0x080928EDu, IW);
            }
#endif
          }
        }
      } else {
        TIME(0x08092800, 0x08092802, 0x080928E1u);
        TIME(0x080928E0, 0x080928EA, 0x080928EDu, IW, IW);
        CLEAR_BIT(platform->standing, i);
      }
    }
#ifndef MATCHING
    if (i + 1 < gNumSingleplayerCharacters) {
      TIME(0x080928EC, 0x080928FA, 0x0809273Du, IW);
    } else {
      TIME(0x080928EC, 0x080928F8, 0x080928FDu, IW);
    }
#endif
  } while (++i < gNumSingleplayerCharacters);

  TIME(0x080928FC, 0x08092908, platform->spurtFrames - 1 == LAVA_SETTLES ? 0x0809290Bu : 0x0809292Du, IW, IW);
  if (--platform->spurtFrames == LAVA_SETTLES) {
    s->prevVariant = 0xFF;
    s->graphics.anim = ANIM_LAVA;
    s->variant = 0;

    TIME(0x0809290A, 0x08092920, 0x08092B5Du, IW, IW, IW);
    TIME(0x08092B5C, 0x08092B60, 0x080034CDu);
    UpdateSpriteAnimation(s);
    TIME(0x08092B62, 0x08092B62, 0x08092B9Bu);
  } else if ((platform->spurtFrames >= LAVA_HURTS_FROM) && (platform->spurtFrames < LAVA_HURTS_TO)) {
    s32 i = 0;
    TIME(0x0809292C, 0x08092932, 0x08092937u);
    do {
      struct Hitbox *hb = &BODY_AT(i).s.hitboxes[0];
#ifndef MATCHING
      // the original's test of the lava's second box against the body's, across and then down, each its first side
      // against the other's, the player's and the partner's each by its own pool word and branch
      if (i == 0) {
        TIME(0x08092936, 0x0809294E, 0x08092953u);
        TIME(0x08092952, 0x0809295A, hb->index == HITBOX_INACTIVE ? 0x0809295Du : 0x0809295Fu, IW);
      } else {
        TIME(0x0809294A, 0x0809295A, hb->index == HITBOX_INACTIVE ? 0x0809295Du : 0x0809295Fu, IW);
      }
      if (hb->index == HITBOX_INACTIVE) {
        TIME(0x0809295C, 0x0809295C, 0x08092B4Du);
      } else {
        s32 l0 = worldX + s->hitboxes[1].left, r0 = worldX + s->hitboxes[1].right;
        s32 t0 = worldY + s->hitboxes[1].top, b0 = worldY + s->hitboxes[1].bottom;
        s32 l1 = (PLAYER_AT(i).x >> 8) + hb->left, r1 = l1 + (hb->right - hb->left);
        s32 t1 = (PLAYER_AT(i).y >> 8) + hb->top, b1 = t1 + (hb->bottom - hb->top);
        int meet;
        if (i == 0) {
          TIME(0x0809295E, 0x08092962, 0x08092967u);
          TIME(0x08092966, 0x08092978, 0x08092999u, IW, IW);
          TIME(0x08092998, 0x080929A0, l0 > l1 ? 0x080929D3u : 0x080929A3u, IW);
        } else {
          TIME(0x0809295E, 0x08092978, 0x0809297Bu, IW, IW);
          TIME(0x0809297A, 0x08092982, l0 <= l1 ? 0x080929A3u : 0x08092985u, IW);
          if (l0 > l1) TIME(0x08092984, 0x08092984, 0x080929D3u);
        }
        meet = l0 <= l1 && r0 >= l1;
        if (l0 <= l1) {
          if (i == 0) {
            TIME(0x080929A2, 0x080929A6, 0x080929ABu);
            TIME(0x080929AA, 0x080929BC, 0x080929C9u, IW, IW);
            TIME(0x080929C8, 0x080929D0, meet ? 0x08092A5Fu : 0x080929D3u, IW);
          } else {
            TIME(0x080929A2, 0x080929C0, 0x080929CBu, IW, IW, IW);
            TIME(0x080929CA, 0x080929D0, meet ? 0x08092A5Fu : 0x080929D3u);
          }
        }
        if (!meet) {
          if (i == 0) {
            TIME(0x080929D2, 0x080929D6, 0x080929DBu);
            TIME(0x080929DA, 0x080929E8, 0x080929FDu, IW, IW);
            TIME(0x080929FC, 0x08092A04, l0 >= l1 ? 0x08092A09u : 0x08092A07u, IW);
            if (l0 < l1) TIME(0x08092A06, 0x08092A06, 0x08092B4Du);
          } else {
            TIME(0x080929D2, 0x080929F2, l0 >= l1 ? 0x08092A09u : 0x080929F5u, IW, IW, IW);
            if (l0 < l1) TIME(0x080929F4, 0x080929F4, 0x08092B4Du);
          }
          if (l0 >= l1) {
            meet = r1 >= l0;
            if (i == 0) {
              TIME(0x08092A08, 0x08092A0C, 0x08092A11u);
              TIME(0x08092A10, 0x08092A18, 0x08092A1Du, IW);
              TIME(0x08092A1C, 0x08092A24, 0x08092A29u, IW);
              TIME(0x08092A28, 0x08092A3C, 0x08092A51u, IW, IW);
              TIME(0x08092A50, 0x08092A5A, meet ? 0x08092A5Fu : 0x08092A5Du, IW);
              if (!meet) TIME(0x08092A5C, 0x08092A5C, 0x08092B4Du);
            } else {
              TIME(0x08092A08, 0x08092A48, meet ? 0x08092A5Fu : 0x08092A4Bu, IW, IW, IW, IW, IW);
              if (!meet) TIME(0x08092A4A, 0x08092A4A, 0x08092B4Du);
            }
          }
        }
        if (meet) {
          if (i == 0) {
            TIME(0x08092A5E, 0x08092A62, 0x08092A67u);
            TIME(0x08092A66, 0x08092A76, 0x08092A89u, IW, IW);
            TIME(0x08092A88, 0x08092A90, t0 > t1 ? 0x08092ABFu : 0x08092A93u, IW);
          } else {
            TIME(0x08092A5E, 0x08092A76, 0x08092A79u, IW, IW);
            TIME(0x08092A78, 0x08092A80, t0 <= t1 ? 0x08092A93u : 0x08092A83u, IW);
            if (t0 > t1) TIME(0x08092A82, 0x08092A82, 0x08092ABFu);
          }
          meet = t0 <= t1 && b0 >= t1;
          if (t0 <= t1) {
            if (i == 0) {
              TIME(0x08092A92, 0x08092A96, 0x08092A9Bu);
              TIME(0x08092A9A, 0x08092AAA, 0x08092AB5u, IW, IW);
              TIME(0x08092AB4, 0x08092ABC, meet ? 0x08092B41u : 0x08092ABFu, IW);
            } else {
              TIME(0x08092A92, 0x08092AAE, 0x08092AB7u, IW, IW, IW);
              TIME(0x08092AB6, 0x08092ABC, meet ? 0x08092B41u : 0x08092ABFu);
            }
          }
          if (!meet) {
            if (i == 0) {
              TIME(0x08092ABE, 0x08092AC2, 0x08092AC7u);
              TIME(0x08092AC6, 0x08092AD2, 0x08092AE5u, IW, IW);
              TIME(0x08092AE4, 0x08092AEC, t0 < t1 ? 0x08092B4Du : 0x08092AEFu, IW);
            } else {
              TIME(0x08092ABE, 0x08092ADC, t0 >= t1 ? 0x08092AEFu : 0x08092ADFu, IW, IW, IW);
              if (t0 < t1) TIME(0x08092ADE, 0x08092ADE, 0x08092B4Du);
            }
            if (t0 >= t1) {
              meet = b1 >= t0;
              if (i == 0) {
                TIME(0x08092AEE, 0x08092AF2, 0x08092AF7u);
                TIME(0x08092AF6, 0x08092AFE, 0x08092B03u, IW);
                TIME(0x08092B02, 0x08092B0A, 0x08092B0Fu, IW);
                TIME(0x08092B0E, 0x08092B20, 0x08092B35u, IW, IW);
                TIME(0x08092B34, 0x08092B3E, meet ? 0x08092B41u : 0x08092B4Du, IW);
              } else {
                TIME(0x08092AEE, 0x08092B2C, meet ? 0x08092B41u : 0x08092B2Fu, IW, IW, IW, IW, IW);
                if (!meet) TIME(0x08092B2E, 0x08092B2E, 0x08092B4Du);
              }
            }
          }
          if (meet) {
            if (i == 0) {
              TIME(0x08092B40, 0x08092B44, 0x08092B49u);
              TIME(0x08092B48, 0x08092B4A, 0x0800C559u);
            } else {
              TIME(0x08092B40, 0x08092B4A, 0x0800C559u);
            }
          }
        }
      }
#endif
      if (hb->index != HITBOX_INACTIVE
          && BOXES_TOUCH(worldX, worldY, s->hitboxes[1], PLAYER_AT(i).x >> 8, PLAYER_AT(i).y >> 8,
                         BODY_AT(i).s.hitboxes[0])) {
        Coll_DamagePlayer(&PLAYER_AT(i));
      }
#ifndef MATCHING
      if (i + 1 < gNumSingleplayerCharacters) {
        TIME(0x08092B4C, 0x08092B5A, 0x0809294Bu, IW);
      } else {
        TIME(0x08092B4C, 0x08092B58, 0x08092B5Du, IW);
      }
#endif
    } while (++i < gNumSingleplayerCharacters);

    TIME(0x08092B5C, 0x08092B60, 0x080034CDu);
    UpdateSpriteAnimation(s);
    TIME(0x08092B62, 0x08092B62, 0x08092B9Bu);
  } else if (platform->spurtFrames < LAVA_SETTLES) {
    TIME(0x0809292C, 0x08092934, 0x08092B71u);
    TIME(0x08092B70, 0x08092B78, 0x080034CDu);
    if (UpdateSpriteAnimation(s) == 0) {
      s->prevVariant = 0xFF;
      s->graphics.anim = ANIM_LAVA;
      s->variant = 0;
      TIME(0x08092B7A, 0x08092B98, 0x080034CDu, IW, IW, IW);
    }
#ifndef MATCHING
    else {
      TIME(0x08092B7A, 0x08092B7C, 0x08092B95u);
      TIME(0x08092B94, 0x08092B98, 0x080034CDu);
    }
#endif

    UpdateSpriteAnimation(s);
  }
#ifndef MATCHING
  else {
    TIME(0x0809292C, 0x08092934, 0x08092B71u);
    TIME(0x08092B70, 0x08092B72, 0x08092B9Bu);
  }
#endif

  TIME(0x08092B9A, 0x08092BA0, platform->qOffsetY < 0 ? 0x08092BEFu : 0x08092BA3u, IW);
  if (platform->qOffsetY >= 0) {
    TIME(0x08092BA2, 0x08092BAE, platform->landings - 1 != 0 ? 0x08092BB1u : 0x08092BD1u, IW, IW);
    if (--platform->landings != 0) {
      // two fifths of the speed, divided by the BIOS through its stub
      TIME(0x08092BB0, 0x08092BB8, 0x080997E5u, IW);
#ifndef MATCHING
      if (gba_clock_swi(0x080997E4, 6, (u32)(platform->qSpeedY * 2), BOUNCE_DIVISOR, 0, NULL) == 0)
        TIME(0x080997E6, 0x080997E6, 0x08092BBBu);
#endif
      platform->qSpeedY = -Div(platform->qSpeedY * 2, BOUNCE_DIVISOR);
      platform->standing = 0;
      platform->qOffsetY = 0;
      TIME(0x08092BBA, 0x08092BC8, 0x08092BEFu, IW, IW, IW);
    } else {
      s->prevVariant = 0xFF;
      s->graphics.anim = ANIM_LAVA;
      s->variant = 0;
      gCurTask->main = CODE(Task_UnderwaterLavaPlatform);
      TIME(0x08092BD0, 0x08092BEC, 0x08092BEFu, IW, IW, IW, IW, IW);
    }
  }

  TIME(0x08092BEE, 0x08092BF2, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08092BF4, 0x08092BF8, 0x080034CDu);
  UpdateSpriteAnimation(s2);
  TIME(0x08092BFA, 0x08092BFE, 0x08004159u);
  DisplaySprite(s2);
  TIME(0x08092C00, 0x08092C0E, BACK);
}

/** TaskDestructor_UnderwaterLavaPlatform, 0x08092C1C: the platform gone, the tiles of its two sprites given back. */
void TaskDestructor_UnderwaterLavaPlatform(struct Task *t) {
  struct UnderwaterLavaPlatform *platform = TASK_DATA(t);
  VramFree(platform->s.graphics.dest);
  VramFree(platform->s2.graphics.dest);
}
