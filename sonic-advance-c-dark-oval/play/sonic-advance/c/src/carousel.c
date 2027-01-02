// Casino Paradise's carousel: a spinning top on a pole that a character running into it grabs on to. It spins
// faster and faster as it slides down its pole, carrying whoever holds it, and at the bottom lets them go curled up,
// thrown the way they chose, or the way they came, as fast as it spun.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "carousel.h"

// the carousel's sprite and its pole's: their tiles and their animations
#define TILES_CAROUSEL 60
#define TILES_CAROUSEL_POLE 10
#define ANIM_CAROUSEL 0x1E7
#define ANIM_CAROUSEL_POLE 0x247
// its sounds, slow, faster and fastest
#define SE_CAROUSEL_A 209
#define SE_CAROUSEL_B 210
#define SE_CAROUSEL_C 211
// how far down its pole it slides, in 8192ths of a pixel, and the frames it waits there before letting go
#define CAROUSEL_BOTTOM 0x3C2A58
#define CAROUSEL_WAIT 300
// the fastest it slides, and how much faster each frame, in 8192ths of a pixel a frame
#define CAROUSEL_TOP_SPEED 0x8000
#define CAROUSEL_SPEED_UP 0x40
// the speeds under which it makes its slow sound and its faster one
#define CAROUSEL_SOUND_B_FROM 0x3200
#define CAROUSEL_SOUND_C_FROM 0x4B00
// how fast a character it takes runs around it, in 256ths of a pixel a frame
#define RIDE_SPEED 0x780
// the character chosen, and the looks Knuckles has holding on to a wall and climbing it
#define CHARACTER_KNUCKLES 2
#define CHARSTATE_KNUCKLES_WALL_FIRST 70
#define CHARSTATE_KNUCKLES_WALL_LAST 75
// the looks of a character holding on to the carousel, and curled up as it lets them go
#define CHARSTATE_CAROUSEL 33
#define CHARSTATE_CURLED 4
// a player's state: in the air, curled up, standing on an object, turning with its run, dead, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
// a character an object carries, which nothing else can then take
#define ITEM_EFFECT_TELEPORT 0x80
// what the solid check says of a character standing on a sprite
#define SOLID_ON_TOP 0x8
// the buttons held, of the + pad
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
// a hitbox that isn't there
#define HITBOX_INACTIVE -1

/** The carousel's task: its entity, its sprite and its pole's, a turn it takes from where a character grabbed it,
 *  how fast it slides, how far down it has slid, the frames it has spun and waited at the bottom, whether the first
 *  character ran into it going right, and which characters hold it, each a bit. */
struct Carousel {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Sprite s2;
  /* 0x6C */ u16 unk6C;
  /* 0x6E */ u16 speed;
  /* 0x70 */ u32 qSlid;
  /* 0x74 */ u16 frames;
  /* 0x76 */ u16 waited;
  /* 0x78 */ u8 wentRight;
  /* 0x79 */ u8 riders;
};

// The processor shifts by a register's lowest byte, and a shift of 32 or more leaves nothing, where C's is undefined:
// the loops go on for as many characters as the act says, past the carousel's two when that number is bigger
#ifdef MATCHING
#define SHIFT_RIGHT(value, n) ((value) >> (n))
#define RIDER_BIT(n) (1 << (n))
#else
#define SHIFT_RIGHT(value, n) (((n) & 0xFF) < 32 ? (value) >> ((n) & 0xFF) : 0)
#define RIDER_BIT(n) (((n) & 0xFF) < 32 ? 1 << ((n) & 0xFF) : 0)
#endif
// whether a character holds the carousel, each a bit of its number
#define GET_BIT(x, n) (SHIFT_RIGHT((x), (n)) & 1)
#define SET_BIT(x, n) ((x) |= RIDER_BIT(n))
#define CLEAR_BIT(x, n) ((x) &= ~RIDER_BIT(n))

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
void VramFree(void *addr);
u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);

/** CreateEntity_Carousel, 0x08085270: the carousel's task for its entity on the map, at the top of its pole and
 *  still, with nobody on it, and its two sprites: the top and its pole. */
