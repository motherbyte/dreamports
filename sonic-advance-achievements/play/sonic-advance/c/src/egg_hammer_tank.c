// The Egg Hammer Tank, Neo Green Hill Zone's boss: Eggman's car on wheels, with a hammer on an arm of five segments.
#include "core.h"
#include "bosses.h"
#include "malloc.h"
#include "save.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"
#include "extra_hooks.h"

// the arm's segments and the hammer: their sprites, and the tiles each takes
#define ANIM_HAMMER_SEGMENT 608
#define TILES_HAMMER_SEGMENT 4
#define ANIM_HAMMER 609
#define TILES_HAMMER 64
// how many segments the arm has, and how far each is from the one before it
#define ARM_SEGMENTS 5
#define ARM_SEGMENT_LENGTH 16
// how far along the arm the hammer is
#define HAMMER_DISTANCE 96
// the hammer's place among the tasks, after the arm's segments
#define HAMMER_PRIORITY 0x2005
// how the segments and the hammer are drawn: turned and stretched, with the set of values they share
#define ARM_FRAME_FLAGS 0x2030
// a scale of 1, in 256ths
#define SCALE_1 0x100
// the frames the tank waits before its arm comes
#define TANK_ARM_WAIT 120
// a player who has lost a life
#define MOVESTATE_DEAD 0x80
// the display's window for objects
#define DISPCNT_OBJWIN_ON 0x8000

/** How a sprite is turned, stretched and placed, as TransformSprite takes it. */
struct EHTTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  // the original's compiler rounds a struct up to four bytes
  /* 0x0A */ u16 fillerA;
};

/** A segment of the arm, or the hammer at its end: its sprite, how it's turned, and which segment it is. */
struct EHTArm {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct EHTTransform transform;
  /* 0x3C */ s16 unk3C;
  /* 0x3E */ s16 unk3E;
  /* 0x40 */ u16 unk40;
  /* 0x44 */ s32 qUnk44;
  /* 0x48 */ s32 qUnk48;
  /* 0x4C */ s16 qUnk4C;
  /* 0x4E */ s16 qUnk4E;
  /* 0x50 */ u8 segment;
};

/** The tank's task: its entity, Eggman's sprite and the car's, and the tasks of its hammer and its arm. */
struct EggHammerTank {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Hitbox reserved;
  /* 0x44 */ struct Sprite s2;
  /* 0x74 */ struct Task *taskHammer;
  /* 0x78 */ struct Task *tasksArm[ARM_SEGMENTS];
  /* 0x8C */ s32 qUnk8C;
  /* 0x90 */ s32 qUnk90;
  /* 0x94 */ s16 unk94;
  /* 0x96 */ s16 unk96;
  /* 0x98 */ u16 timer;
  /* 0x9A */ s8 unk9A;
  /* 0x9B */ s8 unk9B;
  /* 0x9C */ u8 unk9C;
  /* 0x9D */ u8 unk9D;
  /* 0x9E */ s16 qUnk9E;
};

void UnusedTransform(struct Sprite *s, struct EHTTransform *transform);
void Task_802611C(void);
void Task_EHTHammer(void);

// Eggman's car as he comes to look in act 1, and Eggman in it: their sprites, and the tiles each takes
#define ANIM_EGGMOBILE 693
#define TILES_EGGMOBILE 30
#define ANIM_EGGMAN 694
#define TILES_EGGMAN 12
// the screen's size
#define DISPLAY_WIDTH 240
#define DISPLAY_HEIGHT 160
// how far over the car the camera's top goes for him
#define INTRO_CAMERA_ABOVE 48
// how far right of the car the camera may go, and how near the screen's right edge the car is when the player stops
#define INTRO_CAMERA_RIGHT 64
// how far off the screen's right edge the car is when it's gone
#define INTRO_GONE_RIGHT 64
// how fast the car leaves, in 256ths of a pixel a frame
#define INTRO_LEAVE_SPEED 0x200
// what UpdateSpriteAnimation says when an animation has ended
#define ANIM_ENDED 0
// a sprite flipped left to right
#define SPRITE_FLAG_X_FLIP 0x400
// more than one console linked
#define IS_MULTI_PLAYER (gGameMode > 1)
// a player whose buttons aren't read
#define MOVESTATE_IGNORE_INPUT 0x200000
// the buttons the player has set to jump and to attack
#define BUTTON_JUMP gUnknown_030060E0[0]
#define BUTTON_ATTACK gUnknown_030060E0[1]
// what the music's manager is asked next
#define gMusicRequest gUnknown_03005040[1]
#define MUSIC_REQUEST_BOSS_INTRO 0x11

/** CreateEntity_EggHammerTank_Intro, 0x080259C0: Eggman in his car, come to look at the end of act 1, in the story's
 *  game only: his task for its entity, the two sprites, and the camera kept to the screens around him. */
void CreateEntity_EggHammerTank_Intro(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct EggHammerTank *tank;
  struct Sprite *s;
  struct Sprite *s2;
  s16 tempY;
  struct SpriteBase *base;

  if (IS_MULTI_PLAYER) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  t = TaskCreate(CODE(Task_EggHammerTank_Intro), sizeof(struct EggHammerTank), 0x2000, 0,
                 CODE(TaskDestructor_EggHammerTank));
  tank = TASK_DATA(t);
  s = &tank->s;
  base = &tank->base;
  s2 = &tank->s;
  base->regionX = regionX;
  base->regionY = regionY;

  base->me = me;
  base->meX = (u8)me->x;
  base->id = id;
  tank->unk94 = 0;
  tank->timer = 0;
  tank->unk9A = 0;
  tank->unk96 = -4;
  tank->unk9B = 0;
  tank->qUnk8C = 0;
  tank->unk9C = 0;
  s->x = TO_WORLD_POS(me->x, regionX);
  s->graphics.dest = VramMalloc(TILES_EGGMOBILE);
  s->oamFlags = SPRITE_OAM_ORDER(19);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_EGGMOBILE;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->hitboxes[1].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  s2 = &tank->s2;
  s2->x = TO_WORLD_POS(me->x, regionX);
  s2->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s2->graphics.dest = VramMalloc(TILES_EGGMAN);
  s2->oamFlags = SPRITE_OAM_ORDER(18);
  s2->graphics.size = 0;
  s2->graphics.anim = ANIM_EGGMAN;
  s2->variant = 0;
  s2->animCursor = 0;
  s2->qAnimDelay = 0;
  s2->prevVariant = -1;
  s2->animSpeed = SPRITE_ANIM_SPEED_1;
  s2->palId = 0;
  s2->hitboxes[0].index = -1;
  s2->frameFlags = SPRITE_PRIORITY(2);

  gStageCamera.minX = s2->x - DISPLAY_WIDTH;

  if (gStageCamera.minX < 0) {
    gStageCamera.minX = 0;
  }

  gStageCamera.maxX = s2->x + INTRO_CAMERA_RIGHT;
  tempY = s2->y + (DISPLAY_HEIGHT - INTRO_CAMERA_ABOVE);
  CreatePreBossCameraPan((s16)(s2->y - INTRO_CAMERA_ABOVE), tempY);

  if (tempY > (gStageCamera.y + DISPLAY_HEIGHT)) {
    gStageCamera.maxY = tempY;
  }
#ifndef MATCHING
  // the walls the widescreen view doesn't show past: the screen's last place, up to the right edge, and the top and
  // bottom the camera pans to (boss1.js)
  // (declared where it's called, so the file's other twins are built as they were)
  void sa_wide_arena(int min_x, int max_x, int min_y, int max_y);
  void sa_ach_arena_enter(void);
  sa_wide_arena(s2->x + INTRO_CAMERA_RIGHT - DISPLAY_WIDTH, s2->x + INTRO_CAMERA_RIGHT, (s16)(s2->y - INTRO_CAMERA_ABOVE), tempY);
  sa_ach_arena_enter();
#endif
}

