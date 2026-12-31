// The falling boulders: a place that drops a boulder every two seconds. Each boulder rolls down the slope it lands
// on, faster the steeper it is, hurts whoever it touches, falls off the slope's end and breaks on the ground below
// into four pieces that spin and grow as they fall.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/boulder_spawner.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "boulder_spawner.h"
#include "extra_hooks.h"
#include "time_objects.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_DamagePlayer(struct StagePlayer *p);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
s32 Div(s32 num, s32 denom);
s32 Mod(s32 num, s32 denom);

extern const s16 gSineTable[];
extern u8 gOamMatrixIndex;   // the next of the console's matrices a turned sprite takes

#define COS(angle) (gSineTable[(angle) + 256])
// the frames in the stage so far, and how many characters the player's game has
#define gStageTime gUnknown_03005120
#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)
// where on the screen the pieces of a turned sprite are placed from
#define gPiecesX gUnknown_0300120C
#define gPiecesY gUnknown_030020C0

// the frames between two boulders: two seconds
#define BOULDER_SPAWN_RATE 120
// the boulder's sprite and the tiles it takes
#define ANIM_FALLING_BOULDER 457
#define TILES_FALLING_BOULDER 16
// its two kinds of piece, small and large, and the tiles each takes
#define ANIM_ROCK_PIECE_SMALL 459
#define TILES_ROCK_PIECE_SMALL 1
#define ANIM_ROCK_PIECE_LARGE 460
#define TILES_ROCK_PIECE_LARGE 4
// a hitbox that isn't there
#define HITBOX_INACTIVE -1
// a player's state: dead
#define MOVESTATE_DEAD 0x80
// the sound a boulder breaks with
#define SE_EXPLOSION 144
// how fast a boulder starts across, in 256ths of a pixel a frame
#define BOULDER_START_SPEED 0x40
// the stage's layer a boulder rolls on, and how far below it the ground is looked for
#define BOULDER_LAYER 1
#define GROUND_STEP 8
// how far over the ground a boulder has left the slope, and how far into the ground it sits while it rolls
#define BOULDER_OFF_SLOPE 5
#define BOULDER_SUNK 2
// how much faster a boulder falls each frame, in 256ths of a pixel
#define BOULDER_GRAVITY 32
// what its speed across is divided down by for its first speed down as it leaves a slope: two fifths of it
#define BOULDER_DROP_DIVISOR 5
// what the slope's steepness is divided down by for how much faster a boulder rolls each frame
#define BOULDER_SLOPE_DIVISOR 1250
// how many frames the pieces fly, how fast they start up and fall back, how fast they grow and how big they get
#define PIECES_FRAMES 60
#define PIECES_RISE -0x200
#define PIECES_FALL 40
#define PIECES_GROWTH 8
#define PIECES_BIGGEST 0x200
// how far each pair of pieces turns a frame
#define PIECES_TURN_FAST 42
#define PIECES_TURN_SLOW 14
// a piece's size before it grows, and how far above the lower pair the upper pair starts
#define PIECES_SIZE 0x100
#define PIECES_APART 16
// a sprite turned, at twice its size, by one of the console's matrices, and the bits that say which matrix
#define SPRITE_ROTATED(matrix) ((matrix) | 0x20 | 0x40)
#define SPRITE_MATRIX 0x1F
// what `from` points at copied to `to`, and `from` pointed at the copy: the original names the copy's place in the
// copy itself, which the console's compiler takes after where from; elsewhere that order has to be written out
#ifdef MATCHING
#define COPY_ON(from, to) DMA3_COPY16(from, (from = (to)), sizeof(*(from)))
#else
#define COPY_ON(from, to) { DMA3_COPY16(from, to, sizeof(*(from))) from = (to); }
#endif

/** How a piece is turned, stretched and placed. The console's compiler made every struct a whole number of words
 *  long, so each takes 12 bytes in the pieces' task. */
struct PieceTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  /* 0x0A */ u16 unused;
};

void sa2__sub_8004E14(struct Sprite *s, struct PieceTransform *transform);

/** The task of the place the boulders fall from: its entity, room as large as a boulder's task, how many times its
 *  boulders bounce before they break, and a number each boulder takes that nothing sets. */
struct BoulderSpawner {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 unk3C[0x74];
  /* 0xB0 */ u8 unkB0;
  /* 0xB1 */ u8 bounces;
  /* 0xB2 */ u8 fillerB2[0x2];
  /* 0xB4 */ u8 fillerB4[0x7];
  /* 0xBB */ u8 unkBB;
};

