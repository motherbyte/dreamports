// What a beaten enemy leaves: its dust cloud, the animal it held, its score and the points shown, and its tiles given
// back, in C.
#include "stage_init.h"
#include "stage_objects.h"
#include "malloc.h"
#include "task.h"
#include "time.h"
#include "extra_hooks.h"

int Div(int num, int denom);

// the sprites' tiles in video memory, and how many bytes one takes
#define OBJ_VRAM 0x06010000
#define TILE_SIZE 32
// where the dust cloud's tiles always are
#define DUST_CLOUD_TILES ((void *)0x06011000)

#define ANIM_DUST_CLOUD 407
#define ANIM_DEFEAT_SCORE 709
#define SE_ENEMY_DEFEATED 138
// the score that gives a life each time it's passed
#define SCORE_PER_LIFE 50000
// the most a run of enemies beaten without landing counts
#define MAX_DEFEAT_CHAIN 4
// how many animals a zone has, freed in turn
#define ANIMALS_PER_ZONE 3
// how long a score rises, a pixel a frame, and then how long it stays
#define DEFEAT_SCORE_RISE 60
#define DEFEAT_SCORE_HOLD 30
// a freed animal's fall, the jump it makes from the ground, and how fast a hopping one goes back once it has landed
#define ANIMAL_GRAVITY 0x30
#define ANIMAL_JUMP_SPEED 0x400
#define ANIMAL_HOP_SPEED 0x200
// a flying animal's way: how much it turns a frame, the highest it swings to, level, and what its speed is divided by
#define ANIMAL_FLY_TURN 6
#define ANIMAL_FLY_HIGHEST 640
#define ANIMAL_FLY_LEVEL 512
#define ANIMAL_FLY_SLOWER 20
// how far off the screen a freed animal goes before it's gone
#define IS_ANIMAL_OUT_OF_CAM_RANGE(x, y) ((x) < -32 || (x) > 240 + 32 || (y) + 32 < 0 || (y) > 160 + 32)

/** An enemy's task, as far as every enemy's is the same: its entity, then its sprite. */
struct EntityShared {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
};

/** The points a beaten enemy shows: their sprite and how long they've been up, or how far they've risen. */
struct DefeatScore {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s16 timer;
};

// what the table of animals says of each: where its tiles are, in tiles, its animation and variant, and how it leaves
enum { ANIMAL_TILES, ANIMAL_ANIM, ANIMAL_VARIANT, ANIMAL_KIND, ANIMAL_VALUES };

/** A freed animal to make: its tiles, animation and variant, and where it is in the stage. */
struct AnimalInit {
  /* 0x00 */ s32 tiles;
  /* 0x04 */ s32 anim;
  /* 0x08 */ s32 variant;
  /* 0x0C */ s32 x;
  /* 0x10 */ s32 y;
};

/** An animal that hops away: its sprite, where it is in 1/256 pixels, how fast it goes, whether it has landed yet,
 *  and how many frames it flies before it looks for the ground. */
struct AnimalHopping {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 qX;
  /* 0x34 */ s32 qY;
  /* 0x38 */ s16 speedX;
  /* 0x3A */ s16 speedY;
  /* 0x3C */ s8 landed;
  /* 0x3D */ u8 airTime;
};

/** An animal that flies away: its sprite, where it is in 1/256 pixels, the way it goes, of the sine table's 1024, and
 *  whether that is swinging up. */
struct AnimalFlying {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 qX;
  /* 0x34 */ s32 qY;
  /* 0x38 */ s16 heading;
  /* 0x3A */ s8 rising;
};

/** An animal that jumps on the spot first: its sprite, where it is in 1/256 pixels, how fast it goes, and how many
 *  frames it flies before it looks for the ground. */
struct AnimalJumping {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 qX;
  /* 0x34 */ s32 qY;
  /* 0x38 */ s16 speedX;
  /* 0x3A */ s16 speedY;
  /* 0x3C */ u8 airTime;
};

extern const s32 gUnknown_08681154[][ANIMALS_PER_ZONE][ANIMAL_VALUES];   // each zone's animals
extern const u16 gUnknown_080B82BC[];                                   // the points of each enemy in a run

