// A program of the project's own for npm run test:stack: functions that leave values on the console's stack, and one
// that reads a struct it never fills, so what it copies is what they left there. Each function is at the address its
// comment names in the made-up cartridge.

struct Box { int a, b, c, d; };

// where the console keeps them, as the made-up cartridge places them: no file defines them
extern int gKept, gOther, gInner, gDone;
extern int gOut[4];
// what the BIOS left on the stack after a division and after a copy, as Look finds it, and what each worked out
extern int gSplit, gFill, gFilled[2], gUnder, gSplitLeft[6], gFillLeft[6];
extern int gMore, gFirst, gSecond, gThrough, gSeen, gSeed, gLocal, gPass, gWrap, gHanded;
// memory the console has far from where a Dreamport keeps it, as a save's flash is
extern char gFar[];
// what each of the later functions left on the stack, as Look finds it
struct Left { int word[6]; };
extern int gThroughLeft[6], gFarLeft[6], gLocalLeft[6], gPassLeft[6], gHandLeft[6], gHoldLeft[6], gFieldLeft[6], gPickLeft[6], gSpareLeft[6];
// what Hold is handed, the box Field is handed, and which way Pick went
extern int gHeld, gPick, gSpared;
// what Wider, Wide and Four keep the addresses of
extern int gWider[6], gWide[6], gFour[4];
extern struct Box gBox;
// what Top finds from its own frame's start up, and a value it keeps across its call
extern int gTop, gTopLeft[6];
// the two words Twice may keep the address of, and what it left (#2216)
extern int gTwiceA, gTwiceB, gTwiceLeft[6];
// a struct of the program's own with a 16-bit field 6 bytes in, as a task's own memory is named, the pointer to it the
// program keeps in memory, what Data saw of the field and what it left (#2218)
struct Slot { unsigned short parent, prev, next, data; };
extern struct Slot gSlotOwn, *gSlot;
extern int gSlotSeen, gSlotLeft[6];
// the field through a macro, as a game reads a task's through one
#define DATA_OF(slot) ((slot)->data)
// what Within saw of the field its test read, and what it left; the numbers Heavy keeps and Beside works out, and what
// Heavy left under Beside (#2241)
extern int gWithinSeen, gWithinLeft[6], gHeavy[6], gBesideLeft[6];
// what Probe gives back, and what Sense left on the stack, as Low finds it (#2224)
extern int gProbe, gSenseLeft[6];
typedef int (*Probe_)(int pos, int other, int layer, unsigned char *out);
// a const struct whose field holds a shift count, and what Shift and Spill keep and left (#2316)
struct ShiftInfo { unsigned int pad[7]; unsigned char shift; };
extern const struct ShiftInfo gShiftInfo;
extern int gShifted, gShiftLeft[6], gSpilled, gSpill, gSpillLeft[6];
// what Lift keeps and left (#2408)
extern int gLifted, gLiftLeft[6];
// what Fork keeps and left, each way (#2661)
extern int gForked, gForkLeft[6], gForkLeft2[6];
// what Give hands on and left (#2734)
extern int gGiven, gGiveLeft[6];

void Inner(void);
void Push(void);
void Copy(struct Box *box);
// the BIOS's division and its copy, each through a stub of the cartridge's, a swi and back
int Div(int num, int denom);
void CpuSet(const void *src, void *dest, unsigned int control);

/** Inner, 0x08000280: a leaf, which pushes nothing. */
void Inner(void) { gInner++; }

/** Push, 0x08000240: keeps an address of its own across its call, so it saves its caller's register first. */
void Push(void) {
  int *other = &gOther;
  Inner();
  *other = 2;
}

/** Keep, 0x08000200: keeps gKept's address across its call, in the register Push saves. */
void Keep(void) {
  int *kept = &gKept;
  Push();
  *kept = 1;
}

/** Copy, 0x08000300: the box's four words, as they are. */
void Copy(struct Box *box) {
  gOut[0] = box->a;
  gOut[1] = box->b;
  gOut[2] = box->c;
  gOut[3] = box->d;
}

