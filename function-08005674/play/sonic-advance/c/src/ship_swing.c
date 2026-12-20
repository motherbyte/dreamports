// The ship swing: a ship hanging by a chain of five links from a hook, swinging to and fro with the stage's time. A
// character can stand on the hook, and ride the ship, which carries them along as it swings.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "ship_swing.h"

s32 Mod(s32 num, s32 denom);
int Div(int num, int denom);
u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);

/** The sine of each of 1024 steps of a turn, in 16384ths, and a quarter turn more after them for the cosine. */
extern const s16 gSineTable[];

// the sprites of the ship, of a link of its chain and of its hook, and the tiles each takes
#define ANIM_SHIP_SWING 491
#define ANIM_SHIP_SWING_LINK 489
#define ANIM_SHIP_SWING_HOOK 490
#define TILES_SHIP_SWING 30
#define TILES_SHIP_SWING_LINK 1
#define TILES_SHIP_SWING_HOOK 9
// the links of its chain
#define SHIP_SWING_LINKS 5
// the sprite drawn the other way round, for the ship's other half
#define SPRITE_FLIP_X 0x400
// what Coll_Player_PlatformCrumbling says of a player standing on it
#define COLL_STOOD_ON 0x8
// a player's state: standing on an object, a state of its own the game clears with it, and dead
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_20 0x20
#define MOVESTATE_DEAD 0x80
// the frames a character who stepped off the ship can't stand on it again
#define SHIP_LEFT_FRAMES 5

/** The sine and cosine of a step of a turn. */
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])
/** A whole number of pixels in 256ths of a pixel. */
#define Q(n) ((n) * 256)

// whether a character stands on the ship or the hook, each a bit of its number
#define GET_BIT(x, n) (((x) >> (n)) & 1)
#define SET_BIT(x, n) ((x) |= (1 << (n)))
#define CLEAR_BIT(x, n) ((x) &= ~(1 << (n)))

/** The swing's task: its entity, the sprites of its ship, of a link and of its hook, where each character standing on
 *  the ship was across last frame, who stands on the ship, the frames each can't stand on it again, and who stands on
 *  the hook. */
struct ShipSwing {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite ship;
  /* 0x3C */ struct Sprite link;
  /* 0x6C */ struct Sprite hook;
  /* 0x9C */ s32 lastX[2];
  /* 0xA4 */ u8 onShip;
  /* 0xA5 */ u8 leftShip[2];
  /* 0xA7 */ u8 onHook;
};

/** CreateEntity_ShipSwing, 0x0807EFF4: the swing's task for its entity on the map, with nobody on it. */
void CreateEntity_ShipSwing(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_ShipSwing), sizeof(struct ShipSwing), 0x7000, 0,
                              CODE(TaskDestructor_ShipSwing));
  struct ShipSwing *swing = TASK_DATA(t);
  struct Sprite *ship = &swing->ship;
  struct Sprite *link = &swing->link;
  struct Sprite *hook = &swing->hook;

  swing->base.regionX = regionX;
  swing->base.regionY = regionY;
  swing->base.me = me;
  swing->base.meX = me->x;
  swing->base.id = id;

  swing->onShip = 0;
  swing->onHook = 0;
  swing->lastX[0] = 0;
  swing->lastX[1] = 0;
  swing->leftShip[1] = 0;
  swing->leftShip[0] = 0;

  // the ship's place is where it is in the stage, until its task puts it on the screen
  ship->x = TO_WORLD_POS(me->x, regionX);
  ship->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);

  ship->graphics.dest = VramMalloc(TILES_SHIP_SWING);
  ship->oamFlags = SPRITE_OAM_ORDER(4);
  ship->graphics.size = 0;
  ship->graphics.anim = ANIM_SHIP_SWING;
  ship->variant = 0;
  ship->animCursor = 0;
  ship->qAnimDelay = 0;
  ship->prevVariant = 0xFF;
  ship->animSpeed = SPRITE_ANIM_SPEED_1;
  ship->palId = 0;
  ship->hitboxes[0].index = -1;
  ship->frameFlags = SPRITE_PRIORITY(2);

  hook->graphics.dest = VramMalloc(TILES_SHIP_SWING_HOOK);
  hook->oamFlags = SPRITE_OAM_ORDER(18);
  hook->graphics.size = 0;
  hook->graphics.anim = ANIM_SHIP_SWING_HOOK;
  hook->variant = 0;
  hook->animCursor = 0;
  hook->qAnimDelay = 0;
  hook->prevVariant = 0xFF;
  hook->animSpeed = SPRITE_ANIM_SPEED_1;
  hook->palId = 0;
  hook->hitboxes[0].index = -1;
  hook->frameFlags = SPRITE_PRIORITY(2);

  link->graphics.dest = VramMalloc(TILES_SHIP_SWING_LINK);
  link->oamFlags = SPRITE_OAM_ORDER(18);
  link->graphics.size = 0;
  link->graphics.anim = ANIM_SHIP_SWING_LINK;
  link->variant = 0;
  link->animCursor = 0;
  link->qAnimDelay = 0;
  link->prevVariant = 0xFF;
  link->animSpeed = SPRITE_ANIM_SPEED_1;
  link->palId = 0;
  link->hitboxes[0].index = -1;
  link->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(ship);
  UpdateSpriteAnimation(hook);
  UpdateSpriteAnimation(link);
}