void CreateEntity_Carousel(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_CarouselIdle), sizeof(struct Carousel), 0x2000, 0,
                              CODE(TaskDestructor_Carousel));
  struct Carousel *carousel = TASK_DATA(t);
  struct Sprite *s = &carousel->s;
  struct Sprite *s2 = &carousel->s2;

  carousel->base.regionX = regionX;
  carousel->base.regionY = regionY;
  carousel->base.me = me;
  carousel->base.meX = me->x;
  carousel->base.id = id;

  carousel->qSlid = 0;
  carousel->waited = 0;
  carousel->frames = 0;
  carousel->speed = 0;
  carousel->unk6C = 0;
  carousel->wentRight = 0;
  carousel->riders = 0;

  // the sprite's place is where it is in the stage, until its task puts it on the screen
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_CAROUSEL);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_CAROUSEL;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);

  s2->graphics.dest = VramMalloc(TILES_CAROUSEL_POLE);
  s2->graphics.anim = ANIM_CAROUSEL_POLE;
  s2->variant = 0;
  s2->oamFlags = SPRITE_OAM_ORDER(18);
  s2->graphics.size = 0;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant = 0xFF;
  s2->animSpeed = SPRITE_ANIM_SPEED_1;
  s2->palId = 0;
  s2->hitboxes[0].index = HITBOX_INACTIVE;
  s2->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
}

/** Task_CarouselIdle, 0x08085408: the carousel at the top of its pole, solid to stand on. It goes once far off. Each
 *  character alive, but Knuckles holding on to a wall or climbing it, that comes within 8 pixels of its middle across
 *  and from 48 above it to 12 below grabs it: their speed through the air, four times over, is its speed, they run
 *  around it, the way they were going, with nothing pressed, and hold on to it, no longer flying or boosting, and it
 *  starts sliding down with its sound. */
