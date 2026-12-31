// What the Tiny Chao Garden's screens share: random numbers, digits, and what waits for the V-blank to go to the
// hardware.
#include "garden.h"

extern u32 gUnknown_03000840;                 // the last random number
extern u16 gUnknown_03000848[8][2];
extern u8 gUnknown_03000868;
extern struct MapCopyJob gUnknown_03000870[24];
extern u8 gUnknown_03000990;
extern const s16 gUnknown_02018174[];
extern const s16 gUnknown_02018374[];

/** GardenGetSeed, 0x020010FC: the last random number. */
u32 GardenGetSeed(void) { return gUnknown_03000840; }

/** GardenSetSeed, 0x02001108: where the random numbers go on from. */
void GardenSetSeed(u32 seed) {
  gUnknown_03000840 = seed;
  TIME(0x02001108, 0x0200110C, BACK, IW);
}

/** GardenRandom, 0x02001114: the next random number, 0 to 32767. */
s16 GardenRandom(void) {
  gUnknown_03000840 = gUnknown_03000840 * 0x41C64E6D + 0x3039;
  TIME(0x02001114, 0x02001126, BACK, IW, 0x41C64E6D, IW);
  return (gUnknown_03000840 * 2) >> 0x11;
}

/** RandomBelow, 0x02001134: a random number below `limit`. */
s16 RandomBelow(u16 limit) {
#ifdef MATCHING
  return Mod(GardenRandom(), limit);
#else
  s16 number;

  TIME(0x02001134, 0x0200113E, 0x02001115);
  number = GardenRandom();
  TIME(0x02001140, 0x02001148, 0x0200DB11);
  number = Mod(number, limit);
  TIME(0x0200114A, 0x02001152, BACK);
  return number;
#endif
}

/** NumberDigits, 0x02001154: a number's digits, one to a byte, with zeros before them: how many zeros. */
u8 NumberDigits(s32 number, u8 *digits, u8 count) {
  s32 i;
  u8 zeros;

  digits += count;
  i = count;
  while (i > 0) {
#ifdef MATCHING
    register u32 rest asm("r1");
#endif
    if (number <= 9) {
      *--digits = number;
      break;
    }
#ifdef MATCHING
    number = Div(number, 10);
    *--digits = rest;
#else
    *--digits = Mod(number, 10);
    number = Div(number, 10);
#endif
    i -= 1;
  }
  zeros = 0;
  while (i > 1) {
    *--digits = 0;
    zeros++;
    i -= 1;
  }
  return zeros;
}

/** NumberTiles, 0x02001198: the same, as tiles from `tile` on, but for the zeros before the number. */
void NumberTiles(s32 number, u8 *digits, u8 count, u8 tile) {
  s32 i;
  u8 zeros = NumberDigits(number, digits, count);

  digits += zeros;
  for (i = 0; i < count - zeros; i++) {
    *digits += tile;
    digits++;
  }
}

/** WriteRegisters, 0x020011CC: a list of the hardware's registers, each with its value. */
void WriteRegisters(const u16 *list, u8 count) {
  TIME(0x020011CC, 0x020011DC, count == 0 ? 0x020011F9 : 0x020011DF);
  if (count != 0) TIME(0x020011DE, 0x020011E0, 0x020011E3);
  while (--count != (u8)-1) {
    u16 at = *list++;
    REG_WRITE16(at, *list);
    list++;
    TIME(0x020011E2, 0x020011F6, count != 0 ? 0x020011E3 : 0x020011F9, EW, EW, 0x04000000u + at);
  }
  TIME(0x020011F8, 0x020011FC, BACK);
}

/** RegQueueClear, 0x02001200: no register waits for the V-blank. */
void RegQueueClear(void) {
  gUnknown_03000868 = 0;
  TIME(0x02001200, 0x02001206, BACK, IW);
}

/** RegQueueStart, 0x0200120C: only this one waits. */
void RegQueueStart(u16 at, u16 value) {
  TIME(0x0200120C, 0x0200121C, 0x02001201);
  RegQueueClear();
  TIME(0x0200121E, 0x02001224, 0x0200122D);
  RegQueueAdd(at, value);
  TIME(0x02001226, 0x0200122A, BACK);
}

/** RegQueueAdd, 0x0200122C: a register that takes its value at the V-blank. */
bool32 RegQueueAdd(u16 at, u16 value) {
  TIME(0x0200122C, 0x0200123C, gUnknown_03000868 > 7 ? 0x02001265 : 0x0200123F, IW);
  if (gUnknown_03000868 > 7) {
    TIME(0x02001264, 0x0200126A, BACK);
    return FALSE;
  }
  gUnknown_03000848[gUnknown_03000868][0] = at;
  gUnknown_03000848[gUnknown_03000868++][1] = value;
  TIME(0x0200123E, 0x02001258, 0x02001267, IW, IW, IW, IW);
  TIME(0x02001266, 0x0200126A, BACK);
  return TRUE;
}

/** RegQueueFlush, 0x0200126C: gives the registers that wait their values. */
void RegQueueFlush(void) {
  TIME(0x0200126C, 0x02001274, gUnknown_03000868 != 0 ? 0x02001277 : 0x0200129D, IW);
  if (gUnknown_03000868 != 0) TIME(0x02001276, 0x0200127E, 0x02001281);
  while (gUnknown_03000868 != 0) {
    gUnknown_03000868--;
    REG_WRITE16(gUnknown_03000848[gUnknown_03000868][0], gUnknown_03000848[gUnknown_03000868][1]);
    TIME(0x02001280, 0x0200129A, gUnknown_03000868 != 0 ? 0x02001281 : 0x0200129D, IW, IW, IW, IW, IW,
         0x04000000u + gUnknown_03000848[gUnknown_03000868][0], IW);
  }
  TIME(0x0200129C, 0x020012A0, BACK);
}

