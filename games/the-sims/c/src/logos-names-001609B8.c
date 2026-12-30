// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x001609B8
// and 0x00160D58 and that call another, already made: a thing looked up by a text in one of an object's lists and then
// in a row.

typedef unsigned char u8;
typedef unsigned int u32;

// what these reach by its address, named by where the original has it
extern const char text_003AE070[], text_003AE108[];
extern const char text_003AE080[];
extern const void *row_0035F358;

// twins in logos-objects-002A8A30.c that these call
const void *found_002A95E0(const void *object, const char *text);
const void *found_002A9718(void *unused, const void *all, const char *text);

/** 0x001609B8: what goes with the text at 0x003AE070 in an object's list at 104 and then in the row at 0x0035F358, or
 *  the text at 0x003AE080 when there is none */
const void *lookup_001609B8(const u32 *object, const char *name) {
  const void *found = found_002A95E0((const void *)object[26], text_003AE070);
  const void *thing = found_002A9718((void *)row_0035F358, found, name);
  const void *one;
  if (thing == 0) return text_003AE080;
  one = *(const void *const *)thing;
  return *(const void *const *)one;
}

/** 0x00160D58: what goes with the text at 0x003AE108 in an object's list at 104 and then in the row at 0x0035F358, or
 *  the text at 0x003AE080 when there is none */
const void *lookup_00160D58(const u32 *object, const char *name) {
  const void *found = found_002A95E0((const void *)object[26], text_003AE108);
  const void *thing = found_002A9718((void *)row_0035F358, found, name);
  const void *one;
  if (thing == 0) return text_003AE080;
  one = *(const void *const *)thing;
  return *(const void *const *)one;
}
