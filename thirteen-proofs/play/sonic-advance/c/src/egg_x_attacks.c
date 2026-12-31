// Egg X's rarer moves: the bouncing ball it throws, letting go of whom its arm holds, and the arm's end.
#include "egg_x.h"
#include "egg_x_parts.h"
#include "boss_collision.h"
#include "boss_transform.h"
#include "bosses.h"
#include "core.h"
#include "malloc.h"

#define ANIM_BALL 690
#define TILES_BALL 4
#define SE_IMPACT 145
#define MOVESTATE_IN_AIR 0x02
#define CHARSTATE_HURT 15
#define SPRITE_FLAG_X_FLIP 0x400
#define HIT_PLAYER 2
#define HURT_SAFE_FRAMES 120

/** The ball: its sprite, where it is from where it was thrown and how fast it goes in 1/256 pixels, where that was, and
 *  how fast it falls. */
struct EggXBall {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u16 unk30;
  /* 0x32 */ u8 filler32[2];
  /* 0x34 */ s32 x;
  /* 0x38 */ s32 y;
  /* 0x3C */ s16 speedX;
  /* 0x3E */ s16 speedY;
  /* 0x40 */ u16 fromX;
  /* 0x42 */ u16 fromY;
  /* 0x44 */ u16 gravity;
  /* 0x46 */ u8 filler46[2];
};

s32 sa2__sub_801F100(s32 y, s32 x, u8 layer, u8 arg3, s32 (*fn)(s32, s32, s32));
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer);
void TransformSprite(struct Sprite *s, struct SpriteTransformData *transform);
void PlayerSetHeight(struct StagePlayer *p, s32 height);

void EggXThrowBall(void);
void Task_EggXBall(void);
void EggXReleaseGrabbedPlayer(u32 flipped);
void Task_EggXArmDefeat(void);

/** EggXThrowBall, 0x0803964C: throws the ball the way it faces, low and fast or high and slow by chance. */
void EggXThrowBall(void) {
  s32 low = (gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F) & 0x800;
  struct EggX *boss = TASK_DATA(gCurTask);
  struct Sprite *s;
  struct Task *t;
  struct EggXBall *ball;
  s32 speed;

  t = TaskCreate(CODE(Task_EggXBall), sizeof(struct EggXBall), 0x2100, 0, CODE(TaskDestructor_EggXTransformSpark));
  ball = TASK_DATA(t);
  ball->fromX = boss->originX;
  ball->fromY = boss->originY;
  ball->x = boss->qOffsetX;
  ball->y = boss->qOffsetY;

  if (low) {
    ball->gravity = 40;
    ball->speedY = -0x200;
    speed = 0x300;
  } else {
    ball->gravity = 48;
    ball->speedY = -0x500;
    speed = 0x180;
  }

  if (boss->s.frameFlags & SPRITE_FLAG_X_FLIP) {
    ball->x += 0x1400;
    ball->speedX = speed;
  } else {
    ball->x -= 0x1400;
    ball->speedX = -speed;
  }

  s = &ball->s;
  s->graphics.dest = VramMalloc(TILES_BALL);
  s->oamFlags = 0x5C0;
  s->graphics.size = 0;
  s->graphics.anim = ANIM_BALL;
  s->variant = 1;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = 0x10;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = 0x2000;

  m4aSongNumStart(SE_IMPACT);
}

/** Has the ball hurt whom it touches, and the boss laugh for it. */
static inline void BallHits(s16 x, s16 y) {
  u32 hit, hitPartner;
  struct EggXBall *ball = TASK_DATA(gCurTask);
  struct Sprite *s = &ball->s;

  hit = sub_800BF10(s, x, y, &gStagePlayer);
  if ((s8)gUnknown_03005088 == 2) {
    hitPartner = sub_800BF10(s, x, y, &gStagePartner);
  } else {
    hitPartner = 0;
  }

  if (hit == HIT_PLAYER || hitPartner == HIT_PLAYER) {
    struct EggX *boss = TASK_DATA(TASK_AT(gCurTask->parent));
    struct Sprite *s2 = &boss->s2;
    s2->variant = 3;
    s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    s2->prevVariant = -1;
  }
}

/** Task_EggXBall, 0x08039778: a frame of the ball: it falls, bounces off the ground at three quarters of its speed, hurts
 *  whom it touches, and is gone once it's 208 pixels away. */
void Task_EggXBall(void) {
  s16 x, y;
  s32 res;
  struct EggXBall *ball = TASK_DATA(gCurTask);
  struct EggX *boss = TASK_DATA(TASK_AT(gCurTask->parent));
  struct Sprite *s = &ball->s;

  ball->speedY += ball->gravity;
  ball->x += ball->speedX;
  ball->y += ball->speedY;
  x = (ball->x >> 8) + ball->fromX;
  y = (ball->y >> 8) + ball->fromY;

  res = sa2__sub_801F100(y + 8, x, 1, 8, CODE(sa2__sub_801EC3C));
  if (res < 0) {
    ball->y += res << 8;
    ball->speedY = -(u16)ball->speedY + ball->speedY / 4;
  }

  if (boss->hits <= 7) BallHits(x, y);

  s->x = x - gStageCamera.x;
  s->y = y - gStageCamera.y;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  if ((u32)(ball->x + 0xD000) > 0x1A000) TaskDestroy(gCurTask);
}

/** EggXReleaseGrabbedPlayer, 0x0803A140: the player the arm holds is let go, thrown up and away from the boss. */
void EggXReleaseGrabbedPlayer(u32 flipped) {
  gStagePlayer.unk1C = HURT_SAFE_FRAMES;
  if (flipped) {
    gStagePlayer.speedAirX = -0x200;
  } else {
    gStagePlayer.speedAirX = +0x200;
  }
  gStagePlayer.speedAirY = -0x5E0;
  gStagePlayer.unk14 = 0;
  gStagePlayer.moveState = (gStagePlayer.moveState & 0xFF1FFAC3) | MOVESTATE_IN_AIR;
  gStagePlayer.unk40 = CHARSTATE_HURT;
  do STAND_UP(&gStagePlayer) while (0);
  gStagePlayer.unk3D = 0;
  gStagePlayer.unk3E = 0;
}

/** Task_EggXArmDefeat, 0x0803A43C: the arm of a beaten Egg X, falling and bouncing until its time is up, when it bursts. */
void Task_EggXArmDefeat(void) {
  struct EggXArm *arm = TASK_DATA(gCurTask);
  struct Sprite *s = &arm->s;
  struct SpriteTransformData *transform = &arm->transform;
  s16 x, y;
  s32 res;

  arm->qLengthSpeed += 0x20;
  arm->qOffsetY += arm->qLengthSpeed;
  x = arm->qOffsetX >> 8;
  y = arm->qOffsetY >> 8;

  res = sa2__sub_801F100(y + 8, x, 1, 8, CODE(sa2__sub_801EC3C));
  if (res < 0) {
    arm->qOffsetY += res << 8;
    arm->qLengthSpeed = (arm->qLengthSpeed >> 2) - arm->qLengthSpeed;
  }

  transform->x = x - gStageCamera.x;
  transform->y = y - gStageCamera.y;
  UpdateSpriteAnimation(s);
  TransformSprite(s, transform);
  DisplaySprite(s);
  if (--arm->timer == 0) {
    sub_8017540(x << 8, y << 8);
    TaskDestroy(gCurTask);
  }
}
