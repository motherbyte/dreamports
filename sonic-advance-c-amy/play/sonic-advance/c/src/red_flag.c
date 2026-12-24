// The red flag: a pole standing on the ground that a character running past it fast enough grabs. They swing round it
// with the flag, and are flung on the way they ran at ten and a half pixels a frame at least, then the flag springs
// back. It shares its task with the wall poles (red_flag_and_pole.c), and its task's end.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "red_flag.h"

/** A red flag's task, as a wall pole's: its entity, its sprite, the entity's second number, which says the flag
 *  faces left, how far through the swing it is, how the character it holds looked as it grabbed it, and which
 *  character that is. */
struct RedFlagPole {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 data1;
  /* 0x3D */ u8 step;
  /* 0x3E */ u8 charState;
  /* 0x3F */ u8 tuggingPlayerIndex;
};

void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void TaskDestructor_RedFlag(struct Task *t);
bool32 sub_8077FA4(struct RedFlagPole *pole, struct Sprite *s, s32 worldX, s32 worldY);

// the flag standing, and the tiles it takes, and its animations: still, and swinging a character round
#define ANIM_RED_FLAG_V 469
#define TILES_RED_FLAG 12
#define FLAG_STILL 0
#define FLAG_SWINGING 1
// the sprite drawn the other way round, for a flag that faces left
#define SPRITE_FLIP_X 0x400
// the sound of a pole grabbed
#define SE_POLE 175
#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_IA_OVERRIDE 0x400000
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
// how a character looks walking, braking, and swinging round the flag
#define CHARSTATE_WALK_A 4
#define CHARSTATE_BRAKE 9
#define CHARSTATE_FLAG 30
// what Coll_Player_Entity_Intersection says when a character touches the sprite's box
#define COLL_TOUCHING 0x80000
// how fast a character has to run past it to grab it, and rolling, in 256ths of a pixel a frame
#define FLAG_GRAB_SPEED 0x300
#define FLAG_GRAB_SPEED_ROLLING 0x540
// how far from the flag a character swings round it, in pixels
#define FLAG_REACH 15
// the steps of the swing: the last still, the one the character is moved on most, 10 pixels, and the last, after
// which they're flung, at least at the speed of the fling, in 256ths of a pixel a frame
#define FLAG_STEPS_STILL 6
#define FLAG_STEP_FIRST 7
#define FLAG_STEP_FAR 0xA00
#define FLAG_STEP_NEAR 0x780
#define FLAG_LAST_STEP 13
#define FLAG_FLING_SPEED 0xA80

#define PLAYER_IS_ALIVE (!(gStagePlayer.moveState & MOVESTATE_DEAD))

/** CreateEntity_RedFlag, 0x08077258: the red flag's task for its entity, where it is in the stage, still, and turned
 *  to face left when its entity's second number says so. */
void CreateEntity_RedFlag(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_RedFlag), sizeof(struct RedFlagPole), 0x2000, 0, CODE(TaskDestructor_RedFlag));
  struct RedFlagPole *pole = TASK_DATA(t);
  struct Sprite *s = &pole->s;

  pole->base.regionX = regionX;
  pole->base.regionY = regionY;
  pole->base.me = me;
  pole->base.meX = me->x;
  pole->base.id = id;

  pole->data1 = me->d[1];
  pole->step = 0;
  pole->charState = 0;
  pole->tuggingPlayerIndex = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_RED_FLAG);
  s->graphics.anim = ANIM_RED_FLAG_V;
  s->variant = FLAG_STILL;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  // (its second number read as a signed byte, as the original reads it)
  if (((s8 *)me->d)[1]) {
    s->frameFlags |= SPRITE_FLIP_X;
  }

  UpdateSpriteAnimation(s);
}

/** Task_RedFlag, 0x0807737C: a frame of the flag still, while the player is alive: a character that grabs it, running
 *  the way the flag faces, starts the swing. Off the screen it goes. */
