// The Egg Ball, Casino Paradise Zone's boss at the end of act 2: Eggman in a car that comes out of one of the eight
// pipes around the arena and flies across it into another, while a spiked ball does the same along a path of its
// own. The pipes stick out a little when the fight starts and slide back in, and fly off once the car is beaten.
#include "core.h"
#include "bosses.h"
#include "bosses_shared.h"
#include "egg_ball.h"
#include "malloc.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"

int Div(int num, int denom);

// the car, Eggman in it, the spiked ball and the pipes: their sprites, and the tiles each takes
#define ANIM_EGG_BALL 624
#define TILES_EGG_BALL 36
#define ANIM_EGG_BALL_EGGMAN 622
#define TILES_EGG_BALL_EGGMAN 8
#define ANIM_SPIKE_BALL 625
#define TILES_SPIKE_BALL 36
#define ANIM_EGG_BALL_PIPES 593
#define TILES_EGG_BALL_PIPES 28
// Eggman's looks: sitting, laughing at a hurt player, and hit
#define EGGMAN_SITTING 0
#define EGGMAN_LAUGHING 1
#define EGGMAN_HIT 2
// the screen's width
#define DISPLAY_WIDTH 240
// more than one console linked
#define IS_MULTI_PLAYER (gGameMode > 1)
// the difficulty the game starts with, and the hits a harder game starts the car with
#define DIFFICULTY_NORMAL 0
#define BALL_HARD_HITS 2
// the hits at which its fifth byte is set, and those from which it's beaten
#define BALL_HALF_HITS 4
#define BALL_LAST_HITS 8
// the frames it can't be hit again after a hit, and while more than these are left it flashes white
#define BALL_SAFE_FRAMES 0x20
#define BALL_FLASH_FRAMES 0x10
// the frames before the car shows up, where it does, left of its entity, in 256ths of a pixel, and how fast it rises
#define BALL_START_WAIT 120
#define BALL_START_X (-85 * 0x100)
#define BALL_RISE_SPEED (-1 * 0x100)
// how high it rises before Eggman laughs, the frames it waits there and after the laugh, and how high it leaves
#define BALL_LAUGH_Y (-80 * 0x100)
#define BALL_WAIT 60
#define BALL_LEAVE_Y (-208 * 0x100)
// the arena the car and the spiked ball fly in, from their entity, in 256ths of a pixel: once outside it they're in
// a pipe; and how far left a pipe is for what comes out of it to face right
#define ARENA_LEFT (-312 * 0x100)
#define ARENA_WIDTH (344 * 0x100)
#define ARENA_TOP (-208 * 0x100)
#define ARENA_BOTTOM (40 * 0x100)
#define ARENA_FACE_RIGHT_X (-140 * 0x100)
// how many ways across the arena there are, and a speed is in tenths
#define ROUTES 8
#define SPEED_TENTHS 10
// how many pipes there are, the frames they wait before they slide in, and the bit of a pipe's number that has it
// drawn from the second set of tiles and further back, and the bits of the pipes nobody can stand on
#define PIPES 8
#define PIPE_WAIT 90
#define PIPE_SECOND_SET 2
#define PIPE_NOT_SOLID 6
// the sound of the car hit, and of it blowing up
#define SE_BOSS_HIT 143
#define SE_EXPLOSION 144
// a player who has lost a life, and one standing on something
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_STOOD_ON_OBJ 8
// the beaten car: how fast it's thrown up and how much faster it falls each frame, in 256ths of a pixel, how far
// under its middle the ground is looked for, the frames it rests before Eggman flies off, and how far over it he does
#define BEATEN_THROW -0x200
#define BEATEN_GRAVITY 0x28
#define BEATEN_GROUND_BELOW 24
#define BEATEN_FRAMES 240
#define EGGMOBILE_ABOVE 8
// how far the camera's top comes down once the car is beaten
#define BEATEN_CAMERA_DOWN 40
// the car's points, and the points a life is given for
#define BALL_SCORE 1000
#define SCORE_PER_LIFE 50000
#define gLevelScore gUnknown_03005030
#define gNumLives gUnknown_03005024
// the tasks ended when the car is beaten
#define BEATEN_TASKS_LOWEST 0x2010
#define BEATEN_TASKS_HIGHEST 0x2011
// the disc with a star that flies off the beaten car: its sprite and tiles, how it's thrown, in 256ths of a pixel,
// how fast it turns, and the frames it lasts
#define ANIM_STAR_DISC 623
#define TILES_STAR_DISC 16
#define DISC_THROW_Y -0x200
#define DISC_THROW_X 0x400
#define DISC_SPIN 0x80
#define DISC_FRAMES 60
#define SCALE_1 0x100
// how far under the car its nuts and bolts and its smoke come from
#define BEATEN_DEBRIS_BELOW 32
#define NUTS_AND_BOLTS_KINDS 8
// the beaten spiked ball: how fast it's thrown across and up, how much faster a moving one goes, how much faster it
// falls each frame, in 256ths of a pixel, the frames it lasts, and the middle of the screen
#define SPIKE_BALL_THROW_X 0x200
#define SPIKE_BALL_THROW_Y -0x600
#define SPIKE_BALL_PUSH_Y 0x300
#define SPIKE_BALL_GRAVITY 40
#define SPIKE_BALL_FRAMES 180
#define DISPLAY_CENTER_X 120
// what the music's manager is asked next: the boss's song, and the one once it's beaten
#define gMusicRequest gUnknown_03005040[1]
#define MUSIC_REQUEST_BOSS 0x10
#define MUSIC_REQUEST_BOSS_BEATEN 0x30
// how many characters the player's game has
#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)
// what the checks against a player say: the player's attack hit, or the player was hurt
#define HIT_ENEMY 1
#define HIT_PLAYER 2
// a sprite flipped left to right, drawn through the window for objects, and both bits of how it's drawn
#define SPRITE_FLAG_X_FLIP 0x400
#define SPRITE_FLAG_OBJ_WINDOW 0x100
#define SPRITE_FLAG_OBJ_MODE_MASK 0x180
// the display's window for objects
#define DISPCNT_OBJWIN_ON 0x8000
// the window's outside while the car flashes, and the blend that whitens what's in it
#define WINOUT_FLASH 0x3F1F
#define BLDCNT_FLASH 0xBF
#define BLDY_FLASH 0x10

