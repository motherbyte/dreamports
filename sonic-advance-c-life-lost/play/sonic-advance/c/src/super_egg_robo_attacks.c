// What the Super Egg Robo throws at Super Sonic: rocks, the fire its laser leaves on the ground, the beam from its head,
// and the ice that flies straight on.
#include "bg_triangles.h"
#include "boss_collision.h"
#include "boss_transform.h"
#include "core.h"
#include "malloc.h"
#include "moon_zone_actors.h"
#include "stage_init.h"
#include "super_egg_robo_extra.h"
#include "super_sonic.h"

#define ANIM_FIRE 672
#define TILES_FIRE 24
#define ANIM_ROCK_BIG 676
#define ANIM_ROCK 677
#define ANIM_ROCK_SMALL 678
#define TILES_ROCK_BIG ((void *)0x06012E80)
#define TILES_ROCK ((void *)0x06013080)
#define TILES_ROCK_SMALL ((void *)0x06013100)
#define SE_ROCK_BROKEN 126
#define SPRITE_FLAG_ROTATED 0x20
#define SPRITE_FLAG_MATRIX 0x1F
#define BOSS_BEATEN 0x80
#define MOON_WIDTH 2688
#define gStageTime gUnknown_03005120

// a place more than 32 pixels before 0 or past the end
#define OUTSIDE(place, end) ((u32)((place) + 0x2000) > (end) + 0x2000)
// the original's next 32-bit random number
#define RANDOM() (gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F)

/** The boss, as far as its attacks go. */
struct SuperEggRobo {
  /* 0x00 */ u8 filler0[0x58];
  /* 0x58 */ u32 flags;
};

/** What a rock's or the fire's task keeps. */
struct Thrown {
  /* 0x00 */ s16 kind;
  /* 0x02 */ u8 filler2[0xA];
  /* 0x0C */ struct SpriteTransformData transform;
  /* 0x18 */ struct Sprite s;
  /* 0x48 */ u8 filler48[8];
  /* 0x50 */ s32 x;
  /* 0x54 */ s32 y;
  /* 0x58 */ s16 speedX;
  /* 0x5A */ s16 speedY;
  /* 0x5C */ s16 accelX;
  /* 0x5E */ s16 accelY;
  /* 0x60 */ u8 filler60[0x10];
  /* 0x70 */ u16 angle;
  /* 0x72 */ s16 turn;
};

/** The boss and its parts, as the original keeps them. */
struct SuperEggRoboRef {
  /* 0x00 */ struct SuperEggRobo *boss;
};

extern struct SuperEggRoboRef gUnknown_030061F0;
extern const s16 gSineTable[1280];
extern u8 gUnknown_0300504C;
extern u32 gUnknown_03005120;

s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);
s32 sa2__sub_801F100(s32 y, s32 x, s32 layer, s32 step, s32 (*func)(s32, s32, s32));
s32 sa2__sub_801EC3C(s32 y, s32 x, s32 layer);
void TransformSprite(struct Sprite *s, struct SpriteTransformData *transform);

void SuperSonicDashUpdate(struct StagePlayer *p);
void SuperEggRoboSpawnProjectile(s32 x, s32 y, u32 kind);
void Task_SuperEggRoboProjectile(void);
void Task_MoonIceProjectileFly(void);
void Task_SuperEggRoboFire(void);
void SuperEggRoboSpawnLaser(s32 x, s32 y);
u32 SuperEggRoboHeadLaserEffect(s32 sx, s32 sy, u32 angle, struct BossSpriteExt *part);

/** SuperSonicDashUpdate, 0x0804A2C8: Super Sonic's dash slowing down, until it's over. */
void SuperSonicDashUpdate(struct StagePlayer *p) {
  p->speedGroundX = p->speedGroundX - 64;

  if (p->speedGroundX <= 0) {
    p->unk3E = 0;
    p->speedAirX = 0;
    p->speedAirY = 0;
  } else {
    p->speedAirX = p->speedGroundX;
  }
}

