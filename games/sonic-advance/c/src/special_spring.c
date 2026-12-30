// The special spring: the big spring that sends the player up and out of the act to a special stage. Landing on it,
// or Amy hitting it with her hammer, throws the player up; the partner landing on it is only thrown. It's there in
// the game of one player alone.
#include "core.h"
#include "malloc.h"
#include "stage_objects.h"
#include "task.h"
#include "special_spring.h"

u32 sub_80096B0(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
u32 Coll_AmyHammer_Spring(struct Sprite *s, s16 x, s16 y, struct StagePlayer *p);
void PlayerLand(struct StagePlayer *p);
void CreateSpecialStageIntro(void);

extern s16 gUnknown_03005058;
extern s16 gUnknown_03005064;

// its sprite and the tiles it takes, and its variants: throwing, and waiting
#define ANIM_SPECIAL_SPRING 572
#define TILES_SPECIAL_SPRING 24
#define VARIANT_LAUNCH 0
#define VARIANT_WAIT 1
// the sound of a spring
#define SE_SPRING 170
// the game of one player alone
#define GAME_MODE_SINGLE_PLAYER 0
// both characters in the stage, the player and the partner
#define BOTH_CHARACTERS 2
// a player's state: in the air, standing on an object, dead, and held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_IA_OVERRIDE 0x400000
// the pose of a spring's jump
#define CHARSTATE_SPRING_B 21
// what the solid check says of a player standing on it
#define ON_TOP 0x8
// how fast it throws a character up, 7.5 pixels a frame, in 256ths of a pixel
#define LAUNCH_SPEED -0x780
// the stage's flag that stops its clock
#define STAGE_FLAG_ACT_START 0x1

/** The special spring's task: its entity, its sprite, and where the camera was when the player landed on it. */
struct SpecialSpring {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ struct Sprite s;
  /* 0x3C */ u16 camX;
  /* 0x3E */ u16 camY;
};

/** CreateEntity_SpecialSpring, 0x08092EC8: the special spring's task for its entity on the map, waiting, in the game of
 *  one player alone; in any other its entity is only marked taken. */
void CreateEntity_SpecialSpring(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  if (gGameMode != GAME_MODE_SINGLE_PLAYER) {
    SET_MAP_ENTITY_INITIALIZED(me);
    return;
  }

  {
    struct Task *t = TaskCreate(CODE(Task_SpecialSpringMain), sizeof(struct SpecialSpring), 0x2000, 0,
                                CODE(TaskDestructor_SpecialSpring));
    struct SpecialSpring *spring = TASK_DATA(t);
    struct Sprite *s = &spring->s;

    spring->base.regionX = regionX;
    spring->base.regionY = regionY;
    spring->base.me = me;
    spring->base.meX = me->x;
    spring->base.id = id;

    s->x = TO_WORLD_POS(me->x, regionX);
    s->y = TO_WORLD_POS(me->y, regionY);
    SET_MAP_ENTITY_INITIALIZED(me);

    s->graphics.dest = VramMalloc(TILES_SPECIAL_SPRING);
    s->oamFlags = SPRITE_OAM_ORDER(18);
    s->graphics.size = 0;
    s->graphics.anim = ANIM_SPECIAL_SPRING;
    s->variant = VARIANT_WAIT;

    s->animCursor = 0;
    s->qAnimDelay = 0;
    s->prevVariant = 0xFF;
    s->animSpeed = SPRITE_ANIM_SPEED_1;
    s->palId = 0;
    s->hitboxes[0].index = -1;
    s->frameFlags = SPRITE_PRIORITY(2);
    UpdateSpriteAnimation(s);
  }
}

/** Task_SpecialSpringMain, 0x08092FC4: the special spring waiting, back to waiting once a throw is over. The partner
 *  landing on it is thrown up 7.5 pixels a frame, with a spring's sound. The player alive landing on it, or hitting it
 *  with Amy's hammer, which throws half as fast again, is thrown the same way, the camera kept where it was, and,
 *  unless the special springs are off, held by it with the stage's clock stopped, and it goes on to its launch. Off the
 *  screen it goes. */
void Task_SpecialSpringMain(void) {
  u32 res = 0;   // what the hammer's check said
  struct SpecialSpring *spring = TASK_DATA(gCurTask);
  struct Sprite *s = &spring->s;
  struct MapEntity *me = spring->base.me;
  s16 worldX, worldY;

  worldX = TO_WORLD_POS(spring->base.meX, spring->base.regionX);
  worldY = TO_WORLD_POS(me->y, spring->base.regionY);

  s->x = worldX - gStageCamera.x;
  s->y = worldY - gStageCamera.y;

  if ((s->variant == VARIANT_LAUNCH) && (s->frameFlags & SPRITE_FLAG_ANIM_OVER)) {
    s->variant = VARIANT_WAIT;
    s->prevVariant = 0xFF;
  }

  if ((s8)gUnknown_03005088 == BOTH_CHARACTERS) {
    if (sub_80096B0(s, worldX, worldY, &gStagePartner) & ON_TOP) {
      PlayerLand(&gStagePartner);
      gStagePartner.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      gStagePartner.moveState |= MOVESTATE_IN_AIR;
      gStagePartner.moveState &= ~MOVESTATE_100;
      gStagePartner.speedAirY = LAUNCH_SPEED;
      gStagePartner.unk40 = CHARSTATE_SPRING_B;
      s->variant = VARIANT_LAUNCH;
      s->prevVariant = 0xFF;
      STAND_UP(&gStagePartner);
      m4aSongNumStart(SE_SPRING);
    }
  }

  if (!(gStagePlayer.moveState & MOVESTATE_DEAD)) {
    // the hammer's check is only made when the player hasn't landed on it
    if ((sub_80096B0(s, worldX, worldY, &gStagePlayer) & ON_TOP)
        || (res = Coll_AmyHammer_Spring(s, worldX, worldY, &gStagePlayer))) {
      PlayerLand(&gStagePlayer);
      gStagePlayer.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      gStagePlayer.moveState |= MOVESTATE_IN_AIR;
      gStagePlayer.moveState &= ~MOVESTATE_100;

      gStagePlayer.speedAirY = LAUNCH_SPEED;
      if (res) {
        s16 speed = gStagePlayer.speedAirY;
        speed += (speed >> 1);
        gStagePlayer.speedAirY = speed;
      }

      gStagePlayer.unk40 = CHARSTATE_SPRING_B;

      spring->camX = gStageCamera.x;
      spring->camY = gStageCamera.y;

      // the special springs on: none has sent the player to a special stage since the act started
      if ((s8)gStagePlayer.unk6D[1] == 0) {
        gStagePlayer.moveState |= MOVESTATE_IA_OVERRIDE;
        gStageFlags |= STAGE_FLAG_ACT_START;
#ifndef MATCHING
        // with the bugs fixed the camera's own task stays still from here, so the level, its objects and the spring
        // stay together, where the cartridge moves it each frame and puts it back too late for some (specialspring.js)
        extern int sa_fixes_on(void);
        if (sa_fixes_on()) gStageCamera.unk1C = 0x7FFF;
#endif
      }

      s->variant = VARIANT_LAUNCH;
      s->prevVariant = 0xFF;
      STAND_UP(&gStagePlayer);
      m4aSongNumStart(SE_SPRING);
      gCurTask->main = CODE(Task_TransitionSpStage);
    }
  }

  if (IS_OUT_OF_CAM_RANGE(s->x, s->y)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, spring->base.meX);
    TaskDestroy(gCurTask);
    return;
  } else {
    UpdateSpriteAnimation(s);
    DisplaySprite(s);
  }
}