#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)
extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])
// a number of pixels in 256ths, and a number in 256ths in whole pixels
#define Q(n) ((s32)((n) * 256))
#define I(n) ((n) >> 8)
/** The task that made the running one. */
#define TASK_PARENT(t) TASK_AT((t)->parent)

// the car's and the spiked ball's speed after each hit, in tenths
extern const s16 gUnknown_084A5CC0[9];
#define sSpeedAfterHits gUnknown_084A5CC0
// each pipe: how far from the boss's entity it rests, across and down, then its sprite's variant and how it's flipped
extern const u16 gUnknown_084A5CD2[PIPES][2][2];
#define sPipes gUnknown_084A5CD2
// how far each pipe sticks out, across and down
extern const s8 gUnknown_084A5D12[PIPES][2];
#define sPipeReach gUnknown_084A5D12
// each pipe's mouth: where something starts from it, and how fast it goes, in 256ths of a pixel
extern const s32 gUnknown_084A5D24[PIPES][4];
#define sPipeMouths gUnknown_084A5D24
// each way across the arena: the pipe the car comes out of, and the spiked ball's
extern const u8 gUnknown_084A5DA4[ROUTES][2];
#define sRoutes gUnknown_084A5DA4

// the nuts and bolts that fly off a beaten boss: each kind's sprite, its variant, and the tiles it takes
extern const u16 gUnknown_080B8424[NUTS_AND_BOLTS_KINDS];
extern const u8 gUnknown_080B8434[NUTS_AND_BOLTS_KINDS];
extern const u8 gUnknown_080B843C[NUTS_AND_BOLTS_KINDS];
#define sNutsAndBoltsAnims gUnknown_080B8424
#define sNutsAndBoltsVariants gUnknown_080B8434
#define sNutsAndBoltsTiles gUnknown_080B843C

/** The car's task: its entity, the car's sprite and Eggman's, the spiked ball's task, how far the car is from its
 *  entity and how fast it moves, in 256ths of a pixel, the frames it waits, the hits it has taken, the frames it
 *  flashes, the way across it has picked, how fast it falls once beaten, and the two sets of tiles its pipes use. */
struct EggBall {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Sprite s2;
  /* 0x6C */ struct Task *spikeBall;
  /* 0x70 */ s32 qOffsetX;
  /* 0x74 */ s32 qOffsetY;
  /* 0x78 */ s32 qSpeedX;
  /* 0x7C */ s32 qSpeedY;
  /* 0x80 */ u8 filler80[4];
  /* 0x84 */ s16 unk84;
  /* 0x86 */ s16 unk86;
  /* 0x88 */ u16 timer;
  /* 0x8A */ s8 hits;
  /* 0x8B */ s8 flashFrames;
  /* 0x8C */ u8 unk8C;
  /* 0x8D */ u8 unk8D;
  /* 0x8E */ u8 route;
  /* 0x90 */ s16 qFallSpeed;
  /* 0x94 */ void *pipeTiles;
  /* 0x98 */ void *pipeTiles2;
};

/** The spiked ball's task: its sprite, how far it is from the boss's entity and how fast it moves, in 256ths of a
 *  pixel, its frames once the car is beaten, and whether it has been told to come out. */
struct EggBallSpikeBall {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ s32 qOffsetX;
  /* 0x34 */ s32 qOffsetY;
  /* 0x38 */ s32 qSpeedX;
  /* 0x3C */ s32 qSpeedY;
  /* 0x40 */ u16 timer;
  /* 0x42 */ u8 comeOut;
};

/** A pipe's task: the boss's entity, its sprite, how far from the entity it rests and how far it sticks out from
 *  there, its number, the frames it waits, and the car. */
struct EggBallPipe {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s16 restX;
  /* 0x3E */ s16 restY;
  /* 0x40 */ s16 reachX;
  /* 0x42 */ s16 reachY;
  /* 0x44 */ u8 index;
  /* 0x45 */ u8 delay;
  /* 0x48 */ struct EggBall *boss;
};

/** How a sprite is turned, stretched and placed, as TransformSprite takes it. */
struct EggBallTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  // the original's compiler rounds a struct up to four bytes
  /* 0x0A */ u16 fillerA;
};

/** A piece thrown off a beaten boss: its sprite, how it's turned, where it is and how it moves. */
struct EggBallPiece {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct EggBallTransform transform;
  /* 0x3C */ s16 unk3C;
  /* 0x3E */ s16 unk3E;
  /* 0x40 */ u16 unk40;
  /* 0x42 */ s16 unk42;
  /* 0x44 */ s16 qUnk44;
  /* 0x46 */ s16 qUnk46;
  /* 0x48 */ s16 unk48;
};

