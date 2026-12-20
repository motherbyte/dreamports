// The Egg Press, Secret Base Zone's boss at the end of act 2: Eggman on a press on a spring, which drops in, hops at
// the player and, once it has been hit four times, leaps off the screen now and then to land on them.
#include "core.h"
#include "bosses.h"
#include "bosses_shared.h"
#include "egg_press.h"
#include "malloc.h"
#include "save.h"
#include "sprite.h"
#include "stage.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "extra_hooks.h"

// the press, and Eggman on it: their sprites, and the tiles each takes
#define ANIM_EGG_PRESS 620
#define TILES_EGG_PRESS 54
#define ANIM_EGG_PRESS_EGGMAN 618
#define TILES_EGG_PRESS_EGGMAN 8
// the beaten press, with its spring gone, and the spring and the base that fly off it, with the tiles each takes
#define ANIM_EGG_PRESS_NO_SPRING 621
#define ANIM_EGG_PRESS_SPRING 619
#define ANIM_EGG_PRESS_BASE 617
#define TILES_EGG_PRESS_PIECE 8
// the press's looks: squashed, hopping, and landing from a leap
#define PRESS_SQUASHED 0
#define PRESS_HOPPING 1
#define PRESS_LANDING 2
// Eggman's looks: sitting, laughing at a hurt player, and hit
#define EGGMAN_SITTING 0
#define EGGMAN_LAUGHING 1
#define EGGMAN_HIT 2
// the screen's width
#define DISPLAY_WIDTH 240
// more than one console linked
#define IS_MULTI_PLAYER (gGameMode > 1)
// the difficulty the game starts with, and the hits a harder game starts the press with
#define DIFFICULTY_NORMAL 0
#define PRESS_HARD_HITS 2
// the hits after which it starts to leap, and those past which it's beaten
#define PRESS_LEAP_HITS 4
#define PRESS_LAST_HITS 7
// the frames it can't be hit again after a hit, and while more than these are left it flashes white
#define PRESS_SAFE_FRAMES 0x20
#define PRESS_FLASH_FRAMES 0x10
// the frames it waits before it drops in, and how far left of its entity and over it it starts
#define PRESS_DROP_WAIT 120
#define PRESS_DROP_X (-60 * 0x100)
#define PRESS_DROP_Y (-144 * 0x100)
// how fast it falls, in 256ths of a pixel a frame more each frame
#define PRESS_GRAVITY 32
// the frames it waits once it has landed, and when Eggman starts to laugh
#define PRESS_FIRST_WAIT 120
#define PRESS_LAUGH_AT 60
// how long a hop takes to get where the player was, in frames, how fast it goes up, in 256ths of a pixel a frame,
// and how fast that slows, before the press's speed after its hits is counted in
#define HOP_FRAMES 72
#define HOP_SPEED_Y -0x480
#define HOP_GRAVITY 0x20
// how fast it leaps up, in 256ths of a pixel a frame, and how high it is when it starts to follow the player
#define LEAP_SPEED_Y -0xA00
#define LEAP_FOLLOW_Y (-200 * 0x100)
// the frames it waits after a leap has landed
#define LEAP_WAIT 60
// a press's speed is in tenths, and the frames it waits after a hop, before its speed is counted in
#define SPEED_TENTHS 10
#define HOP_WAIT 300
// how far up the beaten press jumps, in 256ths of a pixel, how fast it then rises, and how much slower it gets a frame
#define BEATEN_JUMP (48 * 0x100)
#define BEATEN_THROW -0x200
#define BEATEN_GRAVITY 0x28
// how far below the beaten press Eggman sits
#define BEATEN_EGGMAN_BELOW 46
// how the spring and the base fly off: their speed up and across, in 256ths of a pixel a frame, how fast they turn,
// and the frames they last
#define PIECE_THROW_Y -0x200
#define PIECE_THROW_X 0x400
#define SPRING_SPIN 0x80
#define BASE_SPIN 0x180
#define PIECE_FRAMES 60
// how far under the press the base is
#define BASE_BELOW 32
// a scale of 1, in 256ths
#define SCALE_1 0x100
// the frames the beaten press stays before Eggman flies off, and how far over it his car starts
#define BEATEN_FRAMES 240
#define EGGMOBILE_ABOVE 4
// the points the press is worth, and the points a life is given for
#define PRESS_SCORE 1000
#define SCORE_PER_LIFE 50000
// the sounds of the press hit, landing, and blowing up
#define SE_BOSS_HIT 143
#define SE_EXPLOSION 144
#define SE_IMPACT 145
// a player in the air, and one who has lost a life
#define MOVESTATE_IN_AIR 2
#define MOVESTATE_DEAD 0x80
// a player's state, and a character's state, that count as on the ground even in the air, the first unless it's
// Amy's leap at its start
#define MOVESTATE_4000000 0x4000000
#define CHARSTATE_65 65
#define ANIM_AMY_LEAP 374
// how many characters the player's game has
#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)
// what the music's manager is asked next: the boss's song, and the stage's again once it's beaten
#define gMusicRequest gUnknown_03005040[1]
#define MUSIC_REQUEST_BOSS 0x10
#define MUSIC_REQUEST_BOSS_BEATEN 0x30
// what Coll_Player_Bosses_2_6 says: the player's attack hit the press, or the press hurt the player
#define HIT_ENEMY 1
#define HIT_PLAYER 2
// a sprite flipped left to right, drawn through the window for objects, both bits of how it's drawn, and one whose
// animation has ended
#define SPRITE_FLAG_X_FLIP 0x400
#define SPRITE_FLAG_OBJ_WINDOW 0x100
#define SPRITE_FLAG_OBJ_MODE_MASK 0x180
// the display's window for objects
#define DISPCNT_OBJWIN_ON 0x8000
// the window's outside while the press flashes, and the blend that whitens what's in it
#define WINOUT_FLASH 0x3F1F
#define BLDCNT_FLASH 0xBF
#define BLDY_FLASH 0x10
// how many kinds of nuts and bolts there are
#define NUTS_AND_BOLTS_KINDS 8
// the score, and the lives
#define gLevelScore gUnknown_03005030
#define gNumLives gUnknown_03005024

