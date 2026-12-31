// The players of a multiplayer round, as every console sees them, itself among them: where the packets say each one is
// and how they look, and what touching another one does.
#include "stage_init.h"
#include "item_tasks.h"
#include "malloc.h"
#include "multiplayer.h"
#include "sprite.h"
#include "task.h"

// gGameMode's rounds between consoles
#define GAME_MODE_RACE 2
#define GAME_MODE_TEAM_RACE 3
#define GAME_MODE_CHAO_HUNT 4
#define GAME_MODE_TEAM_CHAO_HUNT 5
#define GAME_MODE_SINGLE_PAK 6
#define IS_TEAM_MODE() (gGameMode == GAME_MODE_TEAM_RACE || gGameMode == GAME_MODE_TEAM_CHAO_HUNT)

#define FIRST_CHAO_LEVEL 14
#define LEVEL_CHAO_4 16
#define SIO_KIND_ROUND 0x1000
#define NO_RANK -1
#define NUM_CHAO 3

// a player's own flags: unk5C
#define MP_FINISHED 0x1
#define MP_2 0x2
#define MP_CARRIED 0x4
#define MP_CHAO(i) (0x10000 << (i))
#define MP_ANY_CHAO 0x70000

// what a packet says of how a player looks: unk54
#define LOOK_TURNED 0x1
#define LOOK_FLIP_X 0x2
#define LOOK_4 0x4
#define LOOK_FLIP_Y 0x8
#define LOOK_PRIORITY 0x30
#define LOOK_HIDDEN 0x40
#define LOOK_LAYER 0x80
#define LOOK_100 0x100
#define LOOK_CARRIER 0x600
#define LOOK_NEW_ANIM 0x800

// what each has: unk57, and itemEffect of this console's own
#define ITEM_SHIELD 0x01
#define ITEM_INVINCIBLE 0x02
#define ITEM_SPEED_UP 0x04
#define ITEM_MAGNETIC_SHIELD 0x08
#define ITEM_SLOW_DOWN 0x10
#define ITEM_20 0x20
#define ITEM_CONFUSION 0x40
#define ITEM_TELEPORT 0x80

#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_20 0x20
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_SPINDASH 0x400
#define MOVESTATE_400000 0x400000

#define CHARSTATE_WALK 4

// what two players touching gives
#define TOUCH_HIT 0x1
#define TOUCH_HURT 0x2
#define TOUCH_STOOD 0x8
#define TOUCH_20 0x20
#define TOUCH_10000 0x10000
#define TOUCH_RIGHT 0x20000
#define TOUCH_LEFT 0x40000
#define TOUCH_BELOW 0x100000
#define TOUCH_200000 0x200000

#define SPRITE_FLAG_X_FLIP 0x400
#define SPRITE_FLAG_Y_FLIP 0x800
#define SPRITE_FLAG_TURNED 0x20
#define SPRITE_FLAG_MATRIX 0x1F
#define SPRITE_FLAG_OBJ_MODE 0x180
#define SPRITE_FLAG_OBJ_WINDOW 0x100
#define SPRITE_FLAG_PRIORITY 0x3000

#define STAGE_FLAG_1 0x1
#define STAGE_FLAG_GRAVITY_INVERTED 0x80
#define GRAVITY_IS_INVERTED() (gStageFlags & STAGE_FLAG_GRAVITY_INVERTED)

#define ANIM_SONIC_DASH 18
#define ANIM_AMY_HAMMER 348
#define ANIM_AMY_BIG_HAMMER 353

#define ABS(value) ((value) >= 0 ? (value) : -(value))
/** Frames without a player's packet before the round ends in an error, and frames after a touch before the next one. */
#define MAX_MISSED_FRAMES 30
#define TOUCH_WAIT 30

/** The team a player is in, 0 or 1. */
#define TEAM(id) ((gMultiplayerConnections & (0x10 << (id))) >> ((id) + 4))
#define IN_OTHER_TEAM(player) (TEAM((player)->unk56) != TEAM(SIO_ID()))

/** A Chao of the round, as far as this file names it. */
struct MpChao {
  /* 0x00 */ u8 filler0[0x41];
  /* 0x41 */ u8 carrier;
};

struct MP2KPlayerState;
extern struct MP2KPlayerState gMPlayInfo_BGM;

