// Casino Paradise's big letters of SEGA and SONIC: each goes through its four poses over and over, once every 500,
// 400 or 300 frames as its entity says, later by as many frames as its entity's third number. It's solid to stand on
// in three of them, and in the last it isn't, and lets go of whoever touches it.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "sega_sonic_letters.h"

s32 Mod(s32 num, s32 denom);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void *memcpy(void *, const void *, unsigned int);

/** The frames of a letter's cycle, by its entity's second number: 500, 400 and 300. */
extern const u16 gUnknown_086C8CAC[3];

// the letters' sprite and the tiles it takes; each letter has four poses in a row in it, from its number times four,
// which its cycle shows in the order 1, 3, 0 and 2
#define ANIM_SEGA_SONIC_LETTERS 492
#define TILES_SEGA_SONIC_LETTERS 16
#define POSES 4
// the frames of the cycle's first pose, and the frames of a cycle that aren't the second or last pose's
#define FIRST_POSE_FRAMES 58
#define NOT_HELD_FRAMES 161
// a player standing on an object
#define MOVESTATE_STOOD_ON_OBJ 0x8

/** The letter's task: its entity, its sprite, which letter it is, a byte it clears, which of the three cycles it
 *  takes, the frames of its second pose and of its last, and the frames its cycle comes later by. */
struct SegaSonicLetter {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 letter;
  /* 0x3D */ u8 unk3D;
  /* 0x3E */ u8 cycle;
  /* 0x3F */ u8 held;
  /* 0x40 */ u8 delay;
};

/** CreateEntity_SegaSonicLetter, 0x0807E78C: the letter's task for its entity on the map. Its entity's first number
 *  says which letter, its second which cycle it takes, and its third how many frames later it comes. Its second
 *  pose, and its last, each take half of the frames its cycle has more than 161. */
void CreateEntity_SegaSonicLetter(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct SegaSonicLetter *letter;
  struct Sprite *s;
  u16 cycles[3];

  memcpy(cycles, gUnknown_086C8CAC, sizeof(cycles));
  t = TaskCreate(CODE(Task_SegaSonicLetter), sizeof(struct SegaSonicLetter), 0x2000, 0,
                 CODE(TaskDestructor_SegaSonicLetter));
  letter = TASK_DATA(t);
  s = &letter->s;

  letter->base.regionX = regionX;
  letter->base.regionY = regionY;
  letter->base.me = me;
  letter->base.meX = me->x;
  letter->base.id = id;

  letter->letter = me->d[0];
  letter->unk3D = 0;
  letter->cycle = me->d[1] & 3;
  letter->held = (cycles[me->d[1] & 3] - NOT_HELD_FRAMES) >> 1;
  letter->delay = me->d[2];

  // the sprite's place is where it is in the stage, until its task puts it on the screen
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);

  s->graphics.dest = VramMalloc(TILES_SEGA_SONIC_LETTERS);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SEGA_SONIC_LETTERS;
  s->variant = letter->letter * POSES;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_SegaSonicLetter, 0x0807E8E0: a frame of the letter. Where it is in its cycle, from the stage's time less its
 *  delay, says its pose: its first for 58 frames, its second, its third, all solid but for the first frame of the
 *  first and of the third, and its last, not solid, letting go of each character who touches it. Off the screen it
 *  goes. */
void Task_SegaSonicLetter(void) {
  struct SegaSonicLetter *letter;
  struct Sprite *s;
  struct MapEntity *me;
  s16 worldX, worldY;
  s32 i;
  s32 solid;
  u32 frame;
  u16 cycles[3];

  memcpy(cycles, gUnknown_086C8CAC, sizeof(cycles));

  letter = TASK_DATA(gCurTask);
  s = &letter->s;
  me = letter->base.me;

  worldX = TO_WORLD_POS(letter->base.meX, letter->base.regionX);
  worldY = TO_WORLD_POS(me->y, letter->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, letter->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  solid = FALSE;

  frame = Mod(gUnknown_03005120 - letter->delay, cycles[letter->cycle]);

  if (frame < FIRST_POSE_FRAMES) {
    // the first pose
    solid = TRUE;

    if (frame == 0) {
      solid = FALSE;

      s->prevVariant = 0xFF;
      s->variant = letter->letter * POSES + 1;
    }
  } else if (frame < letter->held + FIRST_POSE_FRAMES) {
    // the second
    solid = TRUE;

    if (frame == FIRST_POSE_FRAMES) {
      s->prevVariant = 0xFF;
      s->variant = letter->letter * POSES + 3;
    }
  } else if (frame < cycles[letter->cycle] - letter->held) {
    // the third
    solid = TRUE;

    if (frame == letter->held + FIRST_POSE_FRAMES) {
      solid = FALSE;
      s->prevVariant = 0xFF;
      s->variant = letter->letter * POSES + 0;
    }
  } else {
    // the last, which lets go of each character who touches it
    if (frame == cycles[letter->cycle] - letter->held) {
      s->prevVariant = 0xFF;
      s->variant = letter->letter * POSES + 2;
    }

    i = 0;
    do {
      u32 touched = Coll_Player_Entity_Intersection(s, worldX, worldY, &PLAYER_AT(i));
      if (touched != 0) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      }
    } while (++i < (s8)gUnknown_03005088);
  }

  i = 0;
  do {
    if (solid == TRUE) {
      sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));
    }
  } while (++i < (s8)gUnknown_03005088);

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** TaskDestructor_SegaSonicLetter, 0x0807EB28: the letter gone, its sprite's tiles given back. */
void TaskDestructor_SegaSonicLetter(struct Task *t) {
  struct SegaSonicLetter *letter = TASK_DATA(t);
  VramFree(letter->s.graphics.dest);
}
