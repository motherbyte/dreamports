// The level's collision: the tiles of its metatiles, how high the ground is in each, and the sensors that look for it, in
// C.
#include "stage_init.h"
#include "time.h"

int Div(int num, int denom);

// (for the console's time: a division by the BIOS's stub at 0x080997E4, its swi and its way back)
#ifdef MATCHING
#define TERRAIN_DIV_TIME(num, denom)
#else
#define TERRAIN_DIV_TIME(num, denom)                                                                       \
  do {                                                                                                     \
    if (gba_clock_swi(0x080997E4, 6, (u32)(num), (u32)(denom), 0, NULL) == 0) TIME(0x080997E6, 0x080997E6, BACK); \
  } while (0)
#endif

/** How high the ground is in a tile's column or row, and which way it turns: GetTileHeightAndRotation and its kin. */
typedef s32 (*SensorFunc)(s32 pos, s32 other, u32 layer, u8 *outRotation);

/** PlayerSensorCast, 0x0803FA40 to 0x0803FBEE: how far the ground is from a place along one direction, looking through
 *  up to three tiles with the height function it's given, and which way the ground turns where it's found. */
s32 PlayerSensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation, SensorFunc func) {
  u8 local[4];
  u8 *found;
  s32 result;
  s32 offset;
#ifndef MATCHING
  s32 GetTileHeightAndRotation(s32 y, s32 x, u32 layerAndFlags, u8 *outRotation);
  u32 target = func == CODE(GetTileHeightAndRotation) ? 0x0803FF51u : 0x0803FE11u;
  u32 outAt;
#endif

  if (outRotation == NULL) {
    outRotation = local;
    TIME(0x0803FA40, 0x0803FA5A, 0x0803FA5Du);
  } else {
    TIME(0x0803FA40, 0x0803FA58, 0x0803FA5Du);
  }
#ifndef MATCHING
  // the console's work memory where the Dreamport keeps it, and otherwise a local, which the original keeps on its
  // stack: a computer can give a local an address past the work memory's, between it and the cartridge's
  outAt = (uintptr_t)outRotation - EW < 0x40000u || (uintptr_t)outRotation - IW < 0x8000u ? (u32)(uintptr_t)outRotation
                                                                                           : IW;
#endif
  found = &local[0];
  found++;

  TIME(0x0803FA5C, 0x0803FA6C, 0x08099859u);
  TIME(0x08099858, 0x08099858, target);
  result = CALL(func)(pos, other, layer, found);
  if (result == 0) {
    TIME(0x0803FA6E, 0x0803FA80, 0x08099859u);
    TIME(0x08099858, 0x08099858, target);
    result = CALL(func)(pos + step, other, layer, found);
    if (result == 0) {
      offset = step * 2;
      TIME(0x0803FA82, 0x0803FA98, 0x08099859u);
      TIME(0x08099858, 0x08099858, target);
      result = CALL(func)(pos + offset, other, layer, found);
      if (result == 0) {
        if (step > 0) {
          s32 inTile = pos % 8u;
          result = 24;
          TIME(0x0803FA9A, 0x0803FAAE, 0x0803FC21u);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          return result - inTile;
        } else {
          TIME(0x0803FA9A, 0x0803FAA4, 0x0803FAB1u);
          TIME(0x0803FAB0, 0x0803FAB6, 0x0803FC21u);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          return (pos % 8u) + 17;
        }
      } else if (result == 8) {
        *outRotation = *found;
        TIME(0x0803FA9A, 0x0803FA9E, 0x0803FAB9u);
        if (step > 0) {
          TIME(0x0803FAB8, 0x0803FACE, 0x0803FC21u, IW, outAt);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          return ~(pos % 8u) + 16;
        } else {
          TIME(0x0803FAB8, 0x0803FAC4, 0x0803FAD1u, IW, outAt);
          TIME(0x0803FAD0, 0x0803FAD6, 0x0803FC21u);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          return (pos % 8u) + 8;
        }
      } else {
        *outRotation = *found;
        TIME(0x0803FA9A, 0x0803FA9E, 0x0803FAB9u);
        TIME(0x0803FAB8, 0x0803FABA, 0x0803FAD9u);
        if (result > 0) {
          TIME(0x0803FAD8, 0x0803FAEC, 0x0803FC21u, IW, outAt);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          result--;
          result -= pos % 8u;
          return result + 16;
        } else {
          TIME(0x0803FAD8, 0x0803FADE, 0x0803FAEFu, IW, outAt);
          TIME(0x0803FAEE, 0x0803FAF6, 0x0803FC21u);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          return result + (pos % 8u) + 16;
        }
      }
    } else if (result == 8) {
      *outRotation = *found;
      TIME(0x0803FA82, 0x0803FA86, 0x0803FAF9u);
      if (step > 0) {
        TIME(0x0803FAF8, 0x0803FB0E, 0x0803FC21u, IW, outAt);
        TIME(0x0803FC20, 0x0803FC2E, BACK);
        return ~(pos % 8u) + 8;
      } else {
        TIME(0x0803FAF8, 0x0803FB04, 0x0803FB11u, IW, outAt);
        TIME(0x0803FB10, 0x0803FB14, 0x0803FC21u);
        TIME(0x0803FC20, 0x0803FC2E, BACK);
        return (pos % 8u) + 0;
      }
    } else {
      *outRotation = *found;
      TIME(0x0803FA82, 0x0803FA86, 0x0803FAF9u);
      TIME(0x0803FAF8, 0x0803FAFA, 0x0803FB17u);
      if (result > 0) {
        TIME(0x0803FB16, 0x0803FB2A, 0x0803FC21u, IW, outAt);
        TIME(0x0803FC20, 0x0803FC2E, BACK);
        result--;
        result -= pos % 8u;
        return result + 8;
      } else {
        TIME(0x0803FB16, 0x0803FB1C, 0x0803FB2Du, IW, outAt);
        TIME(0x0803FB2C, 0x0803FB34, 0x0803FC21u);
        TIME(0x0803FC20, 0x0803FC2E, BACK);
        return result + (pos % 8u) + 8;
      }
    }
  } else if (result == 8) {
    *outRotation = *found;
    offset = -step;
    TIME(0x0803FA6E, 0x0803FA72, 0x0803FB37u);
    TIME(0x0803FB36, 0x0803FB50, 0x08099859u, IW, outAt);
    TIME(0x08099858, 0x08099858, target);
    result = CALL(func)(pos + offset, other, layer, found);
    if (result == 8) {
      *outRotation = *found;
      offset -= step;
      TIME(0x0803FB52, 0x0803FB6C, 0x08099859u, IW, outAt);
      TIME(0x08099858, 0x08099858, target);
      result = CALL(func)(pos + offset, other, layer, found);
      if (result == 8) {
        *outRotation = *found;
        if (step > 0) {
          TIME(0x0803FB6E, 0x0803FB86, 0x0803FC21u, IW, outAt);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          return ~(pos % 8u) - 16;
        } else {
          TIME(0x0803FB6E, 0x0803FB7C, 0x0803FB89u, IW, outAt);
          TIME(0x0803FB88, 0x0803FB8E, 0x0803FC21u);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          return (pos % 8u) - 24;
        }
      } else if (result == 0) {
        TIME(0x0803FB6E, 0x0803FB72, 0x0803FB91u);
        if (step > 0) {
          s32 inTile = pos % 8u;
          result = -9;
          TIME(0x0803FB90, 0x0803FBA4, 0x0803FC21u);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          return result - inTile;
        } else {
          TIME(0x0803FB90, 0x0803FB98, 0x0803FBA7u);
          TIME(0x0803FBA6, 0x0803FBAC, 0x0803FC21u);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          return (pos % 8u) - 16;
        }
      } else {
        *outRotation = *found;
        TIME(0x0803FB6E, 0x0803FB72, 0x0803FB91u);
        TIME(0x0803FB90, 0x0803FB92, 0x0803FBC3u - 0x14u);
        if (result > 0) {
          TIME(0x0803FBAE, 0x0803FBC2, 0x0803FC21u, IW, outAt);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          result--;
          result -= pos % 8u;
          return result - 16;
        } else {
          TIME(0x0803FBAE, 0x0803FBB4, 0x0803FBC5u, IW, outAt);
          TIME(0x0803FBC4, 0x0803FBCC, 0x0803FC21u);
          TIME(0x0803FC20, 0x0803FC2E, BACK);
          return result + (pos % 8u) - 16;
        }
      }
    } else if (result == 0) {
      TIME(0x0803FB52, 0x0803FB56, 0x0803FBCFu);
      if (step > 0) {
        TIME(0x0803FBCE, 0x0803FBDE, 0x0803FC21u);
        TIME(0x0803FC20, 0x0803FC2E, BACK);
        return ~(pos % 8u) + 0;
      } else {
        TIME(0x0803FBCE, 0x0803FBD6, 0x0803FBE1u);
        TIME(0x0803FBE0, 0x0803FBE6, 0x0803FC21u);
        TIME(0x0803FC20, 0x0803FC2E, BACK);
        return (pos % 8u) - 8;
      }
    } else {
      *outRotation = *found;
      TIME(0x0803FB52, 0x0803FB56, 0x0803FBCFu);
      TIME(0x0803FBCE, 0x0803FBD0, 0x0803FBE9u);
      if (result > 0) {
        TIME(0x0803FBE8, 0x0803FBFC, 0x0803FC21u, IW, outAt);
        TIME(0x0803FC20, 0x0803FC2E, BACK);
        result--;
        result -= pos % 8u;
        return result - 8;
      } else {
        TIME(0x0803FBE8, 0x0803FBEE, 0x0803FBFFu, IW, outAt);
        TIME(0x0803FBFE, 0x0803FC06, 0x0803FC21u);
        TIME(0x0803FC20, 0x0803FC2E, BACK);
        return result + (pos % 8u) - 8;
      }
    }
  } else {
    *outRotation = *found;
    TIME(0x0803FA6E, 0x0803FA72, 0x0803FB37u);
    TIME(0x0803FB36, 0x0803FB38, 0x0803FC09u);
    if (result <= 0) {
      TIME(0x0803FC08, 0x0803FC0E, 0x0803FC1Bu, IW, outAt);
      TIME(0x0803FC1A, 0x0803FC1E, 0x0803FC21u);
      TIME(0x0803FC20, 0x0803FC2E, BACK);
      return result + (pos % 8u);
    } else {
      TIME(0x0803FC08, 0x0803FC18, 0x0803FC21u, IW, outAt);
      TIME(0x0803FC20, 0x0803FC2E, BACK);
      return (--result) - (pos % 8u);
    }
  }
}

