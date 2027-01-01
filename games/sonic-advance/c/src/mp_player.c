// The players of a multiplayer round, as every console sees them, itself among them: where the packets say each one is
// and how they look, and what touching another one does.
#include "stage_init.h"
#include "item_tasks.h"
#include "malloc.h"
#include "mp_player.h"
#include "multiplayer.h"
#include "sprite.h"
#include "task.h"
#include "time_calls.h"
#include "time_mp_player.h"
#include "time_told.h"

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
bool32 sa2__sub_800DD54(struct StagePlayer *p);
bool32 sa2__sub_800DE44(struct StagePlayer *p);
void CreateMultiplayerPlayer(u8 id);
void Task_CreateMultiplayerPlayer(void);
void sa2__sub_8016D20(void);
void sa2__sub_8017C28(void);
void TaskDestructor_MultiplayerPlayer(struct Task *t);

/** CreateMultiplayerPlayer, 0x080130A4: a player of the round, at the start their mode, course and place on the link or
 *  team give them. */
void CreateMultiplayerPlayer(u8 id) {
#ifndef MATCHING
  TIME(0x080130A4, 0x080130C6, 0x08001589u);
#endif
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
  TIME(0x080130C8, 0x08013104, id == SIO_ID() ? 0x08013129u : 0x08013107u, IW, IW, IW, IW, IW, IW, IW, IW, 0x04000128u);
  if (id != SIO_ID()) {
    player->unk60 = 30;
    TIME(0x08013106, 0x0801310C, 0x0801312Fu);
  } else {
    player->unk60 = 0;
    TIME(0x08013128, 0x0801312C, 0x0801312Fu);
  }
  TIME(0x0801312E, 0x08013156, gGameMode == GAME_MODE_SINGLE_PAK ? 0x08013163u : 0x08013159u, IW, IW, IW, IW, IW, IW,
       IW);
  player->unk57 = ITEM_TELEPORT;
  player->unk61 = 0;
  player->unk5C = 0;
  player->unk64 = player->unk56;
  if (gGameMode != GAME_MODE_SINGLE_PAK) {
    player->unk5C |= MP_2;
    TIME(0x08013158, 0x08013160, 0x08013163u, IW, IW);
  }
  player->x = 0;
  player->y = 0;

#ifndef MATCHING
  TIME(0x08013162, 0x08013178, gGameMode > GAME_MODE_TEAM_RACE ? 0x080131ADu : 0x0801317Bu, IW, IW, IW);
  if (gGameMode > GAME_MODE_TEAM_RACE) TIME(0x080131AC, 0x080131AE, gGameMode != GAME_MODE_CHAO_HUNT ? 0x080131EDu :
                                            0x080131B1u);
  if (gGameMode > GAME_MODE_CHAO_HUNT) TIME(0x080131EC, 0x080131EE, gGameMode != GAME_MODE_TEAM_CHAO_HUNT ? 0x080132C9u
                                            : 0x080131F1u);
#endif
  if (gGameMode < GAME_MODE_RACE || gGameMode == GAME_MODE_RACE || gGameMode == GAME_MODE_TEAM_RACE) {
    player->x = gUnknown_084A6DEC[gCurrentLevel][0];
    player->y = gUnknown_084A6DEC[gCurrentLevel][1];
    TIME(0x0801317A, 0x0801319A, 0x08013321u, IW, ROM, IW, IW, ROM, IW);
  } else if (gGameMode == GAME_MODE_CHAO_HUNT) {
    u32 place = SIO_ID();
    player->x = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][place][0];
    player->y = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][place][1];
    TIME(0x080131B0, 0x080131DE, 0x0801331Bu, 0x04000128u, IW, ROM, IW, IW, ROM);
    TIME(0x0801331A, 0x0801331A, 0x0801331Du, IW);
    TIME(0x0801331C, 0x0801331E, 0x08013321u);
  } else if (gGameMode == GAME_MODE_TEAM_CHAO_HUNT) {
    own = SIO_ID();
    TIME(0x080131F0, 0x08013202, gCurrentLevel != LEVEL_CHAO_4 ? 0x08013249u : 0x08013205u, 0x04000128u, IW);
    if (gCurrentLevel == LEVEL_CHAO_4) {
      player->x = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][SIO_ID()][0];
      player->y = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][SIO_ID()][1];
      TIME(0x08013204, 0x08013238, 0x0801331Bu, 0x04000128u, IW, ROM, IW, 0x04000128u, IW, ROM);
      TIME(0x0801331A, 0x0801331A, 0x0801331Du, IW);
      TIME(0x0801331C, 0x0801331E, 0x08013321u);
    } else {
      // the team's two starts, and its players side by side from there
      u32 mates;
      u32 i;
      u32 team = (gMultiplayerConnections & (0x10 << own)) >> (own + 4);

      mates = 0;
#ifndef MATCHING
      TIME(0x08013248, 0x08013264, 0 >= own ? 0x08013283u : 0x08013267u, IW);
      if (0 < own) TIME(0x08013266, 0x0801326A, 0x0801326Du);
#endif
      for (i = 0; i < own; i++) {
        bool32 other = (gMultiplayerConnections & (0x10 << i)) >> (i + 4);
        TIME(0x0801326C, 0x08013278, other != team ? 0x0801327Du : 0x0801327Bu);
        if (other == team) {
          TIME(0x0801327A, 0x0801327A, 0x0801327Du);
          mates++;
        }
        TIME(0x0801327C, 0x08013280, i + 1 < own ? 0x0801326Du : 0x08013283u);
      }
      TIME(0x08013282, 0x08013284, team != 0 ? 0x08013289u : 0x08013287u);
      if (team == 0) {
        TIME(0x08013286, 0x08013286, 0x08013289u);
        mates = -mates;
      }
      player->x = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][team][0] + mates * 24;
      player->y = gUnknown_084A6E34[gCurrentLevel - FIRST_CHAO_LEVEL][team][1];
      TIME(0x08013288, 0x080132BC, 0x08013321u, IW, ROM, IW, IW, ROM, IW);
    }
  } else {
#ifndef MATCHING
    TIME(0x080132C8, 0x080132D2, SIO_ID() == 1 ? 0x080132FDu : 0x080132D5u, 0x04000128u);
    if (SIO_ID() != 1) TIME(0x080132D4, 0x080132D6, SIO_ID() > 1 ? 0x080132E5u : 0x080132D9u);
    if (SIO_ID() == 0) TIME(0x080132D8, 0x080132DA, 0x080132EFu);
    if (SIO_ID() > 1) TIME(0x080132E4, 0x080132E6, SIO_ID() == 2 ? 0x0801330Du : 0x080132E9u);
    if (SIO_ID() > 2) TIME(0x080132E8, 0x080132EA, 0x08013315u);
#endif
    switch ((s32)SIO_ID()) {
      case 0:
        player->x = 232;
        player->y = 829;
        TIME(0x080132EE, 0x080132F4, 0x0801331Bu, IW);
        break;
      case 1:
        player->x = 1585;
        player->y = 926;
        TIME(0x080132FC, 0x08013302, 0x0801331Bu, IW);
        break;
      case 2:
        player->x = 232;
        player->y = 348;
        TIME(0x0801330C, 0x08013312, 0x0801331Bu, IW);
        break;
      case 3:
        player->x = 1585;
        player->y = 279;
        TIME(0x08013314, 0x08013318, 0x0801331Bu, IW);
        break;
    }
    TIME(0x0801331A, 0x0801331A, 0x0801331Du, IW);
    TIME(0x0801331C, 0x0801331E, 0x08013321u);
  }

  s = &player->s;
  transform = &player->transform;
  TIME(0x08013320, 0x08013330, player->unk56 == (u8)SIO_ID() ? 0x08013349u : 0x08013333u, 0x04000128u, IW);
  if (player->unk56 != (u8)SIO_ID()) {
    TIME(0x08013332, 0x08013336, 0x08006B55u);
    s->graphics.dest = VramMalloc(64);
    TIME(0x08013338, 0x08013338, 0x0801334Bu);
  } else {
    TIME(0x08013348, 0x08013348, 0x0801334Bu);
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
  TIME(0x0801334A, 0x080133AA, BACK, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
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
#ifndef MATCHING
  // (for the console's time: where its work stands, and what each choice came to)
  u32 at = 0x080133B4, choices = 0;
#endif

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
#ifndef MATCHING
    {
      bool32 isOwn = SIO_ID() == player->unk56;
      struct MpPlayer *carrier = isOwn && player->unk64 != SIO_ID() ? TASK_DATA(gMultiplayerPlayerTasks[player->unk64]) : NULL;

      choices = TIME_IF(MP_PACKET_RECEIVED, TRUE) | TIME_IF(MP_PACKET_ROUND, TRUE)
          | TIME_IF(MP_PACKET_RIGHTWARD, player->unk44 >= 0) | TIME_IF(MP_PACKET_FAR_ACROSS, ABS(player->unk44) > 64)
          | TIME_IF(MP_PACKET_DOWNWARD, player->unk48 >= 0) | TIME_IF(MP_PACKET_FAR_DOWN, ABS(player->unk48) > 64)
          | TIME_IF(MP_PACKET_INVINCIBLE, newItems & ITEM_INVINCIBLE) | TIME_IF(MP_PACKET_SHIELD, newItems & ITEM_SHIELD)
          | TIME_IF(MP_PACKET_MAGNETIC, newItems & ITEM_MAGNETIC_SHIELD)
          | TIME_IF(MP_PACKET_CONFUSED, newItems & (ITEM_CONFUSION | ITEM_SLOW_DOWN)) | TIME_IF(MP_PACKET_OWN, isOwn)
          | TIME_IF(MP_PACKET_FREE, carrier == NULL)
          | TIME_IF(MP_PACKET_LET_GO, carrier != NULL && (u8)SIO_ID() == carrier->unk64)
          | TIME_IF(MP_PACKET_CARRIER_CARRIED, carrier != NULL && carrier->unk5C & MP_CARRIED);
    }
#endif
    if (newItems & ITEM_INVINCIBLE) {
      TIME_WALK(mpPacketRuns, at, choices);
      CreateItemTask_Invincibility(player->unk56);
    }
    if (newItems & ITEM_SHIELD) {
      TIME_WALK(mpPacketRuns, at, choices);
      CreateItemTask_Shield_Normal(player->unk56);
    }
    if (newItems & ITEM_MAGNETIC_SHIELD) {
      TIME_WALK(mpPacketRuns, at, choices);
      CreateItemTask_Shield_Magnetic(player->unk56);
    }
    if (newItems & (ITEM_CONFUSION | ITEM_SLOW_DOWN)) {
      TIME_WALK(mpPacketRuns, at, choices);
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
        TIME_WALK(mpPacketRuns, at, choices);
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

    TIME_WALK(mpPacketRuns, at, choices);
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
        TIME_WALK(mpLookRuns, at,
                  TIME_IF(MP_LOOK_OWN, (u8)SIO_ID() == player->unk56) | TIME_IF(MP_LOOK_HUNT, TRUE)
                      | TIME_IF(MP_LOOK_HAS_CHAO, player->unk5C & MP_CHAO(j)) | TIME_IF(MP_LOOK_MORE, j + 1 < NUM_CHAO));
      }
      gUnknown_03004FE8[player->unk56] = chao;
    } else {
      anim = recv->round.anim;
    }

    variant = recv->round.unkB & 7;
#ifndef MATCHING
    {
      bool32 standing = (gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) != 0;

      TIME_WALK_TO(0x0801372E, mpLookRuns, at,
                   TIME_IF(MP_LOOK_SINGLE_PAK, gGameMode == GAME_MODE_SINGLE_PAK) | TIME_IF(MP_LOOK_THIRD, player->unk56 == 3)
                       | TIME_IF(MP_LOOK_ANIM8, (u8)recv->round.anim == 8)
                       | TIME_IF(MP_LOOK_ANIM18, (u8)recv->round.anim == 18));
      TIME_WALK(mpLookRuns, at,
                TIME_IF(MP_LOOK_SAME_ANIM, s->graphics.anim == anim)
                    | TIME_IF(MP_LOOK_SAME_VARIANT, s->variant == variant) | TIME_IF(MP_LOOK_LOOK4, player->unk54 & LOOK_4)
                    | TIME_IF(MP_LOOK_CARRIED, player->unk5C & MP_CARRIED) | TIME_IF(MP_LOOK_STANDING, standing)
                    | TIME_IF(MP_LOOK_ON_THIS, gStagePlayer.unk28 == (u32)s));
    }
#endif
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
#ifndef MATCHING
    TIME_WALK(mpPacketRuns, at,
              TIME_IF(MP_PACKET_RECEIVED, gMultiSioStatusFlags & SIO_RECEIVED(player->unk56))
                  | TIME_IF(MP_PACKET_ROUND, recv->round.kind == SIO_KIND_ROUND));
    TIME_WALK(mpLookRuns, at, TIME_IF(MP_LOOK_TOO_LONG, player->unk61 > MAX_MISSED_FRAMES));
#endif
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
    TIME_WALK(mpMoveRuns, at,
              TIME_IF(MP_MOVE_NONE, character == 0)
                  | TIME_IF(MP_MOVE_REACHED, character > 0 && (s16)gPlayerCharacterIdleAnims[character - 1] <= s->graphics.anim));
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
  TIME_WALK_TO(0x08013878, mpMoveRuns, at, TIME_IF(MP_MOVE_FIRST_REACHED, TRUE));
  TIME_WALK(mpMoveRuns, at, TIME_IF(MP_MOVE_NEW_ANIM, player->unk54 & LOOK_NEW_ANIM));
  UpdateSpriteAnimation(s);

  own = TASK_DATA(gMultiplayerPlayerTasks[SIO_ID()]);
#define TEAM_TIME                                                                                                     \
  (TIME_IF(MP_MOVE_TEAM_RACE, gGameMode == GAME_MODE_TEAM_RACE)                                                      \
   | TIME_IF(MP_MOVE_TEAM_HUNT, gGameMode == GAME_MODE_TEAM_CHAO_HUNT)                                               \
   | TIME_IF(MP_MOVE_NO_RANK, (s8)gMultiplayerRanks[SIO_ID()] == NO_RANK))
  if (IS_TEAM_MODE() && (s8)gMultiplayerRanks[SIO_ID()] == NO_RANK) {
    // this console's whole team at the goal
    bool32 allThere = TRUE;
    for (i = 0; i < MAX_PLAYERS && gMultiplayerPlayerTasks[i] != NULL; i++) {
      struct MpPlayer *mate = TASK_DATA(gMultiplayerPlayerTasks[i]);
      if (TEAM(i) == TEAM((u8)SIO_ID()) && !(mate->unk54 & LOOK_100)) {
        allThere = FALSE;
      }
      TIME_WALK(mpMoveRuns, at,
                TEAM_TIME | TIME_IF(MP_MOVE_ANYONE, TRUE) | TIME_IF(MP_MOVE_MATE, TEAM(i) == TEAM((u8)SIO_ID()))
                    | TIME_IF(MP_MOVE_THERE, mate->unk54 & LOOK_100) | TIME_IF(MP_MOVE_LAST, i + 1 >= MAX_PLAYERS)
                    | TIME_IF(MP_MOVE_ANOTHER, i + 1 < MAX_PLAYERS && gMultiplayerPlayerTasks[i + 1] != NULL)
                    | TIME_IF(MP_MOVE_ALL_THERE, allThere));
    }
    if (allThere) {
      struct RoomEventBytes *roomEvent = CreateRoomEvent();
      roomEvent->type = ROOM_EVENT_REACHED_GOAL;
    }
  }
  TIME_WALK(mpMoveRuns, at, TEAM_TIME);
#ifndef MATCHING
  {
    s32 whose = (s8)gMultiplayerCharacters[player->unk56];

    choices = TIME_IF(MP_TOUCH_FLAG1, gStageFlags & STAGE_FLAG_1) | TIME_IF(MP_TOUCH_LOOK4, player->unk54 & LOOK_4)
        | TIME_IF(MP_TOUCH_OWN_TELEPORT, own->unk57 & ITEM_TELEPORT)
        | TIME_IF(MP_TOUCH_TELEPORT, gStagePlayer.itemEffect & ITEM_TELEPORT)
        | TIME_IF(MP_TOUCH_HIS_TELEPORT, player->unk57 & ITEM_TELEPORT)
        | TIME_IF(MP_TOUCH_FINISHED, own->unk5C & MP_FINISHED) | TIME_IF(MP_TOUCH_HURT, (s16)gStagePlayer.unk1C != 0)
        | TIME_IF(MP_TOUCH_DEAD, gStagePlayer.moveState & MOVESTATE_DEAD)
        | TIME_IF(MP_TOUCH_SINGLE_PAK, gGameMode == GAME_MODE_SINGLE_PAK)
        | TIME_IF(MP_TOUCH_OWN, player->unk56 == (u8)SIO_ID()) | TIME_IF(MP_TOUCH_SONIC, whose < 1)
        | TIME_IF(MP_TOUCH_TAILS, whose == 1) | TIME_IF(MP_TOUCH_ABOVE_TAILS, whose > 1)
        | TIME_IF(MP_TOUCH_KNUCKLES, whose == 2) | TIME_IF(MP_TOUCH_AMY, whose > 2)
        | TIME_IF(MP_TOUCH_HIS_NO_RANK, (s8)gMultiplayerRanks[player->unk56] == NO_RANK)
        | TIME_IF(MP_TOUCH_CARRIED, player->unk5C & MP_CARRIED)
        | TIME_IF(MP_TOUCH_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)
        | TIME_IF(MP_TOUCH_ON_THIS, gStagePlayer.unk28 == (u32)s);
  }
#endif

  if (!(gStageFlags & STAGE_FLAG_1) && !(player->unk54 & LOOK_4) && !(own->unk57 & ITEM_TELEPORT)
      && !(gStagePlayer.itemEffect & ITEM_TELEPORT) && !(player->unk57 & ITEM_TELEPORT)
      && !(own->unk5C & MP_FINISHED) && (s16)gStagePlayer.unk1C == 0 && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    if (gGameMode != GAME_MODE_SINGLE_PAK) {
      if (player->unk56 != SIO_ID()) {
        switch ((s8)gMultiplayerCharacters[player->unk56]) {
          case 0:
            TIME_WALK(mpTouchRuns, at, choices);
            sa2__sub_8016D20();
            break;
          case 1:
            TIME_WALK(mpTouchRuns, at, choices);
            sa2__sub_801707C();
            break;
          case 2:
            TIME_WALK(mpTouchRuns, at, choices);
            sa2__sub_8017670();
            break;
          case 3:
            TIME_WALK(mpTouchRuns, at, choices);
            sa2__sub_8017C28();
            break;
        }
      }
    } else if (player->unk56 != (u8)SIO_ID()) {
      TIME_WALK(mpTouchRuns, at, choices);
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
        TIME_WALK(mpTouchRuns, at, choices);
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

  TIME_WALK(mpTouchRuns, at, choices);
#ifndef MATCHING
  {
    bool32 isOwn = player->unk56 == (u8)SIO_ID();

    choices = TIME_IF(MP_DRAW_TURNED, player->unk54 & LOOK_TURNED) | TIME_IF(MP_DRAW_FLIP_X, player->unk54 & LOOK_FLIP_X)
        | TIME_IF(MP_DRAW_FLIP_Y, player->unk54 & LOOK_FLIP_Y) | TIME_IF(MP_DRAW_HIDDEN, player->unk54 & LOOK_HIDDEN)
        | TIME_IF(MP_DRAW_ALL, gUnknown_03005120 & 2) | TIME_IF(MP_DRAW_SHAPE, player->unk57 & ITEM_20)
        | TIME_IF(MP_DRAW_FINISHED, player->unk5C & MP_FINISHED)
        | TIME_IF(MP_DRAW_NO_RANK, (s8)gMultiplayerRanks[player->unk56] == NO_RANK)
        | TIME_IF(MP_DRAW_WAITING, player->unk60 != 0) | TIME_IF(MP_DRAW_LOOK4, player->unk54 & LOOK_4)
        | TIME_IF(MP_DRAW_MULTI_PAK, player->unk5C & MP_2) | TIME_IF(MP_DRAW_LAYER, player->unk54 & LOOK_LAYER)
        | TIME_IF(MP_DRAW_TEAM_RACE, gGameMode == GAME_MODE_TEAM_RACE)
        | TIME_IF(MP_DRAW_TEAM_HUNT, gGameMode == GAME_MODE_TEAM_CHAO_HUNT)
        | TIME_IF(MP_DRAW_OTHER_TEAM, IN_OTHER_TEAM(player)) | TIME_IF(MP_DRAW_OWN, isOwn);
  }
#endif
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
    TIME_WALK(mpDrawRuns, at, choices);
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

  TIME_WALK(mpDrawRuns, at, choices);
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
    TIME_WALK(mpDrawRuns, at, choices);
  }
}

// what the runs of this console's player meeting one who plays as Sonic ask, as things are now
#define SONIC_TIME(fought, bumped, touch)                                                                              \
  (TIME_IF(MP_SONIC_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)                                         \
   | TIME_IF(MP_SONIC_ON_THIS, gStagePlayer.unk28 == (u32)s) | TIME_IF(MP_SONIC_TEAM_RACE, gGameMode == 3)             \
   | TIME_IF(MP_SONIC_TEAM_HUNT, gGameMode == 5) | TIME_IF(MP_SONIC_OTHER_TEAM, IN_OTHER_TEAM(player))                 \
   | TIME_IF(MP_SONIC_FOUGHT, fought) | TIME_IF(MP_SONIC_HELD, player->unk4C & 0x20)                                   \
   | TIME_IF(MP_SONIC_READY, player->unk60 == 0) | TIME_IF(MP_SONIC_HOLDS, (touch) & 0x20)                             \
   | TIME_IF(MP_SONIC_MOVES, (s8)gStagePlayer.unk3D != 0) | TIME_IF(MP_SONIC_BUMPED, bumped)                           \
   | TIME_IF(MP_SONIC_DASHES, s->graphics.anim == ANIM_SONIC_DASH)                                                     \
   | TIME_IF(MP_SONIC_INVERTED, GRAVITY_IS_INVERTED())                                                                 \
   | TIME_IF(MP_SONIC_BELOW, (gStagePlayer.y >> 8) > player->y)                                                        \
   | TIME_IF(MP_SONIC_ABOVE, (gStagePlayer.y >> 8) < player->y)                                                        \
   | TIME_IF(MP_SONIC_FLIPPED, s->frameFlags & SPRITE_FLAG_X_FLIP)                                                     \
   | TIME_IF(MP_SONIC_NO_OWN_BOX, own->hitboxes[1].index == -1)                                                        \
   | TIME_IF(MP_SONIC_NO_BOX, s->hitboxes[1].index == -1)                                                              \
   | TIME_IF(MP_SONIC_OTHER, gStagePlayer.character != 1 && gStagePlayer.character != 2)                               \
   | TIME_IF(MP_SONIC_STRIKES, (touch) & TOUCH_200000)                                                                 \
   | TIME_IF(MP_SONIC_LANDS, (touch) & (TOUCH_10000 | TOUCH_20 | TOUCH_STOOD)))

/** sa2__sub_8016D20, 0x08013DA4: this console's player and one who plays as Sonic: of another team, or with none, they
 *  fight. Of the same, one stands on the other, and is sent off by the dash. */
void sa2__sub_8016D20(void) {
  struct PlayerSprite2 *own = &gStagePlayer.bodySprite->s;
  struct MpPlayer *player = TASK_DATA(gCurTask);
  struct Sprite *s = &player->s;
  u32 touch;
  TIME_WALK_FROM(at, 0x08013DA4);

  TIME_WALK(mpSonicRuns, at, SONIC_TIME(FALSE, FALSE, 0));

  if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
    sa2__sub_8017F34();
    TIME_WALK(mpSonicRuns, at, SONIC_TIME(FALSE, FALSE, 0));
  }

  if ((IS_TEAM_MODE() && IN_OTHER_TEAM(player)) || !IS_TEAM_MODE()) {
    if (!TOLD(sa2__sub_8018300(), TIME_WALK(mpSonicRuns, at, SONIC_TIME(told, FALSE, 0)))) {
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
    if (TOLD(sa2__sub_80181E0(), TIME_WALK(mpSonicRuns, at, SONIC_TIME(FALSE, told, 0))) != 0) {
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
      TIME_WALK(mpSonicRuns, at, SONIC_TIME(FALSE, FALSE, touch));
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
    TIME_WALK(mpSonicRuns, at, SONIC_TIME(FALSE, FALSE, touch));
    if ((player->unk4C & TOUCH_20) && !(touch & TOUCH_20)) {
      gStagePlayer.moveState &= ~MOVESTATE_20;
    }
    player->unk4C = touch;
  }
}

// and one who plays as Amy
#define AMY_TIME(fought, touch)                                                                                        \
  (TIME_IF(MP_AMY_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)                                           \
   | TIME_IF(MP_AMY_ON_THIS, gStagePlayer.unk28 == (u32)&player->s) | TIME_IF(MP_AMY_TEAM_RACE, gGameMode == 3)                 \
   | TIME_IF(MP_AMY_TEAM_HUNT, gGameMode == 5) | TIME_IF(MP_AMY_OTHER_TEAM, IN_OTHER_TEAM(player))                     \
   | TIME_IF(MP_AMY_FOUGHT, fought) | TIME_IF(MP_AMY_HELD, player->unk4C & 0x20)                                       \
   | TIME_IF(MP_AMY_READY, player->unk60 == 0) | TIME_IF(MP_AMY_HOLDS, (touch) & 0x20)                                 \
   | TIME_IF(MP_AMY_MOVES, (s8)gStagePlayer.unk3D != 0) | TIME_IF(MP_AMY_HAMMER_BOX, player->s.hitboxes[1].index != -1)       \
   | TIME_IF(MP_AMY_OTHER, gStagePlayer.character != 1 && gStagePlayer.character != 2)                                 \
   | TIME_IF(MP_AMY_HURTS, (touch) & TOUCH_HURT)                                                                       \
   | TIME_IF(MP_AMY_IN_AIR, gStagePlayer.moveState & MOVESTATE_IN_AIR)                                                 \
   | TIME_IF(MP_AMY_BUSY, gStagePlayer.unk14 != 0) | TIME_IF(MP_AMY_HAMMER, player->s.graphics.anim == ANIM_AMY_HAMMER)       \
   | TIME_IF(MP_AMY_BIG_HAMMER, player->s.graphics.anim == ANIM_AMY_BIG_HAMMER)                                               \
   | TIME_IF(MP_AMY_HIT, (touch) & TOUCH_HIT) | TIME_IF(MP_AMY_RIGHT, (touch) & TOUCH_RIGHT)                           \
   | TIME_IF(MP_AMY_RIGHTWARD, gStagePlayer.speedAirX > 0) | TIME_IF(MP_AMY_LEFT, (touch) & TOUCH_LEFT)                \
   | TIME_IF(MP_AMY_LEFTWARD, gStagePlayer.speedAirX < 0) | TIME_IF(MP_AMY_BELOW, (touch) & TOUCH_BELOW)               \
   | TIME_IF(MP_AMY_FALLS, gStagePlayer.speedAirY > 0))

/** sa2__sub_8017C28, 0x08014CC0: this console's player and one who plays as Amy: of another team, or with none, they
 *  fight. Of the same, one stands on the other, and her hammer throws them up. */
void sa2__sub_8017C28(void) {
  struct MpPlayer *player = TASK_DATA(gCurTask);
  struct Sprite *s = &player->s;
  u32 touch;
  TIME_WALK_FROM(at, 0x08014CC0);

  TIME_WALK(mpAmyRuns, at, AMY_TIME(FALSE, 0));

  if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
    sa2__sub_8017F34();
    TIME_WALK(mpAmyRuns, at, AMY_TIME(FALSE, 0));
  }

  if ((IS_TEAM_MODE() && IN_OTHER_TEAM(player)) || !IS_TEAM_MODE()) {
    if (!TOLD(sa2__sub_8018300(), TIME_WALK(mpAmyRuns, at, AMY_TIME(told, 0)))) {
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
      TIME_WALK(mpAmyRuns, at, AMY_TIME(FALSE, touch));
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
      TIME_WALK(mpAmyRuns, at, AMY_TIME(FALSE, touch));
      if ((touch & TOUCH_HURT) && !(gStagePlayer.moveState & MOVESTATE_IN_AIR) && gStagePlayer.unk14 == 0) {
        if (s->graphics.anim == ANIM_AMY_HAMMER) {
          LaunchPlayer(-0x780);
          TIME_WALK(mpAmyRuns, at, 0);
          goto touched;
        }
        if (s->graphics.anim == ANIM_AMY_BIG_HAMMER) {
          LaunchPlayer(-0xA80);
          TIME_WALK(mpAmyRuns, at, 0);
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
        TIME_WALK(mpAmyRuns, at, AMY_TIME(FALSE, touch));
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
    TIME_WALK(mpAmyRuns, at, AMY_TIME(FALSE, touch));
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
#ifndef MATCHING
  u32 at = 0x0801527C, looks = ((struct MpPlayer *)player)->s.graphics.anim,
      fight = TIME_IF(MP_FIGHT_BUSY, (s8)gStagePlayer.unk3D != 0) | TIME_IF(MP_FIGHT_FORWARD, gStagePlayer.speedAirX > 0)
      | TIME_IF(MP_FIGHT_BACKWARD, gStagePlayer.speedAirX < 0) | TIME_IF(MP_FIGHT_FALLS, gStagePlayer.speedAirY > 0)
      | TIME_IF(MP_FIGHT_TEAM_RACE, gGameMode == GAME_MODE_TEAM_RACE)
      | TIME_IF(MP_FIGHT_TEAM_HUNT, gGameMode == GAME_MODE_TEAM_CHAO_HUNT)
      | TIME_IF(MP_FIGHT_AMY, (s8)gMultiplayerCharacters[player->unk56] == 3)
      | TIME_IF(MP_FIGHT_HAMMER, looks == ANIM_AMY_HAMMER) | TIME_IF(MP_FIGHT_BIG_HAMMER, looks == ANIM_AMY_BIG_HAMMER)
      | TIME_IF(MP_FIGHT_FURTHER, player->x >= gStagePlayer.x >> 8)
      | TIME_IF(MP_FIGHT_HUNT, gGameMode == GAME_MODE_CHAO_HUNT || gGameMode == GAME_MODE_TEAM_CHAO_HUNT)
      | TIME_IF(MP_FIGHT_ANY_CHAO, own->unk5C & MP_ANY_CHAO) | TIME_IF(MP_FIGHT_FIRST_CHAO, own->unk5C & MP_CHAO(0))
      | TIME_IF(MP_FIGHT_OWN_ATTACK, ownSprite->hitboxes[1].index != -1)
      | TIME_IF(MP_FIGHT_HIS_ATTACK, s->hitboxes[1].index != -1)
      | TIME_IF(MP_FIGHT_STANDING, gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)
      | TIME_IF(MP_FIGHT_ON_THIS, gStagePlayer.unk28 == (u32)s) | TIME_IF(MP_FIGHT_PUSHED, player->unk4C & TOUCH_20);
#endif

  if (player->unk60 == 0) {
    u32 hit;
    TIME_WALK(mpFightRuns, at, TIME_IF(MP_FIGHT_READY, TRUE));
    hit = sa2__sub_800DA4C(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1);
#ifndef MATCHING
    fight |= TIME_IF(MP_FIGHT_HIT, hit & TOUCH_HIT) | TIME_IF(MP_FIGHT_RIGHT, hit & TOUCH_RIGHT)
        | TIME_IF(MP_FIGHT_LEFT, hit & TOUCH_LEFT) | TIME_IF(MP_FIGHT_BELOW, hit & TOUCH_BELOW)
        | TIME_IF(MP_FIGHT_HURT, hit & TOUCH_HURT);
#endif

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
        TIME_WALK(mpFightRuns, at, fight);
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
            TIME_WALK(mpFightRuns, at, fight);
            TIME_WALK(mpFightRuns, at, fight);
          }
        }
      }

      if (hit & TOUCH_HIT) {
        if (player->x < gStagePlayer.x >> 8) {
          gStagePlayer.moveState &= ~MOVESTATE_FACING_LEFT;
        } else {
          gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
        }
        TIME_WALK(mpFightRuns, at, fight);
        sa2__sub_800DE44(&gStagePlayer);
      } else {
        if (player->x < gStagePlayer.x >> 8) {
          gStagePlayer.moveState |= MOVESTATE_FACING_LEFT;
        } else {
          gStagePlayer.moveState &= ~MOVESTATE_FACING_LEFT;
        }
        TIME_WALK(mpFightRuns, at, fight);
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
            TIME_WALK(mpFightRuns, at,
                      fight | TIME_IF(MP_FIGHT_ALL_LOOKED, i + 1 >= NUM_CHAO) | TIME_IF(MP_FIGHT_CHAO, own->unk5C & MP_CHAO(i + 1)));
          }
          own->unk5C &= ~MP_CHAO(i);
          chao = TASK_DATA(((struct Task **)gUnknown_03004FF0)[i]);
          chao->carrier = player->unk56;
          roomEvent = CreateRoomEvent();
          TIME_WALK(mpFightRuns, at, fight);
          roomEvent->type = ROOM_EVENT_CHAO_COLLECTED;
          roomEvent->a = i;
          roomEvent->b = player->unk56;
        }
      }
      TIME_WALK_TO(0, mpFightRuns, at, fight);
      return TRUE;
    }

    TIME_WALK(mpFightRuns, at, fight);
    if (ownSprite->hitboxes[1].index == -1 && s->hitboxes[1].index == -1) {
      touch = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1, 0);
      TIME_WALK(mpFightRuns, at, fight | TIME_IF(MP_FIGHT_PUSHES, touch & TOUCH_20) | TIME_IF(MP_FIGHT_THROWN, touch & TOUCH_200000));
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

  TIME_WALK(mpFightRuns, at, fight);
  player->unk60--;
  if (!(gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ)) {
    return FALSE;
  }
  if (gStagePlayer.unk28 != (u32)s) {
    return FALSE;
  }
  touch = sa2__sub_800D0A0(s, player->x, player->y, player->unk66, player->unk68, (player->unk54 >> 7) & 1, 0);
  TIME_WALK(mpFightRuns, at, fight | TIME_IF(MP_FIGHT_PUSHES, touch & TOUCH_20) | TIME_IF(MP_FIGHT_THROWN, touch & TOUCH_200000));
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