/** Task_TransitionSpStage, 0x080931FC: rises the launched player past the top of the screen while keeping the camera
 *  still, then clears the act's tasks and starts the special stage intro; if special springs are off, waits for the
 *  throw animation to end and returns to waiting. */
void Task_TransitionSpStage(void) {
  struct SpecialSpring *spring = TASK_DATA(gCurTask);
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
    return;
  }

  if ((s8)gUnknown_03005088 == BOTH_CHARACTERS) {
    if (sub_80096B0(s, worldX, worldY, &gStagePartner) & ON_TOP) {
      PlayerLand(&gStagePartner);
      gStagePartner.moveState &= ~MOVESTATE_STOOD_ON_OBJ;
      gStagePartner.moveState |= MOVESTATE_IN_AIR;
      gStagePartner.moveState &= ~MOVESTATE_100;
      gStagePartner.speedAirY = LAUNCH_SPEED;
      gStagePartner.unk40 = CHARSTATE_SPRING_B;
      spring->s.variant = VARIANT_LAUNCH;
      spring->s.prevVariant = 0xFF;
      STAND_UP(&gStagePartner);
      m4aSongNumStart(SE_SPRING);
    }
  }

  if ((s8)gStagePlayer.unk6D[1] == 0) {
    gStageCamera.x = spring->camX;
    gStageCamera.y = spring->camY;
    gStagePlayer.y += LAUNCH_SPEED;

    if ((gStagePlayer.y >> 8) - gStageCamera.y < -128) {
      gUnknown_03005058 = gStagePlayer.spawnX;
      gUnknown_03005064 = gStagePlayer.spawnY;
      gStagePlayer.spawnX = worldX;
      gStagePlayer.spawnY = worldY;
      TaskDestroy(gCurTask);
      TasksDestroyInPriorityRange(0, 0xFFFF);
      gBackgroundsCopyQueueCursor = gBackgroundsCopyQueueIndex;
      gBgSpritesCount = 0;
      gVramGraphicsCopyCursor = gVramGraphicsCopyQueueIndex;
      CreateSpecialStageIntro();
      return;
    }

    UpdateSpriteAnimation(s);
  } else {
#ifndef MATCHING
    // with the bugs fixed a spring that only throws goes on throwing while its launch plays, where on the cartridge
    // the player falls through it (specialspring.js)
    extern int sa_fixes_on(void);
    if (sa_fixes_on() && !(gStagePlayer.moveState & MOVESTATE_DEAD)) {
      u32 hammer = 0;
      if ((sub_80096B0(s, worldX, worldY, &gStagePlayer) & ON_TOP)
          || (hammer = Coll_AmyHammer_Spring(s, worldX, worldY, &gStagePlayer))) {
        PlayerLand(&gStagePlayer);
        gStagePlayer.moveState &= ~(MOVESTATE_STOOD_ON_OBJ | MOVESTATE_100);
        gStagePlayer.moveState |= MOVESTATE_IN_AIR;
        gStagePlayer.speedAirY = hammer ? LAUNCH_SPEED + (LAUNCH_SPEED >> 1) : LAUNCH_SPEED;
        gStagePlayer.unk40 = CHARSTATE_SPRING_B;
        s->variant = VARIANT_LAUNCH;
        s->prevVariant = 0xFF;
        STAND_UP(&gStagePlayer);
        m4aSongNumStart(SE_SPRING);
      }
    }
#endif
    if (UpdateSpriteAnimation(s) == 0) {
      s->prevVariant = 0xFF;
      s->graphics.anim = ANIM_SPECIAL_SPRING;
      s->variant = VARIANT_WAIT;
      gCurTask->main = CODE(Task_SpecialSpringMain);
      UpdateSpriteAnimation(s);
    }
  }

  DisplaySprite(s);
}

/** TaskDestructor_SpecialSpring, 0x0809340C: the special spring gone, its tiles given back. */
void TaskDestructor_SpecialSpring(struct Task *t) {
  struct SpecialSpring *spring = TASK_DATA(t);
  VramFree(spring->s.graphics.dest);
}
