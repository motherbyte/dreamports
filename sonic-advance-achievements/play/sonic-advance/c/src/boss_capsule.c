// What every boss leaves behind: the capsule that drops once it's beaten, with the animals inside, the camera kept to
// the boss's screens, and the walk to the act's end once the capsule opens.
#include "core.h"
#include "bosses.h"
#include "malloc.h"
#include "sprite.h"
#include "stage.h"
#include "stage_goal.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"

// the capsule, small as it drops and grows, then large, with its switch on top, and the glass that flies off it
#define ANIM_CAPSULE_SMALL 578
#define ANIM_CAPSULE_LARGE 575
#define TILES_CAPSULE_LARGE 81
#define ANIM_CAPSULE_SWITCH 576
#define TILES_CAPSULE_SWITCH 6
#define ANIM_CAPSULE_GLASS 577
#define TILES_CAPSULE_GLASS 64
// the capsule's looks: closed, opening, open
#define CAPSULE_OPENING 1
#define CAPSULE_OPEN 2
// the birds that fly off, two kinds, and the tiles each animal takes
#define ANIM_BIRD 448
#define ANIM_BIRD_2 442
#define TILES_ANIMAL 4
// the capsule's size as it starts to drop, and its full size, in 256ths
#define SCALE_QUARTER 0x40
#define SCALE_1 0x100
// how fast it first rises, in 256ths of a pixel a frame, and how much slower it gets each frame
#define CAPSULE_RISE 0x800
#define CAPSULE_FALL 0x10
// how far it goes before it comes down in the middle of the screen
#define CAPSULE_TOP 224
#define CAPSULE_LAND_Y 96
// the middle of the screen, across and down
#define DISPLAY_CENTER_X 120
#define DISPLAY_HEIGHT 160
// how long a player knocked off the capsule can't be hurt, and how fast they're knocked
#define KNOCKED_INVULNERABLE 120
#define KNOCKED_SPEED_X 0x200
#define KNOCKED_SPEED_Y (-0x4E0)
#define KNOCKED_SPEED_Y_IN_WATER (-0x2A0)
// the capsule's sounds as it lands and as it opens
#define SE_CAPSULE_LAND 136
#define SE_CAPSULE_OPEN 137
// what sub_80096B0 says when a player stands on the switch, and what Coll_Player_Entity_Intersection says of a body
// inside the sprite's box
#define COLL_STOOD_ON 8
#define COLL_INSIDE 0x80000
// the player's states and how they look
#define MOVESTATE_FACING_LEFT 1
#define MOVESTATE_IN_AIR 2
#define MOVESTATE_4 4
#define MOVESTATE_STOOD_ON_OBJ 8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_20 0x20
#define MOVESTATE_IN_WATER 0x40
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_SPINDASH 0x400
#define MOVESTATE_IGNORE_INPUT 0x200000
#define MOVESTATE_ACT_CLEAR 0x800000
#define CHARSTATE_KNOCKED 15
#define CHARSTATE_ACT_CLEAR 29
// the buttons the walk to the act's end holds
#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
// where a player stops at the act's end: so far from the screen's right edge, or its left, and further for the
// partner
#define ACT_CLEAR_RIGHT 200
#define ACT_CLEAR_LEFT 40
// the frames before the results come once the player's pose has ended, or without it
#define ACT_CLEAR_POSE_WAIT 60
#define ACT_CLEAR_WAIT 240
// the player's sprite has shown its whole animation
#define SPRITE_FLAG_ANIM_OVER 0x4000
// a sprite flipped left to right, one drawn turned and stretched, twice its size, and which of the console's sets of
// turn and stretch values it takes
#define SPRITE_FLAG_X_FLIP 0x400
#define SPRITE_FLAG_ROT_SCALE_ENABLE 0x20
#define SPRITE_FLAG_ROT_SCALE_DOUBLE 0x40
#define SPRITE_FLAG_ROT_SCALE 0x1F
#define ROT_SCALE_SET(set) (set)
// the stage's flags: the timer stopped, and the players kept from the goal
#define STAGE_FLAGS_CAPSULE_OPEN 3
// a turn, in 1024ths
#define ANGLE_MASK 0x3FF

// a nut or bolt off a boss: its sprite, and where in video memory the boss keeps its tiles
#define ANIM_NUTS_AND_BOLTS 611
#define VRAM_NUTS_AND_BOLTS ((void *)0x06011000)

#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)

#define gStageAnimals gUnknown_080B8444
#define gRingCount gUnknown_03004FEC
#define gCourseTime gUnknown_03005034

/** How a sprite is turned, stretched and placed, as TransformSprite takes it. */
struct CapsuleTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  // the original's compiler rounds a struct up to four bytes
  /* 0x0A */ u16 fillerA;
};

/** The capsule's task: the capsule and its switch, how the capsule is turned as it drops, where it is in the stage,
 *  how far it has moved from there, and how fast it moves, in 256ths of a pixel a frame. */
struct BossCapsule {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct Sprite s2;
  /* 0x60 */ struct CapsuleTransform transform;
  /* 0x6C */ s16 worldX;
  /* 0x6E */ s16 worldY;
  /* 0x70 */ s16 offsetX;
  /* 0x72 */ s16 offsetY;
  /* 0x74 */ s16 speed;
  /* 0x76 */ u16 unk76;
};

/** A piece of the capsule's glass: its sprite, turned and stretched, where it is, its frames left, how fast it
 *  turns, how fast it moves, in 256ths of a pixel a frame, and how fast it shrinks. */
struct CapsuleGlass {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct CapsuleTransform transform;
  /* 0x3C */ s16 worldX;
  /* 0x3E */ s16 worldY;
  /* 0x40 */ u16 timer;
  /* 0x42 */ s16 turnSpeed;
  /* 0x44 */ s16 speedX;
  /* 0x46 */ s16 speedY;
  /* 0x48 */ s16 shrink;
};

/** The animals' task: where the capsule is, the frames it has run, and how many pairs it has let out. */
struct CapsuleAnimals {
  /* 0x00 */ s16 worldX;
  /* 0x02 */ s16 worldY;
  /* 0x04 */ s16 timer;
  /* 0x06 */ u16 unk6;
  /* 0x08 */ u16 count;
  /* 0x0A */ u16 unkA;
};

