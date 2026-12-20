// What a console tells the others in a multiplayer game: the next free place in the ring of sixteen it keeps, in C.
#include "core.h"

// how many the ring holds, a power of two
#define ROOM_EVENTS 16

/** One thing to tell the others: what it is, and what its kind needs said. */
struct RoomEvent {
  /* 0x00 */ u8 type;
  /* 0x01 */ u8 data[7];
};

extern u8 gUnknown_03005014;                          // the next place to write
extern struct RoomEvent gUnknown_030050A0[ROOM_EVENTS];

/** CreateRoomEvent, 0x080182B0: the next place for what this console tells the others, for its caller to fill in. */
void *CreateRoomEvent(void) {
  struct RoomEvent *roomEvent = &gUnknown_030050A0[gUnknown_03005014];
  gUnknown_03005014 = (gUnknown_03005014 + 1) & (ROOM_EVENTS - 1);
  return roomEvent;
}
