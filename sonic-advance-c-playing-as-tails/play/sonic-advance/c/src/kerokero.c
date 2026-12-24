// The KeroKero: a frog that sits on its stretch of ground turned toward the player, and jumps at them when they come
// near on the side it faces. Every so often it holds its second pose for a second, and sooner the more it has jumped.
#include "core.h"
#include "stage_objects.h"
#include "task.h"

int Div(int num, int denom);
u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);
void TaskDestructor_EntityShared(struct Task *t);
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation,
                     s32 (*func)(s32 pos, s32 other, u32 layer, u8 *outRotation));
void *memcpy(void *, const void *, unsigned int);

/** The frames each jump brings its pose closer by, in turn. */
extern const u8 gUnknown_086C8C10[8];

// its sprite and the tiles it takes
#define ANIM_KEROKERO 406
#define TILES_KEROKERO 20
// the sprite drawn the other way round, as it is turned right
#define SPRITE_FLIP_X 0x400
// the frames it sits between two poses, and how long it holds one
#define KEROKERO_POSE_EVERY 250
#define KEROKERO_POSE_FRAMES 60
// how near the player has to be for a jump, in pixels, and how near an end of its stretch it can jump, in tiles
#define KEROKERO_SEES 80
#define KEROKERO_EDGE 8
// its speed up as it jumps, and how much it falls faster each frame, in 256ths of a pixel a frame, and how far it goes
// across each frame of a jump, in 256ths of a pixel
#define KEROKERO_JUMP_SPEED (-0x500)
#define KEROKERO_GRAVITY 0x40
#define KEROKERO_JUMP_STEP 0x100
// the frames it sits still after it lands
#define KEROKERO_LANDED 5

/** The KeroKero's task: its entity and sprite, how far across it has jumped from its place, in 256ths of a pixel, a
 *  speed set and never read, how far the ground has moved it up or down, its speed up or down in a jump, the frames
 *  of its pose or its rest, which wait the next jump takes, its frames toward a pose, and its ground's layer. */
struct KeroKero {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s32 jumped;
  /* 0x40 */ s16 speed;
  /* 0x42 */ s16 groundY;
  /* 0x44 */ s16 speedY;
  /* 0x46 */ u8 frames;
  /* 0x47 */ u8 nextWait;
  /* 0x48 */ s16 toPose;
  /* 0x4A */ s16 layer;
};

void CreateEntity_KeroKero(struct MapEntity *me, u16 regionX, u16 regionY, u8 id);
void Task_KeroKero(void);
void Task_KeroKeroPose(void);
void Task_KeroKeroJump(void);

/** Turns the sprite toward the player. */
#define FACE_PLAYER(s, worldX)                    \
  {                                               \
    if ((gStagePlayer.x >> 8) > (worldX)) {       \
      (s)->frameFlags |= SPRITE_FLIP_X;           \
    } else {                                      \
      (s)->frameFlags &= ~SPRITE_FLIP_X;          \
    }                                             \
  }

/** CreateEntity_KeroKero, 0x0806CA34: the KeroKero's task for its entity and its sprite where it is in the stage. */
void CreateEntity_KeroKero(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_KeroKero), sizeof(struct KeroKero), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  struct KeroKero *kerokero = TASK_DATA(t);
  struct Sprite *s = &kerokero->s;

  kerokero->base.regionX = regionX;
  kerokero->base.regionY = regionY;
  kerokero->base.me = me;
  kerokero->base.meX = me->x;
  kerokero->base.id = id;

  kerokero->speed = -KEROKERO_JUMP_STEP;
  kerokero->jumped = 0;
  kerokero->groundY = 0;
  kerokero->speedY = 0;
  kerokero->frames = 0;
  kerokero->nextWait = 0;
  kerokero->toPose = 0;
  kerokero->layer = me->d[3];

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_KEROKERO);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_KEROKERO;
  s->variant = 0;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = -1;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
}

/** Task_KeroKero, 0x0806CB70: the KeroKero sitting, kept on the ground and turned toward the player, until it is time
 *  for its pose, or the player comes near enough on the side it faces for a jump, while its stretch lets it. Off the
 *  screen it goes, and so it does when the player beats it. */
