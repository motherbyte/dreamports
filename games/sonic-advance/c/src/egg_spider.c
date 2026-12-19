// The Egg Spider, Ice Mountain Zone's boss at the end of act 2: Eggman in a spider that walks along the arena's
// ceiling. It walks in while the camera pans up and Eggman laughs, then walks to one of nine places picked by
// chance, stops, and stamps, shaking the screen and dropping icicles from the ceiling, more often with each hit it
// takes. The icicles fall slowly under the water, where the players can stand on them. Beaten, it falls apart and
// drops to the floor shedding nuts and bolts, the water goes down a screen, and Eggman flies off.
// Sources: SAT-R/sa1 at fdd8956, src/game/enemies/boss_4_egg_spider.c.
#include "core.h"
#include "bosses.h"
#include "bosses_shared.h"
#include "boss_collision.h"
#include "egg_spider.h"
#include "malloc.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "stage_player_extras.h"
#include "task.h"
#include "extra_hooks.h"

int Div(int num, int denom);
void StageWaterPaletteUpdate(void);
s32 sa2__sub_801F100(s32 p0, s32 p1, s32 layer, s32 p3, void *func);
s32 sa2__sub_801EC3C(s32 p0, s32 p1, s32 p2, u8 *p3);

// the spider, Eggman in it, the spider beaten, the pieces thrown off it, and the icicles: their sprites, and the
// tiles each takes; the icicles share a fixed slot their tiles are loaded into
#define ANIM_EGG_SPIDER 628
#define TILES_EGG_SPIDER 64
#define ANIM_EGG_SPIDER_EGGMAN 629
#define TILES_EGG_SPIDER_EGGMAN 8
#define ANIM_EGG_SPIDER_BEATEN 626
#define ANIM_EGG_SPIDER_PIECE 627
#define TILES_EGG_SPIDER_BODY_PIECE 16
#define TILES_EGG_SPIDER_LEG 12
#define ANIM_ICICLE 630
#define ICICLE_DEST ((void *)(OBJ_VRAM0 + 0x2720))
// the spider's looks: walking, stamping, and standing still
#define SPIDER_WALKING 0
#define SPIDER_STAMPING 1
#define SPIDER_STILL 2
// the pieces thrown off it: its body, and a leg
#define PIECE_BODY 0
#define PIECE_LEG 1
// Eggman's looks: sitting, laughing, and hit
#define EGGMAN_SITTING 0
#define EGGMAN_LAUGHING 1
#define EGGMAN_HIT 2
// the screen's width
#define DISPLAY_WIDTH 240
// more than one console linked
#define IS_MULTI_PLAYER (gGameMode > 1)
// the difficulty the game starts with, and the hits a harder game starts the spider with
#define DIFFICULTY_NORMAL 0
#define SPIDER_HARD_HITS 2
// the hits from which it's beaten
#define SPIDER_LAST_HITS 8
// the frames it can't be hit again after a hit, flashing white on every other pair of them
#define SPIDER_SAFE_FRAMES 120
// where it starts from its entity, right and down, in 256ths of a pixel, the frames before it walks in, how fast it
// walks, and where it stops walking in, left of its entity
#define SPIDER_START_X (48 * 0x100)
#define SPIDER_START_Y (16 * 0x100)
#define SPIDER_START_WAIT 120
#define SPIDER_WALK_SPEED 0x100
#define SPIDER_ARRIVE_X (-120 * 0x100)
// how far up the camera pans for the fight, a pixel a frame
#define FIGHT_CAMERA_SHIFT (-96)
// the frames it waits once it has walked in and after Eggman's laugh, before a walk, before it stamps, and while it
// stamps; and the frames after a stamp in which it walks again instead
#define SPIDER_WAIT 60
#define SPIDER_REST 30
#define SPIDER_STAMP_FRAMES 120
#define SPIDER_CALM_FRAMES 120
// how many places it can walk to, and how many further on one it's at already gives the one it walks to instead
#define STOPS 9
#define STOP_INSTEAD 5
// how it shakes the screen when it stamps: how hard, how fast that fades, how many shakes, for how many frames
#define STAMP_SHAKE_STRENGTH 0x400
#define STAMP_SHAKE_FADE 0
#define STAMP_SHAKE_SHAKES 0x100
#define STAMP_SHAKE_FRAMES 120
#define STAMP_SHAKE_FLAGS 0x80
// the sound of the spider hit, of it blowing up, and of an icicle falling
#define SE_BOSS_HIT 143
#define SE_EXPLOSION 144
#define SE_ICICLE 145
// a player who has lost a life, one standing on something, and one whose buttons aren't read
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_STOOD_ON_OBJ 8
#define MOVESTATE_IGNORE_INPUT 0x200000
// Knuckles, his two looks while he floats in the water, and the down button held for him then
#define CHARACTER_KNUCKLES 2
#define KNUCKLES_ANIM_FLOAT 269
#define KNUCKLES_ANIM_FLOAT_START 207
#define DPAD_DOWN 0x80
// the player's look while he waits for the boss, and its variant, in which his buttons are let go
#define PLAYER_ANIM_BOSS_WAIT 0xD1
#define PLAYER_VARIANT_BOSS_WAIT 2
// the buttons the player has set to jump and to attack
#define BUTTON_JUMP gUnknown_030060E0[0]
#define BUTTON_ATTACK gUnknown_030060E0[1]
// the rings a hurt player drops bounce off the ceiling too in this arena
#define RINGS_SCATTER_CEILINGS 1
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
// the window's outside while the spider flashes, and the blend that whitens what's in it
#define WINOUT_FLASH 0x3F1F
#define BLDCNT_FLASH 0xBF
#define BLDY_FLASH 0x10
// the beaten spider: the pieces thrown off it, how fast across, in 256ths of a pixel, how fast they turn, the
// frames they last, and how far from its middle the legs come off
#define BODY_THROW_X 0x100
#define LEG_THROW_X 0x400
#define PIECE_SPIN 0x80
#define LEG_SPIN_BACK 0x380
#define PIECE_FRAMES 60
#define LEG_OFFSET 16
#define SCALE_1 0x100
// how much faster it falls each frame, in 256ths of a pixel, how far under its middle the ground is looked for, the
// frames before it may land, the frames it rests before Eggman flies off, and how far under it he does
#define BEATEN_GRAVITY 2
#define BEATEN_GROUND_BELOW 56
#define BEATEN_FALL_FRAMES 120
#define BEATEN_FRAMES 300
#define EGGMOBILE_BELOW 40
// how far the water goes down once it's beaten
#define BEATEN_WATER_DOWN DISPLAY_HEIGHT
// the spider's points, and the points a life is given for
#define SPIDER_SCORE 1000
#define SCORE_PER_LIFE 50000
#define gLevelScore gUnknown_03005030
#define gNumLives gUnknown_03005024
// how far under it its nuts and bolts and its smoke come from, how many kinds there are, and how they fly
#define BEATEN_DEBRIS_BELOW 32
#define NUTS_AND_BOLTS_KINDS 8
#define BOLTS_GRAVITY 5
#define BOLTS_BOUNCE 32
// an icicle: how far left of the entity the leftmost is, the steps it may be further left in and their size, how
// far above the entity it starts, in 256ths of a pixel, the least it speeds up by a frame and by how much more by
// chance, how far above its middle its top meets the water, the fraction it falls at under the water, how far down
// it's gone, and how far down it stops carrying a player
#define ICICLE_LEFT 10
#define ICICLE_STEPS 0xF
#define ICICLE_STEP 20
#define ICICLE_START_Y (-32 * 0x100)
#define ICICLE_GRAVITY 10
#define ICICLE_GRAVITY_MORE 0xF
#define ICICLE_TOP 17
#define ICICLE_WATER_DIVISOR 8
#define ICICLE_GONE_Y (208 * 0x100)
#define ICICLE_LET_GO_Y (196 * 0x100)
#define ICICLE_PRIORITY 0x2200

