// What another console's player does to this one's: the four items of the mystery boxes, a player taken to where another
// is, and a player at the goal, which gives the places and, once all have one, ends the round.
#include "multiplayer.h"
#include "multiplayer_twins.h"
#include "stage_init.h"
#include "task.h"

struct MP2KPlayerState;
extern struct MP2KPlayerState gMPlayInfo_BGM;
void m4aMPlayTempoControl(struct MP2KPlayerState *mplayInfo, u16 tempo);
struct Task *CreateItemTask_Confusion(s8 character);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
struct Task *sub_801C704(void);

void ReceiveRoomEvent_ItemEffect(union SioPacket *recv, u8 i);
void ReceiveRoomEvent_ReachedStageGoal(union SioPacket *recv, u8 i);

#define GAME_MODE_MULTI_PLAYER 3
#define GAME_MODE_TEAM_PLAY 5
#define IS_TEAM_PLAY (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY)
#define TEAM_OF(id) ((gMultiplayerConnections & (0x10 << (id))) >> ((id) + 4))
#define IS_SAME_TEAM(a, b) (TEAM_OF(a) == TEAM_OF(b))
/** Each player's place in the round, -1 until they have one. */
#define RANK(id) ((s8)gMultiplayerRanks[id])

// the player's item effects
#define ITEM_EFFECT_SPEED_UP 0x04
#define ITEM_EFFECT_SLOW_DOWN 0x10
#define ITEM_EFFECT_CONFUSION 0x40
#define ITEM_EFFECT_TELEPORT 0x80
#define EFFECT_FRAMES 600
// the player's moveState
#define MOVESTATE_IGNORE_INPUT 0x200000
#define MOVESTATE_IA_OVERRIDE 0x400000
#define PRIORITY_MASK 0x3000

/** What the camera is doing, as bits: struct StageCamera has it signed. */
struct CameraFlags {
  /* 0x00 */ u8 filler0[0x26];
  /* 0x26 */ u16 flags;
};
#define CAMERA_FLAGS (((struct CameraFlags *)&gStageCamera)->flags)

/** ReceiveRoomEvent_ItemEffect, 0x08017BB8: what an item another player got does to this one: their controls turned
 *  round, the dark, their spikes, slowness, or a jump to where the other player is. */
void ReceiveRoomEvent_ItemEffect(union SioPacket *recv, u8 i) {
  struct MpPlayer *mpp = TASK_DATA(gMultiplayerPlayerTasks[i]);
  struct MpPlayer *us = TASK_DATA(gMultiplayerPlayerTasks[SIO_ID()]);

  if (!(us->unk5C & 1) && !(gStagePlayer.moveState & 0x80) && RANK(SIO_ID()) == -1) {
    switch (recv->round.eventData[0]) {
      case 0: {
        if (!IS_TEAM_PLAY || !IS_SAME_TEAM(i, SIO_ID())) {
          gStagePlayer.itemEffect |= ITEM_EFFECT_CONFUSION;
          gStagePlayer.unk22 = EFFECT_FRAMES;
          CreateItemTask_Confusion(gStagePlayer.character);
        }
        break;
      }
      case 1: {
        if (!IS_TEAM_PLAY || !IS_SAME_TEAM(i, SIO_ID())) {
          u8 rings = 0;
          u8 i;

          for (i = 0; i < MAX_PLAYERS; i++) {
            if (gMultiplayerPlayerTasks[i] == NULL) {
              break;
            }
            rings += gUnknown_03004FE8[i];
          }

          if ((mpp->unk5C & 0x70000) || (us->unk5C & 0x70000) || rings == 0) {
            sub_801C704();
          }
        }
        break;
      }
      case 4: {
        u32 place = REG_READ32(REG_SIOCNT) << 26;
        u32 target = recv->round.eventData[1];
        if (target == place >> 30 && !(gStagePlayer.itemEffect & ITEM_EFFECT_TELEPORT)) {
          u32 moveState = gStagePlayer.moveState & (MOVESTATE_IGNORE_INPUT | MOVESTATE_IA_OVERRIDE);
          if (!moveState) {
            PlayerResetSpriteBuffers(&gStagePlayer);
            gStagePlayer.x = mpp->x << 8;
            gStagePlayer.y = (mpp->y - (s8)mpp->unk58[0]) << 8;
            m4aMPlayTempoControl(&gMPlayInfo_BGM, 256);
            gStagePlayer.moveState = moveState;
            gStagePlayer.bodySprite->s.frameFlags &= ~PRIORITY_MASK;
            gStagePlayer.bodySprite->s.frameFlags |= 0x2000;
            gStagePlayer.tailSprite->s.frameFlags &= ~PRIORITY_MASK;
            gStagePlayer.tailSprite->s.frameFlags |= 0x2000;

            CAMERA_FLAGS &= ~3;
            gStagePlayer.unk27 = (mpp->unk54 >> 7) & 1;
            gStagePlayer.moveState |= 2;
            mpp->unk60 = 30;
            gStagePlayer.unk1C = 120;
            gStageCamera.x = ((gStagePlayer.x >> 8) + gStageCamera.unkC) - 120;
            gStageCamera.y = ((gStagePlayer.y >> 8) + gStageCamera.unkE) - 80;
          }
        }
        break;
      }
      case 2: {
        break;
      }
      case 5: {
        if (!IS_TEAM_PLAY || !IS_SAME_TEAM(i, SIO_ID())) {
          gStagePlayer.itemEffect |= ITEM_EFFECT_SLOW_DOWN;
          gStagePlayer.unk20 = EFFECT_FRAMES;
          gStagePlayer.itemEffect &= ~ITEM_EFFECT_SPEED_UP;
          CreateItemTask_Confusion(gStagePlayer.character);
          m4aMPlayTempoControl(&gMPlayInfo_BGM, 128);
        }
        break;
      }
      case 3: {
        gUnknown_03004FE0 = 30;
        break;
      }
    }
  }
}

