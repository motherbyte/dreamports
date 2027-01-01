// The party balloon: a blue, red or yellow balloon floating in the air that pops when a character touches it,
// bouncing them up like a spring. In a game of several consoles, the others are told, and pop theirs too.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "party_balloon.h"
#include "time_objects.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void *CreateRoomEvent(void);
void Task_PartyBalloonPopped(void);
void TaskDestructor_PartyBalloon(struct Task *t);

extern struct PlayerSpriteInfo gUnknown_03005BE0;   // the player's body sprite
extern struct PlayerSpriteInfo gUnknown_03005C30;   // the partner's body sprite

// its colours, by its entity's first number, and the sprite of each, which take the same tiles
#define BALLOON_BLUE 0
#define BALLOON_RED 1
#define BALLOON_YELLOW 2
#define ANIM_BALLOON_BLUE 479
#define ANIM_BALLOON_RED 480
#define ANIM_BALLOON_YELLOW 481
#define TILES_BALLOON 18
// its variant popping
#define VARIANT_POPPED 1
// how many frames it takes to pop
#define POP_FRAMES 33
// the sound of it popping
#define SE_BALLOON_POP 189
// a balloon another console in the game has popped
#define MAP_ENTITY_SET_OFF_ELSEWHERE -3
// what this console tells the others when it pops one
#define ROOMEVENT_BALLOON_POPPED 1
// a player's state: in the air, curled up, standing on an object, turning with its run, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_100 0x100
#define MOVESTATE_IA_OVERRIDE 0x400000
// the pose of a spring's jump
#define CHARSTATE_SPRING_B 21
// how fast a balloon throws a character up, 6 pixels a frame, in 256ths of a pixel
#define BOUNCE_SPEED -0x600

/** The body sprite of the player or the partner, chosen again at each use, as PLAYER_AT chooses the character. */
#ifdef MATCHING
#define BODY_SPRITE_AT(i) ((i) != 0 ? gUnknown_03005C30 : gUnknown_03005BE0)
#else
#define BODY_SPRITE_AT(i) (*((i) != 0 ? &gUnknown_03005C30 : &gUnknown_03005BE0))
#endif

/** The balloon's task: its entity, its sprite, a word it clears, and how many frames are left of its popping. */
struct PartyBalloon {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 unk3C;
  /* 0x40 */ u8 popFrames;
};

/** What this console tells the others when it pops a balloon: which, by its region and its number. */
struct RoomEvent_BalloonPopped {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 x;
  /* 0x02 */ u8 y;
  /* 0x03 */ u8 id;
  /* 0x04 */ u8 unk4;
};

/** CreateEntity_PartyBalloon, 0x0807EB3C: the balloon's task for its entity on the map, in the colour its entity's
 *  first number gives. */
void CreateEntity_PartyBalloon(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_PartyBalloon), sizeof(struct PartyBalloon), 0x2000, 0,
                              CODE(TaskDestructor_PartyBalloon));
  struct PartyBalloon *balloon = TASK_DATA(t);
  struct Sprite *s = &balloon->s;

  balloon->base.regionX = regionX;
  balloon->base.regionY = regionY;
  balloon->base.me = me;
  balloon->base.meX = me->x;
  balloon->base.id = id;

  balloon->unk3C = 0;
  balloon->popFrames = 0;

  // the sprite's place is where it is in the stage, until its task puts it on the screen
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);

  s->graphics.dest = VramMalloc(TILES_BALLOON);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;

  switch ((s8)me->d[0]) {
    case BALLOON_BLUE: {
      s->graphics.anim = ANIM_BALLOON_BLUE;
    } break;

    case BALLOON_RED: {
      s->graphics.anim = ANIM_BALLOON_RED;
    } break;

    case BALLOON_YELLOW: {
      s->graphics.anim = ANIM_BALLOON_YELLOW;
    } break;
  }

  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
}

/** Task_PartyBalloon, 0x0807EC50: the balloon floating. Each character touching it, unless held by an object, is
 *  thrown up 6 pixels a frame in a spring's jump, standing up, no longer flying, boosting, curled up or on an object,
 *  and it pops, with its sound, telling the other consoles of a game of several. A balloon another console has
 *  popped pops here too. Off the screen it goes. */