/** EntitySensorCast, 0x08040164: the same from one tile only, as an enemy that walks the ground asks: how far the
 *  ground is from a place along one direction, and which way it turns where it is found. */
s32 EntitySensorCast(s32 pos, s32 other, s32 layer, s32 step, u8 *outRotation, SensorFunc func) {
  u8 local[4];
  u8 *found;
  s32 result;
  s32 height;

  TIME(0x08040164, 0x08040174, outRotation != NULL ? 0x08040179u : 0x08040177u);
  if (outRotation == NULL) {
    outRotation = local;
    TIME(0x08040176, 0x08040176, 0x08040179u);
  }
  found = &local[0];
  found++;

  TIME(0x08040178, 0x08040184, 0x08099861u);
  TIME(0x08099860, 0x08099860, (u32)func);
  height = CALL(func)(pos, other, layer, found);
  TIME(0x08040186, 0x0804018A, height != 0 ? 0x080401A5u : 0x0804018Du);
#ifndef MATCHING
  if (height != 0) TIME(0x080401A4, 0x080401A6, height != 8 ? 0x080401C3u : 0x080401A9u);
#endif
  if (height == 0) {
    TIME(0x0804018C, 0x08040190, step > 0 ? 0x08040193u : 0x0804019Du);
    if (step > 0) {
      result = 8 - (pos % 8u);
      TIME(0x08040192, 0x0804019A, 0x080401DBu);
    } else {
      result = (pos % 8u) + 1;
      TIME(0x0804019C, 0x080401A2, 0x080401DBu);
    }
  } else if (height == 8) {
    *outRotation = *found;
    TIME(0x080401A8, 0x080401B0, step > 0 ? 0x080401B3u : 0x080401BBu, IW, IW);
    if (step > 0) {
      result = ~(pos % 8u);
      TIME(0x080401B2, 0x080401B8, 0x080401DBu);
    } else {
      result = -8 | pos;
      TIME(0x080401BA, 0x080401C0, 0x080401DBu);
    }
  } else {
    *outRotation = *found;
    TIME(0x080401C2, 0x080401C8, height > 0 ? 0x080401CBu : 0x080401D5u, IW, IW);
    if (height > 0) {
      height--;
      result = height - (pos % 8u);
      TIME(0x080401CA, 0x080401D2, 0x080401DBu);
    } else {
      result = height + (pos % 8u);
      TIME(0x080401D4, 0x080401D8, 0x080401DBu);
    }
  }

  TIME(0x080401DA, 0x080401E4, BACK);
  return result;
}