/** Task_EggHammerTank_Intro, 0x08025BB0: a frame of Eggman waiting for the player: the camera's left edge follows
 *  it, and once he's 64 pixels from the screen's right edge the player is stopped and Eggman starts to look. */
void Task_EggHammerTank_Intro(void) {
  struct EggHammerTank *tank;
  struct SpriteBase *base;
  struct MapEntity *me;
  struct Sprite *s, *s2;
  s16 worldX, worldY;

  tank = TASK_DATA(gCurTask);
  base = &tank->base;
  s = &tank->s;
  s2 = &tank->s2;
  me = tank->base.me;

  worldX = TO_WORLD_POS(base->meX, base->regionX);
  worldY = TO_WORLD_POS(me->y, base->regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);

  if (gStageCamera.x < (gStageCamera.maxX - DISPLAY_WIDTH)) {
    gStageCamera.minX = (u16)gStageCamera.x;
  } else {
    gStageCamera.minX = (u16)gStageCamera.maxX - DISPLAY_WIDTH;
  }

  if (worldX - gStageCamera.x <= DISPLAY_WIDTH - INTRO_CAMERA_RIGHT) {
    gStagePlayer.speedGroundX = 0;
    gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
    gStagePlayer.unk38 = 0;
    s2->graphics.anim = ANIM_EGGMAN;
    s2->variant = 2;
    gCurTask->main = CODE(Task_8025CC4);
    gMusicRequest = MUSIC_REQUEST_BOSS_INTRO;
  }
}

/** Task_8025CC4, 0x08025C94: a frame of Eggman looking at the player, until his animation ends and the car starts
 *  to turn. */
void Task_8025CC4(void) {
  struct EggHammerTank *tank;
  struct SpriteBase *base;
  struct MapEntity *me;
  struct Sprite *s, *s2;
  s16 worldX, worldY;
  s32 acmdRes;

  tank = TASK_DATA(gCurTask);
  base = &tank->base;
  s = &tank->s;
  s2 = &tank->s2;
  me = tank->base.me;

  worldX = TO_WORLD_POS(base->meX, base->regionX);
  worldY = TO_WORLD_POS(me->y, base->regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  UpdateSpriteAnimation(s);
  acmdRes = UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);

  if (acmdRes == ANIM_ENDED) {
    s->graphics.anim = ANIM_EGGMOBILE;
    s->variant = 1;
    s2->graphics.anim = ANIM_EGGMAN;
    s2->variant = 9;
    gCurTask->main = CODE(Task_8025D80);
  }
}

/** Task_8025D80, 0x08025D50: a frame of the car turning round, until its animation ends: then both sprites are
 *  flipped to face right, and the camera is taken back to where the car is. */
void Task_8025D80(void) {
  struct EggHammerTank *tank;
  struct SpriteBase *base;
  struct MapEntity *me;
  struct Sprite *s, *s2;
  s16 worldX, worldY;
  s32 acmdRes;

  tank = TASK_DATA(gCurTask);
  base = &tank->base;
  s = &tank->s;
  s2 = &tank->s2;
  me = tank->base.me;

  worldX = TO_WORLD_POS(base->meX, base->regionX);
  worldY = TO_WORLD_POS(me->y, base->regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  acmdRes = UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);

  if (acmdRes == ANIM_ENDED) {
    gCurTask->main = CODE(Task_8025E6C);
    s->graphics.anim = ANIM_EGGMOBILE;
    s->variant = 0;
    s->frameFlags |= SPRITE_FLAG_X_FLIP;
    s2->graphics.anim = ANIM_EGGMAN;
    s2->variant = 0;
    s2->frameFlags |= SPRITE_FLAG_X_FLIP;
    CreatePreBossCameraPan((worldY - INTRO_CAMERA_ABOVE), (worldY + (DISPLAY_HEIGHT - INTRO_CAMERA_ABOVE)));
  }
}

/** Task_8025E6C, 0x08025E3C: a frame of the car leaving to the right, two pixels a frame: once it's 64 pixels off
 *  the screen the player's buttons are read again, with jump and attack held, the task ends and the camera may go
 *  to the stage's end. */