/** An animal that hops off: its sprite, how far it has moved, where it started, and how fast it moves, in 256ths of
 *  a pixel a frame. */
struct HoppingAnimal {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 offsetX;
  /* 0x34 */ s32 offsetY;
  /* 0x38 */ s16 worldX;
  /* 0x3A */ s16 worldY;
  /* 0x3C */ s16 speedY;
  /* 0x3E */ s16 speedX;
  /* 0x40 */ s16 hopSpeed;
};

/** A bird that flies off: its sprite, turned and stretched, how far it sways, where it is, where it flies to, and how
 *  far along its sway and its turn it is. */
struct FlyingAnimal {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct CapsuleTransform transform;
  /* 0x3C */ s32 swayX;
  /* 0x40 */ s32 swayY;
  /* 0x44 */ u16 worldX;
  /* 0x46 */ s16 worldY;
  /* 0x48 */ s16 unk48;
  /* 0x4A */ u8 filler4A[2];
  /* 0x4C */ u16 bob;
  /* 0x4E */ s16 targetY;
  /* 0x50 */ u16 turn;
  /* 0x52 */ s16 turnSpeed;
};

/** Where a task moves the camera's limits to, a pixel a frame. */
struct CameraPanning {
  /* 0x00 */ s16 top;
  /* 0x02 */ s16 bottom;
  /* 0x04 */ s16 left;
  /* 0x06 */ s16 right;
};

/** A player's walk to where they stand at the act's end: the frames waited, and the player. */
struct ActClearWalk {
  /* 0x00 */ s16 posed;
  /* 0x02 */ s16 waited;
  /* 0x04 */ struct StagePlayer *p;
};

extern const u16 gStageAnimals[][3];
extern u8 gOamMatrixIndex;
extern const s16 gSineTable[];

void TransformSprite(struct Sprite *s, struct CapsuleTransform *transform);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_AmyHammer_Spring(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
s32 sa2__sub_801F100(s32 p0, s32 p1, s32 layer, s32 p3, void *func);
s32 sa2__sub_801EC3C(s32 p0, s32 p1, s32 p2, u8 *p3);
u32 CreateStageResults(u32 ringCount, u32 courseTime);

/** CreateBossCapsule, 0x08015FB0: the capsule where the boss was beaten, small and turning, and its switch. */
void CreateBossCapsule(s16 worldX, s16 worldY) {
  struct Task *t;
  struct BossCapsule *capsule;
  struct Sprite *s;
  struct CapsuleTransform *tf;

#ifndef MATCHING
  extern void sa_ach_capsule_boss_beaten(void);
  sa_ach_capsule_boss_beaten();
#endif
  t = TaskCreate(CODE(Task_BossCapsuleInit), sizeof(struct BossCapsule), 0x2000, 0,
                 CODE(TaskDestructor_BossCapsule));
  capsule = TASK_DATA(t);

  capsule->worldX = worldX;
  capsule->worldY = worldY;
  capsule->offsetX = 0;
  capsule->offsetY = 0;
  capsule->speed = CAPSULE_RISE;

  s = &capsule->s;
  s->x = worldX;
  s->y = worldY;
  s->graphics.dest = VramMalloc(TILES_CAPSULE_LARGE);
  s->oamFlags = SPRITE_OAM_ORDER(19);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_CAPSULE_SMALL;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2) | SPRITE_FLAG_ROT_SCALE_ENABLE | ROT_SCALE_SET(16);

  s = &capsule->s2;
  s->x = worldX;
  s->y = worldY;
  s->graphics.dest = VramMalloc(TILES_CAPSULE_SWITCH);
  s->oamFlags = SPRITE_OAM_ORDER(20);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_CAPSULE_SWITCH;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  tf = &capsule->transform;
  tf->rotation = 0;
  tf->scaleX = SCALE_QUARTER;
  tf->scaleY = SCALE_QUARTER;
}

/** Task_BossCapsuleInit, 0x08016110: a frame of the capsule rising, turning and growing to its full size, slower
 *  each frame; once it's 224 pixels up, off the screen, it's the large capsule, upright, and starts to drop. */
void Task_BossCapsuleInit(void) {
  struct BossCapsule *capsuleData = TASK_DATA(gCurTask);
  struct BossCapsule *capsule = capsuleData;
  struct CapsuleTransform *tf = &capsule->transform;
  struct Sprite *s = &capsule->s;

  tf->x = capsule->worldX - gStageCamera.x;
  tf->y = (capsule->worldY - gStageCamera.y) - capsule->offsetY;
  if (tf->scaleX < SCALE_1) {
    tf->scaleY = tf->scaleX = tf->scaleX + 8;
  }
  tf->rotation += 0x10;

  UpdateSpriteAnimation(s);
  TransformSprite(s, tf);
  DisplaySprite(s);

  capsule->speed -= CAPSULE_FALL;
  capsule->offsetY += capsule->speed >> 8;

  if (capsule->offsetY > CAPSULE_TOP) {
    gCurTask->main = CODE(Task_801623C);
    capsule->unk76 = 0;
    s->graphics.anim = ANIM_CAPSULE_LARGE;
    s->variant = 0;
    s->frameFlags &= ~SPRITE_FLAG_ROT_SCALE_ENABLE;
  }
}

/** Task_801623C, 0x080161F0: a frame of the capsule dropping in the middle of the screen, until it lands on the
 *  ground: then the screen shakes, and a player it lands on is knocked off to the nearer side. */
