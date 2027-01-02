// The mystery box of the multiplayer games: an item box among several places, open only where and when the round's
// draw says, which turns flat and thin to appear and to go, and gives one of four items.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "malloc.h"
#include "stage_init.h"
#include "time_mystery_itembox.h"
#include "time_calls.h"
#include "time.h"

int Div(int num, int denom);

s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Itembox(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void CreateDustCloud(s16 x, s16 y);
void *CreateRoomEvent(void);

// the next turn free for a sprite turned and sized
extern u8 gOamMatrixIndex;

// the box and its item, and the tiles each takes
#define ANIM_ITEMBOX 705
#define ANIM_ITEMBOX_TYPE 706
#define TILES_ITEMBOX 16
#define TILES_ITEMBOX_TYPE 4
// the sound of a box broken open
#define SE_ITEM_BOX 167
// the games the box behaves differently in
#define GAME_MODE_MULTI_PLAYER 3
#define GAME_MODE_TEAM_PLAY 5
#define GAME_MODE_COLLECT_RINGS 6
// the flags of a sprite turned and sized, and the number of the turn it uses
#define SPRITE_TRANSFORMED 0x20
#define SPRITE_TRANSFORM_INDEX 0x1F
// a sprite at its full size, and how much of its height it gains or loses in a frame
#define FULL_SIZE 0x100
#define SIZE_STEP 8
// which console of a multiplayer game this is
#define SIO_ID ((REG_READ32(REG_SIOCNT) << 26) >> 30)
// where the box open now is, in the low bits, and how many have been opened
#define gRandomItemBox gUnknown_03005074
#define PLACE_OPEN_NOW (gRandomItemBox & 7)
#define TURN_NOW (gRandomItemBox >> 4)
// the numbers every console draws the same
#define gMultiplayerPseudoRandom gUnknown_03005010

/** How the box and its item are turned and sized as they appear and go. */
struct BoxTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 scaleX;
  /* 0x04 */ s16 scaleY;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
  // the original's compiler rounds a struct up to four bytes
  /* 0x0A */ u16 fillerA;
};
void TransformSprite(struct Sprite *s, struct BoxTransform *transform);

/** The mystery box's task: its entity, its sprite and its item's, how they're turned, how it touches the player, how
 *  far it has fallen and how fast, whether it's falling, and which item it holds. Once it's broken, how far it has
 *  fallen is how high its item has risen, and whether it's falling counts the frames its item has shown. */
struct MysteryItemBox {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite box;
  /* 0x3C */ struct Sprite item;
  /* 0x6C */ struct BoxTransform transform;
  /* 0x78 */ u32 touch;
  /* 0x7C */ s16 offsetY;
  /* 0x7E */ s16 speedY;
  /* 0x80 */ u8 falling;
  /* 0x81 */ u8 kind;
  /* 0x82 */ u16 filler82;
};

/** Another console's player, as far as what it's doing. */
struct MultiplayerPlayerState {
  /* 0x00 */ u8 filler0[0x5C];
  /* 0x5C */ u32 unk5C;
};

/** What a console tells the others when a mystery box breaks: which box, by its region and number, and its turn. */
struct RoomEvent_MysteryItemBoxBreak {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 x;
  /* 0x02 */ u8 y;
  /* 0x03 */ u8 id;
  /* 0x04 */ u8 turn;
};
#define ROOMEVENT_TYPE_MYSTERY_ITEMBOX_BREAK 5

/** What a console tells the others when an item does something to them: which one. */
struct RoomEvent_ItemEffect {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 effect;
};
#define ROOMEVENT_TYPE_ITEM_EFFECT 6

/** How many rings a box gives, one of six. */
extern const s8 ItemBox_RingAmountTable[6];

#define SE_RINGS 117
#define LEVEL_THE_MOON 13
#define PseudoRandom32() (gPseudoRandom = (gPseudoRandom * 0x196225) + 0x3C6EF35F)
/** Rings for the player, with a life for each hundred in a game for one. */
#define GIVE_RINGS(count)                                          \
  {                                                                \
    s32 hundredsBefore, hundreds;                                  \
    u16 before = gUnknown_03004FEC;                                       \
    gUnknown_03004FEC = before + (count);                                 \
    if (gCurrentLevel != LEVEL_THE_MOON) {                         \
      hundreds = Div(gUnknown_03004FEC, 100);                             \
      hundredsBefore = Div(before, 100);                           \
      if (hundreds != hundredsBefore && gGameMode == 0) {          \
        u16 lives = gUnknown_03005024 + 1;                         \
        gUnknown_03005024 = lives;                                 \
        gUnknown_03005040[3] = 0x10;                               \
      }                                                            \
    }                                                              \
  }

