// Secret Base's swinging hook: a hook on an arm that swings from its anchor, which a character grabs and lets go of
// with a jump.
#include "core.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"

// its hook, which the hook rail's sprite has too, and its anchor's two pieces, and the tiles each takes
#define ANIM_HOOK 504
#define ANIM_ANCHOR_HANDLES 503
#define TILES_HOOK 16
#define TILES_ANCHOR_PIECE 1
// a sprite turned, at twice its size, by one of the console's matrices
#define SPRITE_ROTATED(matrix) ((matrix) | 0x20 | 0x40)

/** How a sprite is turned and scaled, and where. */
struct HookTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 qScaleX;
  /* 0x04 */ s16 qScaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
};

/** The hook's task: its entity, its hook and its anchor's two pieces, how the hook is turned, how fast it swings and
 *  how far it has, what each character does with it, its angle, and a number of its own. */
struct SwingingHook {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s1;
  /* 0x3C */ struct Sprite s2;
  /* 0x6C */ struct Sprite s3;
  /* 0x9C */ struct HookTransform transform;
  /* 0xA8 */ s32 qUnkA8;
  /* 0xAC */ s32 qUnkAC;
  /* 0xB0 */ u8 unkB0[2];
  /* 0xB2 */ u16 unkB2;
  /* 0xB4 */ u8 unkB4;
};

extern u8 gOamMatrixIndex;   // counted up by each sprite that takes a priority from it
extern const s16 gSineTable[1280];

#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IA_OVERRIDE 0x400000
// the character held by an object, which nothing else can then take
#define ITEM_EFFECT_HELD 0x80
#define CHARACTER_AMY 3
#define CHARSTATE_SPINATTACK 5
#define CHARSTATE_CARRIED 38
#define CHARSTATE_AMY_FALL 85
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
// the button the player chose to jump
#define BUTTON_JUMP gUnknown_030060E0[0]
// a sprite drawn mirrored across
#define SPRITE_FLIP_X 0x400
// how far a character jumps off it, and how fast they go across with the pad held, in 256ths of a pixel a frame
#define HOOK_JUMP_SPEED 0x500
#define HOOK_LEAVE_SPEED 0x200
// the frames before it can catch a character who let go
#define HOOK_WAIT_FRAMES 20
// how close to the hook a character has to come to catch it, in pixels
#define HOOK_REACH 16
// The processor shifts by a register's lowest byte, and a shift of 32 or more leaves nothing, where C's is undefined:
// the loops go on for as many characters as the act says, past the hook's two when that number is bigger
#ifdef MATCHING
#define SHIFT_RIGHT(value, n) ((value) >> (n))
#define HOOK_BIT(n) (1 << (n))
#else
#define SHIFT_RIGHT(value, n) (((n) & 0xFF) < 32 ? (value) >> ((n) & 0xFF) : 0)
#define HOOK_BIT(n) (((n) & 0xFF) < 32 ? 1 << ((n) & 0xFF) : 0)
#endif
// whether the hook holds a character, each a bit of its number
#define HOOK_HAS(hook, i) (SHIFT_RIGHT((hook)->unkB4, (i)) & 1)

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void TransformSprite(struct Sprite *s, struct HookTransform *transform);

/** The character as wide and as high from its middle as said. */
#define HOOK_SET_HEIGHT(p, width, height) \
  {                                       \
    PlayerSetHeight((p), (height));       \
    (p)->unkE = (width);                  \
    (p)->unkF = (height);                 \
  }

void Task_SwingingHook(void);
void sub_8088368(struct Task *t);   // TaskDestructor_SwingingHook, in secret_base_objects.c

/** CreateEntity_SwingingHook, 0x08087394: the hook's task for its entity on the map, still, starting a quarter turn
 *  round when its entity's first number isn't 0, with its hook turned by a matrix of its own and its anchor's two
 *  pieces where it is on the screen. */