void Task_801623C(void) {
  struct BossCapsule *capsule = TASK_DATA(gCurTask);
  struct Sprite *s = &capsule->s;
  struct Sprite *s2 = &capsule->s2;
  struct StagePlayer *p;
  s32 res;
  s32 sideX;
  s32 i;

  s->x = DISPLAY_CENTER_X;
  s->y = (capsule->worldY - gStageCamera.y) - capsule->offsetY;
  s2->x = s->x;
  s2->y = s->y;
  if (s->y >= 0) {
    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);
    DisplaySprite(s);
    DisplaySprite(s2);
  }

  capsule->speed -= CAPSULE_FALL;
  capsule->offsetY += capsule->speed >> 8;
  if (s->y < CAPSULE_LAND_Y) {
    return;
  }

  res = sa2__sub_801F100(gStageCamera.y + s->y + 8, gStageCamera.x + s->x, 1, 8, CODE(sa2__sub_801EC3C));
  if (res > 0) {
    return;
  }
  capsule->worldY = (capsule->worldY - capsule->offsetY) + res;
  gCurTask->main = CODE(Task_BossCapsuleUpdate);
  capsule->worldX = gStageCamera.x + DISPLAY_CENTER_X;
  CreateScreenShake(0x800, 0x40, 0x100, -1, 0x80);
  m4aSongNumStart(SE_CAPSULE_LAND);

  i = 0;
  do {
    p = PLAYER(i);

    if ((Coll_Player_Entity_Intersection(s, capsule->worldX, capsule->worldY, p) & COLL_INSIDE)
        || (Coll_Player_Entity_Intersection(s2, capsule->worldX, capsule->worldY, p) & COLL_INSIDE)) {
      p->unk1C = KNOCKED_INVULNERABLE;
      if ((p->x >> 8) < gStageCamera.x + DISPLAY_CENTER_X) {
        p->speedAirX = -KNOCKED_SPEED_X;
        sideX = (capsule->worldX + s->hitboxes[0].left) - p->unkE;
        if ((p->x >> 8) > sideX) {
          p->x = sideX << 8;
        }
      } else {
        p->speedAirX = +KNOCKED_SPEED_X;
        sideX = (capsule->worldX + s->hitboxes[0].right) + p->unkE;
        if ((p->x >> 8) < sideX) {
          p->x = sideX << 8;
        }
      }

      if (p->moveState & MOVESTATE_IN_WATER) {
        p->speedAirY = KNOCKED_SPEED_Y_IN_WATER;
      } else {
        p->speedAirY = KNOCKED_SPEED_Y;
      }

      p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      p->moveState &= ~MOVESTATE_20;
      p->moveState &= ~MOVESTATE_4;
      p->moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
      p->moveState |= MOVESTATE_IN_AIR;
      p->moveState &= ~MOVESTATE_SPINDASH;
      p->moveState &= ~MOVESTATE_100;
      p->unk40 = CHARSTATE_KNOCKED;

      STAND_UP(p);
      p->unk3D = 0;
      p->unk3E = 0;
    }

    {
      // the next player, the step in the register the original's compiler kept it in
#ifdef MATCHING
      register s32 step asm("r0") = 1;
      i += step;
      asm("" ::"r"(step));
#else
      i++;
#endif
    }
  } while (i < (s8)gUnknown_03005088);
}

/** Task_BossCapsuleUpdate, 0x08016444: a frame of the capsule on the ground, solid, with its switch: a player on the
 *  switch, or Amy's hammer on it, opens it, and every player stops and walks to the act's end. */
void Task_BossCapsuleUpdate(void) {
  struct BossCapsule *capsule;
  bool32 pressed;
  struct Sprite *s;
  struct Sprite *s2;

  pressed = FALSE;
  capsule = TASK_DATA(gCurTask);
  s = &capsule->s;
  s2 = &capsule->s2;
  s->x = capsule->worldX - gStageCamera.x;
  s->y = capsule->worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);

  {
    s32 i = 0;
    do {
      struct StagePlayer *p = PLAYER(i);

      if ((s8)p->unk40 != CHARSTATE_KNOCKED) {
        s16 prevPlayerY = gStagePlayer.y >> 8;
        sub_80096B0(s, capsule->worldX, capsule->worldY, p);

        if (!(gStagePlayer.moveState & MOVESTATE_DEAD)
            && ((prevPlayerY < (gStagePlayer.y >> 8)) || (capsule->worldY < (gStagePlayer.y >> 8)))) {
          p->x = ((capsule->worldX + s->hitboxes[0].left) - p->unkE) << 8;
          p->y = (capsule->worldY - p->unkF) << 8;
        }

        if ((sub_80096B0(s2, capsule->worldX, capsule->worldY, p) & COLL_STOOD_ON)
            || (Coll_AmyHammer_Spring(s2, capsule->worldX, capsule->worldY, p) != 0)) {
          pressed = TRUE;
        }
      }
    } while (++i < (s8)gUnknown_03005088);
  }

  if (pressed) {
    gCurTask->main = CODE(Task_8016650);
    gStageFlags |= STAGE_FLAGS_CAPSULE_OPEN;
    s->graphics.anim = ANIM_CAPSULE_LARGE;
    s->variant = CAPSULE_OPENING;
    m4aSongNumStart(SE_CAPSULE_OPEN);

    {
      s32 i = 0;
      do {
        struct StagePlayer *p = PLAYER(i);
        p->speedGroundX = 0;
        p->moveState |= MOVESTATE_IGNORE_INPUT;
        p->unk38 = 0;
        sub_801766C(p);
      } while (++i < (s8)gUnknown_03005088);
    }
  }
}

/** Task_8016650, 0x08016604: a frame of the capsule opening; once it's open, a player on the switch is in the air,
 *  the glass flies off both ways and the animals come out. */
void Task_8016650(void) {
  struct BossCapsule *capsule;
  struct Sprite *s;
  struct Sprite *s2;
  s32 acmdRes;

  capsule = TASK_DATA(gCurTask);
  s = &capsule->s;
  s2 = &capsule->s2;
  s->x = capsule->worldX - gStageCamera.x;
  s->y = capsule->worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y + 4;
  acmdRes = UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  {
    s32 i = 0;
    do {
      struct StagePlayer *p = PLAYER(i);

      if ((s8)p->unk40 != CHARSTATE_KNOCKED) {
        sub_80096B0(s, capsule->worldX, capsule->worldY, p);
        sub_80096B0(s2, capsule->worldX, capsule->worldY + 4, p);
      }
    } while (++i < (s8)gUnknown_03005088);
  }

  DisplaySprite(s);
  DisplaySprite(s2);

  if (acmdRes == 0) {
    struct CapsuleGlass *glassA;
    struct CapsuleGlass *glassB;
    s32 i = 0;

    do {
      struct StagePlayer *p = PLAYER(i);

      if ((p->moveState & MOVESTATE_STOOD_ON_OBJ) && (p->unk28 == (u32)s2)) {
        p->moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        p->moveState |= MOVESTATE_IN_AIR;
      }
    } while (++i < (s8)gUnknown_03005088);

    gCurTask->main = CODE(Task_801685C);
    s->graphics.anim = ANIM_CAPSULE_LARGE;
    s->variant = CAPSULE_OPEN;

    glassA = TASK_DATA(sub_80168F0(capsule->worldX, capsule->worldY, TILES_CAPSULE_GLASS, ANIM_CAPSULE_GLASS, 0));
    glassA->speedX = -SCALE_1;
    glassA->speedY = -2 * SCALE_1;
    glassA->shrink = 0;
    glassA->turnSpeed = 4;
    glassA->timer = 60;

    glassB = TASK_DATA(sub_80168F0(capsule->worldX, capsule->worldY, TILES_CAPSULE_GLASS, ANIM_CAPSULE_GLASS, 0));
    glassB->speedX = +SCALE_1;
    glassB->speedY = -2 * SCALE_1;
    glassB->shrink = 0;
    glassB->turnSpeed = 4;
    glassB->transform.scaleX = -SCALE_1;
    glassB->timer = 60;

    sub_801749C(capsule->worldX, capsule->worldY);
  }
}

