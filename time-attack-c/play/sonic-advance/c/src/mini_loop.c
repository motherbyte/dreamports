// The small loops: a stretch that rolls a character into a ball, held there with the buttons not read, the loop's
// base that lets them go, a boost where a character starts the loop, the way out, and the entrance. Each is a box made
// from its entity that a character passes through.
#include "core.h"
#include "stage_init.h"
#include "stage_objects.h"
#include "task.h"

void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);
void PlayerSetHeight(struct StagePlayer *p, s32 height);
void m4aSongNumStartOrChange(u16 song);

// how fast the boost sends a character on the ground, and how fast the way out sends them back, in 256ths of a pixel
// a frame
#define LOOP_BOOST_SPEED 0x900
#define LOOP_EXIT_SPEED (-0x740)
// the half turn the entrance turns a character to
#define LOOP_ENTRANCE_TURN 0x80
// the character is in the air, has gone into a spin, is dead, is rolled up by the stage, the flag the stage's objects
// that carry a character clear as they go, isn't steered by the buttons, and is held by an object
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_4 0x4
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_200 0x200
#define MOVESTATE_8000 0x8000
#define MOVESTATE_IGNORE_INPUT 0x200000
#define MOVESTATE_400000 0x400000
// a character rolled into a ball, how tall and wide one is, and the item effect that says the stage rolled them up
#define CHARSTATE_SPIN_ATTACK 5
#define ROLLED_WIDTH 6
#define ROLLED_HEIGHT 9
#define ITEM_EFFECT_ROLLED 0x80
// Amy, who makes no sound as she rolls up, and the sound the others make
#define CHARACTER_AMY 3
#define SE_SPIN_ATTACK 109
// the buttons the player has set to jump and to attack
#define BUTTON_JUMP gUnknown_030060E0[0]
#define BUTTON_ATTACK gUnknown_030060E0[1]

/** A stretch of a small loop's task, and the rolling stretch's: its entity, where it is in the stage, and its box. */
struct MiniLoop {
  /* 0x00 */ struct MapEntity *me;
  /* 0x04 */ s32 worldX;
  /* 0x08 */ s32 worldY;
  /* 0x0C */ s32 left;
  /* 0x10 */ s32 right;
  /* 0x14 */ s32 top;
  /* 0x18 */ s32 bottom;
  /* 0x1C */ u8 unused;
  /* 0x1D */ u8 meX;
};

void Task_Interactable034(void);
void Task_MiniLoop_Base(void);
void Task_MiniLoop_StartBoost(void);
void Task_MiniLoop_Exit(void);
void Task_MiniLoop_Entrance(void);

/** Task_Interactable034, 0x0804D6FC: each character in the box rolled into a ball, its flying or boost stopped, held
 *  rolled with the buttons not read, as short as a ball, with the spin's sound but for Amy. Sonic's flag for being
 *  held by an object is cleared, whichever character it is, as the original does. A dead character stops the rest of
 *  the frame. Off the screen the stretch goes. */
void Task_Interactable034(void) {
  struct MiniLoop *ia = TASK_DATA(gCurTask);
  s32 i = 0;

  do {
    struct StagePlayer *p = PLAYER(i);
    s32 playerX = p->x >> 8;
    s32 playerY = p->y >> 8;

    if (IS_OUT_OF_DISPLAY_RANGE(ia->worldX, ia->worldY)) {
      p->moveState &= ~MOVESTATE_8000;
      ia->me->x = ia->meX;
      TaskDestroy(gCurTask);
      return;
    }

    if (ia->left <= playerX && playerX < ia->right && ia->top <= playerY && playerY < ia->bottom) {
      if (p->moveState & MOVESTATE_DEAD) {
        return;
      }

      Player_TransitionCancelFlyingAndBoost(p);
      p->moveState |= MOVESTATE_200 | MOVESTATE_4;
      p->moveState |= MOVESTATE_IGNORE_INPUT;
      // the buttons held and pressed
      p->unk38 = 0;
      p->unk3A = 0;
      // what the character is doing
      p->unk40 = CHARSTATE_SPIN_ATTACK;

      PlayerSetHeight(p, ROLLED_HEIGHT);
      p->unkE = ROLLED_WIDTH;
      p->unkF = ROLLED_HEIGHT;

      p->itemEffect |= ITEM_EFFECT_ROLLED;

      gStagePlayer.moveState &= ~MOVESTATE_400000;

      if (p->character != CHARACTER_AMY) {
        m4aSongNumStartOrChange(SE_SPIN_ATTACK);
      }
    }

    i++;
  } while (i < (s8)gUnknown_03005088);
}

/** CreateEntity_Interactable034, 0x0804D82C: the stretch's task for its entity, and its box from the entity's
 *  numbers, in tiles. */
