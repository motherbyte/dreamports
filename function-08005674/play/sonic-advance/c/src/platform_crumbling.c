// The crumbling platforms: solid until a character stands on one, which then holds half a second, shakes apart tile
// by tile from its left, letting whoever is on it fall, and drops out of sight piece by piece.
#include "animation.h"
#include "core.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"
#include "platforms.h"

// the platform's tiles, and the sound of it crumbling
#define TILES_PLATFORM_CRUMBLING 32
#define SE_CRUMBLING_PLATFORM 173
// what the solid check says of a player standing on it
#define ON_TOP 0x8
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8
// a sprite turned to face left
#define SPRITE_FLIP_X 0x400
#define SPRITE_FLAG_MASK_PRIORITY 0x3000
// an entity another console in the link has set off already
#define MAP_ENTITY_SET_OFF_ELSEWHERE -3
// what tells the other consoles a platform has changed
#define ROOMEVENT_PLATFORM_CHANGE 1
// the frames a platform holds once stood on, before it crumbles
#define CRUMBLE_DELAY 30
// how fast each piece falls, and the frames between one piece and the next starting to
#define PIECE_GRAVITY 42
#define PIECES_START 31
// its pieces: 8 tiles wide and 4 high, each a sprite of the console's own of one tile
#define PIECES_WIDE 8
#define PIECES_HIGH 4
#define TILE_WIDTH 8
// a tile's number in the sprites' video memory
#define TILE_NUMBER(vram) (((u32)(vram) - OBJ_VRAM0) / 32)

/** The platform's task: its entity and sprite, and the frames since it was stood on or since it started to crumble. */
struct PlatformCrumbling {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s16 timer;
};

/** What a console tells the others of a platform that has changed: which region its entity is in, which entity, and
 *  what it does. */
struct RoomEventPlatform {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 x;
  /* 0x02 */ u8 y;
  /* 0x03 */ u8 id;
  /* 0x04 */ u8 action;
};

extern const u16 gUnknown_080B8528[];   // each level's crumbling platform
extern struct OamData *iwram_end;

u32 Coll_Player_PlatformCrumbling(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void *CreateRoomEvent(void);
struct OamData *OamMalloc(u8 order);
void VramFree(void *addr);

/** CreateEntity_PlatformCrumbling, 0x08024D5C: the task of a crumbling platform, for its entity, and its sprite, the
 *  zone's own, turned to face left when the entity's first number isn't 0. Its place on the screen is set from the
 *  entity's `x` already taken, as the original does, and set again each frame. */
void CreateEntity_PlatformCrumbling(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_PlatformCrumbling), sizeof(struct PlatformCrumbling), 0x2000, 0,
                              CODE(TaskDestructor_PlatformCrumbling));
  struct PlatformCrumbling *platform = TASK_DATA(t);
  struct SpriteBase *base = &platform->base;
  struct Sprite *s = &platform->s;

  base->regionX = regionX;
  base->regionY = regionY;
  base->me = me;
  base->meX = me->x;
  base->id = id;
  SET_MAP_ENTITY_INITIALIZED(me);

  platform->timer = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  s->graphics.dest = VramMalloc(TILES_PLATFORM_CRUMBLING);

  s->graphics.anim = gUnknown_080B8528[gCurrentLevel];
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);

  if ((s8)me->d[0] != 0) {
    s->frameFlags |= SPRITE_FLIP_X;
  }

  UpdateSpriteAnimation(s);
}

/** Task_PlatformCrumbling, 0x08024E70: a frame of the whole platform: solid for the player and the partner, and once
 *  either stands on it, its wait begins. In a linked game it crumbles at once when another console has set it off. It
 *  goes when far off, and is otherwise drawn. */
void Task_PlatformCrumbling(void) {
  struct PlatformCrumbling *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  struct MapEntity *me = platform->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if ((Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePlayer) & ON_TOP)
      || (((s8)gUnknown_03005088 == 2) && Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePartner) & ON_TOP)) {
    gCurTask->main = CODE(Task_8025008);
    platform->timer = 0;
  }

  if (gGameMode > 1 && ((s8)me->x == MAP_ENTITY_SET_OFF_ELSEWHERE)) {
    platform->timer = 0;
    gCurTask->main = CODE(Task_8025190);
    m4aSongNumStart(SE_CRUMBLING_PLATFORM);
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
  } else {
    DisplaySprite(s);
  }
}