/** Task_801685C, 0x08016810: a frame of the open capsule, solid. */
void Task_801685C(void) {
  struct BossCapsule *capsule = TASK_DATA(gCurTask);
  struct Sprite *s = &capsule->s;
  s32 i;

  TIME(0x08016810, 0x0801683E, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW);
  s->x = capsule->worldX - gStageCamera.x;
  s->y = capsule->worldY - gStageCamera.y;
  UpdateSpriteAnimation(s);

  i = 0;
  TIME(0x08016840, 0x08016846, 0x0801684B);
  do {
    struct StagePlayer *p = PLAYER(i);

#ifndef MATCHING
    if (i != 0) TIME(0x08016842, 0x08016848, 0x0801684B);
#endif
    if ((s8)p->unk40 != CHARSTATE_KNOCKED) {
      TIME(0x0801684A, 0x0801686A, 0x080096B1, IW, IW, IW);
      sub_80096B0(s, capsule->worldX, capsule->worldY, p);
    } else {
      TIME(0x0801684A, 0x08016856, 0x0801686D, IW);
    }
    TIME(0x0801686C, 0x08016878, i + 1 < (s8)gUnknown_03005088 ? 0x08016843 : 0x0801687B, IW);
  } while (++i < (s8)gUnknown_03005088);

  TIME(0x0801687A, 0x0801687E, 0x08004159);
  DisplaySprite(s);
  TIME(0x08016880, 0x08016884, BACK);
}

/** sub_80168F0, 0x080168A4: a piece of the capsule's glass at a place, turned and stretched, its task and sprite. */
struct Task *sub_80168F0(s16 worldX, s16 worldY, u16 numTiles, u16 anim, u8 variant) {
  struct CapsuleTransform *tf;
  struct Task *t;
  struct CapsuleGlass *glass;

  t = TaskCreate(CODE(Task_8016A14), sizeof(struct CapsuleGlass), 0x2000, 0, CODE(TaskDestructor_sub_80168F0));

  glass = TASK_DATA(t);
  tf = &glass->transform;
  glass->timer = 60;
  glass->worldX = worldX;
  glass->worldY = worldY;
  glass->speedX = +SCALE_1;
  glass->speedY = -2 * SCALE_1;
  glass->shrink = 8;
  glass->s.graphics.dest = VramMalloc(numTiles);
  glass->s.oamFlags = SPRITE_OAM_ORDER(20);
  glass->s.graphics.size = 0;
  glass->s.graphics.anim = anim;
  glass->s.variant = variant;
  glass->s.animCursor = 0;
  glass->s.qAnimDelay = 0;
  glass->s.prevVariant = -1;
  glass->s.animSpeed = SPRITE_ANIM_SPEED_1;
  glass->s.palId = 0;
  glass->s.frameFlags = SPRITE_FLAG_ROT_SCALE_DOUBLE | SPRITE_FLAG_ROT_SCALE_ENABLE | ROT_SCALE_SET(16);
  tf->rotation = 0;
  tf->scaleX = SCALE_1;
  tf->scaleY = SCALE_1;
  tf->x = worldX;
  tf->y = worldY;
  UpdateSpriteAnimation(&glass->s);
  return t;
}

/** Task_8016A14, 0x080169C8: a frame of a piece of glass flying off, falling, turning and shrinking, until its frames
 *  are up. */