#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)

extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])
// a number in 256ths, and a number in 256ths in whole pixels
#define Q(n) ((s32)((n) * 256))
#define I(n) ((n) >> 8)

// how far over the press Eggman sits, by its frame's first entry in the sprites' list over 5
extern const s16 gUnknown_084A5CA0[];
#define sEggmanRaise gUnknown_084A5CA0
// the press's speed after each hit, in tenths
extern const s16 gUnknown_084A5CAC[];
#define sSpeedAfterHits gUnknown_084A5CAC
// each kind of nut or bolt: its sprite, the sprite's variant, and the tiles it takes
extern const u16 gUnknown_080B8424[NUTS_AND_BOLTS_KINDS];
extern const u8 gUnknown_080B8434[NUTS_AND_BOLTS_KINDS];
extern const u8 gUnknown_080B843C[NUTS_AND_BOLTS_KINDS];
#define sNutsAndBoltsAnims gUnknown_080B8424
#define sNutsAndBoltsVariants gUnknown_080B8434
#define sNutsAndBoltsTiles gUnknown_080B843C

/** The press's task: its entity, the press's sprite and Eggman's, how far it is from its entity and how fast it moves,
 *  in 256ths of a pixel, the frames it waits, the hits it has taken, the frames it flashes, and its leaps. */
struct EggPress {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Hitbox reserved[2];
  /* 0x4C */ struct Sprite s2;
  /* 0x7C */ struct Hitbox reserved2[3];
  /* 0x94 */ s32 qOffsetX;
  /* 0x98 */ s32 qOffsetY;
  /* 0x9C */ s32 qSpeedX;
  /* 0xA0 */ s32 qSpeedY;
  /* 0xA4 */ s32 qGravity;
  /* 0xA8 */ u16 unkA8;
  /* 0xAA */ s16 unkAA;
  /* 0xAC */ u16 timer;
  /* 0xAE */ s8 hits;
  /* 0xAF */ s8 flashFrames;
  /* 0xB0 */ s8 leaps;
  /* 0xB1 */ u8 unkB1;
  /* 0xB2 */ s16 qFallSpeed;
};

/** How a sprite is turned, stretched and placed, as TransformSprite takes it. */
struct EggPressTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  // the original's compiler rounds a struct up to four bytes
  /* 0x0A */ u16 fillerA;
};