#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)
extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])
// a number of pixels in 256ths, and a number in 256ths in whole pixels
#define Q(n) ((s32)((n) * 256))
#define I(n) ((n) >> 8)
/** The task that made the running one. */
#define TASK_PARENT(t) TASK_AT((t)->parent)
/** No task's data: what TASK_DATA gives for a task at offset 0. */
#define TASK_DATA_NONE ((void *)IWRAM_START)

// the frames between icicles while it stamps, by the hits it has taken
extern const s16 gEggSpiderIcicleRates[SPIDER_LAST_HITS + 1];
// the places it walks to, left of its entity, in pixels
extern const s16 gEggSpiderStops[STOPS];
// how far higher Eggman sits for each frame of the spider's walk, by the frame's first entry in the sprites' list
extern const s16 gEggSpiderEggmanRise[];

// the nuts and bolts that fly off a beaten boss: each kind's sprite, its variant, and the tiles it takes
extern const u16 gUnknown_080B8424[NUTS_AND_BOLTS_KINDS];
extern const u8 gUnknown_080B8434[NUTS_AND_BOLTS_KINDS];
extern const u8 gUnknown_080B843C[NUTS_AND_BOLTS_KINDS];
#define sNutsAndBoltsAnims gUnknown_080B8424
#define sNutsAndBoltsVariants gUnknown_080B8434
#define sNutsAndBoltsTiles gUnknown_080B843C

