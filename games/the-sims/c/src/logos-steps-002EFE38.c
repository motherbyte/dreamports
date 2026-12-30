// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x002EFE38
// and 0x002EFF28 and that call others, already made: commands put in a list. Each is named by its address in the
// comment above it.

typedef unsigned int u32;

/** a list of commands being filled in, as logos-packets.c lays it out */
typedef struct { u32 at_0; u32 *next; u32 *open; } commands;

// twins in the version's other files that these call
void open_002EFDF8(commands *list, int kind);
void put_next_002EFB08(u32 *object, u32 word);
u32 *add_bytes_002EFBA0(commands *object, const void *from, u32 size);

/** 0x002EFE38: a command of kind 1 opened in a list, then a word made of the word given, how many sixteens of bytes
 *  there are, from bit 16 on, and 0x6C008000, and then the bytes given */
void send_002EFE38(commands *list, u32 word, const void *from, int size) {
  u32 how;
  open_002EFDF8(list, 1);
  how = (size >> 4) << 16 | 0x8000;
  put_next_002EFB08((u32 *)list, word | how | 0x6C000000);
  add_bytes_002EFBA0(list, from, size);
}

/** 0x002EFF28: a command of kind 1 opened in a list, and the word given with 0x14000000 added put after it */
void open_002EFF28(commands *list, u32 word) {
  u32 with = word | 0x14000000;
  open_002EFDF8(list, 1);
  put_next_002EFB08((u32 *)list, with);
}
