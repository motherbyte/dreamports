// The player in a special stage: state/sprite setup, steering, animation, movement, placement, and main flight task.
#include "special_stage.h"

struct MP2KPlayerState;
struct SpMPlayTableEntry {
  struct MP2KPlayerState *info;
  u32 unk4;
  u32 unk8;
};
struct SpSongTableEntry {
  const void *header;
  u16 ms;
  u16 me;
};

extern const struct SpMPlayTableEntry gStageMPlayTable[];
extern const struct SpSongTableEntry gStageSongTable[];
extern const s16 gSineTable[];
extern const u16 gUnknown_084A6F04[];
extern const s16 gUnknown_084800C4[16][2];
extern const u16 gUnknown_08480084[16][2];
extern const u16 gUnknown_0848005C[10][2];
extern const u16 gUnknown_08480114[][2];
extern const s16 gUnknown_0848012C[][3];

void MPlayStop(struct MP2KPlayerState *mplayInfo);
void CreateSpStageTrickSoundTask(u16 songA, u16 songB);
void SpStagePlayerTrick(void);
void SpStagePlayerBumperTrick(void);
void Task_SpStagePlayerTrick(void);
void Task_SpStagePlayerBumperTrick(void);
void TasksDestroyInPriorityRange(u16 lower, u16 upper);
void CreateSpecialStageTitleCard(u8 showWord);
void Task_SpStagePlayerGlide(void);
void SpStageTransformSprite(struct Sprite *s, struct SpSpriteTransform *tf);

// The compiler's own product of two doubles, which the console works out with no hardware for it, called by name so the
// stack under it holds what the console's does (kit/gba/c/lib/libgcc/). The console keeps a double's high word first.
#ifdef MATCHING
double __floatsidf(int value);
double __muldf3(double a, double b);
int __fixdfsi(double value);
#define TIMES(product, value, by, high) __fixdfsi(__muldf3(__floatsidf(value), by))
#else
unsigned long long __floatsidf(int value);
unsigned long long __muldf3(unsigned int aHigh, unsigned int aLow, unsigned int bHigh, unsigned int bLow);
int __fixdfsi(unsigned int high, unsigned int low);
#define TIMES(product, value, by, high)                                                            \
  (product = __floatsidf(value),                                                                   \
   product = __muldf3((unsigned int)product, (unsigned int)(product >> 32), high, 0),              \
   __fixdfsi((unsigned int)product, (unsigned int)(product >> 32)))
#endif
#define TIMES_1_5(product, value) TIMES(product, value, 1.5, 0x3FF80000)
#define TIMES_3(product, value) TIMES(product, value, 3.0, 0x40080000)

/** SpStagePlayerInitState, 0x08029DDC: initializes the special stage player state struct for the given character. */
void SpStagePlayerInitState(s16 character) {
  struct SpStagePlayer *p = &gUnknown_03005690;

  p->character = character;
  p->x = 0;
  p->y = 0;
  p->depth = 0;
  p->lift = -52;
  p->vx = 0;
  p->vy = 0;
  p->speed = 0x800;
  p->unk1A = 0;
  p->unk2B = 0;
  p->state = 0;
  p->flags = 1;
  p->end = 0;
  p->unk2E = 0;
  p->unk30 = 0;
  p->unk31 = 0;
  p->unk40 = 1;
  p->held = 0;
  p->pressed = 0;
  p->anim = gUnknown_084A6F04[p->character] + 27;
  p->variant = 4;
  p->blink = 0;
  p->unk3F = 0;
  p->pad = 0;
  p->lastPad = 0;
  p->window = 0;
  p->cooldown = 0;
  p->timer = 0;
}