/** SuperEggRoboSpawnProjectile, 0x0804A874: throws a rock from a place: a big one, one of middle size, or one of the small
 *  ones either breaks into. */
void SuperEggRoboSpawnProjectile(s32 x, s32 y, u32 kind) {
  struct BossAnimDesc desc;
  struct Task *t;
  struct Thrown *rock;

  switch ((s32)kind) {
    case 0:
      desc.anim = ANIM_ROCK_BIG;
      desc.variant = 0;
      desc.tiles = TILES_ROCK_BIG;
      break;
    case 1:
      desc.anim = ANIM_ROCK;
      desc.variant = 0;
      desc.tiles = TILES_ROCK;
      break;
    case 2:
      desc.anim = ANIM_ROCK_SMALL;
      desc.variant = 0;
      desc.tiles = TILES_ROCK_SMALL;
      break;
  }

  t = CreateBossSpriteExtTask(&desc, CODE(Task_SuperEggRoboProjectile), NULL);
  rock = TASK_DATA(t);
  rock->kind = kind;
  rock->x = x;
  rock->y = y;

  if (x == 0x20000) {
    rock->speedX = -(((u32)RANDOM() << 14) >> 22);
    rock->speedY = ((u32)RANDOM() & 0xFF00) >> 8;
  } else {
    rock->speedX = (((u32)RANDOM() & 0x3FF00) >> 8) - 0x300;
    rock->speedY = -(((u32)RANDOM() & 0x3FF00) >> 8) - 0x80;
  }

  if (kind == 2) {
    rock->speedX >>= 2;
    rock->speedY >>= 2;
  }

  rock->accelY = 7;
  rock->angle = (u32)RANDOM() >> 8;
  rock->turn = (((u32)RANDOM() << 11) >> 19) - 0x1000;
  rock->s.oamFlags = 0x300;
  rock->s.frameFlags = 0x1000;

  if (kind == 0) {
    s32 width, height;
    u32 random;

    rock->turn >>= 1;
    random = RANDOM();
    width = rock->transform.width;
    rock->transform.width = width - ((random & 0x4000) >> 8);
    random = RANDOM();
    height = rock->transform.height;
    rock->transform.height = height - ((random & 0x4000) >> 8);
  }

  if ((u32)RANDOM() & 0x10000) rock->transform.height = -rock->transform.height;
}

/** Task_SuperEggRoboProjectile, 0x0804AA90: a frame of a rock turning in the air: Super Sonic's dash breaks it into small
 *  ones, and it hurts them otherwise. */
void Task_SuperEggRoboProjectile(void) {
  struct Thrown *rock = TASK_DATA(gCurTask);
  struct Sprite *s = &rock->s;
  struct SpriteTransformData *transform = &rock->transform;
  struct SuperEggRobo *boss = gUnknown_030061F0.boss;
  struct StagePlayer *p = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;
  s32 screenX, screenY;

  if (OUTSIDE(rock->x, 0x20000) || OUTSIDE(rock->y, 0x14000)) {
    TaskDestroy(gCurTask);
    return;
  }

  screenX = (rock->x >> 8) - cam->x;
  screenY = (rock->y >> 8) - cam->y;

  if ((s8)p->unk3E != 0) {
    if (sub_800C0E0(s, rock->x >> 8, rock->y >> 8, p)) {
      s32 i = 3 - rock->kind;

      do {
        SuperEggRoboSpawnProjectile(rock->x, rock->y, 2);
      } while (--i != 0);

      m4aSongNumStart(SE_ROCK_BROKEN);
      TaskDestroy(gCurTask);
      return;
    }
  } else if ((s16)p->unk1C == 0 && !(boss->flags & BOSS_BEATEN)) {
    Coll_Player_Boss_Hitbox1((struct PlayerSprite2 *)s, rock->x >> 8, rock->y >> 8, p);
  }

  transform->x = screenX;
  transform->y = screenY;
  transform->rotation = rock->angle >> 6;
  s->frameFlags &= ~SPRITE_FLAG_MATRIX;
  s->frameFlags |= gUnknown_0300504C++ | SPRITE_FLAG_ROTATED;
  UpdateSpriteAnimation(s);
  TransformSprite(s, transform);
  DisplaySprite(s);

  rock->x += rock->speedX;
  rock->y += rock->speedY;
  rock->speedX += rock->accelX;
  rock->speedY += rock->accelY;
  rock->angle += rock->turn;
}

