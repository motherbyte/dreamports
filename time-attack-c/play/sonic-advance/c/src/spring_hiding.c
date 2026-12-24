// The hidden springs: invisible until a player or Amy's hammer touches them, then launching them straight up and
// showing a bounce before hiding again.
// Sources: SAT-R/sa1 at fdd8956, src/game/interactables/spring_hiding.c.
#include "core.h"
#include "malloc.h"
#include "sprite.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"
#include "spring_hiding.h"

u32 Coll_Player_Entity_Intersection(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_AmyHammer_Spring(struct Sprite *s, s16 worldX, s16 worldY, struct StagePlayer *p);
void PlayerLand(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);
void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);

extern u8 gUnknown_03005088;
extern struct PlayerSpriteInfo gUnknown_03005BE0;
extern struct PlayerSpriteInfo gUnknown_03005C30;

#define gNumSingleplayerCharacters ((s8)gUnknown_03005088)

#ifdef MATCHING
#define BODY_SPRITE_AT(i) ((i) != 0 ? gUnknown_03005C30 : gUnknown_03005BE0)
#else
#define BODY_SPRITE_AT(i) (*((i) != 0 ? &gUnknown_03005C30 : &gUnknown_03005BE0))
#endif

// the spring's sprite, tiles, and variants
#define ANIM_SPRING 455
#define TILES_SPRING 16
#define VARIANT_UP 0
#define VARIANT_UP_LAUNCH 1
#define HITBOX_INACTIVE -1
#define SE_SPRING 170

// player flags and states
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IA_OVERRIDE 0x400000
#define CHARSTATE_SPRING 17
#define CHARSTATE_SPRING_B 21

/** A hidden spring's task: its entity and its sprite. */
struct SpringHiding {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
};

static bool32 SpringHidingLaunchPlayers(struct SpringHiding *spring, struct Sprite *s, s32 worldX, s32 worldY);

/** CreateEntity_Spring_Hiding, 0x08094CD8: the hidden spring's task for its entity and its sprite, off at rest. */
void CreateEntity_Spring_Hiding(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Spring_Hiding), sizeof(struct SpringHiding), 0x2000, 0,
                              CODE(TaskDestructor_Spring_Hiding));
  struct SpringHiding *spring = TASK_DATA(t);
  struct Sprite *s = &spring->s;

  spring->base.regionX = regionX;
  spring->base.regionY = regionY;
  spring->base.me = me;
  spring->base.meX = me->x;
  spring->base.id = id;

  s->x = TO_WORLD_POS(me->x, regionX);
  s->y = TO_WORLD_POS(me->y, regionY);

  SET_MAP_ENTITY_INITIALIZED(me);

  s->graphics.dest = VramMalloc(TILES_SPRING);
  s->oamFlags = SPRITE_OAM_ORDER(18);
  s->graphics.size = 0;
  s->graphics.anim = ANIM_SPRING;
  s->variant = VARIANT_UP;
  s->animCursor = 0;
  s->qAnimDelay = 0;
  s->prevVariant = 0xFF;
  s->animSpeed = SPRITE_ANIM_SPEED_1;
  s->palId = 0;
  s->hitboxes[0].index = HITBOX_INACTIVE;
  s->frameFlags = SPRITE_PRIORITY(2);

  UpdateSpriteAnimation(s);
}

/** Task_Spring_Hiding, 0x08094DCC: waits hidden until a player touches it, then switches to the launch animation. */
void Task_Spring_Hiding(void) {
  struct SpringHiding *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(spring->base.meX, spring->base.regionX);
  worldY = TO_WORLD_POS(me->y, spring->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (SpringHidingLaunchPlayers(spring, s, worldX, worldY)) {
    gCurTask->main = CODE(Task_Spring_Hiding_Launch);
  }

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TaskDestroy(gCurTask);
  }
}

/** Task_Spring_Hiding_Launch, 0x08094E60: shows the launch animation while still able to launch, then returns to
 *  hiding. */
void Task_Spring_Hiding_Launch(void) {
  struct SpringHiding *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(spring->base.meX, spring->base.regionX);
  worldY = TO_WORLD_POS(me->y, spring->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TaskDestroy(gCurTask);
  } else {
    SpringHidingLaunchPlayers(spring, s, worldX, worldY);
    if (UpdateSpriteAnimation(s) == 0) {
      s->variant = VARIANT_UP;
      UpdateSpriteAnimation(s);
      gCurTask->main = CODE(Task_Spring_Hiding);
    }
    DisplaySprite(s);
  }
}

/** SpringHidingLaunchPlayers, 0x08094F2C: tests each character's body and Amy's hammer against the hidden spring,
 *  launching them straight up and playing the spring sound when touched. */
static bool32 SpringHidingLaunchPlayers(struct SpringHiding *spring, struct Sprite *s, s32 worldX, s32 worldY) {
  bool32 result = FALSE;
  struct MapEntity *me = spring->base.me;
  bool32 hitWithHammer = FALSE;
  s32 i = 0;

  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && !(PLAYER_AT(i).moveState & MOVESTATE_IA_OVERRIDE)) {
      if (Coll_Player_Entity_Intersection(s, (s16)worldX, (s16)worldY, PLAYER(i))
          || (hitWithHammer = Coll_AmyHammer_Spring(s, (s16)worldX, (s16)worldY, PLAYER(i)))) {
        PlayerLand(PLAYER(i));
        PLAYER_AT(i).moveState &= ~MOVESTATE_STOOD_ON_OBJ;
        PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
        PLAYER_AT(i).moveState &= ~MOVESTATE_100;
        PLAYER_AT(i).unk3D = 0;

        PLAYER_AT(i).speedAirY = -(me->d[1] << 6);
        if (hitWithHammer) {
          PLAYER_AT(i).speedAirY += (s16)((u32)(PLAYER_AT(i).speedAirY << 15) >> 16);
        }

        if (me->d[0] & 0x1) {
          Player_TransitionCancelFlyingAndBoost(PLAYER(i));
          PLAYER_AT(i).unk40 = CHARSTATE_SPRING_B;
        } else {
          Player_TransitionCancelFlyingAndBoost(PLAYER(i));
          PLAYER_AT(i).unk40 = CHARSTATE_SPRING;
        }

        BODY_SPRITE_AT(i).s.prevVariant = 0xFF;
        s->variant = VARIANT_UP_LAUNCH;
        s->prevVariant = 0xFF;
        PlayerSetHeight(PLAYER(i), 14);
        PLAYER_AT(i).unkE = 6;
        PLAYER_AT(i).unkF = 14;
        m4aSongNumStart(SE_SPRING);
        result = TRUE;
      }
    }
  } while (++i < gNumSingleplayerCharacters);

  return result;
}

/** TaskDestructor_Spring_Hiding, 0x08095190: a hidden spring gone, its tiles given back. */
void TaskDestructor_Spring_Hiding(struct Task *t) {
  struct SpringHiding *spring = TASK_DATA(t);
  VramFree(spring->s.graphics.dest);
}
