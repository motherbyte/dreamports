// A twin of a function of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run: a colour
// made from its hue, saturation and lightness, named by its address in the comment above it. It calls nothing.

#include "ps2.h"

typedef unsigned int u32;

/** 0x00118900: a colour as a word, its red in the lowest byte, then green and blue, from a hue, a saturation and a lightness of 0 to 1 */
u32 colour_of_00118900(void *unused, const float *hsl) {
  float hue = hsl[0], saturation = hsl[1], lightness = hsl[2];
  float red, green, blue, most;
  (void)unused;
  most = ee_c_le(lightness, 0.5f) ? ee_add(ee_mul(saturation, lightness), lightness)
                                  : ee_sub(ee_add(lightness, saturation), ee_mul(lightness, saturation));
  if (ee_c_le(most, 0.0f)) {
    red = green = blue = 0.0f;
  } else {
    float least, part, step, rising, falling;
    int sixth;
    least = ee_sub(ee_add(lightness, lightness), most);
    hue = ee_mul(hue, 6.0f);
    part = ee_div(ee_sub(most, least), most);
    sixth = ee_to_int(hue);
    step = ee_mul(ee_mul(most, part), ee_sub(hue, ee_from_int(sixth)));
    rising = ee_add(least, step);
    falling = ee_sub(most, step);
    switch (sixth) {
      case 0: red = most; green = rising; blue = least; break;
      case 1: red = falling; green = most; blue = least; break;
      case 2: red = least; green = most; blue = rising; break;
      case 3: red = least; green = falling; blue = most; break;
      case 4: red = rising; green = least; blue = most; break;
      case 5: case 6: red = most; green = least; blue = falling; break;
      default: red = green = blue = 0.0f; break;
    }
  }
  return (ee_to_int(ee_mul(red, 255.0f)) & 0xFF) + ((ee_to_int(ee_mul(green, 255.0f)) & 0xFF) << 8) +
         ((ee_to_int(ee_mul(blue, 255.0f)) & 0xFF) << 16);
}
