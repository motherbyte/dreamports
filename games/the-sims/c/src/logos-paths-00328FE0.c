// Twins of six functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run from 0x00328FE0
// to 0x00331190 and that call others, already made: an object with a tree of its own started, what kind of thing a name
// is, bytes read from what a file keeps ready, a name looked for in a tree, and where a file is taken to pieces. Each is
// named by its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-paths-00328FE0.json names it.

typedef unsigned int u32;
typedef unsigned long long u64;

/** an object that keeps a tree, as far as 0x00328FE0 starts it */
typedef struct { const u32 *table; u32 tree[5]; u32 at_24; } keeper;

/** a file read 4,096 bytes at a time: how many of them are ready, how far into the file it is, and where they are, as
 *  far as 0x0032F0E8 reaches it */
typedef struct {
  u32 at_0[14];
  u32 ready;
  u32 at_60;
  u64 place;
  u32 at_72[2];
  const char *bytes;
} open_file;

/** a text, as an object holds it */
typedef struct { char *text; } string;

/** a branch of a tree kept in the order of its names: the branches of the names before it and after it, and what goes
 *  with its name */
typedef struct branch {
  struct branch *before, *after;
  u32 at_8[4];
  u32 value;
  string name;
} branch;

/** a tree of names, by the branch it starts from */
typedef struct { u32 at_0[2]; branch *first; } name_tree;

// the tables of functions an object of 0x00328FE0's has, the one while it's being started and the one it keeps
extern const u32 table_003C6E80[], table_003CD020[];
// the names 0x00329968 knows
extern const char name_003CCFC0[], name_003CCFC8[], name_003CCFD0[], name_003CCFD8[], name_003CCFE0[], name_003CCFE8[],
  name_003CCFF0[], name_003CCFF8[], name_003CD000[], name_003CD008[], name_003CD010[], name_003CD018[];
// the branch every tree of names ends in
extern branch end_003A1780;

void add_pair_003280D0(u32 first, u32 second);
u32 *start_tree_00320E90(u32 *tree);
int compare_texts_003446BC(const char *one, const char *other);
void clear_pair_0032DCC0(int step, int which);
void *copy_002C72F8(void *to, const void *from, u32 size);
int compare_0031B308(const string *object, const char *other);
int length_00344914(const char *text);
char *copy_letters_00344C60(char *to, const char *from, u32 room);

/** 0x00328FE0: an object with a tree started and put in the list of pairs, and the object given back */
keeper *start_keeper_00328FE0(keeper *object) {
  object->table = table_003C6E80;
  add_pair_003280D0((u32)object, 3);
  object->table = table_003CD020;
  start_tree_00320E90(object->tree);
  object->at_24 = 0;
  return object;
}

/** 0x00329968: which kind a name is of, put where it's wanted, and 1, or 0 when it's none of the twelve known */
int kind_of_00329968(void *object, const char *name, int *kind) {
  if (compare_texts_003446BC(name, name_003CCFC0) == 0 || compare_texts_003446BC(name, name_003CCFC8) == 0) {
    *kind = 1;
  } else if (compare_texts_003446BC(name, name_003CCFD0) == 0 || compare_texts_003446BC(name, name_003CCFD8) == 0 ||
      compare_texts_003446BC(name, name_003CCFE0) == 0 || compare_texts_003446BC(name, name_003CCFE8) == 0) {
    *kind = 3;
  } else if (compare_texts_003446BC(name, name_003CCFF0) == 0 || compare_texts_003446BC(name, name_003CCFF8) == 0) {
    *kind = 2;
  } else if (compare_texts_003446BC(name, name_003CD000) == 0 || compare_texts_003446BC(name, name_003CD008) == 0) {
    *kind = 6;
  } else if (compare_texts_003446BC(name, name_003CD010) == 0 || compare_texts_003446BC(name, name_003CD018) == 0) {
    *kind = 7;
  } else {
    return 0;
  }
  return 1;
}

/** 0x0032DD20: the step of the start-up for everything at once, which clears a pair */
void clear_all_0032DD20(void) { clear_pair_0032DCC0(1, 0xFFFF); }

/** 0x0032F0E8: bytes read from those a file has ready, as many as asked for or as are left, and how many they were */
u32 read_0032F0E8(open_file *file, void *to, u32 many) {
  int from = file->place & 0xFFF;
  u32 left = file->ready - from;
  if (many < left) left = many;
  if (left != 0) {
    copy_002C72F8(to, file->bytes + from, left);
    file->place += left;
  }
  return left;
}

/** 0x00330CC8: the branch of a tree that has a name, with its value put where it's wanted, if anywhere, or 0 when none
 *  has it */
branch *find_00330CC8(const name_tree *tree, const char *name, u32 *value) {
  branch *at = tree->first;
  while (at != &end_003A1780) {
    if (compare_0031B308(&at->name, name) == 0) {
      if (value) *value = at->value;
      return at;
    }
    at = compare_0031B308(&at->name, name) > 0 ? at->before : at->after;
  }
  return 0;
}

// the letters from one place to another copied, 255 at the most, and an end put after them
#define COPY(to, from, end) { \
  many = (end) - (from); \
  if (many >= 256) many = 255; \
  copy_letters_00344C60(to, from, many); \
  (to)[many] = 0; \
}

/** 0x00331190: where a file is taken to pieces, each put where it's wanted, if anywhere: the disk's letter with its
 *  colon, the folders, the name, and what comes after the name's last dot, with the dot */
void split_path_00331190(const char *path, char *disk, char *folder, char *name, char *ending) {
  const char *at, *slash, *dot = 0;
  u32 many;
  if (length_00344914(path) != 0 && path[1] == ':') {
    if (disk) {
      copy_letters_00344C60(disk, path, 2);
      disk[2] = 0;
    }
    path += 2;
  } else if (disk) {
    *disk = 0;
  }
  slash = 0;
  for (at = path; *at; at++) {
    if (*at == '/' || *at == '\\') slash = at + 1;
    else if (*at == '.') dot = at;
  }
  if (slash) {
    if (folder) COPY(folder, path, slash)
    path = slash;
  } else if (folder) {
    *folder = 0;
  }
  if (dot && dot >= path) {
    if (name) COPY(name, path, dot)
    if (ending) COPY(ending, dot, at)
  } else {
    if (name) COPY(name, path, at)
    if (ending) *ending = 0;
  }
}
