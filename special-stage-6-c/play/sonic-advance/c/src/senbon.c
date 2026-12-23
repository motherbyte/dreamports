// The Senbon: a spiked ball that floats in its place and puts its spikes out, which Secret Base has only when the
// game is set to Normal.
#include "core.h"
#include "save.h"
#include "stage_objects.h"
#include "task.h"

void TaskDestructor_EntityShared(struct Task *t);

// its sprite and the tiles it takes
#define ANIM_SENBON 411
#define TILES_SENBON 16
// the zone that has it only on Normal
#define ZONE_SECRET_BASE 1
#define DIFFICULTY_NORMAL 0

/** The Senbon's task: its entity and sprite, how far it is from its place, down and across, counts of its frames, and
 *  how fast it goes, in 256ths of a pixel. */
struct Senbon {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ s16 unk3C;
  /* 0x3E */ s16 unk3E;
  /* 0x40 */ s32 qUnk40;
  /* 0x44 */ s16 unk44;
  /* 0x46 */ s16 unk46;
  /* 0x48 */ s16 qUnk48;
};

void Task_SenbonInit(void);
void Task_8070CB4(void);
u32 Coll_DamagePlayer(struct StagePlayer *p);

extern struct PlayerSpriteInfo gUnknown_03005BE0;   // the player's body sprite

// how long its spikes stay out, and how long before they can come out again, in frames
#define SENBON_SPIKES_FRAMES 60
#define SENBON_REST_FRAMES 120
// how fast it floats, in 256ths of a pixel, how far ahead it sees the player, and its sprite mirrored across
#define SENBON_SPEED 0xA0
#define SENBON_SIGHT 80
#define SENBON_X_FLIP 0x400

u32 Coll_Player_Enemy_Attack(struct Sprite *s, s16 x, s16 y);

// a box's sides from where its sprite is
#define BOX_LEFT(x, box) ((x) + (box).left)
#define BOX_RIGHT(x, box) (BOX_LEFT(x, box) + ((box).right - (box).left))
#define BOX_TOP(y, box) ((y) + (box).top)
#define BOX_BOTTOM(y, box) (BOX_TOP(y, box) + ((box).bottom - (box).top))
// whether two boxes touch: across, then down, each with either one first
#define BOXES_TOUCH(x0, y0, b0, x1, y1, b1)                                                          \
  (((BOX_LEFT(x0, b0) <= BOX_LEFT(x1, b1) && BOX_RIGHT(x0, b0) >= BOX_LEFT(x1, b1))                  \
    || (BOX_LEFT(x0, b0) >= BOX_LEFT(x1, b1) && BOX_RIGHT(x1, b1) >= BOX_LEFT(x0, b0)))              \
   && ((BOX_TOP(y0, b0) <= BOX_TOP(y1, b1) && BOX_BOTTOM(y0, b0) >= BOX_TOP(y1, b1))                 \
       || (BOX_TOP(y0, b0) >= BOX_TOP(y1, b1) && BOX_BOTTOM(y1, b1) >= BOX_TOP(y0, b0))))

/** CreateEntity_Senbon, 0x080706A8: the Senbon's task for its entity, and its sprite where it is in the stage. In
 *  Secret Base it's made only when the game is set to Normal. */
void CreateEntity_Senbon(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t;
  struct Senbon *senbon;
  struct Sprite *s;

  if (((gCurrentLevel >> 1) == ZONE_SECRET_BASE) && (gLoadedSaveGame.difficultyLevel != DIFFICULTY_NORMAL)) {
    return;
  }

  t = TaskCreate(CODE(Task_SenbonInit), sizeof(struct Senbon), 0x2000, 0, CODE(TaskDestructor_EntityShared));
  senbon = TASK_DATA(t);
  s = &senbon->s;

  senbon->base.regionX = regionX;
  senbon->base.regionY = regionY;
  senbon->base.me = me;
  senbon->base.meX = me->x;
  senbon->base.id = id;

  senbon->qUnk48 = -0xA0;
  senbon->qUnk40 = 0;
  senbon->unk3C = 0;
  senbon->unk44 = 0;
  senbon->unk46 = 0;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SENBON);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SENBON;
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

/** Task_8070CB4, 0x080709BC: the Senbon with its spikes out, which hurt the player they touch, for 60 frames; then it
 *  rests for 120 and goes back to floating. It goes once its place and its sprite are both off the screen. */
