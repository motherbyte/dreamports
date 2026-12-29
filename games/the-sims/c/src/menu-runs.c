// Twins of three functions of The Sims's boot program, SLUS_205.73, that the main menu is the first part to run: they
// read values one at a time from a run that keeps them short. A count comes first. With its top bit set,
// as many values as it's under 256 follow, each its own, and otherwise one value follows, for as many as it says. Each
// value is a place in the table the object's word at 24 leads to. Each is named by its address in the comment above it.

typedef unsigned int u32;
typedef unsigned char u8;

/** an object that reads such a run */
typedef struct {
  u32 kept[6];
  const u32 *table;
  u8 each, done, count;
  u32 value;
  u32 place, whole_kept, whole, halves;
} reader;

// twins in the version's other files that these call
int next_byte_00134ED0(reader *object);
u32 next_half_00134E80(reader *object);

/** 0x00134B90: a run started from its first byte: its first count, and the value it's for when it's one for them all */
void start_run_00134B90(reader *object) {
  object->done = 0;
  object->whole = 1;
  object->place = 0;
  object->count = next_byte_00134ED0(object);
  if (object->count >> 7) {
    int left = object->count;
    object->each = 1;
    left = -left;
    object->count = left;
  } else {
    object->each = 0;
    if (object->halves != 0) object->value = object->table[next_half_00134E80(object)];
    else object->value = object->table[next_byte_00134ED0(object)];
  }
}

/** 0x00134C60: the next value of a run whose places are half a byte each, and the next count when that was its count's last */
u32 next_of_halves_00134C60(reader *object) {
  u32 value;
  if (object->each == 1) {
    value = object->table[next_half_00134E80(object)];
    object->done++;
    if (object->done >= object->count) {
      u32 next;
      object->done = 0;
      object->count = next_byte_00134ED0(object);
      next = object->table[next_half_00134E80(object)];
      object->each = 0;
      object->value = next;
    }
  } else {
    value = object->value;
    object->done++;
    if (object->done >= object->count) {
      object->done = 0;
      object->count = next_byte_00134ED0(object);
      if (object->count >> 7) {
        int left = object->count;
        object->each = 1;
        left = -left;
        object->count = left;
      } else {
        object->each = 0;
        object->value = object->table[next_half_00134E80(object)];
      }
    }
  }
  return value;
}

/** 0x00134D78: the next value of a run whose places are a byte each, and the next count when that was its count's last */
u32 next_of_bytes_00134D78(reader *object) {
  u32 value;
  if (object->each == 1) {
    value = object->table[next_byte_00134ED0(object)];
    object->done++;
    if (object->done >= object->count) {
      object->done = 0;
      object->count = next_byte_00134ED0(object);
      if (object->count >> 7) {
        int left = object->count;
        object->each = 1;
        left = -left;
        object->count = left;
      } else {
        object->each = 0;
        object->value = object->table[next_byte_00134ED0(object)];
      }
    }
  } else {
    value = object->value;
    object->done++;
    if (object->done >= object->count) {
      object->done = 0;
      object->count = next_byte_00134ED0(object);
      if (object->count >> 7) {
        int left = object->count;
        object->each = 1;
        left = -left;
        object->count = left;
      } else {
        object->each = 0;
        object->value = object->table[next_byte_00134ED0(object)];
      }
    }
  }
  return value;
}