s32 sa2__sub_801F100(s32 p0, s32 p1, s32 layer, s32 p3, void *func);
s32 sa2__sub_801EC3C(s32 p0, s32 p1, s32 p2, u8 *p3);
u32 Coll_Player_Boss(struct Sprite *s, s16 worldX, s16 worldY, struct StagePlayer *p);
u32 sub_800BF10(struct Sprite *s, s16 worldX, s16 worldY, struct StagePlayer *p);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);

/** Eggman's look back to sitting once his laugh or his wince has ended. */
static inline void ResetEggmanLook(void) {
  struct EggBall *boss = TASK_DATA(gCurTask);
  struct Sprite *s2 = &boss->s2;

  if ((s2->variant != EGGMAN_SITTING) && (s2->frameFlags & SPRITE_FLAG_ANIM_OVER)) {
    s2->variant = EGGMAN_SITTING;
    s2->prevVariant = -1;
  }
}

/** Eggman put where the car is. */
static inline void PlaceEggman(void) {
  struct EggBall *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;

  s2->x = s->x;
  s2->y = s->y;
}

/** The car's sprite put on the screen where the car is in the stage. */
static inline void PlaceCar(s16 worldX, s16 worldY) {
  struct EggBall *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
}

/** The spiked ball at a place against each character alive, and Eggman's laugh at one it hurt. */
static inline void SpikeBallAgainstPlayers(s16 worldX, s16 worldY) {
  struct EggBallSpikeBall *ball = TASK_DATA(gCurTask);
  struct Sprite *s = &ball->s;
  u32 collPlayer, collPartner;

  collPlayer = sub_800BF10(s, worldX, worldY, &gStagePlayer);
  if (gNumSingleplayerCharacters == 2) {
    collPartner = sub_800BF10(s, worldX, worldY, &gStagePartner);
  } else {
    collPartner = 0;
  }

  if ((collPlayer == HIT_PLAYER) || (collPartner == HIT_PLAYER)) {
    struct EggBall *boss = TASK_DATA(TASK_PARENT(gCurTask));
    struct Sprite *s2 = &boss->s2;

    s2->variant = EGGMAN_LAUGHING;
    s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    s2->prevVariant = -1;
  }
}

/** sub_802EF94, 0x0802EF64: the car at a place against each character alive, unless it's flashing: its flash put
 *  away, then a hit counted, with the flash and Eggman's wince, or Eggman's laugh at a player it hurt. */
void sub_802EF94(s16 worldX, s16 worldY) {
  struct Sprite *s;
  struct Sprite *s2;
  u32 collPlayer;
  u32 collPartner;
  struct EggBall *boss = TASK_DATA(gCurTask);

  s = &boss->s;
  s->frameFlags &= ~SPRITE_FLAG_OBJ_MODE_MASK;

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gDispCnt &= ~DISPCNT_OBJWIN_ON;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }

  if (boss->flashFrames == 0) {
    collPlayer = Coll_Player_Boss(s, worldX, worldY, &gStagePlayer);
    collPartner = 0;
    if (gNumSingleplayerCharacters == 2) {
      collPartner = Coll_Player_Boss(s, worldX, worldY, &gStagePartner);
    }

    s2 = &boss->s2;
    if ((collPlayer == HIT_ENEMY) || (collPartner == HIT_ENEMY)) {
      boss->hits++;
      boss->flashFrames = BALL_SAFE_FRAMES;

      if (boss->hits == BALL_HALF_HITS) {
        boss->unk8C = 1;
      }

      boss->s2.variant = EGGMAN_HIT;
      s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
      m4aSongNumStart(SE_BOSS_HIT);
    } else if ((collPlayer == HIT_PLAYER) || (collPartner == HIT_PLAYER)) {
      boss->s2.variant = EGGMAN_LAUGHING;
      s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    }
  }
}

/** Task_802F0D0, 0x0802F0A0: the car and Eggman drawn, the car white on every other pair of frames while more than
 *  16 of its flash are left and the player is alive. */
void Task_802F0D0(void) {
  struct EggBall *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;

  if (boss->flashFrames != 0) {
    if ((--boss->flashFrames > BALL_FLASH_FRAMES) && !(boss->flashFrames & 2)
        && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
      s->frameFlags |= SPRITE_FLAG_OBJ_WINDOW;
      gDispCnt |= DISPCNT_OBJWIN_ON;
      gWinRegs[5] = WINOUT_FLASH;
      gBldRegs.bldCnt = BLDCNT_FLASH;
      gBldRegs.bldY = BLDY_FLASH;
    }
  }

  DisplaySprite(s);
  DisplaySprite(s2);
}

/** TaskDestructor_EggBall, 0x080306F4: the car's tiles and Eggman's given back when its task ends. */
void TaskDestructor_EggBall(struct Task *t) {
  struct EggBall *boss = TASK_DATA(t);

  VramFree(boss->s.graphics.dest);
  VramFree(boss->s2.graphics.dest);
}

/** TaskDestructor_EggBall_44, 0x08030710: the spiked ball's tiles given back when its task ends. */
void TaskDestructor_EggBall_44(struct Task *t) {
  struct EggBallSpikeBall *ball = TASK_DATA(t);

  VramFree(ball->s.graphics.dest);
}

/** TaskDestructor_8030754, 0x08030724: a pipe's tiles given back when its task ends, by the first pipe of each of
 *  the two sets, which the others share. */
void TaskDestructor_8030754(struct Task *t) {
  struct EggBallPipe *pipe = TASK_DATA(t);

  if ((pipe->index & ~PIPE_SECOND_SET) == 0) {
    VramFree(pipe->s.graphics.dest);
  }
}

