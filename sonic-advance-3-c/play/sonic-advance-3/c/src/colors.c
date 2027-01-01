// The colours changed before they go to the screen.
#include "core.h"
#include "time.h"

/** InitRgbMap, 0x080C47C0: each shade of each of the three colours in its own place, as a colour that nothing changes. */
void InitRgbMap(void) {
  u8 i;

  TIME(0x080C47C0, 0x080C47CE, 0x080C47D1);
  for (i = 0; i < 32; i++) {
    gRgbMap[0][i] = i << 0;
    gRgbMap[1][i] = i << 5;
    gRgbMap[2][i] = i << 10;
    TIME(0x080C47D0, 0x080C47EA, i < 31 ? 0x080C47D1 : 0x080C47ED, IW, IW, IW);
  }

  gUnknown_03003C08 = NULL;
  TIME(0x080C47EC, 0x080C47F4, BACK, IW);
}

/** ColorForScreen, 0x080C4884: a colour as the game shows it, with each of its three shades changed by gRgbMap when the
 *  game plays in colours of its own. */
u16 ColorForScreen(u16 color) {
  TIME(0x080C4884, 0x080C4896, (gFlags & FLAGS_10000) ? 0x080C4899 : 0x080C48C9, IW);
  if (gFlags & FLAGS_10000) {
    color = gRgbMap[0][color & 0x1F] | gRgbMap[1][(color & 0x3E0) >> 5] | gRgbMap[2][(color & 0x7C00) >> 10];
    TIME(0x080C4898, 0x080C48C6, 0x080C48C9, IW, IW, IW);
  }
  TIME(0x080C48C8, 0x080C48CE, BACK);
  return color;
}
