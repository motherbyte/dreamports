// A number's digits, as the multiplayer results' drawing takes them.
#include "core.h"
#include "time_calls.h"
#include "time_background_vs.h"

int Div(int num, int denom);

/** Base10DigitsToHexNibbles, 0x0800348C: a number's last four decimal digits, each in four bits of its own, so 1234
 *  gives 0x1234. */
u16 Base10DigitsToHexNibbles(u16 num) {
  u16 result = 0;
  u8 i;
  TIME_WALK_FROM(at, 0x0800348C);
  TIME_WALK(digitsRuns, at, 0);

  for (i = 0; i < 4; i++) {
    u32 tens = Div(num, 10);
    u8 digit = num - tens * 10;
    TIME_WALK(digitsRuns, at, 0);
    TIME_DIV(num, 10);
    TIME_WALK(digitsRuns, at, TIME_IF(DIGITS_MORE, i < 3));
    num = tens;
    result |= digit << (i * 4);
  }

  return result;
}