/** CreateEntity_EggBall, 0x0802F138: the car for its entity at the end of act 2, in a one-player game only: its
 *  task, its sprite and Eggman's, two hits taken already in a harder game, the eight pipes, each where the table
 *  has it and sharing one of two sets of tiles, the camera kept to the arena left of the entity, and the boss's
 *  song. */
void CreateEntity_EggBall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct EggBall *boss;
  struct Sprite *s0;
  struct Sprite *s;
  u8 i;
  u16 restX, restY;

  if (IS_MULTI_PLAYER) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  gPseudoRandom = gFrameCount;
  t = TaskCreate(CODE(Task_EggBallMain), sizeof(struct EggBall), 0x2100, 0, CODE(TaskDestructor_EggBall));
  boss = TASK_DATA(t);
  s0 = &boss->s;
  boss->base.regionX = regionX;
  boss->base.regionY = regionY;
  boss->base.me = me;
  boss->base.meX = me->x;
  boss->base.id = id;
  boss->unk84 = 0;
  boss->timer = 0;
  boss->unk86 = -8;
  boss->flashFrames = 0;
  boss->unk8C = 0;
  boss->qOffsetX = 0;
  boss->unk8D = 0;
  boss->route = 0;

  if (gLoadedSaveGame.difficultyLevel != DIFFICULTY_NORMAL) {
    boss->hits = BALL_HARD_HITS;
  } else {
    boss->hits = 0;
  }

  s = s0;
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  s->graphics.dest = VramMalloc(TILES_EGG_BALL);
  s->oamFlags = SPRITE_OAM_ORDER(21);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_EGG_BALL;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  s = &boss->s2;
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_EGG_BALL_EGGMAN);
  s->oamFlags = SPRITE_OAM_ORDER(22);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_EGG_BALL_EGGMAN;
  s->variant = EGGMAN_SITTING;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  for (i = 0; i < PIPES; i++) {
    struct EggBallPipe *pipe;
    struct Sprite *s;
    t = TaskCreate(CODE(Task_PipeInitialDelay), sizeof(struct EggBallPipe), 0x2200, 0,
                   CODE(TaskDestructor_8030754));
    pipe = TASK_DATA(t);
    pipe->index = i;
    pipe->delay = PIPE_WAIT;
    pipe->restX = restX = sPipes[i][0][0];
    pipe->restY = restY = sPipes[i][0][1];
    pipe->base.regionX = boss->base.regionX;
    pipe->base.regionY = boss->base.regionY;
    pipe->base.me = boss->base.me;
    pipe->base.meX = boss->base.meX;
    pipe->base.id = boss->base.id;
    pipe->boss = boss;

    s = &pipe->s;
    s->x = TO_WORLD_POS(me->x, regionX) + restX;
    s->y = TO_WORLD_POS(me->y, regionY) + restY;

    if ((i & ~PIPE_SECOND_SET) == 0) {
      void *tiles = VramMalloc(TILES_EGG_BALL_PIPES);
      s->graphics.dest = tiles;
      if (i == 0) {
        boss->pipeTiles = tiles;
      } else {
        boss->pipeTiles2 = tiles;
      }
    } else {
      if (!(PIPE_SECOND_SET & i)) {
        s->graphics.dest = boss->pipeTiles;
      } else {
        s->graphics.dest = boss->pipeTiles2;
      }
    }

    if (PIPE_SECOND_SET & i) {
      s->oamFlags = SPRITE_OAM_ORDER(18);
    } else {
      s->oamFlags = SPRITE_OAM_ORDER(14);
    }

    s->graphics.size = 0;
    s->graphics.anim = ANIM_EGG_BALL_PIPES;
    s->variant = sPipes[i][1][0];
    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = -1;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = (s16)sPipes[i][1][1] | SPRITE_PRIORITY(2);
  }

  Bosses_SetCamBounds(s0->y - (DISPLAY_HEIGHT + 24), s0->y + 16, s0->x - (DISPLAY_WIDTH + 40), s0->x);
  gMusicRequest = MUSIC_REQUEST_BOSS;
}

/** Task_EggBallMain, 0x0802F478: the car waiting two seconds, then put 85 pixels left of its entity, and its rise
 *  begun in the same frame. */
void Task_EggBallMain(void) {
  struct EggBall *boss = TASK_DATA(gCurTask);

  if (boss->timer++ > BALL_START_WAIT) {
    struct Sprite *s = &boss->s;
    struct Sprite *s2 = &boss->s2;
    struct MapEntity *me = boss->base.me;
    s16 worldX, worldY;

    boss->qOffsetX = BALL_START_X;
    boss->qOffsetY = 0;
    boss->qSpeedY = BALL_RISE_SPEED;

    worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
    worldY = TO_WORLD_POS(me->y, boss->base.regionY);

    s->x = worldX - gStageCamera.x;
    s->y = worldY - gStageCamera.y;
    s2->x = s->x;
    s2->y = s->y;

    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);
    DisplaySprite(s);
    DisplaySprite(s2);

    boss->timer = BALL_WAIT;
    gCurTask->main = CODE(Task_802F56C);
    CALL(gCurTask->main)();
  }
}

/** Task_802F56C, 0x0802F53C: the car rising a pixel a frame until it's 80 pixels up, then waiting a second before
 *  Eggman laughs. */
void Task_802F56C(void) {
  struct Task *t = gCurTask;
  struct EggBall *boss = TASK_DATA(t);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;

  if (boss->qOffsetY <= BALL_LAUGH_Y) {
    if (--boss->timer == 0) {
      s2->variant = EGGMAN_LAUGHING;
      boss->timer = BALL_WAIT;
      gCurTask->main = CODE(Task_802F644);
    }
  } else {
    boss->qOffsetY -= 0x100;
  }

  {
    s16 worldX, worldY;

    worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
    worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

    s->x = worldX - gStageCamera.x;
    s->y = worldY - gStageCamera.y;
    PlaceEggman();

    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);
    DisplaySprite(s);
    DisplaySprite(s2);
  }
}

