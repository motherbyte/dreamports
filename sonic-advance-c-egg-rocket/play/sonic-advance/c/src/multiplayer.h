// What the screens and the round of a multiplayer game share: the packets the linked consoles send each frame, what
// they tell each other in them, and each player as another console sees them.
#ifndef MULTIPLAYER_H
#define MULTIPLAYER_H
#include "core.h"
#include "multi_sio.h"
#include "sprite.h"
#include "task.h"

#define MAX_PLAYERS 4

// a register of the console's read as a word
#ifndef REG_READ32
#ifndef REG_READ32
#ifdef MATCHING
#define REG_READ32(at) (*(vu32 *)(0x04000000 + (at)))
#else
#define REG_READ32(at) ((u32)REG_READ16(at) | (u32)REG_READ16((at) + 2) << 16)
#endif
#endif
#endif
/** This console's place on the link, 0 to 3, as its serial port says it. */
#define SIO_ID() ((REG_READ32(REG_SIOCNT) << 26) >> 30)
// gMultiSioStatusFlags
#define SIO_RECEIVED(id) (1 << (id))
#define SIO_CONNECTED(id) (0x100 << (id))
#define SIO_PARENT 0x80

/** A packet of a menu's: what it is, with its number, and its value. */
struct SioMenuPacket {
  /* 0x00 */ u16 kind;
  /* 0x02 */ u8 value;
  /* 0x03 */ u8 unk3;
  /* 0x04 */ u16 unk4;
  /* 0x06 */ u16 unk6;
  /* 0x08 */ u16 unk8[3];
  /* 0x0E */ u8 unkE;
  /* 0x0F */ u8 unkF;
  /* 0x10 */ u32 unk10;
};

/** The same with a word at 0x04: who the player is. */
struct SioIdPacket {
  /* 0x00 */ u16 kind;
  /* 0x02 */ u8 value;
  /* 0x03 */ u8 unk3;
  /* 0x04 */ u32 playerId;
  /* 0x08 */ u16 name[3];
  /* 0x0E */ u8 unkE;
  /* 0x0F */ u8 unkF;
  /* 0x10 */ u32 unk10;
};

/** The same with a word at 0x08. */
struct SioWordPacket {
  /* 0x00 */ u16 kind;
  /* 0x02 */ u8 value;
  /* 0x03 */ u8 unk3;
  /* 0x04 */ u16 unk4;
  /* 0x06 */ u16 unk6;
  /* 0x08 */ u32 unk8;
  /* 0x0C */ u16 unkC;
  /* 0x0E */ u8 unkE;
  /* 0x0F */ u8 unkF;
  /* 0x10 */ u32 unk10;
};

/** A packet of the round's: where the player is and how they look, and one thing to tell the others. */
struct SioRoundPacket {
  /* 0x00 */ u16 kind;
  /* 0x02 */ s16 x;
  /* 0x04 */ s16 y;
  /* 0x06 */ u16 anim;
  /* 0x08 */ u16 unk8;
  /* 0x0A */ u8 unkA;
  /* 0x0B */ u8 unkB;
  /* 0x0C */ u8 unkC;
  /* 0x0D */ u8 unkD;
  /* 0x0E */ u8 eventType;
  /* 0x0F */ u8 eventData[5];
};

union SioPacket {
  struct SioMenuPacket menu;
  struct SioIdPacket id;
  struct SioWordPacket word;
  struct SioRoundPacket round;
};

// core.h keeps both as words
#define gSioSend (*(union SioPacket *)gMultiSioSend)
#define gSioRecv ((union SioPacket *)gMultiSioRecv)

/** What a console tells the others in a round. */
enum RoomEventType {
  ROOM_EVENT_NONE,
  ROOM_EVENT_PLATFORM_CHANGE,
  ROOM_EVENT_ITEMBOX_BREAK,
  ROOM_EVENT_ENEMY_DESTROYED,
  ROOM_EVENT_RING_LOSS,
  ROOM_EVENT_MYSTERY_ITEMBOX_BREAK,
  ROOM_EVENT_ITEM_EFFECT,
  ROOM_EVENT_REACHED_GOAL,
  ROOM_EVENT_8,
  ROOM_EVENT_CHAO_COLLECTED
};

/** One of them: its type and what its kind needs said, a byte each. */
struct RoomEventBytes {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 a;
  /* 0x02 */ u8 b;
  /* 0x03 */ u8 c;
  /* 0x04 */ u8 d;
};

void *CreateRoomEvent(void);

/** How a sprite is turned and sized. */
struct MpTransform {
  /* 0x00 */ s16 rotation;
  /* 0x02 */ s16 width;
  /* 0x04 */ s16 height;
  /* 0x06 */ s16 x;
  /* 0x08 */ s16 y;
};

/** A player of the round, on every console, the task of gMultiplayerPlayerTasks. */
struct MpPlayer {
  /* 0x00 */ struct Sprite s;
  /* 0x30 */ struct Hitbox reserved;
  /* 0x38 */ struct MpTransform transform;
  /* 0x44 */ s32 unk44;
  /* 0x48 */ s32 unk48;
  /* 0x4C */ u32 unk4C;
  /* 0x50 */ s16 x;
  /* 0x52 */ s16 y;
  /* 0x54 */ u16 unk54;
  /* 0x56 */ u8 unk56;
  /* 0x57 */ u8 unk57;
  /* 0x58 */ s8 unk58[4];
  /* 0x5C */ u32 unk5C;
  /* 0x60 */ u8 unk60;
  /* 0x61 */ u8 unk61;
  /* 0x62 */ u16 unk62;
  /* 0x64 */ u8 unk64;
  /* 0x66 */ s16 unk66;
  /* 0x68 */ s16 unk68;
  /* 0x6A */ u16 unk6A;
};

#endif
