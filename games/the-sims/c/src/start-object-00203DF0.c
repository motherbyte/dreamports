// Twins of two functions of The Sims's boot program, SLUS_205.73, that call no other: one starts a small object cleared
// with one word kept, and one sets the 16 bits at 44 of an object. Each is named by its address in the comment above it.

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/** 0x00203DF0: an object's first five words cleared and its word at 20 set to a value, and the object given back */
u32 *start_00203DF0(u32 *object, u32 value) {
  u32 *middle = object + 2;
  middle[0] = 0;
  middle[1] = 0;
  middle[2] = 0;
  object[5] = value;
  object[0] = 0;
  object[1] = 0;
  return object;
}

/** 0x002040B0: the 16 bits at 44 of an object set to a value */
void set_16_002040B0(u8 *object, u16 value) { *(u16 *)(object + 44) = value; }
