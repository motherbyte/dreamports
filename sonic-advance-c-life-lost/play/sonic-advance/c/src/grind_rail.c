// The grind rail: where a rail starts, Sonic or Amy running onto it at speed grinds along it, and where it ends they
// jump off, or higher with the jump button pressed before its middle. Tails and Knuckles pass by it.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "time_objects.h"
#include "spring.h"
#include "extra_hooks.h"

// the characters, as the player's `character` says them
#define CHARACTER_TAILS 1
#define CHARACTER_KNUCKLES 2
#define CHARACTER_AMY 3

#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_DEAD 0x80
// on a rail, grinding
#define MOVESTATE_GRINDING 0x1000000
// the character on a rail, which the player's code takes as theirs to move
#define ITEM_EFFECT_GRINDING 0x80
// how the character looks jumping off the rail's end, and jumping higher off it
#define CHARSTATE_RAIL_JUMP 17
#define CHARSTATE_RAIL_EXTRA_JUMP 20

#define SE_GRINDING 114
#define SE_JUMP 116
#define SE_AMY_GRINDING 134

// the slowest a character grinds, how fast they go up off the rail's end, and with the jump button, all in 256ths
// of a pixel a frame
#define GRIND_SPEED_MIN 0x80
#define RAIL_JUMP_SPEED 0x4E0
#define RAIL_EXTRA_JUMP_SPEED 0x700
// how long the grinding sound waits, in frames
#define GRINDING_SOUND_WAIT 60

/** A rail's start or end: its entity, the region it's in, and its `x` to put back. It asks for no more room than
 *  those take. */
struct GrindRail {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ u16 regionX;
  /* 0x06 */ u16 regionY;
  /* 0x08 */ u8 meX;
};
#define GRIND_RAIL_SIZE 9

/** The grinding sound's wait: the frames gone by. It asks for no more room than they take. */
struct GrindingSoundLater {
  u16 frames;
};
#define GRINDING_SOUND_LATER_SIZE 2

extern struct PlayerSpriteInfo gUnknown_03005BE0;  // the player's body sprite
void m4aSongNumStop(u16 n);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
struct Task *CreateGrindEffect(void);
void Task_GrindRailStart(void);
void Task_GrindRailEnd(void);
void Task_GrindingSoundLater(void);

/** Task_GrindRailStart, 0x08023AD8: Sonic or Amy inside the rail's start, as wide and high as its entity's numbers say,
 *  not rising, and going right, put on the rail at half a pixel a frame or faster: on the other layer of the stage's
 *  map, the sprite at priority 1, with the grinding sound and its effect. Until the start is off the screen. */
