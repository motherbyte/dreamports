// The item box: a monitor with its item's picture, solid to stand on, broken open by a player who attacks it, and
// knocked off a ledge from below.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "malloc.h"
#include "stage_init.h"
#include "extra_hooks.h"
#include "time_objects.h"

s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Itembox(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void CreateDustCloud(s16 x, s16 y);
void *CreateRoomEvent(void);
int Div(int num, int denom);
struct Task *CreateItemTask_Shield_Normal(s8 playerId);
struct Task *CreateItemTask_Shield_Magnetic(s8 playerId);
struct Task *CreateItemTask_Invincibility(s8 playerId);
extern struct MP2KPlayerState gMPlayInfo_BGM;
void m4aMPlayTempoControl(struct MP2KPlayerState *mplayInfo, u16 tempo);

// its sprite and its item's, and the tiles each takes
#define ANIM_ITEMBOX 705
#define ANIM_ITEMBOX_TYPE 706
#define TILES_ITEMBOX 16
#define TILES_ITEMBOX_TYPE 4
// the sound of a box broken open
#define SE_ITEM_BOX 167
// the items a box holds
#define ITEM_ONE_UP 0
#define ITEM_SHIELD 1
#define ITEM_SHIELD_MAGNETIC 2
#define ITEM_INVINCIBILITY 3
#define ITEM_SPEED_UP 4
#define ITEM_RINGS_RANDOM 5
#define ITEM_RINGS_5 6
#define ITEM_RINGS_10 7
#define ITEM_MP_8 8
#define ITEM_MP_9 9
#define ITEM_MP_10 10
// the player's items in effect: a shield, invincibility, speed up, its magnetic shield, and being slowed down by
// another player's item
#define ITEM_EFFECT_SHIELD 0x01
#define ITEM_EFFECT_INVINCIBILITY 0x02
#define ITEM_EFFECT_SPEED_UP 0x04
#define ITEM_EFFECT_SHIELD_MAGNETIC 0x08
#define ITEM_EFFECT_MP_SLOW_DOWN 0x10
// how long invincibility and speed up last, in frames, and the music's tempo while sped up
#define ITEM_EFFECT_FRAMES 1200
#define SPEED_UP_TEMPO 0x200
// how long the item shows above the broken box before it's given, and before it's gone
#define ITEM_SHOWN_FRAMES 60
#define ITEM_GONE_FRAMES 30
// the sound of rings given, and the tunes the music manager plays for an extra life and invincibility
#define SE_RINGS 117
#define MUSIC_PLAY 0x10
// the Moon, where a hundred rings give no life, the game of collecting rings, where a player holds at most 255, and
// the plain game, the only one with lives
#define LEVEL_THE_MOON 13
#define GAME_MODE_SINGLE_PLAYER 0
#define GAME_MODE_COLLECT_RINGS 6
#define MAX_RINGS_COLLECT 255
// what a console tells the others when one of its boxes gives an item meant for them, and which
#define ROOMEVENT_TYPE_ITEMEFFECT_APPLIED 6
#define ITEM_EFFECT_EVENT_MP_9 0
#define ITEM_EFFECT_EVENT_MP_8 4
#define ITEM_EFFECT_EVENT_MP_10 5
// the games a box behaves differently in
#define GAME_MODE_TIME_ATTACK 1
#define GAME_MODE_RACE 2
#define GAME_MODE_MULTI_PLAYER 3
#define GAME_MODE_TEAM_PLAY 5
// which console of a multiplayer game this is
#define SIO_ID ((REG_READ32(REG_SIOCNT) << 26) >> 30)

/** The item box's task: its entity, its sprite and its item's, how far it has fallen and how fast, whether it's
 *  falling, which item it holds, and the frames since it broke. Once it's broken, how far it has fallen is how high
 *  its item has risen, and whether it's falling counts the frames its item has shown. */
struct ItemBox {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ struct Sprite item;
  /* 0x6C */ s16 offsetY;
  /* 0x6E */ s16 speedY;
  /* 0x70 */ u8 falling;
  /* 0x71 */ u8 kind;
  /* 0x72 */ u8 frames;
};

/** Another console's player, as far as what it's doing. */
struct MultiplayerPlayerState {
  /* 0x00 */ u8 filler0[0x5C];
  /* 0x5C */ u32 unk5C;
};

/** What a console tells the others when a box breaks: which box, by its region and number. */
struct RoomEvent_ItemBoxBreak {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 x;
  /* 0x02 */ u8 y;
  /* 0x03 */ u8 id;
};
#define ROOMEVENT_TYPE_ITEMBOX_BREAK 2

/** What a console tells the others when one of its boxes gives an item meant for them: which, and to whom. */
struct RoomEvent_ItemEffect {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 effect;
  /* 0x02 */ u8 targetPlayer;
};

/** Another console's player, as far as where it is. */
struct MultiplayerPlayerPlace {
  /* 0x00 */ u8 filler0[0x50];
  /* 0x50 */ s16 x;
  /* 0x52 */ s16 y;
};

// the player's rings, lives and the music manager's state, which plays a tune it's told to
#define gRingCount gUnknown_03004FEC
#define gNumLives gUnknown_03005024
#define gMusicManagerState gUnknown_03005040
#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)

// how many rings a box of random rings gives, one of six
extern const s8 ItemBox_RingAmountTable[6];

// each item's picture, and the items a box shows in turn in a race and in a multiplayer game
extern const u8 gUnknown_080B84E0[];
extern const u8 gUnknown_080B84F0[8];
extern const u8 gUnknown_080B84F8[4];

void CreateEntity_ItemBox(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_ItemBoxMain(void);
void Task_Itembox2(void);
void Task_Itembox3(void);
void Task_Itembox4(void);
void TaskDestructor_ItemBox(struct Task *t);

/** CreateEntity_ItemBox, 0x0801E5D8: the item box's task for its entity, its sprite where it is in the stage and its
 *  item's picture, the character's own face for an extra life. Time Attack has no extra lives, so none is made. */
void CreateEntity_ItemBox(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct ItemBox *itembox;
  struct Sprite *s, *box;

  if (gGameMode == GAME_MODE_TIME_ATTACK && me->index == ITEM_ONE_UP) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  t = TaskCreate(CODE(Task_ItemBoxMain), sizeof(struct ItemBox), 0x2000, 0, CODE(TaskDestructor_ItemBox));
  itembox = TASK_DATA(t);
  s = &itembox->s;

  itembox->base.regionX = regionX;
  itembox->base.regionY = regionY;
  itembox->base.me = me;
  itembox->base.meX = me->x;
  itembox->base.id = id;

  itembox->speedY = 0;
  itembox->offsetY = 0;
  itembox->falling = 0;
  itembox->kind = me->index;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_ITEMBOX);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_ITEMBOX;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);

  box = s;
  s = &itembox->item;
  DMA3_COPY16(box, s, sizeof(*s));
  s->graphics.dest = VramMalloc(TILES_ITEMBOX_TYPE);
  s->graphics.anim = ANIM_ITEMBOX_TYPE;
  s->variant = gUnknown_080B84E0[itembox->kind];

  if (itembox->kind == ITEM_ONE_UP) {
    s->variant += gSelectedCharacter;
  }

  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->palId = 0;
  s->oamFlags = SPRITE_OAM_ORDER(19);
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  UpdateSpriteAnimation(s);
}

