// What a console tells the others in a multiplayer game, done on each console that hears it: a platform, a box or an
// enemy that is gone, the rings another player lost, an item that does something to the others, a player at the goal,
// and a Chao taken.
#include "stage_objects.h"
#include "multiplayer.h"
#include "multiplayer_twins.h"
#include "stage_init.h"
#include "task.h"

struct MP2KPlayerState;
extern struct MP2KPlayerState gMPlayInfo_BGM;
void m4aMPlayTempoControl(struct MP2KPlayerState *mplayInfo, u16 tempo);
void InitScatteringRings(s16 x, s16 y, s32 numRings);
void PlayerResetSpriteBuffers(struct StagePlayer *p);
struct Task *CreateItemTask_Confusion(s8 character);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
struct Task *sub_801C704(void);

void ReceiveRoomEvent_PlatformChange(union SioPacket *recv, u8 id);
void ReceiveRoomEvent_ItemBoxBreak(union SioPacket *recv, u8 id);
void ReceiveRoomEvent_EnemyDestroyed(union SioPacket *recv, u8 id);
void ReceiveRoomEvent_PlayerRingLoss(union SioPacket *recv, u8 id);
void ReceiveRoomEvent_MysteryItemBoxBreak(union SioPacket *recv, u8 id);
void ReceiveRoomEvent_8(union SioPacket *recv, u8 id);
void ReceiveRoomEvent_CollectChao(union SioPacket *recv, u8 id);

#define SE_CHAO_HUH 163
// an entity's first byte: it has its task, and it is gone for good
#define ENTITY_INITIALIZED -2
#define ENTITY_GONE -3

#define CHAO_TASKS ((struct Task **)gUnknown_03004FF0)

/** A Chao, as far as who has it. */
struct ChaoOwner {
  /* 0x00 */ u8 filler0[0x41];
  /* 0x41 */ u8 player;
};

/** An entity that begins with its place in its region, as the item boxes' lists have it. */
struct BoxEntity {
  /* 0x00 */ u8 x;
  /* 0x01 */ u8 y;
  /* 0x02 */ u8 index;
} __attribute__((packed));

/** The other entities, with four numbers of their own. */
struct ListEntity {
  /* 0x00 */ u8 x;
  /* 0x01 */ u8 y;
  /* 0x02 */ u8 index;
  /* 0x03 */ u8 d[4];
} __attribute__((packed));

// a word kept in the register the original has it in
#ifdef MATCHING
#define IN_R1 asm("r1")
#else
#define IN_R1
#endif

/** The entity the packet names, by its region and its place there, in a map's list: the list is after the map's size and
 *  how many regions wide and high it is, with where each region's entities are first. */
#define REGION_ENTITIES(list, columns)       \
  list++;                                    \
  columns = *list++;                         \
  list++
#define REGION_OFFSET(list, columns, column, packet) \
  *(u32 *)(((u8 *)(list)) + (((columns) * (packet)->round.eventData[1]) * sizeof(u32)) + ((column) * sizeof(u32)))

/** ReceiveRoomEvent_PlatformChange, 0x080182CC: a platform gone, or one that is only here while it has its task. */
void ReceiveRoomEvent_PlatformChange(union SioPacket *recv, u8 id) {
  if (gEntitiesManagerTask != NULL) {
    struct EntitiesManager *em = TASK_DATA(gEntitiesManagerTask);
    u32 *list = (u32 *)em->IA;
    u16 columns;
    u32 column;
    u32 offset;

    REGION_ENTITIES(list, columns);
    column = recv->round.eventData[0];
    offset = REGION_OFFSET(list, columns, column, recv);
    if (offset != 0) {
      struct ListEntity *me;

      offset -= 8;
      me = (struct ListEntity *)((u8 *)list + offset);
      me += recv->round.eventData[2];

      if (recv->round.eventData[3] == 0 || (recv->round.eventData[3] == 1 && (s8)me->x == ENTITY_INITIALIZED)) {
        *(s8 *)&me->x = ENTITY_GONE;
      }
    }
  }
}