/** A boulder's task: its entity's place, its sprite, how fast it goes across and down and how far it has gone from
 *  where it started, in 256ths of a pixel, whether it's falling, the bounces it has left, and where it started. */
struct Boulder {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 filler3C[0x60];
  /* 0x9C */ s32 qUnk9C;
  /* 0xA0 */ s32 qSpeedX;
  /* 0xA4 */ s32 qSpeedY;
  /* 0xA8 */ s32 qOffsetX;
  /* 0xAC */ s32 qOffsetY;
  /* 0xB0 */ u8 falling;
  /* 0xB1 */ u8 bounces;
  /* 0xB2 */ s16 startX;
  /* 0xB4 */ s16 startY;
  /* 0xB6 */ u8 fillerB6[0x6];
};

/** The task of a boulder's four pieces: two small and two large, how each is turned, stretched and placed, the frames
 *  they have flown, and how fast they go up, in 256ths of a pixel. */
struct BoulderDebris {
  /* 0x00 */ struct Sprite sprites[4];
  /* 0xC0 */ struct PieceTransform transforms[4];
  /* 0xF0 */ u16 frames;
  /* 0xF2 */ s16 qSpeedY;
};

/** Task_BoulderSpawnerMain, 0x0808FB78: every two seconds of the stage's time, a new boulder where the place is,
 *  starting slowly across, with the place's bounces. The place goes once it's too far from the camera. */
void Task_BoulderSpawnerMain(void) {
  s16 worldX, worldY;
  struct BoulderSpawner *spawner;
  struct MapEntity *me;

  spawner = TASK_DATA(gCurTask);
  me = spawner->base.me;

  worldX = TO_WORLD_POS(spawner->base.meX, spawner->base.regionX);
  worldY = TO_WORLD_POS(me->y, spawner->base.regionY);

  TIME(0x0808FB78, 0x0808FBC8, 0x080997E9u, IW, IW, IW, IW, IW, EW, IW, IW);
  TIME_MOD(gStageTime, BOULDER_SPAWN_RATE);
#ifndef MATCHING
  TIME(0x0808FBCA, 0x0808FBCE, Mod(gStageTime, BOULDER_SPAWN_RATE) == 0 ? 0x0808FBD1u : 0x0808FC97u);
  if (Mod(gStageTime, BOULDER_SPAWN_RATE) == 0) TIME(0x0808FBD0, 0x0808FBE0, 0x08001589u);
#endif
  if (Mod(gStageTime, BOULDER_SPAWN_RATE) == 0) {
    struct Task *t = TaskCreate(CODE(Task_BoulderMain), sizeof(struct Boulder), 0x2000, 0, CODE(TaskDestructor_Boulder));
    struct Boulder *boulder = TASK_DATA(t);
    struct Sprite *s = &boulder->s;

    boulder->base.regionX = spawner->base.regionX;
    boulder->base.regionY = spawner->base.regionY;
    boulder->base.meX = spawner->base.meX;
    boulder->base.id = spawner->unkBB;
    boulder->qUnk9C = 0;
    boulder->qSpeedX = BOULDER_START_SPEED;
    boulder->qSpeedY = 0;
    boulder->qOffsetX = 0;
    boulder->qOffsetY = 0;
    boulder->falling = 0;
    boulder->bounces = spawner->bounces;

    boulder->startX = s->x = worldX;
    boulder->startY = s->y = worldY;

    TIME(0x0808FBE2, 0x0808FC50, 0x08006B55u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW,
         IW, IW);
    s->graphics.dest = VramMalloc(TILES_FALLING_BOULDER);
    s->oamFlags = SPRITE_OAM_ORDER(18);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_FALLING_BOULDER;
    s->variant = 0;
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = HITBOX_INACTIVE;
    s->frameFlags = SPRITE_PRIORITY(2);

    TIME(0x0808FC52, 0x0808FC94, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    UpdateSpriteAnimation(s);
  }

#ifndef MATCHING
  TIME(0x0808FC96, 0x0808FCAA, worldX > gStageCamera.x + 368 ? 0x0808FCD1u : 0x0808FCADu, IW);
  if (worldX <= gStageCamera.x + 368) {
    TIME(0x0808FCAC, 0x0808FCB2, worldX < gStageCamera.x - 128 ? 0x0808FCD1u : 0x0808FCB5u);
    if (worldX >= gStageCamera.x - 128) {
      TIME(0x0808FCB4, 0x0808FCC6, worldY > gStageCamera.y + 288 ? 0x0808FCD1u : 0x0808FCC9u, IW);
      if (worldY <= gStageCamera.y + 288) {
        TIME(0x0808FCC8, 0x0808FCCE, worldY >= gStageCamera.y - 128 ? 0x0808FCDFu : 0x0808FCD1u);
      }
    }
  }
#endif
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spawner->base.meX);
    TIME(0x0808FCD0, 0x0808FCDC, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0808FCDE, 0x0808FCEC, BACK);
    return;
  }
  TIME(0x0808FCDE, 0x0808FCEC, BACK);
}