/** Task_ItemBoxMain, 0x0801E798: a frame of the item box. Knocked from below it falls until the ground is under it.
 *  It's solid for each player, unless something else holds them, and one who attacks it breaks it open: its sound,
 *  its dust, whoever stood on it in the air again, the others in a multiplayer game told, and its item's task from
 *  then on. A box another console broke breaks here too. Off the screen it goes. In a race or a multiplayer game its
 *  item changes with the stage's clock. */
void Task_ItemBoxMain(void) {
  bool32 otherBusy = FALSE;
  struct ItemBox *itembox = TASK_DATA(gCurTask);
  struct Sprite *s = &itembox->s;
  struct MapEntity *me = itembox->base.me;
  s16 worldX = TO_WORLD_POS(itembox->base.meX, itembox->base.regionX);
  s16 worldY = TO_WORLD_POS(itembox->base.me->y, itembox->base.regionY);
  s32 res;

  TIME(0x0801E798, 0x0801E7E2, gGameMode > GAME_MODE_TIME_ATTACK ? 0x0801E7E5u : 0x0801E861u, IW, IW, IW, IW, IW, EW,
       IW, IW);
#ifndef MATCHING
  if (gGameMode > GAME_MODE_TIME_ATTACK)
    TIME(0x0801E7E4, 0x0801E7EE, (s8)me->x == -3 ? 0x0801E7F1u : 0x0801E861u, EW);
#endif
  if (gGameMode > GAME_MODE_TIME_ATTACK && (s8)me->x == -3) {
    TIME(0x0801E7F0, 0x0801E7F4, 0x080977E5u);
    m4aSongNumStart(SE_ITEM_BOX);
    TIME(0x0801E7F6, 0x0801E80E, 0x0801FEA1u, IW);
    CreateDustCloud(worldX, worldY + itembox->offsetY);
    gCurTask->main = CODE(Task_Itembox3);
    itembox->falling = otherBusy;

    TIME(0x0801E810, 0x0801E82A, (gStagePlayer.moveState & 8) ? 0x0801E82Fu : 0x0801E82Du, IW, IW, IW, IW);
    if (gStagePlayer.moveState & 8) {
      TIME(0x0801E82E, 0x0801E832, gStagePlayer.unk28 == (u32)s ? 0x0801E837u : 0x0801E835u, IW);
      if (gStagePlayer.unk28 == (u32)s) {
        gStagePlayer.moveState &= ~8;
        gStagePlayer.moveState |= 2;
        TIME(0x0801E836, 0x0801E842, 0x0801EBDBu, IW);
      }
#ifndef MATCHING
      else {
        TIME(0x0801E834, 0x0801E834, 0x0801EBDBu);
      }
#endif
    }
#ifndef MATCHING
    else {
      TIME(0x0801E82C, 0x0801E82C, 0x0801EBDBu);
    }
#endif
    TIME(0x0801EBDA, 0x0801EBE8, BACK);
    return;
  }

  TIME(0x0801E860, 0x0801E878, itembox->falling != 0 ? 0x0801E87Bu : 0x0801E8C1u, IW);
  if (itembox->falling != 0) {
    itembox->offsetY += itembox->speedY >> 8;
    itembox->speedY += 40;

    TIME(0x0801E87A, 0x0801E8AC, 0x08040165u, IW, IW, IW, IW, IW, IW);
    res = EntitySensorCast(worldY + itembox->offsetY, worldX, 1, 8, NULL, CODE(GetTileHeightAndRotation));
    TIME(0x0801E8AE, 0x0801E8B2, res < 0 ? 0x0801E8B5u : 0x0801E8C1u);
    if (res < 0) {
      itembox->offsetY += res;
      itembox->falling = 0;
      TIME(0x0801E8B4, 0x0801E8BE, 0x0801E8C1u, IW, IW, IW);
    }
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + itembox->offsetY;

  TIME(0x0801E8C0, 0x0801E8E0, gGameMode == GAME_MODE_MULTI_PLAYER ? 0x0801E8E7u : 0x0801E8E3u, IW, IW, IW, IW, IW, IW);
#ifndef MATCHING
  if (gGameMode != GAME_MODE_MULTI_PLAYER)
    TIME(0x0801E8E2, 0x0801E8E4, gGameMode != GAME_MODE_TEAM_PLAY ? 0x0801E92Fu : 0x0801E8E7u);
#endif
  if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
#ifdef MATCHING
    // the same loop as below, with its jump back written out: the console's compiler keeps the table of players in
    // one register only when it isn't told this is a loop
    u8 i = 0;
    if (gMultiplayerPlayerTasks[0] != NULL) {
      struct Task **tasks = gMultiplayerPlayerTasks;
    next:
      if (i != SIO_ID) {
        struct MultiplayerPlayerState *mpp = TASK_DATA(tasks[i]);
        if (mpp->unk5C & 4) {
          otherBusy = TRUE;
        }
      }
      i++;
      if (i < 4 && tasks[i] != NULL) goto next;
    }
#else
    u8 i;
    TIME(0x0801E8E6, 0x0801E8EE, gMultiplayerPlayerTasks[0] == NULL ? 0x0801E92Fu : 0x0801E8F1u, IW);
    if (gMultiplayerPlayerTasks[0] != NULL) TIME(0x0801E8F0, 0x0801E8F0, 0x0801E8F3u);
    for (i = 0; i < 4 && gMultiplayerPlayerTasks[i] != NULL; i++) {
      TIME(0x0801E8F2, 0x0801E8FC, i == SIO_ID ? 0x0801E91Bu : 0x0801E8FFu, 0x04000128u);
      if (i != SIO_ID) {
        struct MultiplayerPlayerState *mpp = TASK_DATA(gMultiplayerPlayerTasks[i]);
        TIME(0x0801E8FE, 0x0801E914, (mpp->unk5C & 4) ? 0x0801E917u : 0x0801E91Bu, IW, IW, IW);
        if (mpp->unk5C & 4) {
          otherBusy = TRUE;
          TIME(0x0801E916, 0x0801E918, 0x0801E91Bu);
        }
      }
      TIME(0x0801E91A, 0x0801E922, i + 1 > 3 ? 0x0801E92Fu : 0x0801E925u);
      if (i < 3) TIME(0x0801E924, 0x0801E92C, gMultiplayerPlayerTasks[i + 1] != NULL ? 0x0801E8F3u : 0x0801E92Fu, IW);
    }
#endif
  }

  TIME(0x0801E92E, 0x0801E93A, (gStagePlayer.moveState & 0x400000) ? 0x0801E93Du : 0x0801E945u, IW);
#ifndef MATCHING
  if (gStagePlayer.moveState & 0x400000) {
    TIME(0x0801E93C, 0x0801E940, otherBusy ? 0x0801E945u : 0x0801E943u);
    if (!otherBusy) TIME(0x0801E942, 0x0801E942, 0x0801EAADu);
  }
#endif
  if (!(gStagePlayer.moveState & 0x400000) || otherBusy) {
    TIME(0x0801E944, 0x0801E94E, (s8)gUnknown_03005088 > 1 ? 0x0801E951u : 0x0801E969u, IW);
    if ((s8)gUnknown_03005088 > 1) {
      TIME(0x0801E950, 0x0801E966, 0x080096B1u, IW);
      sub_80096B0(s, worldX, worldY + itembox->offsetY, &gStagePartner);
    }

#ifndef MATCHING
    // the Rush boost's box breaks it, shaking the screen (itembox.js)
    if (sa_rush_box(s, worldX, worldY + itembox->offsetY, &gStagePlayer)) {
      sa_rush_shake();
      goto broken;
    }
    {
      int on = FALSE;

      TIME(0x0801E968, 0x0801E972, (gStagePlayer.moveState & 8) ? 0x0801E975u : 0x0801E97Bu, IW);
      if (gStagePlayer.moveState & 8) {
        on = gStagePlayer.unk28 == (u32)s;
        TIME(0x0801E974, 0x0801E978, on ? 0x0801E987u : 0x0801E97Bu, IW);
      }
      if (!on) {
        TIME(0x0801E97A, 0x0801E984, gStagePlayer.bodySprite->s.hitboxes[1].index == -1 ? 0x0801E987u : 0x0801E9CDu, IW,
             IW);
        if (gStagePlayer.bodySprite->s.hitboxes[1].index != -1) TIME(0x0801E9CC, 0x0801E9E2, 0x0800ABEDu, IW);
      }
    }
#endif
    if (((gStagePlayer.moveState & 8) && gStagePlayer.unk28 == (u32)s)
        || gStagePlayer.bodySprite->s.hitboxes[1].index == -1) {
      // a player who stands on it, or has no body to hit with, can only knock it from below
      TIME(0x0801E986, 0x0801E99C, 0x080096B1u, IW);
      if (sub_80096B0(s, worldX, worldY + itembox->offsetY, &gStagePlayer) & 0x10000) {
        itembox->speedY = -0x100;
        itembox->falling = 0xFF;
        TIME(0x0801E99E, 0x0801E9A6, 0x0801E9ABu);
        TIME(0x0801E9AA, 0x0801E9AA, 0x0801E9F1u);
        TIME(0x0801E9F0, 0x0801EA00, 0x0801EAADu, IW, IW);
      }
#ifndef MATCHING
      else {
        TIME(0x0801E99E, 0x0801E9A6, 0x0801E9A9u);
        TIME(0x0801E9A8, 0x0801E9A8, 0x0801EAADu);
      }
#endif
    } else if ((res = Coll_Player_Itembox(s, worldX, worldY + itembox->offsetY, &gStagePlayer)) & 0x10000) {
      itembox->speedY = -0x100;
      itembox->falling = 0xFF;
      TIME(0x0801E9E4, 0x0801E9EE, 0x0801E9F1u);
      TIME(0x0801E9F0, 0x0801EA00, 0x0801EAADu, IW, IW);
    } else if (res & 0x28) {
      TIME(0x0801E9E4, 0x0801E9EE, 0x0801EA03u);
      TIME(0x0801EA02, 0x0801EA08, 0x0801EA0Bu);
#ifndef MATCHING
    broken:
      TIME(0x0801EA0A, 0x0801EA16, (gStagePlayer.moveState & 8) ? 0x0801EA19u : 0x0801EA2Fu, IW);
      if (gStagePlayer.moveState & 8)
        TIME(0x0801EA18, 0x0801EA1C, gStagePlayer.unk28 == (u32)s ? 0x0801EA1Fu : 0x0801EA2Fu, IW);
#endif
      if ((gStagePlayer.moveState & 8) && gStagePlayer.unk28 == (u32)s) {
        gStagePlayer.moveState &= ~8;
        gStagePlayer.moveState &= ~0x20;
        gStagePlayer.moveState |= 2;
        TIME(0x0801EA1E, 0x0801EA2C, 0x0801EA2Fu, IW);
      }

      TIME(0x0801EA2E, 0x0801EA38, (gStagePartner.moveState & 8) ? 0x0801EA3Bu : 0x0801EA51u, IW);
#ifndef MATCHING
      if (gStagePartner.moveState & 8)
        TIME(0x0801EA3A, 0x0801EA3E, gStagePartner.unk28 == (u32)s ? 0x0801EA41u : 0x0801EA51u, IW);
#endif
      if ((gStagePartner.moveState & 8) && gStagePartner.unk28 == (u32)s) {
        gStagePartner.moveState &= ~8;
        gStagePartner.moveState &= ~0x20;
        gStagePartner.moveState |= 2;
        TIME(0x0801EA40, 0x0801EA4E, 0x0801EA51u, IW);
      }

      TIME(0x0801EA50, 0x0801EA54, 0x080977E5u);
      m4aSongNumStart(SE_ITEM_BOX);
      TIME(0x0801EA56, 0x0801EA68, 0x0801FEA1u, IW);
      CreateDustCloud(worldX, worldY + itembox->offsetY);

      gCurTask->main = CODE(Task_Itembox2);
      itembox->falling = 0;

      TIME(0x0801EA6A, 0x0801EA7E, gGameMode > GAME_MODE_TIME_ATTACK ? 0x0801EA83u : 0x0801EA81u, IW, IW, IW, IW);
      if (gGameMode > GAME_MODE_TIME_ATTACK) {
        struct RoomEvent_ItemBoxBreak *event;
        TIME(0x0801EA82, 0x0801EA84, 0x080182B1u);
        event = CreateRoomEvent();
        event->type = ROOMEVENT_TYPE_ITEMBOX_BREAK;
        event->x = itembox->base.regionX;
        event->y = itembox->base.regionY;
        event->id = itembox->base.id;
        TIME(0x0801EA86, 0x0801EA96, 0x0801EBDBu, IW, IW, IW, IW, IW, IW, IW);
      }
#ifndef MATCHING
      else {
        TIME(0x0801EA80, 0x0801EA80, 0x0801EBDBu);
      }
#endif
      TIME(0x0801EBDA, 0x0801EBE8, BACK);
      return;
    }
#ifndef MATCHING
    else {
      TIME(0x0801E9E4, 0x0801E9EE, 0x0801EA03u);
      TIME(0x0801EA02, 0x0801EA08, 0x0801EAADu);
    }
#endif
  }

#ifndef MATCHING
  TIME(0x0801EAAC, 0x0801EABE, worldX > gStageCamera.x + 368 ? 0x0801EAE3u : 0x0801EAC1u, IW);
  if (worldX <= gStageCamera.x + 368) {
    TIME(0x0801EAC0, 0x0801EAC6, worldX < gStageCamera.x - 128 ? 0x0801EAE3u : 0x0801EAC9u);
    if (worldX >= gStageCamera.x - 128) {
      TIME(0x0801EAC8, 0x0801EAD8, worldY > gStageCamera.y + 288 ? 0x0801EAE3u : 0x0801EADBu, IW);
      if (worldY <= gStageCamera.y + 288)
        TIME(0x0801EADA, 0x0801EAE0, worldY < gStageCamera.y - 128 ? 0x0801EAE3u : 0x0801EB25u);
    }
  }
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY)) {
    TIME(0x0801EAE2, 0x0801EAEE, (u16)(s->x + 128) > 240 + 256 ? 0x0801EB0Du : 0x0801EAF1u, IW);
    if ((u16)(s->x + 128) <= 240 + 256) {
      TIME(0x0801EAF0, 0x0801EAFE, s->y + 128 + itembox->offsetY < 0 ? 0x0801EB0Du : 0x0801EB01u, IW, IW);
      if (s->y + 128 + itembox->offsetY >= 0)
        TIME(0x0801EB00, 0x0801EB0A, s->y > 160 + 128 ? 0x0801EB0Du : 0x0801EB25u, IW);
    }
  }