/** Read, 0x080002C0: a box on its stack with one word set, where Keep and Push left theirs. */
void Read(void) {
  struct Box box;
  box.a = 5;
  Copy(&box);
}

/** Deep, 0x08000380: keeps two addresses across its call, so it saves two of its caller's registers. */
void Deep(void) {
  int *first = &gFirst;
  int *second = &gSecond;
  Inner();
  *first = 1;
  *second = 2;
}

/** Through, 0x080003C0: calls the function it's handed, through a pointer, keeping an address across the call. */
void Through(void (*function)(void)) {
  int *through = &gThrough;
  function();
  *through = 3;
}

/** Far, 0x08000400: keeps a pointer it's handed across its call, in a register Deep saves. */
void Far(char *far) {
  Deep();
  if (far) gSeen++;
}

// a sum written by a macro, as a game reads a register through one
#define SUM(a, b) ((a) + (b))

/** Local, 0x08000440: keeps a value it worked out from memory across its call, in a register Deep saves, assigned
 *  through a function-like macro. */
void Local(void) {
  int local;
  local = SUM(gSeed, gSeen);
  Deep();
  gLocal = local;
}

/** Pass, 0x08000480: keeps an address of its own across its call, and leaves the rest of its caller's registers. */
void Pass(void) {
  int *pass = &gPass;
  Deep();
  *pass = 4;
}

/** Wrap, 0x080004C0: Pass a call further down than anything else goes. */
void Wrap(void) {
  Pass();
  gWrap++;
}

/** Take, 0x08000600: six words, as they are. */
void Take(struct Left *left, int *out) {
  int i;
  for (i = 0; i < 6; i++) out[i] = left->word[i];
}

/** Look, 0x08000640: six words of its stack with one set, where the function before it left its own. */
void Look(int *out) {
  struct Left left;
  left.word[0] = 5;
  Take(&left, out);
}

/** Hand, 0x08000700: the twin of a routine the cartridge has in assembly (routines.s), whose frame isn't the one the
 *  console's compiler gives this C. */
void Hand(int *out) {
  Inner();
  *out = 7;
}

/** Split, 0x08000900: keeps an address across a division by the BIOS, which pushes r2 and where the stub goes back to
 *  on the game's stack, under Split's own pushes. Nothing in the C says what r2 holds then. */
void Split(void) {
  int *split = &gSplit;
  *split = Div(gSeed, 3);
}

/** Fill, 0x08000940: keeps an address across a copy by the BIOS, which pushes r2, the copy's third value, and where
 *  the stub goes back to, and then for its own routine where that goes back to in the BIOS and two of the registers
 *  Fill and Main keep. */
void Fill(void) {
  int *fill = &gFill;
  CpuSet(&gSeed, gFilled, 0x04000001);
  *fill = 8;
}

/** Poke, 0x08000980: a word set just under the box it's handed. */
void Poke(int *box) { box[-1] = 9; }

/** Under, 0x080009C0: a division by the BIOS, which takes the stack 8 bytes under Under's box, and then a word set in
 *  those 8 bytes, which are the stack's own from then on, as the function check has it (../../gba/twin.mjs). */
void Under(void) {
  int box[2];
  gUnder = Div(gSeed, 3);
  Poke(box);
}

/** Again, 0x08000800: Keep, then Read over what Keep's calls left, keeping an address of its own across both, another
 *  than Main keeps, as one call of the function check makes them (../../gba/twin.mjs). */
void Again(void) {
  int *wrap = &gWrap;
  Keep();
  Read();
  *wrap = 2;
}

/** Top, 0x08000880: six words of its stack from its frame's start: its box, one word set, and above it the register it
 *  saved for whoever called it and where it goes back to, which only the function check's own call gives it
 *  (../../gba/twin.mjs). */
void Top(void) {
  int *top = &gTop;
  struct Box box;
  box.a = 5;
  Take((struct Left *)&box, gTopLeft);
  *top = 6;
}