/** GetMetatileId, 0x08040080: the tile of the level's collision at a place, in one of its two layers, through the
 *  metatile that holds it, keeping the last column and row worked out. */
u32 GetMetatileId(s32 x, s32 y, u32 layer) {
  const struct Collision *coll;
  s32 metaX, inY, inX;
  u32 meta, rowOffset, metaOffset;
  s32 tileOffset;
  const u8 *at;
#ifdef MATCHING
  // the original's compiler kept the tile, the row's numbers and the column's division in these registers
  register s32 tile asm("r4");
  register s32 rest asm("r1");
  register s32 metaY asm("r3");
  register s32 keptY asm("r5");
  register s32 keptX asm("r8");
#else
  s32 tile, rest, metaY, keptY, keptX;
#endif

  tile = x >> 3;
  TIME(0x08040080, 0x08040094, gStageColCacheX.tile == tile ? 0x08040097 : 0x080400A1, IW);
  if (gStageColCacheX.tile == tile) {
    TIME(0x08040096, 0x0804009A, 0x080400B9, IW, IW);
    inX = gStageColCacheX.mod12;
    metaX = gStageColCacheX.div12;
  } else {
    s32 div = Div(tile, 12);
    TIME(0x080400A0, 0x080400A6, 0x080997E5);
    TERRAIN_DIV_TIME(tile, 12);
    TIME(0x080400A8, 0x080400B6, 0x080400B9, IW, IW, IW);
    rest = tile - div * 12;
    gStageColCacheX.tile = tile;
    gStageColCacheX.div12 = div;
    gStageColCacheX.mod12 = rest;
    inX = gStageColCacheX.mod12;
    metaX = gStageColCacheX.div12;
  }
  keptX = metaX;

  tile = y >> 3;
  TIME(0x080400B8, 0x080400C2, gStageColCacheY.tile == tile ? 0x080400C5 : 0x080400D1, IW);
  if (gStageColCacheY.tile == tile) {
    TIME(0x080400C4, 0x080400C8, 0x080400EB, IW, IW);
    keptY = gStageColCacheY.mod12;
    metaY = gStageColCacheY.div12;
  } else {
    s32 div = Div(tile, 12);
    TIME(0x080400D0, 0x080400D6, 0x080997E5);
    TERRAIN_DIV_TIME(tile, 12);
    TIME(0x080400D8, 0x080400E8, 0x080400EB, IW, IW, IW);
    rest = tile - div * 12;
    metaY = div;
    gStageColCacheY.tile = tile;
    gStageColCacheY.div12 = metaY;
    gStageColCacheY.mod12 = rest;
    keptY = rest;
  }

  coll = gRefCollision;
  meta = coll->map[layer][metaY * coll->levelX + keptX];
  // the row in the metatile, 12 tiles long, and the column in it
  inY = (keptY << 3) + (keptY << 2) + inX;
#ifdef MATCHING
  asm("" ::"r"(keptY));
#endif
  // a metatile is 144 tiles of two bytes each
  rowOffset = meta * 256;
  metaOffset = meta * 32;
  tileOffset = inY * 2;
  at = (const u8 *)coll->metatiles;
  at += rowOffset;
  at += metaOffset;
  at += tileOffset;
  // (for the console's time: the collision's pointer, its width, which the mul multiplies by, its map's pointer and the
  // metatile's byte in it, the metatiles' pointer and the tile)
  TIME(0x080400EA, 0x08040126, BACK, IW, (u32)coll, (u32)coll->levelX, (u32)coll,
       (u32)&coll->map[layer][metaY * coll->levelX + keptX], (u32)coll, (u32)at);
  return *(const u16 *)at;
}