void CreateEntity_SwingingHook(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_SwingingHook), sizeof(struct SwingingHook), 0x2000, 0, CODE(sub_8088368));
  struct SwingingHook *hook = TASK_DATA(t);
  struct Sprite *s1 = &hook->s1;
  struct Sprite *s2 = &hook->s2;
  struct Sprite *s3 = &hook->s3;
  struct HookTransform *tf = &hook->transform;
  s16 worldX, worldY;

  hook->base.regionX = regionX;
  hook->base.regionY = regionY;
  hook->base.me = me;
  hook->base.meX = me->x;
  hook->base.id = id;

  hook->unkB4 = 0;
  hook->qUnkA8 = 0;
  hook->qUnkAC = 0;
  hook->unkB0[0] = 0;
  hook->unkB0[1] = 0;

  if ((s8)me->d[0] != 0) {
    hook->unkB2 = 0x100;
  } else {
    hook->unkB2 = 0;
  }

  {
    s1->x = TO_WORLD_POS(me->x, regionX) - gStageCamera.x;
    s1->y = TO_WORLD_POS(me->y, regionY) - gStageCamera.y;
    me->x = -2;

    s1->graphics.dest = VramMalloc(TILES_HOOK);
    s1->oamFlags = SPRITE_OAM_ORDER(18);
    s1->graphics.size = 0;
    s1->graphics.anim = ANIM_HOOK;
    s1->variant = 1;
    s1->animCursor = 0;
    s1->qAnimDelay = 0;
    s1->prevVariant = 0xFF;
    s1->animSpeed = SPRITE_ANIM_SPEED_1;
    s1->palId = 0;
    s1->hitboxes[0].index = -1;

    if (((s8 *)me->d)[0]) {
      s1->frameFlags = SPRITE_PRIORITY(gOamMatrixIndex++) | SPRITE_ROTATED(30);
    } else {
      s1->frameFlags = SPRITE_PRIORITY(gOamMatrixIndex++) | SPRITE_ROTATED(31);
    }
  }

  {
    s3->x = TO_WORLD_POS(me->x, regionX) - gStageCamera.x;
    s3->y = TO_WORLD_POS(me->y, regionY) - gStageCamera.y - 8;

    s3->graphics.dest = VramMalloc(TILES_ANCHOR_PIECE);
    s3->oamFlags = SPRITE_OAM_ORDER(18);
    s3->graphics.size = 0;
    s3->graphics.anim = ANIM_ANCHOR_HANDLES;
    s3->variant = 2;
    s3->animCursor = 0;
    s3->qAnimDelay = 0;
    s3->prevVariant = 0xFF;
    s3->animSpeed = SPRITE_ANIM_SPEED_1;
    s3->palId = 0;
    s3->hitboxes[0].index = -1;
    s3->frameFlags = SPRITE_PRIORITY(2);
  }

  {
    s2->x = TO_WORLD_POS(me->x, regionX) - gStageCamera.x;
    s2->y = TO_WORLD_POS(me->y, regionY) - gStageCamera.y;

    s2->graphics.dest = VramMalloc(TILES_ANCHOR_PIECE);
    s2->oamFlags = SPRITE_OAM_ORDER(18);
    s2->graphics.size = 0;
    s2->graphics.anim = ANIM_ANCHOR_HANDLES;
    s2->variant = 1;
    s2->animCursor = 0;
    s2->qAnimDelay = 0;
    s2->prevVariant = 0xFF;
    s2->animSpeed = SPRITE_ANIM_SPEED_1;
    s2->palId = 0;
    s2->hitboxes[0].index = -1;
    s2->frameFlags = SPRITE_PRIORITY(2);
  }

  worldX = TO_WORLD_POS(hook->base.meX, hook->base.regionX);
  worldY = TO_WORLD_POS(me->y, hook->base.regionY);

  tf->rotation = 0;
  tf->qScaleX = 0x100;
  tf->qScaleY = 0x100;
  tf->x = worldX - gStageCamera.x;
  tf->y = worldY - gStageCamera.y;

  UpdateSpriteAnimation(s3);
  UpdateSpriteAnimation(s2);
}

/** Task_SwingingHook, 0x08087640: the hook swinging from its anchor as the stage's time goes on, its arm drawn as three
 *  pieces out to it. A character who comes within 16 pixels of it catches it and hangs from it, until a jump lets go,
 *  across if the pad is held, and it waits 20 frames before it can catch them again; a character who dies lets go. Far
 *  off the screen it goes, dropping whoever it holds. */