/** A piece thrown off a beaten boss: its sprite, how it's turned, where it is and how it moves. */
struct EggPressPiece {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct EggPressTransform transform;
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
u32 Coll_DamagePlayer(struct StagePlayer *p);
int Div(int num, int denom);
void sub_802D748(s16 worldX, s16 worldY);
void sub_802D870(void);
void sub_802D908(void);
void sub_802E868(void);

/** Eggman's look back to sitting once his laugh or his wince has ended. */
static inline void ResetEggmanLook(void) {
  struct EggPress *boss = TASK_DATA(gCurTask);
  struct Sprite *s2 = &boss->s2;

  if ((s2->variant != EGGMAN_SITTING) && (s2->frameFlags & SPRITE_FLAG_ANIM_OVER)) {
    s2->variant = EGGMAN_SITTING;
    s2->prevVariant = 0xFF;
  }
}

/** The press's sprite put on the screen where the press is in the stage. */
static inline void PlacePress(s16 worldX, s16 worldY) {
  struct EggPress *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
}

/** sub_802D748, 0x0802D718: the press at a place against each character alive, unless it's flashing: its flash put
 *  away, then a hit counted, with the flash and Eggman's wince, and the leaps begun at the fourth, or Eggman's laugh
 *  at a player it hurt. */
void sub_802D748(s16 worldX, s16 worldY) {
  struct Sprite *s, *s2;
  u32 collPlayer;
  u32 collPartner;
  struct EggPress *boss = TASK_DATA(gCurTask);

  s = &boss->s;
  s->frameFlags &= ~SPRITE_FLAG_OBJ_MODE_MASK;

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gDispCnt &= ~DISPCNT_OBJWIN_ON;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }

  if (boss->flashFrames == 0) {
    collPlayer = Coll_Player_Bosses_2_6(&boss->s, worldX, worldY, &gStagePlayer);
    if (gNumSingleplayerCharacters == 2) {
      collPartner = Coll_Player_Bosses_2_6(&boss->s, worldX, worldY, &gStagePartner);
    } else {
      collPartner = 0;
    }

    s2 = &boss->s2;
    if ((collPlayer == HIT_ENEMY) || (collPartner == HIT_ENEMY)) {
      boss->hits++;
      boss->flashFrames = PRESS_SAFE_FRAMES;

      if (boss->hits == PRESS_LEAP_HITS) {
        boss->leaps = 1;
      }

      s2->variant = EGGMAN_HIT;
      s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
      m4aSongNumStart(SE_BOSS_HIT);
    } else if ((collPlayer == HIT_PLAYER) || (collPartner == HIT_PLAYER)) {
      s2->variant = EGGMAN_LAUGHING;
      s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    }
  }
}

/** sub_802D870, 0x0802D840: the press and Eggman drawn, the press white on every other pair of frames while more
 *  than 16 of its flash are left and the player is alive. */
