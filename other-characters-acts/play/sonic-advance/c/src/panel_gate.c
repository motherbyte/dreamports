// Casino Paradise's panel gates: a one-way door, standing up or lying down. A character coming at it from its open
// side swings it open, with its sound, and it stays open 125 frames; from the other side it is a wall, or a floor.
#include "core.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "panel_gate.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_Player_Gate(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p, u32 hit);
u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void VramFree(void *addr);
void Task_PanelGate_Vertical2(void);
void Task_PanelGate_Horizontal2(void);

/** The gate's task: its entity, its sprite, and the frames it has left open. */
struct PanelGate {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u8 openFrames;
};

// the sprites of the gate standing up and of the gate lying down, each with its variants shut and open, and their
// size in tiles
#define ANIM_PANEL_GATE_SIDEWAYS 496
#define VARIANT_SIDEWAYS_SHUT 0
#define VARIANT_SIDEWAYS_OPEN 1
#define ANIM_PANEL_GATE_UPDOWN 497
#define VARIANT_UPDOWN_SHUT 1
#define VARIANT_UPDOWN_OPEN 0
#define TILES_PANEL_GATE 8
// a sprite drawn the other way round, across and up and down
#define SPRITE_FLAG_X_FLIP 0x400
#define SPRITE_FLAG_Y_FLIP 0x800
// how many frames a gate stays open
#define OPEN_FRAMES 125
// the sound of a gate swinging open
#define SE_PANEL_GATE 185
// a player's state: dead
#define MOVESTATE_DEAD 0x80

/** CreateEntity_PanelGate_Vertical, 0x080810F8: the task of a gate standing up, for its entity, shut, turned the
 *  other way round when its entity's first number isn't 0. */
void CreateEntity_PanelGate_Vertical(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_PanelGate_Vertical), sizeof(struct PanelGate), 0x2000, 0,
                              CODE(TaskDestructor_PanelGate));
  struct PanelGate *gate = TASK_DATA(t);
  struct Sprite *s = &gate->s;

  gate->base.regionX = regionX;
  gate->base.regionY = regionY;
  gate->base.me = me;
  gate->base.meX = me->x;
  gate->base.id = id;

  gate->openFrames = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_PANEL_GATE);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_PANEL_GATE_SIDEWAYS;
  s->variant = VARIANT_SIDEWAYS_SHUT;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  if ((s8)me->d[0] != 0) {
    s->frameFlags = SPRITE_FLAG_X_FLIP;
    s->frameFlags |= SPRITE_PRIORITY(2);
  }

  UpdateSpriteAnimation(s);
}

/** Task_PanelGate_Vertical, 0x08081208: a frame of the gate standing up, shut. It meets each character alive, and
 *  starts its frames open when one swings it. It goes when far off. */
void Task_PanelGate_Vertical(void) {
  struct PanelGate *gate = TASK_DATA(gCurTask);
  struct Sprite *s = &gate->s;
  struct MapEntity *me = gate->base.me;
  s16 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(gate->base.meX, gate->base.regionX);
  worldY = TO_WORLD_POS(me->y, gate->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (PanelGate_Vertical_MeetPlayers(gate, s, worldX, worldY)) {
        gCurTask->main = CODE(Task_PanelGate_Vertical2);
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, gate->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** CreateEntity_PanelGate_Horizontal, 0x08081508: the task of a gate lying down, for its entity, shut, turned
 *  upside down when its entity's first number isn't 0. */
void CreateEntity_PanelGate_Horizontal(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_PanelGate_Horizontal), sizeof(struct PanelGate), 0x2000, 0,
                              CODE(TaskDestructor_PanelGate));
  struct PanelGate *gate = TASK_DATA(t);
  struct Sprite *s = &gate->s;

  gate->base.regionX = regionX;
  gate->base.regionY = regionY;
  gate->base.me = me;
  gate->base.meX = me->x;
  gate->base.id = id;

  gate->openFrames = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_PANEL_GATE);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_PANEL_GATE_UPDOWN;
  s->variant = VARIANT_UPDOWN_SHUT;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  if ((s8)me->d[0] != 0) {
    s->frameFlags = SPRITE_FLAG_Y_FLIP;
    s->frameFlags |= SPRITE_PRIORITY(2);
  }

  UpdateSpriteAnimation(s);
}

/** Task_PanelGate_Horizontal, 0x08081618: a frame of the gate lying down, shut. It meets each character alive, and
 *  starts its frames open when one swings it. It goes when far off. */
