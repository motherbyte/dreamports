// The water bridge: an arc of running water a character skims across, thrown along it and up by its curve, with a
// splash at their feet, as long as they're in the arc's band of water.
#include "core.h"
#include "malloc.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"
#include "extra_hooks.h"

extern const s16 gSineTable[];
int __divsi3(int numerator, int denominator);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);
void m4aSongNumStartOrChange(u16 song);

// the splash at a character's feet, and the tiles it takes
#define ANIM_WATER_SPLASH 474
#define TILES_WATER_SPLASH 18
// the sound of a character landing on the water
#define SE_WATER_BRIDGE 177
// how deep the arc's band of water is, in pixels
#define BRIDGE_DEPTH 32
// the half turn of the sine table the arc spans
#define HALF_TURN 512
// how much faster the water carries a character each frame, and the most it carries them either way, and how much
// lower than the curve throws them it sends them each frame, in 256ths of a pixel
#define BRIDGE_PUSH 64
#define BRIDGE_MOST_SPEED 0x800
#define BRIDGE_DROP 42
// the character is in the air, has gone into a spin, is dead, is on the water, and isn't steered by the buttons
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_ON_WATER 0x8000
#define MOVESTATE_IGNORE_INPUT 0x200000
// how a character looks thrown in the air, and how tall and wide it is then, in pixels
#define CHARSTATE_HIT_AIR 15
#define THROWN_WIDTH 6
#define THROWN_HEIGHT 9
// the jump and attack buttons, as the player has set them
#define BUTTON_JUMP gUnknown_030060E0[0]
#define BUTTON_ATTACK gUnknown_030060E0[1]

/** The bridge's task: its entity, where it is in the stage, the stretch of the arc, in pixels, its width and height,
 *  the splash's sprite, and its entity's `x` to put back. */
struct WaterBridge {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ s32 worldX;
  /* 0x08 */ s32 worldY;
  /* 0x0C */ s32 left;
  /* 0x10 */ s32 right;
  /* 0x14 */ s32 top;
  /* 0x18 */ s32 bottom;
  /* 0x1C */ s32 width;
  /* 0x20 */ s32 height;
  /* 0x24 */ struct Sprite s;
  /* 0x54 */ u8 unused;
  /* 0x55 */ u8 meX;
};

void Task_WaterBridge(void);
void TaskDestructor_WaterBridge(struct Task *t);

/** CreateEntity_WaterBridge, 0x0804DA48: the bridge's task for its entity, its arc's stretch from the entity's
 *  numbers, in tiles, and the splash's sprite. */
void CreateEntity_WaterBridge(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_WaterBridge), sizeof(struct WaterBridge), 0x2000, 0,
                              CODE(TaskDestructor_WaterBridge));
  struct WaterBridge *bridge = TASK_DATA(t);
  struct Sprite *s;
  s32 worldX, worldY;
  s32 width, height;

  bridge->me = me;
  bridge->meX = me->x;
  bridge->unused = 0;

  // the region's place first, then the entity's in it, as the original adds them
  worldX = (regionX << 8) + me->x * 8;
  worldY = (regionY << 8) + me->y * 8;

  width = me->d[2] * 8;
  height = me->d[3] * 8;

  bridge->worldX = worldX;
  bridge->worldY = worldY;
  bridge->left = worldX + (s8)me->d[0] * 8;
  bridge->top = worldY + (s8)me->d[1] * 8;
  bridge->right = bridge->left + width;
  bridge->bottom = bridge->top + height;
  bridge->width = width;
  bridge->height = height;

  s = &bridge->s;
  s->graphics.dest = VramMalloc(TILES_WATER_SPLASH);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_WATER_SPLASH;
  s->variant = 0;
  s->prevVariant = 0xFF;
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->qAnimDelay = 0;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(1);

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);
}

/** Task_WaterBridge, 0x0804DB44: each character in the arc's stretch and within its band of water, alive, carried
 *  faster along it and thrown up by its curve, unable to steer, with the splash's sound when they land on it and the
 *  splash drawn at their feet. One that leaves the water gets the buttons back, jump and attack held. A dead
 *  character stops the rest of the frame. Off the screen the bridge goes. The splash is drawn as high above the
 *  character's middle as the character is wide, as the original draws it. */