/** Where a player starts: in each act, then in each course of the Chao hunts for each place on the link. */
extern const s16 gUnknown_084A6DEC[][2];
extern const s16 gUnknown_084A6E34[][MAX_PLAYERS][2];
/** The first animation of each character. */
extern const u16 gPlayerCharacterIdleAnims[NUM_CHARACTERS];
extern u8 gOamMatrixIndex;           // the next of the console's matrices a turned sprite takes

void TransformSprite(struct Sprite *s, struct MpTransform *transform);
void LinkCommunicationError(void);
void m4aMPlayTempoControl(struct MP2KPlayerState *mplayInfo, u16 tempo);
struct Task *CreateItemTask_Confusion(s8 playerId);
u32 sa2__sub_800D0A0(struct Sprite *s, s16 x, s16 y, s16 qSpeedX, s16 qSpeedY, u8 layer, u8 throws);
u32 sa2__sub_800DA4C(struct Sprite *s, s16 x, s16 y, s32 qSpeedX, s32 qSpeedY, u8 layer);
bool32 sa2__sub_800DD54(struct StagePlayer *p);
bool32 sa2__sub_800DE44(struct StagePlayer *p);
void sa2__sub_801707C(void);
void sa2__sub_8017670(void);
void sa2__sub_8017F34(void);
u32 sa2__sub_80181E0(void);
void sa2__sub_8018120(void);
void LaunchPlayer(s16 qSpeedAirY);

void CreateMultiplayerPlayer(u8 id);
void Task_CreateMultiplayerPlayer(void);
void sa2__sub_8016D20(void);
void sa2__sub_8017C28(void);
bool32 sa2__sub_8018300(void);
void TaskDestructor_MultiplayerPlayer(struct Task *t);

/** CreateMultiplayerPlayer, 0x080130A4: a player of the round, at the start their mode, course and place on the link or
 *  team give them. */
void CreateMultiplayerPlayer(u8 id) {
  struct Task *t = TaskCreate(CODE(Task_CreateMultiplayerPlayer), sizeof(struct MpPlayer), 0x2000, 0,
                              CODE(TaskDestructor_MultiplayerPlayer));
  struct MpPlayer *player = TASK_DATA(t);
  struct Sprite *s;
  struct MpTransform *transform;
  u32 own;

  player->unk56 = id;
  player->unk54 = 0;
  player->unk44 = 0;
  player->unk48 = 0;
  player->unk66 = 0;
  player->unk68 = 0;
  player->unk6A = 0;
  if (id != SIO_ID()) {
    player->unk60 = 30;
  } else {
    player->unk60 = 0;
  }
  player->unk57 = ITEM_TELEPORT;
  player->unk61 = 0;
  player->unk5C = 0;
  player->unk64 = player->unk56;
  if (gGameMode != GAME_MODE_SINGLE_PAK) {
    player->unk5C |= MP_2;
  }
  player->x = 0;
  player->y = 0;

  if (gGameMode < GAME_MODE_RACE || gGameMode == GAME_MODE_RACE || gGameMode == GAME_MODE_TEAM_RACE) {
    player->x = gUnknown_084A6DEC[gCurrentLevel][0];
    player->y = gUnknown_084A6DEC[gCurrentLevel][1];
  } else if (gGameMode == GAME_MODE_CHAO_HUNT) {
    u32 place = SIO_ID();
    player->x = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][place][0];
    player->y = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][place][1];
  } else if (gGameMode == GAME_MODE_TEAM_CHAO_HUNT) {
    own = SIO_ID();
    if (gCurrentLevel == LEVEL_CHAO_4) {
      player->x = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][SIO_ID()][0];
      player->y = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][SIO_ID()][1];
    } else {
      // the team's two starts, and its players side by side from there
      u32 mates;
      u32 i;
      u32 team = (gMultiplayerConnections & (0x10 << own)) >> (own + 4);

      mates = 0;
      for (i = 0; i < own; i++) {
        bool32 other = (gMultiplayerConnections & (0x10 << i)) >> (i + 4);
        if (other == team) {
          mates++;
        }
      }
      if (team == 0) {
        mates = -mates;
      }
      player->x = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][team][0] + mates * 24;
      player->y = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][team][1];
    }
  } else {
    switch ((s32)SIO_ID()) {
      case 0:
        player->x = 232;
        player->y = 829;
        break;
      case 1:
        player->x = 1585;
        player->y = 926;
        break;
      case 2:
        player->x = 232;
        player->y = 348;
        break;
      case 3:
        player->x = 1585;
        player->y = 279;
        break;
    }
  }

  s = &player->s;
  transform = &player->transform;
  if (player->unk56 != (u8)SIO_ID()) {
    s->graphics.dest = VramMalloc(64);
  } else {
    s->graphics.dest = (void *)OBJ_VRAM0;
  }
  s->oamFlags = SPRITE_OAM_ORDER(16);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  s->graphics.anim = 0;
  s->variant = 0;
  s->x = 0;
  s->y = 0;
  transform->height = 0x100;

  gMultiplayerPlayerTasks[player->unk56] = t;
}

