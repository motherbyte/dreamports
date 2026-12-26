// The Moon Zone's Super Sonic airborne physics, landing check, dash aura, sparkles, boss intro text, and Super Egg
// Robo's ice projectile, freeze trap, and ice shards.
#include "core.h"
#include "boss_collision.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"
#include "super_egg_robo_extra.h"
#include "moon_zone_actors.h"
#include "time.h"

s32 Mod(s32 num, s32 denom);
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
s32 GetTileHeightAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);
void PlayerUpdatePosition(struct StagePlayer *p);
void PlayerLand(struct StagePlayer *p);
void *VramMalloc(u32 tiles);
void TransformSprite(struct Sprite *s, void *transform);
bool32 SuperSonicCheckDash(struct StagePlayer *p);
void SuperSonicFloorCollision(struct StagePlayer *p);
struct Task *CreateBossSpriteExtTask(void *param0, TaskMain main, TaskDestructor dtor);
void Task_MoonIceProjectileFly(void);
void CreateSuperExplosion(s32 x, s32 y, u8 unk);

extern u32 gUnknown_03005120;
extern u8 gUnknown_0300504C;
extern s32 gUnknown_03005C74;
extern const s16 gSineTable[];

struct MoonSpriteTransform {
  /* 0x00 */ u16 rotation;
  /* 0x02 */ s16 width;
  /* 0x04 */ s16 height;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
};

struct MoonPartInit {
  /* 0x00 */ u32 anim : 16;
  /* 0x02 */ u32 variant : 8;
  /* 0x03 */ u32 unused : 8;
  /* 0x04 */ void *tiles;
};

struct MoonBossPart {
  /* 0x00 */ s16 unk0;
  /* 0x02 */ u8 unk2;
  /* 0x03 */ u8 unk3;
  /* 0x04 */ s32 timer;
  /* 0x08 */ u32 unk8;
  /* 0x0C */ struct MoonSpriteTransform transform;
  /* 0x18 */ struct Sprite s;
  /* 0x48 */ u8 unk48[8];
  /* 0x50 */ s32 qX;
  /* 0x54 */ s32 qY;
  /* 0x58 */ s16 speedX;
  /* 0x5A */ s16 speedY;
  /* 0x5C */ s16 accelX;
  /* 0x5E */ s16 accelY;
  /* 0x60 */ u8 unk60[8];
  /* 0x68 */ s32 shakeX;
  /* 0x6C */ u32 unk6C;
  /* 0x70 */ u16 angle;
  /* 0x72 */ s16 angleSpeed;
};

struct SuperEggRobo {
  /* 0x00 */ u8 unk0[0x58];
  /* 0x58 */ u32 flags;
};

struct SuperEggRoboPartsRef {
  /* 0x00 */ struct SuperEggRobo *boss;
};

extern struct SuperEggRoboPartsRef gUnknown_030061F0;

static inline s32 ClampMoonX(s32 x) {
  return (x < 0) ? 0 : ((x > (240 << 9)) ? (240 << 9) : x);
}

#define MOON_PLAYER_CLAMP_X(p)                 \
  do {                                         \
    s32 x = (p)->x;                            \
    s32 oldX = x;                              \
    x = ClampMoonX(x);                         \
    if (x != oldX) {                           \
      if (!((p)->moveState & 2)) {             \
        (p)->speedGroundX = 0;                 \
      }                                        \
      (p)->speedAirX = 0;                      \
    }                                          \
    (p)->x = x;                                \
  } while (0)

/** MoonPlayer_UpdateAir, 0x08049BD8: updates Super Sonic while airborne or dashing in The Moon Zone, handling jump cut,
 *  horizontal control, arena X clamping, gravity, angle decay, and landing/ground checks. */
