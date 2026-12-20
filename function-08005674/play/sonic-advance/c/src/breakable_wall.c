// The breakable wall: a wall that pushes a character out of its sides until they touch it with their attack
// out, when it breaks with a crumbling sound and its tiles fall away.
#include "animation.h"
#include "core.h"
#include "breakable_wall.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"

// its tiles, in 8 by 8 blocks
#define TILES_BREAKABLE_WALL 32
// a sprite turned to face left
#define SPRITE_X_FLIP 0x400
// the sound it breaks with
#define SE_CRUMBLING_PLATFORM 173
// a player in the air, and stood on something
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8
// a wall another console in the game has broken
#define MAP_ENTITY_SET_OFF_ELSEWHERE -3
// what this console tells the others when it breaks one
#define ROOMEVENT_PLATFORM_CHANGE 1
// a tile's number in the sprites' video memory
#define TILE_NUMBER(vram) (((u32)(vram) - OBJ_VRAM0) / 32)

void VramFree(void *addr);
u32 Coll_Player_Gate(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p, u32 hit);
void *CreateRoomEvent(void);
struct OamData *OamMalloc(u8 order);
extern struct OamData *iwram_end;

/** What a console tells the others of a wall it broke: which region its entity is in, which entity, and what
 *  it does. */
struct RoomEventPlatform {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 x;
  /* 0x02 */ u8 y;
  /* 0x03 */ u8 id;
  /* 0x04 */ u8 action;
};

/** The wall's task: its entity and its sprite, the frames since it broke, and how far across its falling tiles
 *  drift. The original asks for 68 bytes for it. */
struct BreakableWall {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s16 timer;
  /* 0x3E */ s16 speedX;
};
#define BREAKABLE_WALL_SIZE 68

// each level's breakable wall sprite
extern const u16 gUnknown_080B854C[];

/** CreateEntity_BreakableWall, 0x08027940: the wall's task for its entity, and its sprite, the zone's own, turned
 *  to face left when the entity's first number isn't 0. Its place is set from the entity's `x` already taken, as
 *  the original does, and set again each frame. */
void CreateEntity_BreakableWall(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_BreakableWall), BREAKABLE_WALL_SIZE, 0x2000, 0,
                              CODE(TaskDestructor_BreakableWall));
  struct BreakableWall *wall = TASK_DATA(t);
  struct Sprite *s = &wall->s;

  wall->base.regionX = regionX;
  wall->base.regionY = regionY;
  wall->base.me = me;
  wall->base.meX = me->x;
  wall->base.id = id;
  SET_MAP_ENTITY_INITIALIZED(me);

  wall->timer = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);
  s->graphics.dest = VramMalloc(TILES_BREAKABLE_WALL);

  s->graphics.anim = gUnknown_080B854C[gCurrentLevel];
  s->variant = 0;
  s->oamFlags = SPRITE_OAM_ORDER(15);
  s->graphics.size = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->frameFlags = SPRITE_PRIORITY(2);

  if ((s8)me->d[0] != 0) {
    s->frameFlags |= SPRITE_X_FLIP;
  }

  UpdateSpriteAnimation(s);
}

/** Task_BreakableWall, 0x08027A54: the wall standing. Each character alive who touches it with their attack
 *  breaks it: with its sound, its tiles falling, whoever stood on it dropped, and the other console told in a
 *  multiplayer game. A wall another console broke breaks here too, for every character in turn. Otherwise it's
 *  solid to every character, and goes when it's far off the screen; its place is only set then. */