/** Task_CreateMultiplayerPlayer, 0x080133B4: a player of the round each frame: moved and dressed as their packet says,
 *  or carried on the way they were going when it is missing, for half a second at most, then touched by this console's
 *  own player, and drawn. */
void Task_CreateMultiplayerPlayer(void) {
  struct MpPlayer *player = TASK_DATA(gCurTask);
  struct Sprite *s = &player->s;
  struct MpTransform *transform = &player->transform;
  union SioPacket *recv = &gSioRecv[player->unk56];
  struct MpPlayer *own;
  u32 i;
  s8 character;

  if (gMultiSioStatusFlags & SIO_RECEIVED(player->unk56)) {
    player->unk61 = 0;
  }
  if ((gMultiSioStatusFlags & SIO_RECEIVED(player->unk56)) && recv->round.kind == SIO_KIND_ROUND) {
    u8 newItems;
    u16 anim;
    u8 variant;

    player->unk61 = 0;
    player->unk44 = recv->round.x - player->x;
    player->unk48 = recv->round.y - player->y;
    player->x = recv->round.x;
    player->y = recv->round.y;
    if (ABS(player->unk44) > 64 || ABS(player->unk48) > 64) {
      player->unk66 = 0;
      player->unk68 = 0;
    } else {
      player->unk66 = player->unk44 << 8;
      player->unk68 = player->unk48 << 8;
    }

    newItems = ~player->unk57 & recv->round.unkA;
    if (newItems & ITEM_INVINCIBLE) {
      CreateItemTask_Invincibility(player->unk56);
    }
    if (newItems & ITEM_SHIELD) {
      CreateItemTask_Shield_Normal(player->unk56);
    }
    if (newItems & ITEM_MAGNETIC_SHIELD) {
      CreateItemTask_Shield_Magnetic(player->unk56);
    }
    if (newItems & (ITEM_CONFUSION | ITEM_SLOW_DOWN)) {
      CreateItemTask_Confusion(player->unk56);
    }
    player->unk57 = recv->round.unkA;
    player->unk54 = recv->round.unk8;

    if (SIO_ID() != player->unk56) {
      player->unk64 = (player->unk54 & LOOK_CARRIER) >> 9;
    } else if ((u16)SIO_ID() != player->unk64) {
      struct MpPlayer *carrier = TASK_DATA(gMultiplayerPlayerTasks[player->unk64]);
      if ((u8)SIO_ID() == carrier->unk64) {
        // let go of by the one who carried this console's player
        player->unk64 = SIO_ID();
        gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        gStagePlayer.moveState &= ~MOVESTATE_20;
        gStagePlayer.moveState &= ~MOVESTATE_SPIN_ATTACK;
        gStagePlayer.moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;
        gStagePlayer.moveState |= MOVESTATE_IN_AIR;
        gStagePlayer.moveState &= ~MOVESTATE_SPINDASH;
        gStagePlayer.moveState &= ~MOVESTATE_100;
        STAND_UP(&gStagePlayer);
#ifdef MATCHING
        // the same two stores, in the registers the original's compiler picked
        {
          register u8 *charge asm("r1") = (u8 *)&gStagePlayer.unk3D;
          register u8 none asm("r0") = 0;
          *charge++ = none;
          *charge = none;
        }
#else
        gStagePlayer.unk3D = 0;
        gStagePlayer.unk3E = 0;
#endif
        gStagePlayer.unk40 = CHARSTATE_WALK;
        gStagePlayer.unk1C = 60;
        gStagePlayer.moveState &= ~MOVESTATE_400000;
        player->unk5C &= ~MP_CARRIED;
        if (carrier->unk5C & MP_CARRIED) {
          gStagePlayer.moveState &= ~MOVESTATE_400000;
          carrier->unk5C &= ~MP_CARRIED;
        }
      }
    }

    if (gGameMode == GAME_MODE_SINGLE_PAK) {
      u16 packed = recv->round.anim;
      anim = (u8)packed;
      gUnknown_03004FE8[player->unk56] = packed >> 8;
      player->unk6A = anim;
      if (player->unk56 == 3 && anim == 8) {
        anim = 392;
      } else if (player->unk56 == 3 && anim == 18) {
        anim = 393;
      } else {
        anim += gPlayerCharacterIdleAnims[player->unk56];
      }
    } else if (gGameMode == GAME_MODE_CHAO_HUNT || gGameMode == GAME_MODE_TEAM_CHAO_HUNT) {
      u8 chao = 0;
      u32 j;
      anim = recv->round.anim & 0x3FF;
      if ((u8)SIO_ID() != player->unk56) {
        player->unk5C |= (recv->round.anim >> 12) << 16;
      }
      for (j = 0; j < NUM_CHAO; j++) {
        if (player->unk5C & MP_CHAO(j)) {
          chao++;
        }
      }
      gUnknown_03004FE8[player->unk56] = chao;
    } else {
      anim = recv->round.anim;
    }

    variant = recv->round.unkB & 7;
    if (s->graphics.anim != anim || s->variant != variant) {
      s->hitboxes[0].index = -1;
      s->hitboxes[1].index = -1;
    }
    if (player->unk54 & LOOK_4) {
      if (player->unk5C & MP_CARRIED) {
        gStagePlayer.moveState &= ~MOVESTATE_400000;
        player->unk5C &= ~MP_CARRIED;
      }
      if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
        gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      }
    }
    s->graphics.anim = anim;
#ifdef MATCHING
    // (these two change nothing but the registers the compiler picks)
    asm("" : : "r"(&s->variant));
#endif
    s->variant = variant;
    player->unk58[0] = (s8)recv->round.unkB >> 3;
#ifdef MATCHING
    asm("" : : "r"(&s->animSpeed));
#endif
    s->animSpeed = recv->round.unkC;
    transform->rotation = recv->round.unkD << 2;
  } else {
    player->x += player->unk66 >> 8;
    player->y += player->unk68 >> 8;
    if (player->unk61++ > MAX_MISSED_FRAMES) {
      TasksDestroyInPriorityRange(0, 0xFFFF);
      gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
      gBgSpritesCount = 0;
      gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
      *(vu8 *)&gGameMode;
      LinkCommunicationError();
      return;
    }
  }

  for (character = NUM_CHARACTERS - 1; character >= 0; character--) {
    if ((s16)gPlayerCharacterIdleAnims[character] <= s->graphics.anim) {
      break;
    }
  }

  s->x = player->x - gStageCamera.x;
  s->y = player->y - gStageCamera.y;
  transform->x = player->x - gStageCamera.x;
  transform->y = player->y - gStageCamera.y;
  if (player->unk54 & LOOK_NEW_ANIM) {
    s->prevVariant = -1;
    s->hitboxes[0].index = -1;
    s->hitboxes[1].index = -1;
  }
  UpdateSpriteAnimation(s);

  own = TASK_DATA(gMultiplayerPlayerTasks[SIO_ID()]);
  if (IS_TEAM_MODE() && (s8)gMultiplayerRanks[SIO_ID()] == NO_RANK) {
    // this console's whole team at the goal
    bool32 allThere = TRUE;
    for (i = 0; i < MAX_PLAYERS && gMultiplayerPlayerTasks[i] != NULL; i++) {
      struct MpPlayer *mate = TASK_DATA(gMultiplayerPlayerTasks[i]);
      if (TEAM(i) == TEAM((u8)SIO_ID()) && !(mate->unk54 & LOOK_100)) {
        allThere = FALSE;
      }
    }
    if (allThere) {
      struct RoomEventBytes *roomEvent = CreateRoomEvent();
      roomEvent->type = ROOM_EVENT_REACHED_GOAL;
    }
  }

  if (!(gStageFlags & STAGE_FLAG_1) && !(player->unk54 & LOOK_4) && !(own->unk57 & ITEM_TELEPORT)
      && !(gStagePlayer.itemEffect & ITEM_TELEPORT) && !(player->unk57 & ITEM_TELEPORT)
      && !(own->unk5C & MP_FINISHED) && (s16)gStagePlayer.unk1C == 0 && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    if (gGameMode != GAME_MODE_SINGLE_PAK) {
      if (player->unk56 != SIO_ID()) {
        switch ((s8)gMultiplayerCharacters[player->unk56]) {
          case 0:
            sa2__sub_8016D20();
            break;
          case 1:
            sa2__sub_801707C();
            break;
          case 2:
            sa2__sub_8017670();
            break;
          case 3:
            sa2__sub_8017C28();
            break;
        }
      }
    } else if (player->unk56 != (u8)SIO_ID()) {
      sa2__sub_8018120();
    }
  } else if ((gStagePlayer.itemEffect & ITEM_TELEPORT) || (player->unk57 & ITEM_TELEPORT)
             || (s16)gStagePlayer.unk1C != 0 || (gStagePlayer.moveState & MOVESTATE_DEAD)
             || (s8)gMultiplayerRanks[player->unk56] != NO_RANK) {
    if (gGameMode != GAME_MODE_SINGLE_PAK) {
      s8 first = 1;
      if (player->unk56 != SIO_ID() && (s8)gMultiplayerCharacters[player->unk56] < 3
          && (s8)gMultiplayerCharacters[player->unk56] >= first && (player->unk5C & MP_CARRIED)) {
        struct RoomEventBytes *roomEvent;
        player->unk5C &= ~MP_CARRIED;
        if (!(gStagePlayer.itemEffect & ITEM_TELEPORT)) {
          gStagePlayer.moveState &= ~MOVESTATE_400000;
        }
        roomEvent = CreateRoomEvent();
        roomEvent->type = ROOM_EVENT_8;
        roomEvent->a = player->unk56;
        roomEvent->b = 0;
      }
      if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
        gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        gStagePlayer.moveState |= MOVESTATE_IN_AIR;
        player->unk60 = TOUCH_WAIT;
      }
    } else if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      player->unk60 = TOUCH_WAIT;
    }
  }

  if (player->unk54 & LOOK_TURNED) {
    s->frameFlags &= ~SPRITE_FLAG_MATRIX;
    s->frameFlags |= (u8)(gOamMatrixIndex++ | SPRITE_FLAG_TURNED);
    if (player->unk54 & LOOK_FLIP_X) {
      transform->width = -0x100;
    } else {
      transform->width = 0x100;
    }
    if (player->unk54 & LOOK_FLIP_Y) {
      transform->width = -transform->width;
    }
    TransformSprite(s, transform);
  } else {
    s->frameFlags &= ~SPRITE_FLAG_TURNED;
    if (player->unk54 & LOOK_FLIP_X) {
      s->frameFlags |= SPRITE_FLAG_X_FLIP;
    } else {
      s->frameFlags &= ~SPRITE_FLAG_X_FLIP;
    }
    if (player->unk54 & LOOK_FLIP_Y) {
      s->frameFlags |= SPRITE_FLAG_Y_FLIP;
    } else {
      s->frameFlags &= ~SPRITE_FLAG_Y_FLIP;
    }
  }
  s->frameFlags &= ~SPRITE_FLAG_PRIORITY;
  s->frameFlags |= SPRITE_PRIORITY((player->unk54 & LOOK_PRIORITY) >> 4);

  if (player->unk54 & LOOK_HIDDEN) {
    return;
  }
  if ((gUnknown_03005120 & 2) || (player->unk57 & ITEM_20) || (player->unk5C & MP_FINISHED)
      || (s8)gMultiplayerRanks[player->unk56] != NO_RANK
      || (player->unk60 == 0 && !(player->unk54 & LOOK_4) && !(player->unk5C & MP_2))) {
    s->oamFlags = (player->unk54 & LOOK_LAYER) ? SPRITE_OAM_ORDER(17) : SPRITE_OAM_ORDER(16);
    s->frameFlags &= ~SPRITE_FLAG_OBJ_MODE;
    if (player->unk57 & ITEM_20) {
      // hidden from the other team: only its shape, as a window
      if (((IS_TEAM_MODE() && IN_OTHER_TEAM(player)) || !IS_TEAM_MODE()) && player->unk60 == 0
          && player->unk56 != (u8)SIO_ID()) {
        s->frameFlags |= SPRITE_FLAG_OBJ_WINDOW;
        gDispCnt |= 0x8000;
        gWinRegs[5] = 0x083F;
      }
    }
    DisplaySprite(s);
  }
}