/** SpStagePlayerInitSprite, 0x08029E78: initializes the special stage player's Sprite and affine transform struct. */
void SpStagePlayerInitSprite(s16 character) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;

  (void)character;
  s->graphics.dest = (void *)OBJ_VRAM0;
  s->graphics.size = 0;
  s->graphics.anim = p->anim;
  s->variant = p->variant;
  s->prevVariant = 0xFF;
  s->x = (p->x >> 8) + 120;
  s->y = 80 - (p->y >> 8);
  s->oamFlags = 0x180;
  s->qAnimDelay = 0;
  s->animSpeed = 16;
  s->palId = 0;
  s->frameFlags = 0x2020;

  gUnknown_030055F0.tf.rotation = 0;
  gUnknown_030055F0.tf.scaleX = 0x100;
  gUnknown_030055F0.tf.scaleY = 0x100;
  gUnknown_030055F0.tf.x = 0;
  gUnknown_030055F0.tf.y = 0;
}

/** SpStagePlayerCheckHits, 0x08029F00: checks whether a bomb hit or a new dash pad interrupts normal flight. */
s32 SpStagePlayerCheckHits(struct SpStagePlayer *p) {
  if (p->flags & 1) return 0;

  if (p->flags & 8) {
    p->state = 2;
    p->flags &= ~8;
    SpStagePlayerHit();
    return 1;
  }

  if ((p->flags & 4) && p->lastPad != p->pad) {
    p->state = 1;
    p->flags &= ~4;
    p->lastPad = p->pad;
    SpStagePlayerDash();
    return 1;
  }

  return 0;
}

/** SpStagePlayerCheckTrick, 0x08029F74: handles trick cooldown, bumper trick window, and regular trick triggers. */
s32 SpStagePlayerCheckTrick(struct SpStagePlayer *p) {
  if (p->cooldown != 0) {
    p->cooldown--;
    p->window = 0;
    return 0;
  }

  if (p->window != 0) {
    p->window--;
    if (p->pressed & gUnknown_030060E0[1]) {
      SpStagePlayerBumperTrick();
      MPlayStop(gStageMPlayTable[gStageSongTable[42].ms].info);
      CreateSpStageTrickSoundTask(43, 42);
      return 1;
    }
    return 0;
  }

  if ((p->pressed & gUnknown_030060E0[1]) && !(p->flags & 1)) {
    if (p->pressed & 0x200) {
      p->turn = 0;
    } else {
      p->turn = -1;
    }
    SpStagePlayerTrick();
    return 1;
  }

  return 0;
}

/** SpStagePlayerSteer, 0x0802A038: sets lateral X/Y acceleration from the D-pad or damps velocity by a quarter when
 *  released. */
void SpStagePlayerSteer(struct SpStagePlayer *p) {
  if (p->held & 0xC0) {
    p->ay = gUnknown_084800C4[(p->held & 0xF0) >> 4][1];
    if (p->vy > 0 && p->ay < 0) p->vy = 0;
    if (p->vy < 0 && p->ay > 0) p->vy = 0;
  } else {
    p->ay = -(p->vy / 4);
    if (p->ay == 0) p->ay = -p->vy;
  }

  if (p->held & 0x30) {
    p->ax = gUnknown_084800C4[(p->held & 0xF0) >> 4][0];
    if (p->vx > 0 && p->ax < 0) p->vx = 0;
    if (p->vx < 0 && p->ax > 0) p->vx = 0;
  } else {
    p->ax = -(p->vx / 4);
    if (p->ax == 0) p->ax = -p->vx;
  }
}

/** SpStagePlayerAnimate, 0x0802A104: chooses the player's animation and variant from boost speed, D-pad direction, or
 *  tunnel region. */
void SpStagePlayerAnimate(struct SpStagePlayer *p) {
  struct Sprite *s = &gUnknown_030055F0.s;

  if (p->flags & 2) {
    if (p->speed <= 0xC00) {
      p->anim = gUnknown_084A6F04[p->character] + 29;
      p->variant = 0;
    } else {
      p->anim = gUnknown_084A6F04[p->character] + 29;
      p->variant = 1;
    }
  } else {
    if (p->held & 0xF0) {
      p->anim = gUnknown_08480084[(p->held & 0xF0) >> 4][0] + gUnknown_084A6F04[p->character];
      p->variant = gUnknown_08480084[(p->held & 0xF0) >> 4][1];
    } else {
      u16 area = SpStagePlayerArea(p);
      p->anim = gUnknown_0848005C[area][0] + gUnknown_084A6F04[p->character];
      p->variant = gUnknown_0848005C[area][1];
    }
  }

  if (s->graphics.anim != p->anim || s->variant != p->variant) {
    s->graphics.anim = p->anim;
    s->variant = p->variant;
    s->prevVariant = 0xFF;
  }
}