void MoonPlayer_UpdateAir(struct StagePlayer *p) {
  if ((s8)p->unk3E == 0) {
    s32 rot;

    if (SuperSonicCheckDash(p)) {
      return;
    }

    if (!(p->unk38 & gUnknown_030060E0[0]) && (p->moveState & 0x100)) {
      p->speedAirY = (p->speedAirY < -0x180) ? -0x180 : p->speedAirY;
    }

    switch (p->unk38 & 0x30) {
      case 0x20:
        p->speedAirX -= 72;
        if (p->speedAirX < -0x200) {
          p->speedAirX = -0x200;
        }
        break;
      case 0x10:
        p->speedAirX += 72;
        if (p->speedAirX > 0x200) {
          p->speedAirX = 0x200;
        }
        break;
    }

    MOON_PLAYER_CLAMP_X(p);

    PlayerUpdatePosition(p);
    PlayerUpdatePosition(p);

    p->speedAirY += 32;

    rot = (s8)p->unk14;
    if (rot < 0) {
      rot += 2;
      if (rot > 0) rot = 0;
    } else if (rot > 0) {
      rot -= 2;
      if (rot < 0) rot = 0;
    }
    p->unk14 = rot;

    if (p->speedAirY >= 0) {
      MoonPlayer_CheckLanding(p);
    }

    p->unk40 = 2;
  } else {
    p->speedGroundX -= 64;
    if (p->speedGroundX <= 0) {
      p->unk3E = 0;
      p->speedAirX = 0;
      p->speedAirY = 0;
    } else {
      p->speedAirX = p->speedGroundX;
    }

    MOON_PLAYER_CLAMP_X(p);

    PlayerUpdatePosition(p);
    PlayerUpdatePosition(p);
    SuperSonicFloorCollision(p);
    p->unk40 = 3;
  }
}

/** MoonPlayer_CheckLanding, 0x08049F9C: casts two downward terrain sensors under Super Sonic against The Moon Zone's
 *  looping floor and lands the player when reaching ground. */
void MoonPlayer_CheckLanding(struct StagePlayer *p) {
  s32 camX = gStageCamera.x;
  s32 wrappedX = camX + (gUnknown_03005120 << 3);
  s32 px, py;
  s32 savedUnk3D;
  u8 layer;
  s32 res1, res2;

  if (wrappedX - 72 > 0xA7F) {
    wrappedX -= 72;
    wrappedX = Mod(wrappedX, 2688) + 72;
  }

  px = p->x - ((camX - wrappedX) << 8);
  py = p->y;
  savedUnk3D = (s8)p->unk3D;
  layer = p->unk27;

  {
    s32 yInt = py >> 8;
    s32 y0 = yInt + p->unkF;
    s32 xInt = px >> 8;
    s32 xL = xInt - 2;
    s32 y1, xR;
    res1 = PlayerSensorCast(y0, xL - p->unkE, layer, 8, NULL, CODE(GetTileHeightAndRotation));
    y1 = yInt + p->unkF;
    xR = xInt + 2;
    res2 = PlayerSensorCast(y1, xR + p->unkE, layer, 8, NULL, CODE(GetTileHeightAndRotation));
  }
  if (res2 > res1) {
    res2 = res1;
  }

  if (res2 < 0) {
    p->y += res2 << 8;
    p->speedGroundX = p->speedAirX;
    p->speedAirY = 0;
    PlayerLand(p);
    p->unk3D = savedUnk3D;
  }
}

/** Task_MoonSuperSonicAura, 0x0804A38C: follows Super Sonic during a Moon Zone dash, switching to its fade-out variant
 *  when the dash ends and alternating sprite priority every two frames. */