void Task_8025E6C(void) {
  struct EggHammerTank *tank;
  struct SpriteBase *base;
  struct MapEntity *me;
  struct Sprite *s, *s2;
  s16 worldX, worldY;

  tank = TASK_DATA(gCurTask);
  base = &tank->base;
  s = &tank->s;
  s2 = &tank->s2;
  me = tank->base.me;

  tank->qUnk8C += INTRO_LEAVE_SPEED;

  worldX = TO_WORLD_POS(base->meX, base->regionX) + (tank->qUnk8C >> 8);
  worldY = TO_WORLD_POS(me->y, base->regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  if (s->x > DISPLAY_WIDTH + INTRO_GONE_RIGHT) {
    gStagePlayer.moveState &= ~MOVESTATE_IGNORE_INPUT;
    gStagePlayer.unk38 |= BUTTON_JUMP | BUTTON_ATTACK;
    TaskDestroy(gCurTask);
    gStageCamera.maxX = (s16)gRefCollision->pxWidth;
#ifndef MATCHING
    // only the right wall goes: the left edge and the top and bottom stay till the tank's arena (boss1.js)
    // (declared where it's called, so the file's other twins are built as they were)
    void sa_wide_arena_across(int min_x, int max_x);
    sa_wide_arena_across(gStageCamera.minX, gStageCamera.maxX);
#endif
    return;
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  DisplaySprite(s);
  DisplaySprite(s2);
}

// the tank's body and Eggman in it: their sprites, and the tiles each takes
#define ANIM_TANK_BODY 607
#define TILES_TANK_BODY 70
#define ANIM_TANK_EGGMAN 610
#define TILES_TANK_EGGMAN 8
// how far the tank's first swing goes a frame, in 1024ths of a turn
#define TANK_SWING_START -4
// the hits a harder game starts the tank with, and the hits that beat it
#define TANK_HARD_HITS 2
#define TANK_LAST_HITS 7
// past these hits the hammer swings as fast as the hits taken
#define TANK_FAST_HITS 4
// how far back and how far forward the hammer swings before it meets the ground
#define SWING_BACK -568
#define SWING_FRONT 56
// the frames the tank can't be hit again after a hit, and after the hit before its last
#define TANK_SAFE_FRAMES 0x20
#define TANK_SAFE_FRAMES_LAST 0x40
// while more than these are left the tank flashes white
#define TANK_FLASH_FRAMES 0x10
// how fast the tank rolls, in 256ths of a pixel a frame
#define TANK_SPEED 0x100
// how far past the camera's edges the tank goes before it turns
#define TANK_TURN_PAST 64
// how far over the tank the camera looks, and how far left of its right edge the fight's room starts
#define FIGHT_CAMERA_SHIFT -56
#define FIGHT_CAMERA_RIGHT 64
// what Coll_Player_Boss_1 says: the player's attack hit the tank, or the tank hurt the player
#define HIT_ENEMY 1
#define HIT_PLAYER 2
// Eggman's looks: laughing at a hurt player, and hit
#define EGGMAN_LAUGHING 1
#define EGGMAN_HIT 2
// the tank's body bouncing
#define BODY_BOUNCING 2
// a sprite drawn through the window for objects, and both bits of how it's drawn
#define SPRITE_FLAG_OBJ_WINDOW 0x100
#define SPRITE_FLAG_OBJ_MODE_MASK 0x180
// the window's outside while the tank flashes, and the blend that whitens what's in it
#define WINOUT_FLASH 0x3F1F
#define BLDCNT_FLASH 0xBF
#define BLDY_FLASH 0x10
// a full turn, in the angles the arm is turned by
#define TURN_MASK 0x3FF
// how far over the tank's place its arm starts
#define ARM_ABOVE 0x24
// the sounds of the hammer on the ground and of the tank hit
#define SE_BOSS_HIT 143
#define SE_IMPACT 145
// the difficulty the game starts with
#define DIFFICULTY_NORMAL 0
// how many characters the player's game has
#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)
#define MUSIC_REQUEST_BOSS 0x10
// the turn, the stretch and the place the arm's sprites share
#define gArmRotation gUnknown_03001204
#define gArmScaleX gUnknown_030010B0
#define gArmScaleY gUnknown_03004C34
#define gArmOffsetX gUnknown_0300232C
#define gArmOffsetY gUnknown_030045F4
#define gArmX gUnknown_0300120C
#define gArmY gUnknown_030020C0

u32 Coll_Player_Boss_1(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Task_80264C8(void);

/** CreateEntity_EggHammerTank, 0x08025F0C: the tank for its entity at the end of act 2, in a one-player game only:
 *  its task, its body's sprite and Eggman's, two hits taken already in a harder game, and the camera kept to the
 *  screen and a half left of it. */
void CreateEntity_EggHammerTank(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct EggHammerTank *tank;
  struct Sprite *s;
  struct SpriteBase *base;

  if (IS_MULTI_PLAYER) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  t = TaskCreate(CODE(Task_EggHammerTankMain), sizeof(struct EggHammerTank), 0x2000, 0,
                 CODE(TaskDestructor_EggHammerTank));
  tank = TASK_DATA(t);
  base = &tank->base;
  base->regionX = regionX;
  base->regionY = regionY;

  base->me = me;
  base->meX = (u8)me->x;
  base->id = id;
  tank->unk94 = 0;
  tank->timer = 0;
  tank->unk96 = TANK_SWING_START;
  tank->unk9B = 0;
  tank->qUnk8C = 0;
  tank->unk9C = 0;

  if (gLoadedSaveGame.difficultyLevel != DIFFICULTY_NORMAL) {
    tank->unk9A = TANK_HARD_HITS;
  } else {
    tank->unk9A = 0;
  }

  s = &tank->s;
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  s->graphics.dest = VramMalloc(TILES_TANK_BODY);
  s->oamFlags = SPRITE_OAM_ORDER(19);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TANK_BODY;
  s->variant = 1;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->hitboxes[1].index = -1;
  s->y = TO_WORLD_POS(me->y, regionY);
  s->frameFlags = SPRITE_PRIORITY(2);

  s = &tank->s2;
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_TANK_EGGMAN);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_TANK_EGGMAN;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  gStageCamera.unkE = FIGHT_CAMERA_SHIFT;
  gStageCamera.maxX = s->x - FIGHT_CAMERA_RIGHT;
  gStageCamera.minX = (((float)gStageCamera.maxX) - (DISPLAY_WIDTH * 1.5f));
#ifndef MATCHING
  // the arena's walls, which the widescreen view doesn't show past: 360 pixels up to the right edge, under the top and
  // bottom the intro left (boss1.js)
  // (declared where it's called, so the file's other twins are built as they were)
  void sa_wide_arena_across(int min_x, int max_x);
  sa_wide_arena_across(gStageCamera.minX, gStageCamera.maxX);
#endif
  gMusicRequest = MUSIC_REQUEST_BOSS;
}

/** Task_802611C, 0x080260EC: a frame of the fight: the hammer swings back and forth, with a sound and a shake of the
 *  screen each time it meets the ground, and the tank rolls the way it faces and turns once it's past the camera's
 *  edge. A hit makes it flash and be safe a while, the hammer swings faster after the fifth, and the seventh starts
 *  its last stand. */
void Task_802611C(void) {
  u32 collPlayer;
  u32 collPartner;
  struct EggHammerTank *tank;
  struct MapEntity *me;
  struct Sprite *s, *s2;
  s16 worldX, worldY;

  tank = TASK_DATA(gCurTask);
  s = &tank->s;
  s2 = &tank->s2;
  me = tank->base.me;

  tank->unk94 += tank->unk96;
  if (!(tank->unk94 > SWING_BACK && tank->unk94 < SWING_FRONT)) {
    m4aSongNumStart(SE_IMPACT);
    tank->unk96 = -tank->unk96;
    CreateScreenShake(0x800, 0x40, 0x100, -1, 0x80);
  }

  if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
    tank->qUnk8C += TANK_SPEED;
  } else {
    tank->qUnk8C -= TANK_SPEED;
  }

  worldX = TO_WORLD_POS(tank->base.meX, tank->base.regionX) + (tank->qUnk8C >> 8);
  worldY = TO_WORLD_POS(me->y, tank->base.regionY);
  s->frameFlags &= ~SPRITE_FLAG_OBJ_MODE_MASK;
  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gDispCnt &= ~DISPCNT_OBJWIN_ON;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }

  if (tank->unk9B == 0) {
    collPlayer = Coll_Player_Boss_1(s, worldX, worldY, &gStagePlayer);
    if (gNumSingleplayerCharacters == 2) {
      collPartner = Coll_Player_Boss_1(s, worldX, worldY, &gStagePartner);
    } else {
      collPartner = 0;
    }
    if ((collPlayer == HIT_ENEMY) || (collPartner == HIT_ENEMY)) {
      tank->unk9A++;
      tank->unk9B = TANK_SAFE_FRAMES;
      if (tank->unk9A == TANK_LAST_HITS) {
        tank->unk9B = TANK_SAFE_FRAMES_LAST;
        gCurTask->main = CODE(Task_80264C8);
      } else if (tank->unk9A > TANK_FAST_HITS) {
        if (tank->unk96 > 0) {
          tank->unk96 = (s8)tank->unk9A + 1;
        } else {
          tank->unk96 = ~(s8)tank->unk9A;
        }
      }
      s2->variant = EGGMAN_HIT;
      m4aSongNumStart(SE_BOSS_HIT);
    } else if ((collPlayer == HIT_PLAYER) || (collPartner == HIT_PLAYER)) {
      s2->variant = EGGMAN_LAUGHING;
    }
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = (u16)s->y;
  if (worldX < (s32)(gStageCamera.minX - TANK_TURN_PAST)) {
    s->frameFlags = (s32)(s->frameFlags | SPRITE_FLAG_X_FLIP);
    s2->frameFlags = s2->frameFlags | SPRITE_FLAG_X_FLIP;
  } else if (worldX > (s32)(gStageCamera.maxX + TANK_TURN_PAST)) {
    s->frameFlags &= ~SPRITE_FLAG_X_FLIP;
    s2->frameFlags &= ~SPRITE_FLAG_X_FLIP;
  }
  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);
  if (s->variant == BODY_BOUNCING) {
    s2->y = (u16)(s2->y - 1);
  }
  if (tank->unk9B != 0) {
    if (--tank->unk9B > TANK_FLASH_FRAMES) {
      if (!(tank->unk9B & 2) && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
        s->frameFlags = (s32)(s->frameFlags | SPRITE_FLAG_OBJ_WINDOW);
        gDispCnt |= DISPCNT_OBJWIN_ON;
        gWinRegs[5] = WINOUT_FLASH;
        gBldRegs.bldCnt = BLDCNT_FLASH;
        gBldRegs.bldY = BLDY_FLASH;
      }

      DisplaySprite(s);
      DisplaySprite(s2);
    } else if (tank->unk9B & 2) {
      DisplaySprite(s);
      DisplaySprite(s2);
    }
  } else {
    DisplaySprite(s);
    DisplaySprite(s2);
  }

  if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
    gArmRotation = TURN_MASK & tank->unk94;
    gArmScaleX = SCALE_1;
    gArmScaleY = SCALE_1;
    gArmOffsetX = 0;
    gArmOffsetY = 0;
    gArmX = tank->s.x;
    gArmY = tank->s.y - ARM_ABOVE;
  } else {
    gArmRotation = TURN_MASK & tank->unk94;
    gArmScaleX = SCALE_1;
    gArmScaleY = SCALE_1;
    gArmOffsetX = 0;
    gArmOffsetY = 0;
    gArmX = tank->s.x;
    gArmY = tank->s.y - ARM_ABOVE;
  }
}