void Task_SwingingHook(void) {
  // in the order the console's compiler gives them their places on the stack, so the function takes the room the original
  // takes and saves what it saves at the same addresses, which a function it calls or its own data can be over
  struct HookTransform *tf;
  s16 worldX, x, worldY, y;
  s32 sinVal;
  s32 armX, armY;
  struct MapEntity *me;
  struct SwingingHook *hook = TASK_DATA(gCurTask);
  struct Sprite *s1 = &hook->s1;
  s32 i;
  u16 phase;
  u8 sway;
  struct Sprite *s3;
  s32 cosVal;
  struct Sprite *s2;
  s32 angle;

  tf = &hook->transform;
  s2 = &hook->s2;
  s3 = &hook->s3;
  me = hook->base.me;
  armY = 0;
  armX = 0;

  worldX = TO_WORLD_POS(hook->base.meX, hook->base.regionX);
  worldY = TO_WORLD_POS(me->y, hook->base.regionY);
  // the same place once more, which its test of the camera's range and what's drawn go by
  x = worldX;
  y = worldY;

  // where it is in its swing, a turn every 192 frames, and how far it sways across at that point
  phase = Mod(Div(gUnknown_03005120 * 8, 3) + hook->unkB2, 0x200);
  if (phase > 0x100) {
    phase -= 0x100;
    phase = 0x100 - phase;
    sway = (u16)gSineTable[phase * 2] >> 8;
  } else {
    sway = -(gSineTable[phase * 2] >> 8);
  }

  angle = (gSineTable[((phase - 0x7E) & 0x1FF) * 2] >> 7) & 0x1FF;
  if (angle <= 0xFF) {
    angle >>= 1;
  } else {
    angle = 0x200 - ((0x200 - angle) >> 1);
  }
  angle <<= 1;

  sinVal = gSineTable[angle & 0x3FF];
  cosVal = gSineTable[(angle & 0x3FF) + 256] + (s8)sway;

  s1->x = worldX - gStageCamera.x;
  s1->y = worldY - gStageCamera.y;

  s3->x = worldX - gStageCamera.x;
  s3->y = worldY - gStageCamera.y - 8;

  if (IS_OUT_OF_DISPLAY_RANGE(x, y) && IS_OUT_OF_CAM_RANGE(s1->x, s1->y)) {
    i = 0;
    do {
      if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && PLAYER_AT(i).unk28 == (u32)s1) {
        Player_TransitionCancelFlyingAndBoost(PLAYER(i));
        PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        PLAYER_AT(i).unk28 = 0;
        PLAYER_AT(i).speedAirX = 0;
        PLAYER_AT(i).speedGroundX = 0;
        PLAYER_AT(i).speedAirY = 0;

        if (PLAYER_AT(i).character != CHARACTER_AMY) {
          PLAYER_AT(i).moveState |= MOVESTATE_4;
          PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
          HOOK_SET_HEIGHT(PLAYER(i), 6, 9);
        } else {
          PLAYER_AT(i).moveState &= ~MOVESTATE_4;
          PLAYER_AT(i).unk40 = CHARSTATE_AMY_FALL;
          HOOK_SET_HEIGHT(PLAYER(i), 6, 14);
        }
      }
    } while (++i < (s8)gUnknown_03005088);

    SET_MAP_ENTITY_NOT_INITIALIZED(me, hook->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s3);

  {
    u8 piece;
    for (piece = 0; piece <= 2; piece++) {
      armX += Div(sinVal * 90, 100);
      armY += Div(cosVal * 90, 100);

      s2->x = x - gStageCamera.x + (armX >> 10);
      s2->y = worldY - gStageCamera.y + (armY >> 10);

      if (piece == 4) {
        s2->oamFlags = SPRITE_OAM_ORDER(3);
      } else {
        s2->oamFlags = SPRITE_OAM_ORDER(18);
      }

      DisplaySprite(s2);
    }
  }

  armX += Div(sinVal * 110, 100);
  armY += Div(cosVal * 110, 100);

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (HOOK_HAS(hook, i)) {
        PLAYER_AT(i).x = (x + Div(armX, 780) - 4) << 8;
        if (PLAYER_AT(i).moveState & MOVESTATE_FACING_LEFT) {
          PLAYER_AT(i).x += 10 << 8;
        }
        PLAYER_AT(i).y = (worldY + Div(armY, 680) + 2) << 8;
        PLAYER_AT(i).unk14 = 0;

        if (PLAYER_AT(i).unk3A & BUTTON_JUMP) {
          Player_TransitionCancelFlyingAndBoost(PLAYER(i));
          PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
          PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
          PLAYER_AT(i).moveState |= MOVESTATE_100;
          PLAYER_AT(i).speedAirY = -HOOK_JUMP_SPEED;
          PLAYER_AT(i).unk28 = 0;
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_HELD;

          if (PLAYER_AT(i).unk38 & (DPAD_LEFT | DPAD_RIGHT)) {
            if (PLAYER_AT(i).unk38 & DPAD_LEFT) {
              PLAYER_AT(i).moveState |= MOVESTATE_FACING_LEFT;
              PLAYER_AT(i).speedAirX = -HOOK_LEAVE_SPEED;
              PLAYER_AT(i).speedGroundX = -HOOK_LEAVE_SPEED;
            } else {
              PLAYER_AT(i).moveState &= ~MOVESTATE_FACING_LEFT;
              PLAYER_AT(i).speedAirX = +HOOK_LEAVE_SPEED;
              PLAYER_AT(i).speedGroundX = +HOOK_LEAVE_SPEED;
            }
          } else {
            PLAYER_AT(i).speedAirX = 0;
            PLAYER_AT(i).speedGroundX = 0;
          }

          if (PLAYER_AT(i).character != CHARACTER_AMY) {
            PLAYER_AT(i).moveState |= MOVESTATE_4;
            PLAYER_AT(i).unk40 = CHARSTATE_SPINATTACK;
            HOOK_SET_HEIGHT(PLAYER(i), 6, 9);
          } else {
            PLAYER_AT(i).unk40 = CHARSTATE_AMY_FALL;
            HOOK_SET_HEIGHT(PLAYER(i), 6, 14);
          }

          hook->unkB0[i] = HOOK_WAIT_FRAMES;
          hook->unkB4 &= ~HOOK_BIT(i);
        } else {
          PLAYER_AT(i).speedAirY = 0;
        }
      } else if (hook->unkB0[i] != 0) {
        hook->unkB0[i]--;
      } else if (x + Div(armX, 950) - HOOK_REACH <= (PLAYER_AT(i).x >> 8)
                 && x + Div(armX, 950) + HOOK_REACH >= (PLAYER_AT(i).x >> 8)
                 && worldY + Div(armY, 950) - HOOK_REACH <= (PLAYER_AT(i).y >> 8)
                 && worldY + Div(armY, 950) + HOOK_REACH >= (PLAYER_AT(i).y >> 8)) {
        hook->unkB4 |= HOOK_BIT(i);
        Player_TransitionCancelFlyingAndBoost(PLAYER(i));
        PLAYER_AT(i).unk28 = (u32)s1;
        PLAYER_AT(i).moveState |= MOVESTATE_STOOD_ON_OBJ;
        PLAYER_AT(i).moveState |= MOVESTATE_IA_OVERRIDE;
        PLAYER_AT(i).speedAirX = 0;
        PLAYER_AT(i).speedGroundX = 0;
        PLAYER_AT(i).speedAirY = 0;
        PLAYER_AT(i).unk40 = CHARSTATE_CARRIED;
        PLAYER_AT(i).itemEffect |= ITEM_EFFECT_HELD;
      }
    } else if (HOOK_HAS(hook, i)) {
      PLAYER_AT(i).moveState &= ~MOVESTATE_IA_OVERRIDE;
      hook->unkB0[i] = HOOK_WAIT_FRAMES;
      hook->unkB4 &= ~HOOK_BIT(i);
      PLAYER_AT(i).itemEffect &= ~ITEM_EFFECT_HELD;
    }
  } while (++i < (s8)gUnknown_03005088);

  tf->rotation = 0x3FF & ~angle;
  tf->qScaleX = 0x100;
  tf->qScaleY = 0x100;
  tf->x = x - gStageCamera.x + (armX >> 10);
  tf->y = worldY - gStageCamera.y + (armY >> 10);

  if ((s8)me->d[0] != 0) {
    s1->frameFlags = SPRITE_PRIORITY(gOamMatrixIndex++) | SPRITE_ROTATED(30);
  } else {
    s1->frameFlags = SPRITE_PRIORITY(gOamMatrixIndex++) | SPRITE_ROTATED(31);
  }

  // the original turns it before its animation has given it a frame, as the game always has
  TransformSprite(s1, tf);
  UpdateSpriteAnimation(s1);

  // drawn twice, the second time mirrored, so the hook is whole
  DisplaySprite(s1);
  s1->frameFlags |= SPRITE_FLIP_X;
  DisplaySprite(s1);
  s1->frameFlags &= ~SPRITE_FLIP_X;
}