/** sa2__sub_8016D20, 0x08013DA4: this console's player and one who plays as Sonic: of another team, or with none, they
 *  fight. Of the same, one stands on the other, and is sent off by the dash. */
void sa2__sub_8016D20(void) {
  struct PlayerSprite2 *own = &gStagePlayer.bodySprite->s;
  struct MpPlayer *player = TASK_DATA(gCurTask);
  struct Sprite *s = &player->s;
  u32 touch;

  if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
    sa2__sub_8017F34();
  }

  if ((IS_TEAM_MODE() && IN_OTHER_TEAM(player)) || !IS_TEAM_MODE()) {
    if (!sa2__sub_8018300()) {
      return;
    }
    if (!(player->unk4C & TOUCH_20)) {
      return;
    }
    gStagePlayer.moveState &= ~MOVESTATE_20;
    player->unk4C = 0;
    return;
  }

  if (player->unk60 == 0) {
    if (sa2__sub_80181E0() != 0) {
      if (player->unk4C & TOUCH_20) {
        gStagePlayer.moveState &= ~MOVESTATE_20;
        player->unk4C = 0;
      }
      if (s->graphics.anim != ANIM_SONIC_DASH) {
        return;
      }

      gStagePlayer.unk40 = CHARSTATE_WALK;
      gStagePlayer.unk3D = 0;
      gStagePlayer.unk3E = 0;
      if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
        gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      }
      if (!GRAVITY_IS_INVERTED() && (gStagePlayer.y >> 8) > player->y) {
        player->unk60 = TOUCH_WAIT;
        return;
      } else if (GRAVITY_IS_INVERTED() && (gStagePlayer.y >> 8) < player->y) {
        player->unk60 = TOUCH_WAIT;
        return;
      } else if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
        gStagePlayer.moveState &= ~MOVESTATE_FACING_LEFT;
        gStagePlayer.moveState &= ~MOVESTATE_20;
        gStagePlayer.speedGroundX = 12 << 8;
        gStagePlayer.speedAirX = 12 << 8;
      } else {
        gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
        gStagePlayer.moveState &= ~MOVESTATE_20;
        gStagePlayer.speedGroundX = -(12 << 8);
        gStagePlayer.speedAirX = -(12 << 8);
      }
      player->unk60 = TOUCH_WAIT;
    } else {
      if (own->hitboxes[1].index != -1 && s->hitboxes[1].index != -1) {
        return;
      }
      if ((s8)gStagePlayer.unk3D != 0 && (gStagePlayer.character == 1 || gStagePlayer.character == 2)) {
        return;
      }

      touch = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1, 1);
      if ((player->unk4C & TOUCH_20) && !(touch & TOUCH_20)) {
        gStagePlayer.moveState &= ~MOVESTATE_20;
      }
      player->unk4C = touch;
      if (touch & TOUCH_200000) {
        player->unk60 = TOUCH_WAIT;
      }
      if (!(touch & (TOUCH_10000 | TOUCH_20 | TOUCH_STOOD))) {
        return;
      }
      if (s->graphics.anim != ANIM_SONIC_DASH) {
        return;
      }

      gStagePlayer.unk40 = CHARSTATE_WALK;
      gStagePlayer.unk3D = 0;
      gStagePlayer.unk3E = 0;
      if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
        gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      }
      if (!GRAVITY_IS_INVERTED() && (gStagePlayer.y >> 8) > player->y) {
        player->unk60 = TOUCH_WAIT;
        return;
      } else if (GRAVITY_IS_INVERTED() && (gStagePlayer.y >> 8) < player->y) {
        player->unk60 = TOUCH_WAIT;
        return;
      } else if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
        gStagePlayer.moveState &= ~MOVESTATE_FACING_LEFT;
        gStagePlayer.moveState &= ~MOVESTATE_20;
        gStagePlayer.speedGroundX = 12 << 8;
        gStagePlayer.speedAirX = 12 << 8;
      } else {
        gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
        gStagePlayer.moveState &= ~MOVESTATE_20;
        gStagePlayer.speedGroundX = -(12 << 8);
        gStagePlayer.speedAirX = -(12 << 8);
      }
      player->unk60 = TOUCH_WAIT;
    }
  } else {
    player->unk60--;
    if (!(gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)) {
      return;
    }
    if (gStagePlayer.unk28 != (u32)s) {
      return;
    }
    touch = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1, 0);
    if ((player->unk4C & TOUCH_20) && !(touch & TOUCH_20)) {
      gStagePlayer.moveState &= ~MOVESTATE_20;
    }
    player->unk4C = touch;
  }
}