void Task_CarouselIdle(void) {
  struct Carousel *carousel = TASK_DATA(gCurTask);
  struct Sprite *s = &carousel->s;
  struct Sprite *s2 = &carousel->s2;
  s16 worldX, worldY;
  struct MapEntity *me = carousel->base.me;
  s32 i;

  worldX = TO_WORLD_POS(carousel->base.meX, carousel->base.regionX);
  worldY = TO_WORLD_POS(me->y, carousel->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, carousel->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  i = 0;
  do {
#ifdef MATCHING
    // Nothing at run time: given these, the console's compiler works out worldX's shifted copy once, before the
    // loop, and tests i twice before it reads the first character, as the original does.
    s32 j = i + worldX - worldX;
    s32 k = i;
    if (j == 0)
      worldY = worldY;
    if (k == 0)
      worldY = worldY;
#endif
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (PLAYER_AT(i).character == CHARACTER_KNUCKLES) {
        if (((s8)PLAYER_AT(i).unk40 == 70) || ((s8)PLAYER_AT(i).unk40 == 71) || ((s8)PLAYER_AT(i).unk40 == 72)
            || ((s8)PLAYER_AT(i).unk40 == 73) || ((s8)PLAYER_AT(i).unk40 == 74)
            || ((s8)PLAYER_AT(i).unk40 == CHARSTATE_KNUCKLES_WALL_LAST)) {
          continue;
        }
      }

      Coll_Player_PlatformCrumbling(s, worldX, worldY, &PLAYER_AT(i));

      if ((worldX - 8 <= PLAYER_AT(i).x >> 8) && (worldX + 8 >= PLAYER_AT(i).x >> 8)
          && (worldY - 48 <= PLAYER_AT(i).y >> 8) && (worldY + 12 >= PLAYER_AT(i).y >> 8)) {
        SET_BIT(carousel->riders, i);

        carousel->speed = (PLAYER_AT(i).speedAirX < 0 ? -PLAYER_AT(i).speedAirX : PLAYER_AT(i).speedAirX) << 2;

        // a turn of 1024, from where across it they grabbed it
        carousel->unk6C = (Div((((PLAYER_AT(i).x >> 8) - worldX + 48) << 8) << 1, 96) < 0)
                              ? (0x300 - Div((((PLAYER_AT(i).x >> 8) - worldX + 48) << 8) << 1, 96)) & 0x3FF
                              : (0x300 + Div((((PLAYER_AT(i).x >> 8) - worldX + 48) << 8) << 1, 96)) & 0x3FF;

        carousel->qSlid = 0;
        carousel->waited = 0;
        carousel->frames = 0;
        PLAYER_AT(i).speedAirX = 0;

        if (PLAYER_AT(i).speedGroundX > 0) {
          carousel->wentRight = TRUE;
          PLAYER_AT(i).speedGroundX = RIDE_SPEED;
        } else {
          carousel->wentRight = FALSE;
          PLAYER_AT(i).speedGroundX = -RIDE_SPEED;
        }

        PLAYER_AT(i).unk38 = 0;
        PLAYER_AT(i).unk3A = 0;
        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
        PLAYER_AT(i).unk40 = CHARSTATE_CAROUSEL;
        PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
        m4aSongNumStart(SE_CAROUSEL_A);
        gCurTask->main = CODE(Task_RidingCarousel);
        PLAYER_AT(i).itemEffect |= ITEM_EFFECT_TELEPORT;
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  DisplaySprite(s);
  DisplaySprite(s2);
}

/** Task_RidingCarousel, 0x080858B4: the carousel sliding down its pole, two pixels lower than its place. Each
 *  character alive holding it is kept at its middle as it slides. Each not holding it is solid against it, and one
 *  within 8 pixels of its middle across, and from 48 above it to 12 below, grabs it as at its top while it's still
 *  sliding. At the bottom those holding it take a quarter of its speed less 2,000, times two thirds, through the air
 *  and on the ground; until then it slides faster each frame, and its animation runs as fast as it slides. It goes
 *  once far off. At the bottom it waits 300 frames, or for a character holding it to press left or right, and lets
 *  them go, curled up in the air, thrown the way pressed, or with none the way they came, and goes still at the
 *  bottom. A character that dies holding it lets go, and it goes still after it has waited. Its sound plays more often
 *  the faster it spins. */
void Task_RidingCarousel(void) {
  struct Carousel *carousel = TASK_DATA(gCurTask);
  struct Sprite *s = &carousel->s;
  struct Sprite *s2 = &carousel->s2;
  s16 worldX, worldY;
  struct MapEntity *me = carousel->base.me;
  s32 i;

  worldX = TO_WORLD_POS(carousel->base.meX, carousel->base.regionX);
  worldY = TO_WORLD_POS(me->y, carousel->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + (carousel->qSlid >> 13) + 2;
  s2->x = s->x;
  s2->y = s->y + 2;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && GET_BIT(carousel->riders, i)) {
      PLAYER_AT(i).x = worldX << 8;
      PLAYER_AT(i).y = (worldY + (carousel->qSlid >> 13)) << 8;
    }

    if (!GET_BIT(carousel->riders, i)) {
      // how far down it has slid, in pixels
      s16 slid = (s32)(carousel->qSlid << 3) >> 16;

      if ((Coll_Player_PlatformCrumbling(s, worldX, worldY + slid, &PLAYER_AT(i)) & SOLID_ON_TOP)
          && !GET_BIT(carousel->riders, i)) {
        PLAYER_AT(i).y = (worldY + slid) << 8;
      } else if (!Coll_Player_Entity_Intersection(s, worldX, worldY + slid, &PLAYER_AT(i))
                 && !GET_BIT(carousel->riders, i)) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      }

      if ((worldX - 8 <= PLAYER_AT(i).x >> 8) && (worldX + 8 >= PLAYER_AT(i).x >> 8)
          && (worldY + slid - 48 <= PLAYER_AT(i).y >> 8) && (worldY + slid + 12 >= PLAYER_AT(i).y >> 8)) {
        if (carousel->qSlid < CAROUSEL_BOTTOM) {
          SET_BIT(carousel->riders, i);
          PLAYER_AT(i).speedAirX = 0;

          if (PLAYER_AT(i).speedGroundX > 0) {
            PLAYER_AT(i).speedGroundX = RIDE_SPEED;
          } else {
            PLAYER_AT(i).speedGroundX = -RIDE_SPEED;
          }

          PLAYER_AT(i).unk38 = 0;
          PLAYER_AT(i).unk3A = 0;
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          PLAYER_AT(i).unk40 = CHARSTATE_CAROUSEL;
          PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
          PLAYER_AT(i).itemEffect |= ITEM_EFFECT_TELEPORT;
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (carousel->qSlid >= CAROUSEL_BOTTOM) {
    s32 i = 0;
    do {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && GET_BIT(carousel->riders, i)) {
        PLAYER_AT(i).speedAirX = Div(((carousel->speed >> 2) - 2000) << 1, 3);
        PLAYER_AT(i).speedGroundX = Div(((carousel->speed >> 2) - 2000) << 1, 3);
      }
    } while (++i < (s8)gUnknown_03005088);
  } else {
    carousel->speed += CAROUSEL_SPEED_UP;
  }

  if (carousel->speed > CAROUSEL_TOP_SPEED) {
    carousel->speed = CAROUSEL_TOP_SPEED;
  }

  s->animSpeed = Div(carousel->speed * 35, 0xA000);

  if (s->animSpeed > SPRITE_ANIM_SPEED_1) {
    s->animSpeed = SPRITE_ANIM_SPEED_1;
  }

  carousel->qSlid += carousel->speed;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, carousel->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && GET_BIT(carousel->riders, i)) {
      if (carousel->qSlid >= CAROUSEL_BOTTOM) {
        carousel->qSlid = CAROUSEL_BOTTOM;

        if (i == 0) {
          carousel->waited++;
        }

        if (carousel->waited >= CAROUSEL_WAIT || (PLAYER_AT(i).unk38 & (DPAD_LEFT | DPAD_RIGHT))) {
          carousel->waited = CAROUSEL_WAIT;

          if (PLAYER_AT(i).unk38 & DPAD_LEFT) {
            if (PLAYER_AT(i).speedGroundX > 0) {
              PLAYER_AT(i).speedGroundX *= -1;
              PLAYER_AT(i).speedAirX = PLAYER_AT(i).speedGroundX;
            } else {
              PLAYER_AT(i).speedAirX = PLAYER_AT(i).speedGroundX;
            }
          } else if (PLAYER_AT(i).unk38 & DPAD_RIGHT) {
            if (PLAYER_AT(i).speedGroundX < 0) {
              PLAYER_AT(i).speedGroundX *= -1;
              PLAYER_AT(i).speedAirX = PLAYER_AT(i).speedGroundX;
            } else {
              PLAYER_AT(i).speedAirX = PLAYER_AT(i).speedGroundX;
            }
          } else if (carousel->wentRight == FALSE) {
            PLAYER_AT(i).speedGroundX *= -1;
            PLAYER_AT(i).speedAirX = PLAYER_AT(i).speedGroundX;
          } else {
            PLAYER_AT(i).speedAirX = PLAYER_AT(i).speedGroundX;
          }

          CLEAR_BIT(carousel->riders, i);

          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
          PLAYER_AT(i).moveState |= MOVESTATE_FLIP_WITH_MOVE_DIR;
          PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
          PLAYER_AT(i).unk40 = CHARSTATE_CURLED;
          // a block of its own, as the original's is: the compiler keeps nothing it worked out inside it for the
          // speed below
          do {
            STAND_UP(&PLAYER_AT(i));
          } while (0);
          PLAYER_AT(i).speedAirY = 0;

          PLAYER_AT(i).x = worldX << 8;
          gCurTask->main = CODE(Task_ExitCarousel);
          PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_TELEPORT;

          // the character's body drawn in front of the carousel again
          {
            struct PlayerSpriteInfo **body = &PLAYER_AT(i).bodySprite;
            (*body)->s.oamFlags = SPRITE_OAM_ORDER(16);
          }
        }
      }
    } else if (PLAYER_AT(i).moveState & MOVESTATE_DEAD) {
      if (carousel->qSlid > CAROUSEL_BOTTOM) {
        carousel->qSlid = CAROUSEL_BOTTOM;
      }

      PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;

      if (i == 0) {
        carousel->waited++;
      }

      if (carousel->waited > CAROUSEL_WAIT) {
        gCurTask->main = CODE(Task_ExitCarousel);
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  carousel->frames++;

  if (carousel->speed < CAROUSEL_SOUND_B_FROM) {
    if (carousel->speed != 0) {
      if (Mod(carousel->frames, 25) == 0) {
        m4aSongNumStart(SE_CAROUSEL_A);
      }
    }
  } else if (carousel->speed < CAROUSEL_SOUND_C_FROM) {
    if (Mod(carousel->frames, 16) == 0) {
      m4aSongNumStart(SE_CAROUSEL_B);
    }
  } else {
    if (Mod(carousel->frames, 8) == 0) {
      m4aSongNumStart(SE_CAROUSEL_C);
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  DisplaySprite(s2);
}

/** Task_ExitCarousel, 0x08086128: the carousel still at the bottom of its pole, solid to stand on for each character
 *  alive. It goes once far off. */
void Task_ExitCarousel(void) {
  struct Carousel *carousel = TASK_DATA(gCurTask);
  struct Sprite *s = &carousel->s;
  struct Sprite *s2 = &carousel->s2;
  s16 worldX, worldY;
  struct MapEntity *me = carousel->base.me;
  s32 i;

  worldX = TO_WORLD_POS(carousel->base.meX, carousel->base.regionX);
  worldY = TO_WORLD_POS(me->y, carousel->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + (carousel->qSlid >> 13);
  s2->x = s->x;
  s2->y = s->y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      Coll_Player_PlatformCrumbling(s, worldX, worldY + (carousel->qSlid >> 13), &PLAYER_AT(i));
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, carousel->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
  DisplaySprite(s2);
}

/** TaskDestructor_Carousel, 0x080862B0: the carousel's tiles and its pole's given back. */
void TaskDestructor_Carousel(struct Task *t) {
  struct Carousel *carousel = TASK_DATA(t);
  VramFree(carousel->s.graphics.dest);
  VramFree(carousel->s2.graphics.dest);
}