/** Task_BoulderMain, 0x0808FD30: a frame of a boulder. It goes once both where it started and where it is are too
 *  far off the screen. It hurts each character it touches. On a slope it rolls faster as the slope is steeper and
 *  stays on the ground; once the ground is further below it leaves the slope, falling faster each frame, and where
 *  it meets the ground again it bounces if it has bounces left, or else breaks into its pieces with a sound when it's
 *  on the screen. */
void Task_BoulderMain(void) {
  struct Boulder *boulder = TASK_DATA(gCurTask);
  struct Sprite *s = &boulder->s;
  s16 startX = boulder->startX;
  s16 startY = boulder->startY;
  s32 res;
  s32 i;
  u8 rotation[4];

  s->x = startX + (boulder->qOffsetX >> 8) - gStageCamera.x;
  s->y = startY + (boulder->qOffsetY >> 8) - gStageCamera.y;

#ifndef MATCHING
  TIME(0x0808FD30, 0x0808FD90, time_off_across(startX) ? 0x0808FDA3u : 0x0808FD93u, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       IW, IW);
  TIME_RANGE(startX, startY, 0x0808FD92, 0x0808FD98, 0, 0x0808FD9A, 0x0808FDA0, 0, 0x0808FDA3u, 0x0808FDE9u);
  if (IS_OUT_OF_CAM_RANGE(startX, startY)) {
    TIME(0x0808FDA2, 0x0808FDAE, time_off_across(s->x) ? 0x0808FDC7u : 0x0808FDB1u, IW);
    TIME_RANGE(s->x, s->y, 0x0808FDB0, 0x0808FDB8, 1, 0x0808FDBA, 0x0808FDC4, 1, 0x0808FDC7u, 0x0808FDE9u);
  }
  // with the bugs fixed it stays while the place it started at is near the screen: the cartridge looks at that place
  // in the stage as if it were a place on the screen, so it goes as soon as it is off it (boulderspawners.js)
  if (sa_fixes_on()) {
    if (IS_OUT_OF_CAM_RANGE(startX - gStageCamera.x, startY - gStageCamera.y) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
      TaskDestroy(gCurTask);
      return;
    }
  } else
#endif
  if (IS_OUT_OF_CAM_RANGE(startX, startY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    TIME(0x0808FDC6, 0x0808FDCA, 0x08001621u, IW);
    TaskDestroy(gCurTask);
    TIME(0x0808FDCC, 0x0808FDCC, 0x08090025u);
    TIME(0x08090024, 0x08090032, BACK);
    return;
  }

  i = 0;
  TIME(0x0808FDE8, 0x0808FE0A, 0x0808FE0Du);
  do {
#ifndef MATCHING
    {
      u32 next = (PLAYER_AT(i).moveState & MOVESTATE_DEAD) ? 0x0808FE77u : 0;

      TIME(0x0808FE0C, 0x0808FE0E, i == 0 ? 0x0808FE29u : 0x0808FE11u);
      if (i == 0) TIME(0x0808FE28, 0x0808FE34, next ? next : 0x0808FE37u, IW);
      else TIME(0x0808FE10, 0x0808FE1A, next ? next : 0x0808FE1Du, IW);
      if (i != 0 && !next) TIME(0x0808FE1C, 0x0808FE1E, 0x0808FE37u);
    }
#endif
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      TIME_PICK(i, 0x0808FE36, 0x0808FE5A, IW, IW);
      TIME(0x0808FE5E, 0x0808FE64, 0x0800CE35u);
      if (Coll_Player_Entity_Intersection(s, startX + (boulder->qOffsetX >> 8), startY + (boulder->qOffsetY >> 8),
                                          &PLAYER_AT(i))) {
        TIME(0x0808FE66, 0x0808FE68, 0x0808FE6Bu);
        TIME_PICK(i, 0x0808FE6A, 0x0808FE6E);
        TIME(0x0808FE72, 0x0808FE74, 0x0800C559u);
        Coll_DamagePlayer(&PLAYER_AT(i));
      }
#ifndef MATCHING
      else {
        TIME(0x0808FE66, 0x0808FE68, 0x0808FE77u);
      }
#endif
    }
    TIME(0x0808FE76, 0x0808FE82, i + 1 < gNumSingleplayerCharacters ? 0x0808FE0Du : 0x0808FE85u, IW);
  } while (++i < gNumSingleplayerCharacters);

  TIME(0x0808FE84, 0x0808FE8A, boulder->falling ? 0x0808FE8Du : 0x0808FF61u, IW);
  if (boulder->falling) {
    TIME(0x0808FE8C, 0x0808FEB4, 0x08040165u, IW, IW);
    res = EntitySensorCast(startY + (boulder->qOffsetY >> 8), startX + (boulder->qOffsetX >> 8), BOULDER_LAYER,
                           +GROUND_STEP, NULL, CODE(GetTileHeightAndRotation));

    TIME(0x0808FEB6, 0x0808FEBA, res >= 0 ? 0x0808FEBDu : 0x0808FED9u);
    if (res >= 0) {
      boulder->qSpeedY += BOULDER_GRAVITY;
      TIME(0x0808FEBC, 0x0808FEC4, 0x0808FEEFu, IW, IW);
      TIME(0x0808FEEE, 0x0808FEF2, 0x08090001u);
    } else {
      // on the ground again
      boulder->qSpeedY = 0;
      boulder->falling = 0;

      if (boulder->falling != 0) {
        boulder->falling--;
      } else {
        TIME(0x0808FED8, 0x0808FEE8, boulder->bounces != 0 ? 0x0808FEEBu : 0x0808FEF5u, IW, IW, IW);
        if (boulder->bounces != 0) {
          boulder->bounces--;
          TIME(0x0808FEEA, 0x0808FEF2, 0x08090001u, IW);
        } else {
          gPiecesX = s->x;
          gPiecesY = s->y;

          TIME(0x0808FEF4, 0x0808FF1E, 0x0809003Du, IW, IW, IW, IW, IW, IW, IW, IW);
          CreateBoulderDebris(startX + (boulder->qOffsetX >> 8) - (s16)gPiecesX,
                              startY + (boulder->qOffsetY >> 8) - (s16)gPiecesY);

          TIME(0x0808FF20, 0x0808FF2C, (u16)(s->x + 128) > 240 + 256 ? 0x0808FF4Bu : 0x0808FF2Fu, IW);
          TIME_RANGE(s->x, s->y, 0x0808FF2E, 0x0808FF36, 1, 0x0808FF38, 0x0808FF42, 1, 0x0808FF4Bu, 0x0808FF45u);
          if (!IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
            TIME(0x0808FF44, 0x0808FF48, 0x080977E5u);
            m4aSongNumStart(SE_EXPLOSION);
          }

          TIME(0x0808FF4A, 0x0808FF50, 0x08001621u, IW);
          TaskDestroy(gCurTask);
          TIME(0x0808FF52, 0x0808FF52, 0x08090025u);
          TIME(0x08090024, 0x08090032, BACK);
          return;
        }
      }
    }
  } else {
#ifndef MATCHING
    // with the bugs fixed an empty tile under it adds nothing to its speed: the slope the probe then leaves alone
    // starts as a quarter turn, whose cosine is 0, in place of whatever the stack held (boulderspawners.js)
    if (sa_fixes_on()) {
      rotation[0] = 64;
    }
#endif
    TIME(0x0808FF60, 0x0808FF86, 0x08040165u, IW, IW);
    res = EntitySensorCast(startY + (boulder->qOffsetY >> 8), startX + (boulder->qOffsetX >> 8), BOULDER_LAYER,
                           +GROUND_STEP, rotation, CODE(GetTileHeightAndRotation));

    TIME(0x0808FF88, 0x0808FF8C, res > BOULDER_OFF_SLOPE ? 0x0808FF8Fu : 0x0808FFCFu);
#ifndef MATCHING
    if (res > BOULDER_OFF_SLOPE) {
      // the division is made twice, once for its sign
      TIME(0x0808FF8E, 0x0808FF9E, 0x080997E5u, IW, IW);
      TIME_DIV(boulder->qSpeedX * 2, BOULDER_DROP_DIVISOR);
      if (boulder->qSpeedX * 2 / BOULDER_DROP_DIVISOR < 0) {
        TIME(0x0808FFA0, 0x0808FFA2, 0x0808FFA5u);
        TIME(0x0808FFA4, 0x0808FFAC, 0x080997E5u, IW);
        TIME_DIV(boulder->qSpeedX * 2, BOULDER_DROP_DIVISOR);
        TIME(0x0808FFAE, 0x0808FFB0, 0x0808FFC5u);
      } else {
        TIME(0x0808FFA0, 0x0808FFA2, 0x0808FFB9u);
        TIME(0x0808FFB8, 0x0808FFC0, 0x080997E5u, IW);
        TIME_DIV(boulder->qSpeedX * 2, BOULDER_DROP_DIVISOR);
        TIME(0x0808FFC2, 0x0808FFC2, 0x0808FFC5u);
      }
      TIME(0x0808FFC4, 0x0808FFCC, 0x08090001u, IW, IW);
    } else {
      TIME(0x0808FFCE, 0x0808FFE6, 0x080997E5u, IW, ROM);
      {
        // (read outside the macro, as the console's stack can't move a local that a macro names)
        s32 slope = gSineTable[rotation[0] * 4 + 256];

        TIME_DIV(slope, BOULDER_SLOPE_DIVISOR);
      }
      TIME(0x0808FFE8, 0x0808FFFE, 0x08090001u, IW, IW, IW, IW);
    }
#endif
    if (res > BOULDER_OFF_SLOPE) {
      // off the slope's end
      boulder->qSpeedY += (Div(boulder->qSpeedX * 2, BOULDER_DROP_DIVISOR) < 0)
                              ? -Div(boulder->qSpeedX * 2, BOULDER_DROP_DIVISOR)
                              : Div(boulder->qSpeedX * 2, BOULDER_DROP_DIVISOR);
      boulder->falling = 1;
    } else {
      // the cosine of the slope found, read from the table by itself: where no ground was found the slope is what the
      // stack held, as in the original
      boulder->qSpeedX += Div(gSineTable[rotation[0] * 4 + 256], BOULDER_SLOPE_DIVISOR);
      boulder->qOffsetY += (res + BOULDER_SUNK) << 8;
    }
  }

  boulder->qOffsetX += boulder->qSpeedX;
  boulder->qOffsetY += boulder->qSpeedY;
  TIME(0x08090000, 0x0809001C, 0x080034CDu, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);
  TIME(0x0809001E, 0x08090022, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08090024, 0x08090032, BACK);
}