void Task_PanelGate_Horizontal(void) {
  struct PanelGate *gate = TASK_DATA(gCurTask);
  struct Sprite *s = &gate->s;
  struct MapEntity *me = gate->base.me;
  s16 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(gate->base.meX, gate->base.regionX);
  worldY = TO_WORLD_POS(me->y, gate->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (PanelGate_Horizontal_MeetPlayers(gate, s, worldX, worldY)) {
        gCurTask->main = CODE(Task_PanelGate_Horizontal2);
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, gate->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  DisplaySprite(s);
}

/** PanelGate_Vertical_MeetPlayers, 0x0808190C: the gate standing up, shut, against each character within 40 pixels
 *  above or below its middle. One on its open side, up to 32 pixels from it, and moving toward it swings it open for
 *  125 frames, with its sound, standing at their full size, and the answer is yes; one there not moving toward it
 *  meets it as a wall. One just past it, on its other side, moving left meets it as a wall and stops. Each character's
 *  height on the map is put back as it was. */
bool32 PanelGate_Vertical_MeetPlayers(struct PanelGate *gate, struct Sprite *s, s32 worldX, s32 worldY) {
  s32 i;
  bool32 result = FALSE;
  s32 playerY;

  i = 0;
  do {
    playerY = PLAYER_AT(i).y;

    if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
      if ((worldX <= (PLAYER_AT(i).x >> 8)) && (worldX + 32 >= (PLAYER_AT(i).x >> 8))
          && (worldY - 40 <= (PLAYER_AT(i).y >> 8)) && (worldY + 40 >= (PLAYER_AT(i).y >> 8))) {
        if ((worldX <= (PLAYER_AT(i).x >> 8)) && (worldX + 32 >= (PLAYER_AT(i).x >> 8))) {
          if (PLAYER_AT(i).speedAirX < 0) {
            gate->openFrames = OPEN_FRAMES;
            s->variant = VARIANT_SIDEWAYS_OPEN;

            STAND_UP(&PLAYER_AT(i));

            m4aSongNumStart(SE_PANEL_GATE);

            result = TRUE;
          } else {
            Coll_Player_Gate(s, worldX, worldY, &PLAYER_AT(i), 0);
          }
        } else {
          if (PLAYER_AT(i).speedAirX < 0) {
            Coll_Player_Gate(s, worldX, worldY, &PLAYER_AT(i), 0);
            PLAYER_AT(i).speedGroundX = 0;
            PLAYER_AT(i).speedAirX = 0;
          }
        }
      }
    } else {
      if ((worldX - 32 <= (PLAYER_AT(i).x >> 8)) && (worldX + 16 >= (PLAYER_AT(i).x >> 8))
          && (worldY - 40 <= (PLAYER_AT(i).y >> 8)) && (worldY + 40 >= (PLAYER_AT(i).y >> 8))) {
        if ((worldX - 32 <= (PLAYER_AT(i).x >> 8)) && (worldX >= (PLAYER_AT(i).x >> 8))) {
          if (PLAYER_AT(i).speedAirX > 0) {
            gate->openFrames = OPEN_FRAMES;
            s->variant = VARIANT_SIDEWAYS_OPEN;

            STAND_UP(&PLAYER_AT(i));

            m4aSongNumStart(SE_PANEL_GATE);

            result = TRUE;
          } else {
            Coll_Player_Gate(s, worldX, worldY, &PLAYER_AT(i), 0);
          }
        } else {
          if (PLAYER_AT(i).speedAirX < 0) {
            Coll_Player_Gate(s, worldX, worldY, &PLAYER_AT(i), 0);
            PLAYER_AT(i).speedGroundX = 0;
            PLAYER_AT(i).speedAirX = 0;
          }
        }
      }
    }

    PLAYER_AT(i).y = playerY;
  } while (++i < (s8)gUnknown_03005088);

  return result;
}

/** PanelGate_Horizontal_MeetPlayers, 0x08081C58: the gate lying down, shut, against each character. One over its 32
 *  pixels across and up to 28 pixels from it on its open side, moving toward it, swings it open for 125 frames, with
 *  its sound, standing at their full size, and the answer is yes. Any other meets it as a floor. */
bool32 PanelGate_Horizontal_MeetPlayers(struct PanelGate *gate, struct Sprite *s, s32 worldX, s32 worldY) {
  s32 i;
  bool32 result = FALSE;
  s32 playerY;

  i = 0;
  do {
    playerY = PLAYER_AT(i).y;

    if (s->frameFlags & SPRITE_FLAG_Y_FLIP) {
      if ((worldX <= (PLAYER_AT(i).x >> 8)) && (worldX + 32 >= (PLAYER_AT(i).x >> 8))
          && (worldY <= (PLAYER_AT(i).y >> 8)) && (worldY + 28 >= (PLAYER_AT(i).y >> 8))) {
        if (PLAYER_AT(i).speedAirY < 0) {
          gate->openFrames = OPEN_FRAMES;
          s->variant = VARIANT_UPDOWN_OPEN;

          STAND_UP(&PLAYER_AT(i));

          m4aSongNumStart(SE_PANEL_GATE);

          result = TRUE;
        } else {
          sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));
        }
      } else {
        sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));
      }
    } else {
      if ((worldX <= (PLAYER_AT(i).x >> 8)) && (worldX + 32 >= (PLAYER_AT(i).x >> 8))
          && (worldY - 28 <= (PLAYER_AT(i).y >> 8)) && (worldY >= (PLAYER_AT(i).y >> 8))) {
        if (PLAYER_AT(i).speedAirY > 0) {
          gate->openFrames = OPEN_FRAMES;
          s->variant = VARIANT_UPDOWN_OPEN;

          STAND_UP(&PLAYER_AT(i));

          m4aSongNumStart(SE_PANEL_GATE);

          result = TRUE;
        } else {
          sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));
        }
      } else {
        sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  return result;
}