void Task_PartyBalloon(void) {
  struct PartyBalloon *balloon = TASK_DATA(gCurTask);
  struct Sprite *s = &balloon->s;
  struct MapEntity *me = balloon->base.me;
  s16 worldX, worldY;
  s32 i;
  s32 popped;   // the variant of a balloon popping, kept at hand through the loop

  worldX = TO_WORLD_POS(balloon->base.meX, balloon->base.regionX);
  worldY = TO_WORLD_POS(me->y, balloon->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME(0x0807EC50, 0x0807ECA8, (u16)(s->x + 128) > 240 + 256 ? 0x0807ECBFu : 0x0807ECABu, IW, IW, IW, IW, IW, EW, IW,
       IW, IW, IW, IW);
  TIME_RANGE(s->x, s->y, 0x0807ECAA, 0x0807ECB2, 1, 0x0807ECB4, 0x0807ECBC, 0, 0x0807ECBFu, 0x0807ECD5u);
  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, balloon->base.meX);
    TIME(0x0807ECBE, 0x0807ECC8, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0807ECCA, 0x0807ECCA, 0x0807EF01u);
    TIME(0x0807EF00, 0x0807EF0E, BACK);
    return;
  }

  i = 0;
  TIME(0x0807ECD4, 0x0807ECE4, 0x0807ECE7u);
  do {
#ifndef MATCHING
    int hit = FALSE;   // for the console's time: whether it was touched, or -1 when it popped with nobody to tell
#endif

    popped = VARIANT_POPPED;
    TIME_PICK(i, 0x0807ECE6, 0x0807ECF2);
    TIME(0x0807ECF6, 0x0807ECFA, 0x0800CE35u);
    if (Coll_Player_Entity_Intersection(s, worldX, worldY, &PLAYER_AT(i))) {
#ifndef MATCHING
      hit = TRUE;
#endif
      TIME(0x0807ECFC, 0x0807ECFE, 0x0807ED03u);
      TIME_EITHER(i, 0x0807ED02, 0x0807ED04, 0x0807ED06, 0x0807ED08, 0x0807ED14, 0x0807ED16, 0x0807ED19u, IW);
      TIME(0x0807ED18, 0x0807ED20, (PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE) ? 0x0807ED23u : 0x0807ED25u);
#ifndef MATCHING
      if (PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE) TIME(0x0807ED22, 0x0807ED22, 0x0807EEA9u);
#endif
      if (!(PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE)) {
        TIME_PICK(i, 0x0807ED24, 0x0807ED28);
        TIME(0x0807ED2C, 0x0807ED2E, 0x08046CB9u);
        Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
#ifndef MATCHING
        TIME_EITHER(i, 0x0807ED30, 0x0807ED32, 0x0807ED34, 0x0807ED3E, 0x0807ED48, 0x0807ED54, 0x0807ED57u, IW, IW);
        TIME_EITHER(i, 0x0807ED56, 0x0807ED58, 0x0807ED5A, 0x0807ED62, 0x0807ED64, 0x0807ED6E, 0x0807ED71u, IW, IW);
        TIME_EITHER(i, 0x0807ED70, 0x0807ED72, 0x0807ED74, 0x0807ED7C, 0x0807ED84, 0x0807ED8E, 0x0807ED91u, IW, IW);
        TIME_EITHER(i, 0x0807ED90, 0x0807ED92, 0x0807ED94, 0x0807ED9E, 0x0807EDA4, 0x0807EDB0, 0x0807EDB3u, IW, IW);
        TIME_EITHER(i, 0x0807EDB2, 0x0807EDB4, 0x0807EDB6, 0x0807EDC0, 0x0807EDC2, 0x0807EDCE, 0x0807EDD1u, IW, IW);
        TIME_PICK(i, 0x0807EDD0, 0x0807EDD4);
        TIME(0x0807EDD8, 0x0807EDDC, 0x08045139u);
#endif

        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        PLAYER_AT(i).moveState &= ~MOVESTATE_100;
        PLAYER_AT(i).moveState &= ~MOVESTATE_SPIN_ATTACK;
        PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
        STAND_UP(&PLAYER_AT(i));
#ifndef MATCHING
        TIME_PICK(i, 0x0807EDDE, 0x0807EDE2);
        TIME_PICK(i, 0x0807EDE6, 0x0807EDF0, IW);
        TIME(0x0807EDF4, 0x0807EDFA, i == 0 ? 0x0807EE0Du : 0x0807EDFDu, IW);
        if (i == 0) TIME(0x0807EE0C, 0x0807EE10, 0x0807EE13u, IW);
        else TIME(0x0807EDFC, 0x0807EE02, 0x0807EE13u, IW);
        TIME_EITHER(i, 0x0807EE12, 0x0807EE14, 0x0807EE16, 0x0807EE1A, 0x0807EE20, 0x0807EE22, 0x0807EE25u);
        TIME(0x0807EE24, 0x0807EE28, i == 0 ? 0x0807EE35u : 0x0807EE2Bu, IW);
        if (i == 0) TIME(0x0807EE34, 0x0807EE34, 0x0807EE37u);
        else TIME(0x0807EE2A, 0x0807EE2C, 0x0807EE37u);
        TIME_PICK(i, 0x0807EE36, 0x0807EE58, IW, IW, IW, IW);
        TIME(0x0807EE5C, 0x0807EE60, 0x08045139u);
#endif
        PLAYER_AT(i).speedAirY = BOUNCE_SPEED;
        PLAYER_AT(i).unk40 = CHARSTATE_SPRING_B;

        // the character's body sprite's animation started over
        BODY_SPRITE_AT(i).s.prevVariant = 0xFF;

        balloon->popFrames = POP_FRAMES;
        s->prevVariant = 0xFF;
        s->variant = popped;
        STAND_UP(&PLAYER_AT(i));

        TIME_PICK(i, 0x0807EE62, 0x0807EE66);
        TIME_PICK(i, 0x0807EE6A, 0x0807EE72, IW);
        TIME(0x0807EE76, 0x0807EE7E, 0x080977E5u, IW);
        m4aSongNumStart(SE_BALLOON_POP);
        gCurTask->main = CODE(Task_PartyBalloonPopped);

        TIME(0x0807EE80, 0x0807EE8E, gGameMode > 1 ? 0x0807EE91u : 0x0807EEE5u, IW, IW, IW);
        if (gGameMode > 1) {
          struct RoomEvent_BalloonPopped *roomEvent;
          TIME(0x0807EE90, 0x0807EE92, 0x080182B1u);
          roomEvent = CreateRoomEvent();
          roomEvent->type = ROOMEVENT_BALLOON_POPPED;
          roomEvent->x = balloon->base.regionX;
          roomEvent->y = balloon->base.regionY;
          roomEvent->id = balloon->base.id;
          roomEvent->unk4 = 1;
          TIME(0x0807EE94, 0x0807EEA6, 0x0807EEA9u, IW, IW, IW, IW, IW, IW, IW, IW, IW);
        }
#ifndef MATCHING
        if (gGameMode <= 1) hit = -1;
#endif
      }
    }
#ifndef MATCHING
    if (!hit) {
      TIME(0x0807ECFC, 0x0807ECFE, 0x0807ED01u);
      TIME(0x0807ED00, 0x0807ED00, 0x0807EEA9u);
    }
    if (hit != -1) TIME(0x0807EEA8, 0x0807EEAE, gGameMode > 1 ? 0x0807EEB1u : 0x0807EEE5u, IW);
    if (gGameMode > 1)
      TIME(0x0807EEB0, 0x0807EEBC, (s8)me->x == MAP_ENTITY_SET_OFF_ELSEWHERE ? 0x0807EEBFu : 0x0807EEE5u, EW);
#endif

    if (gGameMode > 1 && ((s8)me->x == MAP_ENTITY_SET_OFF_ELSEWHERE)) {
      balloon->popFrames = POP_FRAMES;
      s->prevVariant = 0xFF;
      s->variant = popped;

      TIME(0x0807EEBE, 0x0807EEDA, 0x080977E5u, IW, IW, IW);
      m4aSongNumStart(SE_BALLOON_POP);
      gCurTask->main = CODE(Task_PartyBalloonPopped);
      TIME(0x0807EEDC, 0x0807EEE2, 0x0807EEE5u, IW, IW);
    }
    TIME(0x0807EEE4, 0x0807EEF0, i + 1 < (s8)gUnknown_03005088 ? 0x0807EEF3u : 0x0807EEF5u, IW);
#ifndef MATCHING
    if (i + 1 < (s8)gUnknown_03005088) TIME(0x0807EEF2, 0x0807EEF2, 0x0807ECE7u);
#endif
  } while (++i < (s8)gUnknown_03005088);

  TIME(0x0807EEF4, 0x0807EEF8, 0x080034CDu);
  UpdateSpriteAnimation(s);
  TIME(0x0807EEFA, 0x0807EEFE, 0x08004159u);
  DisplaySprite(s);
  TIME(0x0807EF00, 0x0807EF0E, BACK);
}
