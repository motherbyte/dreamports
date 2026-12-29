// Twins of seven functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x0034AB58
// to 0x00359978: small steps of the C library its makers were given and of the console's own, which make the three
// files every program has ready, and clear or look at what says a part of the library is in. Each is named by its
// address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/library-starts-0034AB58.json names it.

typedef unsigned char u8;
typedef unsigned int u32;

/** a part of the program, in the list 0x001F3258 puts it at the start of */
typedef struct { u32 words[6]; } listed;

/** a file as the library keeps it */
typedef struct { u32 words[22]; } file;

/** the C library's own values, as far as 0x0034AB58 knows them */
typedef struct {
  u32 at_0[14];
  int ready;
  const void *at_end;
  u32 at_64[102];
  void *more;
  int many;
  file *files;
  file first[3];
} library;

// what the program does with its files as it ends
extern const u8 code_0034AB38[];
// the C library's own values
extern const u32 *value_003A5BDC;
// a version of the console's library, and what two parts of it are kept by
extern const u8 text_003A6064[];
extern const u8 *text_003A6120, *text_003A612C;
extern int value_003A610C, value_003A6128;
// a part of the program, and where its entries start
extern listed part_004E08D8;
extern const u32 entries_003A7AAC[];
extern u8 text_004DF168[], text_004DF5E8[];

// twins in the version's other files that these call
void ready_0034A990(file *made, int flags, int number, void *library);
int compare_00343174(const u8 *one, const u8 *other, u32 count);
void *fill_0034330C(void *start, int byte, u32 count);
void put_first_001F3258(u32 first, listed *part);

// The original hands 0x0034B570 the library's own values, which it never looks at, so its twin takes nothing and only
// `match`'s build hands them over.
#ifdef MATCHING
u32 where_0034B570(const u32 *library);
#define WHERE(library) where_0034B570(library)
#else
u32 where_0034B570(void);
#define WHERE(library) where_0034B570()
#endif

/** 0x0034AB58: the C library's own values started, with the three files every program has made ready */
void start_library_0034AB58(library *made) {
  made->at_end = code_0034AB38;
  made->ready = 1;
  ready_0034A990(&made->first[0], 4, 0, made);
  ready_0034A990(&made->first[1], 9, 1, made);
  ready_0034A990(&made->first[2], 10, 2, made);
  made->more = 0;
  made->many = 3;
  made->files = &made->first[0];
}

/** 0x0034B5B0: what 0x0034B570 gives for the C library's own values */
u32 where_0034B5B0(void) { return WHERE(value_003A5BDC); }

/** 0x00352568: whether the four letters at 0x004DF168, those at 0x003A6064 and those 0x003A6120 leads to differ, each
 *  from both others */
int all_differ_00352568(void) {
  const u8 *one = text_003A6064, *other = text_004DF168;
  int differ = 0;
  if (compare_00343174(other, one, 4) != 0 && compare_00343174(other, text_003A6120, 4) != 0 &&
      compare_00343174(one, text_003A6120, 4) != 0) differ = 1;
  return differ;
}

/** 0x003525F8: the value at 0x003A610C and the four letters at 0x004DF168 cleared */
int clear_003525F8(void) {
  value_003A610C = 0;
  fill_0034330C(text_004DF168, 0, 4);
  return 0;
}

/** 0x00355A38: whether the four letters at 0x004DF5E8, those at 0x003A6064 and those 0x003A612C leads to differ, each
 *  from both others */
int all_differ_00355A38(void) {
  const u8 *one = text_003A6064, *other = text_004DF5E8;
  int differ = 0;
  if (compare_00343174(other, one, 4) != 0 && compare_00343174(other, text_003A612C, 4) != 0 &&
      compare_00343174(one, text_003A612C, 4) != 0) differ = 1;
  return differ;
}

/** 0x00355AC8: the value at 0x003A6128 set to -1 and the four letters at 0x004DF5E8 cleared */
int clear_00355AC8(void) {
  value_003A6128 = -1;
  fill_0034330C(text_004DF5E8, 0, 4);
  return 0;
}

/** 0x00359978: the program's own part put at the start of the list of its parts */
void put_own_00359978(void) { put_first_001F3258((u32)entries_003A7AAC, &part_004E08D8); }