/** The spider's task: its entity, the spider's sprite and Eggman's, how far it is from its entity and how fast it
 *  moves, in 256ths of a pixel, the place it walks to, the frames it waits, the hits it has taken, the frames it
 *  flashes, how fast it falls once beaten, the frames after a stamp in which it walks again, and its step. */
struct EggSpider {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Sprite s2;
  /* 0x6C */ s32 qOffsetX;
  /* 0x70 */ s32 qOffsetY;
  /* 0x74 */ s32 qSpeedX;
  /* 0x78 */ s32 qSpeedY;
  /* 0x7C */ s32 unk7C;
  /* 0x80 */ s32 qTargetX;
  /* 0x84 */ u16 timer;
  /* 0x86 */ s8 hits;
  /* 0x87 */ s8 flashFrames;
  /* 0x88 */ s16 qFallSpeed;
  /* 0x8A */ u16 calmFrames;
  /* 0x8C */ u8 step;
};

/** An icicle: its sprite, the boss's entity's place, in pixels, how far from there it is, in 256ths of a pixel, how
 *  fast it falls and how much faster each frame. */
struct IciclePlatform {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ u8 filler30[0x14];
  /* 0x44 */ s16 worldX;
  /* 0x46 */ s16 worldY;
  /* 0x48 */ u8 filler48[4];
  /* 0x4C */ s32 qOffsetX;
  /* 0x50 */ s32 qOffsetY;
  /* 0x54 */ s32 qSpeed;
  /* 0x58 */ s32 qGravity;
  /* 0x5C */ u8 filler5C[0xC];
};

/** How a sprite is turned, stretched and placed, as TransformSprite takes it. */
struct EggSpiderTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  // the original's compiler rounds a struct up to four bytes
  /* 0x0A */ u16 fillerA;
};

/** A piece thrown off a beaten boss: its sprite, how it's turned, where it is and how it moves. */
struct EggSpiderPiece {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct EggSpiderTransform transform;
  /* 0x3C */ s16 unk3C;
  /* 0x3E */ s16 unk3E;
  /* 0x40 */ u16 unk40;
  /* 0x42 */ s16 unk42;
  /* 0x44 */ s16 qUnk44;
  /* 0x46 */ s16 qUnk46;
  /* 0x48 */ s16 unk48;
};

/** Eggman's look back to sitting once his laugh or his wince has ended. */
static inline void ResetEggmanLook(void) {
  struct EggSpider *boss = TASK_DATA(gCurTask);
  struct Sprite *s2 = &boss->s2;

  if ((s2->variant != EGGMAN_SITTING) && (s2->frameFlags & SPRITE_FLAG_ANIM_OVER)) {
    s2->variant = EGGMAN_SITTING;
    s2->prevVariant = 0xFF;
  }
}

/** Eggman put where the spider is, higher or lower with each frame of its walk. */
static inline void PlaceEggman(void) {
  struct EggSpider *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;

  s2->x = s->x;
  s2->y = s->y;

  if (s->graphics.anim == ANIM_EGG_SPIDER) {
    const struct SpriteDimensions *dimensions = s->dimensions;

    s2->y -= gEggSpiderEggmanRise[(s8)dimensions->oamIndex];
  }
}

/** The spider's sprite put on the screen where the spider is in the stage. */
static inline void PlaceSpider(s16 worldX, s16 worldY) {
  struct EggSpider *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
}

/** sub_80308A4, 0x08030874: the spider at a place against each character alive, unless it's flashing: its flash
 *  put away, then a hit counted, with the flash and Eggman's wince, or Eggman's laugh at a player it hurt. */
void sub_80308A4(s16 worldX, s16 worldY) {
  struct Sprite *s;
  struct Sprite *s2;
  u32 collPlayer;
  u32 collPartner;
  struct EggSpider *boss = TASK_DATA(gCurTask);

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
      boss->flashFrames = SPIDER_SAFE_FRAMES;
      boss->s2.variant = EGGMAN_HIT;
      s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
      m4aSongNumStart(SE_BOSS_HIT);
    } else if ((collPlayer == HIT_PLAYER) || (collPartner == HIT_PLAYER)) {
      boss->s2.variant = EGGMAN_LAUGHING;
      s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    }
  }
}