/** CreateBoulderDebris, 0x0809003C: a boulder's four pieces at a place from the middle the screen turns about: a
 *  small one and a large one where the boulder was, and the same pair 16 pixels above. Each is turned by a matrix of
 *  its own, starting at its size and flying up. The original takes the large piece's tiles for the small pair and the
 *  small piece's for the large pair. */
void CreateBoulderDebris(s32 x, s32 y) {
  struct Task *t = TaskCreate(CODE(Task_BoulderDebris), sizeof(struct BoulderDebris), 0x2000, 0,
                              CODE(TaskDestructor_BoulderDebris));
  struct BoulderDebris *debris = TASK_DATA(t);
  struct Sprite *s;
  struct PieceTransform *tf;

  s = &debris->sprites[0];
  tf = &debris->transforms[0];

  debris->frames = 0;
  debris->qSpeedY = PIECES_RISE;

  // a small piece
  s->graphics.dest = VramMalloc(TILES_ROCK_PIECE_LARGE);
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_ROCK_PIECE_SMALL;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_ROTATED(16);

  tf->rotation = 0;
  tf->scaleX = PIECES_SIZE;
  tf->scaleY = PIECES_SIZE;
  tf->x = x;
  tf->y = y;

  UpdateSpriteAnimation(s);

  // the same, above it
  COPY_ON(s, &debris->sprites[1]);
  COPY_ON(tf, &debris->transforms[1]);

  s->frameFlags = SPRITE_ROTATED(17);
  tf->y = y - PIECES_APART;

  // a large piece, where the boulder was
  s = &debris->sprites[2];
  COPY_ON(tf, &debris->transforms[2]);

  s->graphics.dest = VramMalloc(TILES_ROCK_PIECE_SMALL);
  s->oamFlags = SPRITE_OAM_ORDER(8);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_ROCK_PIECE_LARGE;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_ROTATED(18);

  tf->y = y;

  UpdateSpriteAnimation(s);

  // the same, above it
  COPY_ON(s, &debris->sprites[3]);
  COPY_ON(tf, &debris->transforms[3]);

  s->frameFlags = SPRITE_ROTATED(19);
  tf->y = y - PIECES_APART;
}