void Task_MoonSuperSonicAura(void) {
  struct MoonBossPart *part = TASK_DATA(gCurTask);
  struct Sprite *s = &part->s;
#ifdef MATCHING
  register struct StagePlayer *p asm("r5") = &gStagePlayer;
#else
  struct StagePlayer *p = &gStagePlayer;
#endif
  struct StageCamera *cam = &gStageCamera;
  s32 sx, sy;

  part->qX = p->x;
  part->qY = p->y;

  if ((p->moveState & 0x80) || (part->unk2 != 0 && (s->frameFlags & 0x4000))) {
    TaskDestroy(gCurTask);
    return;
  }

  if ((s8)p->unk3E == 0 || (p->moveState & 0x8000000)) {
    part->unk2 = 1;
    s->graphics.anim = 400;
    s->variant = 1;
  }

  sx = (part->qX >> 8) - cam->x;
  sy = (part->qY >> 8) - cam->y;
  s->x = sx;
  s->y = sy;

  if (gUnknown_03005120 & 2) {
    s->frameFlags = (s->frameFlags & ~0x3000) | 0x2000;
  } else {
    s->frameFlags = (s->frameFlags & ~0x3000) | 0x1000;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** CreateMoonSparkle, 0x0804A464: spawns a Moon Zone sparkle particle at (qX, qY) while sparkle slots remain. */
void CreateMoonSparkle(s32 qX, s32 qY, u32 variant) {
  struct MoonPartInit init;
  struct Task *t;
  struct MoonBossPart *part;

  if (gUnknown_03005C74 <= 0) {
    return;
  }
  gUnknown_03005C74--;

  if (variant != 0) {
    init.anim = 0x307;
    init.variant = 1;
  } else {
    init.anim = 0x307;
    init.variant = 0;
  }
  init.tiles = VramMalloc(4);

  t = MoonBoss_CreatePartTask(&init, CODE(Task_MoonSparkle), CODE(TaskDestructor_MoonSparkle));
  part = TASK_DATA(t);
  part->qX = qX;
  part->qY = qY;
  part->speedX = 0;
  part->accelX = -64;
  part->s.oamFlags = 0x200;
  part->s.frameFlags = 0x1400;
}

/** Task_MoonSparkle, 0x0804A518: animates and drifts a Moon Zone sparkle leftward until its animation finishes or it
 *  leaves the screen. */
void Task_MoonSparkle(void) {
  struct MoonBossPart *part = TASK_DATA(gCurTask);
  struct Sprite *s = &part->s;
  struct StageCamera *cam = &gStageCamera;
  s32 sx = (part->qX >> 8) - cam->x;
  s32 sy = (part->qY >> 8) - cam->y;

  if ((s->frameFlags & 0x4000) || (u32)(sx + 16) > 0x10F) {
    TaskDestroy(gCurTask);
    return;
  }

  s->x = sx;
  s->y = sy;
  UpdateSpriteAnimation(s);
  DisplaySprite(s);

  part->qX += part->speedX;
  part->speedX += part->accelX;
}

#ifdef MATCHING
#define SET_BANNER_FLAG(part) \
  do { \
    u32 flag = 0x40000; \
    asm("" : "+r"(flag)); \
    (part)->s.frameFlags = flag; \
  } while (0)
#else
#define SET_BANNER_FLAG(part) ((part)->s.frameFlags = 0x40000)
#endif

/** CreateMoonBossIntroText, 0x0804A5A4: spawns the four stacked affine banner sprites for the Moon Zone boss intro. */
void CreateMoonBossIntroText(s32 qX, s32 qY) {
  struct MoonPartInit init0, init1, init2, init3;
  struct Task *t;
  struct MoonBossPart *part;

  init0.anim = 0x2CF;
  init0.variant = 0;
  init0.tiles = VramMalloc(16);
  t = MoonBoss_CreatePartTask(&init0, CODE(Task_MoonBossIntroText), CODE(TaskDestructor_MoonBossPart));
  part = TASK_DATA(t);
  part->unk0 = 0;
  part->qX = qX;
  part->qY = qY;
  part->s.oamFlags = 0;
  part->s.frameFlags = 0;
  part->transform.width = 256;
  part->transform.height = 256;

  init1.anim = 0x2CF;
  init1.variant = 1;
  init1.tiles = VramMalloc(16);
  t = MoonBoss_CreatePartTask(&init1, CODE(Task_MoonBossIntroText), CODE(TaskDestructor_MoonBossPart));
  part = TASK_DATA(t);
  part->unk0 = 1;
  part->qX = qX;
  part->qY = qY;
  part->s.oamFlags = 0;
  part->transform.width = 256;
  part->transform.height = 256;
  SET_BANNER_FLAG(part);

  init2.anim = 0x2CF;
  init2.variant = 2;
  init2.tiles = VramMalloc(16);
  t = MoonBoss_CreatePartTask(&init2, CODE(Task_MoonBossIntroText), CODE(TaskDestructor_MoonBossPart));
  part = TASK_DATA(t);
  part->unk0 = 2;
  part->qX = qX;
  part->qY = qY;
  part->s.oamFlags = 0;
  part->transform.width = 256;
  part->transform.height = 256;
  SET_BANNER_FLAG(part);

  init3.anim = 0x2CF;
  init3.variant = 3;
  init3.tiles = VramMalloc(16);
  t = MoonBoss_CreatePartTask(&init3, CODE(Task_MoonBossIntroText), CODE(TaskDestructor_MoonBossPart));
  part = TASK_DATA(t);
  part->unk0 = 3;
  part->qX = qX;
  part->qY = qY;
  part->s.oamFlags = 0;
  part->transform.width = 256;
  part->transform.height = 256;
  SET_BANNER_FLAG(part);
}
#undef SET_BANNER_FLAG

/** Task_MoonBossIntroText, 0x0804A6E8: pulses and displays one layer of the Moon Zone boss intro banner for 192 frames,
 *  unlocking Super Egg Robo at frame 128. */
void Task_MoonBossIntroText(void) {
  struct MoonBossPart *part = TASK_DATA(gCurTask);
  struct Sprite *s = &part->s;
  struct MoonSpriteTransform *transform;
  s32 sx, sy, phase, scaleX, scaleY;

  if (part->timer > 191) {
    TaskDestroy(gCurTask);
    return;
  }

  if (part->timer == 128 && part->unk0 == 0) {
    gUnknown_030061F0.boss->flags &= ~0x400000;
  }

  sx = part->qX >> 8;
  sy = part->qY >> 8;
  phase = (part->timer & 0x1F) << 11;

  if (phase != 0) {
    if (phase <= 0x3FFF) {
      scaleX = 256;
      scaleY = gSineTable[(u32)phase >> 6] >> 6;
      goto have_scale;
    } else if (phase > 0xDFFF) {
      s32 idx = (phase - 0xE000) << 1;
      s32 v = gSineTable[(idx >> 6) & 0x3FF] >> 6;
      scaleX = v + 256;
      scaleY = 256 - v;
      goto have_scale;
    }
  }
  scaleY = 256;
  scaleX = 256;
have_scale:

  if (scaleX == 0) scaleX = 2;
  if (scaleY == 0) scaleY = 2;

  transform = &part->transform;
  transform->x = sx;
  transform->y = sy;
  transform->width = scaleX;
  transform->height = scaleY;

  s->frameFlags &= ~0x1F;
  s->frameFlags |= (u8)(gUnknown_0300504C++ | 0x60);

  UpdateSpriteAnimation(s);
  TransformSprite(s, transform);
  DisplaySprite(s);
  part->timer++;
}

/** TaskDestructor_MoonSparkle, 0x0804A7FC: returns a sparkle slot and frees its VRAM tiles. */
void TaskDestructor_MoonSparkle(struct Task *t) {
  gUnknown_03005C74++;
  TIME(0x0804A7FC, 0x0804A808, 0x0804CF55, IW, IW);
  TaskDestructor_MoonBossPart(t);
  TIME(0x0804A80A, 0x0804A80C, BACK);
}

/** CreateMoonSuperSonicAura, 0x0804A820: spawns Super Sonic's dash aura sprite task in The Moon Zone. Its caller hands it
 *  the player, which it never reads. */
void CreateMoonSuperSonicAura(struct StagePlayer *p) {
  struct MoonPartInit init;
  struct Task *t;
  struct MoonBossPart *part;

  init.anim = 400;
  init.variant = 0;
  init.tiles = VramMalloc(40);
  t = MoonBoss_CreatePartTask(&init, CODE(Task_MoonSuperSonicAura), CODE(TaskDestructor_MoonBossPart));
  part = TASK_DATA(t);
  part->s.oamFlags = 0x200;
  part->s.frameFlags = 0x1400;
}

/** Task_MoonIceProjectileSpawn, 0x0804AC18: drifts a newly spawned freeze orb leftward for its countdown before
 *  switching to homing mode. */
void Task_MoonIceProjectileSpawn(void) {
  struct MoonBossPart *part = TASK_DATA(gCurTask);
  struct Sprite *s = &part->s;
  struct StageCamera *cam = &gStageCamera;
  s32 sx = (part->qX >> 8) - cam->x;
  s32 sy = (part->qY >> 8) - cam->y;

  if ((u32)(part->qX + 0x2000) > 0x20000) {
    TaskDestroy(gCurTask);
    return;
  }

  MoonIce_DrawDouble(s, sx, sy);
  MoonBoss_ApplyPartVelocity(part);

  if (--part->timer <= 0) {
    s->graphics.anim = 0x29E;
    s->variant = 2;
    s->prevVariant = 0xFF;
    part->speedX = 0;
    part->speedY = 0;
    gCurTask->main = CODE(Task_MoonIceProjectileHome);
  }
}

/** Task_MoonIceProjectileHome, 0x0804ACD8: tracks Super Sonic vertically until aligned, checking for dash destruction
 *  or freeze grab, then launches horizontally. */
void Task_MoonIceProjectileHome(void) {
  struct MoonBossPart *part = TASK_DATA(gCurTask);
  struct Sprite *s = &part->s;
  struct SuperEggRobo *boss = gUnknown_030061F0.boss;
  struct StagePlayer *p = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;
  s32 sx = (part->qX >> 8) - cam->x;
  s32 sy = (part->qY >> 8) - cam->y;
  s32 dy;

  if ((u32)(part->qX + 0x2000) > 0x20000) {
    TaskDestroy(gCurTask);
    return;
  }

  switch (MoonIce_CheckPlayerCollision(part, s, boss, p)) {
    case -1:
      return;
    case 0:
      MoonIce_DrawDouble(s, sx, sy);
      break;
    case 1:
      MoonIce_DrawDouble(s, sx, sy);
      return;
  }

  MoonBoss_ApplyPartVelocity(part);

  dy = p->y - part->qY;
  if (dy < -0x800) {
    part->speedY = -0x100;
  } else if (dy > 0x800) {
    part->speedY = 0x100;
  } else {
    part->speedX = -0x300;
    part->speedY = 0;
    gCurTask->main = CODE(Task_MoonIceProjectileFly);
  }
}

/** Task_MoonIceTrapGrab, 0x0804ADE0: plays the freeze-encasing animation over Super Sonic, then locks player movement
 *  and switches to the button-mash hold state. */
void Task_MoonIceTrapGrab(void) {
  struct MoonBossPart *part = TASK_DATA(gCurTask);
  struct Sprite *s = &part->s;
  struct StagePlayer *p = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;

  if ((s16)p->unk1C != 0) {
    p->moveState &= ~0x8000000;
    CreateMoonIceShards(part->qX, part->qY);
    TaskDestroy(gCurTask);
    return;
  }

  part->qX = p->x;
  part->qY = p->y;
  MoonIce_DrawDouble(s, (part->qX >> 8) - cam->x, (part->qY >> 8) - cam->y);

  if (s->frameFlags & 0x4000) {
    part->timer = 240;
    p->speedGroundX = 0;
    p->speedAirX = 0;
    p->speedAirY = 0;
    p->unk3E = 0;
    p->moveState |= 0x400000;
    p->moveState |= 0x100000;
    s->graphics.anim = 0x29E;
    s->variant = 1;
    s->prevVariant = 0xFF;
    gCurTask->main = CODE(Task_MoonIceTrapHold);
  }
}

/** Task_MoonIceTrapHold, 0x0804AECC: holds Super Sonic frozen for up to 240 frames (shortened by left/right presses),
 *  shaking the ice sprite and shattering into shards when released. */
void Task_MoonIceTrapHold(void) {
  struct MoonBossPart *part = TASK_DATA(gCurTask);
  struct Sprite *s = &part->s;
  struct StagePlayer *p = &gStagePlayer;
  struct StageCamera *cam = &gStageCamera;
  u16 pressed;

  if ((s16)p->unk1C != 0 || --part->timer < 0) {
    p->moveState &= ~0x8000000;
    p->moveState &= ~0x400000;
    p->moveState &= ~0x100000;
    CreateMoonIceShards(part->qX, part->qY);
    TaskDestroy(gCurTask);
    return;
  }

  if (p->unk3A & 0x30) {
    part->timer -= 20;
  }

  SuperSonicFloorCollision(p);

  part->qX = p->x + part->shakeX;
  part->qY = p->y;
  part->shakeX -= part->shakeX >> 2;

  part->shakeX = (((p->unk3A & 0x10) << 1) - (p->unk3A & 0x20)) << 5;

  MoonIce_DrawDouble(s, (part->qX >> 8) - cam->x, (part->qY >> 8) - cam->y);
}

/** CreateMoonIceShards, 0x0804AF98: spawns two spinning ice shard particles flying apart from a shattered freeze
 *  orb or trap. */
void CreateMoonIceShards(s32 qX, s32 qY) {
  struct MoonPartInit init;
  s32 i;

  init.anim = 0x29F;
  init.variant = 0;
  init.tiles = (void *)0x06012580;

  for (i = 0; i < 2; i++) {
    struct Task *t = CreateBossSpriteExtTask(&init, CODE(Task_MoonIceShard), NULL);
    struct MoonBossPart *part = TASK_DATA(t);

    part->qX = qX;
    part->qY = qY;

    gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
    part->speedX = -(((gPseudoRandom & 0x7F00) >> 8) + 128);

    gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
    part->speedY = ((gPseudoRandom & 0x7F00) >> 8) + 64;
    part->accelY = 7;

    gPseudoRandom = gPseudoRandom * 0x196225 + 0x3C6EF35F;
    part->angleSpeed = ((gPseudoRandom << 13) >> 21) - 0x400;

    if (i & 1) {
      part->transform.width = -256;
      part->speedX = -part->speedX;
    }

    part->s.oamFlags = 0x300;
    part->s.frameFlags = 0x1000;
  }
}

/** Task_MoonIceShard, 0x0804B0A4: rotates and moves one ice shard under gravity until it leaves the arena. */
void Task_MoonIceShard(void) {
  struct MoonBossPart *part = TASK_DATA(gCurTask);
  struct Sprite *s = &part->s;
  struct MoonSpriteTransform *transform = &part->transform;
  struct StageCamera *cam = &gStageCamera;
  s32 sx = (part->qX >> 8) - cam->x;
  s32 sy = (part->qY >> 8) - cam->y;

  if ((u32)(part->qX + 0x2000) > 0x22000 || (u32)(part->qY + 0x2000) > 0x16000) {
    TaskDestroy(gCurTask);
    return;
  }

  transform->x = sx;
  transform->y = sy;
  transform->rotation = part->angle >> 6;

  s->frameFlags &= ~0x1F;
  s->frameFlags |= (u8)(gUnknown_0300504C++ | 0x20);

  UpdateSpriteAnimation(s);
  TransformSprite(s, transform);
  DisplaySprite(s);

  part->qX += part->speedX;
  part->qY += part->speedY;
  part->speedX += part->accelX;
  part->speedY += part->accelY;
  part->angle += part->angleSpeed;
}

/** MoonIce_CheckPlayerCollision, 0x0804B1C8: checks collision between a freeze orb and Super Sonic, shattering it if
 *  Super Sonic is dashing or encasing him in ice otherwise. */
s32 MoonIce_CheckPlayerCollision(struct MoonBossPart *part, struct Sprite *s, struct SuperEggRobo *boss,
                                 struct StagePlayer *p) {
  if (!(p->moveState & 0x8000000) && sub_800C0E0(s, (s16)(part->qX >> 8), (s16)(part->qY >> 8), p) != 0) {
    if ((s8)p->unk3E != 0) {
      m4aSongNumStart(138);
      CreateSuperExplosion(part->qX >> 8, part->qY >> 8, 8);
      CreateMoonIceShards(part->qX, part->qY);
      TaskDestroy(gCurTask);
      return -1;
    }

    if ((s16)p->unk1C == 0 && !(boss->flags & 0x80)) {
      s->graphics.anim = 0x29E;
      s->variant = 3;
      s->prevVariant = 0xFF;
      p->moveState |= 0x8000000;
      gCurTask->main = CODE(Task_MoonIceTrapGrab);
      return 1;
    }
  }

  return 0;
}

/** CreateMoonZoneRing, 0x0804B288: spawns Super Egg Robo's freeze orb projectile at (qX, qY). */
void CreateMoonZoneRing(s32 qX, s32 qY) {
  struct MoonPartInit init;
  struct Task *t;
  struct MoonBossPart *part;

  init.anim = 0x29E;
  init.variant = 0;
  init.tiles = VramMalloc(8);

  t = CreateBossSpriteExtTask(&init, CODE(Task_MoonIceProjectileSpawn), CODE(TaskDestructor_MoonBossPart));
  part = TASK_DATA(t);
  part->qX = qX;
  part->qY = qY;
  part->speedX = -0x100;
  part->timer = 48;
  part->s.oamFlags = 0x300;
  part->s.frameFlags = 0x1000;
}

/** MoonIce_DrawDouble, 0x0804B2F8: draws a freeze orb or ice trap sprite twice, once vertically flipped and blended
 *  and once normal. */
void MoonIce_DrawDouble(struct Sprite *s, s32 sx, s32 sy) {
  s->x = sx;
  s->y = sy;
  UpdateSpriteAnimation(s);
  s->frameFlags |= 0xC0000;
  s->frameFlags |= 0x800;
  DisplaySprite(s);
  s->frameFlags &= ~0xC0000;
  s->frameFlags &= ~0x800;
  DisplaySprite(s);
}