/** MapCopy, 0x020012AC: a rectangle of a background's map, `add` more in each tile. */
void MapCopy(const u16 *src, u16 *dest, u8 width, u8 height, u16 add) {
  u16 *p;
  s32 j;

  TIME(0x020012AC, 0x020012C6, height != 0 ? 0x020012C9 : 0x020012EF);
  while (--height != (u8)-1) {
    TIME(0x020012C8, 0x020012D0, width != 0 ? 0x020012D3 : 0x020012E5);
    if (width != 0) TIME(0x020012D2, 0x020012D2, 0x020012D5);
    p = dest;
    for (j = 0; j < width; j++) {
      *p = *src + add;
      TIME(0x020012D4, 0x020012E2, j + 1 < width ? 0x020012D5 : 0x020012E5, (u32)src, (u32)p);
      src++;
      p++;
    }
    dest += 32;
    TIME(0x020012E4, 0x020012EC, height != 0 ? 0x020012C9 : 0x020012EF);
  }
  TIME(0x020012EE, 0x020012F2, BACK);
}

/** MapFill, 0x020012F4: a rectangle of a background's map with one tile. */
void MapFill(u16 *dest, u8 width, u8 height, u16 value) {
  u16 *p;
  s32 j;

  while (--height != (u8)-1) {
    p = dest;
    for (j = 0; j < width; j++) {
      *p = value;
      p++;
    }
    dest += 32;
  }
}

/** MapQueueClear, 0x02001338: no map waits for the V-blank. */
void MapQueueClear(void) {
  gUnknown_03000990 = 0;
  TIME(0x02001338, 0x0200133E, BACK, IW);
}

/** MapQueueAdd, 0x02001344: a rectangle to copy at the V-blank, or to fill with `add` when `src` is 0: all of the map
 *  when `width` is 255. */
bool32 MapQueueAdd(const u16 *src, u16 *dest, u8 width, u8 height, u16 add) {
  if (gUnknown_03000990 > 0x17) return FALSE;
  gUnknown_03000870[gUnknown_03000990].src = src;
  gUnknown_03000870[gUnknown_03000990].dest = dest;
  gUnknown_03000870[gUnknown_03000990].width = width;
  gUnknown_03000870[gUnknown_03000990].height = height;
  gUnknown_03000870[gUnknown_03000990++].add = add;
  return TRUE;
}

/** MapQueueFlush, 0x020013C0: does the copies that wait, the last first. */
void MapQueueFlush(void) {
  while (gUnknown_03000990 != 0) {
    gUnknown_03000990--;
    if (gUnknown_03000870[gUnknown_03000990].src == NULL) {
      if (gUnknown_03000870[gUnknown_03000990].width != 0xFF) {
        MapFill(gUnknown_03000870[gUnknown_03000990].dest, gUnknown_03000870[gUnknown_03000990].width,
          gUnknown_03000870[gUnknown_03000990].height, gUnknown_03000870[gUnknown_03000990].add);
      } else {
        GARDEN_FAST_FILL(gUnknown_03000870[gUnknown_03000990].add, gUnknown_03000870[gUnknown_03000990].dest, 0x800);
      }
    } else {
      MapCopy(gUnknown_03000870[gUnknown_03000990].src, gUnknown_03000870[gUnknown_03000990].dest,
        gUnknown_03000870[gUnknown_03000990].width, gUnknown_03000870[gUnknown_03000990].height,
        gUnknown_03000870[gUnknown_03000990].add);
    }
  }
}

/** GardenSin, 0x0200145C: the sine of an angle, 256 to a turn. */
s16 GardenSin(u8 angle) { return gUnknown_02018174[angle]; }

/** GardenCos, 0x02001470: its cosine. */
s16 GardenCos(u8 angle) { return gUnknown_02018174[(angle + 0xC0) & 0xFF]; }

/** GardenCrc, 0x0200148C: the save's sum. */
u16 GardenCrc(const u8 *data, s32 size) {
  u16 sum = 0xFFFF;

  TIME(0x0200148C, 0x0200149C, size != 0 ? 0x0200149F : 0x020014BD);
  if (size != 0) TIME(0x0200149E, 0x020014A0, 0x020014A3);
  while (--size != -1) {
    u32 high = sum >> 8;
    u8 index = sum ^ *data;
    sum = gUnknown_02018374[index] ^ high;
    data += 1;
    TIME(0x020014A2, 0x020014BA, size != 0 ? 0x020014A3 : 0x020014BD, IW, EW);
  }
  TIME(0x020014BC, 0x020014C6, BACK);
  return (u16)~sum;
}

/** GardenSoundInit, 0x020014D0: the sound, and what the V-blank calls. */
void GardenSoundInit(void) {
  TIME(0x020014D0, 0x020014D4, 0x0200C60D);
  GardenSoundOpen();
  TIME(0x020014D6, 0x020014DA, 0x020001E9);
  GardenSetVBlankIntr(CODE(GardenVBlank));
  TIME(0x020014DC, 0x020014DE, BACK);
}

/** GardenVBlank, 0x020014E4: the sound's part of the V-blank. */
void GardenVBlank(void) {
  TIME(0x020014E4, 0x020014E8, 0x0200BFB1);
  GardenSoundVSync();
  gGarden.busy = 0;
  TIME(0x020014EA, 0x020014F2, BACK, IW);
}