void CreateEntity_Interactable034(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_Interactable034), sizeof(struct MiniLoop), 0x2000, 0, NULL);
  struct MiniLoop *ia = TASK_DATA(t);
  s32 worldX, worldY;

  ia->me = me;
  ia->meX = me->x;
  ia->unused = 0;

  // the region's place first, then the entity's in it, as the original adds them
  worldX = (regionX << 8) + me->x * 8;
  worldY = (regionY << 8) + me->y * 8;

  ia->worldX = worldX;
  ia->worldY = worldY;

  worldX += (s8)me->d[0] * 8;
  ia->left = worldX;
  worldY += (s8)me->d[1] * 8;
  ia->top = worldY;
  worldX += me->d[2] * 8;
  ia->right = worldX;
  worldY += me->d[3] * 8;
  ia->bottom = worldY;

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);
}

/** Task_MiniLoop_Base, 0x0804D8B4: each character in the base's box let go of: no longer rolled up by the stage, the
 *  buttons read again with jump and attack held, and the rolled effect gone. A dead character stops the rest of the
 *  frame. Off the screen the base goes. */
void Task_MiniLoop_Base(void) {
  struct MiniLoop *boost = TASK_DATA(gCurTask);
  s32 i = 0;

  do {
    struct StagePlayer *p = PLAYER(i);
    s32 playerX = p->x >> 8;
    s32 playerY = p->y >> 8;

    if (IS_OUT_OF_DISPLAY_RANGE(boost->worldX, boost->worldY)) {
      p->moveState &= ~MOVESTATE_8000;
      boost->me->x = boost->meX;
      TaskDestroy(gCurTask);
      return;
    }

    if (boost->left <= playerX && playerX < boost->right && boost->top <= playerY && playerY < boost->bottom) {
      if (p->moveState & MOVESTATE_DEAD) {
        return;
      }

      p->moveState &= ~MOVESTATE_200;

      if (p->moveState & MOVESTATE_IGNORE_INPUT) {
        p->moveState &= ~MOVESTATE_IGNORE_INPUT;
        // the buttons held
        p->unk38 |= (BUTTON_JUMP | BUTTON_ATTACK);
      }

      p->itemEffect &= ~ITEM_EFFECT_ROLLED;
    }

    i++;
  } while (i < (s8)gUnknown_03005088);
}

/** CreateEntity_MiniLoop_Base, 0x0804D9C0: the base's task for its entity, and its box from the entity's numbers, in
 *  tiles. */
void CreateEntity_MiniLoop_Base(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_MiniLoop_Base), sizeof(struct MiniLoop), 0x2000, 0, NULL);
  struct MiniLoop *ia = TASK_DATA(t);
  s32 worldX, worldY;

  ia->me = me;
  ia->meX = me->x;
  ia->unused = 0;

  worldX = (regionX << 8) + me->x * 8;
  worldY = (regionY << 8) + me->y * 8;

  ia->worldX = worldX;
  ia->worldY = worldY;

  worldX += (s8)me->d[0] * 8;
  ia->left = worldX;
  worldY += (s8)me->d[1] * 8;
  ia->top = worldY;
  worldX += me->d[2] * 8;
  ia->right = worldX;
  worldY += me->d[3] * 8;
  ia->bottom = worldY;

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);
}

/** Task_MiniLoop_StartBoost, 0x0804DF1C: each character on the ground in the boost's box sent on at its speed. Off
 *  the screen the boost goes. */
void Task_MiniLoop_StartBoost(void) {
  struct MiniLoop *loop = TASK_DATA(gCurTask);
  s32 i;

  i = 0;
  do {
    struct StagePlayer *p = PLAYER(i);
    s32 worldX, worldY;

    worldX = p->x >> 8;
    worldY = p->y >> 8;

    if (IS_OUT_OF_DISPLAY_RANGE(loop->worldX, loop->worldY)) {
      p->moveState &= ~MOVESTATE_8000;
      loop->me->x = loop->meX;
      TaskDestroy(gCurTask);
      return;
    }

    if (loop->left <= worldX && worldX < loop->right && loop->top <= worldY && worldY < loop->bottom) {
      if (!(p->moveState & MOVESTATE_IN_AIR)) {
        p->speedGroundX = LOOP_BOOST_SPEED;
      }
    }
  } while (++i < (s8)gUnknown_03005088);
}

/** Task_MiniLoop_Exit, 0x0804DFF4: each character on the ground in the way out's box sent back at its speed. A dead
 *  character stops the rest of the frame. Off the screen the way out goes. */