/** Task_MoonIceProjectileFly, 0x0804B33C: a frame of the ice flying straight on, until it's off the screen or meets Super
 *  Sonic. */
void Task_MoonIceProjectileFly(void) {
  struct Thrown *ice = TASK_DATA(gCurTask);
  struct Sprite *s = &ice->s;
  struct SuperEggRobo *boss = gUnknown_030061F0.boss;
  struct StagePlayer *p = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;
  s32 screenX = (ice->x >> 8) - cam->x;
  s32 screenY = (ice->y >> 8) - cam->y;

  if (ice->x < -0x2000 || ice->x > 0x1E000) {
    TaskDestroy(gCurTask);
    return;
  }

  switch (MoonIce_CheckPlayerCollision((struct MoonBossPart *)ice, s, boss, p)) {
    case -1:
      return;
    case 0:
      MoonIce_DrawDouble(s, screenX, screenY);
      break;
    case 1:
      MoonIce_DrawDouble(s, screenX, screenY);
      return;
  }

  MoonBoss_ApplyPartVelocity((struct MoonBossPart *)ice);
}

/** Task_SuperEggRoboFire, 0x0804B3EC: a frame of the fire the laser leaves, kept on the ground as it goes by, until its
 *  animation is over. */
void Task_SuperEggRoboFire(void) {
  struct Thrown *fire = TASK_DATA(gCurTask);
  struct Sprite *s = &fire->s;
  struct SuperEggRobo *boss = gUnknown_030061F0.boss;
  struct StagePlayer *p = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;

  if ((s->frameFlags & SPRITE_FLAG_ANIM_OVER) || OUTSIDE(fire->x, 0x20000)) {
    TaskDestroy(gCurTask);
    return;
  }

  {
    s32 screenX, screenY;
    s32 x;
    s32 scroll = cam->x;

    scroll = scroll + gStageTime * 8;
    if (scroll - 72 >= MOON_WIDTH) {
      scroll -= 72;
      scroll = Mod(scroll, MOON_WIDTH) + 72;
    }
    x = scroll - cam->x;

    fire->y += sa2__sub_801F100(fire->y >> 8, (fire->x >> 8) + x, 1, 8, CODE(sa2__sub_801EC3C)) << 8;
    screenX = (fire->x >> 8) - cam->x;
    screenY = (fire->y >> 8) - cam->y;

    if ((s8)p->unk3E == 0 && (s16)p->unk1C == 0 && !(boss->flags & BOSS_BEATEN)) {
      Coll_Player_Boss_Hitbox1((struct PlayerSprite2 *)s, fire->x >> 8, fire->y >> 8, p);
    }

    s->x = screenX;
    s->y = screenY;
    UpdateSpriteAnimation(s);
    DisplaySprite(s);

    fire->x += fire->speedX;
    fire->y += fire->speedY;
    fire->speedX += fire->accelX;
    fire->speedY += fire->accelY;
  }
}

