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