void Task_MiniLoop_Exit(void) {
  struct MiniLoop *loop = TASK_DATA(gCurTask);
  s32 i;

  i = 0;
  do {
    struct StagePlayer *p = PLAYER(i);
    s32 worldX, worldY;

    worldX = p->x >> 8;
    worldY = p->y >> 8;

    if (IS_OUT_OF_DISPLAY_RANGE(loop->worldX, loop->worldY)) {
      p->moveState &= ~MOVESTATE_8000;
      loop->me->x = loop->meX;
      TaskDestroy(gCurTask);
      return;
    }

    if (loop->left <= worldX && worldX < loop->right && loop->top <= worldY && worldY < loop->bottom) {
      if (p->moveState & MOVESTATE_DEAD) {
        return;
      }

      if (!(p->moveState & MOVESTATE_IN_AIR)) {
        p->speedGroundX = LOOP_EXIT_SPEED;
      }
    }
  } while (++i < (s8)gUnknown_03005088);
}

/** CreateEntity_MiniLoop_StartBoost, 0x0804E0DC: the boost's task for its entity, and its box from the entity's
 *  numbers, in tiles. */
void CreateEntity_MiniLoop_StartBoost(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_MiniLoop_StartBoost), sizeof(struct MiniLoop), 0x2000, 0, NULL);
  struct MiniLoop *loop = TASK_DATA(t);
  s32 worldX, worldY;

  loop->me = me;
  loop->meX = me->x;
  loop->unused = 0;

  // the region's place first, then the entity's in it, as the original adds them
  worldX = (regionX << 8) + me->x * 8;
  worldY = (regionY << 8) + me->y * 8;
  loop->worldX = worldX;
  loop->worldY = worldY;

  loop->left = worldX + (s8)me->d[0] * 8;
  loop->top = worldY + (s8)me->d[1] * 8;
  loop->right = loop->left + me->d[2] * 8;
  loop->bottom = loop->top + me->d[3] * 8;

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);
}

/** CreateEntity_MiniLoop_Exit, 0x0804E164: the way out's task for its entity, and its box from the entity's numbers,
 *  in tiles. */
void CreateEntity_MiniLoop_Exit(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_MiniLoop_Exit), sizeof(struct MiniLoop), 0x2000, 0, NULL);
  struct MiniLoop *loop = TASK_DATA(t);
  s32 worldX, worldY;

  loop->me = me;
  loop->meX = me->x;
  loop->unused = 0;

  worldX = (regionX << 8) + me->x * 8;
  worldY = (regionY << 8) + me->y * 8;
  loop->worldX = worldX;
  loop->worldY = worldY;

  loop->left = worldX + (s8)me->d[0] * 8;
  loop->top = worldY + (s8)me->d[1] * 8;
  loop->right = loop->left + me->d[2] * 8;
  loop->bottom = loop->top + me->d[3] * 8;

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);
}

/** Task_MiniLoop_Entrance, 0x0804E1EC: each character in the entrance's box turned half round, and one on the ground
 *  sent back the way it came at the same speed. A dead character stops the rest of the frame. Off the screen the
 *  entrance goes. */
void Task_MiniLoop_Entrance(void) {
  struct MiniLoop *loop = TASK_DATA(gCurTask);
  s32 i;

  i = 0;
  do {
    struct StagePlayer *p = PLAYER(i);
    s32 worldX, worldY;

    worldX = p->x >> 8;
    worldY = p->y >> 8;

    if (IS_OUT_OF_DISPLAY_RANGE(loop->worldX, loop->worldY)) {
      p->moveState &= ~MOVESTATE_8000;
      loop->me->x = loop->meX;
      TaskDestroy(gCurTask);
      return;
    }

    if (loop->left <= worldX && worldX < loop->right && loop->top <= worldY && worldY < loop->bottom) {
      if (p->moveState & MOVESTATE_DEAD) {
        return;
      }

      // the character's turn
      p->unk14 = LOOP_ENTRANCE_TURN;

      if (!(p->moveState & MOVESTATE_IN_AIR)) {
        p->speedGroundX = -p->speedGroundX;
      }
    }
  } while (++i < (s8)gUnknown_03005088);
}

/** CreateEntity_MiniLoop_Entrance, 0x0804E2D0: the entrance's task for its entity, and its box from the entity's
 *  numbers, in tiles. */
void CreateEntity_MiniLoop_Entrance(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_MiniLoop_Entrance), sizeof(struct MiniLoop), 0x2000, 0, NULL);
  struct MiniLoop *loop = TASK_DATA(t);
  s32 worldX, worldY;

  loop->me = me;
  loop->meX = me->x;
  loop->unused = 0;

  worldX = (regionX << 8) + me->x * 8;
  worldY = (regionY << 8) + me->y * 8;
  loop->worldX = worldX;
  loop->worldY = worldY;

  loop->left = worldX + (s8)me->d[0] * 8;
  loop->top = worldY + (s8)me->d[1] * 8;
  loop->right = loop->left + me->d[2] * 8;
  loop->bottom = loop->top + me->d[3] * 8;

  SET_MAP_ENTITY_INITIALIZED_SIMPLE(me);
}