/** SpStagePlayerMove, 0x0802A218: integrates player velocity, dash-pad or boost scaling, forward depth, and clamps
 *  position to the tunnel boundaries. */
void SpStagePlayerMove(struct SpStagePlayer *p) {
  s32 x0 = p->x;
  s32 y0 = p->y;

  p->vx += p->ax;
  p->vy += p->ay;
  p->speed += p->accel;

  switch (p->state) {
    case 0:
    case 2:
    case 3:
    case 4:
    case 5:
      if (p->vx > 0x400) p->vx = 0x400;
      else if (p->vx < -0x400) p->vx = -0x400;

      if (p->vy > 0x400) p->vy = 0x400;
      else if (p->vy < -0x400) p->vy = -0x400;

      if (p->speed > 0xC00) p->speed = 0xC00;
      else if (p->speed <= 0x7FF) p->speed = 0x800;

      if (p->speed == 0x800) p->flags &= ~2;
      else p->flags |= 2;

      if (p->flags & 2) {
        s32 lim = p->y >> 5;
#ifdef MATCHING
        asm("" : "+l"(lim) : : "r0", "r1");
#endif
        if (lim >= 0) {
          if (lim < p->vy) p->vy = lim;
        } else {
          if (lim > p->vy) p->vy = lim;
        }
      }

      if (p->flags & 2) {
        p->x += (p->vx * 8) / (p->speed >> 8);
        p->y += (p->vy * 8) / (p->speed >> 8);
        p->x -= p->x >> 5;
        p->y -= p->y >> 5;
      } else {
        p->x += p->vx;
        p->y += p->vy;
      }

      if (!(p->flags & 1)) {
        p->depth += p->speed;
      }
      break;

    case 1:
      switch (p->padKind) {
        case 4:
          p->vx += p->ax;
          p->vy += p->ay;
          if (p->vx > 0x400) p->vx = 0x400;
          else if (p->vx < -0x400) p->vx = -0x400;
          if (p->vy > 0x400) p->vy = 0x400;
          else if (p->vy < -0x400) p->vy = -0x400;
          p->vx = (p->vx * (p->speed >> 8)) / 8;
          p->vy = (p->vy * (p->speed >> 8)) / 8;
          p->x += p->vx;
          p->y += p->vy;
          break;
        case 5:
          p->vx += p->ax;
          p->vy += p->ay;
          if (p->vx > 0x400) p->vx = 0x400;
          else if (p->vx < -0x400) p->vx = -0x400;
          if (p->vy > 0x400) p->vy = 0x400;
          else if (p->vy < -0x400) p->vy = -0x400;
          p->vx = (p->vx * 8) / (p->speed >> 8);
          p->vy = (p->vy * 8) / (p->speed >> 8);
          p->x += p->vx;
          p->y += p->vy;
          break;
        default:
#ifdef MATCHING
          asm("" : "+l"(y0));
          asm("" : "+l"(y0));
          asm("" : "+l"(y0));
#endif
          p->x = x0 + p->vx;
          p->y = y0 + p->vy;
          break;
      }

      if (!(p->flags & 1)) {
        p->depth += p->speed;
      }
      break;
  }

  if (p->x < -0x8600) p->x = -0x8600;
  if (p->x > 0x8600) p->x = 0x8600;
  if (p->y < -0x5E00) p->y = -0x5E00;
  if (p->y > 0x5E00) p->y = 0x5E00;
}

/** SpStagePlayerPlace, 0x0802A494: projects the player's tunnel position and bobbing lift to screen coordinates and
 *  affine transform scale. */