void Task_8016A14(void) {
  struct CapsuleGlass *glass = TASK_DATA(gCurTask);
  struct CapsuleTransform *tf;

  tf = &glass->transform;
  TIME(0x080169C8, 0x080169EA, glass->timer == 0 ? 0x080169EDu : 0x080169FDu, IW, IW, IW, IW);
  if (glass->timer-- == 0) {
    TIME(0x080169EC, 0x080169F0, 0x08001621u);
    TaskDestroy(gCurTask);
    TIME(0x080169F2, 0x080169F2, 0x08016B1Bu);
    TIME(0x08016B1A, 0x08016B1E, BACK);
    return;
  }

  glass->speedY += 40;

  glass->worldX += glass->speedX >> 8;
  glass->worldY += glass->speedY >> 8;
  tf->x = glass->worldX - gStageCamera.x;
  tf->y = glass->worldY - gStageCamera.y;
  TIME(0x080169FC, 0x08016A38, glass->speedX > 0 ? 0x08016A3Bu : 0x08016A8Du, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW, IW, IW);

  if (glass->speedX > 0) {
    tf->rotation = (tf->rotation + glass->turnSpeed) & ANGLE_MASK;
#ifndef MATCHING
    if (tf->scaleX > -2 * SCALE_1) TIME(0x08016A3A, 0x08016A60, 0x08016A63u, IW, IW, IW, IW, IW, IW, IW);
    else TIME(0x08016A3A, 0x08016A56, 0x08016A63u, IW, IW, IW, IW, IW);
#endif
    if (tf->scaleX > -2 * SCALE_1) {
      tf->scaleX -= glass->shrink;
    }

    TIME(0x08016A62, tf->scaleX >= 0 ? 0x08016A6A : 0x08016A6C, tf->scaleX >= 0 ? 0x08016ABFu : 0x08016AD5u, IW, IW);
    if (tf->scaleX >= 0) {
      tf->scaleY = tf->scaleX;
      TIME(0x08016ABE, 0x08016AC0, 0x08016AD9u, IW);
    } else {
      tf->scaleY = -tf->scaleX;
      TIME(0x08016AD4, 0x08016AD6, 0x08016AD9u, IW);
    }
  } else {
    tf->rotation = (tf->rotation - glass->turnSpeed) & ANGLE_MASK;
#ifndef MATCHING
    if (tf->scaleX < +2 * SCALE_1) TIME(0x08016A8C, 0x08016AB2, 0x08016AB5u, IW, IW, IW, IW, IW, IW, IW);
    else TIME(0x08016A8C, 0x08016AA8, 0x08016AB5u, IW, IW, IW, IW, IW);
#endif

    if (tf->scaleX < +2 * SCALE_1) {
      tf->scaleX += glass->shrink;
    }

    TIME(0x08016AB4, 0x08016ABC, tf->scaleX < 0 ? 0x08016AD5u : 0x08016ABFu, IW, IW);
    if (tf->scaleX >= 0) {
      tf->scaleY = tf->scaleX;
      TIME(0x08016ABE, 0x08016AC0, 0x08016AD9u, IW);
    } else {
      tf->scaleY = -tf->scaleX;
      TIME(0x08016AD4, 0x08016AD6, 0x08016AD9u, IW);
    }
  }

  if (SPRITE_FLAG_ROT_SCALE_ENABLE & glass->s.frameFlags) {
    glass->s.frameFlags = glass->s.frameFlags & ~SPRITE_FLAG_ROT_SCALE;
    glass->s.frameFlags |= gOamMatrixIndex++;
    TIME(0x08016AD8, 0x08016B02, 0x080037D1u, IW, IW, IW, IW, IW, IW);
    TransformSprite(&glass->s, tf);
    TIME(0x08016B04, 0x08016B04, 0x08016B15u);
    TIME(0x08016B14, 0x08016B18, 0x08004159u);
  } else {
    glass->s.x = tf->x;
    glass->s.y = tf->y;
    TIME(0x08016AD8, 0x08016AE0, 0x08016B0Du, IW);
    TIME(0x08016B0C, 0x08016B18, 0x08004159u, IW, IW, IW, IW);
  }
  DisplaySprite(&glass->s);
  TIME(0x08016B1A, 0x08016B1E, BACK);
}

/** Task_8016B6C, 0x08016B20: every fourth frame, four times, two of the zone's animals hopping off either way and two
 *  birds flying off, but one of each the second time; then the task's end. */
void Task_8016B6C(void) {
  struct CapsuleAnimals *animals;
  struct HoppingAnimal *hopping;
  struct FlyingAnimal *flying;
  s32 rnd;

  animals = TASK_DATA(gCurTask);

  if ((animals->timer++ & 0x3) == 0) {
    if (animals->timer != 5) {
      hopping = TASK_DATA(sub_8016D80(animals->worldX, animals->worldY - 32, gStageAnimals[gCurrentLevel >> 1][0], 0));
      rnd = PseudoRandom32();
      hopping->speedX += rnd & 0xFF;
      if (1 & animals->count) {
        hopping->speedX = -hopping->speedX;
      }
      hopping->speedY += ((u32)(0x1F00 & rnd) >> 4);
      hopping->hopSpeed = hopping->speedY;
    }

    hopping = TASK_DATA(sub_8016D80(animals->worldX, animals->worldY - 32, gStageAnimals[gCurrentLevel >> 1][1], 0));
    rnd = PseudoRandom32();
    hopping->speedX += rnd & 0xFF;
    if (!(1 & animals->count)) {
      hopping->speedX = -hopping->speedX;
    }
    hopping->speedY += ((u32)(0x1F00 & rnd) >> 4);
    hopping->hopSpeed = hopping->speedY;
    if (animals->timer != 5) {
      flying = TASK_DATA(sub_8016F44(animals->worldX, animals->worldY - 32, ANIM_BIRD, 0));
      rnd = PseudoRandom32();
      flying->turnSpeed += (rnd & 7);
      if (1 & animals->count) {
        flying->turnSpeed = -flying->turnSpeed;
        flying->turn = 0x200;
      }
      flying->targetY = (gStagePlayer.y >> 8) - 32;
    }
    flying = TASK_DATA(sub_8016F44(animals->worldX, animals->worldY - 32, ANIM_BIRD_2, 0));
    rnd >>= 8;
    flying->turnSpeed += (rnd & 7);
    if (1 & animals->count) {
      flying->turnSpeed = -flying->turnSpeed;
      flying->turn = 0x200;
    }
    flying->targetY = (gStagePlayer.y >> 8) - 32;
    animals->count++;
  }
  if (animals->timer > 12) {
    animals->timer = 0;
    animals->unk6 = 0;
    TaskDestroy(gCurTask);
  }
}

/** sub_8016D80, 0x08016D34: an animal that hops off from a place, its task and sprite. */
struct Task *sub_8016D80(s16 worldX, s16 worldY, u16 anim, u8 variant) {
  struct Task *t;
  struct HoppingAnimal *animal;

  t = TaskCreate(CODE(sub_8016E54), sizeof(struct HoppingAnimal), 0x2000, 0, CODE(TaskDestructor_sub_8017658));

  animal = TASK_DATA(t);
  animal->worldX = (u16)worldX;
  animal->worldY = (u16)worldY;
  animal->speedY = -4 * SCALE_1;
  animal->hopSpeed = -4 * SCALE_1;
  animal->speedX = SCALE_1;
  animal->offsetY = 0;
  animal->offsetX = 0;
  animal->s.graphics.dest = VramMalloc(TILES_ANIMAL);
  animal->s.oamFlags = SPRITE_OAM_ORDER(15);
  animal->s.graphics.size = 0;
  animal->s.graphics.anim = anim;
  animal->s.variant = variant;
  animal->s.animCursor = 0;
  animal->s.qAnimDelay = 0;
  animal->s.prevVariant = 0xFF;
  animal->s.animSpeed = SPRITE_ANIM_SPEED_1;
  animal->s.palId = 0;
  animal->s.frameFlags = SPRITE_PRIORITY(2);

