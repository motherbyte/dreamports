// Casino Paradise's bowls: a funnel that catches a character touching it and whirls them round its middle, starting
// from where they came in and as fast as they came, faster each frame, while it sinks with them 108 pixels into the
// ground. At the bottom it spins them 64 frames more on a narrowing circle, then drops them out curled up, straight
// down, and stays sunk until it's far off.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "bowl.h"

// the bowl's tiles, and how wide it is
#define TILES_BOWL 60
#define BOWL_WIDTH 96
// its sounds: catching a character, and the two as it sinks
#define SE_BOWL 206
#define SE_BOWL_2 207
#define SE_BOWL_3 208
// how deep it sinks, in 8192ths of a pixel (108 pixels)
#define BOWL_BOTTOM 885000
// how fast a character can whirl, in 8192ths of a pixel a frame
#define BOWL_SPEED_MAX 0x8000
// a player's state: in the air, curled up, turning with its run, dead, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
// a character curled up
#define CHARSTATE_SPINATTACK 5
// what keeps the camera and the stage's things from following a character the bowl holds
#define ITEM_EFFECT_TELEPORT 0x80

/** The bowl's task: its entity and sprite, where round it each character started, how fast each whirls, the frames
 *  since it caught them, how deep each has sunk, in 8192ths of a pixel, the frames at the bottom, and a bit for each
 *  character it holds. */
struct Bowl {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u16 angle[2];
  /* 0x40 */ u16 speed[2];
  /* 0x44 */ u16 frames;
  /* 0x48 */ u32 depth[2];
  /* 0x50 */ u8 bottomFrames;
  /* 0x51 */ u8 holding;
};

extern const s16 gSineTable[];
extern const u16 gUnknown_086C8CB4[];   // each level's bowl

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
s32 Div(s32 num, s32 denom);
void VramFree(void *addr);

#define SIN(angle) (gSineTable[(angle)])
#define ABS(value) ((value) < 0 ? -(value) : (value))

// The processor shifts by a register's lowest byte, and a shift of 32 or more leaves nothing, where C's is undefined:
// the loops go on for as many characters as the act says, past the bowl's two when that number is bigger
#ifdef MATCHING
#define SHIFT_RIGHT(value, n) ((value) >> (n))
#define HELD_BIT(n) (1 << (n))
#else
#define SHIFT_RIGHT(value, n) (((n) & 0xFF) < 32 ? (value) >> ((n) & 0xFF) : 0)
#define HELD_BIT(n) (((n) & 0xFF) < 32 ? 1 << ((n) & 0xFF) : 0)
#endif
// whether the bowl holds a character, each a bit of its number
#define HOLDS(bowl, n) (SHIFT_RIGHT((bowl)->holding, (n)) & 1)

/** Where round the bowl a character starts, a quarter turn back, plus how far across it they are, the whole width
 *  being half a turn. */
#define ACROSS_BOWL(i, worldX) (Div((((PLAYER_AT(i).x >> 8) - (worldX) + (BOWL_WIDTH / 2)) << 9), BOWL_WIDTH))

/** CreateEntity_Bowl, 0x08080438: the bowl's task for its entity on the map, holding no one, and its sprite, the
 *  level's own. */
void CreateEntity_Bowl(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Bowl), sizeof(struct Bowl), 0x2000, 0, CODE(TaskDestructor_Bowl));
  struct Bowl *bowl = TASK_DATA(t);
  struct Sprite *s = &bowl->s;

  bowl->base.regionX = regionX;
  bowl->base.regionY = regionY;
  bowl->base.me = me;
  bowl->base.meX = me->x;
  bowl->base.id = id;

  bowl->bottomFrames = 0;
  bowl->speed[0] = 0;
  bowl->speed[1] = 0;
  bowl->depth[0] = 0;
  bowl->depth[1] = 0;
  bowl->angle[0] = 0;
  bowl->angle[1] = 0;
  bowl->holding = 0;

  // the sprite's place is where it is in the stage, until its task puts it on the screen
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_BOWL);
  s->oamFlags = SPRITE_OAM_ORDER(5);
  s->graphics.size = 0;
  s->graphics.anim = gUnknown_086C8CB4[gCurrentLevel];
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_Bowl, 0x0808056C: a frame of the bowl waiting. It goes when far off. Each character alive whose body
 *  touches its box, moved 10 pixels toward them and 5 down, is caught: whirling as fast as they moved across, from
 *  where they came in, with no buttons held, no longer flying or boosting, curled up and held by it, with its sound,
 *  and it starts to spin. */