/** Task_802F644, 0x0802F614: Eggman's laugh, a second's wait after it, then the car rising a pixel a frame until
 *  it's 208 pixels up and out of sight, where the spiked ball's task is made, waiting there with it. */
void Task_802F644(void) {
  struct MapEntity *me;
  struct Sprite *s;
  struct Sprite *s2;
  struct Task *t;
  s16 worldX, worldY;
  struct EggBall *boss = TASK_DATA(gCurTask);

  s = &boss->s;
  s2 = &boss->s2;
  me = boss->base.me;

  if (boss->s2.variant == EGGMAN_SITTING) {
    if (boss->timer == 0) {
      boss->qOffsetY -= 0x100;
      if (boss->qOffsetY <= BALL_LEAVE_Y) {
        struct EggBallSpikeBall *ball;
        struct Sprite *sprBall;

        boss->timer = BALL_WAIT;
        gCurTask->main = CODE(Task_802F804);

        t = TaskCreate(CODE(Task_8030120), sizeof(struct EggBallSpikeBall), 0x2800, 0,
                       CODE(TaskDestructor_EggBall_44));
        ball = TASK_DATA(t);
        sprBall = &ball->s;

        ball->qOffsetX = boss->qOffsetX;
        ball->qOffsetY = boss->qOffsetY;
        ball->qSpeedX = 0;
        ball->qSpeedY = 0;
        ball->comeOut = 0;
        boss->spikeBall = t;

        sprBall->x = 0;
        sprBall->y = 0;
        sprBall->graphics.dest = VramMalloc(TILES_SPIKE_BALL);
        sprBall->oamFlags = SPRITE_OAM_ORDER(23);
        sprBall->graphics.size = 0;
        sprBall->graphics.anim = ANIM_SPIKE_BALL;
        sprBall->variant = 0;
        sprBall->animCursor = 0;
        sprBall->qAnimDelay = 0;
        sprBall->prevVariant = -1;
        sprBall->animSpeed = SPRITE_ANIM_SPEED_1;
        sprBall->palId = 0;
        sprBall->hitboxes[0].index = -1;
        sprBall->frameFlags = SPRITE_PRIORITY(2);
      }
    } else {
      boss->timer--;
    }
  }

  if ((s2->variant == EGGMAN_LAUGHING) && (s2->frameFlags & SPRITE_FLAG_ANIM_OVER)) {
    boss->timer = BALL_WAIT;
    s2->variant = EGGMAN_SITTING;
  }

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  PlaceEggman();

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);
}

/** Task_PipeInitialDelay, 0x0803050C: a pipe waiting a second and a half, then stuck out as far as the table has
 *  it, to slide back in. */
void Task_PipeInitialDelay(void) {
  struct EggBallPipe *pipe = TASK_DATA(gCurTask);

  if (--pipe->delay == 0) {
    pipe->reachX = sPipeReach[pipe->index][0];
    pipe->reachY = sPipeReach[pipe->index][1];
    gCurTask->main = CODE(Task_PipeExtend);
  }
}

/** Task_802F804, 0x0802F7D4: the car out of sight in a pipe for a second, safe from hits, then one of the eight
 *  ways across picked by chance: the car put at its pipe's mouth with that pipe's speed, by the hits it has taken,
 *  facing right when the pipe is on the left, and the spiked ball told to come out. */
void Task_802F804(void) {
  struct Sprite *s2;
  struct MapEntity *me;
  struct Sprite *s;
  s16 worldX, worldY;
  struct EggBall *boss = TASK_DATA(gCurTask);

  s = &boss->s;
  s2 = &boss->s2;
  me = boss->base.me;
  if (--boss->timer == 0) {
    struct EggBallSpikeBall *ball = TASK_DATA(boss->spikeBall);
    s32 pipe;
    s32 route = PseudoRandom32() & (ROUTES - 1);
    boss->route = route;
    pipe = sRoutes[route][0];
    boss->qOffsetX = sPipeMouths[pipe][0];
    boss->qOffsetY = sPipeMouths[pipe][1];
    boss->qSpeedX = (sPipeMouths[pipe][2] * sSpeedAfterHits[boss->hits]) / SPEED_TENTHS;
    boss->qSpeedY = (sPipeMouths[pipe][3] * sSpeedAfterHits[boss->hits]) / SPEED_TENTHS;

    if (boss->qOffsetX >= ARENA_FACE_RIGHT_X) {
      s->frameFlags &= ~SPRITE_FLAG_X_FLIP;
      s2->frameFlags &= ~SPRITE_FLAG_X_FLIP;
    } else {
      s->frameFlags |= SPRITE_FLAG_X_FLIP;
      s2->frameFlags |= SPRITE_FLAG_X_FLIP;
    }
    ball->comeOut = 0xFF;
    gCurTask->main = CODE(Task_802F9F8);
  }

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);
  boss->flashFrames = 0;
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  PlaceCar(worldX, worldY);
  ResetEggmanLook();

  PlaceEggman();
}

/** Task_802F9F8, 0x0802F9C8: the car flying across the arena, into a pipe once it's outside it, checked against
 *  the players, and blown up at its eighth hit; otherwise drawn with Eggman on it. */
