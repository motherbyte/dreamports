// A number's digits, as the multiplayer results' drawing takes them.
#include "core.h"

int Div(int num, int denom);

/** Base10DigitsToHexNibbles, 0x0800348C: a number's last four decimal digits, each in four bits of its own, so 1234
 *  gives 0x1234. */
u16 Base10DigitsToHexNibbles(u16 num) {
  u16 result = 0;
  u8 i;

  for (i = 0; i < 4; i++) {
    u32 tens = Div(num, 10);
    u8 digit = num - tens * 10;
    num = tens;
    result |= digit << (i * 4);
  }

  return result;
}