/** The hammer, as the tasks that throw it off the tank see it: the arm's task, with a turn a frame after its count. */
struct EHTHammer {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct EHTTransform transform;
  /* 0x3C */ s16 unk3C;
  /* 0x3E */ s16 unk3E;
  /* 0x40 */ u16 unk40;
  /* 0x42 */ s16 unk42;
  /* 0x44 */ s32 qUnk44;
  /* 0x48 */ s32 qUnk48;
  /* 0x4C */ s16 qUnk4C;
  /* 0x4E */ s16 qUnk4E;
  /* 0x50 */ u8 segment;
};

/** A piece thrown off a beaten boss: its sprite, how it's turned, where it is and how it moves. */
struct BossPiece {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct EHTTransform transform;
  /* 0x3C */ s16 unk3C;
  /* 0x3E */ s16 unk3E;
  /* 0x40 */ u16 unk40;
  /* 0x42 */ s16 unk42;
  /* 0x44 */ s16 qUnk44;
  /* 0x46 */ s16 qUnk46;
  /* 0x48 */ s16 unk48;
};

// the tank's body with its belts off, and the four pieces of belt
#define ANIM_TANK_BODY_NO_BELT 612
#define ANIM_TANK_BELT_FRONT_L 613
#define ANIM_TANK_BELT_FRONT_R 614
#define ANIM_TANK_BELT_BACK_L 615
#define ANIM_TANK_BELT_BACK_R 616
#define TILES_TANK_BELT 16
// the frames a piece of belt lasts
#define BELT_FRAMES 60
// the points the tank is worth, and the points a life is given for
#define TANK_SCORE 1000
#define SCORE_PER_LIFE 50000
#define SE_EXPLOSION 144
// the angle the hammer rests on the ground at, a full turn's length of the swing, and half a turn
#define ANGLE_ON_GROUND 56
#define SWING_TURN 0x400
#define HALF_TURN 0x200
// how far back and forward the swing of the last stand goes before it comes round
#define LAST_SWING_BACK -0x300
#define LAST_SWING_FRONT 0x100
// how fast the beaten tank is thrown up and falls, in 256ths of a pixel a frame
#define BEATEN_THROW -0x200
#define BEATEN_GRAVITY 0x28
// the frames the beaten tank stays before Eggman flies off
#define BEATEN_FRAMES DISPLAY_WIDTH
// what the music's manager is asked when a boss is beaten
#define MUSIC_REQUEST_BOSS_BEATEN 0x30
// how many kinds of nuts and bolts there are
#define NUTS_AND_BOLTS_KINDS 8
// the frames a thrown segment or the hammer lasts
#define THROWN_FRAMES 180
// how fast a thrown piece goes across and up, in 256ths of a pixel a frame
#define THROWN_SPEED_X 0x200
#define THROWN_SPEED_Y -0x600
// how much the thrown hammer turns a frame
#define HAMMER_SPIN 42
// a sprite turned and stretched
#define SPRITE_FLAG_ROT_SCALE 0x20
// what Coll_Player_Entity_Intersection says of a body inside the sprite's box
#define COLL_BODY_INSIDE 0x80000

extern const s16 gSineTable[];
#define SIN(angle) (gSineTable[(angle)])
#define COS(angle) (gSineTable[(angle) + 256])
// a number in 256ths
#define Q(n) ((s32)((n) * 256))
#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)

extern const u16 gUnknown_080B8424[NUTS_AND_BOLTS_KINDS];
extern const u8 gUnknown_080B8434[NUTS_AND_BOLTS_KINDS];
extern const u8 gUnknown_080B843C[NUTS_AND_BOLTS_KINDS];
// each kind of nut or bolt: its sprite, the sprite's variant, and the tiles it takes
#define sNutsAndBoltsAnims gUnknown_080B8424
#define sNutsAndBoltsVariants gUnknown_080B8434
#define sNutsAndBoltsTiles gUnknown_080B843C
// the score, and the lives
#define gLevelScore gUnknown_03005030
#define gNumLives gUnknown_03005024

s32 sa2__sub_801F100(s32 p0, s32 p1, s32 layer, s32 p3, void *func);
s32 sa2__sub_801EC3C(s32 p0, s32 p1, s32 p2, u8 *p3);
u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_DamagePlayer(struct StagePlayer *p);
void TransformSprite(struct Sprite *s, struct EHTTransform *transform);
int Div(int num, int denom);
void Task_8026C44(void);
void Task_8026ED0(void);
void Task_80271E4(void);
void Task_80272D0(void);
void Task_8027600(void);
void Task_8027714(void);

/** A piece of belt thrown off the tank at a place: up, and across at `speed` when the tank faces left, the other way
 *  and flipped when it faces right. */