void Task_GrindRailStart(void) {
  struct GrindRail *rail;
  struct MapEntity *me;
  u8 meX;
  u16 regionX, regionY;
  s16 worldX, worldY;

  if (gStagePlayer.character == CHARACTER_TAILS || gStagePlayer.character == CHARACTER_KNUCKLES) {
    TIME(0x08023AD8, 0x08023AF6, 0x08023AF9u, IW);
    TIME(0x08023AF8, 0x08023AF8, 0x08023C41u);
    TIME(0x08023C40, 0x08023C4C, BACK);
    return;
  }
  TIME(0x08023AD8, 0x08023AF6, 0x08023AFBu, IW);

  rail = TASK_DATA(gCurTask);
  me = rail->me;
  meX = TASK_MEMBER(GrindRail, gCurTask,u8, meX);
  regionX = TASK_MEMBER(GrindRail, gCurTask,u16, regionX);
  regionY = TASK_MEMBER(GrindRail, gCurTask,u16, regionY);

  worldX = TO_WORLD_POS(meX, regionX);
  worldY = TO_WORLD_POS(me->y, regionY);

  TIME(0x08023AFA, 0x08023B3C, (gStagePlayer.moveState & MOVESTATE_DEAD) ? 0x08023B3Fu : 0x08023B41u, IW, IW, IW, IW,
       IW, IW, EW, IW);
#ifndef MATCHING
  if (gStagePlayer.moveState & MOVESTATE_DEAD) TIME(0x08023B3E, 0x08023B3E, 0x08023C41u);
#endif
  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
#ifndef MATCHING
    s32 x = gStagePlayer.x >> 8, y = gStagePlayer.y >> 8;

    TIME(0x08023B40, 0x08023B50, worldX > x ? 0x08023BFBu : 0x08023B53u, IW);
    if (worldX <= x) {
      TIME(0x08023B52, 0x08023B5A, worldX + me->d[2] * 8 < x ? 0x08023BFBu : 0x08023B5Du, EW);
      if (worldX + me->d[2] * 8 >= x) {
        TIME(0x08023B5C, 0x08023B64, worldY > y ? 0x08023BFBu : 0x08023B67u, IW);
        if (worldY <= y) {
          TIME(0x08023B66, 0x08023B6E, worldY + me->d[3] * 8 < y ? 0x08023BFBu : 0x08023B71u, EW);
          if (worldY + me->d[3] * 8 >= y) {
            TIME(0x08023B70, 0x08023B7A, (gStagePlayer.moveState & MOVESTATE_GRINDING) ? 0x08023BFBu : 0x08023B7Du);
            if (!(gStagePlayer.moveState & MOVESTATE_GRINDING)) {
              TIME(0x08023B7C, 0x08023B82, gStagePlayer.speedAirY < 0 ? 0x08023BFBu : 0x08023B85u, IW);
              if (gStagePlayer.speedAirY >= 0) {
                TIME(0x08023B84, 0x08023B8C, gStagePlayer.speedAirX <= 0 ? 0x08023BFBu : 0x08023B8Fu, IW, IW);
              }
            }
          }
        }
      }
    }
#endif
    // the start's left and top numbers aren't read: a start is always at the left of its rail
    if ((worldX <= (gStagePlayer.x >> 8)) && (worldX + me->d[2] * 8 >= (gStagePlayer.x >> 8))
        && (worldY <= (gStagePlayer.y >> 8)) && (worldY + me->d[3] * 8 >= (gStagePlayer.y >> 8))
        && !(gStagePlayer.moveState & MOVESTATE_GRINDING) && (gStagePlayer.speedAirY >= 0) && (gStagePlayer.speedAirX > 0)) {
      TIME(0x08023B8E, 0x08023B90, gStagePlayer.speedAirX >= GRIND_SPEED_MIN ? 0x08023B95u : 0x08023B93u);
#ifndef MATCHING
      if (gStagePlayer.speedAirX < GRIND_SPEED_MIN) TIME(0x08023B92, 0x08023B92, 0x08023B95u);
#endif
      gStagePlayer.speedAirX = gStagePlayer.speedAirX > GRIND_SPEED_MIN ? gStagePlayer.speedAirX : GRIND_SPEED_MIN;

      gStagePlayer.moveState |= MOVESTATE_GRINDING;
      gStagePlayer.unk27 ^= 1;
      gUnknown_03005BE0.s.frameFlags &= ~SPRITE_PRIORITY(3);
      gUnknown_03005BE0.s.frameFlags |= SPRITE_PRIORITY(1);
      gStagePlayer.itemEffect |= ITEM_EFFECT_GRINDING;

      TIME(0x08023B94, 0x08023BCA, gStagePlayer.character == CHARACTER_AMY ? 0x08023BCDu : 0x08023BF1u, IW, IW, IW, IW,
           IW, IW, IW, IW);
      if (gStagePlayer.character == CHARACTER_AMY) {
        TIME(0x08023BCC, 0x08023BD0, 0x080977E5u);
        m4aSongNumStart(SE_AMY_GRINDING);
        TIME(0x08023BD2, 0x08023BD2, 0x08023BF7u);
      } else {
        TIME(0x08023BF0, 0x08023BF4, 0x080977E5u);
        m4aSongNumStart(SE_GRINDING);
      }

      TIME(0x08023BF6, 0x08023BF8, 0x0804088Du);
      CreateGrindEffect();
    }

    // from here on, its place on the screen
    worldX -= gStageCamera.x;
    worldY -= gStageCamera.y;

    TIME(0x08023BFA, 0x08023C1E, (u16)(worldX + 128) > 240 + 256 ? 0x08023C35u : 0x08023C21u, IW, IW);
    TIME_RANGE(worldX, worldY, 0x08023C20, 0x08023C2A, 0, 0x08023C2C, 0x08023C32, 0, 0x08023C35u, 0x08023C41u);
    if (IS_OUT_OF_CAM_RANGE(worldX, worldY)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, meX);
      TIME(0x08023C34, 0x08023C3E, 0x08001621u, EW, IW);
      TaskDestroy(gCurTask);
      TIME(0x08023C40, 0x08023C4C, BACK);
      return;
    }
  }
  TIME(0x08023C40, 0x08023C4C, BACK);
}

