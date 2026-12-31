// The spiked barrel: a barrel that swings to and fro with the stage's time, across or up and down, and turns as it
// goes. Whoever stands on it is carried and sinks it a little, and its spikes hurt whoever touches them while they
// are out.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/spiked_barrel.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "stage_player_extras.h"
#include "task.h"
#include "spiked_barrel.h"

s32 Div(s32 num, s32 denom);
u32 Coll_DamagePlayer(struct StagePlayer *p);
void m4aSongNumStart(u16 n);

extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
// the steps in a full turn of the sine, less one
#define ONE_CYCLE 1023

// the frames the stage has run
#define gStageTime gUnknown_03005120
// how many characters play, one or two
#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)

// the tiles its sprite takes
#define TILES_SPIKED_BARREL 30
// the sound of its spikes hurting
#define SE_SPIKED_BARREL 171
// how fast it swings: the steps through the sine each frame takes
#define SWING_SPEED 4
// where in its swing a barrel starts when it starts from the other side: half way round the 256 frames of a swing
#define SWING_HALF_WAY 0x80
// the frames of a whole swing, less one
#define SWING_FRAMES_MASK 0xFF
// a tile's width in pixels, turned to 256ths of a pixel where used, and the sine's 16384 taken down to one
#define TILE_WIDTH 8
#define SINE_SHIFT 14
// how far it sinks under a character, as a step along the sine: a quarter turn at most, 16 steps a frame
#define SINK_MOST 0x100
#define SINK_STEP 0x10
// the four turns of the barrel, and the frames each stays: longer for those with its spikes out, turns 0 and 2
#define BARREL_TURNS 4
#define FRAMES_SPIKES_OUT 0x30
#define FRAMES_SPIKES_IN 0x10
// a player standing on an object, and one who is dead
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
// a hitbox that isn't there
#define HITBOX_INACTIVE -1

/** The barrel's task: its entity and its sprite with the second box its spikes hurt with, where in its swing it
 *  started, how far it has swung across and down, in 256ths of a pixel, how fast it swings across and down, how far
 *  it has sunk, which of its four turns it shows, and the frames left of that turn. */
struct SpikedBarrel {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Hitbox reserved;   // the spikes' box, s.hitboxes[1]
  /* 0x44 */ u16 phase;
  /* 0x46 */ u16 unk46;
  /* 0x48 */ s32 qOffsetX;
  /* 0x4C */ s32 qOffsetY;
  /* 0x50 */ s16 speedX;
  /* 0x52 */ s16 speedY;
  /* 0x54 */ u16 sink;
  /* 0x56 */ u8 turn;
  /* 0x57 */ u8 turnFrames;
};

/** An animation and which of its variants. */
struct SpikedBarrelAnim {
  /* 0x00 */ u16 anim;
  /* 0x02 */ u16 variant;
};

// the barrel's four turns, of which only the first is read
extern const struct SpikedBarrelAnim gSpikedBarrelAnims[BARREL_TURNS];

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

/** CreateEntity_SpikedBarrel, 0x080904E4: the barrel's task for its entity and its sprite where it is in the stage.
 *  It swings side to side when its entity is wider than tall, up and down otherwise, and starts half way round when
 *  its entity's number that way is below zero. */
void CreateEntity_SpikedBarrel(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t =
      TaskCreate(CODE(Task_SpikedBarrel), sizeof(struct SpikedBarrel), 0x2000, 0, CODE(TaskDestructor_SpikedBarrel));
  struct SpikedBarrel *barrel = TASK_DATA(t);
  struct Sprite *s = &barrel->s;

  barrel->base.regionX = regionX;
  barrel->base.regionY = regionY;
  barrel->base.me = me;
  barrel->base.meX = me->x;
  barrel->base.id = id;

  barrel->qOffsetX = 0;
  barrel->qOffsetY = 0;
  barrel->sink = 0;
  barrel->turn = 0;
  barrel->turnFrames = FRAMES_SPIKES_IN;

  if (me->d[2] > me->d[3]) {
    if ((s8)me->d[0] >= 0) {
      barrel->speedX = SWING_SPEED;
      barrel->phase = 0;
      barrel->speedY = 0;
    } else {
      barrel->speedX = SWING_SPEED;
      barrel->phase = SWING_HALF_WAY;
      barrel->speedY = 0;
    }
  } else {
    if ((s8)me->d[1] >= 0) {
      barrel->speedX = 0;
      barrel->speedY = SWING_SPEED;
      barrel->phase = 0;
    } else {
      barrel->speedX = 0;
      barrel->speedY = SWING_SPEED;
      barrel->phase = SWING_HALF_WAY;
    }
  }

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SPIKED_BARREL);
  s->graphics.anim = gSpikedBarrelAnims[0].anim;
  s->variant = gSpikedBarrelAnims[0].variant;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_SpikedBarrel, 0x08090674: a frame of the barrel, swung along a sine as far as its entity is wide or tall.
 *  Each character standing on it moves as far as it did, and a pixel down onto it; it is solid from above to each,
 *  and while its spikes are out, turns 0 and 2, one whose body touches their box is hurt, with a sound, if the
 *  player is alive. It goes once its place and its sprite are both too far off the screen. Otherwise it sinks
 *  further while a character stands on it and comes back up after, moves on to its next turn when this one's frames
 *  run out, and is drawn. */