#endif
  // off the screen: its fall counts for the top edge and not for the bottom one
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY)
      && ((u16)(s->x + 128) > 240 + 256 || s->y + 128 + itembox->offsetY < 0 || s->y > 160 + 128)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, itembox->base.meX);
    TIME(0x0801EB0C, 0x0801EB18, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x0801EB1A, 0x0801EB1A, 0x0801EBDBu);
    TIME(0x0801EBDA, 0x0801EBE8, BACK);
    return;
  }

  TIME(0x0801EB24, 0x0801EB28, 0x08004159u);
  DisplaySprite(s);

  s = &itembox->item;

  TIME(0x0801EB2A, 0x0801EB3A,
       gGameMode == GAME_MODE_RACE || gGameMode == GAME_MODE_MULTI_PLAYER ? 0x0801EB3Du : 0x0801EBBBu, IW);
  if (gGameMode == GAME_MODE_RACE || gGameMode == GAME_MODE_MULTI_PLAYER) {
    TIME(0x0801EB3C, 0x0801EB48, ((gUnknown_03005120 >> 5) & 1) ? 0x0801EB4Bu : 0x0801EB8Du, IW);
    if ((gUnknown_03005120 >> 5) & 1) {
      u32 kind = gUnknown_080B84F8[gUnknown_03005010 % 4u];
      itembox->kind = kind;

      TIME(0x0801EB4A, 0x0801EB6A, (gCurrentLevel >> 1) != 5 ? 0x0801EBA7u : 0x0801EB6Du, IW, ROM, IW, IW);
#ifndef MATCHING
      if ((gCurrentLevel >> 1) == 5) TIME(0x0801EB6C, 0x0801EB6E, kind != ITEM_MP_8 ? 0x0801EBA7u : 0x0801EB71u);
#endif
      if ((gCurrentLevel >> 1) == 5 && kind == ITEM_MP_8) {
        itembox->kind = ITEM_MP_10;
        TIME(0x0801EB70, 0x0801EB74, 0x0801EBA7u, IW);
      }
    } else {
      itembox->kind = gUnknown_080B84F0[((gUnknown_03005120 >> 6) + me->index) % 8u];
      TIME(0x0801EB8C, 0x0801EBA4, 0x0801EBA7u, EW, ROM, IW);
    }

    s->variant = gUnknown_080B84E0[itembox->kind];
    TIME(0x0801EBA6, 0x0801EBB8, 0x080034CDu, IW, ROM, IW);
    UpdateSpriteAnimation(s);
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + itembox->offsetY;
  TIME(0x0801EBBA, 0x0801EBD8, 0x08004159u, IW, IW, IW, IW, IW);
  DisplaySprite(s);
  TIME(0x0801EBDA, 0x0801EBE8, BACK);
}