// each item's picture, and each item's in the game of collecting rings
extern const u8 gUnknown_080B84D8[4];
extern const u8 gUnknown_080B84DC[4];

// the entity's own numbers: which place it is, and the last turn it opened in
#define PLACE(me) ((s8)(me)->d[0])
#define TURN(me) ((s8)(me)->d[1])

void CreateEntity_MysteryItemBox(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_MysteryItemBox_Hidden(void);
void Task_MysteryItemBox_Open(void);
void Task_MysteryItemBox_Item(void);
void Task_MysteryItemBox_ItemElsewhere(void);
void Task_801C3A0(void);
void Task_801C420(void);
void Task_801C4EC(void);
void sub_801C5C4(void);
void sub_801C69C(void);
void TaskDestructor_MysteryItemBox(struct Task *t);

/** CreateEntity_MysteryItemBox, 0x0801BA9C: the mystery box's task for its entity, open if its place is the one drawn
 *  and hidden if it isn't, with its sprite where it is in the stage and a picture for the item drawn. */
void CreateEntity_MysteryItemBox(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct MysteryItemBox *itembox;
  struct Sprite *s;

#ifndef MATCHING
  TIME(0x0801BA9C, 0x0801BAC8, PLACE_OPEN_NOW != PLACE(me) ? 0x0801BAE1u : 0x0801BACBu, IW, EW);
  if (PLACE_OPEN_NOW == PLACE(me)) TIME(0x0801BACA, 0x0801BAD2, TURN(me) > TURN_NOW ? 0x0801BAE1u : 0x0801BAD5u, EW);
  if (PLACE_OPEN_NOW == PLACE(me) && TURN(me) <= TURN_NOW) TIME(0x0801BAD4, 0x0801BAD6, 0x0801BAE3u);
  else TIME(0x0801BAE0, 0x0801BAE0, 0x0801BAE3u);
  TIME(0x0801BAE2, 0x0801BAF0, 0x08001589u);
#endif
  if (PLACE_OPEN_NOW == PLACE(me) && TURN(me) <= TURN_NOW) {
    t = TaskCreate(CODE(Task_MysteryItemBox_Open), sizeof(struct MysteryItemBox), 0x2000, 0,
                   CODE(TaskDestructor_MysteryItemBox));
  } else {
    t = TaskCreate(CODE(Task_MysteryItemBox_Hidden), sizeof(struct MysteryItemBox), 0x2000, 0,
                   CODE(TaskDestructor_MysteryItemBox));
  }

#ifndef MATCHING
  TIME(0x0801BAF2, 0x0801BB00, TURN(me) > TURN_NOW ? 0x0801BB05u : 0x0801BB03u, EW, IW);
  if (TURN(me) <= TURN_NOW) TIME(0x0801BB02, 0x0801BB02, 0x0801BB05u, EW);
#endif
  if (TURN(me) <= TURN_NOW) {
    me->d[1] = TURN_NOW;
  }

  itembox = TASK_DATA(t);
  s = &itembox->box;
  itembox->base.regionX = regionX;
  itembox->base.regionY = regionY;
  itembox->base.me = me;
  itembox->base.meX = me->x;
  itembox->base.id = id;
  itembox->speedY = 0;
  itembox->offsetY = 0;
  itembox->falling = 0;
  itembox->kind = gMultiplayerPseudoRandom % 4u;
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  SET_MAP_ENTITY_INITIALIZED(me);

  s = &itembox->box;
  TIME(0x0801BB04, 0x0801BB6C, 0x08006B55u, IW, IW, IW, IW, EW, IW, IW, IW, IW, IW, IW, IW, EW, IW, EW, IW, EW);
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
  TIME(0x0801BB6E, 0x0801BBB4, 0x080034CDu, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  UpdateSpriteAnimation(s);

  s = &itembox->item;
  TIME(0x0801BBB6, 0x0801BBC0, 0x08006B55u);
  s->graphics.dest = VramMalloc(TILES_ITEMBOX_TYPE);
  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = -1;
  s->palId = 0;
  s->oamFlags = SPRITE_OAM_ORDER(19);
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);
  s->graphics.anim = ANIM_ITEMBOX_TYPE;
#ifndef MATCHING
  TIME(0x0801BBC2, 0x0801BC16, gGameMode == GAME_MODE_COLLECT_RINGS ? 0x0801BC65u : 0x0801BC19u, IW, EW, IW, EW, IW, IW,
       IW, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
  if (gGameMode != GAME_MODE_COLLECT_RINGS) TIME(0x0801BC18, 0x0801BC1A, 0x0801BC67u);
  else TIME(0x0801BC64, 0x0801BC64, 0x0801BC67u);
  TIME(0x0801BC66, 0x0801BC78, 0x080034CDu, IW, ROM, IW);
#endif
  if (gGameMode != GAME_MODE_COLLECT_RINGS) {
    s->variant = gUnknown_080B84D8[itembox->kind];
  } else {
    s->variant = gUnknown_080B84DC[itembox->kind];
  }
  UpdateSpriteAnimation(s);
  TIME(0x0801BC7A, 0x0801BC88, BACK);
}

/** Task_MysteryItemBox_Hidden, 0x0801BC94: a place with no box now. Its turn come, the box starts to appear. Far off
 *  the screen its task goes and the entity is given back to the map. */
void Task_MysteryItemBox_Hidden(void) {
  struct MysteryItemBox *itembox = TASK_DATA(gCurTask);
  struct MapEntity *me = itembox->base.me;
  s16 worldX = TO_WORLD_POS(itembox->base.meX, itembox->base.regionX);
  s16 worldY = TO_WORLD_POS(me->y, itembox->base.regionY);

  TIME_WALK_FROM(at, 0x0801BC94);

  TIME_WALK(boxHiddenRuns, at,
            TIME_IF(BOX_HIDDEN_HERE, PLACE(me) == PLACE_OPEN_NOW) | TIME_IF(BOX_HIDDEN_LATER, TURN(me) > TURN_NOW)
                | TIME_IF(TIME_OFF_ACROSS, (u32)(worldX - gStageCamera.x + 128) > 240 + 256)
                | TIME_IF(TIME_OFF_UP, worldY - gStageCamera.y + 128 < 0)
                | TIME_IF(TIME_OFF_DOWN, worldY - gStageCamera.y > 160 + 208));
  if (PLACE(me) == PLACE_OPEN_NOW) {
    if (TURN(me) <= TURN_NOW) {
      me->d[1] = TURN_NOW;
      gCurTask->main = CODE(Task_801C420);
      return;
    }
  }

  if ((u32)(worldX - gStageCamera.x + 128) > 240 + 256 || worldY - gStageCamera.y + 128 < 0
      || worldY - gStageCamera.y > 160 + 208) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, itembox->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(boxHiddenRuns, at, 0);
  }
}

#ifndef MATCHING
// what the open box's runs ask, as it is now: what its touch with the player came to, and whether another console's
// player is busy
static u32 box_open_choices(struct MysteryItemBox *itembox, struct MapEntity *me, u32 res, u32 busy) {
  s32 screenX = itembox->box.x, screenY = itembox->box.y + itembox->offsetY;

  return TIME_IF(BOX_OPEN_HERE, PLACE(me) == PLACE_OPEN_NOW) | TIME_IF(BOX_OPEN_LATER, TURN(me) > TURN_NOW)
      | TIME_IF(BOX_OPEN_STANDING, gStagePlayer.moveState & 8)
      | TIME_IF(BOX_OPEN_ON_THIS, gStagePlayer.unk28 == (u32)&itembox->box) | TIME_IF(BOX_OPEN_TOUCHED, itembox->touch & 0x20)
      | TIME_IF(BOX_OPEN_FALLING, itembox->falling != 0) | TIME_IF(BOX_OPEN_MULTI, gGameMode == GAME_MODE_MULTI_PLAYER)
      | TIME_IF(BOX_OPEN_TEAM_PLAY, gGameMode == GAME_MODE_TEAM_PLAY)
      | TIME_IF(BOX_OPEN_ANYONE, gMultiplayerPlayerTasks[0] != NULL)
      | TIME_IF(BOX_OPEN_TELEPORTS, gStagePlayer.moveState & 0x400000) | TIME_IF(BOX_OPEN_BUSY, busy)
      | TIME_IF(BOX_OPEN_BODY, gStagePlayer.bodySprite->s.hitboxes[1].index != -1)
      | TIME_IF(BOX_OPEN_UNDER, res & 0x10000) | TIME_IF(BOX_OPEN_BREAKS, res & 0x28)
      | TIME_IF(TIME_OFF_ACROSS, (u16)(screenX + 128) > 240 + 256) | TIME_IF(TIME_OFF_UP, screenY + 128 < 0)
      | TIME_IF(TIME_OFF_DOWN, screenY > 160 + 128);
}
#endif

/** Task_MysteryItemBox_Open, 0x0801BD34: a frame of the open box. Its place no longer the one drawn, it lets the
 *  player go and starts to close. Broken on another console, it breaks here too. Knocked from below it falls until
 *  the ground is under it, and a player who attacks it breaks it open, with the others told. */
void Task_MysteryItemBox_Open(void) {
  u8 otherBusy = FALSE;
  struct MysteryItemBox *itembox = TASK_DATA(gCurTask);
  struct Sprite *s = &itembox->box;
  struct MapEntity *me = itembox->base.me;
  s16 worldX = TO_WORLD_POS(itembox->base.meX, itembox->base.regionX);
  s16 worldY = TO_WORLD_POS(me->y, itembox->base.regionY);
  u32 res;

  TIME_WALK_FROM(at, 0x0801BD34);

  TIME_WALK(boxOpenRuns, at, box_open_choices(itembox, me, 0, otherBusy));
  if (PLACE(me) != PLACE_OPEN_NOW) {
    if ((gStagePlayer.moveState & 8) && gStagePlayer.unk28 == (u32)s) {
      gStagePlayer.moveState &= ~8;
      gStagePlayer.moveState |= 2;
    }
    if (itembox->touch & 0x20) {
      gStagePlayer.moveState &= ~0x20;
      itembox->touch = 0;
    }
    gCurTask->main = CODE(sub_801C69C);
    TIME(0x08099844, 0x08099844, 0x0801C66Du);
    sub_801C69C();
    TIME_WALK(boxOpenRuns, at, 0);
    return;
  }

  if (TURN(me) > TURN_NOW) {
    m4aSongNumStart(SE_ITEM_BOX);
    TIME_WALK(boxOpenRuns, at, box_open_choices(itembox, me, 0, otherBusy));
    CreateDustCloud(worldX, worldY + itembox->offsetY);
    TIME_WALK(boxOpenRuns, at, box_open_choices(itembox, me, 0, otherBusy));
    gCurTask->main = CODE(Task_MysteryItemBox_ItemElsewhere);
    itembox->falling = otherBusy;
    if ((gStagePlayer.moveState & 8) && gStagePlayer.unk28 == (u32)s) {
      gStagePlayer.moveState &= ~8;
      gStagePlayer.moveState |= 2;
    }
    if (itembox->touch & 0x20) {
      gStagePlayer.moveState &= ~0x20;
      itembox->touch = 0;
    }
    return;
  }

  if (itembox->falling != 0) {
    s32 ground;

    itembox->offsetY += itembox->speedY >> 8;
    itembox->speedY += 40;

    ground = EntitySensorCast(worldY + itembox->offsetY, worldX, 1, 8, NULL, CODE(GetTileHeightAndRotation));
    TIME_WALK(boxOpenRuns, at, box_open_choices(itembox, me, 0, otherBusy) | TIME_IF(BOX_OPEN_LANDS, ground < 0));
    if (ground < 0) {
      itembox->offsetY += ground;
      itembox->falling = 0;
    }
  }

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + itembox->offsetY;

  if (gGameMode == GAME_MODE_MULTI_PLAYER || gGameMode == GAME_MODE_TEAM_PLAY) {
    u8 i;

    for (i = 0; i < 4; i++) {
      struct Task **tasks = gMultiplayerPlayerTasks;
#ifndef MATCHING
      struct MultiplayerPlayerState *other = tasks[i] != NULL ? TASK_DATA(tasks[i]) : NULL;

      if (other != NULL) {
        TIME_WALK(boxOpenRuns, at,
                  box_open_choices(itembox, me, 0, otherBusy) | TIME_IF(BOX_OPEN_OWN, i == SIO_ID)
                      | TIME_IF(BOX_OPEN_HOLDS, other->unk5C & 4) | TIME_IF(BOX_OPEN_LAST, i + 1 > 3)
                      | TIME_IF(BOX_OPEN_ANOTHER, i + 1 < 4 && tasks[i + 1] != NULL));
      }
#endif
      if (tasks[i] == NULL) {
        break;
      }
      if (i != SIO_ID) {
        struct MultiplayerPlayerState *mpp = TASK_DATA(gMultiplayerPlayerTasks[i]);
        if (mpp->unk5C & 4) {
          otherBusy = TRUE;
        }
      }
    }
  }

  TIME_WALK_TO(0x0801BF50, boxOpenRuns, at, box_open_choices(itembox, me, 0, otherBusy));
  TIME_WALK(boxOpenRuns, at, box_open_choices(itembox, me, 0, otherBusy));
  if (!(gStagePlayer.moveState & 0x400000) || otherBusy) {
    if (((gStagePlayer.moveState & 8) && gStagePlayer.unk28 == (u32)s)
        || gStagePlayer.bodySprite->s.hitboxes[1].index == -1) {
      // a player who stands on it, or has no body to hit with, can only knock it from below
      res = sub_80096B0(s, worldX, worldY + itembox->offsetY, &gStagePlayer);
      TIME_WALK(boxOpenRuns, at, box_open_choices(itembox, me, res, otherBusy));
      if (res & 0x10000) {
        itembox->speedY = -0x100;
        itembox->falling = 0xFF;
      }
    } else {
      res = Coll_Player_Itembox(s, worldX, worldY + itembox->offsetY, &gStagePlayer);
      TIME_WALK(boxOpenRuns, at, box_open_choices(itembox, me, res, otherBusy));
      if (res & 0x10000) {
        itembox->speedY = -0x100;
        itembox->falling = 0xFF;
      } else if (res & 0x28) {
        struct RoomEvent_MysteryItemBoxBreak *event;

        if ((gStagePlayer.moveState & 8) && gStagePlayer.unk28 == (u32)s) {
          gStagePlayer.moveState &= ~8;
          gStagePlayer.moveState &= ~0x20;
          gStagePlayer.moveState |= 2;
        }
        m4aSongNumStart(SE_ITEM_BOX);
        TIME_WALK(boxOpenRuns, at, 0);
        CreateDustCloud(worldX, worldY + itembox->offsetY);
        gCurTask->main = CODE(Task_MysteryItemBox_Item);
        itembox->falling = 0;
        me->d[1]++;

        TIME_WALK(boxOpenRuns, at, 0);
        event = CreateRoomEvent();
        TIME_WALK(boxOpenRuns, at, 0);
        event->type = ROOMEVENT_TYPE_MYSTERY_ITEMBOX_BREAK;
        event->x = itembox->base.regionX;
        event->y = itembox->base.regionY;
        event->id = itembox->base.id;
        event->turn = me->d[1];
        return;
      }
    }
    itembox->touch = res;
  }

  if ((u16)(s->x + 128) > 240 + 256 || s->y + 128 + itembox->offsetY < 0 || s->y + itembox->offsetY > 160 + 128) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, itembox->base.meX);
    TaskDestroy(gCurTask);
    TIME_WALK(boxOpenRuns, at, 0);
    return;
  }

  DisplaySprite(s);
  TIME_WALK(boxOpenRuns, at, 0);
  s = &itembox->item;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y + itembox->offsetY;
  DisplaySprite(s);
  TIME_WALK(boxOpenRuns, at, 0);
}