void sub_802D870(void) {
  struct Task *t = gCurTask;
  struct Sprite *s = &TASK_MEMBER(EggPress, t, struct Sprite, s);
  struct Sprite *s2 = &TASK_MEMBER(EggPress, t, struct Sprite, s2);
  s8 *flashFrames = &TASK_MEMBER(EggPress, t, s8, flashFrames);

  if (*flashFrames != 0) {
    if ((--(*flashFrames) > PRESS_FLASH_FRAMES) && !((*flashFrames) & 2)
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

/** sub_802D908, 0x0802D8D8: Eggman put where the press is: on top of it, as high as its frame has him, or 46 pixels
 *  lower on what's left of it once it's beaten. */
void sub_802D908(void) {
  struct Task *t = gCurTask;
  struct Sprite *s = &TASK_MEMBER(EggPress, t, struct Sprite, s);
  struct Sprite *s2 = &TASK_MEMBER(EggPress, t, struct Sprite, s2);

  s2->x = s->x;
  s2->y = s->y;
  if (s->graphics.anim == ANIM_EGG_PRESS) {
    s8 index = s->dimensions->oamIndex;
    index /= 5;
    s2->y -= sEggmanRaise[index];
  } else {
    s2->y += BEATEN_EGGMAN_BELOW;
  }
}

/** CreateEntity_EggPress, 0x0802D930: the press for its entity at the end of act 2, in a one-player game only: its
 *  task, its sprite and Eggman's, two hits taken already in a harder game, the camera kept to the 300 pixels left of
 *  it, and the boss's song. */
void CreateEntity_EggPress(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Sprite *s;
  struct Sprite *s2;
  struct Task *t;
  struct EggPress *boss;

  if (IS_MULTI_PLAYER) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  t = TaskCreate(CODE(Task_EggPressMain), sizeof(struct EggPress), 0x2000, 0, CODE(TaskDestructor_EggPress));
  boss = TASK_DATA(t);

  s = &boss->s;
  boss->base.regionX = regionX;
  boss->base.regionY = regionY;
  boss->base.me = me;
  boss->base.meX = me->x;
  boss->base.id = id;

  boss->unkA8 = 0;
  boss->timer = 0;
  boss->unkAA = -8;
  boss->flashFrames = 0;
  boss->leaps = 0;
  boss->qOffsetX = 0;
  boss->unkB1 = 0;

  if (gLoadedSaveGame.difficultyLevel != DIFFICULTY_NORMAL) {
    boss->hits = PRESS_HARD_HITS;
  } else {
    boss->hits = 0;
  }

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  s->graphics.dest = VramMalloc(TILES_EGG_PRESS);
  s->oamFlags = SPRITE_OAM_ORDER(21);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_EGG_PRESS;
  s->variant = PRESS_HOPPING;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  s2 = &boss->s2;
  s2->x = TO_WORLD_POS(me->x, regionX);
  s2->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s2->graphics.dest = VramMalloc(TILES_EGG_PRESS_EGGMAN);
  s2->oamFlags = SPRITE_OAM_ORDER(22);
  s2->graphics.size = 0;
  s2->graphics.anim = ANIM_EGG_PRESS_EGGMAN;
  s2->variant = EGGMAN_SITTING;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant = -1;
  s2->animSpeed = SPRITE_ANIM_SPEED_1;
  s2->palId = 0;
  s2->hitboxes[0].index = -1;
  s2->frameFlags = SPRITE_PRIORITY(2);

  Bosses_SetCamBounds(s->y - (DISPLAY_HEIGHT - 16), s->y + 16, (int)((float)s->x - (DISPLAY_WIDTH * 1.25f)), s->x);

  gMusicRequest = MUSIC_REQUEST_BOSS;
}

/** Task_EggPressMain, 0x0802DB1C: the press waiting two seconds, then put 60 pixels left of its entity and 144 over
 *  it, and its drop begun in the same frame. */
void Task_EggPressMain(void) {
  s16 worldX, worldY;
  struct MapEntity *me;
  struct Sprite *s;
  struct Sprite *s2;
  struct EggPress *boss = TASK_DATA(gCurTask);

  if (boss->timer++ > PRESS_DROP_WAIT) {
    s = &boss->s;
    s2 = &boss->s2;
    me = boss->base.me;

    boss->qOffsetX = PRESS_DROP_X;
    boss->qOffsetY = PRESS_DROP_Y;
    boss->qSpeedY = 0;

    worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
    worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);
    s->x = worldX - gStageCamera.x;
    s->y = worldY - gStageCamera.y;
    s2->x = s->x;
    s2->y = s->y;
    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);
    DisplaySprite(s);
    DisplaySprite(s2);
    gCurTask->main = CODE(Task_802DC3C);
    CALL(gCurTask->main)();
  }
}

/** Task_802DC3C, 0x0802DC0C: a frame of the press dropping in, faster each frame, until it lands with a sound; then
 *  of its landing, until that ends and it waits squashed. */
void Task_802DC3C(void) {
  struct MapEntity *me;
  struct Sprite *s;
  struct Sprite *s2;
  s16 worldX, worldY;
  struct EggPress *boss = TASK_DATA(gCurTask);

  s = &boss->s;
  s2 = &boss->s2;
  me = boss->base.me;

  if (boss->qOffsetY != 0) {
    boss->qSpeedY += PRESS_GRAVITY;
    boss->qOffsetY += boss->qSpeedY;

    if (boss->qOffsetY >= 0) {
      boss->qOffsetY = 0;
      s->graphics.anim = ANIM_EGG_PRESS;
      s->variant = PRESS_HOPPING;
      s->prevVariant = -1;
      UpdateSpriteAnimation(s);
      UpdateSpriteAnimation(s2);
      m4aSongNumStart(SE_IMPACT);
    }

    worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
    worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);
    s->x = worldX - gStageCamera.x;
    s->y = worldY - gStageCamera.y;

    sub_802D908();
    DisplaySprite(s);
    DisplaySprite(s2);
  } else {
    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);

    worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
    worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);
    s->x = worldX - gStageCamera.x;
    s->y = worldY - gStageCamera.y;

    sub_802D908();
    DisplaySprite(s);
    DisplaySprite(s2);

    if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
      gCurTask->main = CODE(Task_802DDCC);
      s->graphics.anim = ANIM_EGG_PRESS;
      boss->s.variant = PRESS_SQUASHED;
      boss->s.prevVariant = 0xFF;
      boss->timer = PRESS_FIRST_WAIT;
    }
  }
}