/** sa2__sub_8017C28, 0x08014CC0: this console's player and one who plays as Amy: of another team, or with none, they
 *  fight. Of the same, one stands on the other, and her hammer throws them up. */
void sa2__sub_8017C28(void) {
  struct MpPlayer *player = TASK_DATA(gCurTask);
  struct Sprite *s = &player->s;
  u32 touch;

  if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
    sa2__sub_8017F34();
  }

  if ((IS_TEAM_MODE() && IN_OTHER_TEAM(player)) || !IS_TEAM_MODE()) {
    if (!sa2__sub_8018300()) {
      return;
    }
    if (!(player->unk4C & TOUCH_20)) {
      return;
    }
    gStagePlayer.moveState &= ~MOVESTATE_20;
    player->unk4C = 0;
    return;
  }

  if (player->unk60 == 0) {
    if (s->hitboxes[1].index == -1) {
      if ((s8)gStagePlayer.unk3D != 0 && (gStagePlayer.character == 1 || gStagePlayer.character == 2)) {
        return;
      }
      touch = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1, 1);
      if ((player->unk4C & TOUCH_20) && !(touch & TOUCH_20)) {
        gStagePlayer.moveState &= ~MOVESTATE_20;
      }
      player->unk4C = touch;
      return;
    } else {
      if ((s8)gStagePlayer.unk3D != 0 && (gStagePlayer.character == 1 || gStagePlayer.character == 2)) {
        return;
      }
      touch = sa2__sub_800DA4C(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1);
      if ((touch & TOUCH_HURT) && !(gStagePlayer.moveState & MOVESTATE_IN_AIR) && gStagePlayer.unk14 == 0) {
        if (s->graphics.anim == ANIM_AMY_HAMMER) {
          LaunchPlayer(-0x780);
          goto touched;
        }
        if (s->graphics.anim == ANIM_AMY_BIG_HAMMER) {
          LaunchPlayer(-0xA80);
          goto touched;
        }
      }

      if (touch & TOUCH_HIT) {
        if (touch & TOUCH_RIGHT) {
          if (gStagePlayer.speedAirX > 0) {
            gStagePlayer.speedAirX = -gStagePlayer.speedAirX;
            gStagePlayer.speedGroundX = -gStagePlayer.speedGroundX;
          }
        } else if (touch & TOUCH_LEFT) {
          if (gStagePlayer.speedAirX < 0) {
            gStagePlayer.speedAirX = -gStagePlayer.speedAirX;
            gStagePlayer.speedGroundX = -gStagePlayer.speedGroundX;
          }
        }
        if ((touch & TOUCH_BELOW) && gStagePlayer.speedAirY > 0) {
          gStagePlayer.speedAirY = -gStagePlayer.speedAirY;
        }
      touched:
        player->unk60 = TOUCH_WAIT;
        return;
      } else {
        touch = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1, 1);
        if ((player->unk4C & TOUCH_20) && !(touch & TOUCH_20)) {
          gStagePlayer.moveState &= ~MOVESTATE_20;
        }
        player->unk4C = touch;
        return;
      }
    }
  } else {
    player->unk60--;
    if (!(gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)) {
      return;
    }
    if (gStagePlayer.unk28 != (u32)s) {
      return;
    }
    touch = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1, 0);
    if ((player->unk4C & TOUCH_20) && !(touch & TOUCH_20)) {
      gStagePlayer.moveState &= ~MOVESTATE_20;
    }
    player->unk4C = touch;
  }
}