/** Task_MysteryItemBox_Item, 0x0801C100: a frame of the item of a box this console's player broke: it rises a point a
 *  frame, and after a second does what it does, to the others or to the player, or gives rings. */
void Task_MysteryItemBox_Item(void) {
  struct Sprite *s;
  struct RoomEvent_ItemEffect *event;
  s16 worldX, worldY;
  struct MysteryItemBox *itembox = TASK_DATA(gCurTask);
  struct MapEntity *me = itembox->base.me;

  itembox->offsetY--;
  itembox->falling++;
  worldX = TO_WORLD_POS(itembox->base.meX, itembox->base.regionX);
  worldY = TO_WORLD_POS(me->y, itembox->base.regionY) + itembox->offsetY;

#ifndef MATCHING
  TIME(0x0801C100, 0x0801C150, itembox->falling > 59 ? 0x0801C155u : 0x0801C153u, IW, IW, IW, IW, IW, IW, IW, IW, IW,
       EW, IW, IW);
  if (itembox->falling <= 59) TIME(0x0801C152, 0x0801C152, 0x0801C297u);
#endif
  if (itembox->falling > 59) {
    TIME(0x0801C154, 0x0801C15A, gGameMode == GAME_MODE_COLLECT_RINGS ? 0x0801C1B5u : 0x0801C15Du, IW);
    if (gGameMode != GAME_MODE_COLLECT_RINGS) {
      u8 kind = itembox->kind;
#ifndef MATCHING
      TIME(0x0801C15C, 0x0801C164, kind == 1 ? 0x0801C18Du : 0x0801C167u, IW);
      if (kind != 1) TIME(0x0801C166, 0x0801C168, kind < 1 ? 0x0801C16Fu : 0x0801C16Bu);
      if (kind > 1) TIME(0x0801C16A, 0x0801C16C, kind == 2 ? 0x0801C19Bu : 0x0801C16Fu);
#endif
      switch (kind) {
        default:
        case 0:
          TIME(0x0801C16E, 0x0801C170, 0x080182B1u);
          event = CreateRoomEvent();
          event->type = ROOMEVENT_TYPE_ITEM_EFFECT;
          event->effect = 0;
          TIME(0x0801C172, 0x0801C17A, 0x0801C285u, IW);
          TIME(0x0801C284, 0x0801C284, 0x0801C287u, IW);
          break;
        case 1:
          TIME(0x0801C18C, 0x0801C18E, 0x080182B1u);
          event = CreateRoomEvent();
          event->type = ROOMEVENT_TYPE_ITEM_EFFECT;
          event->effect = 1;
          TIME(0x0801C190, 0x0801C198, 0x0801C287u, IW, IW);
          break;
        case 2:
          gStagePlayer.itemEffect |= 0x20;
          gStagePlayer.unk24 = 600;
          TIME(0x0801C19A, 0x0801C1AE, 0x0801C287u, IW, IW, IW);
          break;
      }
    } else {
      u16 rings;

#ifndef MATCHING
      TIME(0x0801C1B4, 0x0801C1BC, itembox->kind == 1 ? 0x0801C279u : 0x0801C1BFu, IW);
      if (itembox->kind != 1) TIME(0x0801C1BE, 0x0801C1C0, itembox->kind > 1 ? 0x0801C1CDu : 0x0801C1C3u);
      if (itembox->kind == 0) TIME(0x0801C1C2, 0x0801C1C4, 0x0801C1D7u);
      if (itembox->kind > 1) TIME(0x0801C1CC, 0x0801C1CE, itembox->kind == 2 ? 0x0801C1D7u : 0x0801C1D1u);
      if (itembox->kind > 2) TIME(0x0801C1D0, 0x0801C1D2, itembox->kind == 3 ? 0x0801C279u : 0x0801C1D5u);
#endif
      switch (itembox->kind) {
        case 2:
        case 0:
          rings = ItemBox_RingAmountTable[(u32)PseudoRandom32() % 6];
          GIVE_RINGS(rings);
          if (gGameMode == GAME_MODE_COLLECT_RINGS && (u32)gUnknown_03004FEC > 0xFF) {
            gUnknown_03004FEC = 0xFF;
          }
          TIME(0x0801C24C, 0x0801C250, 0x080977E5u);
          m4aSongNumStart(SE_RINGS);
          TIME(0x0801C252, 0x0801C252, 0x0801C287u);
          break;
        case 1:
        case 3:
          TIME(0x0801C278, 0x0801C27A, 0x080182B1u);
          event = CreateRoomEvent();
          event->type = ROOMEVENT_TYPE_ITEM_EFFECT;
          event->effect = 3;
          TIME(0x0801C27C, 0x0801C282, 0x0801C285u, IW);
          TIME(0x0801C284, 0x0801C284, 0x0801C287u, IW);
          break;
      }
    }
    gCurTask->main = CODE(Task_801C3A0);
    itembox->falling = 0;
    TIME(0x0801C286, 0x0801C294, 0x0801C297u, IW, IW, IW);
  }

  s = &itembox->item;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  TIME(0x0801C296, 0x0801C2B4, 0x08004159u, IW, IW, IW, IW);
  DisplaySprite(s);
  TIME(0x0801C2B6, 0x0801C2BE, BACK);
}