#define THROW_BELT(anim, speed)                               \
  {                                                           \
    t = sub_80168F0(worldX, worldY, TILES_TANK_BELT, anim, 0); \
    piece = TASK_DATA(t);                                     \
    piece->qUnk46 = BEATEN_THROW;                             \
    piece->unk48 = 0;                                         \
    piece->unk42 = 0;                                         \
                                                              \
    if (s->frameFlags & SPRITE_FLAG_X_FLIP) {                 \
      piece->transform.scaleX = -SCALE_1;                     \
      piece->qUnk44 = -(speed);                               \
    } else {                                                  \
      piece->qUnk44 = (speed);                                \
    }                                                         \
                                                              \
    piece->unk40 = BELT_FRAMES;                               \
  }

/** Task_80264C8, 0x08026498: a frame of the tank's last stand, after its seventh hit: the hammer swings all the way
 *  round, faster the way the tank faces, and while it's on the ground the tank is pulled along by it instead of
 *  rolling. The next hit beats it: its score, the arm and the hammer thrown off, its four belts thrown, and the
 *  camera kept to the screen. */
void Task_80264C8(void) {
  struct MapEntity *me;
  struct EggHammerTank *tank;
  struct Sprite *s;
  struct Sprite *s2;
  s32 pullX, pullY;
  s16 worldX, worldY;
  s16 theta;
  u32 collPlayer, collPartner;
  struct Task *t;
  struct BossPiece *piece;
  u8 i;

  pullX = 0;
  pullY = 0;

  tank = TASK_DATA(gCurTask);
  s = &tank->s;
  s2 = &tank->s2;
  me = tank->base.me;

  if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
    tank->unk96 = (tank->unk9A * 2 - 2);
  } else {
    tank->unk96 = -4 - ((tank->unk9A - 3) * 2);
  }

  tank->unk94 += tank->unk96;
  if (tank->unk94 < LAST_SWING_BACK) {
    tank->unk94 += SWING_TURN;
    tank->qUnk8C -= COS(ANGLE_ON_GROUND) * 3;
  } else if (tank->unk94 > LAST_SWING_FRONT) {
    tank->unk94 -= SWING_TURN;
    tank->qUnk8C += COS(ANGLE_ON_GROUND) * 3;
  }

  if ((tank->unk94 <= SWING_BACK)) {
    if (tank->unk9C == 0) {
      tank->unk9C = 1;

      m4aSongNumStart(SE_IMPACT);
      CreateScreenShake(0x800, 0x40, 0x100, -1, 0x80);
    }

    theta = (HALF_TURN - tank->unk94) & TURN_MASK;
    pullX = -((s32)((COS(ANGLE_ON_GROUND) - COS(theta)) * 3) >> 9);
    pullY = -((s32)((SIN(theta) - SIN(ANGLE_ON_GROUND)) * 3) >> 9);
  } else if (tank->unk94 > SWING_FRONT - 1) {
    if (tank->unk9C == 0) {
      tank->unk9C = 1;

      m4aSongNumStart(SE_IMPACT);
      CreateScreenShake(0x800, 0x40, 0x100, -1, 0x80);
    }

    theta = tank->unk94 & TURN_MASK;
    pullX = +((s32)((COS(ANGLE_ON_GROUND) - COS(theta)) * 3) >> 9);
    pullY = -((s32)((SIN(theta) - SIN(ANGLE_ON_GROUND)) * 3) >> 9);
  } else {
    if (tank->unk9C == 1) {
      tank->unk9C = 0;
    }

    if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
      tank->qUnk8C += TANK_SPEED;
    } else {
      tank->qUnk8C -= TANK_SPEED;
    }
  }

  worldX = TO_WORLD_POS(tank->base.meX, tank->base.regionX) + (tank->qUnk8C >> 8) + pullX;
  worldY = TO_WORLD_POS(me->y, tank->base.regionY) + pullY;

  s->frameFlags &= ~SPRITE_FLAG_OBJ_MODE_MASK;
  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gDispCnt &= ~DISPCNT_OBJWIN_ON;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }

  if (tank->unk9B == 0) {
    collPlayer = Coll_Player_Boss_1(s, worldX, worldY, &gStagePlayer);
    if (gNumSingleplayerCharacters == 2) {
      collPartner = Coll_Player_Boss_1(s, worldX, worldY, &gStagePartner);
    } else {
      collPartner = 0;
    }
    if ((collPlayer == HIT_ENEMY) || (collPartner == HIT_ENEMY)) {
      tank->unk9A++;
      tank->unk9B = TANK_SAFE_FRAMES;
      s2->variant = EGGMAN_HIT;
      tank->qUnk9E = BEATEN_THROW;

      {
        s32 before = gLevelScore;
        gLevelScore += TANK_SCORE;
        if (Div(gLevelScore, SCORE_PER_LIFE) != Div(before, SCORE_PER_LIFE) && gGameMode == 0) {
#ifndef MATCHING
          // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js addScore)
          if (sa_fixes_on()) gNumLives = sa_fixes_life_more(gNumLives); else
#endif
          gNumLives++;
        }
      }

      m4aSongNumStart(SE_EXPLOSION);

      for (i = 0; i < ARM_SEGMENTS; i++) {
        tank->tasksArm[i]->main = CODE(Task_80271E4);
      }

      tank->taskHammer->main = CODE(Task_8027600);
      tank->qUnk8C += pullX << 8;
      tank->qUnk90 = pullY << 8;

      tank->timer = 0;
      s->graphics.anim = ANIM_TANK_BODY_NO_BELT;
      s->variant = 0;

      THROW_BELT(ANIM_TANK_BELT_FRONT_L, -0x400);
      THROW_BELT(ANIM_TANK_BELT_FRONT_R, -0x400);
      THROW_BELT(ANIM_TANK_BELT_BACK_L, 0x400);
      THROW_BELT(ANIM_TANK_BELT_BACK_R, 0x400);

      gStageCamera.minX = gStageCamera.x;
      gStageCamera.maxX = gStageCamera.x + DISPLAY_WIDTH;
      gCurTask->main = CODE(Task_8026C44);
      CALL(gCurTask->main)();
      return;
    }
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  if (pullY == 0) {
    if (worldX < gStageCamera.minX - TANK_TURN_PAST) {
      s->frameFlags |= SPRITE_FLAG_X_FLIP;
      s2->frameFlags |= SPRITE_FLAG_X_FLIP;
    } else if (worldX > gStageCamera.maxX + TANK_TURN_PAST) {
      s->frameFlags &= ~SPRITE_FLAG_X_FLIP;
      s2->frameFlags &= ~SPRITE_FLAG_X_FLIP;
    }
  }

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  if (s->variant == BODY_BOUNCING) {
    s2->y--;
  }

  if (tank->unk9B != 0) {
    if (--tank->unk9B > TANK_FLASH_FRAMES) {
      if (!(tank->unk9B & 2) && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
        s->frameFlags |= SPRITE_FLAG_OBJ_WINDOW;
        gDispCnt |= DISPCNT_OBJWIN_ON;
        gWinRegs[5] = WINOUT_FLASH;
        gBldRegs.bldCnt = BLDCNT_FLASH;
        gBldRegs.bldY = BLDY_FLASH;
      }

      DisplaySprite(s);
      DisplaySprite(s2);
    } else if (tank->unk9B & 2) {
      DisplaySprite(s);
      DisplaySprite(s2);
    }
  } else {
    DisplaySprite(s);
    DisplaySprite(s2);
  }

  if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
    gArmRotation = tank->unk94 & TURN_MASK;
    gArmScaleX = SCALE_1;
    gArmScaleY = SCALE_1;
    gArmOffsetX = 0;
    gArmOffsetY = 0;
    gArmX = tank->s.x;
    gArmY = tank->s.y - ARM_ABOVE;
  } else {
    gArmRotation = tank->unk94 & TURN_MASK;
    gArmScaleX = SCALE_1;
    gArmScaleY = SCALE_1;
    gArmOffsetX = 0;
    gArmOffsetY = 0;
    gArmX = tank->s.x;
    gArmY = tank->s.y - ARM_ABOVE;
  }
}