/** GetTileHeightAndRotation, 0x0803FF50: how high the ground is in the column of the tile at a place, and which way its
 *  surface turns, with the tile flipped as its metatile says, and the platforms one passes through left out when asked. */
s32 GetTileHeightAndRotation(s32 y, s32 x, u32 layerAndFlags, u8 *outRotation) {
  u32 tile, index;
  s32 column, height;
  u8 rotation;

  if (x < 0) {
    TIME(0x0803FF50, 0x0803FF64, 0x0803FF7Du);
    TIME(0x0803FF7C, 0x0803FF7C, 0x0803FF7Fu);
  } else {
    TIME(0x0803FF50, 0x0803FF72, x > gRefCollision->pxWidth - 1 ? 0x0803FF75u : 0x0803FF7Fu, IW, ROM);
    if (x > gRefCollision->pxWidth - 1) TIME(0x0803FF74, 0x0803FF76, 0x0803FF7Fu);
  }
  x = (x < 0) ? 0 : ((x > gRefCollision->pxWidth - 1) ? gRefCollision->pxWidth - 1 : x);
  if (y < 0) {
    TIME(0x0803FF7E, 0x0803FF82, 0x0803FF9Du);
    TIME(0x0803FF9C, 0x0803FF9C, 0x0803FF9Fu);
  } else {
    TIME(0x0803FF7E, 0x0803FF90, y > gRefCollision->pxHeight - 1 ? 0x0803FF93u : 0x0803FF9Fu, IW, ROM);
    if (y > gRefCollision->pxHeight - 1) TIME(0x0803FF92, 0x0803FF94, 0x0803FF9Fu);
  }
  y = (y < 0) ? 0 : ((y > gRefCollision->pxHeight - 1) ? gRefCollision->pxHeight - 1 : y);

  TIME(0x0803FF9E, 0x0803FFAE, 0x08040081u);
  tile = GetMetatileId(x, y, layerAndFlags & 1);
  index = tile & 0x3FF;
  column = x & 7;
  if (tile & 0x400) {
    column = 7 - column;
    TIME(0x0803FFB0, 0x0803FFC6, 0x0803FFC9u);
  } else {
    TIME(0x0803FFB0, 0x0803FFC4, 0x0803FFC9u);
  }

  // each column's height is the top half of a signed byte
  height = ((const s8 *)gRefCollision->heightMap)[(index << 3) + column];
  if ((height >>= 4) == -8) {
    height = 8;
    TIME(0x0803FFC8, 0x0803FFE2, 0x0803FFE5u, IW, ROM, ROM);
  } else {
    TIME(0x0803FFC8, 0x0803FFE0, 0x0803FFE5u, IW, ROM, ROM);
  }

  if (layerAndFlags & 0x80) {
    if ((gRefCollision->flags[index >> 3] >> ((index & 7) * 2)) & 1) {
      height = 0;
      TIME(0x0803FFE4, 0x08040008, 0x0804000Bu, ROM, ROM);
    } else {
      TIME(0x0803FFE4, 0x08040006, 0x0804000Bu, ROM, ROM);
    }
  } else {
    TIME(0x0803FFE4, 0x0803FFEC, 0x0804000Bu);
  }

  // upside down, a column's ground hangs from the tile's top
  if (tile & 0x800) {
    s32 flipped;
    if (height != 8 && height != 0) {
      TIME(0x0804000A, 0x08040022, height > 0 ? 0x08040025u : 0x08040033u);
      if (height > 0) TIME(0x08040024, 0x08040026, 0x08040033u);
      flipped = height + 8;
      flipped = (height > 0) ? height - 8 : flipped;
    } else {
      TIME(0x0804000A, height == 8 ? 0x08040016 : 0x0804001A, 0x08040031u);
      TIME(0x08040030, 0x08040030, 0x08040033u);
      flipped = height;
    }
    TIME(0x08040032, 0x08040032, 0x08040035u);
    height = flipped;
  } else {
    TIME(0x0804000A, 0x08040012, 0x08040035u);
  }

  rotation = gRefCollision->tileRotation[index];
  if (tile & 0x400) {
    rotation = -rotation;
    TIME(0x08040034, 0x0804004A, 0x0804004Du, IW, ROM, ROM);
  } else {
    TIME(0x08040034, 0x08040044, 0x0804004Du, IW, ROM, ROM);
  }

  if (tile & 0x800) {
    u8 upside;
    if (height != 0) {
      u32 turned = -0x80 - rotation;
      upside = turned;
      TIME(0x0804004C, 0x08040064, 0x08040069u);
    } else {
      TIME(0x0804004C, 0x08040058, 0x08040067u);
      TIME(0x08040066, 0x08040066, 0x08040069u);
      upside = rotation;
    }
    TIME(0x08040068, 0x08040068, 0x0804006Bu);
    rotation = upside;
  } else {
    TIME(0x0804004C, 0x08040054, 0x0804006Bu);
  }

  *outRotation = rotation;
  TIME(0x0804006A, 0x0804007C, BACK, (u32)(uintptr_t)outRotation);
  return height;
}