  return t;
}

/** sub_8016E54, 0x08016E08: a frame of an animal hopping, each hop as high as its first, turning back once it's 32
 *  pixels from where it started. */
void sub_8016E54(void) {
  struct HoppingAnimal *animal = TASK_DATA(gCurTask);
  struct Sprite *s = &animal->s;

  animal->speedY += 40;
  animal->offsetY += animal->speedY;
  animal->offsetX += animal->speedX;

#ifndef MATCHING
  if (animal->speedY > 0) {
    TIME(0x08016E08, 0x08016E54, 0x080401E9, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  } else {
    TIME(0x08016E08, 0x08016E38, 0x08016EA3, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  }
#endif
  if ((animal->speedY > 0)
      && (sa2__sub_801F100(animal->worldY + (animal->offsetY >> 8), animal->worldX + (animal->offsetX >> 8), 1, 8,
                           CODE(sa2__sub_801EC3C))
          < 0)) {
    animal->speedY = animal->hopSpeed;

    if (((animal->offsetX >> 8) < -32) && (animal->speedX < 0)) {
      TIME(0x08016E56, 0x08016E7C, 0x08016EA3, IW, IW, IW, IW, IW, IW);
      animal->speedX = -animal->speedX;
    } else if (((animal->offsetX >> 8) > 32) && (animal->speedX > 0)) {
      TIME(0x08016E56, 0x08016E6C, 0x08016E8D, IW, IW, IW);
      TIME(0x08016E8C, 0x08016EA0, 0x08016EA3, IW, IW, IW, IW);
      animal->speedX = -animal->speedX;
    }
#ifndef MATCHING
    else if ((animal->offsetX >> 8) < -32) {
      // one at its left end moving right: no turn
      TIME(0x08016E56, 0x08016E76, 0x08016E8D, IW, IW, IW, IW, IW);
      TIME(0x08016E8C, 0x08016E92, 0x08016EA3, IW);
    } else {
      TIME(0x08016E56, 0x08016E6C, 0x08016E8D, IW, IW, IW);
      if ((animal->offsetX >> 8) > 32) {
        TIME(0x08016E8C, 0x08016E9C, 0x08016EA3, IW, IW, IW);
      } else {
        TIME(0x08016E8C, 0x08016E92, 0x08016EA3, IW);
      }
    }
#endif
  }
#ifndef MATCHING
  else if (animal->speedY > 0) {
    // the ground not reached yet
    TIME(0x08016E56, 0x08016E58, 0x08016EA3);
  }
#endif

  if (animal->speedX < 0) {
    TIME(0x08016EA2, 0x08016EB0, 0x08016EC1, IW, IW);
    s->frameFlags &= ~SPRITE_FLAG_X_FLIP;
    TIME(0x08016EC0, 0x08016EE4, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  } else {
    TIME(0x08016EA2, 0x08016EA8, 0x08016EB9, IW);
    s->frameFlags |= SPRITE_FLAG_X_FLIP;
    TIME(0x08016EB8, 0x08016EE4, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  }

  s->x = ((animal->offsetX >> 8) + animal->worldX) - gStageCamera.x;
  s->y = ((animal->offsetY >> 8) + animal->worldY) - gStageCamera.y;
  UpdateSpriteAnimation(s);
  TIME(0x08016EE6, 0x08016EEA, 0x08004159);
  DisplaySprite(s);
  TIME(0x08016EEC, 0x08016EF2, BACK);
}

/** sub_8016F44, 0x08016EF8: a bird that flies off from a place, turned and stretched, its task and sprite. */
struct Task *sub_8016F44(s16 worldX, s16 worldY, u16 anim, u8 variant) {
  struct FlyingAnimal *bird;
  struct Task *t;
  struct CapsuleTransform *tf;
  struct Sprite *s;

  t = TaskCreate(CODE(sub_8017054), sizeof(struct FlyingAnimal), 0x2000, 0, CODE(TaskDestructor_sub_8017658));
  bird = TASK_DATA(t);
  s = &bird->s;
  tf = &bird->transform;
  bird->worldX = worldX;
  bird->worldY = worldY;
  bird->unk48 = -4 * SCALE_1;
  bird->swayY = 0;
  bird->swayX = 0;
  bird->bob = 0;
  bird->targetY = 0;
  bird->turn = 0;
  bird->turnSpeed = 1;
  s->graphics.dest = VramMalloc(TILES_ANIMAL);
  s->oamFlags = SPRITE_OAM_ORDER(20);
  s->graphics.size = 0;
  s->graphics.anim = anim;
  s->variant = variant;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2) | SPRITE_FLAG_ROT_SCALE_DOUBLE | SPRITE_FLAG_ROT_SCALE_ENABLE | ROT_SCALE_SET(16);
  tf->rotation = 0;
  tf->scaleX = SCALE_1;
  tf->scaleY = SCALE_1;

  return t;
}

/** sub_8017054, 0x08017008: a frame of a bird bobbing and circling, seen from the side, as it moves to the height it
 *  flies to, a pixel a frame. */
void sub_8017054(void) {
  struct FlyingAnimal *bird;
  struct CapsuleTransform *tf;
  struct Sprite *s;
  s32 sinA;
  s32 cosA;
  s16 cosB;
  s16 toTarget;

  bird = TASK_DATA(gCurTask);
  s = &bird->s;
  tf = &bird->transform;
  bird->bob = (bird->bob + 0x10) & ANGLE_MASK;
  bird->turn = (bird->turn + bird->turnSpeed) & ANGLE_MASK;
  sinA = gSineTable[bird->bob];
  bird->swayY = sinA >> 2;
  bird->swayX = gSineTable[bird->turn];
  cosA = gSineTable[bird->turn + 0x100];
  cosB = (cosA >> 8) + SCALE_1;
  tf->scaleY = cosB;

#ifndef MATCHING
  // where the run after the order's choice starts: the far one's store of it, or the near one's number
  u32 afterOrder = tf->scaleY > SCALE_1 ? 0x0801709C : 0x08017098;
#endif
  if (tf->scaleY > SCALE_1) {
    TIME(0x08017008, 0x08017080, 0x0801709D, IW, IW, IW, IW, IW, IW, IW, IW, ROM, IW, IW, ROM, IW, IW, ROM, IW);
    s->oamFlags = SPRITE_OAM_ORDER(15);
  } else {
    TIME(0x08017008, 0x0801707A, 0x08017099, IW, IW, IW, IW, IW, IW, IW, IW, ROM, IW, IW, ROM, IW, IW, ROM, IW);
    s->oamFlags = SPRITE_OAM_ORDER(17);
  }

  if (bird->turnSpeed > 0) {
    if ((bird->turn - 0x100) & 0x200) {
      TIME(afterOrder, 0x080170BC, 0x080170E1, IW, IW, IW);
      TIME(0x080170E0, 0x080170E6, 0x080170E9, IW);
      tf->scaleX = -cosB;
    } else {
      TIME(afterOrder, 0x080170BE, 0x080170D9, IW, IW, IW);
      TIME(0x080170D8, 0x080170DA, 0x080170E9, IW);
      tf->scaleX = cosB;
    }
  } else {
    TIME(afterOrder, 0x080170A8, 0x080170C5, IW, IW);
    if ((bird->turn - 0x100) & 0x200) {
      TIME(0x080170C4, 0x080170DA, 0x080170E9, IW, IW);
      tf->scaleX = cosB;
    } else {
      TIME(0x080170C4, 0x080170D6, 0x080170E1, IW);
      TIME(0x080170E0, 0x080170E6, 0x080170E9, IW);
      tf->scaleX = -cosB;
    }
  }

  toTarget = bird->worldY - bird->targetY;
  if (toTarget > 0) {
    TIME(0x080170E8, 0x08017102, 0x0801710B, IW, IW);
    TIME(0x0801710A, 0x0801710A, 0x0801710D, IW);
    bird->worldY--;
  } else if (toTarget < 0) {
    TIME(0x080170E8, 0x080170FE, 0x08017105, IW, IW);
    TIME(0x08017104, 0x0801710A, 0x0801710D, IW);
    bird->worldY++;
  }
#ifndef MATCHING
  else {
    TIME(0x080170E8, 0x080170FE, 0x08017105, IW, IW);
    TIME(0x08017104, 0x08017106, 0x0801710D);
  }
#endif

  tf->x = (bird->worldX + (bird->swayX >> 8)) - gStageCamera.x;
  tf->y = (bird->worldY + (bird->swayY >> 8)) - gStageCamera.y;
  s->frameFlags &= ~SPRITE_FLAG_ROT_SCALE;
  s->frameFlags |= gOamMatrixIndex++;
  TIME(0x0801710C, 0x08017152, 0x080034CD, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x08017154, 0x0801715A, 0x080037D1);
  TransformSprite(s, tf);
  TIME(0x0801715C, 0x08017160, 0x08004159);
  DisplaySprite(s);
  TIME(0x08017162, 0x08017166, BACK);
}

/** Task_PreBossCameraPan, 0x08017280: a frame of the camera's top and bottom limits moving a pixel to where the boss
 *  keeps them, and once both are there, the task's end. */
void Task_PreBossCameraPan(void) {
  struct CameraPanning *pan = TASK_DATA(gCurTask);

  if (pan->top > gStageCamera.minY) {
    TIME(0x08017280, 0x080172A4, 0x080172B7u, IW, IW, IW, IW, IW);
    gStageCamera.minY++;
    TIME(0x080172B6, 0x080172B6, 0x080172B9u, IW);
  } else if (pan->top < gStageCamera.minY) {
    TIME(0x08017280, 0x080172A0, 0x080172B1u, IW, IW, IW, IW, IW);
    gStageCamera.minY--;
    TIME(0x080172B0, 0x080172B6, 0x080172B9u, IW);
  }
#ifndef MATCHING
  else {
    TIME(0x08017280, 0x080172A0, 0x080172B1u, IW, IW, IW, IW, IW);
    TIME(0x080172B0, 0x080172B2, 0x080172B9u);
  }
#endif

  if (pan->bottom > gStageCamera.maxY) {
    TIME(0x080172B8, 0x080172C8, 0x080172D1u, IW, IW, IW);
    gStageCamera.maxY++;
    TIME(0x080172D0, 0x080172D0, 0x080172D3u, IW);
  } else if (pan->bottom < gStageCamera.maxY) {
    TIME(0x080172B8, 0x080172C4, 0x080172CBu, IW, IW, IW);
    gStageCamera.maxY--;
    TIME(0x080172CA, 0x080172D0, 0x080172D3u, IW);
  }
#ifndef MATCHING
  else {
    TIME(0x080172B8, 0x080172C4, 0x080172CBu, IW, IW, IW);
    TIME(0x080172CA, 0x080172CC, 0x080172D3u);
  }
#endif

  if ((pan->top == gStageCamera.minY) && (pan->bottom == gStageCamera.maxY)) {
    TIME(0x080172D2, 0x080172DE, 0x08001621u, IW, IW, IW);
    TaskDestroy(gCurTask);
  }
#ifndef MATCHING
  else {
    TIME(0x080172D2, 0x080172D8, 0x080172E1u, IW, IW);
  }
#endif
  TIME(0x080172E0, 0x080172E4, BACK);
}

/** Task_8017334, 0x080172E8: a frame of a player walking to where they stand at the act's end, to the right if
 *  they're right of the screen's middle, else to the left: once there they stop, face left and pose. */
void Task_8017334(void) {
  struct ActClearWalk *walk = TASK_DATA(gCurTask);
  struct StagePlayer *p;
  s16 screenX;

  p = walk->p;
  screenX = (p->x >> 8) - gStageCamera.x;

  if (screenX > DISPLAY_CENTER_X) {
    p->moveState |= MOVESTATE_IGNORE_INPUT;
    p->unk38 = DPAD_RIGHT;
    if ((ACT_CLEAR_RIGHT - (p->playerId * 8)) < screenX) {
      p->speedGroundX = 0;
      p->speedAirX = 0;
      p->moveState |= MOVESTATE_IGNORE_INPUT;
      p->unk38 = 0;
      p->moveState |= MOVESTATE_FACING_LEFT;
      p->unk40 = CHARSTATE_ACT_CLEAR;
      p->moveState |= MOVESTATE_ACT_CLEAR;
      walk->posed = 0;
      walk->waited = 0;
      gCurTask->main = CODE(Task_8017400);
    }
  } else {
    p->moveState |= MOVESTATE_IGNORE_INPUT;
    p->unk38 = DPAD_LEFT;
    if (((p->playerId * 8) + ACT_CLEAR_LEFT) > screenX) {
      p->speedGroundX = 0;
      p->speedAirX = 0;
      p->moveState |= MOVESTATE_IGNORE_INPUT;
      p->unk38 = 0;
      p->moveState |= MOVESTATE_FACING_LEFT;
      p->unk40 = CHARSTATE_ACT_CLEAR;
      p->moveState |= MOVESTATE_ACT_CLEAR;
      walk->posed = 0;
      walk->waited = 0;
      gCurTask->main = CODE(Task_8017400);
    }
  }
}

/** Task_8017400, 0x080173B4: a frame of a player posing at the act's end; for the first player, the results come a
 *  second after the pose has ended, or four seconds on if it never does. */
void Task_8017400(void) {
  struct ActClearWalk *walk = TASK_DATA(gCurTask);
  struct StagePlayer *p = walk->p;

  if (!(p->moveState & MOVESTATE_IN_AIR)) {
    p->unk40 = CHARSTATE_ACT_CLEAR;
  }

  if (p->playerId == 0) {
    if (p->bodySprite->s.frameFlags & SPRITE_FLAG_ANIM_OVER) {
      if (walk->posed++ > ACT_CLEAR_POSE_WAIT) {
        CreateStageResults(gRingCount, gCourseTime);
        TaskDestroy(gCurTask);
      }
    }
    if (walk->posed == 0) {
      if (walk->waited++ > ACT_CLEAR_WAIT) {
        CreateStageResults(gRingCount, gCourseTime);
        TaskDestroy(gCurTask);
      }
    }
  }
}

/** sub_801749C, 0x08017450: the task that lets the animals out of the capsule at a place. */
struct Task *sub_801749C(s16 worldX, s16 worldY) {
  struct Task *t;
  struct CapsuleAnimals *animals;

  t = TaskCreate(CODE(Task_8016B6C), sizeof(struct CapsuleAnimals), 0x2000, 0, NULL);
  animals = TASK_DATA(t);
  animals->timer = 0;
  animals->count = 0;
  animals->worldX = worldX;
  animals->worldY = worldY;

  return t;
}

/** CreatePreBossCameraPan, 0x08017490: the camera's top limit where the screen's top is and its bottom limit where
 *  its bottom is, or a screen lower if the boss keeps it lower, and the task that moves them to where it keeps them. */
struct Task *CreatePreBossCameraPan(s16 top, s16 bottom) {
  struct Task *t;
  struct CameraPanning *pan;

  t = TaskCreate(CODE(Task_PreBossCameraPan), sizeof(struct CameraPanning), 0x2000, 0, NULL);
  pan = TASK_DATA(t);

  pan->top = top;
  pan->bottom = bottom;
  gStageCamera.minY = gStageCamera.y;
  gStageCamera.maxY = gStageCamera.y + DISPLAY_HEIGHT;
  if (pan->bottom > gStageCamera.maxY) {
    gStageCamera.maxY = gStageCamera.y + DISPLAY_HEIGHT * 2;
  }
  return t;
}

/** sub_8017540, 0x080174F4: a nut or bolt off the boss, at a place in 256ths of a pixel, flipped either way or not
 *  at random. */
struct Task *sub_8017540(s32 qX, s32 qY) {
  struct Task *t = NULL;
  struct NutsAndBolts *bolts;
  struct Sprite *s;

  TIME(0x080174F4, 0x0801750E, 0x08017651u);
  t = CreateNutsAndBoltsTask(0x2000, VRAM_NUTS_AND_BOLTS, ANIM_NUTS_AND_BOLTS, 0, NULL);
  bolts = TASK_DATA(t);
  s = &bolts->s;
  bolts->qUnk30 = qX;
  bolts->qUnk34 = qY;
  s->frameFlags = SPRITE_PRIORITY(2);
  s->oamFlags = SPRITE_OAM_ORDER(20);
  s->frameFlags |= ((PseudoRandom32() & 0xC00) | SPRITE_PRIORITY(2));
  // (the multiply's own number is what it multiplies, as the original has it there)
  TIME(0x08017510, 0x08017546, BACK, IW, IW, IW, IW, IW, IW, 0x00196225u, IW, IW);
  return t;
}

/** TaskDestructor_BossCapsule, 0x0801755C: the capsule's tiles and its switch's given back. */
void TaskDestructor_BossCapsule(struct Task *t) {
  struct BossCapsule *capsule = TASK_DATA(t);
  TIME(0x0801755C, 0x0801756A, 0x08006C35, IW, IW);
  VramFree(capsule->s.graphics.dest);
  TIME(0x0801756C, 0x08017570, 0x08006C35, IW);
  VramFree(capsule->s2.graphics.dest);
  TIME(0x08017572, 0x08017576, BACK);
}

/** TaskDestructor_sub_80168F0, 0x08017578: a piece of glass's tiles given back. */
void TaskDestructor_sub_80168F0(struct Task *t) {
  struct CapsuleGlass *glass = TASK_DATA(t);
  TIME(0x08017578, 0x08017586, 0x08006C35, IW, IW);
  VramFree(glass->s.graphics.dest);
  TIME(0x08017588, 0x0801758A, BACK);
}

/** TaskDestructor_sub_8017658, 0x0801760C: an animal's tiles given back. */
void TaskDestructor_sub_8017658(struct Task *t) {
  struct HoppingAnimal *animal = TASK_DATA(t);
  TIME(0x0801760C, 0x0801761A, 0x08006C35, IW, IW);
  VramFree(animal->s.graphics.dest);
  TIME(0x0801761C, 0x0801761E, BACK);
}

/** sub_801766C, 0x08017620: the task that walks a player to where they stand at the act's end. */
void sub_801766C(struct StagePlayer *p) {
  struct Task *t = TaskCreate(CODE(Task_8017334), sizeof(struct ActClearWalk), 0x2000, 0, NULL);
  struct ActClearWalk *walk = TASK_DATA(t);
  walk->posed = 0;
  walk->p = p;
}