/** A nut or a bolt of a random kind thrown from over a place, a random way up, and a puff of smoke at a random
 *  place around it. */
#define THROW_NUT_OR_BOLT(worldX, worldY)                                                               \
  {                                                                                                     \
    struct Task *t;                                                                                     \
    struct NutsAndBolts *bolts;                                                                         \
    struct Sprite *sprBolts;                                                                            \
    s32 rndIndex = PseudoRandom32() % NUTS_AND_BOLTS_KINDS;                                             \
    s32 rndTheta;                                                                                       \
    s32 a0, a1;                                                                                         \
    s32 rnd;                                                                                            \
    t = CreateNutsAndBoltsTask(0x2000, VramMalloc(sNutsAndBoltsTiles[rndIndex]),                        \
                               sNutsAndBoltsAnims[rndIndex], sNutsAndBoltsVariants[rndIndex],           \
                               CODE(TaskDestructor_NutsAndBolts));                                      \
    bolts = TASK_DATA(t);                                                                               \
    sprBolts = &bolts->s;                                                                               \
    bolts->qUnk30 = Q(worldX);                                                                          \
    bolts->qUnk34 = Q((worldY) - 0x20);                                                                 \
    sprBolts->frameFlags = SPRITE_PRIORITY(2);                                                          \
    sprBolts->oamFlags = SPRITE_OAM_ORDER(17);                                                          \
    bolts->qUnk3E = 40;                                                                                 \
    bolts->qUnk40 = 32;                                                                                 \
    rndTheta = PseudoRandom32();                                                                        \
    bolts->qUnk3A = (-(SIN(rndTheta & 0x1FF) * 0x600)) >> 0xE;                                          \
    bolts->qUnk38 = (-(COS(rndTheta & 0x1FF) * 0x600)) >> 0xE;                                          \
                                                                                                        \
    rnd = PseudoRandom32();                                                                             \
    a0 = Q(((worldX) + (0x3F & rnd)) - 0x20);                                                           \
    a1 = (((rnd & 0x3F0000) >> 0x10));                                                                  \
    a1 += 32;                                                                                           \
    sub_8017540(a0, Q(worldY) - Q(a1));                                                                 \
  }

/** Task_8026C44, 0x08026C14: a frame of the beaten tank thrown up and falling: on the ground it bounces a quarter
 *  as high, until it rests, and every eighth frame a nut or a bolt flies off it. */
void Task_8026C44(void) {
  struct EggHammerTank *tank;
  s32 res;
  struct Sprite *s;
  struct Sprite *s2;
  struct SpriteBase *base;
  struct MapEntity *me;
  s16 worldX;
  s16 worldY;

  tank = TASK_DATA(gCurTask);
  base = &tank->base;
  s = &tank->s;
  s2 = &tank->s2;
  me = base->me;
#ifndef MATCHING
  // its first frame is the one the tank is beaten on, the camera's bounds just closed in on the screen across: the
  // widescreen view's arena with them (boss1.js)
  if (tank->timer == 0) {
    // (declared where it's called, so the file's other twins are built as they were)
    void sa_wide_arena_across(int min_x, int max_x);
    sa_wide_arena_across(gStageCamera.minX, gStageCamera.maxX);
  }
#endif
  tank->qUnk9E += BEATEN_GRAVITY;
  tank->qUnk90 += tank->qUnk9E;
  worldX = TO_WORLD_POS(base->meX, base->regionX) + (tank->qUnk8C >> 8);
  worldY = TO_WORLD_POS(me->y, base->regionY) + (tank->qUnk90 >> 8);

  res = sa2__sub_801F100(worldY - 8, worldX, 1, 8, CODE(sa2__sub_801EC3C));
  if (res < 0) {
    tank->qUnk90 += res << 8;

    tank->qUnk9E = (tank->qUnk9E >> 2) - tank->qUnk9E;
    if (tank->qUnk9E > -0x100) {
      tank->qUnk9E = 0;
      gCurTask->main = CODE(Task_8026ED0);
    }
  }
  s->frameFlags &= ~SPRITE_FLAG_OBJ_MODE_MASK;
  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    gDispCnt &= ~DISPCNT_OBJWIN_ON;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  }
  tank->timer++;

  if (!(tank->timer & 7)) {
    THROW_NUT_OR_BOLT(worldX, worldY);
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  if (s->variant == BODY_BOUNCING) {
    s2->y--;
  }

  DisplaySprite(s);
  DisplaySprite(s2);
}

/** Task_8026ED0, 0x08026EA0: a frame of the beaten tank at rest, a nut or a bolt flying off it every eighth frame,
 *  until Eggman flies off in his car, the capsule comes, and the tank's task ends. */
