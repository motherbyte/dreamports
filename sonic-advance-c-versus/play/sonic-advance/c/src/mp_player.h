// The players of a multiplayer round, as the files that move them and have them touch share them.
#ifndef MP_PLAYER_H
#define MP_PLAYER_H
#include "multiplayer.h"
#include "sprite.h"
#include "stage_init.h"
#include "task.h"

// gGameMode's rounds between consoles
#define GAME_MODE_RACE 2
#define GAME_MODE_TEAM_RACE 3
#define GAME_MODE_CHAO_HUNT 4
#define GAME_MODE_TEAM_CHAO_HUNT 5
#define GAME_MODE_SINGLE_PAK 6
#define IS_TEAM_MODE() (gGameMode == GAME_MODE_TEAM_RACE || gGameMode == GAME_MODE_TEAM_CHAO_HUNT)

#define FIRST_CHAO_LEVEL 14
#define LEVEL_CHAO_4 16
#define SIO_KIND_ROUND 0x1000
#define NO_RANK -1
#define NUM_CHAO 3

// a player's own flags: unk5C
#define MP_FINISHED 0x1
#define MP_2 0x2
#define MP_CARRIED 0x4
#define MP_CHAO(i) (0x10000 << (i))
#define MP_ANY_CHAO 0x70000

// what a packet says of how a player looks: unk54
#define LOOK_TURNED 0x1
#define LOOK_FLIP_X 0x2
#define LOOK_4 0x4
#define LOOK_FLIP_Y 0x8
#define LOOK_PRIORITY 0x30
#define LOOK_HIDDEN 0x40
#define LOOK_LAYER 0x80
#define LOOK_100 0x100
#define LOOK_CARRIER 0x600
#define LOOK_NEW_ANIM 0x800

// what each has: unk57, and itemEffect of this console's own
#define ITEM_SHIELD 0x01
#define ITEM_INVINCIBLE 0x02
#define ITEM_SPEED_UP 0x04
#define ITEM_MAGNETIC_SHIELD 0x08
#define ITEM_SLOW_DOWN 0x10
#define ITEM_20 0x20
#define ITEM_CONFUSION 0x40
#define ITEM_TELEPORT 0x80

#define MOVESTATE_FACING_LEFT 0x1
#define MOVESTATE_IN_AIR 0x2
#define MOVESTATE_SPIN_ATTACK 0x4
#define MOVESTATE_STOOD_ON_OBJ 0x8
#define MOVESTATE_FLIP_WITH_MOVE_DIR 0x10
#define MOVESTATE_20 0x20
#define MOVESTATE_DEAD 0x80
#define MOVESTATE_100 0x100
#define MOVESTATE_SPINDASH 0x400
#define MOVESTATE_IGNORE_INPUT 0x200000
#define MOVESTATE_400000 0x400000
#define MOVESTATE_IA_OVERRIDE 0x400000
#define MOVESTATE_800000 0x800000

#define CHARSTATE_WALK 4

// what two players touching gives
#define TOUCH_HIT 0x1
#define TOUCH_HURT 0x2
#define TOUCH_STOOD 0x8
#define TOUCH_20 0x20
#define TOUCH_10000 0x10000
#define TOUCH_RIGHT 0x20000
#define TOUCH_LEFT 0x40000
#define TOUCH_BELOW 0x100000
#define TOUCH_200000 0x200000

#define SPRITE_FLAG_X_FLIP 0x400
#define SPRITE_FLAG_Y_FLIP 0x800
#define SPRITE_FLAG_TURNED 0x20
#define SPRITE_FLAG_MATRIX 0x1F
#define SPRITE_FLAG_OBJ_MODE 0x180
#define SPRITE_FLAG_OBJ_WINDOW 0x100
#define SPRITE_FLAG_PRIORITY 0x3000

#define STAGE_FLAG_1 0x1
#define STAGE_FLAG_GRAVITY_INVERTED 0x80
#define GRAVITY_IS_INVERTED() (gStageFlags & STAGE_FLAG_GRAVITY_INVERTED)

#define ANIM_SONIC_DASH 18
#define ANIM_AMY_HAMMER 348
#define ANIM_AMY_BIG_HAMMER 353

#define ABS(value) ((value) >= 0 ? (value) : -(value))
/** Frames without a player's packet before the round ends in an error, and frames after a touch before the next one. */
#define MAX_MISSED_FRAMES 30
#define TOUCH_WAIT 30

/** The team a player is in, 0 or 1. */
#define TEAM(id) ((gMultiplayerConnections & (0x10 << (id))) >> ((id) + 4))
#define IN_OTHER_TEAM(player) (TEAM((player)->unk56) != TEAM(SIO_ID()))

u32 sa2__sub_800D0A0(struct Sprite *s, s16 x, s16 y, s16 qSpeedX, s16 qSpeedY, u8 layer, u8 throws);
u32 sa2__sub_800DA4C(struct Sprite *s, s16 x, s16 y, s32 qSpeedX, s32 qSpeedY, u8 layer);
void sa2__sub_801707C(void);
void sa2__sub_8017670(void);
void sa2__sub_8017F34(void);
bool32 sa2__sub_80181E0(void);
void sa2__sub_8018120(void);
bool32 sa2__sub_8018300(void);
void LaunchPlayer(s16 qSpeedAirY);

#endif