/** Task_802DDCC, 0x0802DD9C: a frame of the press waiting two seconds after it lands, Eggman laughing from halfway,
 *  until it starts to hop. */
void Task_802DDCC(void) {
  struct MapEntity *me;
  struct Sprite *s;
  struct Sprite *s2;
  s16 worldX, worldY;
  struct EggPress *boss = TASK_DATA(gCurTask);

  s = &boss->s;
  s2 = &boss->s2;
  me = boss->base.me;

  if (boss->s2.variant == EGGMAN_SITTING) {
    if (--boss->timer == PRESS_LAUGH_AT) {
      boss->s2.variant = EGGMAN_LAUGHING;
      boss->s2.prevVariant = 0xFF;
    }

    if (boss->timer == 0) {
      gCurTask->main = CODE(Task_802DEFC);
      boss->qSpeedY = 0;
      s->graphics.anim = ANIM_EGG_PRESS;
      boss->s.variant = PRESS_HOPPING;
      boss->s.prevVariant = 0xFF;
      s2->graphics.anim = ANIM_EGG_PRESS_EGGMAN;
      boss->s2.variant = EGGMAN_SITTING;
      boss->s2.prevVariant = -1;
    }
  } else if (s2->frameFlags & SPRITE_FLAG_ANIM_OVER) {
    boss->s2.variant = EGGMAN_SITTING;
    boss->s2.prevVariant = -1;
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  sub_802D908();
  DisplaySprite(s);
  DisplaySprite(s2);
}

/** Task_802DEFC, 0x0802DECC: a frame of the press squashing down to hop, against the players; once its squash ends
 *  it leaps, on every fourth turn after its fourth hit, or hops at where the player is, faster after more hits, and
 *  turned that way. Past its seventh hit it's beaten. */
void Task_802DEFC(void) {
  struct Sprite *s;
  struct Sprite *s2;
  s16 speed;
  struct EggPress *boss;
  struct MapEntity *me;
  s16 worldX, worldY;

  boss = TASK_DATA(gCurTask);
  s = &boss->s;
  s2 = &boss->s2;
  me = boss->base.me;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);
  sub_802D748(worldX, worldY);
  if (boss->hits > PRESS_LAST_HITS) {
    sub_802E868();
  } else {
    PlacePress(worldX, worldY);
    ResetEggmanLook();
    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);
    sub_802D908();
    sub_802D870();

    if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
      if ((boss->leaps & 0x3) == 1) {
        boss->qSpeedX = 0;
        boss->qSpeedY = LEAP_SPEED_Y;
        gCurTask->main = CODE(Task_802E500);
      } else {
        boss->qSpeedX = (gStagePlayer.x - Q(worldX)) / HOP_FRAMES;
        boss->qSpeedY = HOP_SPEED_Y;
        boss->qGravity = HOP_GRAVITY;
        boss->qSpeedX = ((sSpeedAfterHits[boss->hits]) * boss->qSpeedX) / SPEED_TENTHS;
        boss->qSpeedY = ((sSpeedAfterHits[boss->hits]) * boss->qSpeedY) / SPEED_TENTHS;
        speed = sSpeedAfterHits[boss->hits];
        boss->qGravity = ((speed * (speed * boss->qGravity)) / (SPEED_TENTHS * SPEED_TENTHS));

        if (boss->qSpeedX < 0) {
          s->frameFlags &= ~SPRITE_FLAG_X_FLIP;
          s2->frameFlags &= ~SPRITE_FLAG_X_FLIP;
        } else {
          s->frameFlags |= SPRITE_FLAG_X_FLIP;
          s2->frameFlags |= SPRITE_FLAG_X_FLIP;
        }

        gCurTask->main = CODE(Task_802E130);
      }

      if (boss->leaps != 0) {
        boss->leaps++;
      }
    }
  }
}