extern const s16 gSineTable[];
s32 Div(s32 num, s32 denom);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
void Task_DustCloud(void);
void Task_DefeatScore(void);
void Task_CreateEnemyDefeatScore_Hold(void);
void TaskDestructor_DefeatScore(struct Task *t);
void Task_AnimalHopping(void);
void Task_AnimalFlying(void);
void Task_AnimalJumping(void);
void CreateDefeatScore(s16 x, s16 y);
void CreateAnimalHopping(struct AnimalInit *init);
void CreateAnimalFlying(struct AnimalInit *init);
void CreateAnimalJumping(struct AnimalInit *init);

/** CreateEnemyDefeatScoreAndManageLives, 0x080095CC: a beaten enemy's score, more for each in a run, a life when the
 *  score passes 50,000 in the story, and the points shown where it was. */
void CreateEnemyDefeatScoreAndManageLives(s16 x, s16 y) {
  u32 before;

  m4aSongNumStart(SE_ENEMY_DEFEATED);

  before = gUnknown_03005030;
  gUnknown_03005030 = before + gUnknown_080B82BC[(s8)gStagePlayer.unk58];
  if (Div(gUnknown_03005030, SCORE_PER_LIFE) != Div(before, SCORE_PER_LIFE) && gGameMode == 0) {
#ifndef MATCHING
    // with the bugs fixed the lives stop at 255, where the cartridge's go round to 0 (defeat.js)
    if (sa_fixes_on()) {
      gUnknown_03005024 = sa_fixes_life_more(gUnknown_03005024);
    } else
#endif
    gUnknown_03005024++;
    gUnknown_03005040[3] = 16;
  }

  CreateDefeatScore(x, y);

  if ((s8)gStagePlayer.unk58 < MAX_DEFEAT_CHAIN) {
    gStagePlayer.unk58++;
  }
}

/** TaskDestructor_EntityShared, 0x08009670: an enemy gone, its tiles given back. */
void TaskDestructor_EntityShared(struct Task *t) {
  struct EntityShared *entity = TASK_DATA(t);
  TIME(0x08009670, 0x0800967E, 0x08006C35, IW, IW);
  VramFree(entity->s.graphics.dest);
  TIME(0x08009680, 0x08009682, BACK);
}