/** Task_ShipSwing, 0x0807F1F8: a frame of the swing. The stage's time says how far it has swung, the chain's links
 *  hang one step after another down its line, and the ship hangs at the last, drawn in two halves, one turned the
 *  other way round. A character above the hook can stand on it, and one standing on the ship is carried across as far
 *  as it has moved and held 5 pixels above it; one who steps off it can't stand on it again for 5 frames. It goes when
 *  its place and its ship are both far off the screen. */
void Task_ShipSwing(void) {
  struct Sprite *ship;
  struct Sprite *hook;
  struct Sprite *link;
  s16 worldX, worldY;
  s16 placeX, placeY;
  s32 dirX, dirY;
  s32 alongX;
  s32 alongY;
  u32 swung;
  s16 sine;
  s32 angle;
  s8 lift;
  s32 i;
  u8 j;
  struct MapEntity *me;
  struct ShipSwing *swing;

  swing = TASK_DATA(gCurTask);
  ship = &swing->ship;
  link = &swing->link;
  hook = &swing->hook;
  me = swing->base.me;
  alongX = 0;
  alongY = 0;

  worldX = TO_WORLD_POS(swing->base.meX, swing->base.regionX);
  worldY = TO_WORLD_POS(me->y, swing->base.regionY);

  placeX = worldX;
  placeY = worldY;

  // how far it has swung, there and back every 256 frames
  swung = Mod(gUnknown_03005120 * 2, 0x200);

  if (swung > 0x100) {
    swung -= 0x100;
    swung = 0x100 - swung;

    lift = (SIN(swung * 2) >> 8);
  } else {
    lift = -(SIN(swung * 2) >> 8);
  }

  sine = SIN(((swung - 0x7E) & 0x1FF) * 2);
  angle = ((sine >> 7) & 0x1FF);
  angle *= 2;
  dirX = SIN(angle);
  dirY = COS(angle) + lift;

  ship->x = worldX - gStageCamera.x;
  ship->y = worldY - gStageCamera.y;
  hook->x = worldX - gStageCamera.x;
  hook->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(placeX, placeY) && IS_OUT_OF_CAM_RANGE(ship->x, ship->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, swing->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(hook);

  // the links, each a step further down the chain's line, 1.1 times its direction; after them, where the ship hangs
  for (j = 0; j < SHIP_SWING_LINKS; j++) {
    alongX += Div(dirX * 110, 100);
    alongY += Div(dirY * 110, 100);

    link->x = worldX - gStageCamera.x + (alongX >> 10);
    link->y = worldY - gStageCamera.y + (alongY >> 10);

    if (j == SHIP_SWING_LINKS - 1) {
      link->oamFlags = SPRITE_OAM_ORDER(3);
    } else {
      link->oamFlags = SPRITE_OAM_ORDER(18);
    }

    DisplaySprite(link);
  }

  ship->x = link->x;
  ship->y = link->y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      // the hook, for a character above it
      if (Q(worldY - 4) > PLAYER_AT(i).y) {
        if (Coll_Player_PlatformCrumbling(hook, worldX, worldY, &PLAYER_AT(i)) & COLL_STOOD_ON) {
          if (!GET_BIT(swing->onHook, i)) {
            SET_BIT(swing->onHook, i);
          }
        } else {
          if (GET_BIT(swing->onHook, i)) {
            CLEAR_BIT(swing->onHook, i);
            PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
            PLAYER_AT(i).moveState &= ~MOVESTATE_20;
          }
        }
      }

      // the ship, which carries whoever stands on it as far across as it has moved since last frame
      if (swing->leftShip[i] > 0) {
        swing->leftShip[i]--;
      } else {
        if (Coll_Player_PlatformCrumbling(ship, (alongX >> 10) + worldX, (alongY >> 10) + worldY, &PLAYER_AT(i))
            & COLL_STOOD_ON) {
          if (!GET_BIT(swing->onShip, i)) {
            SET_BIT(swing->onShip, i);
          } else {
            PLAYER_AT(i).x += Q((worldX + (alongX >> 10)) - swing->lastX[i]);
            PLAYER_AT(i).y = Q((worldY - 5 + (alongY >> 10)));
          }

          swing->lastX[i] = worldX + (alongX >> 10);
        } else {
          if (GET_BIT(swing->onShip, i)) {
            CLEAR_BIT(swing->onShip, i);
            swing->leftShip[i] = SHIP_LEFT_FRAMES;
            PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
            PLAYER_AT(i).moveState &= ~MOVESTATE_20;
          }
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  // the ship's two halves, the second the first turned the other way round
  DisplaySprite(ship);
  ship->frameFlags |= SPRITE_FLIP_X;
  DisplaySprite(ship);
  ship->frameFlags &= ~SPRITE_FLIP_X;
}

/** TaskDestructor_ShipSwing, 0x0807F670: the swing gone, the tiles of its ship, its link and its hook given back. */
void TaskDestructor_ShipSwing(struct Task *t) {
  struct ShipSwing *swing = TASK_DATA(t);

  VramFree(swing->ship.graphics.dest);
  VramFree(swing->link.graphics.dest);
  VramFree(swing->hook.graphics.dest);
}