void Task_802F9F8(void) {
  struct Sprite *s2;
  struct MapEntity *me;
  struct Sprite *s;
  s16 worldX, worldY;
  struct EggBall *boss = TASK_DATA(gCurTask);

  s = &boss->s;
  s2 = &boss->s2;
  me = boss->base.me;

  boss->qOffsetX += boss->qSpeedX;
  boss->qOffsetY += boss->qSpeedY;

  if ((((u32)boss->qOffsetX - ARENA_LEFT > ARENA_WIDTH) || (boss->qOffsetY < ARENA_TOP))
      || (boss->qOffsetY > ARENA_BOTTOM)) {
    boss->timer = BALL_WAIT;
    gCurTask->main = CODE(Task_802F804);
  }

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  sub_802EF94(worldX, worldY);

  if (boss->hits >= BALL_LAST_HITS) {
    sub_802FB2C();
  } else {
    PlaceCar(worldX, worldY);
    ResetEggmanLook();

    PlaceEggman();

    Task_802F0D0();
  }
}

/** sub_802FB2C, 0x0802FAFC: the car beaten: Eggman winces, it's thrown up with a sound, the spiked ball is thrown
 *  off, the players are no longer standing on a pipe, the camera is kept to the screen and its top comes down,
 *  the car's points are counted, and its fall begins in the same frame. */
void sub_802FB2C(void) {
  u16 minY, maxY;

  struct EggBall *boss = TASK_DATA(gCurTask);
  struct Sprite *s2 = &boss->s2;

  s2->variant = EGGMAN_HIT;
  boss->qFallSpeed = BEATEN_THROW;
  m4aSongNumStart(SE_EXPLOSION);

  boss->spikeBall->main = CODE(Task_8030364);

  TasksDestroyInPriorityRange(BEATEN_TASKS_LOWEST, BEATEN_TASKS_HIGHEST);

  gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
  gStagePartner.moveState &= ~MOVESTATE_STOOD_ON_OBJ;

  gStageCamera.minX = gStageCamera.x;
  gStageCamera.maxX = gStageCamera.x + DISPLAY_WIDTH;

  minY = gStageCamera.minY;
  maxY = gStageCamera.maxY;
  CreatePreBossCameraPan(gStageCamera.minY + BEATEN_CAMERA_DOWN, gStageCamera.maxY);
  gStageCamera.minY = minY;
  gStageCamera.maxY = maxY;
#ifndef MATCHING
  // the widescreen view's arena with them: across the screen, and from the top the camera pans down to (eggball.js)
  // (declared where it's called, so the file's other twins are built as they were)
  void sa_wide_arena(int min_x, int max_x, int min_y, int max_y);
  sa_wide_arena(gStageCamera.minX, gStageCamera.maxX, (s16)minY + BEATEN_CAMERA_DOWN, (s16)maxY);
#endif

  {
    s32 before = gLevelScore;
    gLevelScore += BALL_SCORE;
    if (Div(gLevelScore, SCORE_PER_LIFE) != Div(before, SCORE_PER_LIFE) && gGameMode == 0) {
#ifndef MATCHING
      // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js addScore)
      if (sa_fixes_on()) gNumLives = sa_fixes_life_more(gNumLives); else
#endif
      gNumLives++;
    }
  }

  Task_802FC14();
  gCurTask->main = CODE(Task_802FC14);
}

/** A nut or a bolt of a random kind thrown from under a place, a random way up, and a puff of smoke at a random
 *  place around it. */
#define THROW_NUT_OR_BOLT(worldX, worldY)                                                               \
  {                                                                                                     \
    struct Task *t;                                                                                     \
    struct NutsAndBolts *bolts;                                                                         \
    struct Sprite *sprBolts;                                                                            \
    s32 rndIndex = PseudoRandom32() % NUTS_AND_BOLTS_KINDS;                                             \
    s32 rndTheta;                                                                                       \
    s32 rnd;                                                                                            \
    t = CreateNutsAndBoltsTask(0x2000, VramMalloc(sNutsAndBoltsTiles[rndIndex]),                        \
                               sNutsAndBoltsAnims[rndIndex], sNutsAndBoltsVariants[rndIndex],           \
                               CODE(TaskDestructor_NutsAndBolts));                                      \
    bolts = TASK_DATA(t);                                                                               \
    sprBolts = &bolts->s;                                                                               \
    bolts->qUnk30 = Q(worldX);                                                                          \
    bolts->qUnk34 = Q(worldY + BEATEN_DEBRIS_BELOW);                                                    \
    sprBolts->frameFlags = SPRITE_PRIORITY(2);                                                          \
    sprBolts->oamFlags = SPRITE_OAM_ORDER(17);                                                          \
    bolts->qUnk3E = 40;                                                                                 \
    bolts->qUnk40 = 32;                                                                                 \
    rndTheta = PseudoRandom32();                                                                        \
    bolts->qUnk3A = (-(SIN(rndTheta & 0x1FF) * 0x600)) >> 0xE;                                          \
    bolts->qUnk38 = (-(COS(rndTheta & 0x1FF) * 0x600)) >> 0xE;                                          \
                                                                                                        \
    THROW_SMOKE(worldX, worldY);                                                                        \
  }

/** A puff of smoke at a random place under a place. */
#define THROW_SMOKE(worldX, worldY)                                                                     \
  {                                                                                                     \
    rnd = PseudoRandom32();                                                                             \
    sub_8017540(Q((worldX + (0x3F & rnd)) - 32),                                                        \
                Q(worldY + BEATEN_DEBRIS_BELOW - ((rnd & 0x3F0000) >> 0x10)));                          \
  }

/** Task_802FC14, 0x0802FBE4: a frame of the beaten car thrown up and falling: on the ground it bounces a quarter as
 *  high, until it rests, and every eighth frame a nut or a bolt flies off it. */