/** CreateDefeatScore, 0x080126DC: the points a beaten enemy shows, at a place, as many as the run has reached. */
void CreateDefeatScore(s16 x, s16 y) {
  struct Task *t = TaskCreate(CODE(Task_DefeatScore), sizeof(struct DefeatScore), 0x2000, 0, CODE(TaskDestructor_DefeatScore));
  struct DefeatScore *score = TASK_DATA(t);
  struct Sprite *s = &score->s;

  score->timer = 0;
  s->x = x;
  s->y = y;
  s->graphics.dest = VramMalloc(2);
  s->oamFlags = SPRITE_OAM_ORDER(0);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_DEFEAT_SCORE;
  s->variant = gStagePlayer.unk58;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_DefeatScore, 0x08012790: a frame of the points rising, a pixel a frame, drawn where they are against the
 *  camera; after a second they stay where they have risen to. */
void Task_DefeatScore(void) {
  struct DefeatScore *score = TASK_DATA(gCurTask);
  struct Sprite *s = &score->s;
  s16 x = s->x;
  s16 y = s->y;

  score->timer++;

  s->x -= gStageCamera.x;
  s->y -= gStageCamera.y + score->timer;

  if (score->timer >= DEFEAT_SCORE_RISE) {
    gCurTask->main = CODE(Task_CreateEnemyDefeatScore_Hold);

    DisplaySprite(s);
    s->x = x;
    s->y = y - score->timer;
    score->timer = 0;
  } else {
    DisplaySprite(s);
    s->x = x;
    s->y = y;
  }
}

/** Task_CreateEnemyDefeatScore_Hold, 0x080127FC: a frame of the points staying where they rose to, drawn against the
 *  camera, gone after half a second. */
void Task_CreateEnemyDefeatScore_Hold(void) {
  struct DefeatScore *score = TASK_DATA(gCurTask);
  struct Sprite *s = &score->s;
  s16 x = s->x;
  s16 y = s->y;

  s->x -= gStageCamera.x;
  s->y -= gStageCamera.y;

  score->timer++;

  if (score->timer > DEFEAT_SCORE_HOLD) {
    TaskDestroy(gCurTask);
  } else {
    s->x = x - gStageCamera.x;
    s->y = y - gStageCamera.y;
    DisplaySprite(s);
    s->x = x;
    s->y = y;
  }
}

/** TaskDestructor_DefeatScore, 0x08012860: the points gone, their tiles given back. */
void TaskDestructor_DefeatScore(struct Task *t) {
  struct DefeatScore *score = TASK_DATA(t);
  VramFree(score->s.graphics.dest);
}

/** CreateDustCloud, 0x0801FEA0: the cloud a beaten enemy leaves, at a place. */
void CreateDustCloud(s16 x, s16 y) {
  struct Task *t = TaskCreate(CODE(Task_DustCloud), sizeof(struct Sprite), 0x2000, 0, NULL);
  struct Sprite *s = TASK_DATA(t);

  s->x = x;
  s->y = y;
  s->graphics.dest = DUST_CLOUD_TILES;
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_DUST_CLOUD;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_DustCloud, 0x0801FF40: a frame of the dust cloud, drawn against the camera, gone when its animation ends.
 *  That frame it's drawn once more after its task is gone, as in the original. */
void Task_DustCloud(void) {
  struct Sprite *s = TASK_DATA(gCurTask);
  s16 x, y;

  x = s->x;
  y = s->y;

  s->x -= gStageCamera.x;
  s->y -= gStageCamera.y;

  if (UpdateSpriteAnimation(s) == 0) {
    DisplaySprite(s);
    TaskDestroy(gCurTask);
  }

  DisplaySprite(s);

  s->x = x;
  s->y = y;
}

/** CreateAnimalFlying, 0x08054460: a freed animal that flies away, half way up its swing. */
void CreateAnimalFlying(struct AnimalInit *init) {
  struct Task *t = TaskCreate(CODE(Task_AnimalFlying), sizeof(struct AnimalFlying), 0x2000, 0, NULL);
  struct AnimalFlying *animal = TASK_DATA(t);
  struct Sprite *s = &animal->s;

  animal->qX = init->x << 8;
  animal->qY = init->y << 8;
  animal->heading = 0x240;
  animal->rising = 1;

  s->x = init->x;
  s->y = init->y;
  s->graphics.dest = (void *)(OBJ_VRAM + init->tiles * TILE_SIZE);
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->graphics.size = 0;
  s->graphics.anim = init->anim;
  s->variant = init->variant;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_AnimalFlying, 0x0805450C: a frame of a flying animal: it goes the way it faces, which swings up and down between
 *  an eighth of a turn and none, and off the screen it goes. */
void Task_AnimalFlying(void) {
  struct AnimalFlying *animal = TASK_DATA(gCurTask);
  struct Sprite *s = &animal->s;
  s32 x = animal->qX;
  s32 y = animal->qY;

  if (animal->rising) {
    animal->heading += ANIMAL_FLY_TURN;
    if (animal->heading > ANIMAL_FLY_HIGHEST) {
      animal->rising = FALSE;
    }
  } else {
    animal->heading -= ANIMAL_FLY_TURN;
    if (animal->heading < ANIMAL_FLY_LEVEL) {
      animal->rising = TRUE;
    }
  }

  x += Div(gSineTable[(animal->heading & 0x3FF) + 256], ANIMAL_FLY_SLOWER);
  y += Div(gSineTable[animal->heading & 0x3FF], ANIMAL_FLY_SLOWER);

  animal->qX = x;
  animal->qY = y;

  s->x = (x >> 8) - gStageCamera.x;
  s->y = (y >> 8) - gStageCamera.y;

  if (IS_ANIMAL_OUT_OF_CAM_RANGE(s->x, s->y)) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** CreateAnimalHopping, 0x08054608: a freed animal that hops away, thrown up at four pixels a frame. */
void CreateAnimalHopping(struct AnimalInit *init) {
  struct Task *t = TaskCreate(CODE(Task_AnimalHopping), sizeof(struct AnimalHopping), 0x2000, 0, NULL);
  struct AnimalHopping *animal = TASK_DATA(t);
  struct Sprite *s = &animal->s;

  animal->qX = init->x << 8;
  animal->qY = init->y << 8;
  animal->speedX = 1;
  animal->speedY = -0x400;
  animal->landed = 0;
  animal->airTime = 42;

  s->x = init->x;
  s->y = init->y;
  s->graphics.dest = (void *)(OBJ_VRAM + init->tiles * TILE_SIZE);
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->graphics.size = 0;
  s->graphics.anim = init->anim;
  s->variant = init->variant;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_AnimalHopping, 0x080546C4: a frame of a hopping animal: it falls, and once its first frames in the air are
 *  over, it jumps again from the ground it meets, the first time turning to hop back the other way. Off the screen it
 *  goes. */
void Task_AnimalHopping(void) {
  struct AnimalHopping *animal = TASK_DATA(gCurTask);
  struct Sprite *s = &animal->s;
  s32 y;

  animal->speedY += ANIMAL_GRAVITY;
  y = animal->qY + animal->speedY;
  animal->qY = y;
  animal->qX += animal->speedX;

  if (animal->airTime > 0) {
    animal->airTime--;
  } else {
    s32 groundY = y + (EntitySensorCast(animal->qY >> 8, animal->qX >> 8, 1, 8, NULL, CODE(GetTileHeightAndRotation)) << 8);

    if (groundY <= animal->qY) {
      animal->speedY = -ANIMAL_JUMP_SPEED;
      animal->qY = groundY;
      if (animal->landed == FALSE) {
        animal->speedX = -ANIMAL_HOP_SPEED;
      }
      animal->landed = TRUE;
    }
  }

  s->x = (animal->qX >> 8) - gStageCamera.x;
  s->y = (animal->qY >> 8) - gStageCamera.y;

  if (IS_ANIMAL_OUT_OF_CAM_RANGE(s->x, s->y)) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** CreateAnimalJumping, 0x080547A8: a freed animal that jumps where it is first, thrown up at four pixels a frame. */
void CreateAnimalJumping(struct AnimalInit *init) {
  struct Task *t = TaskCreate(CODE(Task_AnimalJumping), sizeof(struct AnimalJumping), 0x2000, 0, NULL);
  struct AnimalJumping *animal = TASK_DATA(t);
  struct Sprite *s = &animal->s;

  animal->qX = init->x << 8;
  animal->qY = init->y << 8;
  animal->speedX = 0;
  animal->speedY = -0x400;
  animal->airTime = 42;

  s->x = init->x;
  s->y = init->y;
  s->graphics.dest = (void *)(OBJ_VRAM + init->tiles * TILE_SIZE);
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->graphics.size = 0;
  s->graphics.anim = init->anim;
  s->variant = init->variant;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** Task_AnimalJumping, 0x08054858: a frame of an animal that jumps where it is: it falls, and once its first frames
 *  in the air are over, it stops on the ground it meets. Off the screen it goes. */
void Task_AnimalJumping(void) {
  struct AnimalJumping *animal = TASK_DATA(gCurTask);
  struct Sprite *s = &animal->s;
  s32 y;

  animal->speedY += ANIMAL_GRAVITY;
  y = animal->qY + animal->speedY;
  animal->qY = y;
  animal->qX += animal->speedX;

  if (animal->airTime > 0) {
    animal->airTime--;
  } else {
    s32 groundY = y + (EntitySensorCast(animal->qY >> 8, animal->qX >> 8, 1, 8, NULL, CODE(GetTileHeightAndRotation)) << 8);

    if (groundY <= animal->qY) {
      animal->speedY = 0;
      animal->qY = groundY;
    }
  }

  s->x = (animal->qX >> 8) - gStageCamera.x;
  s->y = (animal->qY >> 8) - gStageCamera.y;

  if (IS_ANIMAL_OUT_OF_CAM_RANGE(s->x, s->y)) {
    TaskDestroy(gCurTask);
    return;
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

// the animal that's next in the zone the level is in, two acts to a zone
#define ZONE_ANIMAL() (gUnknown_08681154[level >> 1][(s8)gUnknown_0300501C])

/** CreateTrappedAnimal, 0x08054920: the animal a beaten enemy frees, at a place: the zone's next of three, each
 *  leaving its own way. */
void CreateTrappedAnimal(s16 x, s16 y) {
  struct AnimalInit init;
  s8 level = gCurrentLevel;
  s8 kind = ZONE_ANIMAL()[ANIMAL_KIND];

  init.tiles = ZONE_ANIMAL()[ANIMAL_TILES];
  init.anim = ZONE_ANIMAL()[ANIMAL_ANIM];
  init.variant = ZONE_ANIMAL()[ANIMAL_VARIANT];
  init.x = x;
  init.y = y;

  if ((s8)++gUnknown_0300501C >= ANIMALS_PER_ZONE) {
    gUnknown_0300501C = 0;
  }

  if (kind != 0) {
    if (kind & 1) {
      CreateAnimalHopping(&init);
    } else {
      CreateAnimalFlying(&init);
    }
  } else {
    CreateAnimalJumping(&init);
  }
}