/** A piece of the boulder for a frame, before it's shown: risen or fallen by the pieces' speed, its place in the
 *  stage kept, and moved onto the screen. */
#define PIECE_ONTO_SCREEN()      \
  tf->y += debris->qSpeedY >> 8; \
  stageX = tf->x;                \
  stageY = tf->y;                \
  tf->x -= gStageCamera.x;       \
  tf->y -= gStageCamera.y;

/** The same piece at the pieces' size, given the next of the console's matrices and shown, then put back at its place
 *  in the stage. */
#define PIECE_SHOWN()                   \
  s->frameFlags &= ~SPRITE_MATRIX;      \
  s->frameFlags |= gOamMatrixIndex++;   \
  sa2__sub_8004E14(s, tf);              \
  DisplaySprite(s);                     \
  tf->x = stageX;                       \
  tf->y = stageY;

/** Task_BoulderDebris, 0x08090200: the boulder's four pieces flying apart for a second: up, then falling faster each
 *  frame, the two of each size spreading to either side and turning opposite ways, and all growing to twice their
 *  size. Then they're gone. */
void Task_BoulderDebris(void) {
  struct BoulderDebris *debris = TASK_DATA(gCurTask);
  struct Sprite *s = &debris->sprites[0];
  struct PieceTransform *tf;
  s16 stageX, stageY;
  s16 scale;

  if (debris->frames++ > PIECES_FRAMES) {
    TaskDestroy(gCurTask);
    return;
  }

  debris->qSpeedY += PIECES_FALL;

  // the first small piece, which works out the pieces' size from its own
  tf = &debris->transforms[0];
  PIECE_ONTO_SCREEN()
  tf->x -= debris->frames * 2;

  scale = tf->scaleX + PIECES_GROWTH;
  if (scale > PIECES_BIGGEST) {
    scale = PIECES_BIGGEST;
  }

  tf->scaleX = scale;
  tf->scaleY = scale;
  tf->rotation -= PIECES_TURN_FAST;
  PIECE_SHOWN()

  s = &debris->sprites[1];
  tf = &debris->transforms[1];
  PIECE_ONTO_SCREEN()
  tf->x += debris->frames;

  tf->scaleX = scale;
  tf->scaleY = scale;
  tf->rotation += PIECES_TURN_FAST;
  PIECE_SHOWN()

  s = &debris->sprites[2];
  tf = &debris->transforms[2];
  PIECE_ONTO_SCREEN()
  tf->x += debris->frames * 2;

  tf->scaleX = scale;
  tf->scaleY = scale;
  tf->rotation += PIECES_TURN_SLOW;
  PIECE_SHOWN()

  s = &debris->sprites[3];
  tf = &debris->transforms[3];
  PIECE_ONTO_SCREEN()
  tf->x -= debris->frames;

  tf->scaleX = scale;
  tf->scaleY = scale;
  tf->rotation -= PIECES_TURN_SLOW;
  PIECE_SHOWN()
}

