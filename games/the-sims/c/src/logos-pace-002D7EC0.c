// A twin of a function of The Sims's boot program, SLUS_205.73, that switching on and the logos run, that works with
// floats and calls another, already made: how many steps are taken next. It's named by its address in the
// comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-pace-002D7EC0.json names it.

#include "ps2.h"

typedef unsigned int u32;

/** how many steps the last three times took, counted two ways, and which of the three is next */
typedef struct { u32 at_0, at_4, counted, between[7]; int first[3], second[3], next; } pace;

// the steps so far, and those taken next
extern int steps_003D0510, value_003D0514;
// two lengths of time the game keeps, and how long a step is
extern float first_003D0524, second_003D0528, step_003D053C;

// a twin in another of the version's files that this calls
float round_up_0033FF60(float number);

/** 0x002D7EC0: how many steps are taken next, and that many more counted: as many as fill the time given, or, for an
 *  object that counts, half of what the last three took less the longest of them, in whichever of its two ways is more,
 *  each time from 1 to 15 steps. Of the second way the original adds up the longest so far and not each one */
void pace_002D7EC0(pace *object, float seconds) {
  if (object->counted) {
    int i, first, second, most_first, most_second, all_first, all_second;
    first = ee_to_int(round_up_0033FF60(ee_div(first_003D0524, step_003D053C)));
    first = first > 0 ? first < 16 ? first : 15 : 1;
    second = ee_to_int(round_up_0033FF60(ee_div(second_003D0528, step_003D053C)));
    second = second > 0 ? second < 16 ? second : 15 : 1;
    object->first[object->next] = first;
    object->second[object->next] = second;
    object->next = (object->next + 1) % 3;
    most_first = most_second = 1;
    all_first = all_second = 0;
    for (i = 0; i < 3; i++) {
      if (object->first[i] >= most_first) most_first = object->first[i];
      if (object->second[i] >= most_second) most_second = object->second[i];
      all_first += object->first[i];
      all_second += most_second;
    }
    first = (all_first - most_first + 1) / 2;
    second = (all_second - most_second + 1) / 2;
    value_003D0514 = second < first ? first : second;
  } else {
    value_003D0514 = ee_to_int(round_up_0033FF60(ee_div(seconds, step_003D053C)));
  }
  steps_003D0510 += value_003D0514;
}
