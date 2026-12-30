// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x002E7688
// and 0x002E9D38 and that call another, already made: an object cleared and given back, and bytes sent to a place in the
// first vector unit's memory from an address in it. Each is named by its address in the comment above it.
//
// The original's makers built this part with nothing optimised, unlike the rest, so it's in a file of its own, which
// `match` builds the same way.

typedef unsigned int u32;

// a twin in another of the version's files that these call
u32 *cleared_002E7830(u32 *object);

/** 0x002E7688: an object cleared as 0x002E7830 clears one, and given back */
u32 *cleared_002E7688(register u32 *object) {
  cleared_002E7830(object);
  return object;
}

/** a list of commands being filled in, as logos-packets.c lays it out */
typedef struct { u32 at_0; u32 *next; u32 *open; } commands;

void send_002EFEB8(commands *list, u32 to, u32 from, int bytes);

/** 0x002E9D38: a command put in the list at 48 of an object, that sends so many bytes from one place to an address of
 *  the first vector unit's memory. The address is counted, in sixteens, from the start of its block of 3,456 bytes:
 *  the first block starts at 0x1100CE60 and the second at 0x1100DBE0. The original also asks whether it's in the
 *  third, and does nothing about it, so an address there is counted from the start of the second */
void send_at_002E9D38(register u32 *object, int address, u32 from, int bytes) {
  u32 at = address;
  int which = -1;
  commands *list;
  int to;
  if (at > 0x1100CE5F) which = 0;
  if (at > 0x1100DBDF) which = 1;
  if (at > 0x1100E95F) {
  }
  address = at + 0xEEFF31A0L - which * 3456;
  list = (commands *)(object + 12);
  to = address >> 4;
  send_002EFEB8(list, to, from, bytes);
}