void Task_BreakableWall(void) {
  s32 i;
  s16 worldX, worldY;
  struct MapEntity *me;
  struct BreakableWall *wall;
  struct Sprite *s;

  wall = TASK_DATA(gCurTask);
  s = &wall->s;
  me = wall->base.me;

  worldX = TO_WORLD_POS(wall->base.meX, wall->base.regionX);
  worldY = TO_WORLD_POS(me->y, wall->base.regionY);

  i = 0;
  do {
    if (gGameMode > 1 && (s8)me->x == MAP_ENTITY_SET_OFF_ELSEWHERE) {
      if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && PLAYER_AT(i).unk28 == (u32)s) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
      }

      wall->timer = 0;
      wall->speedX = 0;
      gCurTask->main = CODE(Task_BreakableWall2);
      m4aSongNumStart(SE_CRUMBLING_PLATFORM);
    } else if (Coll_Player_Gate(s, worldX, worldY, &PLAYER_AT(i), 1) & 8) {
      m4aSongNumStart(SE_CRUMBLING_PLATFORM);
      gCurTask->main = CODE(Task_BreakableWall2);
      wall->timer = 0;
      wall->speedX = PLAYER_AT(i).speedAirX >> 1;

      if (wall->speedX == 0) {
        wall->speedX = worldX < (PLAYER_AT(i).x >> 8) ? -256 : 256;
      }

      if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && PLAYER_AT(i).unk28 == (u32)s) {
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
      }

      if ((s8)gUnknown_03005088 == 2) {
        if ((gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePartner.unk28 == (u32)s) {
          gStagePartner.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          gStagePartner.moveState |= MOVESTATE_IN_AIR;
        }
      }

      if (gGameMode > 1) {
        struct RoomEventPlatform *roomEvent = CreateRoomEvent();
        roomEvent->type = ROOMEVENT_PLATFORM_CHANGE;
        roomEvent->x = wall->base.regionX;
        roomEvent->y = wall->base.regionY;
        roomEvent->id = wall->base.id;
        roomEvent->action = 1;
      }

      break;
    }
  } while (++i < (s8)gUnknown_03005088);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, wall->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** Task_BreakableWall2, 0x08027D58: the wall's tiles falling. Each tile, 4 across and 8 down, holds until
 *  its turn to fall after the wall broke, starting from its side and from the bottom, then drops away drifting
 *  across at the speed the wall broke with. The wall goes when its last tile has fallen below the screen, or
 *  when it's far to a side. */
void Task_BreakableWall2(void) {
  struct BreakableWall *wall = TASK_DATA(gCurTask);
  struct Sprite *s = &wall->s;
  struct MapEntity *me = wall->base.me;
  s16 worldX, worldY;
  s16 belowScreen;
  const u16 *oamFrames;
  const u16 *oam;
  u8 row, col;

  worldX = TO_WORLD_POS(wall->base.meX, wall->base.regionX);
  worldY = TO_WORLD_POS(me->y, wall->base.regionY);

  belowScreen = (gStageCamera.y - worldY) + 160;
  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  wall->timer++;

  if ((worldX > gStageCamera.x + 368 || worldX < gStageCamera.x - 128) && (u16)(s->x + 128) > 496) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, wall->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  oamFrames = gRefSpriteTablesFull->oamData[s->graphics.anim];
  oam = &oamFrames[s->dimensions->oamIndex * 3];

  for (row = 0; row < 8; row++) {
    for (col = 0; col < 4; col++) {
      u8 column = (s->frameFlags & SPRITE_X_FLIP) ? 3 - col : col;
      u8 delay = wall->speedX >= 0 ? col : 3 - col;
      u8 tile = row * 4 + column;
      s16 t = wall->timer - delay * 10 - (7 - row) * 2;
      s16 dx = 0, dy = 0;
      struct OamData *pointer;

      if (t > 0) {
        dy = ((42 * t - 512) * t) << 8 >> 16;
        dx = (wall->speedX * t) << 8 >> 16;

        if (dy > belowScreen) {
          if (wall->speedX >= 0) {
            if (s->frameFlags & SPRITE_X_FLIP) {
              if (tile == 3) {
                SET_MAP_ENTITY_NOT_INITIALIZED(me, wall->base.meX);
                TaskDestroy(gCurTask);
                return;
              }
            } else if (tile == 0) {
              SET_MAP_ENTITY_NOT_INITIALIZED(me, wall->base.meX);
              TaskDestroy(gCurTask);
              return;
            }
          } else {
            if (s->frameFlags & SPRITE_X_FLIP) {
              if (tile == 0) {
                SET_MAP_ENTITY_NOT_INITIALIZED(me, wall->base.meX);
                TaskDestroy(gCurTask);
                return;
              }
            } else if (tile == 3) {
              SET_MAP_ENTITY_NOT_INITIALIZED(me, wall->base.meX);
              TaskDestroy(gCurTask);
              return;
            }
          }

          continue;
        }
      }

      pointer = OamMalloc((s->oamFlags & 0x7C0) >> 6);
      if (iwram_end == pointer) return;

      pointer->attr0 = (dy + ((row * 8) + s->y)) & 0xFF;

      if (s->frameFlags & SPRITE_X_FLIP) {
        pointer->attr1 = ((s->x - column * 8 + dx - 8) & 0x1FF) | 0x1000;
      } else {
        pointer->attr1 = (s->x + column * 8 + dx) & 0x1FF;
      }

      pointer->attr2 = (((oam[2] + s->palId) & 0xFFFFF000) | ((s->frameFlags & 0x3000) >> 2)
                        | (TILE_NUMBER(s->graphics.dest) + tile));
    }
  }
}

/** TaskDestructor_BreakableWall, 0x08027FF0: the wall gone, its tiles given back. */
void TaskDestructor_BreakableWall(struct Task *t) {
  struct BreakableWall *wall = TASK_DATA(t);
  VramFree(wall->s.graphics.dest);
}