/** Task_GrindRailEnd, 0x08023C58: Sonic or Amy grinding inside the rail's end, as wide and high as its entity's numbers
 *  say, past its middle jump off, and before it, with the jump button pressed, jump off higher: in the air, off the
 *  rail and back on the layer they came from, with the sprite at priority 2 again. Until the end is off the screen. */
void Task_GrindRailEnd(void) {
  struct GrindRail *rail;
  struct MapEntity *me;
  u8 meX;
  u16 regionX, regionY;
  s16 worldX, worldY;
  s16 screenX, screenY;

  if (gStagePlayer.character == CHARACTER_TAILS || gStagePlayer.character == CHARACTER_KNUCKLES) {
    TIME(0x08023C58, 0x08023C74, 0x08023C77u, IW);
    TIME(0x08023C76, 0x08023C76, 0x08023E77u);
    TIME(0x08023E76, 0x08023E84, BACK);
    return;
  }

  rail = TASK_DATA(gCurTask);
  me = rail->me;
  meX = TASK_MEMBER(GrindRail, gCurTask,u8, meX);
  regionX = TASK_MEMBER(GrindRail, gCurTask,u16, regionX);
  regionY = TASK_MEMBER(GrindRail, gCurTask,u16, regionY);

  worldX = TO_WORLD_POS(meX, regionX);
  worldY = TO_WORLD_POS(me->y, regionY);

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
#ifndef MATCHING
    // with the bugs fixed a character grinding too fast to be found inside the end, up to 32 pixels past it, comes
    // off the rail all the same: in the air, back on the layer they came from, with no jump (grindrails.js)
    if (sa_fixes_on() && (gStagePlayer.moveState & MOVESTATE_GRINDING)
        && !((worldX <= (gStagePlayer.x >> 8)) && (worldX + me->d[2] * 8 >= (gStagePlayer.x >> 8))
             && (worldY <= (gStagePlayer.y >> 8)) && (worldY + me->d[3] * 8 >= (gStagePlayer.y >> 8)))
        && (gStagePlayer.x >> 8) > worldX + ((me->d[2] * 8) >> 1) && (gStagePlayer.x >> 8) <= worldX + me->d[2] * 8 + 32
        && (gStagePlayer.y >> 8) >= worldY) {
      if (gStagePlayer.character == CHARACTER_AMY) {
        m4aSongNumStop(SE_AMY_GRINDING);
      } else {
        m4aSongNumStop(SE_GRINDING);
      }

      Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
      gStagePlayer.unk40 = CHARSTATE_RAIL_JUMP;
      gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      gStagePlayer.moveState &= ~MOVESTATE_GRINDING;
      gStagePlayer.unk27 ^= 1;
      gStagePlayer.itemEffect &= ~ITEM_EFFECT_GRINDING;
      gUnknown_03005BE0.s.frameFlags &= ~SPRITE_PRIORITY(3);
      gUnknown_03005BE0.s.frameFlags |= SPRITE_PRIORITY(2);
    }
#endif
    // the end's left and top numbers aren't read: an end is always at the left of where its rail stops
    if ((worldX <= (gStagePlayer.x >> 8)) && (worldX + me->d[2] * 8 >= (gStagePlayer.x >> 8))
        && (worldY <= (gStagePlayer.y >> 8)) && (worldY + me->d[3] * 8 >= (gStagePlayer.y >> 8))
        && (gStagePlayer.moveState & MOVESTATE_GRINDING)) {
      if ((gStagePlayer.x >> 8) > worldX + ((me->d[2] * 8) >> 1)) {
        gStagePlayer.speedAirY = -RAIL_JUMP_SPEED;

        if (gStagePlayer.character == CHARACTER_AMY) {
          m4aSongNumStop(SE_AMY_GRINDING);
        } else {
          m4aSongNumStop(SE_GRINDING);
        }

        m4aSongNumStart(SE_JUMP);
        Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
        gStagePlayer.unk40 = CHARSTATE_RAIL_JUMP;
        gStagePlayer.moveState |= MOVESTATE_IN_AIR;
        gStagePlayer.moveState &= ~MOVESTATE_GRINDING;
        gStagePlayer.unk27 ^= 1;
        gStagePlayer.itemEffect &= ~ITEM_EFFECT_GRINDING;
        gUnknown_03005BE0.s.frameFlags &= ~SPRITE_PRIORITY(3);
        gUnknown_03005BE0.s.frameFlags |= SPRITE_PRIORITY(2);
      } else if (gInput & gUnknown_030060E0[0]) {
        gStagePlayer.speedAirY = -RAIL_EXTRA_JUMP_SPEED;

        if (gStagePlayer.character == CHARACTER_AMY) {
          m4aSongNumStop(SE_AMY_GRINDING);
        } else {
          m4aSongNumStop(SE_GRINDING);
        }

        m4aSongNumStart(SE_JUMP);
        Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
        gStagePlayer.unk40 = CHARSTATE_RAIL_EXTRA_JUMP;
        gUnknown_03005BE0.s.variant = 0;
        gStagePlayer.moveState |= MOVESTATE_IN_AIR;
        gStagePlayer.moveState &= ~MOVESTATE_GRINDING;
        gStagePlayer.unk27 ^= 1;
        gStagePlayer.itemEffect &= ~ITEM_EFFECT_GRINDING;
        gUnknown_03005BE0.s.frameFlags &= ~SPRITE_PRIORITY(3);
        gUnknown_03005BE0.s.frameFlags |= SPRITE_PRIORITY(2);
      }
    }

    screenX = worldX - gStageCamera.x;
    screenY = worldY - gStageCamera.y;

    if (IS_OUT_OF_CAM_RANGE(screenX, screenY)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, meX);
      TaskDestroy(gCurTask);
      return;
    }
  }
}

