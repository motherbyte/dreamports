// Secret Base's crane: a claw hanging on its cable that grabs a character under it, lifts them, carries them along its
// rail as far as its entity says, lets go, and goes back.
#include "core.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"

// its claw, a link of its cable and its handles, and the tiles each takes
#define ANIM_CRANE_CLAW 498
#define ANIM_ANCHOR_HANDLES 503
#define TILES_CRANE_CLAW 30
#define TILES_CRANE_CABLE 3
#define TILES_ANCHOR_HANDLES 1

#define SE_LIFT 181
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
#define IS_ALIVE(p) (!((p)->moveState & MOVESTATE_DEAD))
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
// how the character looks carried, and let go
#define CHARSTATE_CARRIED 38
#define CHARSTATE_LET_GO 18

/** The crane's task: its entity, its claw, a link of its cable and its handles, how far it has got in what it's
 *  doing, how long it has waited since letting go, and which character it holds. */
struct CraneClaw {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Sprite s2;
  /* 0x6C */ struct Sprite s3;
  /* 0x9C */ u16 unk9C;
  /* 0x9E */ u16 unk9E;
  /* 0xA0 */ s8 playerId;
};

extern u8 gUnknown_03005088;   // how many characters play the act

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void m4aSongNumStop(u16 n);
s32 Div(s32 num, s32 denom);

void Task_CraneClawMain(void);
void Task_CraneClaw2(void);
void Task_CraneClaw3(void);
void Task_CraneClaw4(void);
void Task_CraneClaw5(void);
void Task_CraneClaw6(void);
void Task_CraneClaw7(void);
void Task_CraneClaw8(void);
void sub_808B230(struct Task *t);   // TaskDestructor_CraneClaw, in secret_base_objects.c

/** CreateEntity_CraneClaw, 0x08089738: the crane's task for its entity on the map, holding nobody, and its three
 *  sprites: the claw, a link of the cable and the handles. */
void CreateEntity_CraneClaw(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_CraneClawMain), sizeof(struct CraneClaw), 0x2000, 0, CODE(sub_808B230));
  struct CraneClaw *crane = TASK_DATA(t);
  struct Sprite *s = &crane->s;
  struct Sprite *s2 = &crane->s2;
  struct Sprite *s3 = &crane->s3;

  crane->base.regionX = regionX;
  crane->base.regionY = regionY;
  crane->base.me = me;
  crane->base.meX = me->x;
  crane->base.id = id;

  crane->unk9C = 0;
  crane->unk9E = 0;
  crane->playerId = 0;

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_CRANE_CLAW);
  s->graphics.anim = ANIM_CRANE_CLAW;
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  s2->graphics.dest = VramMalloc(TILES_CRANE_CABLE);
  s2->graphics.anim = ANIM_CRANE_CLAW;
  s2->variant = 3;
  s2->oamFlags = SPRITE_OAM_ORDER(17);
  s2->graphics.size = 0;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant = 0xFF;
  s2->animSpeed = SPRITE_ANIM_SPEED_1;
  s2->palId = 0;
  s2->hitboxes[0].index = -1;
  s2->frameFlags = SPRITE_PRIORITY(2);

  s3->graphics.dest = VramMalloc(TILES_ANCHOR_HANDLES);
  s3->graphics.anim = ANIM_ANCHOR_HANDLES;
  s3->variant = 0;
  s3->oamFlags = SPRITE_OAM_ORDER(17);
  s3->graphics.size = 0;
  s3->animCursor = 0;
  s3->qAnimDelay = 0;
  s3->prevVariant = 0xFF;
  s3->animSpeed = SPRITE_ANIM_SPEED_1;
  s3->palId = 0;
  s3->hitboxes[0].index = -1;
  s3->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_CraneClawMain, 0x080898F8: the crane waiting, its claw 48 pixels down its cable, which closes on the first
 *  character that touches it and starts its sound, and goes when it's far off. */