/** Task_802E130, 0x0802E100: a frame of the press's hop, until it lands with a sound and squashes. */
void Task_802E130(void) {
  struct EggPress *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  s16 worldX, worldY;

  boss->qSpeedY += boss->qGravity;
  boss->qOffsetX += boss->qSpeedX;
  boss->qOffsetY += boss->qSpeedY;
  if (boss->qOffsetY >= 0) {
    boss->qOffsetY = 0;
    boss->qSpeedX = 0;
    boss->qSpeedY = 0;
    boss->s.variant = PRESS_HOPPING;
    boss->s.prevVariant = 0xFF;
    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);
    gCurTask->main = CODE(Task_802E290);
    m4aSongNumStart(SE_IMPACT);
  }

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  sub_802D748(worldX, worldY);
  if (boss->hits > PRESS_LAST_HITS) {
    sub_802E868();
  } else {
    PlacePress(worldX, worldY);
    ResetEggmanLook();
    sub_802D908();
    sub_802D870();
  }
}

/** Task_802E290, 0x0802E260: a frame of the press landing from a hop; once that ends it waits squashed, five
 *  seconds over its speed after its hits. */
void Task_802E290(void) {
  s16 worldX, worldY;
  struct EggPress *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  sub_802D748(worldX, worldY);
  if (boss->hits > PRESS_LAST_HITS) {
    sub_802E868();
  } else {
    PlacePress(worldX, worldY);
    ResetEggmanLook();
    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);
    sub_802D908();
    sub_802D870();

    if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
      s32 wait;
      s->variant = PRESS_SQUASHED;
      s->prevVariant = -1;
      // the original keeps 30 first, and then the wait over its speed in its place
      boss->timer = 30;
      wait = HOP_WAIT;
      boss->timer = wait / sSpeedAfterHits[boss->hits];
      gCurTask->main = CODE(Task_802E3DC);
    }
  }
}

/** Task_802E3DC, 0x0802E3AC: a frame of the press waiting squashed, against the players, until it squashes down to
 *  hop again. */
void Task_802E3DC(void) {
  s16 worldX, worldY;
  struct EggPress *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  sub_802D748(worldX, worldY);
  if (boss->hits > PRESS_LAST_HITS) {
    sub_802E868();
  } else {
    PlacePress(worldX, worldY);
    ResetEggmanLook();
    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);
    sub_802D908();
    sub_802D870();

    if (--boss->timer == 0) {
      s->variant = PRESS_HOPPING;
      s->prevVariant = -1;
      gCurTask->main = CODE(Task_802DEFC);
    }
  }
}

/** Task_802E500, 0x0802E4D0: a frame of the press's leap off the screen: high up it moves over the player, and once
 *  it lands it shakes the screen with a sound and hurts the player unless they're in the air, or landing from Amy's
 *  leap; a partner on the ground hurts the player too. */
void Task_802E500(void) {
  struct MapEntity *me;
  struct Sprite *s2;
  s16 worldX, worldY;
  struct EggPress *boss = TASK_DATA(gCurTask);

  s2 = &boss->s2;
  me = boss->base.me;
  boss->qSpeedY += PRESS_GRAVITY;
  boss->qOffsetY += boss->qSpeedY;

  if (boss->qOffsetY < LEAP_FOLLOW_Y) {
    boss->qOffsetX = gStagePlayer.x - Q(TO_WORLD_POS(boss->base.meX, boss->base.regionX));
  }

  if (boss->qOffsetY >= 0) {
    boss->qOffsetY = 0;
    boss->qSpeedY = 0;
    boss->timer = LEAP_WAIT;
    boss->s.variant = PRESS_LANDING;
    boss->s.prevVariant = 0xFF;
    gCurTask->main = CODE(Task_802E714);
    m4aSongNumStart(SE_IMPACT);
    CreateScreenShake(0x800, 0x40, 0x100, -1, 0x80);

    if (!(gStagePlayer.moveState & MOVESTATE_IN_AIR) || ((s8)gStagePlayer.unk40 == CHARSTATE_65)
        || ((gStagePlayer.moveState & MOVESTATE_4000000)
            && ((gStagePlayer.anim != ANIM_AMY_LEAP) || ((u16)gStagePlayer.variant != 0)))) {
      Coll_DamagePlayer(&gStagePlayer);
      s2->variant = EGGMAN_LAUGHING;
      s2->frameFlags = s2->frameFlags & ~SPRITE_FLAG_ANIM_OVER;
    }
    if ((gNumSingleplayerCharacters == 2) && !(gStagePartner.moveState & MOVESTATE_IN_AIR)) {
      Coll_DamagePlayer(&gStagePlayer);
      s2->variant = EGGMAN_LAUGHING;
      s2->frameFlags &= ~SPRITE_FLAG_ANIM_OVER;
    }
  }

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  sub_802D748(worldX, worldY);
  if (boss->hits > PRESS_LAST_HITS) {
    sub_802E868();
  } else {
    PlacePress(worldX, worldY);
    ResetEggmanLook();
    sub_802D908();
    sub_802D870();
  }
}