/** Task_MysteryItemBox_ItemElsewhere, 0x0801C2CC: the same of a box another console's player broke, which does nothing
 *  here. */
void Task_MysteryItemBox_ItemElsewhere(void) {
  struct Sprite *s;
  struct MysteryItemBox *itembox = TASK_DATA(gCurTask);
  struct MapEntity *me = itembox->base.me;
  s16 worldX, worldY;

  itembox->offsetY--;
  itembox->falling++;

  worldX = TO_WORLD_POS(itembox->base.meX, itembox->base.regionX);
  worldY = TO_WORLD_POS(me->y, itembox->base.regionY) + itembox->offsetY;

  if (itembox->falling >= 60) {
    gCurTask->main = CODE(Task_801C3A0);
    itembox->falling = 0;
  }

  s = &itembox->item;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  DisplaySprite(s);
}

/** Task_801C3A0, 0x0801C370: the item still for half a second, then its place has no box. */
void Task_801C3A0(void) {
  struct Sprite *s;
  struct MysteryItemBox *itembox = TASK_DATA(gCurTask);
  struct MapEntity *me = itembox->base.me;

  if (++itembox->falling > 30) {
    gCurTask->main = CODE(Task_MysteryItemBox_Hidden);
  } else {
    s16 worldX, worldY;

    worldX = TO_WORLD_POS(itembox->base.meX, itembox->base.regionX);
    worldY = TO_WORLD_POS(me->y, itembox->base.regionY) + itembox->offsetY;

    s = &itembox->item;
    s->x = worldX - gStageCamera.x;
    s->y = worldY - gStageCamera.y;
    DisplaySprite(s);
  }
}

