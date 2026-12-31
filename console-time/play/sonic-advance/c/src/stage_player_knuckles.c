// Knuckles's movement in an act: his glide and what it meets, his slide out of it, his climb, his punches and
// uppercut, his float in the water, and the step that picks between them.
#include "stage_player_knuckles.h"
#include "time.h"

extern const s16 gSineTable[];
// his poses as he turns in a glide, by how far round he is
extern const u8 gKnucklesGlideTurnPoses[];

// the frames since the act started
#define gStageTime gUnknown_03005120
extern u32 gStageTime;

#define SE_GRAB 111
#define SONG_DROWNING 27

// his poses
#define POSE_STAND 0
#define POSE_SLIDE_END 3
#define POSE_WALK 4
#define POSE_JUMP 5
#define POSE_SURFACE_DIVE 18
#define POSE_GLIDE 62
#define POSE_GLIDE_FALL 63
#define POSE_GLIDE_FALL_LANDED 64
#define POSE_SLIDE 65
#define POSE_WALL_GRAB 70
#define POSE_WALL_HOLD 71
#define POSE_CLIMB_UP 72
#define POSE_CLIMB_DOWN 73
#define POSE_CLIMB_OVER 74
#define POSE_PUNCH 76
#define POSE_UPPERCUT 79
#define POSE_GLIDE_SWIM 81
#define POSE_FLOAT 82
#define POSE_FLOAT_LOOK_UP 83

// what he does in the air, in unk3D
#define AIR_JUMP 0
#define AIR_GLIDE 1
#define AIR_FALL 2
#define AIR_SLIDE 3
#define AIR_CLIMB 4
#define AIR_CLIMB_OVER 5
#define AIR_FLOAT 9

// what his glide met, in his own unk80
#define GLIDE_IN_AIR 0x02
#define GLIDE_WALL 0x20

#define DPAD_RIGHT 0x10
#define DPAD_LEFT 0x20
#define DPAD_UP 0x40
#define DPAD_DOWN 0x80

#define UPSIDE_DOWN (gStageFlags & 0x80)
#define JUMP_BUTTON gUnknown_030060E0[0]
#define ATTACK_BUTTON gUnknown_030060E0[1]