// rings given to the player: a hundred more is an extra life in the plain game, but on the Moon, and in the game of
// collecting rings nobody holds more than 255
#define GIVE_RINGS(count)                                                                                              \
  {                                                                                                                    \
    {                                                                                                                  \
      s32 hundredsBefore, hundreds;                                                                                    \
      u16 before = gRingCount;                                                                                         \
      gRingCount = before + (count);                                                                                   \
      if (gCurrentLevel != LEVEL_THE_MOON) {                                                                           \
        hundreds = Div(gRingCount, 100);                                                                               \
        hundredsBefore = Div(before, 100);                                                                             \
        if (hundreds != hundredsBefore && gGameMode == GAME_MODE_SINGLE_PLAYER) {                                      \
          u16 lives = gNumLives + 1;                                                                                   \
          gNumLives = lives;                                                                                           \
          gMusicManagerState[3] = MUSIC_PLAY;                                                                          \
        }                                                                                                              \
      }                                                                                                                \
    }                                                                                                                  \
    if (gGameMode == GAME_MODE_COLLECT_RINGS) {                                                                        \
      if (gRingCount > MAX_RINGS_COLLECT) {                                                                            \
        gRingCount = MAX_RINGS_COLLECT;                                                                                \
      }                                                                                                                \
    }                                                                                                                  \
    m4aSongNumStart(SE_RINGS);                                                                                         \
  }

