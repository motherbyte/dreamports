// The breakable wall: a wall that pushes a character out of its sides until they touch it with their attack
// out, when it breaks with a crumbling sound and its tiles fall away.
#include "animation.h"
#include "core.h"
#include "breakable_wall.h"
#include "sprite.h"
#include "stage_objects.h"
#include "task.h"
#include "time.h"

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

  TIME(0x08027A54, 0x08027AA4, 0x08027AC5u, IW, IW, IW, IW, IW, EW, IW);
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
    } else {
      // (for the console's time: a game of one console, the character's call, the first's on from its own test)
#ifndef MATCHING
      if (gGameMode <= 1) {
        TIME(0x08027AC4, 0x08027ACA, 0x08027B75u, IW);
        if (i == 0) {
          TIME(0x08027B74, 0x08027B88, 0x08027B8Du);
          TIME(0x08027B8C, 0x08027B98, 0x0800AFDDu);
        } else {
          TIME(0x08027B74, 0x08027B98, 0x0800AFDDu);
        }
      }
#endif
      if (Coll_Player_Gate(s, worldX, worldY, &PLAYER_AT(i), 1) & 8) {
        TIME(0x08027B9A, 0x08027BA0, 0x08027BA3u);
        TIME(0x08027BA2, 0x08027BA6, 0x080977E5u);
        m4aSongNumStart(SE_CRUMBLING_PLATFORM);
#ifndef MATCHING
        // the Rush boost breaking it shakes the screen (breakablewalls.js)
        extern void sa_rush_broke(struct StagePlayer *p);
        sa_rush_broke(&PLAYER_AT(i));
#endif
        gCurTask->main = CODE(Task_BreakableWall2);
        wall->timer = 0;
        TIME(0x08027BA8, 0x08027BB6, i == 0 ? 0x08027BD1u : 0x08027BB9u, IW, IW, IW);
        wall->speedX = PLAYER_AT(i).speedAirX >> 1;
#ifndef MATCHING
        if (i == 0) {
          TIME(0x08027BD0, 0x08027BDC, wall->speedX != 0 ? 0x08027C07u : 0x08027BDFu, IW, IW);
        } else {
          TIME(0x08027BB8, 0x08027BBE, 0x08027BD5u, IW);
          TIME(0x08027BD4, 0x08027BDC, wall->speedX != 0 ? 0x08027C07u : 0x08027BDFu, IW);
        }
        if (wall->speedX == 0) {
          bool32 left = worldX < (PLAYER_AT(i).x >> 8);
          if (i == 0) {
            TIME(0x08027BDE, 0x08027BE4, 0x08027BF3u);
            TIME(0x08027BF2, 0x08027BF8, left ? 0x08027BFBu : 0x08027C01u, IW);
          } else {
            TIME(0x08027BDE, 0x08027BEE, left ? 0x08027BFBu : 0x08027BF1u, IW);
            if (!left) TIME(0x08027BF0, 0x08027BF0, 0x08027C01u);
          }
          if (left) {
            TIME(0x08027BFA, 0x08027BFE, 0x08027C05u);
            TIME(0x08027C04, 0x08027C08, i == 0 ? 0x08027C19u : 0x08027C0Bu, IW);
          } else {
            TIME(0x08027C00, 0x08027C08, i == 0 ? 0x08027C19u : 0x08027C0Bu, IW);
          }
        } else {
          TIME(0x08027C06, 0x08027C08, i == 0 ? 0x08027C19u : 0x08027C0Bu);
        }
#endif

        if (wall->speedX == 0) {
          wall->speedX = worldX < (PLAYER_AT(i).x >> 8) ? -256 : 256;
        }

#ifndef MATCHING
        {
          bool32 on = (PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) != 0;
          bool32 onThis = on && PLAYER_AT(i).unk28 == (u32)s;
          if (i == 0) {
            TIME(0x08027C18, 0x08027C20, on ? 0x08027C23u : 0x08027C6Bu, IW);
            if (on) {
              TIME(0x08027C22, 0x08027C24, 0x08027C31u);
              TIME(0x08027C30, 0x08027C34, onThis ? 0x08027C37u : 0x08027C6Bu, IW);
            }
            if (onThis) {
              TIME(0x08027C36, 0x08027C38, 0x08027C49u);
              TIME(0x08027C48, 0x08027C54, 0x08027C63u, IW, IW);
              TIME(0x08027C62, 0x08027C68, 0x08027C6Bu, IW, IW);
            }
          } else {
            TIME(0x08027C0A, 0x08027C14, on ? 0x08027C23u : 0x08027C17u, IW);
            if (!on) TIME(0x08027C16, 0x08027C16, 0x08027C6Bu);
            else {
              TIME(0x08027C22, 0x08027C2C, onThis ? 0x08027C37u : 0x08027C2Fu, IW);
              if (!onThis) TIME(0x08027C2E, 0x08027C2E, 0x08027C6Bu);
            }
            if (onThis) {
              TIME(0x08027C36, 0x08027C46, 0x08027C53u, IW, IW);
              TIME(0x08027C52, 0x08027C60, 0x08027C6Bu, IW, IW);
            }
          }
        }
#endif
        if ((PLAYER_AT(i).moveState & MOVESTATE_STOOD_ON_OBJ) && PLAYER_AT(i).unk28 == (u32)s) {
          PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
          PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        }

        TIME(0x08027C6A, 0x08027C72, (s8)gUnknown_03005088 == 2 ? 0x08027C75u : 0x08027C93u, IW);
        if ((s8)gUnknown_03005088 == 2) {
#ifndef MATCHING
          {
            bool32 on = (gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ) != 0;
            TIME(0x08027C74, 0x08027C80, on ? 0x08027C83u : 0x08027C93u, IW);
            if (on) TIME(0x08027C82, 0x08027C86, gStagePartner.unk28 == (u32)s ? 0x08027C89u : 0x08027C93u, IW);
            if (on && gStagePartner.unk28 == (u32)s) TIME(0x08027C88, 0x08027C90, 0x08027C93u, IW);
          }
#endif
          if ((gStagePartner.moveState & MOVESTATE_STOOD_ON_OBJ) && gStagePartner.unk28 == (u32)s) {
            gStagePartner.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
            gStagePartner.moveState |= MOVESTATE_IN_AIR;
          }
        }

        TIME(0x08027C92, 0x08027C98, gGameMode > 1 ? 0x08027C9Bu : 0x08027CB1u, IW);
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
#ifndef MATCHING
      if (gGameMode <= 1) {
        TIME(0x08027B9A, 0x08027BA0, 0x08027AB5u);
        if (i + 1 < (s8)gUnknown_03005088) TIME(0x08027AB4, 0x08027AC0, 0x08027AC5u, IW);
        else TIME(0x08027AB4, 0x08027AC2, 0x08027CB1u, IW);
      }
#endif
    }
  } while (++i < (s8)gUnknown_03005088);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  TIME(0x08027CB0, 0x08027CD4, worldX > gStageCamera.x + 368 ? 0x08027CF5u : 0x08027CD7u, IW, IW, IW, IW, IW);