/** sub_80309CC, 0x0803099C: the spider and Eggman drawn, the spider white on every other pair of frames of its
 *  flash while the player is alive. */
void sub_80309CC(void) {
  struct EggSpider *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;

  if (boss->flashFrames != 0) {
    if ((--boss->flashFrames > 0) && !(boss->flashFrames & 2) && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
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

/** CreateEntity_EggSpider, 0x08030A30: the spider for its entity at the end of act 2, in a one-player game only:
 *  its task, and a task keeping the colours under the water, the spider 48 pixels right of its entity and 16 down,
 *  two hits taken already in a harder game, its sprite and Eggman's, the camera kept to the arena left of the
 *  entity, the player stopped with his buttons let go, Knuckles floating in the water holding down, and the
 *  rings a hurt player drops bouncing off the ceiling. */
void CreateEntity_EggSpider(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct EggSpider *boss;
  struct Sprite *s;
  struct Sprite *s2;

  if (IS_MULTI_PLAYER) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  t = TaskCreate(CODE(Task_EggSpiderInit), sizeof(struct EggSpider), 0x2000, 0, CODE(TaskDestructor_8031CB4));
  TaskCreate(CODE(StageWaterPaletteUpdate), 0, 0xFFFD, 0, NULL);

  boss = TASK_DATA(t);
  s = &boss->s;
  boss->base.regionX = regionX;
  boss->base.regionY = regionY;
  boss->base.me = me;
  boss->base.meX = me->x;
  boss->base.id = id;
  boss->timer = SPIDER_START_WAIT;
  boss->flashFrames = 0;
  boss->calmFrames = 0;
  boss->step = 0;
  boss->qOffsetX = SPIDER_START_X;
  boss->qOffsetY = SPIDER_START_Y;
  boss->qSpeedX = 0;
  boss->qSpeedY = 0;

  if (gLoadedSaveGame.difficultyLevel != DIFFICULTY_NORMAL) {
    boss->hits = SPIDER_HARD_HITS;
  } else {
    boss->hits = 0;
  }

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  s->graphics.dest = VramMalloc(TILES_EGG_SPIDER);
  s->oamFlags = SPRITE_OAM_ORDER(22);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_EGG_SPIDER;
  s->variant = SPIDER_STILL;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  s2 = &boss->s2;
  s2->x = TO_WORLD_POS(me->x, regionX);
  s2->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s2->graphics.dest = VramMalloc(TILES_EGG_SPIDER_EGGMAN);
  s2->oamFlags = SPRITE_OAM_ORDER(21);
  s2->graphics.size = 0;
  s2->graphics.anim = ANIM_EGG_SPIDER_EGGMAN;
  s2->variant = EGGMAN_SITTING;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant = -1;
  s2->animSpeed = SPRITE_ANIM_SPEED_1;
  s2->palId = 0;
  s2->hitboxes[0].index = -1;
  s2->frameFlags = SPRITE_PRIORITY(2);

  Bosses_SetCamBounds(s->y, s->y + (DISPLAY_HEIGHT + 32), s->x - (DISPLAY_WIDTH + 80), s->x);

  gStagePlayer.speedGroundX = 0;
  gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;

  if ((gStagePlayer.character == CHARACTER_KNUCKLES)
      && ((gStagePlayer.anim == KNUCKLES_ANIM_FLOAT) || (gStagePlayer.anim == KNUCKLES_ANIM_FLOAT_START))) {
    gStagePlayer.unk38 = DPAD_DOWN;
  } else {
    gStagePlayer.unk38 = 0;
  }

  if (gRingsScatterTask != NULL) {
    struct RingsScatter *scatter = TASK_DATA(gRingsScatterTask);
    scatter->unk336 |= RINGS_SCATTER_CEILINGS;
  }
}

/** Task_EggSpiderInit, 0x08030C74: the spider waiting two seconds, the boss's song, then walking in left a pixel a
 *  frame until it's 120 pixels left of its entity, while the camera pans up 96 pixels; a second's wait, Eggman's
 *  laugh, a second more, and the fight begins, the camera back and the player's buttons read again. */
void Task_EggSpiderInit(void) {
  struct Sprite *s;
  struct Sprite *s2;
  struct EggSpider *boss = TASK_DATA(gCurTask);
  struct MapEntity *me;
  s16 worldX, worldY;

  s = &boss->s;
  s2 = &boss->s2;
  me = boss->base.me;
  boss->qOffsetX += boss->qSpeedX;
  boss->qOffsetY += boss->qSpeedY;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  PlaceSpider(worldX, worldY);

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  PlaceEggman();
  sub_80309CC();

  switch (boss->step) {
    case 0: {
      if (--boss->timer == 0) {
        gMusicRequest = MUSIC_REQUEST_BOSS;
        s->variant = SPIDER_WALKING;
        boss->qSpeedX = -SPIDER_WALK_SPEED;
        boss->step++;
      }
      if ((gStagePlayer.anim == PLAYER_ANIM_BOSS_WAIT) && ((u16)gStagePlayer.variant == PLAYER_VARIANT_BOSS_WAIT)) {
        gStagePlayer.unk38 = 0;
        return;
      }
    } break;

    case 1: {
      if (boss->qOffsetX <= SPIDER_ARRIVE_X) {
        s->variant = SPIDER_STILL;
        boss->qOffsetX = SPIDER_ARRIVE_X;
        boss->qSpeedX = 0;
        boss->timer = SPIDER_WAIT;
        boss->step++;
      }

      if (gStageCamera.unkE != FIGHT_CAMERA_SHIFT) {
        gStageCamera.unkE--;
        return;
      }
    } break;

    case 2: {
      if (--boss->timer == 0) {
        s2->variant = EGGMAN_LAUGHING;
        boss->step++;
        return;
      }
    } break;

    case 3: {
      if (s2->frameFlags & SPRITE_FLAG_ANIM_OVER) {
        s2->variant = EGGMAN_SITTING;
        boss->timer = SPIDER_WAIT;
        boss->step++;
      }
    } break;

    case 4: {
      if (--boss->timer == 0) {
        gStageCamera.unkE = 0;
        gStagePlayer.moveState &= ~MOVESTATE_IGNORE_INPUT;
        gStagePlayer.unk38 |= BUTTON_JUMP | BUTTON_ATTACK;
        boss->step = 0;
        boss->timer = SPIDER_REST;
        gCurTask->main = CODE(sub_8030EE4);
      }
    } break;
  }
}

/** sub_8030EE4, 0x08030EB4: a frame of the fight: the spider checked against the players, and blown up at its
 *  eighth hit; otherwise drawn with Eggman on it. Resting, it picks one of the nine places by chance, the next but
 *  four if it's there already, and walks to it a pixel a frame; there it stands half a second, and stamps for two
 *  seconds, shaking the screen and dropping icicles, unless it stamped not long ago, when it walks again. */
void sub_8030EE4(void) {
  s32 arrived;
  struct Sprite *s;
  struct Sprite *s2;
  s32 stop;
  struct EggSpider *boss;
  struct MapEntity *me;
  s16 worldX, worldY;

  arrived = 0;
  boss = TASK_DATA(gCurTask);
  s = &boss->s;
  s2 = &boss->s2;
  me = boss->base.me;
  boss->qOffsetX += boss->qSpeedX;
  boss->qOffsetY += boss->qSpeedY;
  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  sub_80308A4(worldX, worldY);
  if (boss->hits >= SPIDER_LAST_HITS) {
    sub_80311D4();
    return;
  }

  PlaceSpider(worldX, worldY);

  ResetEggmanLook();

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  PlaceEggman();

  sub_80309CC();

  if (boss->calmFrames != 0) {
    boss->calmFrames--;
  }

  switch (boss->step) {
    case 0: {
      if (--boss->timer != 0) {
        return;
      }
      s->variant = SPIDER_WALKING;
      stop = (u32)PseudoRandom32() % (u32)STOPS;
      boss->qTargetX = Q(gEggSpiderStops[stop]);
      if (boss->qOffsetX == boss->qTargetX) {
        boss->qTargetX = Q(gEggSpiderStops[(stop + STOP_INSTEAD) % STOPS]);
      }
      if (boss->qOffsetX <= boss->qTargetX) {
        boss->qSpeedX = +SPIDER_WALK_SPEED;
        boss->step = 1;
      } else {
        boss->qSpeedX = -SPIDER_WALK_SPEED;
        boss->step = 1;
      }
    } break;

    case 1: {
      if (boss->qSpeedX > 0) {
        if (boss->qOffsetX > boss->qTargetX) {
          arrived = 1;
        }
      } else {
        if (boss->qOffsetX < boss->qTargetX) {
          arrived = (u8)-1;
        }
      }

      if (arrived != 0) {
        boss->qOffsetX = boss->qTargetX;
        boss->qSpeedX = 0;
        boss->timer = SPIDER_REST;
        boss->step = 2;
        s->variant = SPIDER_STILL;
      }
    } break;

    case 2: {
      if (--boss->timer == 0) {
        if (boss->calmFrames != 0) {
          boss->timer = SPIDER_REST;
          boss->step = 0;
        } else {
          boss->timer = SPIDER_STAMP_FRAMES;
          boss->step = 3;
          s->variant = SPIDER_STAMPING;

          if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
            CreateScreenShake(STAMP_SHAKE_STRENGTH, STAMP_SHAKE_FADE, STAMP_SHAKE_SHAKES, STAMP_SHAKE_FRAMES,
                              STAMP_SHAKE_FLAGS);
          }
        }
      }
    } break;

    case 3: {
      if (--boss->timer == 0) {
        boss->timer = SPIDER_REST;
        boss->step = 0;
        boss->calmFrames = SPIDER_CALM_FRAMES;
        s->variant = SPIDER_STILL;
      } else if (((boss->timer % gEggSpiderIcicleRates[boss->hits]) == 0)
                 && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
        CreateIciclePlatform(boss);
        m4aSongNumStart(SE_ICICLE);
      }
    } break;
  }
}

/** A piece thrown off the beaten spider from a place, turning, towards where it faces or away when `away`. */
#define THROW_PIECE(worldX, worldY, tiles, variant, throwX, spin, away)                     \
  {                                                                                       \
    piece = TASK_DATA(sub_80168F0(worldX, worldY, tiles, ANIM_EGG_SPIDER_PIECE, variant));  \
    piece->qUnk46 = 0;                                                                    \
    piece->unk48 = 0;                                                                     \
    piece->unk42 = (spin);                                                                \
                                                                                          \
    if (away) {                                                                           \
      piece->s.frameFlags |= SPRITE_FLAG_X_FLIP;                                          \
    }                                                                                     \
    if (s->frameFlags & SPRITE_FLAG_X_FLIP) {                                             \
      piece->transform.scaleX = -SCALE_1;                                                 \
      piece->qUnk44 = (away) ? -(throwX) : +(throwX);                                     \
    } else {                                                                              \
      piece->qUnk44 = (away) ? +(throwX) : -(throwX);                                     \
    }                                                                                     \
                                                                                          \
    piece->unk40 = PIECE_FRAMES;                                                          \
  }

/** sub_80311D4, 0x080311A4: the spider beaten: Eggman winces, a sound, the spider's body shown without its legs,
 *  its body and two legs thrown off, the camera kept to the screen across and panned to the arena's floor, the
 *  water down a screen, the spider's points counted, and its fall begun in the same frame. */
void sub_80311D4(void) {
  struct EggSpiderPiece *piece;
  s16 worldX, worldY;

  struct EggSpider *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);
  s2->variant = EGGMAN_HIT;
  boss->qFallSpeed = 0;
  m4aSongNumStart(SE_EXPLOSION);
  boss->timer = 0;
  s->graphics.anim = ANIM_EGG_SPIDER_BEATEN;
  s->variant = 0;
  s->prevVariant = 0xFF;

  THROW_PIECE(worldX, worldY, TILES_EGG_SPIDER_BODY_PIECE, PIECE_BODY, BODY_THROW_X, PIECE_SPIN, 0);
  THROW_PIECE(worldX + LEG_OFFSET, worldY + LEG_OFFSET, TILES_EGG_SPIDER_LEG, PIECE_LEG, LEG_THROW_X, PIECE_SPIN, 0);
  THROW_PIECE(worldX - LEG_OFFSET, worldY + LEG_OFFSET, TILES_EGG_SPIDER_LEG, PIECE_LEG, LEG_THROW_X, LEG_SPIN_BACK,
              1);

  gStageCamera.minX = gStageCamera.x;
  gStageCamera.maxX = gStageCamera.x + DISPLAY_WIDTH;

  // the camera's top and bottom kept while the pan starts, in the place the spider's was: the original's compiler
  // kept them there
  worldX = gStageCamera.minY;
  worldY = gStageCamera.maxY;
  CreatePreBossCameraPan(gStageCamera.maxY - DISPLAY_HEIGHT, gStageCamera.maxY);
  gStageCamera.minY = worldX;
  gStageCamera.maxY = worldY;
#ifndef MATCHING
  // the widescreen view's arena with them: across the screen, and the screen above the arena's floor the camera
  // pans to (eggspider.js)
  // (declared where it's called, so the file's other twins are built as they were)
  void sa_wide_arena(int min_x, int max_x, int min_y, int max_y);
  sa_wide_arena(gStageCamera.minX, gStageCamera.maxX, worldY - DISPLAY_HEIGHT, worldY);
#endif

  gStageWater.targetWaterLevel += BEATEN_WATER_DOWN;

  {
    s32 before = gLevelScore;
    gLevelScore += SPIDER_SCORE;
    if (Div(gLevelScore, SCORE_PER_LIFE) != Div(before, SCORE_PER_LIFE) && gGameMode == 0) {
#ifndef MATCHING
      // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js addScore)
      if (sa_fixes_on()) gNumLives = sa_fixes_life_more(gNumLives); else
#endif
      gNumLives++;
    }
  }

  Task_8031480();
  gCurTask->main = CODE(Task_8031480);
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
    bolts->qUnk3E = BOLTS_GRAVITY;                                                                      \
    bolts->qUnk40 = BOLTS_BOUNCE;                                                                       \
    rndTheta = PseudoRandom32();                                                                        \
    bolts->qUnk3A = (-(SIN(rndTheta & 0x1FF) * 0x600)) >> 0xE;                                          \
    bolts->qUnk38 = (-(COS(rndTheta & 0x1FF) * 0x600)) >> 0xE;                                          \
                                                                                                        \
    rnd = PseudoRandom32();                                                                             \
    sub_8017540(Q((worldX + (0x3F & rnd)) - 32),                                                        \
                Q(worldY + BEATEN_DEBRIS_BELOW - ((rnd & 0x3F0000) >> 0x10)));                          \
  }

/** Task_8031480, 0x08031450: a frame of the beaten spider falling faster and faster, until after two seconds it
 *  reaches the floor, and every eighth frame a nut or a bolt flies off it; its flash put away. */
void Task_8031480(void) {
  s32 res;

  struct EggSpider *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  s16 worldX, worldY;

  boss->qFallSpeed += BEATEN_GRAVITY;
  boss->qOffsetY += boss->qFallSpeed;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  res = sa2__sub_801F100(worldY + BEATEN_GROUND_BELOW, worldX, 1, 8, CODE(sa2__sub_801EC3C));

  if (boss->timer > BEATEN_FALL_FRAMES) {
    if (res < 0) {
      boss->qFallSpeed = 0;
      gCurTask->main = CODE(sub_803170C);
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

/** sub_803170C, 0x080316DC: a frame of the beaten spider on the floor, a nut or a bolt flying off it every eighth
 *  frame, until five seconds after its fall Eggman flies off in his own car, the capsule comes, the song changes,
 *  and the spider's task ends. */
void sub_803170C(void) {
  struct EggSpider *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gDispCnt &= ~DISPCNT_OBJWIN_ON;
    s->frameFlags &= ~SPRITE_FLAG_OBJ_MODE_MASK;
  }

  if (boss->timer++ > BEATEN_FRAMES) {
    CreatePostBossEggMobile(worldX, worldY + EGGMOBILE_BELOW);
    CreateBossCapsule(worldX, worldY);
    gMusicRequest = MUSIC_REQUEST_BOSS_BEATEN;

    TaskDestroy(gCurTask);
    return;
  }

  if ((boss->timer & 7) == 0) {
    THROW_NUT_OR_BOLT(worldX, worldY);
  }

  gWinRegs[5] = 0;
  gBldRegs.bldCnt = 0;
  gBldRegs.bldY = 0;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  PlaceEggman();
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);
}

/** CreateIciclePlatform, 0x08031968: an icicle dropped from the ceiling 32 pixels above the spider's entity, 10 to
 *  310 pixels left of it in steps of 20 by chance, speeding up its fall by 10 to 25 256ths of a pixel a frame, by
 *  chance too, its sprite in the icicles' fixed slot. */
void CreateIciclePlatform(struct EggSpider *boss) {
  struct IciclePlatform *icicle;
  struct Task *t;
  struct MapEntity *me;
  struct Sprite *s;
  u32 step;

  me = boss->base.me;
  t = TaskCreate(CODE(sub_8031AB4), sizeof(struct IciclePlatform), ICICLE_PRIORITY, 0, NULL);
  icicle = TASK_DATA(t);
  s = &icicle->s;
  icicle->worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX);
  icicle->worldY = TO_WORLD_POS(me->y, boss->base.regionY);

  step = (u32)PseudoRandom32() >> 1;
  step &= ICICLE_STEPS;
  icicle->qOffsetX = Q(-(step * ICICLE_STEP) - ICICLE_LEFT);
  icicle->qOffsetY = ICICLE_START_Y;
  icicle->qSpeed = 0;
  icicle->qGravity = ICICLE_GRAVITY;
  PseudoRandom32();
  icicle->qGravity = (PseudoRandom32() & ICICLE_GRAVITY_MORE) + ICICLE_GRAVITY;

  s->x = 0;
  s->y = 0;
  s->graphics.dest = ICICLE_DEST;
  s->oamFlags = SPRITE_OAM_ORDER(20);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_ICICLE;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
}

/** sub_8031AB4, 0x08031A84: a frame of an icicle falling faster and faster, an eighth as fast once its top is under
 *  the water unless the spider is beaten, gone once it's 208 pixels down; while the spider isn't beaten its point
 *  hurts the players, and under the water a player can stand on it and is carried down with it, a pixel a frame
 *  faster, until it's 196 pixels down. */
void sub_8031AB4(void) {
  s32 fall;
  struct EggSpider *boss;
  struct Sprite *s;
  s16 worldX, worldY;
  struct IciclePlatform *icicle;
  s32 inWater;

  inWater = 0;
  icicle = TASK_DATA(gCurTask);
  boss = TASK_DATA(TASK_PARENT(gCurTask));
  s = &icicle->s;
  if (((icicle->worldY + I(icicle->qOffsetY)) - ICICLE_TOP) < gStageWater.currentWaterLevel) {
    icicle->qSpeed += icicle->qGravity;
    icicle->qOffsetY += icicle->qSpeed;
    fall = icicle->qSpeed;
  } else {
    inWater = 1;
    if (boss->hits >= SPIDER_LAST_HITS) {
      icicle->qSpeed += icicle->qGravity;
    } else {
      icicle->qSpeed += icicle->qGravity / ICICLE_WATER_DIVISOR;
    }

    icicle->qOffsetY += icicle->qSpeed / ICICLE_WATER_DIVISOR;
    fall = icicle->qSpeed / ICICLE_WATER_DIVISOR;
  }

  if (icicle->qOffsetY > ICICLE_GONE_Y) {
    TaskDestroy(gCurTask);
    return;
  }

  worldX = icicle->worldX + I(icicle->qOffsetX);
  worldY = icicle->worldY + I(icicle->qOffsetY);
  UpdateSpriteAnimation(s);
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (((void *)boss != TASK_DATA_NONE) && (boss->hits < SPIDER_LAST_HITS)) {
    Coll_Player_Boss_Hitbox1((struct PlayerSprite2 *)s, worldX, worldY, &gStagePlayer);
    if (gNumSingleplayerCharacters == 2) {
      Coll_Player_Boss_Hitbox1((struct PlayerSprite2 *)s, worldX, worldY, &gStagePartner);
    }
  }
  if (inWater != 0) {
    Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePlayer);
  }

  if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePlayer.unk28 == (u32)s)) {
    if (icicle->qOffsetY > ICICLE_LET_GO_Y) {
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
    } else {
      gStagePlayer.y += Q(1) + fall;
    }
  }
  if (gNumSingleplayerCharacters == 2) {
    Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePartner);

    if ((gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePartner.unk28 == (u32)s)) {
      if (icicle->qOffsetY > ICICLE_LET_GO_Y) {
        gStagePartner.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      } else {
        gStagePartner.y += Q(1) + fall;
      }
    }
  }
  DisplaySprite(s);
}

/** TaskDestructor_8031CB4, 0x08031C84: the spider's tiles and Eggman's given back when its task ends. */
void TaskDestructor_8031CB4(struct Task *t) {
  struct EggSpider *boss = TASK_DATA(t);

  VramFree(boss->s.graphics.dest);
  VramFree(boss->s2.graphics.dest);
}

/** sub_8031CD0, 0x08031CA0: Eggman's look back to sitting once his laugh or his wince has ended. */
void sub_8031CD0(void) {
  ResetEggmanLook();
}

/** sub_8031D0C, 0x08031CDC: Eggman put where the spider is, higher or lower with each frame of its walk. */
void sub_8031D0C(void) {
  PlaceEggman();
}

/** sub_8031D54, 0x08031D24: the spider's sprite put on the screen where the spider is in the stage. */
void sub_8031D54(s16 worldX, s16 worldY) {
  PlaceSpider(worldX, worldY);
}