void Task_SpikedBarrel(void) {
  struct SpikedBarrel *barrel;
  struct Sprite *s;
  struct StagePlayer *p;
  s16 worldX, worldY;
  struct MapEntity *me;
  s32 movedX;
  s32 movedY = 0;
  s32 beforeX;
  s32 i;

  barrel = TASK_DATA(gCurTask);
  s = &barrel->s;
  me = barrel->base.me;

  if (barrel->speedX != 0) {
    s32 reach;
    beforeX = barrel->qOffsetX;
    reach = (me->d[2] * TILE_WIDTH) << 8;
    barrel->qOffsetX
        = (reach * SIN((barrel->speedX * ((gStageTime + barrel->phase) & SWING_FRAMES_MASK)) & ONE_CYCLE)) >> SINE_SHIFT;
    movedX = barrel->qOffsetX - beforeX;
  } else {
    movedX = 0;
    // the original puts the other way's 0 here
    barrel->qOffsetX = movedY;
  }

  {
    // the original keeps what it moved down in a register it doesn't read again
#ifdef MATCHING
    register s32 diff asm("r6");
#else
    s32 diff;
#endif

    if (barrel->speedY != 0) {
      s32 reach;
      diff = barrel->qOffsetY;
      reach = (me->d[3] * TILE_WIDTH) << 8;
      barrel->qOffsetY
          = (reach * SIN((barrel->speedY * ((gStageTime + barrel->phase) & SWING_FRAMES_MASK)) & ONE_CYCLE)) >> SINE_SHIFT;
      diff = barrel->qOffsetY - diff;
#ifdef MATCHING
      asm("" ::"r"(diff));
#endif
      movedY = diff;
    } else {
      diff = 0;
      movedY = 0;
      barrel->qOffsetY = 0;
    }
  }

  worldX = TO_WORLD_POS(barrel->base.meX, barrel->base.regionX);
  worldY = TO_WORLD_POS(me->y, barrel->base.regionY);

  s->x = worldX - gStageCamera.x + Div(barrel->qOffsetX, 0x100);
  s->y = worldY - gStageCamera.y + Div(barrel->qOffsetY, 0x100);

  i = 0;
  do {
    p = PLAYER(i);

    if ((p->moveState & MOVESTATE_STOOD_ON_OBJ) && ((struct Sprite *)p->unk28 == s)) {
      p->x += movedX;
      p->y += 0x100 + movedY;
    }

#ifndef MATCHING
    // with the bugs fixed it's solid where it's drawn, where the cartridge's two sums are a pixel apart to the left of
    // and above its place (spikedbarrel.js)
    extern int sa_fixes_on(void);
    if (sa_fixes_on())
      Coll_Player_PlatformCrumbling(s, Div(barrel->qOffsetX, 0x100) + worldX, Div(barrel->qOffsetY, 0x100) + worldY, p);
    else
#endif
    Coll_Player_PlatformCrumbling(s, (barrel->qOffsetX >> 8) + worldX, (barrel->qOffsetY >> 8) + worldY, p);

    if ((barrel->turn == 0) || (barrel->turn == 2)) {
      if (s->hitboxes[1].index != HITBOX_INACTIVE) {
        if (BOXES_TOUCH(worldX + Div(barrel->qOffsetX, 0x100), worldY + Div(barrel->qOffsetY, 0x100),
                        s->hitboxes[1], p->x >> 8, p->y >> 8, p->bodySprite->s.hitboxes[0])) {
          if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
            if (Coll_DamagePlayer(p)) {
              m4aSongNumStart(SE_SPIKED_BARREL);
            }
          }
        }
      }
    }
  } while (++i < gNumSingleplayerCharacters);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, barrel->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else if (((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && ((struct Sprite *)gStagePlayer.unk28 == s))
             || ((gNumSingleplayerCharacters == 2)
                 && ((gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ) && ((struct Sprite *)gStagePartner.unk28 == s)))) {
    if (barrel->sink != SINK_MOST) {
      barrel->sink += SINK_STEP;
    }
  } else {
    if (barrel->sink != 0) {
      barrel->sink -= SINK_STEP;
    }
  }

  s->y += (SIN(barrel->sink) >> 12);

  if (--barrel->turnFrames == 0) {
    if (barrel->turn == 0 || barrel->turn == 2) {
      barrel->turnFrames = FRAMES_SPIKES_OUT;
    } else {
      barrel->turnFrames = FRAMES_SPIKES_IN;
    }

    barrel->turn = (barrel->turn + 1) % (u32)BARREL_TURNS;
    s->prevVariant = 0xFF;
    s->variant = barrel->turn;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** TaskDestructor_SpikedBarrel, 0x08090AF8: the barrel's tiles given back. */
void TaskDestructor_SpikedBarrel(struct Task *t) {
  struct SpikedBarrel *barrel = TASK_DATA(t);
  VramFree(barrel->s.graphics.dest);
}