#ifndef MATCHING
  if (worldX <= gStageCamera.x + 368) {
    TIME(0x08027CD6, 0x08027CDC, worldX < gStageCamera.x - 128 ? 0x08027CF5u : 0x08027CDFu);
    if (worldX >= gStageCamera.x - 128) {
      TIME(0x08027CDE, 0x08027CEA, worldY > gStageCamera.y + 288 ? 0x08027CF5u : 0x08027CEDu, IW);
      if (worldY <= gStageCamera.y + 288)
        TIME(0x08027CEC, 0x08027CF2, worldY >= gStageCamera.y - 128 ? 0x08027D41u : 0x08027CF5u);
    }
  }
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY)) {
    TIME(0x08027CF4, 0x08027D02, (u16)(s->x + 128) > 496 ? 0x08027D1Bu : 0x08027D05u, IW);
    if ((u16)(s->x + 128) <= 496) {
      TIME(0x08027D04, 0x08027D0C, s->y + 128 < 0 ? 0x08027D1Bu : 0x08027D0Fu, IW);
      if (s->y + 128 >= 0) TIME(0x08027D0E, 0x08027D18, s->y <= 288 ? 0x08027D41u : 0x08027D1Bu, IW);
    }
  }
#endif
  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, wall->base.meX);
    TIME(0x08027D1A, 0x08027D26, 0x08001621u, IW, EW, IW);
    TaskDestroy(gCurTask);
    TIME(0x08027D28, 0x08027D28, 0x08027D47u);
    TIME(0x08027D46, 0x08027D54, BACK);
    return;
  }

  TIME(0x08027D40, 0x08027D44, 0x08004159u);
  DisplaySprite(s);
  TIME(0x08027D46, 0x08027D54, BACK);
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