/** Task_8025008, 0x08024FD8: a frame of the platform's wait: solid for the player and the partner, and crumbling, with
 *  its sound, once the wait is over, which a linked game tells the other consoles, or at once when another console has
 *  set it off. It goes when far off, and is otherwise drawn. */
void Task_8025008(void) {
  struct PlatformCrumbling *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  struct MapEntity *me = platform->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePlayer);
  Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePartner);

  if (gGameMode > 1 && ((s8)me->x == MAP_ENTITY_SET_OFF_ELSEWHERE)) {
    platform->timer = 0;
    gCurTask->main = CODE(Task_8025190);
    m4aSongNumStart(SE_CRUMBLING_PLATFORM);
  } else if (platform->timer++ > CRUMBLE_DELAY) {
    platform->timer = 0;
    gCurTask->main = CODE(Task_8025190);
    m4aSongNumStart(SE_CRUMBLING_PLATFORM);

    if (gGameMode > 1) {
      struct RoomEventPlatform *roomEvent;
      roomEvent = CreateRoomEvent();
      roomEvent->type = ROOMEVENT_PLATFORM_CHANGE;
      roomEvent->x = platform->base.regionX;
      roomEvent->y = platform->base.regionY;
      roomEvent->id = platform->base.id;
      roomEvent->action = 1;
    }
  }

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
    TaskDestroy(gCurTask);
  } else {
    DisplaySprite(s);
  }
}

/** Task_8025190, 0x08025160: a frame of the platform crumbling: still solid for the player and the partner, drawn as
 *  its 32 tiles, each starting to fall a frame after the one before it, row by row from the top left. When the first
 *  starts, whoever stands on it falls, and the rest of the fall is the next task's. It goes when it's far off to a side
 *  or once its first tile is below the screen. */
void Task_8025190(void) {
  struct PlatformCrumbling *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  struct MapEntity *me = platform->base.me;
  s16 worldX, worldY;
  s16 belowScreen;
  u8 piece, x, y;
  const u16 *oamFrames;
  const u16 *oam;

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  belowScreen = (gStageCamera.y - worldY) + DISPLAY_HEIGHT;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  platform->timer++;

  Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePlayer);
  Coll_Player_PlatformCrumbling(s, worldX, worldY, &gStagePartner);

  if (worldX > gStageCamera.x + (240 + 128) || (worldX < gStageCamera.x - 128)) {
    if ((u16)(s->x + 128) > (u16)(240 + 256)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
      TaskDestroy(gCurTask);
      return;
    }
  }

  oamFrames = gRefSpriteTablesFull->oamData[s->graphics.anim];
  oam = &oamFrames[s->dimensions->oamIndex * 3];

  piece = 0;
  for (y = 0; y < PIECES_HIGH; y++) {
    for (x = 0; x < PIECES_WIDE; piece++, x++) {
      s16 fallen;
      struct OamData *pointer;
      s16 frames = -PIECES_START;
      frames = piece + frames + platform->timer;

      if (frames > 0) {
        if (piece == 0 && frames == 1) {
          if ((gStagePlayer.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePlayer.unk28 == (u32)s) {
            gStagePlayer.moveState = ((gStagePlayer.moveState & (~MOVESTATE_STOOD_ON_OBJ)) | MOVESTATE_IN_AIR);
          }
          if ((s8)gUnknown_03005088 == 2) {
            if ((gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ) && (gStagePartner.unk28 == (u32)s)) {
              gStagePartner.moveState = ((gStagePartner.moveState & (~MOVESTATE_STOOD_ON_OBJ)) | MOVESTATE_IN_AIR);
            }
          }
          gCurTask->main = CODE(Task_8025400);
        }

        fallen = (((((s16)frames * PIECE_GRAVITY) * (s16)frames) << 8) >> 16);

        if (fallen > belowScreen) {
          if (piece == 0) TaskDestroy(gCurTask);
          return;
        }
      } else {
        fallen = 0;
      }

      pointer = OamMalloc((s->oamFlags & 0x7C0) >> 6);
      if (iwram_end == pointer) return;

      pointer->attr0 = ((s16)(fallen + ((y * TILE_WIDTH) + s->y))) & 0xFF;

      if (s->frameFlags & SPRITE_FLIP_X) {
        pointer->attr1 = ((s->x - x * TILE_WIDTH - 8) & 0x1FF) | 0x1000;
      } else {
        pointer->attr1 = (s->x + x * TILE_WIDTH) & 0x1FF;
      }

      pointer->attr2 = (((oam[2] + s->palId) & ~0xFFF) | (((s->frameFlags & SPRITE_FLAG_MASK_PRIORITY) >> 12) << 10)
                        | (u16)(TILE_NUMBER(s->graphics.dest) + piece));
    }
  }
}