/** Hold, 0x08000A00: keeps the pointer it's handed across its call, in a register Deep saves, or an address of its own
 *  frame when it's handed none, so the register holds the parameter set with = (#2117). */
void Hold(int *held) {
  int own;
  if (held == 0) held = &own;
  Deep();
  *held = 3;
}

/** Field, 0x08000A40: keeps the address of a word of the box it's handed across its call, the parameter with a number
 *  added, in a register Deep saves, and hands it on (#2117). */
void Field(struct Box *box) {
  int *c = &box->c;
  Deep();
  Poke(c);
}

/** Pick, 0x08000AC0: keeps a number it worked out from memory across its call of Inner, and then goes by it, so at each
 *  call of Deep, which saves it, the register still holds the number of the case it's in, which only the branch says
 *  (#2119). */
void Pick(void) {
  int side = gSeed >> 1;
  Inner();
  switch (side) {
    case 3: Deep(); gPick = 1; break;
    case 5: Deep(); gPick = 2; break;
  }
}

/** Spare, 0x08000B00: divides twice by the BIOS with the pointer it's handed still in r2, which the BIOS pushes each
 *  time and the first division leaves as it was (#2120). */
void Spare(int num, int denom, int *out) {
  Div(num, denom);
  *out = Div(denom, num);
}

/** Four, 0x08000B40: keeps four numbers it read across its call, so it saves four of its caller's registers. */
void Four(void) {
  int a = gFour[0], b = gFour[1], c = gFour[2], d = gFour[3];
  Inner();
  gFour[0] = d;
  gFour[1] = c;
  gFour[2] = b;
  gFour[3] = a;
}

/** Wide, 0x08000B80: keeps six numbers it read across its call of Inner, so it saves two of its caller's high registers
 *  through low ones, and calls Four before it reads them, so Four saves its caller's high registers as Wide started
 *  (#2120). */
void Wide(void) {
  int a, b, c, d, e, f;
  Four();
  a = gWide[0];
  b = gWide[1];
  c = gWide[2];
  d = gWide[3];
  e = gWide[4];
  f = gWide[5];
  Inner();
  gWide[0] = f;
  gWide[1] = e;
  gWide[2] = d;
  gWide[3] = c;
  gWide[4] = b;
  gWide[5] = a;
}

/** Wider, 0x08000C00: keeps six numbers it worked out from memory across its call of Wide, two of them in high
 *  registers, each a local of its own. */
void Wider(void) {
  int a = gWider[0] + 1, b = gWider[1] + 2, c = gWider[2] + 3, d = gWider[3] + 4, e = gWider[4] + 5, f = gWider[5] + 6;
  Wide();
  gWider[0] = a;
  gWider[1] = b;
  gWider[2] = c;
  gWider[3] = d;
  gWider[4] = e;
  gWider[5] = f;
}

/** Twice, 0x08000D00: keeps an address it sets in one of two places, by the seed, across its call, in a register Deep
 *  saves, so the register holds the local wherever every place that can have set it last is one of its = (#2216). */
void Twice(void) {
  int *twice = &gTwiceA;
  if (gSeed & 1) twice = &gTwiceB;
  Deep();
  *twice = 4;
}

/** Data, 0x08000D40: keeps the 16-bit field it reads through the pointer in memory across its call, in a register Deep
 *  saves, where no local of a word holds it, so only the C's read of the field says what the register holds (#2218). */
void Data(void) {
  unsigned short data = DATA_OF(gSlot);
  Deep();
  gSlotSeen = data;
}

/** Within, 0x08001140: whether the field of the slot it's handed is from top to eight past it. The compiler loads the
 *  field for the test straight into a register Deep saves and keeps it there for the local it sets after, which the
 *  test's read already gave, so only the test says what the register holds at the call (#2241). */
int Within(struct Slot *slot, int top) {
  unsigned short seen;
  if (!(top <= slot->data && slot->data <= top + 8)) return 0;
  seen = slot->data;
  Deep();
  gWithinSeen = seen;
  return 1;
}

