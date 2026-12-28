// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run to get textures
// ready for the GS, and that call no other: the sizes the GS takes and the formats it's told. Each is named by its
// address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-textures.json names it.
//
// The original's makers built this part with nothing optimised, so its code follows their source line by line: which
// values were kept in a register, and the leaps to the end that nothing reaches, after a return, are the original's.

typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;

extern const u32 table_0039DCF0[];

/** 0x002E1E08: an object started, with its word at 4096 cleared, and given back */
u32 *start_002E1E08(register u32 *object) {
  object[1024] = 0;
  return object;
}

/** 0x002E1F40: a word of the table at 0x0039DCF0, by its place in it, whatever the object */
u32 word_002E1F40(register const u32 *object, int which) { return table_0039DCF0[which]; }

/** 0x002E2678: where vector unit 1's program finds what the VIF sent it last (VIF1_TOP), as the EE sees it, left in the
 *  unit's data at 0x680 */
void tell_unit_002E2678(register void *object) {
  u32 top, at;
  top = *(volatile u32 *)0x10003CE0;
  at = top * 16 + 0x1100C000;
  *(volatile u32 *)0x1100C680 = at;
}

/** 0x002E2CF0: a texture's size made one the GS takes, by the bits of its pixels: at least 16, 8, 8 or 4 wide, then a
 *  square or a whole page, whichever has fewer pixels; 1 when it needs neither, and 0 when it's made one of them */
int fit_size_002E2CF0(register const void *object, int *width, int *height, int bits) {
  int wide, high, page_wide, page_high, side, side_again, page_side, over;
  switch (bits) {
    case 4: if (*width < 16) *width = 16; break;
    case 8: if (*width < 8) *width = 8; break;
    case 16: if (*width < 8) *width = 8; break;
    case 32: if (*width < 4) *width = 4; break;
    default: break;
  }
  wide = *width;
  high = *height;
  if (wide == high) return 1;
  if (wide == high * 2) return 1;
  switch (bits) {
    case 4: page_wide = 128; page_high = 128; break;
    case 8: page_wide = 128; page_high = 64; break;
    case 16: page_wide = 128; page_high = 64; break;
    case 32: page_wide = 64; page_high = 32; break;
    default: return 1;
  }
  if (wide >= page_wide && high >= page_high) return 1;
  side = high < wide ? wide : high;
  side_again = side;
  page_side = page_wide < wide ? wide : page_wide;
  over = page_high < high ? high : page_high;
  if (side * side_again < page_side * over) {
    *width = side;
    *height = side_again;
  } else {
    *width = page_side;
    *height = over;
  }
  return 0;
  goto end;
  goto end;
end:;
}

/** 0x002E3038: a texture's size made one the GS takes, as 0x002E2CF0 does, but at least 128, 64, 64 or 32 wide */
int fit_page_002E3038(register const void *object, int *width, int *height, int bits) {
  int wide, high, page_wide, page_high, side, side_again, page_side, over;
  switch (bits) {
    case 4: if (*width < 128) *width = 128; break;
    case 8: if (*width < 64) *width = 64; break;
    case 16: if (*width < 64) *width = 64; break;
    case 32: if (*width < 32) *width = 32; break;
    default: break;
  }
  wide = *width;
  high = *height;
  if (wide == high) return 1;
  if (wide == high * 2) return 1;
  switch (bits) {
    case 4: page_wide = 128; page_high = 128; break;
    case 8: page_wide = 128; page_high = 64; break;
    case 16: page_wide = 128; page_high = 64; break;
    case 32: page_wide = 64; page_high = 32; break;
    default: return 1;
  }
  if (wide >= page_wide && high >= page_high) return 1;
  side = high < wide ? wide : high;
  side_again = side;
  page_side = page_wide < wide ? wide : page_wide;
  over = page_high < high ? high : page_high;
  if (side * side_again < page_side * over) {
    *width = side;
    *height = side_again;
  } else {
    *width = page_side;
    *height = over;
  }
  return 0;
  goto end;
  goto end;
end:;
}

/** 0x002E3C18: the GS's number for a texture's pixels, by its kind at 24 and the bits of a pixel at 26 */
int pixel_format_002E3C18(register const u8 *texture) {
  switch (texture[24]) {
    case 0:
      switch (texture[26]) {
        case 4: return 20;
        case 8: return 19;
        default: return 0;
      }
    case 4: return 2;
    case 1:
      switch (texture[26]) {
        case 16: return 10;
        case 24: return 1;
        case 32: return 0;
        default: return 0;
      }
    case 5: return 49;
    case 2:
      switch (texture[26]) {
        case 4: return 20;
        case 8: return 19;
        default: return 0;
      }
    default: return 0;
  }
  goto end;
  goto end;
end:;
}

/** 0x002E3DA0: the GS's number for the colours of a texture's palette, by its kind at 25 and a colour's bits at 27 */
int palette_format_002E3DA0(register const u8 *texture) {
  switch (texture[25]) {
    case 0:
      return 0;
      break;
    case 2:
      switch (texture[27]) {
        case 32: return 0;
        case 16: return 2;
        default: return 0;
      }
    case 1:
    case 3:
    case 4:
    default:
      return 0;
      break;
  }
  goto end;
  goto end;
end:;
}

/** 0x002E3E70: whether a texture has a palette, by the palette's kind at 25 */
int has_palette_002E3E70(register const u8 *texture) {
  if (texture[25] == 0) return 0;
  return 1;
  goto end;
  goto end;
end:;
}

/** 0x002E5948: a word cleared */
void clear_word_002E5948(u32 *word) {
  *word = 0;
  return;
  return;
}

/** Where a texture's smaller copies are in the GS's memory and how wide each is, three to a register's 64 bits */
typedef struct {
  u64 first : 14, first_wide : 6, second : 14, second_wide : 6, third : 14, third_wide : 6;
} copies;

/** 0x002E5F50: where one of a texture's six smaller copies is in the GS's memory, the first three's put where the caller
 *  says and the others' in the texture's own numbers, each past the cache and then through it */
void set_copy_002E5F50(register const u32 *object, u8 *packet, int copy, u32 place) {
  if (copy < 4) {
    copies *at = (copies *)(packet + 96);
    copies *past = (copies *)((u32)at | 0x20000000);
    if (copy == 1) at->first = past->first = place;
    else if (copy == 2) at->second = past->second = place;
    else if (copy == 3) at->third = past->third = place;
  } else {
    copies *at = (copies *)(object[18] + 112);
    copies *past = (copies *)((u32)at | 0x20000000);
    if (copy == 4) at->first = past->first = place;
    else if (copy == 5) at->second = past->second = place;
    else if (copy == 6) at->third = past->third = place;
  }
  return;
  return;
}