void SpStagePlayerPlace(struct SpStagePlayer *p) {
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;
  s32 lift = p->lift;
  s32 f = lift + 0x240;
  s16 x = (s16)((p->x * f / 576) >> 8);
  s16 y = (s16)((p->y * f / 576) >> 8);

  p->screenX = x + 120;
  p->screenX += gUnknown_03005780.x;
  p->screenY = 80 - y;
  p->screenY -= gUnknown_03005780.y;
  s->x = p->screenX;
  s->y = p->screenY;
  tf->x = p->screenX;
  tf->y = p->screenY;
  tf->rotation = 0;
  tf->scaleX = lift + 0x100;
  tf->scaleY = lift + 0x100;
  s->frameFlags = 0x2020;
}

/** Task_SpStagePlayerFly, 0x0802A530: main special stage player flight loop, handling glide transitions, hits, tricks,
 *  bobbing, boost acceleration, steering, animation, movement, and sprite rendering. */
void Task_SpStagePlayerFly(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;

  p->held = gInput;
  p->pressed = gPressedKeys;

  if (p->end & 0xC0) {
    p->timer = 120;
    p->vx = -p->x / 120;
    p->vy = -p->y / 120;
    p->ax = 0;
    p->ay = 0;
    gCurTask->main = CODE(Task_SpStagePlayerGlide);
    Task_SpStagePlayerGlide();
    return;
  }

  if (SpStagePlayerCheckHits(p)) return;
  if (SpStagePlayerCheckTrick(p)) return;

  p->phase = (p->phase + 16) & 0x3FF;
  p->lift = gSineTable[p->phase] >> 10;

  if ((p->held & gUnknown_030060E0[0]) && !(p->flags & 1)) {
    p->accel = 0x100;
  } else if (p->flags & 2) {
    p->accel = -0x100;
  } else {
    p->accel = 0;
  }

  SpStagePlayerSteer(p);
  SpStagePlayerAnimate(p);
  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
  DisplaySprite(s);
}

/** SpStagePlayerDash, 0x0802A658: a dash pad throws the player its own way, a third faster out of a boost: the forward
 *  and the backward pads straight along the tunnel, the rest half as fast again across it, slowing three times as
 *  hard. */
void SpStagePlayerDash(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;
  u16 i = p->padKind - 4;
  s32 accel;
  unsigned long long product;

  p->anim = gUnknown_08480114[i][0] + gUnknown_084A6F04[p->character];
  p->variant = gUnknown_08480114[i][1];
  s->graphics.anim = p->anim;
  s->variant = p->variant;
  s->prevVariant = -1;

  if (p->flags & 2) {
    p->vx = gUnknown_0848012C[i][0] * 4 / 3;
    p->vy = gUnknown_0848012C[i][1] * 4 / 3;
    p->speed = gUnknown_0848012C[i][2] * 4 / 3;
  } else {
    p->vx = gUnknown_0848012C[i][0];
    p->vy = gUnknown_0848012C[i][1];
    p->speed = gUnknown_0848012C[i][2];
  }

  switch (i) {
    default:
      p->ax = -(gUnknown_0848012C[i][0] >> 7);
      p->ay = -(gUnknown_0848012C[i][1] >> 7);
      p->accel = -0x20;
      p->vx = TIMES_1_5(product, p->vx);
      p->vy = TIMES_1_5(product, p->vy);
      p->speed = TIMES_1_5(product, p->speed);
      p->ax = TIMES_3(product, p->ax);
      p->ay = TIMES_3(product, p->ay);
      accel = -0x20 * 3;
      p->accel = accel;
      break;
    case 0:
      p->ax = 0;
      p->ay = 0;
      p->accel = 0x40;
      break;
    case 1:
      p->ax = 0;
      p->ay = 0;
      p->accel = -0x40;
      break;
  }

  if (!gUnknown_03005730) m4aSongNumStart(148);
  p->flags &= ~6;

  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
  DisplaySprite(s);

  gCurTask->main = CODE(Task_SpStagePlayerDash);
}

