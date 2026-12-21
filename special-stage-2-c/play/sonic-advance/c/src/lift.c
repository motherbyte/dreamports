// Secret Base's lift: a handle on a pole that takes the character who touches it 128 pixels up, holds them there
// until they jump off, waits a second and comes back down.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/crane_claw_and_lift.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "lift.h"
#include "extra_hooks.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void m4aSongNumStop(u16 song);
s32 Div(s32 num, s32 denom);
void VramFree(void *addr);

// the lift's handle and a piece of its pole, and the tiles each takes
#define ANIM_LIFT 545
#define VARIANT_LIFT_POLE 0
#define VARIANT_LIFT_HANDLE 1
#define TILES_LIFT_HANDLE 9
#define TILES_LIFT_POLE 4
// where each sprite is among the others drawn
#define ORDER_LIFT_HANDLE 15
#define ORDER_LIFT_POLE 17
#define PRIORITY_LIFT 2
// a hitbox that isn't there
#define HITBOX_INACTIVE -1

// how far up the lift goes, in pixels, the frames it takes up and down, and the frames it waits at the top once left
#define LIFT_HEIGHT 128
#define LIFT_FRAMES_UP 64
#define LIFT_FRAMES_DOWN 30
#define LIFT_WAIT_FRAMES 60
// the first piece of the pole over the handle, and the three more over it, each as tall as its picture
#define POLE_OVER_HANDLE 16
#define POLE_PIECE_HEIGHT 32
#define POLE_SECOND_PIECE 48
// where the character holds on: beside the handle as they face, and under it
#define HOLD_X_FACING_RIGHT 3
#define HOLD_X_FACING_LEFT 8
#define HOLD_Y 26
// the speed of the jump off the lift, 4 pixels a frame upwards
#define JUMP_OFF_SPEED 0x400
#define BUTTON_JUMP gUnknown_030060E0[0]

#define SE_LIFT 181
#define MOVESTATE_FACING_LEFT 0x1
#ifndef MATCHING
#define MOVESTATE_IN_AIR 0x2
#endif
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
#define IS_ALIVE(p) (!((p)->moveState & MOVESTATE_DEAD))
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
// how the character looks carried, and jumping off: spinning, or Amy's own jump
#define CHARSTATE_CARRIED 38
#define CHARSTATE_SPINATTACK 5
#define CHARSTATE_AMY_JUMP 85
#define CHARACTER_AMY 3

/** The lift's task: its entity, its handle and a piece of its pole, room for a third sprite it doesn't have, how far
 *  it has got in going up or down, how long it still waits at the top, and which character it holds. */
struct Lift {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Sprite s2;
  /* 0x6C */ struct Sprite unused;
  /* 0x9C */ u16 frames;
  /* 0x9E */ u16 wait;
  /* 0xA0 */ s8 playerId;
};

/** CreateEntity_Lift, 0x0808A608: the lift's task for its entity on the map, and its two sprites: the handle and a
 *  piece of the pole, each with its first picture ready. */
void CreateEntity_Lift(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_LiftMain), sizeof(struct Lift), 0x2000, 0, CODE(TaskDestructor_Lift));
  struct Lift *lift = TASK_DATA(t);
  struct Sprite *s = &lift->s;
  struct Sprite *s2 = &lift->s2;

  lift->base.regionX = regionX;
  lift->base.regionY = regionY;
  lift->base.me = me;
  lift->base.meX = me->x;
  lift->base.id = id;

  lift->frames = 0;
  lift->wait = 0;

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_LIFT_HANDLE);
  s->graphics.anim = ANIM_LIFT;
  s->variant = VARIANT_LIFT_HANDLE;
  s->oamFlags = SPRITE_OAM_ORDER(ORDER_LIFT_HANDLE);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(PRIORITY_LIFT);

  s2->graphics.dest = VramMalloc(TILES_LIFT_POLE);
  s2->graphics.anim = ANIM_LIFT;
  s2->variant = VARIANT_LIFT_POLE;
  s2->oamFlags = SPRITE_OAM_ORDER(ORDER_LIFT_POLE);
  s2->graphics.size = 0;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant = 0xFF;
  s2->animSpeed = SPRITE_ANIM_SPEED_1;
  s2->palId = 0;
  s2->hitboxes[0].index = HITBOX_INACTIVE;
  s2->frameFlags = SPRITE_PRIORITY(PRIORITY_LIFT);

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
}

/** Task_LiftMain, 0x0808A768: the lift waiting at the bottom. The first character that touches its handle is held,
 *  stopped and shown carried, its sound starts and it begins to go up. It goes when it's far off. */