void Task_RedFlag(void) {
#ifdef MATCHING
  register struct Task **t asm("r8") = &gCurTask;
#else
  struct Task **t = &gCurTask;
#endif
  struct RedFlagPole *pole = TASK_DATA(*t);
  struct Sprite *s = &pole->s;
  struct MapEntity *me = pole->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(pole->base.meX, pole->base.regionX);
  worldY = TO_WORLD_POS(me->y, pole->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (PLAYER_IS_ALIVE) {
    bool32 grabbed;

    if (pole->data1) {
      grabbed = sub_8077FA4(pole, s, worldX, worldY);
    } else {
      grabbed = sub_80780B4(pole, s, worldX, worldY);
    }

    if (grabbed) {
      (*t)->main = CODE(Task_8077760);
    }
  }

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, pole->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_8077760, 0x08077468: a frame of the swing: for seven frames the character held stays where they grabbed the
 *  flag, then is moved on round it, 10 pixels and then 7.5 a frame the way the flag faces, and after the fourteenth
 *  frame is let go, looking as when they grabbed it but walking where they were braking, no longer rolling, and
 *  running on the way they face at least as fast as the fling. A player no longer alive lets go of it. Off the
 *  screen it goes. */
void Task_8077760(void) {
  struct RedFlagPole *pole = TASK_DATA(gCurTask);
  struct Sprite *s = &pole->s;
  struct MapEntity *me = pole->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(pole->base.meX, pole->base.regionX);
  worldY = TO_WORLD_POS(me->y, pole->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, pole->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  {
    struct StagePlayer *p = PLAYER(pole->tuggingPlayerIndex);
    if (PLAYER_IS_ALIVE) {
      if (pole->step > FLAG_STEPS_STILL) {
        if (pole->step == FLAG_STEP_FIRST) {
          if (s->frameFlags & SPRITE_FLIP_X) {
            p->x -= FLAG_STEP_FAR;
          } else {
            p->x += FLAG_STEP_FAR;
          }
        } else {
          if (s->frameFlags & SPRITE_FLIP_X) {
            p->x -= FLAG_STEP_NEAR;
          } else {
            p->x += FLAG_STEP_NEAR;
          }
        }
      }

      if (++pole->step > FLAG_LAST_STEP) {
        p->unk40 = pole->charState;
        p->moveState &= ~MOVESTATE_4;

        if (!(p->moveState & MOVESTATE_FACING_LEFT)) {
          if ((s8)p->unk40 == CHARSTATE_BRAKE) {
            p->unk40 = CHARSTATE_WALK_A;
          }

          if (p->speedGroundX < FLAG_FLING_SPEED) {
            p->speedGroundX = FLAG_FLING_SPEED;
            p->speedAirX = FLAG_FLING_SPEED;
          }
        } else {
          if ((s8)p->unk40 == CHARSTATE_BRAKE) {
            p->unk40 = CHARSTATE_WALK_A;
          }

          if (p->speedGroundX > -FLAG_FLING_SPEED) {
            p->speedGroundX = -FLAG_FLING_SPEED;
            p->speedAirX = -FLAG_FLING_SPEED;
          }
        }

        p->moveState &= ~MOVESTATE_IA_OVERRIDE;
        gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;
        gCurTask->main = CODE(Task_8077918);
      }
    } else {
      p->moveState &= ~MOVESTATE_IA_OVERRIDE;
      gStagePlayer.itemEffect &= ~ITEM_EFFECT_HELD;
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_8077918, 0x08077620: a frame of the flag springing back after the swing, until its animation ends, when it
 *  stands still again. Off the screen it goes. */
void Task_8077918(void) {
  struct RedFlagPole *pole = TASK_DATA(gCurTask);
  struct Sprite *s = &pole->s;
  struct MapEntity *me = pole->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(pole->base.meX, pole->base.regionX);
  worldY = TO_WORLD_POS(me->y, pole->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, pole->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (UpdateSpriteAnimation(s) == 0) {
    pole->step = 0;
    s->prevVariant = 0xFF;
    s->graphics.anim = ANIM_RED_FLAG_V;
    s->variant = FLAG_STILL;
    gCurTask->main = CODE(Task_RedFlag);
  }

  DisplaySprite(s);
}

/** The flag taking character `p`, which has just grabbed it, 15 pixels to its left: the character stops flying or
 *  boosting, with the pole's sound, and is held by it, swinging, as the flag starts to swing. */
#define GRAB_FLAG(p)                                         \
  {                                                          \
    u8 held;                                                 \
                                                             \
    Player_TransitionCancelFlyingAndBoost(p);                \
    m4aSongNumStart(SE_POLE);                                \
    (p)->x = x;                                              \
                                                             \
    (p)->moveState |= MOVESTATE_IA_OVERRIDE;                 \
    held = *itemEffect | ITEM_EFFECT_HELD;                   \
    *itemEffect = held;                                      \
                                                             \
    *prevVariant = 0xFF;                                     \
    s->graphics.anim = ANIM_RED_FLAG_V;                      \
    s->variant = FLAG_SWINGING;                              \
                                                             \
    pole->tuggingPlayerIndex = (p)->playerId;                \
    pole->charState = (p)->unk40;                            \
                                                             \
    (p)->unk40 = CHARSTATE_FLAG;                             \
  }

/** sub_80780B4, 0x08077DBC: whether a character grabs a flag that faces right: the first one touching it, on the
 *  ground, facing right and running faster than 3 pixels a frame, or 5.25 rolling, is held by it. No character after
 *  it is looked at. */
bool32 sub_80780B4(struct RedFlagPole *pole, struct Sprite *s, s32 worldX, s32 worldY) {
  bool32 result = FALSE;
  s32 i;
  s32 x;
  u8 *itemEffect;
  u8 *prevVariant;

  i = 0;
  x = (worldX - FLAG_REACH) << 8;
  itemEffect = &gStagePlayer.itemEffect;
  prevVariant = &s->prevVariant;
  do {
    struct StagePlayer *p = PLAYER(i);
    u32 touching;

    touching = Coll_Player_Entity_Intersection(s, worldX, worldY, p);

    if (!(touching & COLL_TOUCHING) || (p->moveState & MOVESTATE_IN_AIR)) {
      continue;
    }

    if (!(p->moveState & MOVESTATE_4)) {
      if (p->speedGroundX > FLAG_GRAB_SPEED && !(p->moveState & MOVESTATE_FACING_LEFT)) {
        GRAB_FLAG(p);
        result = TRUE;
        break;
      }
    } else if (p->speedGroundX > FLAG_GRAB_SPEED_ROLLING && !(p->moveState & MOVESTATE_FACING_LEFT)) {
      GRAB_FLAG(p);
      result = TRUE;
      break;
    }
  } while (++i < (s8)gUnknown_03005088);

  return result;
}