/** Task_801C420, 0x0801C3F0: the box's first frame as it appears: a new item drawn, and the box and its item flat, to
 *  grow from there. */
void Task_801C420(void) {
  struct MysteryItemBox *itembox = TASK_DATA(gCurTask);
  struct BoxTransform *transform = &itembox->transform;
  struct Sprite *s;

  itembox->kind = gMultiplayerPseudoRandom % 4u;
  itembox->speedY = 0;
  itembox->offsetY = 0;
  itembox->falling = 0;

  s = &itembox->item;
  s->graphics.anim = ANIM_ITEMBOX_TYPE;
  if (gGameMode != GAME_MODE_COLLECT_RINGS) {
    s->variant = gUnknown_080B84D8[itembox->kind];
  } else {
    s->variant = gUnknown_080B84DC[itembox->kind];
  }
  UpdateSpriteAnimation(s);

  itembox->box.frameFlags |= SPRITE_TRANSFORMED;
  itembox->item.frameFlags |= SPRITE_TRANSFORMED;
  transform->rotation = 0;
  transform->scaleX = FULL_SIZE;
  transform->scaleY = 0;
  transform->x = 0;
  transform->y = 0;

  gCurTask->main = CODE(Task_801C4EC);
  Task_801C4EC();
}

/** Task_801C4EC, 0x0801C4BC: the box growing to its full height, and open once it has. */
void Task_801C4EC(void) {
  struct MysteryItemBox *itembox = TASK_DATA(gCurTask);
  struct MapEntity *me = itembox->base.me;
  struct BoxTransform *transform = &itembox->transform;
  s16 worldX = TO_WORLD_POS(itembox->base.meX, itembox->base.regionX);
  s16 worldY = TO_WORLD_POS(me->y, itembox->base.regionY);

  transform->x = worldX - gStageCamera.x;
  transform->y = worldY - gStageCamera.y;

  transform->scaleY += SIZE_STEP;
  TIME_WALK_FROM(at, 0x0801C4BC);
  TIME_WALK(boxGrowsRuns, at, TIME_IF(BOX_GROWS_WHOLE, transform->scaleY >= FULL_SIZE));
  if (transform->scaleY >= FULL_SIZE) {
    itembox->box.frameFlags &= ~SPRITE_TRANSFORMED;
    itembox->item.frameFlags &= ~SPRITE_TRANSFORMED;
    transform->scaleY = FULL_SIZE;
    gCurTask->main = CODE(Task_MysteryItemBox_Open);
    TIME(0x08099844, 0x08099844, 0x0801BD35u);
    Task_MysteryItemBox_Open();
    TIME_WALK(boxGrowsRuns, at, 0);
  } else {
    struct Sprite *box, *item;

    itembox->box.frameFlags &= ~SPRITE_TRANSFORM_INDEX;
    itembox->box.frameFlags |= gOamMatrixIndex;
    itembox->item.frameFlags &= ~SPRITE_TRANSFORM_INDEX;
    itembox->item.frameFlags |= gOamMatrixIndex++;

    box = &itembox->box;
    TransformSprite(box, transform);
    TIME_WALK(boxGrowsRuns, at, 0);
    item = &itembox->item;
    TransformSprite(item, transform);

    TIME_WALK(boxGrowsRuns, at, 0);
    DisplaySprite(box);
    TIME_WALK(boxGrowsRuns, at, 0);
    DisplaySprite(item);
    TIME_WALK(boxGrowsRuns, at, 0);
  }
}

