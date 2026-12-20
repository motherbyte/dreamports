// The line-window functions: a window's edges, line by line, along straight lines.
#ifndef SA_BG_TRIANGLES_H
#define SA_BG_TRIANGLES_H
#include "console.h"

// a triangle's three corners, x and y, as the line-window function takes them
typedef struct {
  u8 unk0;
  u8 unk1;
  u8 unk2;
  u8 unk3;
  u8 unk4;
  u8 unk5;
  u8 unk6;
  u8 unk7;
} TriParam1;

void sub_8006228(u8 bg, u8 param1, u8 param2, u8 param3, u8 param4, u8 param5);
void sub_80064A8(u8 bg, u8 param1, u8 param2, u8 param3, u8 param4, u8 param5);
void sub_800672C(u8 bg, TriParam1 *arg1);
void sub_8006DB4(u8 bg, TriParam1 *arg1, u32 unused, s32 limit);
void sub_800724C(u8 bg, TriParam1 *arg1);
void sub_80075D0(u8 bg, u8 minY, u8 maxY, s16 x, s16 y, u16 radius);
void sub_8007738(u8 bg, u8 first, u8 last, u16 angle1, u8 amp1, u8 step1, u16 angle2, u8 amp2, u8 step2, s16 bgX,
                 s16 bgY);

void sub_8007A08(u8 bg, u8 left, u8 minY, u8 right, u8 maxY);
void sub_8007AC0(u8 bg, u8 minY, u8 maxY);

#endif