void Task_Bowl(void) {
  struct Bowl *bowl = TASK_DATA(gCurTask);
  struct Sprite *s = &bowl->s;
  struct MapEntity *me = bowl->base.me;
  s16 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(bowl->base.meX, bowl->base.regionX);
  worldY = TO_WORLD_POS(me->y, bowl->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bowl->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      s16 diff;

      if ((PLAYER_AT(i).x >> 8) > worldX) {
        diff = +10;
      } else {
        diff = -10;
      }

      if (Coll_Player_Entity_Intersection(s, worldX - diff, worldY + 5, &PLAYER_AT(i))) {
        bowl->holding |= HELD_BIT(i);
        bowl->speed[i] = ABS(PLAYER_AT(i).speedAirX) << 2;

        bowl->angle[i] = (ACROSS_BOWL(i, worldX) < 0) ? (0x300 - ACROSS_BOWL(i, worldX)) & 0x3FF
                                                      : (0x300 + ACROSS_BOWL(i, worldX)) & 0x3FF;

        bowl->depth[i] = 0;
        bowl->bottomFrames = 0;
        bowl->frames = 0;

        PLAYER_AT(i).unk38 = 0;
        PLAYER_AT(i).unk3A = 0;

        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));

        PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
        PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;

        m4aSongNumStart(SE_BOWL);
        gCurTask->main = CODE(Task_BowlRotating);

        PLAYER_AT(i).itemEffect |= ITEM_EFFECT_TELEPORT;
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  DisplaySprite(s);
}

/** Task_BowlRotating, 0x08080880: a frame of the bowl spinning, sunk as deep as the deepest character it holds.
 *  Another character alive who touches it is caught too, at the speed and depth of the faster. Each it holds whirls
 *  round its middle on a circle that narrows at the bottom, sinking faster each frame until the bottom, where they
 *  are given the speed to fall out. It goes when far off. At the bottom each is lowered a little more each frame,
 *  and after 64 frames there dropped out of it curled up, as it stays sunk. Its two sounds play 56 and 112 frames
 *  after it caught them. */