void Task_802FC14(void) {
  s32 res;

  struct EggBall *boss = TASK_DATA(gCurTask);
  struct SpriteBase *base = &boss->base;
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  s16 worldX, worldY;

  boss->qFallSpeed += BEATEN_GRAVITY;
  boss->qOffsetY += boss->qFallSpeed;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  res = sa2__sub_801F100(worldY + BEATEN_GROUND_BELOW, worldX, 1, 8, CODE(sa2__sub_801EC3C));
  if (res < 0) {
    boss->qOffsetY += Q(res);
    boss->qFallSpeed = (boss->qFallSpeed >> 2) - boss->qFallSpeed;
    if (boss->qFallSpeed > -Q(1)) {
      boss->qFallSpeed = 0;
      gCurTask->main = CODE(Task_802FE88);
    }
  }

  s->frameFlags &= ~SPRITE_FLAG_OBJ_MODE_MASK;

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gDispCnt &= ~DISPCNT_OBJWIN_ON;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }

  boss->timer++;
  if ((boss->timer & 7) == 0) {
    THROW_NUT_OR_BOLT(worldX, worldY);
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  PlaceEggman();
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);
}

/** Task_802FE88, 0x0802FE58: a frame of the beaten car at rest, a nut or a bolt flying off it every eighth frame,
 *  until Eggman flies off in his own car, the capsule comes, the song changes, a disc with a star is thrown off
 *  towards where the car faces, and the car's task ends. */
void Task_802FE88(void) {
  struct EggBall *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  if (boss->timer++ > BEATEN_FRAMES) {
    struct EggBallPiece *piece;
    CreatePostBossEggMobile(worldX, worldY - EGGMOBILE_ABOVE);
    CreateBossCapsule(worldX, worldY);
    gMusicRequest = MUSIC_REQUEST_BOSS_BEATEN;

    piece = TASK_DATA(sub_80168F0(worldX, worldY, TILES_STAR_DISC, ANIM_STAR_DISC, 0));

    piece->qUnk46 = DISC_THROW_Y;
    piece->unk48 = 0;
    piece->unk42 = DISC_SPIN;

    if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
      piece->transform.scaleX = -SCALE_1;
      piece->qUnk44 = +DISC_THROW_X;
    } else {
      piece->qUnk44 = -DISC_THROW_X;
    }
    piece->unk40 = DISC_FRAMES;

    TaskDestroy(gCurTask);
    return;
  }

  if ((boss->timer & 7) == 0) {
    THROW_NUT_OR_BOLT(worldX, worldY);
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  PlaceEggman();
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);
}

/** Task_8030120, 0x080300F0: the spiked ball waiting in a pipe until the car tells it to come out, then put at the
 *  mouth of the pipe the car's way across gives it, with that pipe's speed, by the hits the car has taken, facing
 *  right when the pipe is on the left. */
void Task_8030120(void) {
  struct Sprite *s;
  struct EggBallSpikeBall *ball = TASK_DATA(gCurTask);
  struct EggBall *boss = TASK_DATA(TASK_PARENT(gCurTask));

  s = &ball->s;
  if (ball->comeOut != 0) {
    s32 pipe;
    pipe = sRoutes[boss->route & (ROUTES - 1)][1];
    ball->qOffsetX = sPipeMouths[pipe][0];
    ball->qOffsetY = sPipeMouths[pipe][1];
    ball->qSpeedX = (sPipeMouths[pipe][2] * sSpeedAfterHits[boss->hits]) / SPEED_TENTHS;
    ball->qSpeedY = (sPipeMouths[pipe][3] * sSpeedAfterHits[boss->hits]) / SPEED_TENTHS;

    if (ball->qOffsetX >= ARENA_FACE_RIGHT_X) {
      s->frameFlags &= ~SPRITE_FLAG_X_FLIP;
    } else {
      s->frameFlags |= SPRITE_FLAG_X_FLIP;
    }

    ball->comeOut = 0;
    gCurTask->main = CODE(Task_803020C);
  }
}

/** Task_803020C, 0x080301DC: the spiked ball flying across the arena, back to waiting once it's outside it, hurting
 *  the players it meets, and drawn. */
