// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run to make objects
// ready with another function's help: each starts what its object is built on, then gives it a table and values of its
// own. Each is named by its address in the comment above it, with what it reaches where the console keeps it, as
// games/the-sims/c/proof/addresses/logos-made.json names it.

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

// a value the original's compiler was told is with its small ones, which it reaches in one step of its assembler's
#ifdef MATCHING
#define SMALL __attribute__((section(".sdata")))
#else
#define SMALL
#endif

// the tables objects are given as they're made, the two texts the big one starts with one of, the value that says
// which, and one it clears, named by where the original has them
extern const char table_003AE250[], table_003B0DF0[], table_003B0D00[], table_003B0C88[], table_003B0C10[];
extern const char table_003B38C0[], table_003B64A8[], text_003ADFF8[], text_003AE010[];
extern const int value_003AB440;
extern u32 value_003CFD08 SMALL;

void *fill_0034330C(void *start, int byte, u32 count);
char *copy_text_00344800(char *to, const char *from);
u32 *ready_002A07C0(u32 *object);
u32 *ready_00318930(u32 *object);

// an object's word, 16 bits or byte at a distance from its start
typedef struct { int word; } word_at;
typedef struct { u16 half; } half_at;
typedef struct { u8 byte; } byte_at;
#define WORD(at) (((word_at *)((u8 *)object + (at)))->word)
#define HALF(at) (((half_at *)((u8 *)object + (at)))->half)
#define BYTE(at) (((byte_at *)((u8 *)object + (at)))->byte)

/** 0x0015F988: a big object started: nearly every word cleared, its table at 444, the colors and sizes from 268 to 280,
 *  one of them by the value at 0x003AB440, which picks its text at 281 too, and the object given back */
u32 *start_0015F988(u32 *object) {
  WORD(0) = 0;
  WORD(68) = 0;
  WORD(32) = 0;
  WORD(36) = 0;
  WORD(40) = 0;
  WORD(44) = 0;
  WORD(48) = 0;
  WORD(52) = 0;
  WORD(72) = 0;
  WORD(56) = 0;
  WORD(60) = 0;
  WORD(104) = 0;
  WORD(112) = 0;
  WORD(120) = 0;
  WORD(124) = 0;
  WORD(128) = 0;
  WORD(132) = 0;
  WORD(136) = 0;
  WORD(140) = 0;
  WORD(144) = 0;
  WORD(148) = 0;
  WORD(152) = 0;
  WORD(156) = 0;
  WORD(160) = 0;
  WORD(164) = 0;
  WORD(168) = 0;
  WORD(172) = 0;
  WORD(176) = 0;
  WORD(180) = 0;
  WORD(184) = 0;
  WORD(116) = 0;
  WORD(108) = 0;
  WORD(444) = (int)table_003AE250;
  fill_0034330C(&WORD(200), 0, 116);
  WORD(200) = 1;
  WORD(204) = 0;
  WORD(208) = 0;
  WORD(212) = 0;
  WORD(216) = 0;
  WORD(220) = 0;
  WORD(236) = 1;
  BYTE(269) = 255;
  BYTE(268) = 255;
  BYTE(279) = 255;
  WORD(232) = 0;
  WORD(244) = 0;
  BYTE(270) = 40;
  WORD(240) = 0;
  BYTE(271) = 160;
  WORD(248) = 0;
  BYTE(280) = 1;
  WORD(264) = 0;
  BYTE(272) = value_003AB440 == 1 ? 180 : 220;
  BYTE(273) = 50;
  BYTE(274) = 53;
  BYTE(275) = 42;
  BYTE(276) = 143;
  BYTE(277) = 40;
  BYTE(278) = 60;
  if (value_003AB440 == 0) copy_text_00344800((char *)&BYTE(281), text_003ADFF8);
  else copy_text_00344800((char *)&BYTE(281), text_003AE010);
  WORD(336) = 7;
  BYTE(322) = 1;
  WORD(324) = 0;
  WORD(328) = 0;
  WORD(332) = 0;
  HALF(320) = 0;
  WORD(432) = 0;
  WORD(424) = 0;
  WORD(428) = 0;
  WORD(340) = 0;
  WORD(344) = 0;
  WORD(348) = 0;
  WORD(352) = -1;
  WORD(356) = 0;
  WORD(360) = 0;
  WORD(364) = 0;
  WORD(368) = 0;
  WORD(372) = 0;
  WORD(376) = 0;
  WORD(380) = 0;
  WORD(388) = 0;
  WORD(392) = 0;
  value_003CFD08 = 0;
  WORD(396) = 0;
  WORD(188) = 0;
  WORD(440) = WORD(436) = 1;
  WORD(20) = 0;
  return object;
}

/** 0x0017E840: an object made ready as 0x002A07C0 does, with a table of its own at 56, and given back */
u32 *made_0017E840(u32 *object) {
  ready_002A07C0(object);
  object[14] = (u32)table_003B0DF0;
  return object;
}

/** 0x00181100: an object made ready as 0x002A07C0 does, with a table of its own at 56 and its words at 64 and 68
 *  cleared, and given back */
u32 *made_00181100(u32 *object) {
  ready_002A07C0(object);
  object[17] = 0;
  object[14] = (u32)table_003B0D00;
  object[16] = 0;
  return object;
}

/** 0x00181B50: as 0x00181100 does, with another table */
u32 *made_00181B50(u32 *object) {
  ready_002A07C0(object);
  object[17] = 0;
  object[14] = (u32)table_003B0C88;
  object[16] = 0;
  return object;
}

/** 0x00182598: an object made ready as 0x002A07C0 does, with a table of its own at 56 and its words at 64, 68, 80 to
 *  92 and 112 cleared, and given back */
u32 *made_00182598(u32 *object) {
  ready_002A07C0(object);
  object[17] = 0;
  object[14] = (u32)table_003B0C10;
  object[16] = 0;
  object[28] = 0;
  object[20] = 0;
  object[21] = 0;
  object[22] = 0;
  object[23] = 0;
  return object;
}

/** 0x001BD4A8: an object made ready as 0x002A07C0 does, with a table of its own at 56 and its words at 60, 64, 88 and
 *  92 cleared, and given back */
u32 *made_001BD4A8(u32 *object) {
  ready_002A07C0(object);
  object[15] = 0;
  object[14] = (u32)table_003B38C0;
  object[16] = 0;
  object[23] = 0;
  object[22] = 0;
  return object;
}

/** 0x001EF698: an object given the table 0x00318930 gives and then its own, with all ones at 4, and given back */
u32 *made_001EF698(u32 *object) {
  ready_00318930(object);
  ((int *)object)[1] = -1;
  object[0] = (u32)table_003B64A8;
  return object;
}