void Task_BowlRotating(void) {
  struct Sprite *s;
  struct Bowl *bowl;
  s32 sunk;
  s16 worldX, worldY;
  struct MapEntity *me;
  s32 i;

  bowl = TASK_DATA(gCurTask);
  s = &bowl->s;
  me = bowl->base.me;

  worldX = TO_WORLD_POS(bowl->base.meX, bowl->base.regionX);
  worldY = TO_WORLD_POS(me->y, bowl->base.regionY);

  s->x = worldX - gStageCamera.x;

  if (bowl->depth[0] > bowl->depth[1]) {
    s->y = worldY - gStageCamera.y + (bowl->depth[0] >> 13);
    sunk = (bowl->depth[0] >> 13);
  } else {
    s->y = worldY - gStageCamera.y + (bowl->depth[1] >> 13);
    sunk = (bowl->depth[1] >> 13);
  }

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      s32 from;
      s16 diff;

      if (!HOLDS(bowl, i)) {
        if ((PLAYER_AT(i).x >> 8) > worldX) {
          diff = +10;
        } else {
          diff = -10;
        }

        if (Coll_Player_Entity_Intersection(s, worldX - diff, 13 + worldY + sunk, &PLAYER_AT(i))) {
          // both whirl at the faster one's speed and depth
          if (bowl->speed[0] > bowl->speed[1]) {
            bowl->speed[1] = bowl->speed[0];
            bowl->depth[1] = bowl->depth[0];
          } else {
            bowl->speed[0] = bowl->speed[1];
            bowl->depth[0] = bowl->depth[1];
          }

          bowl->holding |= HELD_BIT(i);

          from = bowl->depth[0] >> 8;
          bowl->angle[i] = (ACROSS_BOWL(i, worldX) < 0) ? (from + 0x300 - ACROSS_BOWL(i, worldX)) & 0x3FF
                                                        : (from + 0x300 + ACROSS_BOWL(i, worldX)) & 0x3FF;

          PLAYER_AT(i).unk38 = 0;
          PLAYER_AT(i).unk3A = 0;

          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));

          PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
          PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;

          PLAYER_AT(i).itemEffect |= ITEM_EFFECT_TELEPORT;
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  // each one held whirls round its middle, 25/50ths of a full sine out, less as they spin at the bottom
  i = 0;
  do {
    if (HOLDS(bowl, i)) {
      s32 theta = ((bowl->depth[i] >> 8) + bowl->angle[i] + ((bowl->bottomFrames & 0xF) << 6)) & 0x3FF;

      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
        PLAYER_AT(i).x = (worldX << 8) + Div(SIN(theta) * 25, bowl->bottomFrames * 4 + 50);
        PLAYER_AT(i).y = (worldY << 8) - 0x1100 + (bowl->depth[i] >> 5);
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  i = 0;
  do {
    if (HOLDS(bowl, i)) {
      if (bowl->depth[i] >= BOWL_BOTTOM) {
        if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
          PLAYER_AT(i).speedAirY = ((bowl->speed[i] >> 2) - 0x7D0) * 2;
        }
      } else {
        bowl->speed[i] += 0x40;
      }

      if (bowl->speed[i] > BOWL_SPEED_MAX) {
        bowl->speed[i] = BOWL_SPEED_MAX;
      }

      // its animation as fast as they whirl, up to its own speed
      s->animSpeed = Div(bowl->speed[i] * 35, 0xA000);
      if (s->animSpeed > SPRITE_ANIM_SPEED_1) {
        s->animSpeed = SPRITE_ANIM_SPEED_1;
      }

      bowl->depth[i] += bowl->speed[i];
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
#ifndef MATCHING
    // with the bugs fixed whoever it holds is let go as it goes, where the cartridge leaves them held by nothing
    // (bowls.js)
    extern int sa_fixes_on(void);
    if (sa_fixes_on()) {
      for (i = 0; i < (s8)gUnknown_03005088; i++) {
        if (HOLDS(bowl, i) && !(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
          PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
          PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
          PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_TELEPORT;
        }
      }
    }
#endif
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bowl->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  i = 0;
  do {
    if (HOLDS(bowl, i) && (bowl->depth[i] >= BOWL_BOTTOM)) {
      bowl->depth[i] = BOWL_BOTTOM;

      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
        if (bowl->bottomFrames < 16) {
          PLAYER_AT(i).y += bowl->bottomFrames * (0xB40 / 16);
        } else {
          PLAYER_AT(i).y += 0xB40;
        }
      }

      // the player's frames at the bottom count for both
      if (i == 0) {
        bowl->bottomFrames++;
      }

      if (bowl->bottomFrames > 64) {
        if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
          PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
          PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;
          PLAYER_AT(i).moveState |= MOVESTATE_FLIP_WITH_MOVE_DIR;
          PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
          PLAYER_AT(i).speedAirX = 0;
          PLAYER_AT(i).speedGroundX = 0;
          PLAYER_AT(i).x = worldX << 8;
          bowl->holding &= ~HELD_BIT(i);
        }

        gCurTask->main = CODE(Task_Bowl3);

        PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_TELEPORT;
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (++bowl->frames > 240) {
    bowl->frames = 240;
  }

  if (bowl->frames == 56) {
    i = 0;
    do {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
        m4aSongNumStart(SE_BOWL_2);
      }
    } while (++i < (s8)gUnknown_03005088);
  } else if (bowl->frames == 112) {
    i = 0;
    do {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
        m4aSongNumStart(SE_BOWL_3);
      }
    } while (++i < (s8)gUnknown_03005088);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_Bowl3, 0x08080F90: a frame of the bowl sunk, 108 pixels down. It goes when far off, and its two sounds play
 *  56 and 112 frames after it caught someone, for each character alive. */
void Task_Bowl3(void) {
  struct Bowl *bowl = TASK_DATA(gCurTask);
  struct Sprite *s = &bowl->s;
  struct MapEntity *me = bowl->base.me;
  s16 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(bowl->base.meX, bowl->base.regionX);
  worldY = TO_WORLD_POS(me->y, bowl->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + 108;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bowl->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (++bowl->frames > 240) {
    bowl->frames = 240;
  }

  if (bowl->frames == 56) {
    i = 0;
    do {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
        m4aSongNumStart(SE_BOWL_2);
      }
    } while (++i < (s8)gUnknown_03005088);
  } else if (bowl->frames == 112) {
    i = 0;
    do {
      if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
        m4aSongNumStart(SE_BOWL_3);
      }
    } while (++i < (s8)gUnknown_03005088);
  }

  DisplaySprite(s);
}

/** TaskDestructor_Bowl, 0x080810E4: frees the bowl's tiles. */
void TaskDestructor_Bowl(struct Task *t) {
  struct Bowl *bowl = TASK_DATA(t);
  VramFree(bowl->s.graphics.dest);
}