void Task_803020C(void) {
  s16 worldX, worldY;
  struct EggBallSpikeBall *ball = TASK_DATA(gCurTask);
  struct EggBall *boss = TASK_DATA(TASK_PARENT(gCurTask));
  struct EggBallSpikeBall *ball2 = ball;
  struct MapEntity *me = boss->base.me;

  ball2->qOffsetX += ball2->qSpeedX;
  ball2->qOffsetY += ball2->qSpeedY;

  if ((((u32)ball->qOffsetX - ARENA_LEFT > ARENA_WIDTH) || (ball->qOffsetY < ARENA_TOP))
      || (ball->qOffsetY > ARENA_BOTTOM)) {
    gCurTask->main = CODE(Task_8030120);
  }
  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(ball->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(ball->qOffsetY);
  UpdateSpriteAnimation(&ball2->s);

  SpikeBallAgainstPlayers(worldX, worldY);

  ball2->s.x = worldX - gStageCamera.x;
  ball2->s.y = worldY - gStageCamera.y;
  DisplaySprite(&ball2->s);
}

/** Task_8030364, 0x08030334: the spiked ball once the car is beaten: thrown towards the middle of the screen, and
 *  up if it was still, or faster the way it was going, its fall begun in the same frame. */
void Task_8030364(void) {
  struct EggBallSpikeBall *ball = TASK_DATA(gCurTask);
  struct Sprite *s = &ball->s;
  struct EggBall *boss = TASK_DATA(TASK_PARENT(gCurTask));
  struct MapEntity *me = boss->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(ball->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(ball->qOffsetY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (worldX < gStageCamera.x + DISPLAY_CENTER_X) {
    ball->qSpeedX = +SPIKE_BALL_THROW_X;
  } else {
    ball->qSpeedX = -SPIKE_BALL_THROW_X;
  }

  if (ball->qSpeedY == 0) {
    ball->qSpeedY = SPIKE_BALL_THROW_Y;
  } else if (ball->qSpeedY < 0) {
    ball->qSpeedY += -SPIKE_BALL_PUSH_Y;
  } else {
    ball->qSpeedY += +SPIKE_BALL_PUSH_Y;
  }

  ball->timer = 0;

  gCurTask->main = CODE(Task_8030414);
  CALL(gCurTask->main)();
}

/** Task_8030414, 0x080303E4: a frame of the beaten spiked ball falling for three seconds, then gone: on the ground
 *  it bounces a quarter as high, a puff of smoke comes off it every eighth frame, and it's drawn. */
void Task_8030414(void) {
  struct EggBallSpikeBall *ball = TASK_DATA(gCurTask);
  struct Sprite *s = &ball->s;
  struct EggBall *boss = TASK_DATA(TASK_PARENT(gCurTask));
  struct MapEntity *me = boss->base.me;
  s16 worldX, worldY;

  if (ball->timer++ > SPIKE_BALL_FRAMES) {
    TaskDestroy(gCurTask);
    return;
  }

  ball->qSpeedY += SPIKE_BALL_GRAVITY;
  ball->qOffsetX += ball->qSpeedX;
  ball->qOffsetY += ball->qSpeedY;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(ball->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(ball->qOffsetY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (ball->qSpeedY > 0) {
    s32 res = sa2__sub_801F100(worldY + BEATEN_GROUND_BELOW, worldX, 1, 8, CODE(sa2__sub_801EC3C));

    if (res < 0) {
      ball->qOffsetY += Q(res);
      ball->qSpeedY = (ball->qSpeedY >> 2) - ball->qSpeedY;
    }
  }

  if ((ball->timer & 7) == 0) {
    s32 rnd;
    THROW_SMOKE(worldX, worldY);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_PipeExtend, 0x08030570: a pipe sliding back to where it rests, a pixel a frame each way, or, once the car
 *  is beaten, sliding out a sixteenth of its reach a frame until it's all the way out and gone; the first of each
 *  pair is solid to the players, and each is drawn. */
void Task_PipeExtend(void) {
  struct Sprite *s;
  s16 worldX, worldY;
  s16 reachX;
  s16 reachY;
  struct MapEntity *me;
  struct EggBallPipe *pipe = TASK_DATA(gCurTask);
  struct EggBall *boss = pipe->boss;

  s = &pipe->s;
  me = pipe->base.me;

  if (boss->hits > BALL_LAST_HITS - 1) {
    reachX = sPipeReach[pipe->index][0];
    reachY = sPipeReach[pipe->index][1];
    pipe->reachX += reachX >> 4;
    pipe->reachY += (reachY >> 4);
    if ((pipe->reachX == reachX) && (pipe->reachY == (s16)reachY)) {
      TaskDestroy(gCurTask);
      return;
    }
  } else {
    if (pipe->reachX < 0) {
      pipe->reachX++;
    }
    if (pipe->reachX > 0) {
      pipe->reachX--;
    }

    if (pipe->reachY < 0) {
      pipe->reachY++;
    }
    if (pipe->reachY > 0) {
      pipe->reachY--;
    }
  }

  worldX = TO_WORLD_POS(pipe->base.meX, pipe->base.regionX) + pipe->restX + pipe->reachX;
  worldY = TO_WORLD_POS(me->y, pipe->base.regionY) + pipe->restY + pipe->reachY;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  if (!(PIPE_NOT_SOLID & pipe->index)) {
    sub_80096B0(s, worldX, worldY, &gStagePlayer);
    if (gNumSingleplayerCharacters == 2) {
      sub_80096B0(s, worldX, worldY, &gStagePartner);
    }
  }
  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** sub_8030778, 0x08030748: the spiked ball at a place against each character alive, and Eggman's laugh at one it
 *  hurt. */
void sub_8030778(s16 worldX, s16 worldY) {
  struct EggBallSpikeBall *ball = TASK_DATA(gCurTask);
  struct Sprite *s = &ball->s;
  u32 collPlayer, collPartner;

  collPlayer = sub_800BF10(s, worldX, worldY, &gStagePlayer);
  if (gNumSingleplayerCharacters == 2) {
    collPartner = sub_800BF10(s, worldX, worldY, &gStagePartner);
  } else {
    collPartner = 0;
  }

  if ((collPlayer == HIT_PLAYER) || (collPartner == HIT_PLAYER)) {
    struct EggBall *boss = TASK_DATA(TASK_PARENT(gCurTask));
    struct Sprite *s2 = &boss->s2;

    s2->variant = EGGMAN_LAUGHING;
    s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    s2->prevVariant = -1;
  }
}

/** sub_8030814, 0x080307E4: Eggman's look back to sitting once his laugh or his wince has ended. */
void sub_8030814(void) {
  ResetEggmanLook();
}

/** sub_8030850, 0x08030820: Eggman put where the car is. */
void sub_8030850(void) {
  PlaceEggman();
}

/** sub_8030870, 0x08030840: the car's sprite put on the screen where the car is in the stage. */
void sub_8030870(s16 worldX, s16 worldY) {
  PlaceCar(worldX, worldY);
}