void Task_8026ED0(void) {
  struct EggHammerTank *tank;
  struct Sprite *s;
  struct Sprite *s2;
  struct SpriteBase *base;
  struct MapEntity *me;
  s16 worldX;
  s16 worldY;

  tank = TASK_DATA(gCurTask);
  base = &tank->base;
  s = &tank->s;
  s2 = &tank->s2;
  me = base->me;

  worldX = TO_WORLD_POS(base->meX, base->regionX) + (tank->qUnk8C >> 8);
  worldY = TO_WORLD_POS(me->y, base->regionY) + (tank->qUnk90 >> 8);

  if (tank->timer++ > BEATEN_FRAMES) {
    CreatePostBossEggMobile(worldX, worldY - 32);
    CreateBossCapsule(worldX, worldY);
    gMusicRequest = MUSIC_REQUEST_BOSS_BEATEN;
    TaskDestroy(gCurTask);
    return;
  }

  if (!(tank->timer & 7)) {
    THROW_NUT_OR_BOLT(worldX, worldY);
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  s2->x = s->x;
  s2->y = s->y;

  UpdateSpriteAnimation(s);
  UpdateSpriteAnimation(s2);

  if (s->variant == BODY_BOUNCING) {
    s2->y--;
  }

  DisplaySprite(s);
  DisplaySprite(s2);
}

/** CreateEHTArm, 0x080270D0: the task of one segment of the arm, with its sprite, as far along the arm as its
 *  number says. */
struct Task *CreateEHTArm(u8 segment) {
  struct Task *t;
  struct EHTArm *arm;
  struct Sprite *s;
  struct EHTTransform *tf;

  t = TaskCreate(CODE(Task_EHTArm), sizeof(struct EHTArm), 0x2000 | segment, 0, CODE(TaskDestructor_EHTArm));
  arm = TASK_DATA(t);
  s = &arm->s;
  tf = &arm->transform;
  arm->segment = segment;

  s->x = 0;
  s->y = 0;
  s->graphics.dest = VramMalloc(TILES_HAMMER_SEGMENT);
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_HAMMER_SEGMENT;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = ARM_FRAME_FLAGS;

  tf->rotation = 0;
  tf->scaleX = SCALE_1;
  tf->scaleY = SCALE_1;
  tf->x = segment * ARM_SEGMENT_LENGTH;
  tf->y = 0;

  UpdateSpriteAnimation(s);

  return t;
}

/** CreateEHTHammer, 0x080273B4: the hammer's task, with its sprite, at the arm's end. */
struct Task *CreateEHTHammer(void) {
  struct Task *t;
  struct EHTArm *hammer;
  struct Sprite *s;
  struct EHTTransform *tf;

  t = TaskCreate(CODE(Task_EHTHammer), sizeof(struct EHTArm), HAMMER_PRIORITY, 0, CODE(TaskDestructor_EHTHammer));
  hammer = TASK_DATA(t);
  s = &hammer->s;
  tf = &hammer->transform;

  s->x = 0;
  s->y = 0;
  s->graphics.dest = VramMalloc(TILES_HAMMER);
  s->oamFlags = SPRITE_OAM_ORDER(17);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_HAMMER;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = ARM_FRAME_FLAGS;

  tf->rotation = 0;
  tf->scaleX = SCALE_1;
  tf->scaleY = SCALE_1;
  tf->x = HAMMER_DISTANCE;
  tf->y = 0;

  UpdateSpriteAnimation(s);

  return t;
}

/** Task_80271E4, 0x080271B4: a segment thrown off the beaten tank: it starts where the arm had it, the first one
 *  going left and the others right, and falls from the same frame on. */
void Task_80271E4(void) {
  struct EHTArm *arm;
  struct Sprite *s;
  struct EHTTransform *tf;
  s32 along, down;
  s16 x, y;
  u8 segment;

  arm = TASK_DATA(gCurTask);
  s = &arm->s;
  tf = &arm->transform;
  tf->rotation = 0;

  segment = arm->segment;
  along = segment * (COS(gArmRotation) * ARM_SEGMENT_LENGTH);
  down = segment * (SIN(gArmRotation) * ARM_SEGMENT_LENGTH);
  x = (along >> 0xE) + (gStageCamera.x + gArmX);
  y = (down >> 0xE) + (gStageCamera.y + gArmY);
  arm->unk3C = x;
  arm->unk3E = y;

  if (arm->segment & 1) {
    arm->qUnk4C = +THROWN_SPEED_X;
  } else {
    arm->qUnk4C = -THROWN_SPEED_X;
  }

  arm->qUnk4E = THROWN_SPEED_Y;
  arm->qUnk44 = 0;
  arm->qUnk48 = 0;
  arm->unk40 = 0;
  s->frameFlags &= ~SPRITE_FLAG_ROT_SCALE;
  gCurTask->main = CODE(Task_80272D0);
  CALL(gCurTask->main)();
}

/** Task_80272D0, 0x080272A0: a frame of a thrown segment falling for three seconds: it bounces a quarter as high
 *  off the ground, turns back at the screen's edges, and leaves a puff of smoke every eighth frame. */
void Task_80272D0(void) {
  s32 x;
  struct EHTArm *arm;
  struct Sprite *s;

  arm = TASK_DATA(gCurTask);
  s = &arm->s;

  if (arm->unk40++ > THROWN_FRAMES) {
    TaskDestroy(gCurTask);
    return;
  }
  arm->qUnk4E += BEATEN_GRAVITY;
  arm->qUnk44 += arm->qUnk4C;
  arm->qUnk48 += arm->qUnk4E;

  if (arm->qUnk4E > 0) {
    s32 res = sa2__sub_801F100(arm->unk3E + (arm->qUnk48 >> 8), arm->unk3C + (arm->qUnk44 >> 8), 1, 8,
                               CODE(sa2__sub_801EC3C));
    if (res < 0) {
      arm->qUnk48 = arm->qUnk48 + (res << 8);
      arm->qUnk4E = (arm->qUnk4E >> 2) - arm->qUnk4E;
    }
  }

  x = arm->unk3C + (arm->qUnk44 >> 8);
  if ((x > (s32)(gStageCamera.x + DISPLAY_WIDTH)) || (x < gStageCamera.x)) {
    arm->qUnk4C = -arm->qUnk4C;
  }

  if (!(arm->unk40 & 0x7)) {
    sub_8017540((arm->unk3C << 8) + arm->qUnk44, (arm->unk3E << 8) + arm->qUnk48);
  }

  s->x = (s16)((((s32)arm->qUnk44 >> 8) + arm->unk3C) - (u16)gStageCamera.x);
  s->y = (s16)((((s32)arm->qUnk48 >> 8) + arm->unk3E) - (u16)gStageCamera.y);
  DisplaySprite(s);
}

/** Task_EHTHammer, 0x0802747C: a frame of the hammer on the arm's end: turned as the swing has it, and hurting a
 *  character whose body is in it while the tank isn't flashing, which makes Eggman laugh. */
void Task_EHTHammer(void) {
  struct EggHammerTank *tank;
  struct EHTHammer *hammer;
  struct Sprite *s;
  struct Sprite *sprTank;
  struct EHTTransform *tf;
  u32 resPartner;
  s16 x, y;
  s32 res;

  hammer = TASK_DATA(gCurTask);
  s = &hammer->s;
  tf = &hammer->transform;
  tank = TASK_DATA(TASK_AT(gCurTask->parent));
  sprTank = &tank->s2;
  tf->rotation = 0;

  if (tank->unk94 < 0) {
    s16 past = -tank->unk94 - HALF_TURN;
    if (past > 0) {
      tf->rotation = past;
    }
  } else if (tank->unk94 > 0) {
    tf->rotation = -tank->unk94;
  }
  UnusedTransform(s, tf);

  {
    // how far along and down the arm's end is, in the registers the original's compiler kept them in
#ifdef MATCHING
    register s32 x32 asm("r1");
    register s32 y32 asm("r2");
#else
    s32 x32;
    s32 y32;
#endif
    x32 = COS(gArmRotation) * 3;
    y32 = SIN(gArmRotation) * 3;
    x = (x32 >> 9) + (gArmX + gStageCamera.x);
    y = (y32 >> 9) + (gArmY + gStageCamera.y);
  }
  if (tank->unk9B == 0) {
    res = Coll_Player_Entity_Intersection(s, x, y, &gStagePlayer);
    if (gNumSingleplayerCharacters == 2) {
      resPartner = Coll_Player_Entity_Intersection(s, x, y, &gStagePartner);
    } else {
      resPartner = 0;
    }
    if (res == COLL_BODY_INSIDE) {
      Coll_DamagePlayer(&gStagePlayer);
      sprTank->variant = EGGMAN_LAUGHING;
    }
    if (resPartner == COLL_BODY_INSIDE) {
      Coll_DamagePlayer(&gStagePartner);
      sprTank->variant = EGGMAN_LAUGHING;
    }
  }
  DisplaySprite(s);
}

/** Task_8027600, 0x080275D0: the hammer thrown off the beaten tank: it starts where the arm had it, going towards
 *  the screen's middle, and falls spinning from the same frame on. */
void Task_8027600(void) {
  struct EggHammerTank *tank;
  struct EHTHammer *hammer;
  struct EHTTransform *tf;
  s16 x, y;

  hammer = TASK_DATA(gCurTask);
  tf = &hammer->transform;
  tank = TASK_DATA(TASK_AT(gCurTask->parent));
  tf->rotation = 0;

  if (tank->unk94 < 0) {
    s16 past = -tank->unk94 - HALF_TURN;
    if (past > 0) {
      tf->rotation = past;
    }
  } else if (tank->unk94 > 0) {
    tf->rotation = -tank->unk94;
  }
  tf->rotation += gArmRotation;

  {
    // how far along and down the arm's end is, in the registers the original's compiler kept them in
#ifdef MATCHING
    register s32 x32 asm("r1");
    register s32 y32 asm("r2");
#else
    s32 x32;
    s32 y32;
#endif
    x32 = COS(gArmRotation) * 3;
    y32 = SIN(gArmRotation) * 3;
    x = (x32 >> 9) + (gArmX + gStageCamera.x);
    y = (y32 >> 9) + (gArmY + gStageCamera.y);
    hammer->unk3C = x;
    hammer->unk3E = y;
  }

  if (x < gStageCamera.x + (DISPLAY_WIDTH / 2)) {
    hammer->qUnk4C = +THROWN_SPEED_X;
  } else {
    hammer->qUnk4C = -THROWN_SPEED_X;
  }
  hammer->qUnk4E = THROWN_SPEED_Y;

  hammer->qUnk44 = 0;
  hammer->qUnk48 = 0;
  hammer->unk40 = 0;
  hammer->unk42 = HAMMER_SPIN;

  gCurTask->main = CODE(Task_8027714);
  CALL(gCurTask->main)();
}

/** Task_8027714, 0x080276E4: a frame of the thrown hammer falling and spinning for three seconds: it bounces a
 *  quarter as high off the ground, spinning the other way after, and leaves a puff of smoke every eighth frame. */
void Task_8027714(void) {
  struct Sprite *s;
  struct EHTTransform *tf;

  struct EHTHammer *hammer = TASK_DATA(gCurTask);
  s = &hammer->s;
  tf = &hammer->transform;

  if (hammer->unk40++ > THROWN_FRAMES) {
    TaskDestroy(gCurTask);
    return;
  }
  hammer->qUnk4E += BEATEN_GRAVITY;
  hammer->qUnk44 += hammer->qUnk4C;
  hammer->qUnk48 += hammer->qUnk4E;

  if (hammer->qUnk4E > 0) {
    s32 res = sa2__sub_801F100(hammer->unk3E + (hammer->qUnk48 >> 8), hammer->unk3C + (hammer->qUnk44 >> 8), 1, 8,
                               CODE(sa2__sub_801EC3C));
    if (res < 0) {
      hammer->qUnk48 = hammer->qUnk48 + (res << 8);
      hammer->qUnk4E = (hammer->qUnk4E >> 2) - hammer->qUnk4E;
      hammer->unk42 = -hammer->unk42;
    }
  }

  if (!(hammer->unk40 & 0x7)) {
    sub_8017540((hammer->unk3C << 8) + hammer->qUnk44, (hammer->unk3E << 8) + hammer->qUnk48);
  }

  s->x = (s16)((((s32)hammer->qUnk44 >> 8) + hammer->unk3C) - (u16)gStageCamera.x);
  s->y = (s16)((((s32)hammer->qUnk48 >> 8) + hammer->unk3E) - (u16)gStageCamera.y);

  tf->rotation = (tf->rotation + hammer->unk42) & TURN_MASK;
  tf->x = s->x;
  tf->y = s->y;
  TransformSprite(s, tf);
  DisplaySprite(s);
}

/** Task_EggHammerTankMain, 0x08027838: the tank waiting, and then its arm and its hammer made, and its fight begun
 *  in the same frame. */
void Task_EggHammerTankMain(void) {
  struct EggHammerTank *tank;
  u8 i;

  tank = TASK_DATA(gCurTask);
  if (tank->timer++ > TANK_ARM_WAIT) {
    for (i = 0; i < ARM_SEGMENTS; i++) {
      tank->tasksArm[i] = CreateEHTArm(i);
    }
    tank->taskHammer = CreateEHTHammer();

    gCurTask->main = CODE(Task_802611C);
    CALL(gCurTask->main)();
  }
}

/** TaskDestructor_EggHammerTank, 0x08027898: the tank gone, its two sprites' tiles given back, and the window and
 *  the blending it used put away unless the player has just lost a life. */
void TaskDestructor_EggHammerTank(struct Task *t) {
  struct EggHammerTank *tank = TASK_DATA(t);

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    TIME(0x08027898, 0x080278C6, 0x08006C35, IW, IW, IW, IW, IW, IW, IW, IW);
    gDispCnt &= ~DISPCNT_OBJWIN_ON;
    gWinRegs[5] = 0;
    gBldRegs.bldCnt = 0;
    gBldRegs.bldY = 0;
  } else {
    TIME(0x08027898, 0x080278AC, 0x080278C3, IW, IW);
    TIME(0x080278C2, 0x080278C6, 0x08006C35, IW);
  }

  VramFree(tank->s.graphics.dest);
  TIME(0x080278C8, 0x080278CC, 0x08006C35, IW);
  VramFree(tank->s2.graphics.dest);
  TIME(0x080278CE, 0x080278D2, BACK);
}