/** Task_802E714, 0x0802E6E4: a frame of the press landing from a leap, and once that ends, waiting a second squashed
 *  before it squashes down to hop again. */
void Task_802E714(void) {
  s16 worldX, worldY;
  struct EggPress *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  sub_802D748(worldX, worldY);
  if (boss->hits > PRESS_LAST_HITS) {
    sub_802E868();
  } else {
    PlacePress(worldX, worldY);
    ResetEggmanLook();
    UpdateSpriteAnimation(s);
    UpdateSpriteAnimation(s2);
    sub_802D908();
    sub_802D870();

    if (s->variant == PRESS_LANDING) {
      if (s->frameFlags & SPRITE_FLAG_ANIM_OVER) {
        s->variant = PRESS_SQUASHED;
        s->prevVariant = -1;
      }
    } else if (--boss->timer == 0) {
      s->graphics.anim = ANIM_EGG_PRESS;
      s->variant = PRESS_HOPPING;
      s->prevVariant = -1;
      gCurTask->main = CODE(Task_802DEFC);
    }
  }
}

/** A piece thrown off the beaten press at a place: up, turning, and across towards where the press faces. */
#define THROW_PIECE(worldX, worldY, anim, spin)                                       \
  {                                                                                   \
    piece = TASK_DATA(sub_80168F0(worldX, worldY, TILES_EGG_PRESS_PIECE, anim, 0));    \
    piece->qUnk46 = PIECE_THROW_Y;                                                    \
    piece->unk48 = 0;                                                                 \
    piece->unk42 = (spin);                                                            \
                                                                                      \
    if (s->frameFlags & SPRITE_FLAG_X_FLIP) {                                         \
      piece->transform.scaleX = -SCALE_1;                                             \
      piece->qUnk44 = +PIECE_THROW_X;                                                 \
    } else {                                                                          \
      piece->qUnk44 = -PIECE_THROW_X;                                                 \
    }                                                                                 \
    piece->unk40 = PIECE_FRAMES;                                                      \
  }

/** sub_802E868, 0x0802E838: the press beaten: it jumps up 48 pixels with a sound, Eggman winces, its spring and its
 *  base fly off, the camera is kept to the screen, its points are counted, and its fall begins in the same frame. */
void sub_802E868(void) {
  struct EggPressPiece *piece;
  struct EggPress *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  s16 worldX, worldY;

  s = &boss->s;
  boss->qOffsetY -= BEATEN_JUMP;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  s2->variant = EGGMAN_HIT;
  boss->qFallSpeed = BEATEN_THROW;
  m4aSongNumStart(SE_EXPLOSION);
  boss->timer = 0;
  s->graphics.anim = ANIM_EGG_PRESS_NO_SPRING;
  s->variant = 0;
  s->prevVariant = 0xFF;

  THROW_PIECE(worldX, worldY, ANIM_EGG_PRESS_SPRING, SPRING_SPIN);
  THROW_PIECE(worldX, worldY + BASE_BELOW, ANIM_EGG_PRESS_BASE, BASE_SPIN);

  gStageCamera.minX = gStageCamera.x;
  gStageCamera.maxX = gStageCamera.x + DISPLAY_WIDTH;
#ifndef MATCHING
  // the widescreen view's arena closes in on the screen across with them (eggpress.js)
  // (declared where it's called, so the file's other twins are built as they were)
  void sa_wide_arena_across(int min_x, int max_x);
  sa_wide_arena_across(gStageCamera.minX, gStageCamera.maxX);
#endif

  {
    s32 before = gLevelScore;
    gLevelScore += PRESS_SCORE;
    if (Div(gLevelScore, SCORE_PER_LIFE) != Div(before, SCORE_PER_LIFE) && gGameMode == 0) {
#ifndef MATCHING
      // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js addScore)
      if (sa_fixes_on()) gNumLives = sa_fixes_life_more(gNumLives); else
#endif
      gNumLives++;
    }
  }

  Task_802EA8C();
  gCurTask->main = CODE(Task_802EA8C);
}