/** sub_801C5C4, 0x0801C594: the box losing its height, and hidden once it has none. */
void sub_801C5C4(void) {
  struct MysteryItemBox *itembox = TASK_DATA(gCurTask);
  struct MapEntity *me = itembox->base.me;
  struct BoxTransform *transform = &itembox->transform;
  s16 worldX = TO_WORLD_POS(itembox->base.meX, itembox->base.regionX);
  s16 worldY = TO_WORLD_POS(me->y, itembox->base.regionY);

  transform->x = worldX - gStageCamera.x;
  transform->y = worldY - gStageCamera.y;

  transform->scaleY -= SIZE_STEP;
  TIME(0x0801C594, 0x0801C5DC, transform->scaleY > 0 ? 0x0801C60Du : 0x0801C5DFu, IW, IW, IW, IW, IW, EW, IW, IW, IW,
       IW, IW, IW, IW);
  if (transform->scaleY <= 0) {
    itembox->box.frameFlags &= ~SPRITE_TRANSFORMED;
    itembox->item.frameFlags &= ~SPRITE_TRANSFORMED;
    transform->scaleY = FULL_SIZE;
    gCurTask->main = CODE(Task_MysteryItemBox_Hidden);
    TIME(0x0801C5DE, 0x0801C5FA, 0x08099845u, IW, IW, IW, IW, IW, IW);
    Task_MysteryItemBox_Hidden();
    TIME(0x0801C5FC, 0x0801C5FC, 0x0801C659u);
  } else {
    struct Sprite *box, *item;

    itembox->box.frameFlags &= ~SPRITE_TRANSFORM_INDEX;
    itembox->box.frameFlags |= gOamMatrixIndex;
    itembox->item.frameFlags &= ~SPRITE_TRANSFORM_INDEX;
    itembox->item.frameFlags |= gOamMatrixIndex++;

    box = &itembox->box;
    TIME(0x0801C60C, 0x0801C63E, 0x080037D1u, IW, IW, IW, IW, IW, IW, IW, IW, IW, IW);
    TransformSprite(box, transform);
    item = &itembox->item;
    TIME(0x0801C640, 0x0801C64A, 0x080037D1u);
    TransformSprite(item, transform);

    TIME(0x0801C64C, 0x0801C650, 0x08004159u);
    DisplaySprite(box);
    TIME(0x0801C652, 0x0801C656, 0x08004159u);
    DisplaySprite(item);
  }
  TIME(0x0801C658, 0x0801C65C, BACK);
}

/** sub_801C69C, 0x0801C66C: the box's first frame as it goes: the box and its item at their full size, to shrink from
 *  there. */
void sub_801C69C(void) {
  struct MysteryItemBox *itembox = TASK_DATA(gCurTask);
  struct BoxTransform *transform = &itembox->transform;

  itembox->box.frameFlags |= SPRITE_TRANSFORMED;
  itembox->item.frameFlags |= SPRITE_TRANSFORMED;
  transform->rotation = 0;
  transform->scaleX = FULL_SIZE;
  transform->scaleY = FULL_SIZE;
  transform->x = 0;
  transform->y = 0;

  gCurTask->main = CODE(sub_801C5C4);
  sub_801C5C4();
}

/** TaskDestructor_MysteryItemBox, 0x0801C6B8: the box's tiles and its item's given back. */
void TaskDestructor_MysteryItemBox(struct Task *t) {
  struct MysteryItemBox *itembox = TASK_DATA(t);

  VramFree(itembox->box.graphics.dest);
  VramFree(itembox->item.graphics.dest);
}