/** Task_SpStagePlayerDash, 0x0802A860: the player thrown by a dash pad, steered only by the forward and the backward
 *  ones, until back at normal speed, when the flight task takes over. */
void Task_SpStagePlayerDash(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;
  u8 done = FALSE;

  p->held = gInput;
  p->pressed = gPressedKeys;

  if (p->window != 0) p->window--;

  switch (p->padKind) {
    case 4:
      if (p->speed > 0) SpStagePlayerSteer(p);
      break;
    case 5:
      SpStagePlayerSteer(p);
      break;
  }

  if (SpStagePlayerCheckHits(p)) return;

  if (p->padKind == 4) {
    if (p->speed >= 0x800) done = TRUE;
  } else {
    if (p->speed <= 0x800) done = TRUE;
  }

  if (done) {
    gCurTask->main = CODE(Task_SpStagePlayerFly);
    p->state = 0;
    p->speed = 0x800;
    p->accel = 0;
    p->cooldown = 0;
  }

  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
  DisplaySprite(s);
}

/** SpStagePlayerHit, 0x0802A958: drops up to ten rings, puts the player in the hurt pose at a standstill, and starts
 *  the hurt task. */
void SpStagePlayerHit(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;

  if (gUnknown_03005078 != 0) {
    SpStageScatterRings();
    if (!gUnknown_03005730) m4aSongNumStart(118);
  }

  p->anim = gUnknown_084A6F04[p->character] + 32;
  p->variant = 0;
  s->graphics.anim = p->anim;
  s->variant = p->variant;
  s->prevVariant = -1;

  p->vx = 0;
  p->vy = 0;
  p->speed = 0x800;
  p->ax = 0;
  p->ay = 0;
  p->accel = 0;
  p->flags &= ~1;
  p->blink = 60;

  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
  DisplaySprite(s);

  gCurTask->main = CODE(Task_SpStagePlayerHurt);
}

/** Task_SpStagePlayerHurt, 0x0802AA18: the player blinking after a hit, steered again from its second half, until the
 *  flight task takes over. */
void Task_SpStagePlayerHurt(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;

  p->held = gInput;
  p->pressed = gPressedKeys;

  if (p->window != 0) p->window--;

  if (--p->blink == 0) {
    gCurTask->main = CODE(Task_SpStagePlayerFly);
    p->state = 0;
    p->cooldown = 0;
  }

  if (p->blink <= 30) SpStagePlayerSteer(p);

  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);

  if (!(p->blink & 2)) DisplaySprite(s);
}

/** SpStageScatterRings, 0x0802AAC0: takes up to ten rings from the count and makes a lost ring for each at the
 *  player's place. */
void SpStageScatterRings(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  u16 n;
  u16 count;

  if (gUnknown_03005078 > 9) {
    n = 10;
    gUnknown_03005078 -= 10;
  } else {
    n = gUnknown_03005078;
    gUnknown_03005078 = 0;
  }

  count = n;
  while (n != 0) {
    struct Task *t = TaskCreate(CODE(Task_SpStageLostRingInit), sizeof(struct SpStageObject), 0x1500, 0, NULL);
    struct SpStageObject *obj = TASK_DATA(t);

    obj->index = n - 1;
    obj->count = count;
    obj->x = p->x;
    obj->y = p->y;
    obj->z = p->depth;
    obj->vx = 0;
    obj->vy = 0;
    obj->vz = 0;
    obj->ax = 0;
    obj->ay = 0;
    obj->az = 0;
    obj->kind = 0;
    obj->layoutId = 0xFFFF;
    n--;
  }
}

/** SpStagePlayerTrick, 0x0802AB70: the player's trick, on the trick's button: it stops across the tunnel and turns for 45
 *  frames. */