typedef s32 (*SensorFunc)(s32 pos, s32 other, u32 layer, u8 *outRotation);
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation, SensorFunc func);
s32 GetTileWidthAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation);
s32 PlayerSensorPairLeft(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairRight(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairUpTurned(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerSensorPairDownTurned(struct StagePlayer *p, u8 *rot, s32 *out);
s32 PlayerCastCeilingSensor(u8 angle, struct StagePlayer *p);
u16 ArcTan2(s32 x, s32 y);
void m4aSongNumStop(u16 song);
void PlayerLand(struct StagePlayer *p);
void PlayerGroundCollisionWall(struct StagePlayer *p);
void PlayerUpdateAirInput(struct StagePlayer *p);
void PlayerUpdateAirTimer(struct StagePlayer *p);
void PlayerAirControl(struct StagePlayer *p);
void PlayerAirGravity(struct StagePlayer *p);
void PlayerApplyGravity(struct StagePlayer *p);
void PlayerUpdateAirRotation(struct StagePlayer *p);
void PlayerAirCollision(struct StagePlayer *p);
struct Task *CreateBrakingDustEffect(s32 x, s32 y);
bool32 CreateSwimmingBubbles(struct StagePlayer *p);

/** The character's box set, without what stands on its height told. */
#define SET_BOX(p, halfWidth, halfHeight) \
  {                                       \
    (p)->unkE = (halfWidth);              \
    (p)->unkF = (halfHeight);             \
  }

/** Turned to the way he goes. */
#define FACE_SPEED(p)       \
  if ((p)->speedAirX <= 0) { \
    (p)->moveState |= 1;    \
  } else {                  \
    (p)->moveState &= ~1;   \
  }

/** Under water in his jump's fall, he comes to float. Its instructions are from `at` to the call at `last`. */
#define FLOAT_IF_IN_WATER(p, at, last)                                                       \
  TIME((at), (at) + 0xA, ((p)->moveState & 0x1000) ? (at) + 0xD : (last) + 5, IW);           \
  if ((p)->moveState & 0x1000) {                                                             \
    TIME((at) + 0xC, (at) + 0x12, ((p)->moveState & 0x40) ? (at) + 0x15 : (last) + 5);       \
    FLOAT_TIME_FALLING(p, at, last);                                                         \
    if (((p)->moveState & 0x40) && (p)->speedAirY >= 0) {                                    \
      (p)->unk3D = AIR_FLOAT;                                                                \
      (p)->moveState &= ~0x14;                                                               \
      (p)->unk40 = POSE_FLOAT;                                                               \
      TIME((at) + 0x1C, (last) + 2, 0x080492B1u, IW, IW, IW, IW);                            \
      CreateFloatSplash(p);                                                                  \
    }                                                                                        \
  }
#ifdef MATCHING
#define FLOAT_TIME_FALLING(p, at, last)
#else
#define FLOAT_TIME_FALLING(p, at, last)                                                      \
  if ((p)->moveState & 0x40)                                                                 \
  TIME((at) + 0x14, (at) + 0x1A, (p)->speedAirY < 0 ? (last) + 5 : (at) + 0x1D, IW)
#endif

/** PlayerGlideLand, 0x08042E90: Knuckles on the ground out of his glide or off a wall: his box back to its full size,
 *  his feet kept where they were if he was curled up, and his air moves over. */
void PlayerGlideLand(struct StagePlayer *p) {
  if (!(p->moveState & 4)) {
    SET_BOX(p, 6, 14);
  } else {
    s32 up;

    p->moveState &= ~4;
    p->unk40 = POSE_STAND;
    up = p->unkF - 14;
    if (UPSIDE_DOWN) up = -up;
    if ((s8)(p->unk14 + 64) <= 0) up = -up;
    SET_BOX(p, 6, 14);
    p->y += up << 8;
  }

  p->moveState &= ~2;
  p->moveState &= ~0x20;
  p->moveState &= ~0x10;
  p->moveState &= ~0x100;
  p->unk58 = 0;
  p->moveState &= ~0x8000;
  p->unk15 = 120;
  p->unk3D = AIR_JUMP;
  if ((s8)p->unk40 > 61) p->unk40 = POSE_STAND;
}

/** PlayerGlideCollideDown, 0x08042F38: gliding down, a wall at either side stops him and is told, and the ground
 *  under him ends the glide's air. */
void PlayerGlideCollideDown(struct StagePlayer *p) {
  u8 rotation;
  s32 out;
  s32 result;
  s32 *ptr;
  s32 x, y;
  s32 x2, y2;
  u32 mask;
  u32 mask2 = p->unk27;

  x = (p->x >> 8) - (3 + p->unkE);
  y = p->y >> 8;
  mask = mask2;
  if (p->speedAirY < 0x300) {
    mask = 0x80;
    mask |= mask2;
  }
  result = PlayerSensorCast(x, y, mask, -8, NULL, CODE(GetTileWidthAndRotation));
  if (result <= 0) {
    p->x -= result << 8;
    p->speedAirX = 0;
    p->charState.knuckles.unk80 |= GLIDE_WALL;
  }

  x2 = (p->x >> 8) + (3 + p->unkE);
  y2 = p->y >> 8;
  mask = mask2;
  if (p->speedAirY < 0x300) mask |= 0x80;
  result = PlayerSensorCast(x2, y2, mask, 8, NULL, CODE(GetTileWidthAndRotation));
  if (result <= 0) {
    p->x += result << 8;
    p->speedAirX = 0;
    p->charState.knuckles.unk80 |= GLIDE_WALL;
  }

  ptr = &out;
  if (UPSIDE_DOWN) {
    result = PlayerSensorPairUpTurned(p, &rotation, ptr);
  } else {
    result = PlayerSensorPairDownTurned(p, &rotation, ptr);
  }
  if (result <= 0) {
    if (UPSIDE_DOWN) result = -result;
    p->y += result << 8;
    p->unk14 = rotation;
    p->speedAirY = 0;
    p->charState.knuckles.unk80 &= ~GLIDE_IN_AIR;
  }
}

/** PlayerGlideCollideUp, 0x08043054: gliding up, a wall at either side stops him and is told, and a ceiling stops
 *  his rise. */
void PlayerGlideCollideUp(struct StagePlayer *p) {
  u8 rotation;
  s32 out;
  s32 result;
  s32 *ptr;
  s32 x, y;
  s32 x2, y2;
  u32 mask;
  u32 mask2 = p->unk27;

  x = (p->x >> 8) - (3 + p->unkE);
  y = p->y >> 8;
  mask = mask2;
  if (p->speedAirY < 0x300) {
    mask = 0x80;
    mask |= mask2;
  }
  result = PlayerSensorCast(x, y, mask, -8, NULL, CODE(GetTileWidthAndRotation));
  if (result <= 0) {
    p->x -= result << 8;
    p->speedAirX = 0;
    p->charState.knuckles.unk80 |= GLIDE_WALL;
  }

  x2 = (p->x >> 8) + (3 + p->unkE);
  y2 = p->y >> 8;
  mask = mask2;
  if (p->speedAirY < 0x300) mask |= 0x80;
  result = PlayerSensorCast(x2, y2, mask, 8, NULL, CODE(GetTileWidthAndRotation));
  if (result <= 0) {
    p->x += result << 8;
    p->speedAirX = 0;
    p->charState.knuckles.unk80 |= GLIDE_WALL;
  }

  ptr = &out;
  if (UPSIDE_DOWN) {
    result = PlayerSensorPairDownTurned(p, &rotation, ptr);
  } else {
    result = PlayerSensorPairUpTurned(p, &rotation, ptr);
  }
  if (result <= 0) {
    if (UPSIDE_DOWN) result = -result;
    p->y -= result << 8;
    p->speedAirY = 0;
  }
}

/** PlayerGlideCollideLeft, 0x08043160: gliding left, a wall there stops him and is told, a ceiling stops a rise, and
 *  the ground under him ends the glide's air. */
void PlayerGlideCollideLeft(struct StagePlayer *p) {
  u8 rotation;
  s32 out;
  s32 result;
  s32 *ptr;
  u32 upsideDown;
  s32 x, y;
  u32 mask;
  u32 mask2 = p->unk27;

  x = (p->x >> 8) - (2 + p->unkE);
  y = p->y >> 8;
  mask = mask2;
  if (p->speedAirY < 0x300) mask |= 0x80;
  result = PlayerSensorCast(x, y, mask, -8, NULL, CODE(GetTileWidthAndRotation));
  if (result <= 0) {
    p->x -= result << 8;
    p->speedAirX = 0;
    p->charState.knuckles.unk80 |= GLIDE_WALL;
  }

  upsideDown = UPSIDE_DOWN;
  ptr = &out;
  if (upsideDown) {
    result = PlayerSensorPairDownTurned(p, &rotation, ptr);
  } else {
    result = PlayerSensorPairUpTurned(p, &rotation, ptr);
  }
  if (result <= 0) {
    if (UPSIDE_DOWN) result = -result;
    p->y -= result << 8;
    if (p->speedAirY < 0) p->speedAirY = 0;
  } else if (p->speedAirY >= 0) {
    if (UPSIDE_DOWN) {
      result = PlayerSensorPairUpTurned(p, &rotation, ptr);
    } else {
      result = PlayerSensorPairDownTurned(p, &rotation, ptr);
    }
    if (result <= 0) {
      if (UPSIDE_DOWN) result = -result;
      p->y += result << 8;
      p->unk14 = rotation;
      p->speedAirY = 0;
      p->charState.knuckles.unk80 &= ~GLIDE_IN_AIR;
    }
  }
}

/** PlayerGlideCollideRight, 0x08043284: gliding right, as PlayerGlideCollideLeft with the wall at his other side. */
void PlayerGlideCollideRight(struct StagePlayer *p) {
  u8 rotation;
  s32 out;
  s32 result;
  s32 *ptr;
  u32 upsideDown;
  s32 x, y;
  u32 mask;
  u32 mask2 = p->unk27;

  x = (p->x >> 8) + (2 + p->unkE);
  y = p->y >> 8;
  mask = mask2;
  if (p->speedAirY < 0x300) mask |= 0x80;
  result = PlayerSensorCast(x, y, mask, 8, NULL, CODE(GetTileWidthAndRotation));
  if (result <= 0) {
    p->x += result << 8;
    p->speedAirX = 0;
    p->charState.knuckles.unk80 |= GLIDE_WALL;
  }

  upsideDown = UPSIDE_DOWN;
  ptr = &out;
  if (upsideDown) {
    result = PlayerSensorPairDownTurned(p, &rotation, ptr);
  } else {
    result = PlayerSensorPairUpTurned(p, &rotation, ptr);
  }
  if (result <= 0) {
    if (UPSIDE_DOWN) result = -result;
    p->y -= result << 8;
    if (p->speedAirY < 0) p->speedAirY = 0;
  } else if (p->speedAirY >= 0) {
    if (UPSIDE_DOWN) {
      result = PlayerSensorPairUpTurned(p, &rotation, ptr);
    } else {
      result = PlayerSensorPairDownTurned(p, &rotation, ptr);
    }
    if (result <= 0) {
      if (UPSIDE_DOWN) result = -result;
      p->y += result << 8;
      p->unk14 = rotation;
      p->speedAirY = 0;
      p->charState.knuckles.unk80 &= ~GLIDE_IN_AIR;
    }
  }
}

/** PlayerGlideCollision, 0x080433A8: what Knuckles meets as he glides, slides or falls, by which way he's moving, a
 *  quarter of a turn each; on a platform, his glide's air is over at once. */
void PlayerGlideCollision(struct StagePlayer *p) {
  s16 airX = p->speedAirX;
  s16 airY = p->speedAirY;
  u8 way = 0;

  if (p->moveState & 8) {
    p->charState.knuckles.unk80 &= ~GLIDE_IN_AIR;
    p->unk19 = way;
    p->unk18 = way;
    return;
  }

  way = ArcTan2(airX, airY) >> 8;
  switch ((u8)((way - 32) & -64) >> 6) {
    case 0:
      PlayerGlideCollideDown(p);
      break;
    case 2:
      PlayerGlideCollideUp(p);
      break;
    case 1:
      PlayerGlideCollideLeft(p);
      break;
    case 3:
      PlayerGlideCollideRight(p);
      break;
  }
}

/** PlayerSensorPairLeftTurned, 0x08046D1C: the wall to the player's left as PlayerSensorPairLeft finds it, with the
 *  way it turns put right: none on a flat tile, and turned over when the stage is upside down. */
s32 PlayerSensorPairLeftTurned(struct StagePlayer *p, u8 *rot, s32 *out) {
  s32 result;
  u8 rotLocal;
  s32 outLocal;
  s32 turn;

  if (rot == NULL) rot = &rotLocal;
  if (out == NULL) out = &outLocal;

  result = PlayerSensorPairLeft(p, rot, out);
  turn = *rot;
  if (turn & 1) {
    *rot = 0;
  } else if (UPSIDE_DOWN) {
    s32 upside = -0x80;
    upside -= turn;
    *rot = upside;
  }
  return result;
}

/** PlayerSensorPairRightTurned, 0x08046D68: the wall to the player's right as PlayerSensorPairRight finds it, with
 *  the way it turns put right: none on a flat tile, and turned over when the stage is upside down. */
s32 PlayerSensorPairRightTurned(struct StagePlayer *p, u8 *rot, s32 *out) {
  s32 result;
  u8 rotLocal;
  s32 outLocal;
  s32 turn;

  if (rot == NULL) rot = &rotLocal;
  if (out == NULL) out = &outLocal;

  result = PlayerSensorPairRight(p, rot, out);
  turn = *rot;
  if (turn & 1) {
    *rot = 0;
  } else if (UPSIDE_DOWN) {
    s32 upside = -0x80;
    upside -= turn;
    *rot = upside;
  }
  return result;
}

/** PlayerSensorPairFeet, 0x08046E7C: how far the ground is from the player's feet, whichever way up the stage is. */
s32 PlayerSensorPairFeet(struct StagePlayer *p, u8 *rot, s32 *out) {
  s32 result;

  if (UPSIDE_DOWN) {
    result = PlayerSensorPairUpTurned(p, rot, out);
  } else {
    result = PlayerSensorPairDownTurned(p, rot, out);
  }
  return result;
}

/** PlayerKnucklesAirAction, 0x08048114: Knuckles starts to glide as jump is pressed again in the air: uncurled, his
 *  rise cut, at 3 pixels a frame the way he faces, half that under water. */
void PlayerKnucklesAirAction(struct StagePlayer *p) {
  p->moveState &= ~4;
  SET_BOX(p, 6, 6);
  p->speedAirY += 0x180;
  if (p->speedAirY < 0) p->speedAirY = 0;

  p->speedGroundX = 0x300;
  if (p->moveState & 0x40) p->speedGroundX >>= 1;

  if (p->moveState & 1) {
    p->speedGroundX = -p->speedGroundX;
    p->speedAirX = p->speedGroundX;
    p->charState.knuckles.unk81 = 0x80;
  } else {
    p->speedAirX = p->speedGroundX;
    p->charState.knuckles.unk81 = 0;
  }
  p->unk14 = 0;
  p->charState.knuckles.unk80 = GLIDE_IN_AIR;
}

/** PlayerKnucklesGlidePose, 0x08048184: how Knuckles looks in his glide: straight on, or swimming with his bubbles
 *  under water, and as he turns, by how far round he is. */
void PlayerKnucklesGlidePose(struct StagePlayer *p) {
  u8 turn = p->charState.knuckles.unk81;
  s32 side;

  p->moveState &= ~0x20;
  p->moveState &= ~1;

  side = (s8)turn;
  if ((side & 0x7F) == 0) {
    if (p->moveState & 0x40) {
      p->unk40 = POSE_GLIDE_SWIM;
      CreateSwimmingBubbles(p);
    } else {
      p->unk40 = POSE_GLIDE;
    }
    if (turn == 0x80) p->moveState |= 1;
  } else {
    if (side < 0) turn = -side;
    p->unk40 = gKnucklesGlideTurnPoses[(turn & 0x7F) >> 5];
  }
}

// The glide's stores as the console's compiler wrote them: each in the register the original has its value in, which
// this compiler would choose otherwise. In the Dreamport they're plain stores.
#ifdef MATCHING
/** He falls, the value through r1, as r2 is taken. */
#define GLIDE_FALLS(p, fall)          \
  {                                   \
    register u32 taken asm("r2");     \
    asm("" : "=r"(taken));            \
    (p)->unk3D = fall;                \
    asm("" : : "r"(taken));           \
  }
/** He falls, the value from r8, where it's kept, through r2. */
#define GLIDE_FALLS_LAST(p, fall)     \
  {                                   \
    register u8 *at asm("r0");        \
    register u32 value asm("r2");     \
    at = &(p)->unk3D;                 \
    asm("mov %0, r8" : "=r"(value));  \
    *at = value;                      \
  }
/** On a wall, his turn is 3. */
#define GLIDE_TURN_ON_WALL(p)                                              \
  {                                                                        \
    register u32 value asm("r0");                                          \
    register u8 *at asm("r1");                                             \
    asm("mov %0, #3" : "=r"(value));                                       \
    asm("mov %0, %1" : "=r"(at) : "r"(&(p)->charState.knuckles.unk81));    \
    *at = value;                                                           \
  }
/** He's in the air, with a 2 of its own. */
#define GLIDE_IS_IN_AIR(met)          \
  {                                   \
    u32 before = *(met);              \
    u32 inAir;                        \
    asm("mov %0, #2" : "=r"(inAir));  \
    *(met) = inAir | before;          \
  }
#else
#define GLIDE_FALLS(p, fall) (p)->unk3D = fall
#define GLIDE_FALLS_LAST(p, fall) (p)->unk3D = fall
#define GLIDE_TURN_ON_WALL(p) (p)->charState.knuckles.unk81 = 3
#define GLIDE_IS_IN_AIR(met) *(met) |= GLIDE_IN_AIR
#endif

/** PlayerKnucklesGlide, 0x080481FC: a frame of his glide: on the ground he slides, or runs off on a slope; at a wall
 *  he grabs it, unless it isn't as high as he is, when he falls; and with jump let go he falls, a quarter as fast. */
void PlayerKnucklesGlide(struct StagePlayer *p) {
  s32 far;
  s32 near;
  u8 *met;
  u8 fall;
  u32 two;
#ifdef MATCHING
  register u32 was asm("r1");
#else
  u32 was;
#endif

  PlayerGlideCollision(p);

  met = &p->charState.knuckles.unk80;
#ifdef MATCHING
  asm("" : : "r"(met));
#endif
  was = *met;
  // the original keeps one 2 for the test and for falling
  two = GLIDE_IN_AIR;
  fall = two;
  if (!(two & was)) {
    FACE_SPEED(p);

    if ((u8)((p->unk14 + 32) & -64) != 0) {
      if ((s8)(p->charState.knuckles.unk81 + 64) <= 0) {
        p->moveState |= 1;
      } else {
        p->moveState &= ~1;
      }
      p->speedAirY = 0;
      PlayerGlideLand(p);
      if (p->speedGroundX != 0) {
        p->unk40 = POSE_WALK;
      } else {
        p->unk40 = POSE_STAND;
      }
    } else {
      p->unk3D = AIR_SLIDE;
      p->unk40 = POSE_SLIDE;
      m4aSongNumStart(SE_GRAB);
    }
  } else if (was & GLIDE_WALL) {
    if ((s8)p->charState.knuckles.unk82 < 0) goto wallTooLow;

    if ((s8)(p->charState.knuckles.unk81 + 64) <= 0) {
      p->moveState |= 1;
      near = PlayerSensorPairLeftTurned(p, NULL, &far);
      if (near != far) goto wallTooLow;
      if (near != 0) {
        if (UPSIDE_DOWN) {
          s32 x, y;

          y = (p->y >> 8) - 1;
          y -= p->unkF;
          x = (p->x >> 8) - 1;
          x -= p->unkE;
          if (PlayerSensorCast(y, x, p->unk27, -8, NULL, CODE(GetTileHeightAndRotation)) < 0) {
            GLIDE_FALLS(p, fall);
            goto falls;
          }
        } else {
          s32 x, y;

          y = (p->y >> 8) + 1;
          y += p->unkF;
          x = (p->x >> 8) - 1;
          x -= p->unkE;
          if (PlayerSensorCast(y, x, p->unk27, 8, NULL, CODE(GetTileHeightAndRotation)) < 0) goto wallTooLow;
        }
        p->x -= near << 8;
      }
    } else {
      p->moveState &= ~1;
      near = PlayerSensorPairRightTurned(p, NULL, &far);
      if (near != far) {
        GLIDE_FALLS(p, fall);
        goto falls;
      }
      if (near != 0) {
        if (!UPSIDE_DOWN) {
          s32 x, y;

          y = (p->y >> 8) + 1;
          y += p->unkF;
          x = (p->x >> 8) + 1;
          x += p->unkE;
          if (PlayerSensorCast(y, x, p->unk27, 8, NULL, CODE(GetTileHeightAndRotation)) < 0) goto wallTooLow;
        }
        p->x += near << 8;
      }
    }

    p->speedGroundX = 0;
    p->speedAirX = 0;
    p->speedAirY = 0;
    p->unk3D = AIR_CLIMB;
    GLIDE_TURN_ON_WALL(p);
    p->unk40 = POSE_WALL_GRAB;
    return;

  wallTooLow:
    GLIDE_FALLS_LAST(p, fall);
  falls:
    p->unk40 = POSE_GLIDE_FALL;
    SET_BOX(p, 6, 14);
    GLIDE_IS_IN_AIR(met);
  } else if (!(p->unk38 & JUMP_BUTTON)) {
    GLIDE_FALLS(p, fall);
    p->unk40 = POSE_GLIDE_FALL;
    FACE_SPEED(p);
    p->speedAirX >>= 2;
    SET_BOX(p, 6, 14);
  } else {
    PlayerKnucklesGlidePose(p);
  }
}

/** PlayerKnucklesGlideFall, 0x08048498: he falls out of his glide, and stops where he lands, held there for 15 frames
 *  on level ground. */
void PlayerKnucklesGlideFall(struct StagePlayer *p) {
  PlayerAirGravity(p);
  PlayerApplyGravity(p);
  PlayerGlideCollision(p);

  if (!(p->charState.knuckles.unk80 & GLIDE_IN_AIR)) {
    p->speedGroundX = 0;
    p->speedAirX = 0;
    p->speedAirY = 0;
    SET_BOX(p, 6, 14);
    PlayerGlideLand(p);
    if (((p->unk14 + 32) & 0xC0) == 0) {
      p->unk1A = 15;
      p->unk40 = POSE_GLIDE_FALL_LANDED;
    }
  }
}

/** PlayerKnucklesSlideOn, 0x080484F0: a frame of his slide on his front, its dust every fourth: he keeps to the
 *  ground if it's within 12 pixels, and falls off its end. */
void PlayerKnucklesSlideOn(struct StagePlayer *p) {
  u8 rot;
  s32 out;
  s32 down;

  if ((gStageTime & 3) == 0) {
    down = p->unkF;
    if (UPSIDE_DOWN) down = -down;
    CreateBrakingDustEffect(p->x >> 8, (p->y >> 8) + down);
  }

  PlayerGlideCollision(p);

  down = PlayerSensorPairFeet(p, &rot, &out);
  if (down < 12) {
    if (UPSIDE_DOWN) down = -down;
    p->y += down << 8;
    p->unk14 = rot;
  } else if (!(p->moveState & 8)) {
    p->unk3D = AIR_FALL;
    STAND_UP(p);
#ifdef MATCHING
    {
      // a 2 of its own, as the console's compiler wrote it, where this one would keep the one stored above
      u8 *met = &p->charState.knuckles.unk80;
      u32 before = *met;
      u32 inAir;
      asm("mov %0, #2" : "=r"(inAir));
      *met = inAir | before;
    }
#else
    p->charState.knuckles.unk80 |= GLIDE_IN_AIR;
#endif
  }
}

/** PlayerKnucklesSlide, 0x08048598: he slides on while jump is held, slower by 24 a frame, and gets up once it's let
 *  go or he has stopped. */
void PlayerKnucklesSlide(struct StagePlayer *p) {
  s32 up;

  if (p->unk38 & JUMP_BUTTON) {
    if (p->speedAirX <= 0) {
      p->speedAirX += 24;
      if (p->speedAirX < 0) {
        PlayerKnucklesSlideOn(p);
        return;
      }
    } else {
      p->speedAirX -= 24;
      if (p->speedAirX > 0) {
        PlayerKnucklesSlideOn(p);
        return;
      }
    }
  }

  p->speedGroundX = 0;
  p->speedAirX = 0;
  p->speedAirY = 0;
  up = p->unkF - 14;
  if (UPSIDE_DOWN) up = -up;
  p->y += up << 8;
  PlayerGlideLand(p);
  p->unk1A = 15;
  p->unk40 = POSE_SLIDE_END;
}

/** PlayerKnucklesWallSensor, 0x0804861C: how far the wall he holds is from him, and he turns as it does. */
s32 PlayerKnucklesWallSensor(struct StagePlayer *p) {
  u8 rot;
  s32 result;

  if (p->moveState & 1) {
    s32 x, y;

    x = (p->x >> 8) - 2;
    x -= p->unkE;
    y = p->y >> 8;
    result = PlayerSensorCast(x, y, p->unk27, -8, &rot, CODE(GetTileWidthAndRotation));
    if (rot & 1) {
      p->unk14 = 0x40;
    } else {
      p->unk14 = rot;
    }
  } else {
    s32 x, y;

    x = (p->x >> 8) + 2;
    x += p->unkE;
    y = p->y >> 8;
    result = PlayerSensorCast(x, y, p->unk27, 8, &rot, CODE(GetTileWidthAndRotation));
    if (!(rot & 1)) {
      p->unk14 = rot;
    } else {
      p->unk14 = 0xC0;
    }
  }
  return result;
}

/** PlayerKnucklesClimb, 0x080486B4: a frame on a wall: up and down it climbs, slower under water and twice as fast in
 *  the state's bit 13, over its top and off at its foot, and jump leaps off it the other way. */
void PlayerKnucklesClimb(struct StagePlayer *p) {
  u8 rot;
  s32 near;
  s32 at;
  s32 speed;

  if ((s8)p->charState.knuckles.unk82 < 0) goto fall;
  if (p->moveState & 8) goto fall;

  p->speedGroundX = 0;
  p->speedAirX = 0;
  p->speedAirY = 0;
  if ((s8)p->unk40 != POSE_WALL_GRAB) p->unk40 = POSE_WALL_HOLD;

  if (p->unk38 & DPAD_UP) {
    at = p->unkF << 8;
    if (UPSIDE_DOWN) at = -at;
    p->y -= at;
    near = PlayerKnucklesWallSensor(p);
    p->y += at;

    if (near > 2) goto over;
    if (near < 0) goto jump;

    at = 9 << 8;
    if (UPSIDE_DOWN) at = -at;
    p->y -= at;
    near = PlayerSensorPairUpTurned(p, &rot, NULL);
    p->y += at;

    if (near < 0) {
      p->unk40 = POSE_CLIMB_UP;
      p->y -= near << 8;
    } else {
      p->unk40 = POSE_CLIMB_UP;
      speed = 0xC0;
      if (p->moveState & 0x40) speed = 0x80;
      if (p->moveState & 0x2000) speed <<= 1;
      p->speedAirY = -speed;
    }
    PlayerUpdateAirTimer(p);
  } else if (p->unk38 & DPAD_DOWN) {
    at = p->unkF << 8;
    if (UPSIDE_DOWN) at = -at;
    p->y += at;
    near = PlayerKnucklesWallSensor(p);
    p->y -= at;
    if (near > 0) goto fall;

    near = PlayerSensorPairDownTurned(p, &rot, NULL);
    if (near < 0) {
      p->y += near << 8;
      p->unk14 = rot;
      p->speedGroundX = 0;
      p->speedAirX = 0;
      p->speedAirY = 0;
      PlayerGlideLand(p);
      p->unk40 = POSE_GLIDE_FALL;
      return;
    }
    p->unk40 = POSE_CLIMB_DOWN;
    speed = 0xC0;
    if (p->moveState & 0x40) speed = 0x80;
    if (p->moveState & 0x2000) speed <<= 1;
    p->speedAirY = speed;
    PlayerUpdateAirTimer(p);
  } else {
    near = PlayerKnucklesWallSensor(p);
    if (near > 0) goto fall;
  }

  near = 1;
  if (!(p->unk38 & (DPAD_UP | DPAD_DOWN))) {
    near = PlayerSensorPairDownTurned(p, &rot, NULL);
    if (near < 0) {
      p->y += near << 8;
      p->unk14 = rot;
      p->speedGroundX = 0;
      p->speedAirX = 0;
      p->speedAirY = 0;
      PlayerGlideLand(p);
      p->unk40 = POSE_GLIDE_FALL;
      return;
    }
  }
  if (near != 0) {
    if (--p->charState.knuckles.unk81 == 0) p->charState.knuckles.unk81 = 3;
  }

jump:
  if (p->unk3A & JUMP_BUTTON) {
    p->speedAirY = -0x2A0;
    p->speedAirX = 0x300;
    p->moveState ^= 1;
    if (p->moveState & 1) p->speedAirX = -p->speedAirX;
    p->moveState |= 4;
    p->moveState |= 2;
    p->moveState |= 0x100;
    SET_BOX(p, 6, 9);
#ifdef MATCHING
    {
      // the 0 made before the pose, as the console's compiler wrote it
      register u32 jump asm("r1") = AIR_JUMP;
      p->unk40 = POSE_JUMP;
      p->unk3D = jump;
    }
#else
    p->unk40 = POSE_JUMP;
    p->unk3D = AIR_JUMP;
#endif
  }
  return;

fall:
  p->unk3D = AIR_FALL;
  SET_BOX(p, 6, 14);
  p->unk40 = POSE_GLIDE_FALL;
  return;

over:
  p->unk40 = POSE_CLIMB_OVER;
  if (UPSIDE_DOWN) {
    p->y += p->unkF << 8;
  } else {
    p->y -= p->unkF << 8;
  }
  p->unk3D = AIR_CLIMB_OVER;
  p->charState.knuckles.unk81 = 0;
}

/** PlayerKnucklesGlideSpeed, 0x0804894C: the speed of his glide: quicker up to 3 pixels a frame, slowly on from there
 *  while he goes straight, slowed under water, round as he turns left or right, and falling at half a pixel. The
 *  camera's look up or down eases back. */
void PlayerKnucklesGlideSpeed(struct StagePlayer *p) {
  s32 speed = p->speedGroundX;
  s8 turn;

  if (speed < 0) speed = -speed;
  turn = p->charState.knuckles.unk81;

  if ((s8)p->unk3D == AIR_GLIDE) {
    if (speed < 0x300) {
      speed += 6;
    } else if (speed < 0x1200 && (turn & 0x7F) == 0) {
      speed += 3;
      if (p->moveState & 0x2000) speed += 6;
    }

    if (p->moveState & 0x40) {
      s32 most = 0x300;

      if (speed > most) {
        speed -= 9;
        if (p->moveState & 0x2000) speed -= 3;
        if (speed < most) speed = most;
      }
    }

    if ((s8)(p->charState.knuckles.unk81 + 64) <= 0) {
      p->speedGroundX = -speed;
    } else {
      p->speedGroundX = speed;
    }

    if (p->unk38 & DPAD_LEFT) {
      if ((u8)turn != 0x80) {
        if (turn < 0) turn = -turn;
        turn += 2;
      }
    } else if (p->unk38 & DPAD_RIGHT) {
      if (turn != 0) {
        if (turn > 0) turn = -turn;
        turn += 2;
      }
    } else if ((turn & 0x7F) != 0) {
      turn += 2;
    }
    p->charState.knuckles.unk81 = turn;

    {
      u32 angle = (u8)turn;

#ifdef MATCHING
      // the original narrows the angle again here, which this compiler would leave out
      asm("" : "=r"(angle) : "0"(angle));
#endif
      p->speedAirX = ((gSineTable[(u8)angle * 4 + 256] >> 6) * speed) >> 8;
    }
    if (p->speedAirY < 0x80) {
      p->speedAirY += 24;
    } else {
      p->speedAirY -= 24;
    }
  }

  if (gStageCamera.unk22 > 0) {
    gStageCamera.unk22 -= 2;
  } else if (gStageCamera.unk22 < 0) {
    gStageCamera.unk22 += 4;
  }
}

/** PlayerKnucklesPunch, 0x08048AA8: the attack button starts his punch, 3 pixels a frame faster the way he faces,
 *  unless he revs a spin dash, pushes or stands on a wall or a ceiling. Gives whether it did. */
bool32 PlayerKnucklesPunch(struct StagePlayer *p) {
  s32 speed;

#ifndef MATCHING
  TIME(0x08048AA8, 0x08048AB4, (p->moveState & 0x400) ? 0x08048AD5u : 0x08048AB7u, IW);
  if (!(p->moveState & 0x400)) {
    TIME(0x08048AB6, 0x08048ABE, (s8)(p->unk14 + 64) <= 0 ? 0x08048AD5u : 0x08048AC1u, IW);
    if ((s8)(p->unk14 + 64) > 0) {
      TIME(0x08048AC0, 0x08048AC6, (p->moveState & 0x20) ? 0x08048AD5u : 0x08048AC9u);
      if (!(p->moveState & 0x20)) {
        TIME(0x08048AC8, 0x08048AD2, (p->unk3A & ATTACK_BUTTON) ? 0x08048ADDu : 0x08048AD5u, IW, IW);
      }
    }
  }
#endif
  if ((p->moveState & 0x400) || (s8)(p->unk14 + 64) <= 0 || (p->moveState & 0x20) || !(p->unk3A & ATTACK_BUTTON)) {
    TIME(0x08048AD4, 0x08048AD6, 0x08048B03u);
    TIME(0x08048B02, 0x08048B02, BACK);
    return FALSE;
  }

  TIME(0x08048ADC, 0x08048AE6, (p->moveState & 1) ? 0x08048AE9u : 0x08048AEBu);
#ifndef MATCHING
  if (p->moveState & 1) TIME(0x08048AE8, 0x08048AE8, 0x08048AEBu);
#endif
  speed = 0x300;
  if (p->moveState & 1) speed = -speed;
  p->speedGroundX += speed;
  p->unk3E++;
  p->unk40 = POSE_PUNCH;
  TIME(0x08048AEA, 0x08048B00, 0x08048B03u, IW, IW, IW, IW, IW);
  TIME(0x08048B02, 0x08048B02, BACK);
  return TRUE;
}

/** PlayerKnucklesUppercut, 0x08048B04: the uppercut after his two punches: up off the ground and on the way he faces,
 *  less far up under water, in its flame. With no room over him he only stands. Gives whether he left the ground. */
bool32 PlayerKnucklesUppercut(struct StagePlayer *p) {
  u8 rot = p->unk14;
  s32 speed;

  if (UPSIDE_DOWN) {
    rot += 64;
    rot = -rot;
    rot -= 64;
  }

  if (PlayerCastCeilingSensor(rot + 128, p) < 4) {
    PlayerLand(p);
    return FALSE;
  }

  p->moveState |= 2;
  p->moveState &= ~0x1000020;
  p->moveState &= ~0x800;

  if (p->moveState & 0x40) {
    speed = 0x100;
  } else {
    speed = 0x200;
  }
  rot = p->unk14 - 64;
  p->speedAirX += (speed * (gSineTable[rot * 4 + 256] >> 6)) >> 8;
  p->speedAirY += (speed * (gSineTable[rot * 4] >> 6)) >> 8;

  if (p->moveState & 1) {
    speed = -0x200;
  } else {
    speed = 0x200;
  }
  rot += 64;
  p->speedAirX += (speed * (gSineTable[rot * 4 + 256] >> 6)) >> 8;
  p->speedAirY += (speed * (gSineTable[rot * 4] >> 6)) >> 8;

  p->unk40 = POSE_UPPERCUT;
  CreateUppercutFlame(p);
  return TRUE;
}

/** PlayerKnucklesAttack, 0x08048C08: his punches by how far into them he is, a press during one kept for the next.
 *  Gives how far into them he is, 0 when he isn't. */
s32 PlayerKnucklesAttack(struct StagePlayer *p) {
#ifndef MATCHING
  s32 punch = (s8)p->unk3E;

  TIME(0x08048C08, 0x08048C16, punch == 1 ? 0x08048C39u : 0x08048C19u, IW);
  if (punch > 1) {
    TIME(0x08048C18, 0x08048C1A, 0x08048C23u);
    TIME(0x08048C22, 0x08048C24, punch == 2 ? 0x08048C51u : 0x08048C27u);
    if (punch != 2) TIME(0x08048C26, 0x08048C28, punch == 3 ? 0x08048C6Du : 0x08048C2Bu);
    if (punch > 3) TIME(0x08048C2A, 0x08048C2A, 0x08048C75u);
  } else if (punch < 1) {
    TIME(0x08048C18, 0x08048C1A, 0x08048C1Du);
    TIME(0x08048C1C, 0x08048C1E, punch == 0 ? 0x08048C2Du : 0x08048C21u);
    if (punch < 0) TIME(0x08048C20, 0x08048C20, 0x08048C75u);
  }
#endif
  switch ((s8)p->unk3E) {
    case 0:
      TIME(0x08048C2C, 0x08048C30, 0x08048AA9u);
      PlayerKnucklesPunch(p);
      TIME(0x08048C32, 0x08048C36, 0x08048C77u, IW);
      TIME(0x08048C76, 0x08048C7A, BACK);
      return (s8)p->unk3E;
    case 1:
      TIME(0x08048C38, 0x08048C42, (p->unk3A & ATTACK_BUTTON) ? 0x08048C45u : 0x08048C33u, IW, IW);
      if (p->unk3A & ATTACK_BUTTON) {
        p->unk3F = 1;
        TIME(0x08048C44, 0x08048C4A, 0x08048C33u, IW);
      }
      TIME(0x08048C32, 0x08048C36, 0x08048C77u, IW);
      TIME(0x08048C76, 0x08048C7A, BACK);
      return (s8)p->unk3E;
    case 2:
      TIME(0x08048C50, 0x08048C5A, (p->unk3A & ATTACK_BUTTON) ? 0x08048C5Du : 0x08048C33u, IW, IW);
      if (p->unk3A & ATTACK_BUTTON) {
        p->unk3F = 1;
        TIME(0x08048C5C, 0x08048C64, 0x08048C33u, IW);
      }
      TIME(0x08048C32, 0x08048C36, 0x08048C77u, IW);
      TIME(0x08048C76, 0x08048C7A, BACK);
      return (s8)p->unk3E;
    case 3:
      TIME(0x08048C6C, 0x08048C70, 0x08048B05u);
      PlayerKnucklesUppercut(p);
      TIME(0x08048C72, 0x08048C72, 0x08048C33u);
      TIME(0x08048C32, 0x08048C36, 0x08048C77u, IW);
      TIME(0x08048C76, 0x08048C7A, BACK);
      return (s8)p->unk3E;
  }
  TIME(0x08048C74, 0x08048C74, 0x08048C77u);
  TIME(0x08048C76, 0x08048C7A, BACK);
  return 0;
}

/** PlayerKnucklesGroundMove, 0x08048C7C: his step on the ground: running, or in his punches, his run easing off by 96
 *  a frame and the walls stopping him. In a game of mode 6 he has no punches. */
void PlayerKnucklesGroundMove(struct StagePlayer *p) {
  TIME(0x08048C7C, 0x08048C8A, (s8)p->unk3E != 0 ? 0x08048CDDu : 0x08048C8Du, IW);
  if ((s8)p->unk3E == 0) {
    TIME(0x08048C8C, 0x08048C92, gGameMode == 6 ? 0x08048C9Fu : 0x08048C95u, IW);
#ifndef MATCHING
    if (gGameMode != 6) TIME(0x08048C94, 0x08048C98, 0x08048C09u);
#endif
    if (gGameMode == 6 || PlayerKnucklesAttack(p) == 0) {
#ifndef MATCHING
      if (gGameMode != 6) TIME(0x08048C9A, 0x08048C9C, 0x08048C9Fu);
#endif
      TIME(0x08048C9E, 0x08048CA2, 0x08044071u);
      if (PlayerCheckJump(p)) {
        TIME(0x08048CA4, 0x08048CA6, 0x08048D3Bu);
        TIME(0x08048D3A, 0x08048D3E, BACK);
        return;
      }
      TIME(0x08048CA4, 0x08048CA6, 0x08048CA9u);
      TIME(0x08048CA8, 0x08048CAC, 0x0804421Du);
      if (PlayerCheckCrouchOrRoll(p)) {
        TIME(0x08048CAE, 0x08048CB0, 0x08048D3Bu);
        TIME(0x08048D3A, 0x08048D3E, BACK);
        return;
      }
      TIME(0x08048CAE, 0x08048CB0, 0x08048CB3u);
      TIME(0x08048CB2, 0x08048CB6, 0x08046F79u);
      PlayerApplySlopeForce(p);
      TIME(0x08048CB8, 0x08048CBC, 0x08044F49u);
      PlayerGroundAccel(p);
    }
#ifndef MATCHING
    else {
      TIME(0x08048C9A, 0x08048C9C, 0x08048CBFu);
    }
#endif
    TIME(0x08048CBE, 0x08048CC2, 0x08043E8Du);
    PlayerClampToStageBounds(p);
    TIME(0x08048CC4, 0x08048CC8, 0x080470B5u);
    PlayerUpdatePosition(p);
    TIME(0x08048CCA, 0x08048CCE, 0x0804386Du);
    PlayerFloorCollision(p);
    TIME(0x08048CD0, 0x08048CD4, 0x080471A1u);
    PlayerCheckSlopeFall(p);
    TIME(0x08048CD6, 0x08048CD6, 0x08048D3Bu);
  } else {
    TIME(0x08048CDC, 0x08048CE0, 0x08046F79u);
    PlayerApplySlopeForce(p);
    TIME(0x08048CE2, 0x08048CE8, gGameMode == 6 ? 0x08048D23u : 0x08048CEBu, IW);
#ifndef MATCHING
    if (gGameMode != 6) TIME(0x08048CEA, 0x08048CEE, 0x08048C09u);
#endif
    if (gGameMode != 6 && PlayerKnucklesAttack(p) != 3) {
      s32 speed = p->speedGroundX;

      TIME(0x08048CF0, 0x08048CF2, 0x08048CF5u);
      TIME(0x08048CF4, 0x08048CFA, speed > 0 ? 0x08048CFDu : 0x08048D09u, IW);
      if (speed > 0) {
        speed -= 96;
        TIME(0x08048CFC, 0x08048D00, speed < 0 ? 0x08048D03u : 0x08048D15u);
#ifndef MATCHING
        if (speed < 0) TIME(0x08048D02, 0x08048D02, 0x08048D13u);
        if (speed < 0) TIME(0x08048D12, 0x08048D12, 0x08048D15u);
#endif
        if (speed < 0) speed = 0;
        p->speedGroundX = speed;
        TIME(0x08048D14, 0x08048D14, 0x08048D17u, IW);
      } else if (speed < 0) {
        speed += 96;
        TIME(0x08048D08, 0x08048D0A, 0x08048D0Du);
        TIME(0x08048D0C, 0x08048D10, speed > 0 ? 0x08048D13u : 0x08048D15u);
#ifndef MATCHING
        if (speed > 0) TIME(0x08048D12, 0x08048D12, 0x08048D15u);
#endif
        if (speed > 0) speed = 0;
        p->speedGroundX = speed;
        TIME(0x08048D14, 0x08048D14, 0x08048D17u, IW);
      }
#ifndef MATCHING
      else {
        TIME(0x08048D08, 0x08048D0A, 0x08048D17u);
      }
#endif
      TIME(0x08048D16, 0x08048D1A, 0x08047079u);
      PlayerSetSpeedFromGround(p);
      TIME(0x08048D1C, 0x08048D20, 0x08043D0Du);
      PlayerGroundCollisionWall(p);
    }
#ifndef MATCHING
    else if (gGameMode != 6) {
      TIME(0x08048CF0, 0x08048CF2, 0x08048D23u);
    }
#endif
    TIME(0x08048D22, 0x08048D26, 0x08043E8Du);
    PlayerClampToStageBounds(p);
    TIME(0x08048D28, 0x08048D2C, 0x080470B5u);
    PlayerUpdatePosition(p);
    TIME(0x08048D2E, 0x08048D32, 0x0804386Du);
    PlayerFloorCollision(p);
    TIME(0x08048D34, 0x08048D38, 0x080471A1u);
    PlayerCheckSlopeFall(p);
  }
  TIME(0x08048D3A, 0x08048D3E, BACK);
}

/** PlayerKnucklesFloat, 0x08048D40: a frame of his float: up to the water's surface and held there, his air back to
 *  full and the drowning music stopped, looking up as up is held, and down dives. */
void PlayerKnucklesFloat(struct StagePlayer *p) {
  struct StageWater *water = &gStageWater;

  if (p->unk38 & DPAD_DOWN) {
    p->unk40 = POSE_SURFACE_DIVE;
    p->unk3D = AIR_JUMP;
    return;
  }

  if (p->moveState & 0x40) {
    p->speedAirY -= 24;
    p->speedAirY = p->speedAirY < -0x100 ? -0x100 : p->speedAirY;
  }

  if ((p->y >> 8) - 4 < water->currentWaterLevel) {
    p->y = (water->currentWaterLevel + 4) << 8;
    p->speedAirY = 0;
    p->moveState |= 0x40;
    p->unk5B = 60;
    p->unk5A = 30;
    m4aSongNumStop(SONG_DROWNING);
  }

  if (p->unk38 & DPAD_UP) {
    p->unk40 = POSE_FLOAT_LOOK_UP;
    PlayerLookUp(p);
  } else {
    PlayerUpdateAirInput(p);
    PlayerUpdateAirTimer(p);
    if ((s8)p->unk40 != POSE_FLOAT) CreateFloatSplash(p);
    p->unk40 = POSE_FLOAT;
  }
}

/** PlayerKnucklesAirMove, 0x08048E00: his step in the air, uncurled, by what he does there: falling, gliding,
 *  sliding, on a wall, or floating, which he comes to as he falls under water. */
void PlayerKnucklesAirMove(struct StagePlayer *p) {
  TIME(0x08048E00, 0x08048E0E, (s8)p->unk3D != AIR_JUMP ? 0x08048EC9u : 0x08048E11u, IW);
#ifndef MATCHING
  if ((s8)p->unk3D != AIR_JUMP) TIME(0x08048EC8, 0x08048ECA, (s8)p->unk3D < AIR_FLOAT ? 0x08048ECDu : 0x08048F85u);
#endif
  if ((s8)p->unk3D == AIR_JUMP) {
    TIME(0x08048E10, 0x08048E14, 0x08047239u);
    PlayerUpdateAirInput(p);
    TIME(0x08048E16, 0x08048E1A, 0x0804724Du);
    PlayerUpdateAirTimer(p);
    TIME(0x08048E1C, 0x08048E28, (s8)p->unk3E != 0 ? 0x08048E71u : 0x08048E2Bu, IW);
    if ((s8)p->unk3E == 0) {
      TIME(0x08048E2A, 0x08048E2E, 0x0804463Du);
      PlayerAirControl(p);
      FLOAT_IF_IN_WATER(p, 0x08048E30u, 0x08048E64u);
      TIME(0x08048E68, 0x08048E6C, 0x0804456Du);
      PlayerAirGravity(p);
      TIME(0x08048E6E, 0x08048E6E, 0x08048EA9u);
    } else {
      FLOAT_IF_IN_WATER(p, 0x08048E70u, 0x08048EA4u);
    }
    TIME(0x08048EA8, 0x08048EAC, 0x08043E8Du);
    PlayerClampToStageBounds(p);
    TIME(0x08048EAE, 0x08048EB2, 0x080470B5u);
    PlayerUpdatePosition(p);
    TIME(0x08048EB4, 0x08048EB8, 0x08047101u);
    PlayerApplyGravity(p);
    TIME(0x08048EBA, 0x08048EBE, 0x080471F1u);
    PlayerUpdateAirRotation(p);
    TIME(0x08048EC0, 0x08048EC4, 0x08042E09u);
    PlayerAirCollision(p);
    TIME(0x08048EC6, 0x08048EC6, 0x08048FC7u);
  } else if ((s8)p->unk3D < AIR_FLOAT) {
    TIME(0x08048ECC, 0x08048ED0, 0x08047239u);
    PlayerUpdateAirInput(p);
    TIME(0x08048ED2, 0x08048ED6, 0x0804724Du);
    PlayerUpdateAirTimer(p);
    TIME(0x08048ED8, 0x08048EDE, (s8)p->unk3D != AIR_FALL ? 0x08048F19u : 0x08048EE1u, IW);
    if ((s8)p->unk3D == AIR_FALL) {
      FLOAT_IF_IN_WATER(p, 0x08048EE0u, 0x08048F14u);
    }
    TIME(0x08048F18, 0x08048F1C, 0x0804894Du);
    PlayerKnucklesGlideSpeed(p);
    TIME(0x08048F1E, 0x08048F22, 0x08043E8Du);
    PlayerClampToStageBounds(p);
    TIME(0x08048F24, 0x08048F28, 0x080470B5u);
    PlayerUpdatePosition(p);
#ifndef MATCHING
    TIME(0x08048F2A, 0x08048F36, (u8)p->unk3D > 6 ? 0x08048FC7u : 0x08048F39u, IW);
    if ((u8)p->unk3D <= 6) {
      static const u32 cases[] = { 0x08048FC7, 0x08048F65, 0x08048F6D, 0x08048F75, 0x08048F7D, 0x08048FC7, 0x08048FC7 };
      TIME(0x08048F38, 0x08048F40, cases[(u8)p->unk3D], ROM);
    }
#endif
    switch ((s8)p->unk3D) {
      case AIR_JUMP:
        break;
      case AIR_GLIDE:
        TIME(0x08048F64, 0x08048F68, 0x080481FDu);
        PlayerKnucklesGlide(p);
        TIME(0x08048F6A, 0x08048F6A, 0x08048FC7u);
        break;
      case AIR_FALL:
        TIME(0x08048F6C, 0x08048F70, 0x08048499u);
        PlayerKnucklesGlideFall(p);
        TIME(0x08048F72, 0x08048F72, 0x08048FC7u);
        break;
      case AIR_SLIDE:
        TIME(0x08048F74, 0x08048F78, 0x08048599u);
        PlayerKnucklesSlide(p);
        TIME(0x08048F7A, 0x08048F7A, 0x08048FC7u);
        break;
      case AIR_CLIMB:
        TIME(0x08048F7C, 0x08048F80, 0x080486B5u);
        PlayerKnucklesClimb(p);
        TIME(0x08048F82, 0x08048F82, 0x08048FC7u);
        break;
      case AIR_CLIMB_OVER:
        break;
      case 6:
        break;
    }
  } else {
    TIME(0x08048F84, 0x08048F88, 0x0804421Du);
    if (PlayerCheckCrouchOrRoll(p)) {
      p->speedAirY >>= 1;
      p->unk3D = AIR_JUMP;
      TIME(0x08048F8A, 0x08048F8C, 0x08048F8Fu);
      TIME(0x08048F8E, 0x08048F9A, 0x08048FC7u, IW, IW, IW);
    } else {
      TIME(0x08048F8A, 0x08048F8C, 0x08048F9Du);
      TIME(0x08048F9C, 0x08048FA0, 0x0804456Du);
      PlayerAirGravity(p);
      TIME(0x08048FA2, 0x08048FA6, 0x08043E8Du);
      PlayerClampToStageBounds(p);
      TIME(0x08048FA8, 0x08048FAC, 0x080470B5u);
      PlayerUpdatePosition(p);
      TIME(0x08048FAE, 0x08048FB2, 0x08048D41u);
      PlayerKnucklesFloat(p);
      TIME(0x08048FB4, 0x08048FB8, 0x08047101u);
      PlayerApplyGravity(p);
      TIME(0x08048FBA, 0x08048FBE, 0x080471F1u);
      PlayerUpdateAirRotation(p);
      TIME(0x08048FC0, 0x08048FC4, 0x08042E09u);
      PlayerAirCollision(p);
    }
  }
  TIME(0x08048FC6, 0x08048FCA, BACK);
}

/** PlayerKnucklesMove, 0x08048FCC: a frame of Knuckles's movement by whether he's in the air and whether he's curled
 *  up: on the ground, in the air, rolling, and jumping, out of which he comes to float under water. */
void PlayerKnucklesMove(struct StagePlayer *p) {
#ifndef MATCHING
  u32 step = p->moveState & 6;

  TIME(0x08048FCC, 0x08048FD8, step == 2 ? 0x08048FF7u : 0x08048FDBu, IW);
  if (step == 0) {
    TIME(0x08048FDA, 0x08048FDC, 0x08048FDFu);
    TIME(0x08048FDE, 0x08048FE0, 0x08048FEFu);
  } else if (step != 2) {
    TIME(0x08048FDA, 0x08048FDC, 0x08048FE5u);
    TIME(0x08048FE4, 0x08048FE6, step == 4 ? 0x08048FFFu : 0x08048FE9u);
    if (step == 6) TIME(0x08048FE8, 0x08048FEA, 0x0804903Bu);
  }
#endif
  switch (p->moveState & 6) {
    case 0:
      TIME(0x08048FEE, 0x08048FF2, 0x08048C7Du);
      PlayerKnucklesGroundMove(p);
      TIME(0x08048FF4, 0x08048FF4, 0x080490ADu);
      break;
    case 2:
      TIME(0x08048FF6, 0x08048FFA, 0x08048E01u);
      PlayerKnucklesAirMove(p);
      TIME(0x08048FFC, 0x08048FFC, 0x080490ADu);
      break;
    case 4:
      TIME(0x08048FFE, 0x08049002, 0x08047239u);
      PlayerUpdateAirInput(p);
      TIME(0x08049004, 0x08049008, 0x0804724Du);
      PlayerUpdateAirTimer(p);
      TIME(0x0804900A, 0x0804900E, 0x0804421Du);
      if (PlayerCheckCrouchOrRoll(p)) {
        TIME(0x08049010, 0x08049012, 0x080490ADu);
        break;
      }
      TIME(0x08049010, 0x08049012, 0x08049015u);
      TIME(0x08049014, 0x08049018, 0x08046FE5u);
      PlayerRollSlopeForce(p);
      TIME(0x0804901A, 0x0804901E, 0x08043DA9u);
      PlayerRollDecel(p);
      TIME(0x08049020, 0x08049024, 0x08043E8Du);
      PlayerClampToStageBounds(p);
      TIME(0x08049026, 0x0804902A, 0x080470B5u);
      PlayerUpdatePosition(p);
      TIME(0x0804902C, 0x08049030, 0x0804386Du);
      PlayerFloorCollision(p);
      TIME(0x08049032, 0x08049036, 0x080471A1u);
      PlayerCheckSlopeFall(p);
      TIME(0x08049038, 0x08049038, 0x080490ADu);
      break;
    case 6:
      TIME(0x0804903A, 0x0804903E, 0x08047239u);
      PlayerUpdateAirInput(p);
      TIME(0x08049040, 0x08049044, 0x0804724Du);
      PlayerUpdateAirTimer(p);
      TIME(0x08049046, 0x0804904A, 0x0804463Du);
      PlayerAirControl(p);
      FLOAT_IF_IN_WATER(p, 0x0804904Cu, 0x08049084u);
      TIME(0x08049088, 0x0804908C, 0x0804456Du);
      PlayerAirGravity(p);
      TIME(0x0804908E, 0x08049092, 0x08043E8Du);
      PlayerClampToStageBounds(p);
      TIME(0x08049094, 0x08049098, 0x080470B5u);
      PlayerUpdatePosition(p);
      TIME(0x0804909A, 0x0804909E, 0x08047101u);
      PlayerApplyGravity(p);
      TIME(0x080490A0, 0x080490A4, 0x080471F1u);
      PlayerUpdateAirRotation(p);
      TIME(0x080490A6, 0x080490AA, 0x08042E09u);
      PlayerAirCollision(p);
      break;
  }
  TIME(0x080490AC, 0x080490B0, BACK);
}
