// Twins of seven functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run between
// 0x0031B888 and 0x0032F230 and that call others, already made: a letter looked for from a text's end, two objects
// started, two kinds of piece taken from a heap, a value looked for by three numbers and a name, and a file's path
// taken to pieces. Each is named by its address in the comment above it, with what it reaches where the console keeps
// it, as games/the-sims/c/proof/addresses/logos-named-0031B888.json names it.

typedef unsigned int u32;

/** a text, as an object holds it */
typedef struct { const char *text; } string;

/** a heap, which these only hand on */
typedef struct heap heap;

/** a branch of a tree kept in the order of its names, as far as 0x003291F0 reaches it */
typedef struct { u32 at_0[6]; u32 value; } branch;

/** one step on the way to a value: the value when nothing further on has one of its own, and the tree of the next step,
 *  or 0 */
typedef struct { u32 value; const u32 *next; } step;

/** what 0x003291F0 looks in: a tree by the first number, after one word */
typedef struct { u32 at_0; u32 tree[4]; } values;

/** a file with the pieces of its path: the disk, the folders, the name and the ending */
typedef struct { char at_0[84]; char disk[3]; char folder[256]; char name[256]; char ending[256]; } file;

// the table of functions the object 0x0032DE28 starts keeps
extern const u32 table_003CD290[];

// twins in the version's other files that these call
int length_0031B180(const string *object);
u32 *made_001EF698(u32 *object);
void *take_00326A30(heap *in, u32 size, u32 multiple, u32 more, u32 more_too);
void *take_at_00326C28(heap *in, void *piece, u32 size, u32 more, u32 more_too);
u32 *find_00321828(const u32 *tree, u32 key, u32 *value);
branch *find_00330CC8(const u32 *tree, const char *name, u32 *value);
u32 *start_keeper_00328FE0(u32 *object);
void split_path_00331190(const char *path, char *disk, char *folder, char *name, char *ending);
int length_00344914(const char *text);
char *copy_text_00344800(char *to, const char *from);

/** 0x0031B888: where in an object's text a letter is last, or -1 when it isn't there */
int last_0031B888(const string *object, char letter) {
  int i = length_0031B180(object) - 1;
  const char *at = object->text + i;
  for (; i >= 0; i--, at--) {
    if (*at == letter) return i;
  }
  return -1;
}

/** 0x003231D8: an object started, with the two objects in it at 0 and 20, and its words at 48 and 56 cleared, and given
 *  back */
u32 *start_003231D8(u32 *object) {
  made_001EF698(object);
  made_001EF698(object + 5);
  object[12] = 0;
  object[14] = 0;
  return object;
}

/** 0x00326A10: a piece of a heap taken at a multiple of a number, with nothing more asked for */
void *take_00326A10(heap *in, u32 size, u32 multiple) { return take_00326A30(in, size, multiple, 0, 0); }

/** 0x00326C08: a piece of a heap taken where it's asked for, with nothing more asked for */
void *take_at_00326C08(heap *in, void *piece, u32 size) { return take_at_00326C28(in, piece, size, 0, 0); }

// a place taken back from a number of 64 bits, which the original does in no instruction of its own
#ifdef MATCHING
#define TAKE_BACK(place, number) __asm__("" : "=r"(place) : "0"(number))
#else
#define TAKE_BACK(place, number) ((place) = (const step *)(u32)(number))
#endif

/** 0x003291F0: the value kept for three numbers and a name, or that of the last step found on the way to it, or 0 when
 *  the first number isn't there */
u32 value_003291F0(const values *in, u32 first, u32 second, u32 third, const char *name) {
  u32 value = 0;
  const step *at, *place;
  // where the last step is, as a number of 64 bits: the original has it in another register than `at`
  long long last;
  const branch *named;
  const u32 *found = find_00321828(in->tree, first, 0);
  if (!found) goto done;
  at = (const step *)found[7];
  last = (int)at;
  if (!at->next) goto ended;
  found = find_00321828(at->next, second, 0);
  if (!found) goto missing;
  at = (const step *)found[7];
  last = (int)at;
  if (!at->next) goto ended;
  found = find_00321828(at->next, third, 0);
  if (!found) goto missing;
  at = (const step *)found[7];
  last = (int)at;
  if (!at->next) goto ended;
  named = find_00330CC8(at->next, name, 0);
  if (!named) goto missing;
  value = named->value;
  goto done;
ended:
  TAKE_BACK(place, last);
  value = place->value;
  goto done;
missing:
  value = at->value;
done:
  return value;
}

/** 0x0032DE28: an object started as 0x00328FE0 does, given a table of its own, and given back */
u32 *start_0032DE28(u32 *object) {
  start_keeper_00328FE0(object);
  object[0] = (u32)table_003CD290;
  return object;
}

/** 0x0032F230: a path taken to pieces in a file's own places for them, with the ending kept without its dot */
void name_0032F230(file *of, const char *path) {
  split_path_00331190(path, of->disk, of->folder, of->name, of->ending);
  if (length_00344914(of->ending) != 0 && of->ending[0] == '.') copy_text_00344800(of->ending, of->ending + 1);
}