/** Task_Itembox2, 0x0801EBF8: the broken box's item rising above it, given to the player after a second: an extra
 *  life, a shield, a magnetic shield, invincibility with its tune, speed up with the music faster, rings, or, in a
 *  multiplayer game, an item meant for the others, told to them. The farthest other player is the one item 8 is
 *  meant for. Then it fades. */
void Task_Itembox2(void) {
  struct ItemBox *itembox = TASK_DATA(gCurTask);
  struct MapEntity *me = itembox->base.me;
  struct Sprite *s;
  s16 worldY, worldX;
  struct RoomEvent_ItemEffect *event;

  itembox->offsetY--;
  itembox->falling++;

  worldX = TO_WORLD_POS(itembox->base.meX, itembox->base.regionX);
  worldY = TO_WORLD_POS(me->y, itembox->base.regionY) + itembox->offsetY;

  if (itembox->falling >= ITEM_SHOWN_FRAMES) {
    switch (itembox->kind) {
    case ITEM_ONE_UP:
#ifndef MATCHING
      // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js prize)
      if (sa_fixes_on()) gNumLives = sa_fixes_life_more(gNumLives); else
#endif
      gNumLives++;
      gMusicManagerState[3] = MUSIC_PLAY;
      break;

    case ITEM_SHIELD:
      gStagePlayer.itemEffect |= ITEM_EFFECT_SHIELD;
      gStagePlayer.itemEffect &= ~ITEM_EFFECT_SHIELD_MAGNETIC;
      CreateItemTask_Shield_Normal(gStagePlayer.playerId);
      break;

    case ITEM_SHIELD_MAGNETIC:
      gStagePlayer.itemEffect &= ~ITEM_EFFECT_SHIELD;
      gStagePlayer.itemEffect |= ITEM_EFFECT_SHIELD_MAGNETIC;
      CreateItemTask_Shield_Magnetic(gStagePlayer.playerId);
      break;

    case ITEM_INVINCIBILITY:
      if (!(gStagePlayer.itemEffect & ITEM_EFFECT_INVINCIBILITY)) {
        CreateItemTask_Invincibility(gStagePlayer.playerId);
        gMusicManagerState[2] = MUSIC_PLAY;
      }
      gStagePlayer.itemEffect |= ITEM_EFFECT_INVINCIBILITY;
      // the player's invincibility, counted down a frame at a time
      gStagePlayer.unk1E = ITEM_EFFECT_FRAMES;
      break;

    case ITEM_SPEED_UP:
      gStagePlayer.itemEffect |= ITEM_EFFECT_SPEED_UP;
      // the player's speed up, counted down a frame at a time
      gStagePlayer.unk20 = ITEM_EFFECT_FRAMES;
      m4aMPlayTempoControl(&gMPlayInfo_BGM, SPEED_UP_TEMPO);
      if (gGameMode > GAME_MODE_TIME_ATTACK) {
        gStagePlayer.itemEffect &= ~ITEM_EFFECT_MP_SLOW_DOWN;
      }
      break;

    case ITEM_RINGS_RANDOM: {
      s16 rings = ItemBox_RingAmountTable[(u32)PseudoRandom32() % 6];
#ifndef MATCHING
      // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js addRings)
      {
        u8 livesBefore = gNumLives;
#endif
      GIVE_RINGS(rings);
#ifndef MATCHING
        if (sa_fixes_on() && livesBefore == 255 && gNumLives == 0) {
          gNumLives = 255;
        }
      }
#endif
    } break;

    case ITEM_RINGS_5:
#ifndef MATCHING
      // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js addRings)
      {
        u8 livesBefore = gNumLives;
#endif
      GIVE_RINGS(5);
#ifndef MATCHING
        if (sa_fixes_on() && livesBefore == 255 && gNumLives == 0) {
          gNumLives = 255;
        }
      }
#endif
      break;

    case ITEM_RINGS_10:
#ifndef MATCHING
      // with the bugs fixed the lives stop at 255, where the cartridge goes round to 0 (game.js addRings)
      {
        u8 livesBefore = gNumLives;
#endif
      GIVE_RINGS(10);
#ifndef MATCHING
        if (sa_fixes_on() && livesBefore == 255 && gNumLives == 0) {
          gNumLives = 255;
        }
      }
#endif
      break;

    case ITEM_MP_8: {
      u32 target = 0;
      u32 farthest = 0;
      u32 id;
      struct Task **tasks;

      for (id = 0, tasks = gMultiplayerPlayerTasks; id < 4 && tasks[id] != NULL; id++) {
        struct MultiplayerPlayerPlace *mpp;
        s32 squareX, squareY;
        s32 distance;
        u32 ownId = SIO_ID;

        if (id == ownId) continue;

        mpp = TASK_DATA(tasks[id]);
        squareX = (mpp->x - (gStagePlayer.x >> 8)) * (mpp->x - (gStagePlayer.x >> 8));
        squareY = (mpp->y - (gStagePlayer.y >> 8)) * (mpp->y - (gStagePlayer.y >> 8));
        distance = squareX + squareY;
        if (farthest < distance) {
          farthest = distance;
          target = id;
        }
      }

      {
        event = CreateRoomEvent();
        event->type = ROOMEVENT_TYPE_ITEMEFFECT_APPLIED;
        event->effect = ITEM_EFFECT_EVENT_MP_8;
        event->targetPlayer = target;
      }
    } break;

    case ITEM_MP_9:
      event = CreateRoomEvent();
      event->type = ROOMEVENT_TYPE_ITEMEFFECT_APPLIED;
      event->effect = ITEM_EFFECT_EVENT_MP_9;
      break;

    case ITEM_MP_10:
      event = CreateRoomEvent();
      event->type = ROOMEVENT_TYPE_ITEMEFFECT_APPLIED;
      event->effect = ITEM_EFFECT_EVENT_MP_10;
      break;
    }

    gCurTask->main = CODE(Task_Itembox4);
    itembox->falling = 0;
  }

  s = &itembox->item;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  DisplaySprite(s);
}