void Task_CraneClawMain(void) {
  s32 i = 0;
  struct CraneClaw *crane = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  struct MapEntity *me = crane->base.me;
  struct Sprite *s = &crane->s;
  struct Sprite *s2 = &crane->s2;
  struct Sprite *s3 = &crane->s3;

  worldX = TO_WORLD_POS(crane->base.meX, crane->base.regionX);
  worldY = TO_WORLD_POS(me->y, crane->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + 48;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y;
  s3->x = worldX - gStageCamera.x;
  s3->y = worldY - gStageCamera.y;

  do {
    struct StagePlayer *p = PLAYER(i);

    if (Coll_Player_Entity_Intersection(s, worldX, worldY + 48, p)) {
      crane->unk9C = 0;
      crane->playerId = p->playerId;
      s->variant = 1;
      p->moveState |= MOVESTATE_IA_OVERRIDE;
      gStagePlayer.itemEffect |= ITEM_EFFECT_HELD;
      gCurTask->main = CODE(Task_CraneClaw2);
      m4aSongNumStart(SE_LIFT);
      break;
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, crane->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  s2->y = worldY - gStageCamera.y + 24;
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  UpdateSpriteAnimation(s3);
  DisplaySprite(s3);
}

/** Task_CraneClaw2, 0x08089AE8: the claw closed on its character for 4 frames, holding them 104 pixels under its
 *  entity, then starting to lift them, still. */
void Task_CraneClaw2(void) {
  struct CraneClaw *crane = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  struct MapEntity *me = crane->base.me;
  struct Sprite *s = &crane->s;
  struct Sprite *s2 = &crane->s2;
  struct Sprite *s3 = &crane->s3;

  worldX = TO_WORLD_POS(crane->base.meX, crane->base.regionX);
  worldY = TO_WORLD_POS(me->y, crane->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + 48;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y;
  s3->x = worldX - gStageCamera.x;
  s3->y = worldY - gStageCamera.y;

  {
    struct StagePlayer *p = PLAYER(crane->playerId);

    if (IS_ALIVE(p)) {
      p->x = worldX << 8;
      p->y = (worldY + 104) << 8;
    }

    if (++crane->unk9C >= 4) {
      crane->unk9C = 0;

      if (IS_ALIVE(p)) {
        p->speedAirX = 0;
        p->speedGroundX = 0;
        p->speedAirY = 0;
        Player_TransitionCancelFlyingAndBoost(p);
        p->unk40 = CHARSTATE_CARRIED;
      }
      gCurTask->main = CODE(Task_CraneClaw3);
    }
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, crane->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  s2->y = worldY - gStageCamera.y + 24;
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  UpdateSpriteAnimation(s3);
  DisplaySprite(s3);
}

/** Task_CraneClaw3, 0x08089CBC: the claw going up its cable over 30 frames with its character under it, then starting
 *  along its rail. */
void Task_CraneClaw3(void) {
  struct CraneClaw *crane = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  s16 down;
  struct MapEntity *me = crane->base.me;
  struct Sprite *s = &crane->s;
  struct Sprite *s2 = &crane->s2;
  struct Sprite *s3 = &crane->s3;

  worldX = TO_WORLD_POS(crane->base.meX, crane->base.regionX);
  worldY = TO_WORLD_POS(me->y, crane->base.regionY);

  down = Div((30 - crane->unk9C) * 48, 30);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + down;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y;
  s3->x = worldX - gStageCamera.x;
  s3->y = worldY - gStageCamera.y;

  {
    struct StagePlayer *p = PLAYER(crane->playerId);

    if (IS_ALIVE(p)) {
      p->x = worldX << 8;
      p->y = (worldY + down + 56) << 8;
    }

    if (++crane->unk9C > 30) {
      crane->unk9C = 0;

      if (IS_ALIVE(p)) {
        p->speedAirX = 0;
        p->speedGroundX = 0;
        p->speedAirY = 0;
        Player_TransitionCancelFlyingAndBoost(p);
        p->unk40 = CHARSTATE_CARRIED;
      }
      gCurTask->main = CODE(Task_CraneClaw4);
    }
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, crane->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  s2->y = worldY - gStageCamera.y + (down >> 1);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  UpdateSpriteAnimation(s3);
  DisplaySprite(s3);
}

/** Task_CraneClaw4, 0x08089EBC: the claw going along its rail 2 pixels a frame with its character, and letting them
 *  go, its sound stopped, once it's as far as its entity's third number says, in tiles. */
void Task_CraneClaw4(void) {
  struct CraneClaw *crane = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  struct MapEntity *me = crane->base.me;
  struct Sprite *s = &crane->s;
  struct Sprite *s3 = &crane->s3;
  s16 along;

  worldX = TO_WORLD_POS(crane->base.meX, crane->base.regionX);
  worldY = TO_WORLD_POS(me->y, crane->base.regionY);

  along = (crane->unk9C * 2);
  s->x = worldX - gStageCamera.x + along;
  s->y = worldY - gStageCamera.y;
  s3->x = worldX - gStageCamera.x + along;
  s3->y = worldY - gStageCamera.y;

  {
    struct StagePlayer *p = PLAYER(crane->playerId);

    if (IS_ALIVE(p)) {
      p->x = (worldX + along) << 8;
      p->y = (worldY + 56) << 8;
    }

    if (along > me->d[2] * 8) {
      if (IS_ALIVE(p)) {
        p->moveState &= ~MOVESTATE_IA_OVERRIDE;

        p->speedAirX = 0;
        p->speedGroundX = 0;
        p->speedAirY = 0;
        Player_TransitionCancelFlyingAndBoost(p);
        p->unk40 = CHARSTATE_LET_GO;
      }

      crane->unk9E = 0;
      s->variant = 2;
      m4aSongNumStop(SE_LIFT);

      gCurTask->main = CODE(Task_CraneClaw5);
      p->itemEffect &= ~ITEM_EFFECT_HELD;
    } else {
      crane->unk9C++;
    }
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, crane->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s3);
  DisplaySprite(s3);
}

/** Task_CraneClaw5, 0x0808A09C: the claw open at the end of its rail for 30 frames, before it goes back. */
void Task_CraneClaw5(void) {
  struct CraneClaw *crane = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  struct MapEntity *me = crane->base.me;
  struct Sprite *s = &crane->s;
  struct Sprite *s3 = &crane->s3;
  s16 along;

  worldX = TO_WORLD_POS(crane->base.meX, crane->base.regionX);
  worldY = TO_WORLD_POS(me->y, crane->base.regionY);

  along = (crane->unk9C * 2);
  s->x = worldX - gStageCamera.x + along;
  s->y = worldY - gStageCamera.y;
  s3->x = worldX - gStageCamera.x + along;
  s3->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, crane->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (++crane->unk9E > 30) {
    gCurTask->main = CODE(Task_CraneClaw6);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s3);
  DisplaySprite(s3);
}

/** Task_CraneClaw6, 0x0808A1BC: the claw going back along its rail 2 pixels a frame, until it's over its entity. */
void Task_CraneClaw6(void) {
  struct CraneClaw *crane = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  struct MapEntity *me = crane->base.me;
  struct Sprite *s = &crane->s;
  struct Sprite *s3 = &crane->s3;
  s16 along;

  worldX = TO_WORLD_POS(crane->base.meX, crane->base.regionX);
  worldY = TO_WORLD_POS(me->y, crane->base.regionY);

  along = (crane->unk9C * 2);
  s->x = worldX - gStageCamera.x + along;
  s->y = worldY - gStageCamera.y;
  s3->x = worldX - gStageCamera.x + along;
  s3->y = worldY - gStageCamera.y;

  if (crane->unk9C == 0) {
    gCurTask->main = CODE(Task_CraneClaw7);
  } else {
    crane->unk9C--;
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, crane->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s3);
  DisplaySprite(s3);
}

/** Task_CraneClaw7, 0x0808A2F8: the claw back over its entity, going down its cable over 30 frames. */
void Task_CraneClaw7(void) {
  struct CraneClaw *crane = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  s16 sp08;
  struct MapEntity *me = crane->base.me;
  struct Sprite *s = &crane->s;
  struct Sprite *s2 = &crane->s2;
  struct Sprite *s3 = &crane->s3;

  worldX = TO_WORLD_POS(crane->base.meX, crane->base.regionX);
  worldY = TO_WORLD_POS(me->y, crane->base.regionY);

  sp08 = 48 - Div((30 - crane->unk9C) * 48, 30);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + sp08;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y;
  s3->x = worldX - gStageCamera.x;
  s3->y = worldY - gStageCamera.y;

  if (++crane->unk9C > 30) {
    crane->unk9C = 0;
    gCurTask->main = CODE(Task_CraneClaw8);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, crane->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  s2->y = worldY - gStageCamera.y + (sp08 >> 1);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  UpdateSpriteAnimation(s3);
  DisplaySprite(s3);
}

/** Task_CraneClaw8, 0x0808A494: the claw down for 4 more frames, before it waits for a character again. */
void Task_CraneClaw8(void) {
  struct CraneClaw *crane = TASK_DATA(gCurTask);
  s16 worldX, worldY;
  struct MapEntity *me = crane->base.me;
  struct Sprite *s = &crane->s;
  struct Sprite *s2 = &crane->s2;
  struct Sprite *s3 = &crane->s3;

  worldX = TO_WORLD_POS(crane->base.meX, crane->base.regionX);
  worldY = TO_WORLD_POS(me->y, crane->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + 48;
  s2->x = worldX - gStageCamera.x;
  s2->y = worldY - gStageCamera.y;
  s3->x = worldX - gStageCamera.x;
  s3->y = worldY - gStageCamera.y;

  if (++crane->unk9C > 3) {
    crane->unk9C = 0;
    crane->playerId = 0;
    gCurTask->main = CODE(Task_CraneClawMain);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, crane->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  s2->y = worldY - gStageCamera.y + 24;
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  UpdateSpriteAnimation(s3);
  DisplaySprite(s3);
}
