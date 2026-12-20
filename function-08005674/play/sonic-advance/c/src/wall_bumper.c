// The wall bumper: a stretch of a wall in Casino Paradise that throws the characters in it away, to the side and up or
// down as its entity says, with a bumper's sound. It has no sprite of its own: the wall is the stage's.
#include "core.h"
#include "stage_objects.h"
#include "task.h"
#include "wall_bumper.h"

void Player_TransitionCancelFlyingAndBoost(struct StagePlayer *p);

// the sound of a bumper
#define SE_BUMPER_B 184
// a player's state: in the air, curled up, turning with its run, dead
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
// the characters who fly or glide, and the pose of a character curled up
#define CHARACTER_TAILS 1
#define CHARACTER_KNUCKLES 2
#define CHARSTATE_SPIN_ATTACK 5
// how far a curled up character's sprite sits from its middle
#define CURLED_OFFSET_X 6
#define CURLED_OFFSET_Y 9
// the wall's way: odd throws right, and under 3 throws up
#define WAY_RIGHT 0x1
#define WAYS_UP 3
// how fast the wall throws a character, in 256ths of a pixel a frame: to the side, up, and down
#define WALL_SPEED_SIDE 0x500
#define WALL_SPEED_UP 0x700
#define WALL_SPEED_DOWN 0x600

/** The wall bumper's task: its entity, and the way it throws. */
struct WallBumper {
  /* 0x00 */ struct SpriteBase base;
  /* 0x0C */ u8 unused[0x30];
  /* 0x3C */ s8 way;
};

/** Task_WallBumper, 0x080842D0: each character alive inside the stretch, as wide and high as its entity's numbers
 *  say, thrown in the air to the side and up or down, with the bumper's sound, and curled up when flying or gliding.
 *  Far off the screen it goes. */
void Task_WallBumper(void) {
  struct WallBumper *bumper = TASK_DATA(gCurTask);
  struct MapEntity *me = bumper->base.me;
  s16 worldX, worldY;
  s32 i;

  worldX = TO_WORLD_POS(bumper->base.meX, bumper->base.regionX);
  worldY = TO_WORLD_POS(me->y, bumper->base.regionY);

  i = 0;
  do {
    if (!(PLAYER_AT(i).moveState & MOVESTATE_DEAD) && worldX <= (PLAYER_AT(i).x >> 8)
        && worldX + me->d[2] * 8 >= (PLAYER_AT(i).x >> 8) && worldY <= (PLAYER_AT(i).y >> 8)
        && worldY + me->d[3] * 8 >= (PLAYER_AT(i).y >> 8)) {
      m4aSongNumStart(SE_BUMPER_B);
      PLAYER_AT(i).moveState &= ~MOVESTATE_100;
      PLAYER_AT(i).moveState |= MOVESTATE_IN_AIR;
      PLAYER_AT(i).moveState &= ~MOVESTATE_FLIP_WITH_MOVE_DIR;

      if (bumper->way & WAY_RIGHT) {
        PLAYER_AT(i).speedAirX = +WALL_SPEED_SIDE;
      } else {
        PLAYER_AT(i).speedAirX = -WALL_SPEED_SIDE;
      }

      if (bumper->way < WAYS_UP) {
        PLAYER_AT(i).speedAirY = -WALL_SPEED_UP;
      } else {
        PLAYER_AT(i).speedAirY = +WALL_SPEED_DOWN;
      }

      if (PLAYER_AT(i).character == CHARACTER_TAILS || PLAYER_AT(i).character == CHARACTER_KNUCKLES) {
        if ((s8)PLAYER_AT(i).unk3D != 0) {
          Player_TransitionCancelFlyingAndBoost(&PLAYER_AT(i));
          PLAYER_AT(i).unk40 = CHARSTATE_SPIN_ATTACK;
          PLAYER_AT(i).moveState |= MOVESTATE_SPIN_ATTACK;

          (&PLAYER_AT(i))->unkE = CURLED_OFFSET_X;
          (&PLAYER_AT(i))->unkF = CURLED_OFFSET_Y;
        }
      }
    }
  } while (++i < (s8)gUnknown_03005088);

  if (IS_OUT_OF_DISPLAY_RANGE(worldX, worldY)) {
    SET_MAP_ENTITY_NOT_INITIALIZED(me, bumper->base.meX);
    TaskDestroy(gCurTask);
    return;
  }
}

/** CreateEntity_WallBumper, 0x080845C0: the wall bumper's task for its entity, throwing the way its first number
 *  says. */
void CreateEntity_WallBumper(struct MapEntity *me, u16 regionX, u16 regionY, u8 id) {
  struct Task *t = TaskCreate(CODE(Task_WallBumper), sizeof(struct WallBumper), 0x2000, 0, NULL);
  struct WallBumper *bumper = TASK_DATA(t);

  bumper->base.regionX = regionX;
  bumper->base.regionY = regionY;
  bumper->base.me = me;
  bumper->base.meX = me->x;
  bumper->base.id = id;

  bumper->way = me->d[0];

  SET_MAP_ENTITY_INITIALIZED(me);
}