void SpStagePlayerTrick(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;

  p->anim = gUnknown_084A6F04[p->character] + 30;
  p->variant = 0;
  s->graphics.anim = p->anim;
  s->variant = p->variant;
  s->prevVariant = 0xFF;

  p->vx = 0;
  p->vy = 0;
  p->ax = 0;
  p->ay = 0;
  p->accel = 0;
  p->state = 3;
  p->flags |= 0x10;
  p->trickTime = 45;

  if (gUnknown_03005730 == 0) m4aSongNumStart(149);

  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
  DisplaySprite(s);

  gCurTask->main = CODE(Task_SpStagePlayerTrick);
}

/** Task_SpStagePlayerTrick, 0x0802AC20: the player turning in its trick, until its frames are up or something hits it. */
void Task_SpStagePlayerTrick(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;

  if (p->window != 0) p->window--;
  if (SpStagePlayerCheckHits(p)) return;

  if (p->flags & 2) {
    p->accel = -0x80;
  } else {
    p->accel = 0;
  }

  if (--p->trickTime == 0) {
    gCurTask->main = CODE(Task_SpStagePlayerFly);
    p->flags &= ~0x10;
    p->state = 0;
    p->cooldown = 12;
  }

  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
  DisplaySprite(s);
}

/** SpStagePlayerBumperTrick, 0x0802ACC0: the trick for the same button just after a spring's ring, which lasts as long as its
 *  animation. */
void SpStagePlayerBumperTrick(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;

  p->anim = gUnknown_084A6F04[p->character] + 31;
  p->variant = 0;
  s->graphics.anim = p->anim;
  s->variant = p->variant;
  s->prevVariant = 0xFF;

  p->vx = 0;
  p->vy = 0;
  p->ax = 0;
  p->ay = 0;
  p->accel = 0;
  p->state = 4;
  p->flags |= 0x20;

  if (gUnknown_03005730 == 0) m4aSongNumStart(149);

  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
  DisplaySprite(s);

  gCurTask->main = CODE(Task_SpStagePlayerBumperTrick);
}

/** Task_SpStagePlayerBumperTrick, 0x0802AD6C: the player in that trick, until its animation ends or something hits it. */
void Task_SpStagePlayerBumperTrick(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;

  if (p->window != 0) p->window--;
  if (SpStagePlayerCheckHits(p)) return;

  if (p->flags & 2) {
    p->accel = -0x80;
  } else {
    p->accel = 0;
  }

  if (s->frameFlags & 0x4000) {
    gCurTask->main = CODE(Task_SpStagePlayerFly);
    p->flags &= ~0x20;
    p->state = 0;
    p->cooldown = 12;
  }

  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
  DisplaySprite(s);
}

void Task_SpStagePlayerCheer(void);
void Task_SpStagePlayerWin(void);

/** Task_SpStagePlayerGlide, 0x0802AE10: glides the player through a checkpoint or stage finish and branches on whether
 *  the ring quota was reached. */
void Task_SpStagePlayerGlide(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;

  p->held = 0;
  p->pressed = 0;

  p->phase = (p->phase + 16) & 0x3FF;
  p->lift = gSineTable[p->phase] >> 10;

  if (p->flags & 2) {
    p->accel = -0x100;
  } else {
    p->accel = 0;
  }

  SpStagePlayerAnimate(p);
  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
  DisplaySprite(s);

  if (--p->timer == 0) {
    if (p->end == 64) {
      if (gUnknown_03005028 <= gUnknown_03005078) {
        p->timer = 330;
        p->anim = gUnknown_084A6F04[p->character] + 33;
        p->variant = 0;
        gCurTask->main = CODE(Task_SpStagePlayerCheer);
        CreateSpStageMessage(0);
      } else {
        p->timer = 0;
        p->anim = gUnknown_084A6F04[p->character] + 34;
        p->variant = 0;
        gCurTask->main = CODE(Task_SpStagePlayerFall);
        SpStageCreateFallEffect();
        CreateSpStageMessage(1);
      }
    } else {
      if (gUnknown_03005070 <= gUnknown_03005078) {
        p->anim = gUnknown_084A6F04[p->character] + 33;
        p->variant = 0;
        gCurTask->main = CODE(Task_SpStagePlayerWin);
        m4aSongNumStart(44);
        CreateSpStageMessage(0);
      } else {
        p->timer = 0;
        p->anim = gUnknown_084A6F04[p->character] + 34;
        p->variant = 0;
        gCurTask->main = CODE(Task_SpStagePlayerFall);
        SpStageCreateFallEffect();
        CreateSpStageMessage(1);
      }
    }

    s->graphics.anim = p->anim;
    s->variant = p->variant;
    s->prevVariant = -1;
  }
}