/** CreateGrindingSoundLater, 0x08023EA0: the grinding sound, a second from now. Nothing in the game calls it. */
void CreateGrindingSoundLater(void) {
  struct Task *t = TaskCreate(CODE(Task_GrindingSoundLater), GRINDING_SOUND_LATER_SIZE, 0x2000, 0, NULL);
  ((struct GrindingSoundLater *)TASK_DATA(t))->frames = 0;
}

/** Task_GrindingSoundLater, 0x08023ECC: the grinding sound once a second has gone by. */
void Task_GrindingSoundLater(void) {
  struct GrindingSoundLater *later = TASK_DATA(gCurTask);

  if (++later->frames > GRINDING_SOUND_WAIT) {
    m4aSongNumStart(SE_GRINDING);
    TaskDestroy(gCurTask);
  }
}

/** CreateEntity_GrindRail_Start, 0x08023F00: a rail's start's task for its entity. */
void CreateEntity_GrindRail_Start(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_GrindRailStart), GRIND_RAIL_SIZE, 0x2000, 0, NULL);

  TASK_MEMBER(GrindRail, t,u16, regionX) = regionX;
  TASK_MEMBER(GrindRail, t,u16, regionY) = regionY;
  TASK_MEMBER(GrindRail, t,struct MapEntity *, me) = me;
  TASK_MEMBER(GrindRail, t,u8, meX) = me->x;
  SET_MAP_ENTITY_INITIALIZED(me);
}

/** CreateEntity_GrindRail_End, 0x08023F64: a rail's end's task for its entity, at a priority of its own. */
void CreateEntity_GrindRail_End(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_GrindRailEnd), GRIND_RAIL_SIZE, 0x900, 0, NULL);

  TASK_MEMBER(GrindRail, t,u16, regionX) = regionX;
  TASK_MEMBER(GrindRail, t,u16, regionY) = regionY;
  TASK_MEMBER(GrindRail, t,struct MapEntity *, me) = me;
  TASK_MEMBER(GrindRail, t,u8, meX) = me->x;
  SET_MAP_ENTITY_INITIALIZED(me);
}