/** Heavy, 0x08001180: keeps five numbers across its call, so it saves three of its caller's high registers too. */
void Heavy(void) {
  int a = gHeavy[0], b = gHeavy[1], c = gHeavy[2], d = gHeavy[3], e = gSeed;
  Inner();
  gHeavy[5] = a + b + c + d + e;
}

/** Beside, 0x08001200: Within's test with seven numbers kept across its call of Heavy, so the compiler loads the field
 *  into a low register and moves it to r10, which no load writes, for the local it sets after; then a look at what
 *  Heavy left, which saved r10 (#2241). */
int Beside(struct Slot *slot, int top, int *out, int more) {
  int a = gSeed, b = gProbe, c = gSlotSeen;
  unsigned short seen;
  if (!(top <= slot->data && slot->data <= top + 8)) return 0;
  seen = slot->data;
  Heavy();
  Look(gBesideLeft);
  out[0] = a + more + top + b + c;
  out[1] = b + top + more + a * c;
  out[2] = a * b + more * c + top;
  out[3] = top - a - b - c - more;
  gWithinSeen = seen;
  return 1;
}

/** Probe, 0x08000E00: gProbe, with a number where it's handed a place for one. */
int Probe(int pos, int other, int layer, unsigned char *out) {
  *out = 1;
  return gProbe;
}

/** Sense, 0x08000E40: up to three probes, each a step further on or back, keeping seven numbers across their calls,
 *  so the console's compiler has no register left for offset and gives it a word of the frame. It stores it there where
 *  offset is read after another probe, and where it's read once, by the call that follows, it keeps it in a register
 *  and leaves the frame's word as it was (#2224). */
int Sense(int pos, int other, int layer, int step, unsigned char *out, Probe_ probe) {
  unsigned char box[4];
  unsigned char *found;
  int result;
  int offset;
  if (out == 0) out = box;
  found = &box[0];
  found++;
  result = probe(pos, other, layer, found);
  if (result == 0) {
    result = probe(pos + step, other, layer, found);
    if (result == 0) {
      offset = step * 2;
      result = probe(pos + offset, other, layer, found);
      *out = *found;
      out[1] = 0;
      return step > 0 ? result - pos % 8u : result + pos % 8u;
    }
    *out = *found;
    out[1] = 0;
    return step > 0 ? result - 8 - pos % 8u : result + 8 + pos % 8u;
  } else if (result == 8) {
    *out = *found;
    offset = -step;
    result = probe(pos + offset, other, layer, found);
    if (result == 8) {
      *out = *found;
      offset -= step;
      result = probe(pos + offset, other, layer, found);
      *out = *found;
      out[1] = 0;
      return step > 0 ? result - 16 - pos % 8u : result + 16 + pos % 8u;
    }
    *out = *found;
    out[1] = 0;
    return step > 0 ? result - 24 - pos % 8u : result + 24 + pos % 8u;
  }
  *out = *found;
  return step > 0 ? result - 32 - pos % 8u : result + 32 + pos % 8u;
}

/** Low, 0x08001080: six words of its stack with one set, as Look, from further down, where Sense kept its frame. */
void Low(int *out) {
  struct { int word[13]; } low;
  low.word[0] = 5;
  Take((struct Left *)&low.word[0], out);
}

/** Shift, 0x080012C0: shifts a parameter by a byte read from a const global struct and keeps it across a call. */
void Shift(unsigned short count) {
  Probe(count << gShiftInfo.shift, 0, 0, (unsigned char *)&gSpilled);
  Deep();
  gShifted = count << gShiftInfo.shift;
}

/** Spill, 0x08001340: keeps nine values live so the compiler spills its pointer parameter at entry outside locals. */
void Spill(int *out, int a, int b, int c) {
  int pad[4];
  int v0 = a + 1;
  int v1 = b + 2;
  int v2 = c + 3;
  int v3 = a + 4;
  int v4 = b + 5;
  int v5 = c + 6;
  int v6 = a + 7;
  int v7 = b + 8;
  int v8 = c + 9;
  pad[0] = v0;
  Inner();
  *out = v0 + v1 + v2 + v3 + v4 + v5 + v6 + v7 + v8 + pad[0];
}

