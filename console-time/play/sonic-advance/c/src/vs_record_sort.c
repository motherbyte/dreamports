// The versus record's list put in order of wins, which the game has and never asks for.
#include "save.h"

void SwapRecords(struct MultiplayerScore *a, struct MultiplayerScore *b);

/** SortRecords, 0x0805FF04: the records from the `first` to the `last` in order of wins, the fewest first when
 *  `mostFirst` is 0: those under the middle of the two ends are swapped with those over it, and each half again. */
void SortRecords(struct MultiplayerScore *records, u8 mostFirst, s16 first, s16 last) {
  s16 middle;
  u8 low;
  u8 high;

  low = first;
  high = last;
  middle = ((s8)records[low].wins + (s8)records[high].wins) >> 1;
  while (low < high) {
    if (mostFirst == 0) {
      while ((s8)records[low].wins < middle) low++;
      while ((s8)records[high].wins > middle) high--;
    } else {
      while ((s8)records[low].wins > middle) low++;
      while ((s8)records[high].wins < middle) high--;
    }

    if (low < high) {
      SwapRecords(&records[low], &records[high]);
      low++;
      high--;
    }
  }

  if (first < --low) SortRecords(records, mostFirst, first, low);
  if (last > ++high) SortRecords(records, mostFirst, high, last);
}