/** Task_EHTArm, 0x080278E8: a frame of a segment before the fight moves it: drawn with no turn. */
void Task_EHTArm(void) {
  struct EHTArm *arm;
  struct Sprite *s;
  struct EHTTransform *tf;

  arm = TASK_DATA(gCurTask);
  s = &arm->s;

  tf = &arm->transform;
  tf->rotation = 0;

  UnusedTransform(s, tf);
  DisplaySprite(s);
}

/** TaskDestructor_EHTArm, 0x08027918: a segment gone, its tiles given back. */
void TaskDestructor_EHTArm(struct Task *t) {
  struct EHTArm *arm = TASK_DATA(t);
  TIME(0x08027918, 0x08027926, 0x08006C35, IW, IW);
  VramFree(arm->s.graphics.dest);
  TIME(0x08027928, 0x0802792A, BACK);
}

/** TaskDestructor_EHTHammer, 0x0802792C: the hammer gone, its tiles given back. */
void TaskDestructor_EHTHammer(struct Task *t) {
  struct EHTArm *hammer = TASK_DATA(t);
  TIME(0x0802792C, 0x0802793A, 0x08006C35, IW, IW);
  VramFree(hammer->s.graphics.dest);
  TIME(0x0802793C, 0x0802793E, BACK);
}