/** ReceiveRoomEvent_ItemBoxBreak, 0x08018334: an item box gone. */
void ReceiveRoomEvent_ItemBoxBreak(union SioPacket *recv, u8 id) {
  if (gEntitiesManagerTask != NULL) {
    struct EntitiesManager *em = TASK_DATA(gEntitiesManagerTask);
    u32 *list = (u32 *)em->items;
    u16 columns;
    u32 column;

    REGION_ENTITIES(list, columns);
    column = recv->round.eventData[0];
    {
      register u32 offset IN_R1 = REGION_OFFSET(list, columns, column, recv);
      if (offset != 0) {
        struct BoxEntity *me;

        offset -= 8;
        me = (struct BoxEntity *)((u8 *)list + offset);
        me += recv->round.eventData[2];
        *(s8 *)&me->x = ENTITY_GONE;
      }
    }
  }
}

/** ReceiveRoomEvent_EnemyDestroyed, 0x08018388: an enemy gone. */
void ReceiveRoomEvent_EnemyDestroyed(union SioPacket *recv, u8 id) {
  if (gEntitiesManagerTask != NULL) {
    struct EntitiesManager *em = TASK_DATA(gEntitiesManagerTask);
    u32 *list = (u32 *)em->enemies;
    u16 columns;
    u32 column;

    REGION_ENTITIES(list, columns);
    column = recv->round.eventData[0];
    {
      register u32 offset IN_R1 = REGION_OFFSET(list, columns, column, recv);
      if (offset != 0) {
        struct ListEntity *me;

        offset -= 8;
        me = (struct ListEntity *)((u8 *)list + offset);
        me += recv->round.eventData[2];
        *(s8 *)&me->x = ENTITY_GONE;
      }
    }
  }
}

/** ReceiveRoomEvent_PlayerRingLoss, 0x080183DC: the rings another player lost, scattered here from where they are. */
void ReceiveRoomEvent_PlayerRingLoss(union SioPacket *recv, u8 id) {
  InitScatteringRings(recv->round.x, recv->round.y, recv->round.eventData[0]);
}

/** ReceiveRoomEvent_MysteryItemBoxBreak, 0x080183F4: a mystery box broken, in the turn it says. */
void ReceiveRoomEvent_MysteryItemBoxBreak(union SioPacket *recv, u8 id) {
  if (gEntitiesManagerTask != NULL) {
    struct EntitiesManager *em = TASK_DATA(gEntitiesManagerTask);
    u32 *list = (u32 *)em->IA;
    u16 columns;
    u32 column;

    REGION_ENTITIES(list, columns);
    column = recv->round.eventData[0];
    {
      register u32 offset IN_R1 = REGION_OFFSET(list, columns, column, recv);
      if (offset != 0) {
        struct ListEntity *me;

        offset -= 8;
        me = (struct ListEntity *)((u8 *)list + offset);
        me += recv->round.eventData[2];
        me->d[1] = recv->round.eventData[3];
      }
    }
  }
}

/** ReceiveRoomEvent_8, 0x08018444: this console's player held by another one, or let go. */
void ReceiveRoomEvent_8(union SioPacket *recv, u8 id) {
  if (SIO_ID() == recv->round.eventData[0]) {
    if (recv->round.eventData[1] != 0) {
      gStagePlayer.moveState |= 0x10000;
    } else {
      gStagePlayer.moveState &= ~0x10000;
    }
  }
}

/** ReceiveRoomEvent_CollectChao, 0x08018484: a Chao with another player now, whose bit goes from the one who tells to
 *  the one who has it. */
void ReceiveRoomEvent_CollectChao(union SioPacket *recv, u8 id) {
  struct Task **tasks = CHAO_TASKS;
  struct ChaoOwner *chao = TASK_DATA(tasks[recv->round.eventData[0]]);
  struct MpPlayer *mpp;

  chao->player = recv->round.eventData[1];
  mpp = TASK_DATA(gMultiplayerPlayerTasks[id]);
  mpp->unk5C &= ~(0x10000 << recv->round.eventData[0]);

  mpp = TASK_DATA(gMultiplayerPlayerTasks[recv->round.eventData[1]]);
  mpp->unk5C |= 0x10000 << recv->round.eventData[0];

  m4aSongNumStart(SE_CHAO_HUH);
}