/** CreateEntity_BoulderSpawner, 0x08090448: the task of a place boulders fall from, for its entity, whose first
 *  number is how many times its boulders bounce before they break. */
void CreateEntity_BoulderSpawner(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_BoulderSpawnerMain), sizeof(struct BoulderSpawner), 0x2000, 0, NULL);
  struct BoulderSpawner *spawner = TASK_DATA(t);

  spawner->base.regionX = regionX;
  spawner->base.regionY = regionY;
  spawner->base.me = me;
  spawner->base.meX = me->x;
  spawner->base.id = id;

  spawner->bounces = (s8)me->d[0];

  SET_MAP_ENTITY_INITIALIZED(me);
}

/** TaskDestructor_Boulder, 0x080904B4: the boulder's tiles given back. */
void TaskDestructor_Boulder(struct Task *t) {
  struct Boulder *boulder = TASK_DATA(t);
  VramFree(boulder->s.graphics.dest);
}

/** TaskDestructor_BoulderDebris, 0x080904C8: the tiles of the pieces' two kinds given back. */
void TaskDestructor_BoulderDebris(struct Task *t) {
  struct BoulderDebris *debris = TASK_DATA(t);
  VramFree(debris->sprites[0].graphics.dest);
  VramFree(debris->sprites[2].graphics.dest);
}