void Task_LiftMain(void) {
  s32 i = 0;
  struct Lift *lift = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  struct MapEntity *me = lift->base.me;
  struct Sprite *s = &lift->s;
  struct Sprite *s2 = &lift->s2;

  worldX = TO_WORLD_POS(lift->base.meX, lift->base.regionX);
  worldY = TO_WORLD_POS(me->y, lift->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y - POLE_OVER_HANDLE;

  do {
    struct StagePlayer *p = PLAYER(i);

    if (Coll_Player_Entity_Intersection(s, worldX, worldY, p)) {
      lift->frames = 0;
      lift->playerId = p->playerId;
      p->moveState |= MOVESTATE_IA_OVERRIDE;
#ifndef MATCHING
      // Bug fixes: the character it takes is off the ground from then on (lifts.js)
      if (sa_fixes_on()) p->moveState |= MOVESTATE_IN_AIR;
#endif
      p->speedAirX = 0;
      p->speedGroundX = 0;
      p->speedAirY = 0;
      Player_TransitionCancelFlyingAndBoost(p);
      p->unk40 = CHARSTATE_CARRIED;
      m4aSongNumStart(SE_LIFT);
      p->itemEffect |= ITEM_EFFECT_HELD;
      gCurTask->main = CODE(Task_LiftGoingUp);
      break;
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, lift->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);

  DisplaySprite(s2);
  s2->y = worldY - gStageCamera.y - (POLE_SECOND_PIECE + (0 * POLE_PIECE_HEIGHT));
  DisplaySprite(s2);

  s2->y = worldY - gStageCamera.y - (POLE_SECOND_PIECE + (1 * POLE_PIECE_HEIGHT));
  DisplaySprite(s2);

  s2->y = worldY - gStageCamera.y - (POLE_SECOND_PIECE + (2 * POLE_PIECE_HEIGHT));
  DisplaySprite(s2);
}

/** Task_LiftGoingUp, 0x0808A950 (Task_Lift2): the lift going up 128 pixels over 64 frames with its character holding
 *  on beside it, or let go of if they died, then stopping its sound at the top. */
void Task_LiftGoingUp(void) {
  struct Lift *lift = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  s16 up;
  struct MapEntity *me = lift->base.me;
  struct Sprite *s = &lift->s;
  struct Sprite *s2 = &lift->s2;

  worldX = TO_WORLD_POS(lift->base.meX, lift->base.regionX);
  worldY = TO_WORLD_POS(me->y, lift->base.regionY);

  up = LIFT_HEIGHT - Div((LIFT_FRAMES_UP - lift->frames) * LIFT_HEIGHT, LIFT_FRAMES_UP);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y - up;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y - up - POLE_OVER_HANDLE;

  {
    struct StagePlayer *p = PLAYER(lift->playerId);

    if (IS_ALIVE(p)) {
      if (!(p->moveState & MOVESTATE_FACING_LEFT)) {
        p->x = (worldX - HOLD_X_FACING_RIGHT) << 8;
      } else {
        p->x = (worldX + HOLD_X_FACING_LEFT) << 8;
      }

      p->y = (worldY - up + HOLD_Y) << 8;
    } else {
      p->moveState &= ~MOVESTATE_IA_OVERRIDE;
      gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;
    }

    if (++lift->frames > LIFT_FRAMES_UP) {
      lift->frames = 0;

      m4aSongNumStop(SE_LIFT);

      gCurTask->main = CODE(Task_LiftAtTop);
    }
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
#ifndef MATCHING
    // Bug fixes: going while it holds the player, it lets go of them, who would hang there for good (lifts.js)
    if (sa_fixes_on() && (gStagePlayer.moveState & MOVESTATE_IA_OVERRIDE)) {
      gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
      gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;
    }
#endif
    SET_MAP_ENTITY_NOT_INITIALIZED(me, lift->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);

  DisplaySprite(s2);
  s2->y = worldY - gStageCamera.y - up - (POLE_SECOND_PIECE + (0 * POLE_PIECE_HEIGHT));
  DisplaySprite(s2);

  s2->y = worldY - gStageCamera.y - up - (POLE_SECOND_PIECE + (1 * POLE_PIECE_HEIGHT));
  DisplaySprite(s2);

  s2->y = worldY - gStageCamera.y - up - (POLE_SECOND_PIECE + (2 * POLE_PIECE_HEIGHT));
  DisplaySprite(s2);
}

/** Task_LiftAtTop, 0x0808AB68 (Task_Lift3): the lift held at the top until its character jumps off, spinning
 *  upwards, or dies, then waiting a second before it comes down. It goes when it's far off. */
void Task_LiftAtTop(void) {
  struct Lift *lift = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  struct MapEntity *me = lift->base.me;
  struct Sprite *s = &lift->s;
  struct Sprite *s2 = &lift->s2;
  s32 none = 0;

  worldX = TO_WORLD_POS(lift->base.meX, lift->base.regionX);
  worldY = TO_WORLD_POS(me->y, lift->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y - LIFT_HEIGHT;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y - (LIFT_HEIGHT + POLE_OVER_HANDLE);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
#ifndef MATCHING
    // Bug fixes: going while it holds the player, it lets go of them, who would hang there for good (lifts.js)
    if (sa_fixes_on() && (gStagePlayer.moveState & MOVESTATE_IA_OVERRIDE)) {
      gStagePlayer.moveState &= ~MOVESTATE_IA_OVERRIDE;
      gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;
    }
#endif
    SET_MAP_ENTITY_NOT_INITIALIZED(me, lift->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  {
    struct StagePlayer *p = PLAYER(lift->playerId);

    if (IS_ALIVE(p)) {
      if (p->unk3A & BUTTON_JUMP) {
        p->moveState &= ~MOVESTATE_IA_OVERRIDE;
        p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;

        p->speedAirX = 0;
        p->speedGroundX = 0;
        p->speedAirY = -JUMP_OFF_SPEED;
        Player_TransitionCancelFlyingAndBoost(p);
        lift->frames = 0;
        lift->wait = LIFT_WAIT_FRAMES;
        gCurTask->main = CODE(Task_LiftGoingDown);

        if (p->character != CHARACTER_AMY) {
          p->unk40 = CHARSTATE_SPINATTACK;
        } else {
          p->unk40 = CHARSTATE_AMY_JUMP;
        }

        p->itemEffect &= ~ITEM_EFFECT_HELD;
      }
    } else {
      p->moveState &= ~MOVESTATE_IA_OVERRIDE;
      gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;

      lift->frames = 0;
      lift->wait = LIFT_WAIT_FRAMES;
      gCurTask->main = CODE(Task_LiftGoingDown);
    }
  }

  DisplaySprite(s);

  DisplaySprite(s2);
#ifndef MATCHING
  // Bug fixes: the pole's pieces stay as far apart at the top as on the way, where the cartridge draws them half
  // as far apart (lifts.js)
  if (sa_fixes_on()) {
    s2->y = worldY - gStageCamera.y - (LIFT_HEIGHT + POLE_SECOND_PIECE + (0 * POLE_PIECE_HEIGHT));
  } else
#endif
  s2->y = worldY - gStageCamera.y - none - (LIFT_HEIGHT + POLE_PIECE_HEIGHT + (0 * POLE_OVER_HANDLE));
  DisplaySprite(s2);

#ifndef MATCHING
  if (sa_fixes_on()) {
    s2->y = worldY - gStageCamera.y - (LIFT_HEIGHT + POLE_SECOND_PIECE + (1 * POLE_PIECE_HEIGHT));
  } else
#endif
  s2->y = worldY - gStageCamera.y - none - (LIFT_HEIGHT + POLE_PIECE_HEIGHT + (1 * POLE_OVER_HANDLE));
  DisplaySprite(s2);

#ifndef MATCHING
  if (sa_fixes_on()) {
    s2->y = worldY - gStageCamera.y - (LIFT_HEIGHT + POLE_SECOND_PIECE + (2 * POLE_PIECE_HEIGHT));
  } else
#endif
  s2->y = worldY - gStageCamera.y - none - (LIFT_HEIGHT + POLE_PIECE_HEIGHT + (2 * POLE_OVER_HANDLE));
  DisplaySprite(s2);
}

/** Task_LiftGoingDown, 0x0808AD6C (Task_Lift4): the lift waiting out its second at the top, then coming down over 30
 *  frames, holding nobody, to wait at the bottom again. */
void Task_LiftGoingDown(void) {
  struct Lift *lift = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  s16 up;
  struct MapEntity *me = lift->base.me;
  struct Sprite *s = &lift->s;
  struct Sprite *s2 = &lift->s2;

  worldX = TO_WORLD_POS(lift->base.meX, lift->base.regionX);
  worldY = TO_WORLD_POS(me->y, lift->base.regionY);

  up = Div((LIFT_FRAMES_DOWN - lift->frames) * LIFT_HEIGHT, LIFT_FRAMES_DOWN);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y - up;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y - up - POLE_OVER_HANDLE;

  if (lift->wait > 0) {
    lift->wait--;
  } else if (++lift->frames > LIFT_FRAMES_DOWN) {
    lift->frames = 0;
    lift->playerId = 0;
    gCurTask->main = CODE(Task_LiftMain);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, lift->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);

  DisplaySprite(s2);
  s2->y = worldY - gStageCamera.y - up - (POLE_SECOND_PIECE + (0 * POLE_PIECE_HEIGHT));
  DisplaySprite(s2);

  s2->y = worldY - gStageCamera.y - up - (POLE_SECOND_PIECE + (1 * POLE_PIECE_HEIGHT));
  DisplaySprite(s2);

  s2->y = worldY - gStageCamera.y - up - (POLE_SECOND_PIECE + (2 * POLE_PIECE_HEIGHT));
  DisplaySprite(s2);
}

/** TaskDestructor_Lift, 0x0808AF5C: the lift gone, the tiles of its handle and its pole given back. */
void TaskDestructor_Lift(struct Task *t) {
  struct Lift *lift = TASK_DATA(t);
  VramFree(lift->s.graphics.dest);
  VramFree(lift->s2.graphics.dest);
}