/** Task_SpStagePlayerFall, 0x0802AFD8: drops the player downward out of the tunnel after failing a ring quota. */
void Task_SpStagePlayerFall(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;

  if (p->timer > -120) {
    p->timer--;
    p->lift = p->timer;
    p->held = 0;
    p->pressed = 0;

    if (p->flags & 2) {
      p->accel = -0x100;
    } else {
      p->accel = 0;
    }

    SpStagePlayerSteer(p);
    SpStagePlayerMove(p);
    SpStagePlayerPlace(p);
    UpdateSpriteAnimation(s);
    SpStageTransformSprite(s, tf);
    DisplaySprite(s);
  }
}

/** Task_SpStagePlayerCheer, 0x0802B04C: the player cheers at a checkpoint with enough rings: at 180 frames left the next
 *  quota and its card come in, and once the last animation ends it flies on. */
void Task_SpStagePlayerCheer(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;
  u32 fast;
  u8 *flags;
  s32 zero;

  p->held = 0;
  p->pressed = 0;
  p->phase = (p->phase + 16) & 0x3FF;
  p->lift = gSineTable[p->phase] >> 10;

  fast = p->flags & 2;
  flags = &p->flags;
#ifdef MATCHING
  asm("" : : "r"(flags), "r"(flags), "r"(flags));
#endif
  if (fast) {
    p->accel = -0x100;
  } else {
    p->accel = 0;
  }

  SpStagePlayerSteer(p);
  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
  DisplaySprite(s);

  if (p->timer == 180) {
    gUnknown_03005154 = gUnknown_03005070;
    TasksDestroyInPriorityRange(0x1180, 0x1181);
    CreateSpecialStageTitleCard(0);
  }

  if (p->timer != 0) {
    if (--p->timer == 0) {
      p->variant = 1;
      s->variant = 1;
      s->prevVariant = 0xFF;
    }
  }

  if (s->frameFlags & 0x4000) {
    gCurTask->main = CODE(Task_SpStagePlayerFly);
    zero = 0;
    *flags = zero;
    p->end = zero;
    p->cooldown = 12;
  }
}

/** Task_SpStagePlayerWin, 0x0802B15C: the player cheers at the stage's end, with enough rings for its Emerald. */
void Task_SpStagePlayerWin(void) {
  struct SpStagePlayer *p = &gUnknown_03005690;
  struct Sprite *s = &gUnknown_030055F0.s;
  struct SpSpriteTransform *tf = &gUnknown_030055F0.tf;

  p->held = 0;
  p->pressed = 0;
  p->phase = (p->phase + 16) & 0x3FF;
  p->lift = gSineTable[p->phase] >> 10;

  if (p->flags & 2) {
    p->accel = -0x100;
  } else {
    p->accel = 0;
  }

  SpStagePlayerSteer(p);
  SpStagePlayerMove(p);
  SpStagePlayerPlace(p);
  UpdateSpriteAnimation(s);
  SpStageTransformSprite(s, tf);
  DisplaySprite(s);
}

/** SpStagePlayerArea, 0x0802D2C4: returns which of the nine 3x3 tunnel regions (1..9) the player is in. */
u16 SpStagePlayerArea(struct SpStagePlayer *p) {
  u16 i;

  if (p->x < -0x2800) {
    i = 1;
  } else if (p->x <= 0x2800) {
    i = 2;
  } else {
    i = 3;
  }

  if (p->y <= 0x1DFF) {
    if (p->y > -0x1E00) {
      i += 3;
    } else {
      i += 6;
    }
  }

  return i;
}
