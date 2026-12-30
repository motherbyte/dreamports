// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x00208108 and 0x00272D60: letters of a text taken from another text's first word, and a text from one place on
// compared with another. Each is named by its address in the comment above it.

typedef unsigned int u32;

/** a text, as logos-texts-00198528.c lays it out */
typedef struct { char *letters; int size; } text;

// twins in the version's other files that these call
int first_word_00208078(const int *object);
void add_00207F70(text *object, const char *letters, int count);
int inner_first_0026F0E8(int **object);
u32 inner_at_4_00273560(int **object);
int compare_00270200(int **object, u32 from, const char *letters, u32 count, u32 length);

/** 0x00208108: letters added to the end of a text, as many as asked for, taken from another text's first word */
void add_text_00208108(text *object, const int *other, int count) {
  add_00207F70(object, (const char *)first_word_00208078(other), count);
}

/** 0x00272D60: a text from one place on compared with all of another, as many letters as asked for but no more than
 *  are left in the first, 0 when they're the same and end together, less when the text comes first, more when the
 *  letters do */
int compare_text_00272D60(int **object, int **other, u32 from, u32 count) {
  u32 length = inner_at_4_00273560(object) - from < count ? inner_at_4_00273560(object) - from : count;
  return compare_00270200(object, from, (const char *)inner_first_0026F0E8(other), length,
                          inner_at_4_00273560(other));
}