/** SuperEggRoboSpawnLaser, 0x0804B53C: the fire where the laser meets the ground. */
void SuperEggRoboSpawnLaser(s32 x, s32 y) {
  struct BossAnimDesc desc;
  struct Task *t;
  struct Thrown *fire;

  desc.anim = ANIM_FIRE;
  desc.variant = 0;
  desc.tiles = VramMalloc(TILES_FIRE);

  t = CreateBossSpriteExtTask(&desc, CODE(Task_SuperEggRoboFire), CODE(TaskDestructor_MoonBossPart));
  fire = TASK_DATA(t);
  fire->x = x;
  fire->y = y;
  fire->s.oamFlags = 0x300;
  fire->s.frameFlags = 0x1000;
}

#define CLAMP(value, min, max) ((value) < (min) ? (min) : ((value) > (max) ? (max) : (value)))
#define LAST_X 239
#define LAST_Y 159
#define SIN_256(angle) (gSineTable[(angle) >> 6] >> 6)
#define COS_256(angle) (gSineTable[((angle) >> 6) + 256] >> 6)

/** SuperEggRoboHeadLaserEffect, 0x0805211C: the beam from the head's eye, 3 lines thick, to the edge of the screen: a window
 *  brightened between its two lines. Gives back whether any of it is on the screen. */
u32 SuperEggRoboHeadLaserEffect(s32 sx, s32 sy, u32 angle, struct BossSpriteExt *part) {
  u8 corners[8];
  u16 turn = angle;
  s32 lowX, slope, back, cos, sin, step;
  s32 startX, topY, lowY, endX, endTopY, endLowY, startTopX, startLowX, endLow, first, last;

  cos = COS_256(part->unk70);
  sin = SIN_256(part->unk70);
  step = cos * 0xF00;
  startX = sx + (((sin << 12) - step) >> 16);
  step = sin * 0xF00;
  topY = sy + ((-(cos << 12) - step) >> 16);
  lowY = topY + 3;
  endX = 0;
  lowX = 0;
  slope = (s16)Div(SIN_256(turn) << 8, COS_256(turn));
  back = Div(0x10000, slope);
  endTopY = topY - ((startX * slope) >> 8);
  endLowY = endTopY + 3;

  if (startX > LAST_X) {
    step = slope * (240 - startX) >> 8;
    topY += step;
    lowY += step;
    startX = LAST_X;
  }

  if (topY >= LAST_Y) return FALSE;

  startLowX = startX;
  startTopX = startX;
  if (topY < 0) {
    startTopX = startX - ((topY * back) >> 8);
    topY = 0;
    if (lowY < 0) {
      startLowX = startX - ((lowY * back) >> 8);
      lowY = 0;
    }
  }

  topY = CLAMP(topY, 0, LAST_Y);
  lowY = CLAMP(lowY, 0, LAST_Y);

  if (endLowY > LAST_Y) {
    s32 over = 160 - endLowY;
    lowX += (over * back) >> 8;
    endLowY = LAST_Y;
    if (endTopY > LAST_Y) {
      endX += (back * (160 - endTopY)) >> 8;
      endTopY = LAST_Y;
    }
  }

  if (endX >= LAST_X || topY >= LAST_Y || startX == endX || topY == endTopY || lowY == endLowY) return FALSE;

  endX = CLAMP(endX, 0, LAST_X);
  endLow = CLAMP(lowX, 0, LAST_X);

  corners[0] = startTopX;
  corners[1] = topY;
  corners[2] = endX;
  corners[3] = endTopY;
  corners[4] = startLowX;
  corners[5] = lowY;
  corners[6] = endLow;
  corners[7] = endLowY;
  sub_8006DB4(0, (TriParam1 *)corners, 0, startX + 1);

  if (topY >= 0) {
    first = topY;
    if (first > LAST_Y) first = LAST_Y;
  } else {
    first = 0;
  }
  last = CLAMP(endLowY, 0, LAST_Y);

  gDispCnt |= 0x2000;
  gWinRegs[2] = (first << 8) | last;
  gWinRegs[5] = 0x1F1F;
  gWinRegs[4] = 0x3F3F;
  gBldRegs.bldCnt = 0x3FBF;
  gBldRegs.bldY = 14;

  return TRUE;
}