void Task_8070CB4(void) {
  struct MapEntity *me;
  struct Sprite *s;
  s16 screenX, screenY;
  s32 worldX, worldY;
  s32 worldX32, worldY32;

  struct Senbon *senbon = TASK_DATA(gCurTask);

  s = &senbon->s;
  me = senbon->base.me;
  worldX32 = TO_WORLD_POS(senbon->base.meX, senbon->base.regionX);
  worldY32 = TO_WORLD_POS(me->y, senbon->base.regionY);
  worldX = (s16)worldX32;
  worldY = (s16)worldY32;
  screenX = worldX + (senbon->qUnk40 >> 8);
  screenY = worldY + (senbon->unk3C & 0xFFFF);
  s->x = screenX - gStageCamera.x;
  s->y = screenY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, senbon->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (s->hitboxes[0].index != -1) {
    if (BOXES_TOUCH(screenX, screenY, s->hitboxes[0], gStagePlayer.x >> 8, gStagePlayer.y >> 8,
                    gUnknown_03005BE0.s.hitboxes[0])) {
      Coll_DamagePlayer(&gStagePlayer);
    }
  }

  if (++senbon->unk44 >= SENBON_SPIKES_FRAMES) {
    senbon->unk46 = SENBON_REST_FRAMES;
    s->variant = 0;
    gCurTask->main = CODE(Task_SenbonInit);
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}

/** Task_SenbonInit, 0x080707D4: the Senbon floating across and back between the two ends its entity gives, in tiles,
 *  beaten by a character's attack. Once rested, it puts its spikes out when the player is within 80 pixels ahead of
 *  it. It goes once its place and its sprite are both off the screen. */
void Task_SenbonInit(void) {
  struct Senbon *senbon = TASK_DATA(gCurTask);
  struct Sprite *s = &senbon->s;
  struct MapEntity *me = senbon->base.me;
  s32 worldX, worldY;
  s32 worldX32, worldY32;
  s16 offsetWorldX, offsetWorldY;

  worldX32 = TO_WORLD_POS(senbon->base.meX, senbon->base.regionX);
  worldY32 = TO_WORLD_POS(me->y, senbon->base.regionY);
  worldX = (s16)worldX32;
  worldY = (s16)worldY32;

  senbon->qUnk40 += senbon->qUnk48;
  offsetWorldX = worldX + (senbon->qUnk40 >> 8);
  offsetWorldY = worldY + (senbon->unk3C & 0xFFFF);

  s->x = offsetWorldX - gStageCamera.x;
  s->y = offsetWorldY - gStageCamera.y;

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY) && IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, senbon->base.meX);
    TaskDestroy(gCurTask);
    return;
  }

  if (Coll_Player_Enemy_Attack(s, offsetWorldX, offsetWorldY)) {
    TaskDestroy(gCurTask);
    return;
  }

  if ((senbon->qUnk40 >> 8) <= (((s8)me->d[0] + 1) * 8)) {
    senbon->qUnk48 = SENBON_SPEED;
    s->frameFlags |= SENBON_X_FLIP;
  } else if ((senbon->qUnk40 >> 8) >= (((s8)me->d[0] + me->d[2] - 1) * 8)) {
    senbon->qUnk48 = -SENBON_SPEED;
    s->frameFlags &= ~SENBON_X_FLIP;
  } else if (senbon->unk46 != 0) {
    senbon->unk46--;
  } else {
    if (s->frameFlags & SENBON_X_FLIP) {
      if (((gStagePlayer.x >> 8) >= offsetWorldX) && ((offsetWorldX + SENBON_SIGHT) >= (gStagePlayer.x >> 8))) {
        senbon->unk44 = 0;

        s->variant = 1;
        gCurTask->main = CODE(Task_8070CB4);
      }
    } else {
      if (((gStagePlayer.x >> 8) <= offsetWorldX) && ((offsetWorldX - SENBON_SIGHT) <= (gStagePlayer.x >> 8))) {
        senbon->unk44 = 0;

        s->variant = 1;
        gCurTask->main = CODE(Task_8070CB4);
      }
    }
  }

  UpdateSpriteAnimation(s);
  DisplaySprite(s);
}