/** Task_Itembox3, 0x0801F014: a box another console broke, its item rising above it for a second and given to nobody
 *  here, then fading. */
void Task_Itembox3(void) {
  struct ItemBox *itembox = TASK_DATA(gCurTask);
  struct MapEntity *me = itembox->base.me;
  struct Sprite *s;
  s16 worldX, worldY;

  itembox->offsetY--;
  itembox->falling++;

  worldX = TO_WORLD_POS(itembox->base.meX, itembox->base.regionX);
  worldY = TO_WORLD_POS(me->y, itembox->base.regionY) + itembox->offsetY;

  if (itembox->falling >= ITEM_SHOWN_FRAMES) {
    gCurTask->main = CODE(Task_Itembox4);
    itembox->falling = 0;
  }

  s = &itembox->item;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  DisplaySprite(s);
}

/** Task_Itembox4, 0x0801F0B8: the given item shown where it rose to for half a second more, then the box is gone. */
void Task_Itembox4(void) {
  struct ItemBox *itembox = TASK_DATA(gCurTask);
  struct MapEntity *me = itembox->base.me;
  struct Sprite *s;
  s16 worldX, worldY;

  if (++itembox->falling > ITEM_GONE_FRAMES) {
    TaskDestroy(gCurTask);
    return;
  }

  worldX = TO_WORLD_POS(itembox->base.meX, itembox->base.regionX);
  worldY = TO_WORLD_POS(me->y, itembox->base.regionY) + itembox->offsetY;

  s = &itembox->item;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  DisplaySprite(s);
}

/** TaskDestructor_ItemBox, 0x0801F134: the box gone, its tiles and its item's given back. */
void TaskDestructor_ItemBox(struct Task *t) {
  struct ItemBox *itembox = TASK_DATA(t);

  VramFree(itembox->s.graphics.dest);
  VramFree(itembox->item.graphics.dest);
}
