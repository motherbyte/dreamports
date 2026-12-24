// Eggman's car once a boss is beaten: it rises with Eggman in it, turns round and flies off to the right.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"

// Eggman's car and Eggman: their sprites, and where in video memory a boss keeps their tiles
#define ANIM_EGGMOBILE 693
#define ANIM_EGGMAN 694
#define VRAM_EGGMOBILE ((void *)0x06012580)
#define VRAM_EGGMAN ((void *)0x06012E40)
// Eggman's look as he rises, and as he flies off; on The Moon he looks back if he's far enough along
#define EGGMAN_RISING 4
#define EGGMOBILE_TURNING 1
#define EGGMAN_TURNING 9
#define EGGMAN_LOOKING_BACK 8
#define LEVEL_THE_MOON 12
#define THE_MOON_LOOK_BACK_X 0x800
// the frames the car waits before it rises, how fast it rises, in 256ths of a pixel a frame, and how far it goes up
#define EGGMOBILE_WAIT 45
#define EGGMOBILE_RISE 0x100
#define EGGMOBILE_RISE_TOP (-80 * 0x100)
// how fast it flies off, in pixels a frame
#define EGGMOBILE_LEAVE_SPEED 4
// how far right of the screen's left edge the car goes before it's gone: the original says it as a decimal number
#define EGGMOBILE_GONE_X 360.0
// what UpdateSpriteAnimation says when an animation has ended
#define ANIM_ENDED 0
// a sprite flipped left to right
#define SPRITE_FLAG_X_FLIP 0x400

/** The car's task: its sprite and Eggman's, where it is in the stage, how far it has moved from there, and the
 *  frames it has waited. */
struct PostBossEggMobile {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct Sprite s2;
  /* 0x60 */ s16 worldX;
  /* 0x62 */ s16 worldY;
  /* 0x64 */ s16 offsetX;
  /* 0x66 */ s16 offsetY;
  /* 0x68 */ u16 waited;
};

void Task_EggMobileAscent(void);
void Task_EggMobileTurnAround(void);
void Task_EggMobileEscape(void);

/** CreatePostBossEggMobile, 0x08015C10: the car with Eggman in it where the boss was beaten, its task and both
 *  sprites. */
void CreatePostBossEggMobile(s16 worldX, s16 worldY) {
  struct Task *t;
  struct PostBossEggMobile *eggMobile;
  struct Sprite *s;

  t = TaskCreate(CODE(Task_EggMobileAscent), sizeof(struct PostBossEggMobile), 0x2000, 0, NULL);
  eggMobile = TASK_DATA(t);

  eggMobile->worldX = worldX;
  eggMobile->worldY = worldY;
  eggMobile->offsetX = 0;
  eggMobile->offsetY = 0;
  eggMobile->waited = 0;

  s = &eggMobile->s;
  s->x = worldX;
  s->y = worldY;
  s->graphics.dest = VRAM_EGGMOBILE;
  s->oamFlags = SPRITE_OAM_ORDER(21);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_EGGMOBILE;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  s = &eggMobile->s2;
  s->x = worldX;
  s->y = worldY;
  s->graphics.dest = VRAM_EGGMAN;
  s->oamFlags = SPRITE_OAM_ORDER(19);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_EGGMAN;
  s->variant = EGGMAN_RISING;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_EggMobileAscent, 0x08015D3C: a frame of the car waiting, then rising 80 pixels, a pixel a frame; at the top
 *  it starts to turn, and from then on its height is kept in pixels, not 256ths. */
void Task_EggMobileAscent(void) {
  struct PostBossEggMobile *eggMobile = TASK_DATA(gCurTask);
  struct Sprite *s;
  struct Sprite *s2;

  s = &eggMobile->s;
  s2 = &eggMobile->s2;
  eggMobile->s.x = eggMobile->worldX - gStageCamera.x;
  eggMobile->s.y = (eggMobile->worldY + (eggMobile->offsetY >> 8)) - gStageCamera.y;
  s2->x = eggMobile->s.x;
  s2->y = eggMobile->s.y;

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  if (eggMobile->waited > EGGMOBILE_WAIT) {
    eggMobile->offsetY -= EGGMOBILE_RISE;

    if (eggMobile->offsetY <= EGGMOBILE_RISE_TOP) {
      gCurTask->main = CODE(Task_EggMobileTurnAround);

      eggMobile->s.graphics.anim = ANIM_EGGMOBILE;
      eggMobile->s.variant = EGGMOBILE_TURNING;

      s2->graphics.anim = ANIM_EGGMAN;
      eggMobile->s2.variant = EGGMAN_TURNING;

      eggMobile->offsetY = eggMobile->offsetY >> 8;
    }
  } else {
    ++eggMobile->waited;
  }
}

/** Task_EggMobileTurnAround, 0x08015E20: a frame of the car turning round; once its animation ends it faces right
 *  and flies off, with Eggman looking back on The Moon if the car is far enough along. */
void Task_EggMobileTurnAround(void) {
  struct PostBossEggMobile *eggMobile = TASK_DATA(gCurTask);
  struct Sprite *s;
  struct Sprite *s2;
  s32 ended;

  s = &eggMobile->s;
  s2 = &eggMobile->s2;
  eggMobile->s.x = eggMobile->worldX - gStageCamera.x;
  eggMobile->s.y = (eggMobile->worldY + eggMobile->offsetY) - gStageCamera.y;
  s2->x = eggMobile->s.x;
  s2->y = eggMobile->s.y;

  ended = UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);

  if (ended == ANIM_ENDED) {
    gCurTask->main = CODE(Task_EggMobileEscape);
    s->graphics.anim = ANIM_EGGMOBILE;
    s->variant = 0;
    s->frameFlags |= SPRITE_FLAG_X_FLIP;
    s2->frameFlags |= SPRITE_FLAG_X_FLIP;
    s2->graphics.anim = ANIM_EGGMAN;
    s2->variant = 0;

    if ((gCurrentLevel == LEVEL_THE_MOON) && (eggMobile->worldX >= THE_MOON_LOOK_BACK_X)) {
      s2->variant = EGGMAN_LOOKING_BACK;
    }
  }
}

/** Task_EggMobileEscape, 0x08015F14: a frame of the car flying off to the right, 4 pixels a frame, until it's past
 *  360 pixels from the screen's left edge. */
void Task_EggMobileEscape(void) {
  struct PostBossEggMobile *eggMobile = TASK_DATA(gCurTask);
  struct Sprite *s = &eggMobile->s;
  struct Sprite *s2 = &eggMobile->s2;

  eggMobile->offsetX += EGGMOBILE_LEAVE_SPEED;
  eggMobile->s.x = (eggMobile->worldX + eggMobile->offsetX) - gStageCamera.x;
  eggMobile->s.y = (eggMobile->worldY + eggMobile->offsetY) - gStageCamera.y;
  s2->x = eggMobile->s.x;
  s2->y = eggMobile->s.y;

  if (s->x > EGGMOBILE_GONE_X) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s2);
}