/** Task_8025400, 0x080253D0: a frame of the platform's last tiles falling, no longer solid, each further each frame.
 *  It goes, its entity given back to the map, when it's far off to a side or once its first tile is below the
 *  screen. */
void Task_8025400(void) {
  struct PlatformCrumbling *platform = TASK_DATA(gCurTask);
  struct Sprite *s = &platform->s;
  struct MapEntity *me = platform->base.me;

  s16 worldX, worldY;
  s16 belowScreen;
  u8 piece, x, y;
  const u16 *oamFrames;
  const u16 *oam;

  worldX = TO_WORLD_POS(platform->base.meX, platform->base.regionX);
  worldY = TO_WORLD_POS(me->y, platform->base.regionY);

  belowScreen = (gStageCamera.y - worldY) + DISPLAY_HEIGHT;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;
  platform->timer++;

  if (worldX > gStageCamera.x + (240 + 128) || (worldX < gStageCamera.x - 128)) {
    if ((u16)(s->x + 128) > (u16)(240 + 256)) {
      SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
      TaskDestroy(gCurTask);
      return;
    }
  }

  oamFrames = gRefSpriteTablesFull->oamData[s->graphics.anim];
  oam = &oamFrames[s->dimensions->oamIndex * 3];

  piece = 0;
  for (y = 0; y < PIECES_HIGH; y++) {
    for (x = 0; x < PIECES_WIDE; piece++, x++) {
      s16 fallen;
      struct OamData *pointer;
      s16 frames = -PIECES_START;
      frames = piece + frames + platform->timer;

      fallen = (((((s16)frames * PIECE_GRAVITY) * (s16)frames) << 8) >> 16);

      if (fallen > belowScreen) {
        if (piece == 0) {
          TaskDestroy(gCurTask);
          SET_MAP_ENTITY_NOT_INITIALIZED(me, platform->base.meX);
        }
        return;
      }

      pointer = OamMalloc((s->oamFlags & 0x7C0) >> 6);
      if (iwram_end == pointer) {
        return;
      }

      pointer->attr0 = ((s16)(fallen + ((y * TILE_WIDTH) + s->y))) & 0xFF;

      if (s->frameFlags & SPRITE_FLIP_X) {
        pointer->attr1 = ((s->x - x * TILE_WIDTH - 8) & 0x1FF) | 0x1000;
      } else {
        pointer->attr1 = (s->x + x * TILE_WIDTH) & 0x1FF;
      }

      pointer->attr2 = (((oam[2] + s->palId) & ~0xFFF) | ((s->frameFlags & SPRITE_FLAG_MASK_PRIORITY) >> 2)
                        | (u16)(TILE_NUMBER(s->graphics.dest) + piece));
    }
  }
}

/** TaskDestructor_PlatformCrumbling, 0x080255AC: the platform gone, its tiles given back. */
void TaskDestructor_PlatformCrumbling(struct Task *t) {
  struct PlatformCrumbling *platform = TASK_DATA(t);
  VramFree(platform->s.graphics.dest);
}