/** A nut or a bolt of a random kind thrown from a place, a random way up, and a puff of smoke at a random place
 *  around it. */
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
    bolts->qUnk34 = Q(worldY);                                                                          \
    sprBolts->frameFlags = SPRITE_PRIORITY(2);                                                          \
    sprBolts->oamFlags = SPRITE_OAM_ORDER(17);                                                          \
    bolts->qUnk3E = 40;                                                                                 \
    bolts->qUnk40 = 32;                                                                                 \
    rndTheta = PseudoRandom32();                                                                        \
    bolts->qUnk3A = (-(SIN(rndTheta & 0x1FF) * 0x600)) >> 0xE;                                          \
    bolts->qUnk38 = (-(COS(rndTheta & 0x1FF) * 0x600)) >> 0xE;                                          \
                                                                                                        \
    rnd = PseudoRandom32();                                                                             \
    sub_8017540(Q(((worldX) + (0x3F & rnd)) - 32), Q((worldY) - ((rnd & 0x3F0000) >> 0x10)));           \
  }

/** Task_802EA8C, 0x0802EA5C: a frame of the beaten press thrown up and falling: on the ground it bounces a quarter
 *  as high, until it rests, and every eighth frame a nut or a bolt flies off it. */
void Task_802EA8C(void) {
  struct EggPress *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  s16 worldX, worldY;
  s32 res;

  boss->qFallSpeed += BEATEN_GRAVITY;
  boss->qOffsetY += boss->qFallSpeed;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  res = sa2__sub_801F100(worldY + 0x10, worldX, 1, 8, CODE(sa2__sub_801EC3C));
  if (res < 0) {
    boss->qOffsetY += Q(res);
    boss->qFallSpeed = (boss->qFallSpeed >> 2) - boss->qFallSpeed;
    if (boss->qFallSpeed > -Q(1)) {
      boss->qFallSpeed = 0;
      gCurTask->main = CODE(sub_802ECFC);
    }
  }

  s->frameFlags &= ~SPRITE_FLAG_OBJ_MODE_MASK;

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gDispCnt &= ~DISPCNT_OBJWIN_ON;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }

  ++boss->timer;
  if ((boss->timer & 7) == 0) {
    THROW_NUT_OR_BOLT(worldX, worldY);
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  sub_802D908();
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);
}

/** sub_802ECFC, 0x0802ECCC: a frame of the beaten press at rest, a nut or a bolt flying off it every eighth frame,
 *  until Eggman flies off in his car, the capsule comes, the stage's song comes back and the press's task ends. */
void sub_802ECFC(void) {
  struct EggPress *boss = TASK_DATA(gCurTask);
  struct Sprite *s = &boss->s;
  struct Sprite *s2 = &boss->s2;
  struct MapEntity *me = boss->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(boss->base.meX, boss->base.regionX) + I(boss->qOffsetX);
  worldY = TO_WORLD_POS(me->y, boss->base.regionY) + I(boss->qOffsetY);

  if (boss->timer++ > BEATEN_FRAMES) {
    CreatePostBossEggMobile(worldX, worldY - EGGMOBILE_ABOVE);
    CreateBossCapsule(worldX, worldY);
    gMusicRequest = MUSIC_REQUEST_BOSS_BEATEN;
    TaskDestroy(gCurTask);
    return;
  }

  if ((boss->timer & 7) == 0) {
    THROW_NUT_OR_BOLT(worldX, worldY);
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  sub_802D908();
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);
}

/** TaskDestructor_EggPress, 0x0802EED8: the press gone, its two sprites' tiles given back. */
void TaskDestructor_EggPress(struct Task *t) {
  struct EggPress *boss = TASK_DATA(t);
  VramFree(boss->s.graphics.dest);
  VramFree(boss->s2.graphics.dest);
}