void Task_KeroKero(void) {
  u8 waits[8];
  struct KeroKero *kerokero;
  struct Sprite *s;
  struct MapEntity *me;
  s16 worldX, worldY;
  s32 fromX, fromY;
  u8 rotation;

  memcpy(waits, gUnknown_086C8C10, sizeof(waits));
  kerokero = TASK_DATA(gCurTask);
  s = &kerokero->s;
  me = kerokero->base.me;

  worldX = TO_WORLD_POS(kerokero->base.meX, kerokero->base.regionX);
  worldY = TO_WORLD_POS(me->y, kerokero->base.regionY);

  fromX = worldX;
  fromY = worldY;

  worldX = worldX + (kerokero->jumped >> 8);
  worldY = worldY + kerokero->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, kerokero->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  kerokero->toPose++;

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (kerokero->layer != 0) {
    kerokero->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));
  } else {
    kerokero->groundY += EntitySensorCast(worldY, worldX, 0, 8, &rotation, CODE(GetTileHeightAndRotation));
  }

  FACE_PLAYER(s, worldX);

  if (kerokero->toPose > KEROKERO_POSE_EVERY) {
    kerokero->frames = 0;
    kerokero->toPose -= KEROKERO_POSE_EVERY;
    s->variant = 1;
    gCurTask->main = CODE(Task_KeroKeroPose);
  } else if (kerokero->frames != 0) {
    kerokero->frames--;
  } else {
    if (s->frameFlags & SPRITE_FLIP_X) {
      if (((kerokero->jumped >> 8) <= ((s8)me->d[0] + me->d[2] - KEROKERO_EDGE) * 8)
          && ((gStagePlayer.x >> 8) >= worldX) && (worldX + KEROKERO_SEES >= (gStagePlayer.x >> 8))) {
        kerokero->speedY = KEROKERO_JUMP_SPEED;
        s->variant = 0;
        gCurTask->main = CODE(Task_KeroKeroJump);

        kerokero->toPose += waits[kerokero->nextWait++];
        kerokero->nextWait &= 0x7;
      }
    } else if (((kerokero->jumped >> 8) >= ((s8)me->d[0] + KEROKERO_EDGE) * 8) && ((gStagePlayer.x >> 8) <= worldX)
               && (worldX - KEROKERO_SEES <= (gStagePlayer.x >> 8))) {
      {
        kerokero->speedY = KEROKERO_JUMP_SPEED;
        s->variant = 0;
        gCurTask->main = CODE(Task_KeroKeroJump);
        kerokero->toPose += waits[kerokero->nextWait++];
        kerokero->nextWait &= 0x7;
      }
    }
  }

  DisplaySprite(s);
}

/** Task_KeroKeroPose, 0x0806CE2C: the KeroKero holding its second pose for a second, kept on the ground, then sitting
 *  again. Off the screen it goes, and so it does when the player beats it. */
void Task_KeroKeroPose(void) {
  struct KeroKero *kerokero = TASK_DATA(gCurTask);
  struct Sprite *s = &kerokero->s;
  struct MapEntity *me = kerokero->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;
  u8 rotation;

  worldX = TO_WORLD_POS(kerokero->base.meX, kerokero->base.regionX);
  worldY = TO_WORLD_POS(me->y, kerokero->base.regionY);

  fromX = worldX;
  fromY = worldY;

  worldX = worldX + (kerokero->jumped >> 8);
  worldY = worldY + kerokero->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, kerokero->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (kerokero->layer != 0) {
    kerokero->groundY += EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));
  } else {
    kerokero->groundY += EntitySensorCast(worldY, worldX, 0, 8, &rotation, CODE(GetTileHeightAndRotation));
  }

  if (++kerokero->frames > KEROKERO_POSE_FRAMES) {
    kerokero->frames = 0;
    s->variant = 0;
    gCurTask->main = CODE(Task_KeroKero);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_KeroKeroJump, 0x0806CFC0: the KeroKero in a jump, a pixel a frame the way it faces, until it comes down on
 *  the ground, where it lands, rests a few frames and turns toward the player. Off the screen it goes, and so it does
 *  when the player beats it. */
void Task_KeroKeroJump(void) {
  struct KeroKero *kerokero = TASK_DATA(gCurTask);
  struct Sprite *s = &kerokero->s;
  struct MapEntity *me = kerokero->base.me;
  s16 worldX, worldY;
  s32 fromX, fromY;
  u8 rotation;
  s32 ground;

  worldX = TO_WORLD_POS(kerokero->base.meX, kerokero->base.regionX);
  worldY = TO_WORLD_POS(me->y, kerokero->base.regionY);

  fromX = worldX;
  fromY = worldY;

  kerokero->speedY += KEROKERO_GRAVITY;
  kerokero->groundY += Div(kerokero->speedY, 0x100);

  if (s->frameFlags & SPRITE_FLIP_X) {
    kerokero->jumped += KEROKERO_JUMP_STEP;
  } else {
    kerokero->jumped -= KEROKERO_JUMP_STEP;
  }

  worldX = worldX + (kerokero->jumped >> 8);
  worldY = worldY + kerokero->groundY;

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(fromX, fromY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, kerokero->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, worldX, worldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if (kerokero->layer != 0) {
    ground = EntitySensorCast(worldY, worldX, 1, 8, &rotation, CODE(GetTileHeightAndRotation));
  } else {
    ground = EntitySensorCast(worldY, worldX, 0, 8, &rotation, CODE(GetTileHeightAndRotation));
  }

  if (ground <= 0) {
    kerokero->frames = KEROKERO_LANDED;
    kerokero->groundY += ground;

    s->variant = 1;
    UpdateSpriteAnimation(s);
    s->variant = 0;
    gCurTask->main = CODE(Task_KeroKero);

    FACE_PLAYER(s, worldX);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}