/** Lift, 0x08001540: keeps a parameter shifted left by a number across a call, as a u16 made a fixed-point number. */
void Lift(unsigned short count) {
  Probe(count << 8, 0, 0, (unsigned char *)&gLifted);
  Deep();
  gLifted = count << 8;
}

/** Fork, 0x08001580: keeps one of two numbers across a call, by the way it went, in a local too small for the
 *  debugging records to name its register, so only the numbers say what the register holds (#2661). */
void Fork(int way) {
  unsigned short kept;
  kept = 0x480;
  if (way) {
    kept = 0x1234;
  }
  Deep();
  gForked = kept;
}

/** Given, 0x08001600: keeps an address of its own across its call, so it saves its caller's register first. */
void Given(int given) {
  int *kept = &gGiven;
  Deep();
  *kept = given;
}

/** Give, 0x080015C0: hands Given a number it keeps for after the call too. The C adds to it in place, so no assignment
 *  says what its register holds, only that the register was copied into the call's argument (#2734). */
void Give(void) {
  int given = gSeed;
  given += gLifted;
  Given(given);
  gSpared += given;
}

/** More, 0x08001400: runs Shift, Spill, Lift, Fork, each way, and Give, and looks at what each left on the stack
 *  (#2316). */
void More(void) {
  Shift(3);
  Look(gShiftLeft);
  Spill(&gSpill, 1, 2, 3);
  Low(gSpillLeft);
  Lift(3);
  Look(gLiftLeft);
  Fork(1);
  Look(gForkLeft);
  Fork(0);
  Look(gForkLeft2);
  Give();
  Look(gGiveLeft);
}

/** Senses, 0x080010C0: Beside, then Sense the way that stores offset in its frame, then the way that keeps it in a
 *  register, followed by a look at what they left, where the first one's offset is still there. */
void Senses(void) {
  Beside(&gSlotOwn, 0x2240, gHeavy, 3);
  gProbe = 8;
  Sense(1, 2, 3, 5, (unsigned char *)0, Probe);
  gProbe = 0;
  Sense(1, 2, 3, 5, (unsigned char *)0, Probe);
  Low(gSenseLeft);
  More();
}

/** Slots, 0x08000D80: sets the program's own slot's field and the pointer to it in memory, then Data, and with the
 *  field set again Within, each followed by a look at what it left, and Senses, for Params, which has no room for
 *  more. */
void Slots(void) {
  gSlotOwn.data = 0x2218;
  gSlot = &gSlotOwn;
  Data();
  Look(gSlotLeft);
  gSlotOwn.data = 0x2241;
  Within(&gSlotOwn, 0x2240);
  Look(gWithinLeft);
  Senses();
}

/** Params, 0x08000C80: Hold, Field, Pick, Spare, Twice, Slots and Wider, each but the last two followed by a look at
 *  what it left, for Main, which has no room for more. */
void Params(void) {
  Hold(&gHeld);
  Look(gHoldLeft);
  Field(&gBox);
  Look(gFieldLeft);
  Pick();
  Look(gPickLeft);
  Spare(gSeed, 3, &gSpared);
  Look(gSpareLeft);
  Twice();
  Look(gTwiceLeft);
  Slots();
  Wider();
}

/** Main, 0x08000740: Keep, then Read, at the same depth, and then each of the rest, with two addresses kept across
 *  them all. */
void Main(void) {
  int *done = &gDone;
  int *more = &gMore;
  gSeed = 7;
  Keep();
  Read();
  Through(Deep);
  Look(gThroughLeft);
  Far(gFar);
  Look(gFarLeft);
  Local();
  Look(gLocalLeft);
  Wrap();
  Look(gPassLeft);
  Hand(&gHanded);
  Look(gHandLeft);
  Split();
  Look(gSplitLeft);
  Fill();
  Look(gFillLeft);
  Params();
  *done = 1;
  *more = 1;
}