/** TaskDestructor_PanelGate, 0x08081EA0: frees the gate's tiles. */
void TaskDestructor_PanelGate(struct Task *t) {
  struct PanelGate *gate = TASK_DATA(t);
  VramFree(gate->s.graphics.dest);
}

/** Task_PanelGate_Vertical2, 0x08081300: a frame of the gate standing up, open: a wall only to a character who comes
 *  back through it. It shuts once its frames are over, and goes when far off. */
void Task_PanelGate_Vertical2(void) {
  struct PanelGate *gate = TASK_DATA(gCurTask);
  struct Sprite *s = &gate->s;
  struct MapEntity *me = gate->base.me;
  s16 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(gate->base.meX, gate->base.regionX);
  worldY = TO_WORLD_POS(me->y, gate->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, gate->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (s->frameFlags & SPRITE_FLAG_X_FLIP) {
        u32 res = Coll_Player_Entity_Intersection(s, worldX - 6, worldY, &PLAYER_AT(i));
        if (res) {
          if (PLAYER_AT(i).speedAirX > 0) {
            Coll_Player_Gate(s, worldX, worldY, &PLAYER_AT(i), 0);
          }
        }
      } else {
        u32 res = Coll_Player_Entity_Intersection(s, worldX + 6, worldY, &PLAYER_AT(i));
        if (res) {
          if (PLAYER_AT(i).speedAirX < 0) {
            Coll_Player_Gate(s, worldX, worldY, &PLAYER_AT(i), 0);
          }
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (--gate->openFrames == 0) {
    s->variant = VARIANT_SIDEWAYS_SHUT;
    gCurTask->main = CODE(Task_PanelGate_Vertical);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_PanelGate_Horizontal2, 0x08081710: a frame of the gate lying down, open: a floor only to a character who
 *  comes back through it. It shuts once its frames are over, and goes when far off. */
void Task_PanelGate_Horizontal2(void) {
  struct PanelGate *gate = TASK_DATA(gCurTask);
  struct Sprite *s = &gate->s;
  struct MapEntity *me = gate->base.me;
  s16 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(gate->base.meX, gate->base.regionX);
  worldY = TO_WORLD_POS(me->y, gate->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, gate->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD)) {
      if (s->frameFlags & SPRITE_FLAG_Y_FLIP) {
        u32 res = Coll_Player_Entity_Intersection(s, worldX, worldY + 5, &PLAYER_AT(i));
        if (res) {
          if (PLAYER_AT(i).speedAirY > 0) {
            sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));
          }
        }
      } else {
        u32 res = Coll_Player_Entity_Intersection(s, worldX, worldY - 5, &PLAYER_AT(i));
        if (res) {
          if (PLAYER_AT(i).speedAirY < 0) {
            sub_80096B0(s, worldX, worldY, &PLAYER_AT(i));
          }
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (--gate->openFrames == 0) {
    s->variant = VARIANT_UPDOWN_SHUT;
    gCurTask->main = CODE(Task_PanelGate_Horizontal);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}