/** sa2__sub_8018300, 0x0801527C: this console's player against another: a hit bounces them off, and being hit hurts them,
 *  slows them down when it was Amy's hammer in a team mode, and loses them a Chao in a hunt. TRUE when they fought, FALSE
 *  when they only touched. */
bool32 sa2__sub_8018300(void) {
  struct MpPlayer *player;
  struct MpPlayer *own;
  struct Sprite *s;
  struct PlayerSprite2 *ownSprite;
  u32 touch;

  ownSprite = &gStagePlayer.bodySprite->s;
  player = TASK_DATA(gCurTask);
  s = &player->s;
  own = TASK_DATA(gMultiplayerPlayerTasks[SIO_ID()]);

  if (player->unk60 == 0) {
    u32 hit = sa2__sub_800DA4C(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1);

    if (hit & TOUCH_HIT) {
      if ((s8)gStagePlayer.unk3D == 0 && (hit & TOUCH_RIGHT)) {
        if (gStagePlayer.speedAirX > 0) {
          gStagePlayer.speedAirX = -gStagePlayer.speedAirX;
          gStagePlayer.speedGroundX = -gStagePlayer.speedGroundX;
        }
      } else if ((s8)gStagePlayer.unk3D == 0 && (hit & TOUCH_LEFT)) {
        if (gStagePlayer.speedAirX < 0) {
          gStagePlayer.speedAirX = -gStagePlayer.speedAirX;
          gStagePlayer.speedGroundX = -gStagePlayer.speedGroundX;
        }
      }
      if ((hit & TOUCH_BELOW) && gStagePlayer.speedAirY > 0) {
        gStagePlayer.speedAirY = -gStagePlayer.speedAirY;
      }
      player->unk60 = TOUCH_WAIT;
      if (!(hit & TOUCH_HURT)) {
        return TRUE;
      }
    }

    if (hit & TOUCH_HURT) {
      if (IS_TEAM_MODE()) {
        if ((s8)gMultiplayerCharacters[player->unk56] == 3) {
          if (s->graphics.anim == ANIM_AMY_HAMMER || s->graphics.anim == ANIM_AMY_BIG_HAMMER) {
            gStagePlayer.itemEffect |= ITEM_SLOW_DOWN;
            gStagePlayer.unk20 = 600;
            gStagePlayer.itemEffect &= ~ITEM_SPEED_UP;
#ifndef MATCHING
            // with the bugs fixed the bubble goes to this player, where the cartridge gives it to the player numbered
            // as this one's character (chaohunt.js)
            extern int sa_fixes_on(void);
            if (sa_fixes_on())
              CreateItemTask_Confusion(SIO_ID());
            else
#endif
            CreateItemTask_Confusion(gStagePlayer.character);
            m4aMPlayTempoControl(&gMPlayInfo_BGM, 0x80);
          }
        }
      }

      if (hit & TOUCH_HIT) {
        if (player->x < gStagePlayer.x >> 8) {
          gStagePlayer.moveState &= ~MOVESTATE_FACING_LEFT;
        } else {
          gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
        }
        sa2__sub_800DE44(&gStagePlayer);
      } else {
        if (player->x < gStagePlayer.x >> 8) {
          gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
        } else {
          gStagePlayer.moveState &= ~MOVESTATE_FACING_LEFT;
        }
        sa2__sub_800DD54(&gStagePlayer);
      }
      player->unk60 = TOUCH_WAIT;

      if (gGameMode == GAME_MODE_CHAO_HUNT || gGameMode == GAME_MODE_TEAM_CHAO_HUNT) {
        if (own->unk5C & MP_ANY_CHAO) {
          struct MpChao *chao;
          struct RoomEventBytes *roomEvent;
          u32 i;

          for (i = 0; i < NUM_CHAO; i++) {
            if (own->unk5C & MP_CHAO(i)) {
              break;
            }
          }
          own->unk5C &= ~MP_CHAO(i);
          chao = TASK_DATA(((struct Task **)gUnknown_03004FF0)[i]);
          chao->carrier = player->unk56;
          roomEvent = CreateRoomEvent();
          roomEvent->type = ROOM_EVENT_CHAO_COLLECTED;
          roomEvent->a = i;
          roomEvent->b = player->unk56;
        }
      }
      return TRUE;
    }

    if (ownSprite->hitboxes[1].index == -1 && s->hitboxes[1].index == -1) {
      touch = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1, 0);
      if ((player->unk4C & TOUCH_20) && !(touch & TOUCH_20)) {
        gStagePlayer.moveState &= ~MOVESTATE_20;
      }
      player->unk4C = touch;
      if (touch & TOUCH_200000) {
        player->unk60 = TOUCH_WAIT;
      }
    } else {
      if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
        gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      }
      if (player->unk4C & TOUCH_20) {
        gStagePlayer.moveState &= ~MOVESTATE_20;
      }
    }
    return FALSE;
  }

  player->unk60--;
  if (!(gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)) {
    return FALSE;
  }
  if (gStagePlayer.unk28 != (u32)s) {
    return FALSE;
  }
  touch = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1, 0);
  if ((player->unk4C & TOUCH_20) && !(touch & TOUCH_20)) {
    gStagePlayer.moveState &= ~MOVESTATE_20;
  }
  player->unk4C = touch;
  if (touch & TOUCH_200000) {
    player->unk60 = TOUCH_WAIT;
  }
  return FALSE;
}

/** TaskDestructor_MultiplayerPlayer, 0x080156DC: the player gone from the round's list, and their tiles freed. */
void TaskDestructor_MultiplayerPlayer(struct Task *t) {
  struct MpPlayer *player = TASK_DATA(t);
  gMultiplayerPlayerTasks[player->unk56] = NULL;
  VramFree(player->s.graphics.dest);
}