/** GetTileWidthAndRotation, 0x0803FE10: how far the ground reaches into the row of the tile at a place, from its side,
 *  and which way its surface turns, with the tile flipped as its metatile says, and the platforms one passes through
 *  left out when asked. */
s32 GetTileWidthAndRotation(s32 x, s32 y, u32 layerAndFlags, u8 *outRotation) {
  u32 tile, index;
  s32 row, width;
  u8 rotation;

  if (x < 0) {
    TIME(0x0803FE10, 0x0803FE24, 0x0803FE3Du);
    TIME(0x0803FE3C, 0x0803FE3C, 0x0803FE3Fu);
  } else {
    TIME(0x0803FE10, 0x0803FE32, x > gRefCollision->pxWidth - 1 ? 0x0803FE35u : 0x0803FE3Fu, IW, ROM);
    if (x > gRefCollision->pxWidth - 1) TIME(0x0803FE34, 0x0803FE36, 0x0803FE3Fu);
  }
  x = (x < 0) ? 0 : ((x > gRefCollision->pxWidth - 1) ? gRefCollision->pxWidth - 1 : x);
  if (y < 0) {
    TIME(0x0803FE3E, 0x0803FE42, 0x0803FE5Du);
    TIME(0x0803FE5C, 0x0803FE5C, 0x0803FE5Fu);
  } else {
    TIME(0x0803FE3E, 0x0803FE50, y > gRefCollision->pxHeight - 1 ? 0x0803FE53u : 0x0803FE5Fu, IW, ROM);
    if (y > gRefCollision->pxHeight - 1) TIME(0x0803FE52, 0x0803FE54, 0x0803FE5Fu);
  }
  y = (y < 0) ? 0 : ((y > gRefCollision->pxHeight - 1) ? gRefCollision->pxHeight - 1 : y);

  TIME(0x0803FE5E, 0x0803FE6C, 0x08040081u);
  tile = GetMetatileId(x, y, layerAndFlags & 1);
  index = tile & 0x3FF;
  row = y & 7;
  if (tile & 0x800) {
    row = 7 - row;
    TIME(0x0803FE6E, 0x0803FE84, 0x0803FE87u);
  } else {
    TIME(0x0803FE6E, 0x0803FE82, 0x0803FE87u);
  }

  // each row's width is the bottom half of the byte, signed
  width = ((const s8 *)gRefCollision->heightMap)[(index << 3) + row] % 16u;
  if (width & 8) {
    width |= -16;
    TIME(0x0803FE86, 0x0803FEA6, 0x0803FEA9u, IW, ROM, ROM);
  } else {
    TIME(0x0803FE86, 0x0803FEA0, 0x0803FEA9u, IW, ROM, ROM);
  }
  if (width == -8) {
    width = 8;
    TIME(0x0803FEA8, 0x0803FEB0, 0x0803FEB3u);
  } else {
    TIME(0x0803FEA8, 0x0803FEAE, 0x0803FEB3u);
  }

  if (layerAndFlags & 0x80) {
    if ((gRefCollision->flags[index >> 3] >> ((index & 7) * 2)) & 1) {
      width = 0;
      TIME(0x0803FEB2, 0x0803FED6, 0x0803FED9u, ROM, ROM);
    } else {
      TIME(0x0803FEB2, 0x0803FED4, 0x0803FED9u, ROM, ROM);
    }
  } else {
    TIME(0x0803FEB2, 0x0803FEBA, 0x0803FED9u);
  }

  // flipped sideways, a row's ground reaches in from the tile's other side
  if (tile & 0x400) {
    s32 flipped;
    if (width != 8 && width != 0) {
      TIME(0x0803FED8, 0x0803FEF0, width > 0 ? 0x0803FEF3u : 0x0803FF03u);
      if (width > 0) TIME(0x0803FEF2, 0x0803FEF4, 0x0803FF03u);
      flipped = width + 8;
      flipped = (width > 0) ? width - 8 : flipped;
    } else {
      TIME(0x0803FED8, width == 8 ? 0x0803FEE4 : 0x0803FEE8, 0x0803FF01u);
      TIME(0x0803FF00, 0x0803FF00, 0x0803FF03u);
      flipped = width;
    }
    TIME(0x0803FF02, 0x0803FF02, 0x0803FF05u);
    width = flipped;
  } else {
    TIME(0x0803FED8, 0x0803FEE0, 0x0803FF05u);
  }

  rotation = gRefCollision->tileRotation[index];
  if (tile & 0x800) {
    u32 turned = -0x80 - rotation;
    rotation = turned;
    TIME(0x0803FF04, 0x0803FF1E, 0x0803FF21u, IW, ROM, ROM);
  } else {
    TIME(0x0803FF04, 0x0803FF14, 0x0803FF21u, IW, ROM, ROM);
  }

  if (tile & 0x400) {
    u8 sideways;
    if (width != 0) {
      u32 turned = -rotation;
      sideways = turned;
      TIME(0x0803FF20, 0x0803FF34, 0x0803FF39u);
    } else {
      TIME(0x0803FF20, 0x0803FF2C, 0x0803FF37u);
      TIME(0x0803FF36, 0x0803FF36, 0x0803FF39u);
      sideways = rotation;
    }
    TIME(0x0803FF38, 0x0803FF38, 0x0803FF3Bu);
    rotation = sideways;
  } else {
    TIME(0x0803FF20, 0x0803FF28, 0x0803FF3Bu);
  }

  *outRotation = rotation;
  TIME(0x0803FF3A, 0x0803FF4C, BACK, (u32)(uintptr_t)outRotation);
  return width;
}