void Task_WaterBridge(void) {
  struct WaterBridge *bridge = TASK_DATA(gCurTask);
  struct Sprite *s;
  struct StagePlayer *p;
  s32 x, y;
  s32 i;

  i = 0;
  do {
    p = PLAYER(i);

    x = p->x >> 8;
    y = (p->y >> 8) + p->unkF;

    if (IS_OUT_OF_DISPLAY_RANGE(bridge->worldX, bridge->worldY)) {
      bridge->me->x = bridge->meX;
      p->moveState &= ~MOVESTATE_ON_WATER;
      TaskDestroy(gCurTask);
      return;
    }

    if (bridge->left <= x && x < bridge->right && bridge->top <= y && y <= bridge->bottom) {
      s32 along;
      s32 surface;

      if (p->moveState & MOVESTATE_DEAD) {
        return;
      }

      // how far along the arc the character is, as a share of the sine table's half turn, divided as the compiler
      // divides, which gives 0 for a bridge with no width
      along = __divsi3((x - bridge->left) << 9, bridge->width);
      along = along >= 0 ? (along > HALF_TURN - 1 ? HALF_TURN - 1 : along) : 0;

      surface = (gSineTable[along] >> 6) * bridge->height;
      surface = ((bridge->bottom << 8) - surface) >> 8;

      if (y >= surface && y <= surface + BRIDGE_DEPTH) {
        s32 slope = gSineTable[along + 256] >> 6;
        s32 speedX, speedY;

        if (!(p->moveState & MOVESTATE_ON_WATER)) {
          m4aSongNumStartOrChange(SE_WATER_BRIDGE);
          p->moveState |= MOVESTATE_ON_WATER;
        }

        if (p->moveState & MOVESTATE_IN_AIR) {
          speedX = p->speedAirX + BRIDGE_PUSH;
        } else {
          speedX = p->speedGroundX + BRIDGE_PUSH;
        }

        if (speedX < -BRIDGE_MOST_SPEED) {
          speedX = -BRIDGE_MOST_SPEED;
        } else if (speedX > BRIDGE_MOST_SPEED) {
          speedX = BRIDGE_MOST_SPEED;
        }

        p->speedGroundX = speedX;
        p->speedAirX = speedX;

        speedY = (((-bridge->height * slope) * speedX) >> 16) - BRIDGE_DROP;
        if (speedY < -BRIDGE_MOST_SPEED) {
          speedY = -BRIDGE_MOST_SPEED;
        } else if (speedY > BRIDGE_MOST_SPEED) {
          speedY = BRIDGE_MOST_SPEED;
        }

        p->speedAirY = speedY;

        Player_TransitionCancelFlyingAndBoost(p);

        p->unk40 = CHARSTATE_HIT_AIR;
        p->moveState &= ~MOVESTATE_4;

        PlayerSetHeight(p, THROWN_HEIGHT);
        p->unkE = THROWN_WIDTH;
        p->unkF = THROWN_HEIGHT;
        p->moveState |= MOVESTATE_IGNORE_INPUT;

        // the buttons pressed this frame and held
        p->unk3A = 0;
        p->unk38 = 0;

        s = &bridge->s;
        s->x = x - gStageCamera.x;
#ifndef MATCHING
        // The Bug fixes extra: the splash as high above the feet as the character is tall, where the original takes
        // away how wide it is and so shows it 3 pixels lower than it was meant to (waterbridges.js).
        if (sa_fixes_on()) s->y = (y - p->unkF) - gStageCamera.y; else
#endif
        s->y = (y - p->unkE) - gStageCamera.y;
        UpdateSpriteAnimation(s);
        DisplaySprite(s);
        continue;
      }
    }

    if (p->moveState & MOVESTATE_IGNORE_INPUT) {
      p->moveState &= ~MOVESTATE_IGNORE_INPUT;
      p->unk38 |= BUTTON_JUMP | BUTTON_ATTACK;
    }
    p->moveState &= ~MOVESTATE_ON_WATER;
  } while (++i < (s8)gUnknown_03005088);
}

/** TaskDestructor_WaterBridge, 0x0804DD90: the bridge gone, its splash's tiles given back. */
void TaskDestructor_WaterBridge(struct Task *t) {
  struct WaterBridge *bridge = TASK_DATA(t);
  struct Sprite *s = &bridge->s;
  TIME(0x0804DD90, 0x0804DD9C, 0x08006C35, IW, IW);
  VramFree(s->graphics.dest);
  TIME(0x0804DD9E, 0x0804DDA0, BACK);
}