/** ReceiveRoomEvent_ReachedStageGoal, 0x08017EC4: a player at the goal: they have their place, with their team's, the
 *  first one gives the others a minute, and once one is left the round ends. */
void ReceiveRoomEvent_ReachedStageGoal(union SioPacket *recv, u8 i) {
  u32 j;
  struct MpPlayer *mpp;
  s32 place = 0;
  s32 arrived = 0;
  s32 count = 0;
  u8 hadPlace = FALSE;

  mpp = TASK_DATA(gMultiplayerPlayerTasks[i]);

  for (j = 0; j < MAX_PLAYERS; j++) {
    struct MpPlayer *other;
    if (gMultiplayerPlayerTasks[j] == NULL) {
      break;
    }
    count++;
    other = TASK_DATA(gMultiplayerPlayerTasks[j]);
    if (!IS_TEAM_PLAY) {
      if (other->unk5C & 1) {
        place++;
        arrived++;
      }
    } else {
      if (!IS_SAME_TEAM(j, SIO_ID()) && RANK(j) == 0) {
        place = 1;
      }
    }
  }

  if (RANK(i) == -1) {
    CreateMultiplayerFinishResult(i, place);
  } else {
    hadPlace = TRUE;
  }

  if (IS_TEAM_PLAY) {
    for (j = 0; j < MAX_PLAYERS && gMultiplayerPlayerTasks[j] != NULL; j++) {
      if (j != i && RANK(j) == -1 && IS_SAME_TEAM(j, i)) {
        CreateMultiplayerFinishResult(j, place);
        if (j == SIO_ID()) {
          Player_TransitionCancelFlyingAndBoost(&gStagePlayer);
          gStagePlayer.moveState &= ~8;
          gStagePlayer.moveState &= ~0x20;
          gStagePlayer.moveState &= ~4;
          gStagePlayer.moveState &= ~0x10;
          gStagePlayer.moveState |= 2;
          gStagePlayer.moveState &= ~0x400;
          gStagePlayer.moveState &= ~0x100;
          gStagePlayer.unk40 = 15;
          PlayerSetHeight(&gStagePlayer, 14);
          gStagePlayer.unkE = 6;
          gStagePlayer.unkF = 14;
          gStagePlayer.unk3D = 0;
          gStagePlayer.unk3E = 0;
          gStagePlayer.speedGroundX = 0;
          gStagePlayer.speedAirX = 0;
          gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
          gStagePlayer.unk38 = 0;
          gStagePlayer.moveState |= 1;
          gStagePlayer.unk40 = 29;
          gStagePlayer.moveState |= 0x800000;
        }
      }
    }
  }

  mpp->unk5C |= 1;

  if (place == 0 && !(gStageFlags & 1)) {
    gStageFlags |= 4;
    gUnknown_03005034 = 3600;
  }

  if ((u32)(arrived + 1) >= (u32)(count - 1) || IS_TEAM_PLAY) {
    for (j = 0; j < MAX_PLAYERS; j++) {
      if (gMultiplayerPlayerTasks[j] == NULL) {
        break;
      }
      if (j == i) {
        continue;
      }
      if (RANK(j) == -1) {
        if (IS_TEAM_PLAY) {
          CreateMultiplayerFinishResult(j, 1);
        } else {
          CreateMultiplayerFinishResult(j, count - 1);
          gStagePlayer.moveState |= MOVESTATE_IGNORE_INPUT;
          gStagePlayer.unk38 = 0;
        }
      }
    }

    if (!hadPlace) {
      CreateMultiplayerFinishHandler();
    }
  }
}
