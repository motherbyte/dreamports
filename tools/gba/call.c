// Calls single functions of the original in the reference emulator, on the contributor's computer only, for the
// function check, `npm run dp -- twin` (twin.mjs): each call starts from the memory the one before left, with the
// values the check changed, and what comes back is what the call changed, so the twin's call can be compared with it
// byte for byte. `npm run dp -- setup` builds this against mGBA's library (build.mjs).
//
// call ROM
//   ROM  the contributor's copy, only ever read
//
// It's told what to do on stdin and answers on stdout, in 32-bit numbers, low byte first. The memory it speaks of is
// the console's five memories one after another, the image: the 256 KB of work memory at 0x02000000, the 32 KB at
// 0x03000000, the palette at 0x05000000, the 96 KB of video memory at 0x06000000 and the sprites' list at 0x07000000.
//
//   'f' frames          plays that many frames from where the game is. Answers 0.
//   'i'                 answers where the stack of a call starts, how long the cartridge is, what r4 to r11 hold
//                       as a call starts, as the game left them, and where a call goes back to, in lr.
//   'm'                 answers the image.
//   's' image           puts the image in the console's memory. Answers 0.
//   'u'                 takes the last call back, with what was changed for it. Answers 0.
//   'g' register        which register the calls after it give back, as a hand-written routine's twin says it
//   'b' address nth     a comparison of the function's own the calls after it are asked about, the nth time it's made,
//                       and 0 0 for none: their answers then have the comparisons made in the last call before it
//                       gives what it gives (twin.mjs, #1710): r0 at first. Answers 0.
//   'h' count [value]   what r4 and up hold as the calls after it start, as a hand-written routine's twin says it takes
//                       them (twin.mjs, #1728), each an argument the check can change like the first four; with a count
//                       of 0, as at first, they hold what the console's state does. Answers 0.
//   'a' follow          whether the calls after it follow a read or write where no halfword or word starts, as the
//                       processor does it (1), or leave a call that makes one as one a twin can't follow (0, as at
//                       first). Answers 0.
//   'c' address span r0 r1 r2 r3 limit onStack [words] changes [address bytes value]
//                       changes those values, the display's status at 0x04000004 and its line at 0x04000006 among them,
//                       and the link port registers, 0x04000120 to 0x04000128, for this call only, then calls the
//                       function at the address, odd for Thumb code, `span`
//                       bytes long, with its first four arguments in the registers and the rest on the stack, and
//                       lets it run up to `limit` instructions. Answers:
//                         how it ended: 0 it came back, 1 it didn't within the limit, 2 it left what a twin can follow,
//                           3 it came back, but a DMA the console's clock started wrote to the image on the way,
//                           4 it came back, but ran code or loaded a constant beside its code from bytes of the work
//                           memory the check itself had changed, which no twin can follow (#2150)
//                         what it gave back, in r0 or the register 'g' named, and how many instructions it ran
//                         the first address of the hardware's registers it used, or 0
//                         the address it left for, when it ended with 2
//                         how many values it read, how many numbers it loaded from the cartridge, how many times it
//                         compared two values, how many stretches of the image it changed
//                         each value read, its address and bytes; each number; the two values of each comparison;
//                         each stretch, where in the image, how long, and its bytes
//                         how many of the function's own instructions ran, and each, its address and which ways it
//                         went on: 2 somewhere else, as a branch taken does, 4 to the instruction after it, or both
//                         how many comparisons of the function's own it made, and each: its address, 0 for a cmp or
//                         1 for a tst, with 256 added where a value was worked out from what a called function gave
//                         back and 65536 times which time in the call it was made there, a loop's first few passes
//                         each one of its own (#2399), its two values, and where each came from, as from[] below
//                         keeps it: its kind, bytes and how many steps since (in one word), where, and each of ten
//                         steps, a kind and a number; how many instructions into the call it was made; and where each
//                         value's second came from, as also[] below keeps it
//                         how many stores of the function's own it made whose address came from somewhere, and each:
//                         its address, where it wrote, how many bytes, how many instructions into the call, and where
//                         its address came from, as a comparison's values (#2170)
//                         how many places it read through an address that came from somewhere, in its own code or
//                         a function it called, and each: where, how many bytes, and where its address came from
//                         whether it made the comparison 'b' asked about (1) or not (0), and if it did: 0 for a cmp
//                         or 1 for a tst, its two values, how many comparisons were made in the last call of the
//                         function's own before it, the last of them, and each as those of its own above, and what
//                         that call had in r0 to r3, each the number and where it came from (#2185)
//                       The instructions, comparisons, stores and places read are said for a call that didn't come
//                       back too.
//                         whether it read what the link port received (1) or not (0)
//                       A call that didn't come back is taken back at once, and changes nothing.
//   't' top             the stack the calls after it start on: an address, or 0 for the game's own. Answers 0.
//   'w' count [address] the functions to see start in play, each by its address. Answers 0.
//   'k' rest [starts]   which of the starts a play answers come with their memory from now on, a word for each function
//                       of 'w', which has them all come with it: bit n is its 3^n-th start, and the top bit its starts
//                       in the play's last frame. The others are answered with none, or with `rest` 0 not at all.
//                       Answers 0.
//   'p' frames [buttons] sets [frame address bytes value]
//                       starts the console again and plays that many frames from power-on, as the proof tools play a
//                       recording (original.c): the buttons held at each frame, a bit a button as KEYINPUT has them,
//                       and values written to the work memory as a frame starts, in the order of their frames. Each
//                       time the processor reaches a function of 'w', it counts, and at its 1st, 3rd, 9th time and so
//                       on, by threes, it answers that start: which function, the frame, how many times it had
//                       started, and whether its memory of play comes with it (1) or not (0), and then what r0 to r7
//                       and the stack held and the image as it was just then. In the last frame it answers each
//                       function's first start too, whatever its count: a recording ends where it got to, and a path
//                       play takes on one frame alone is there (#2150). After the last frame it answers 0xFFFFFFFF
//                       and how many frames it played. The save memory is as the plays before left it, so the check
//                       plays each recording in a program of its own.
//
// A memory of play is what a function was really given: the image it started from, its arguments in the registers
// and, in the image, on the stack, which is why 't' lets a call start on the stack the game had then. They are the
// game's own memory, from the contributor's copy, and the check keeps them on this computer only (twin-memories.mjs).
//
// What a twin can follow is the image, the cartridge read and the hardware's registers. A call that reads or writes
// anywhere else, such as the BIOS, the save memory, a copy of the work memory at another address or nothing at all, that
// reads or writes a halfword or a word at an address none starts at, which the console moves and C doesn't, or
// that runs code from outside the cartridge and the work memory, or whose stack goes 8 KB deep, ends with 2. The stack
// a call uses isn't the twin's, so what the call leaves there is put back as it was and isn't among the stretches.
//
// A game goes to the BIOS on purpose with a swi, as to divide, and a twin does that work itself (kit/gba/c). The
// emulator works most of them out at once and then, as the console takes time over them, runs a few instructions of
// its own BIOS before it comes back. A call follows it there: from the swi's own entry, at 0x00000008, until it is
// back, the BIOS's code runs, it reads its own memory, and the stack it keeps in its own mode is the original's own,
// put back as the call's is. Reaching the BIOS any other way still ends the call with 2.
//
// A twin has no clock. A DMA the console starts at a V-blank, an H-blank or the sound's time can run in the middle
// of a call, as a long one reaches the next V-blank, and what it writes to the image no twin can, so such a call ends
// with 3. One that writes only the hardware's registers, as a game's H-blank DMA does, leaves the call as it is.
#include <mgba/core/core.h>
#include <mgba/core/log.h>
#include <mgba/core/serialize.h>
#include <mgba/gba/core.h>
#include <mgba/internal/arm/arm.h>
#include <mgba/internal/arm/isa-inlines.h>
#include <mgba/internal/gba/gba.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "on-windows.h"

#define EWRAM_AT 0
#define EWRAM_BYTES 0x40000
#define IWRAM_AT 0x40000
#define IWRAM_BYTES 0x8000
#define PALETTE_AT 0x48000
#define PALETTE_BYTES 0x400
#define VRAM_AT 0x48400
#define VRAM_BYTES 0x18000
#define OAM_AT 0x60400
#define OAM_BYTES 0x400
#define IMAGE 0x60800
#define IO_BYTES 0x400
#define CARTRIDGE 0x08000000u
// the BIOS, at the start of the console's addresses
#define BIOS_BYTES 0x4000u
// where a call comes back to: no code is there, and the call ends as it gets there
#define RETURN_TO 0x09FFFFF0u
#define NOTED 4096
// how far down a call's stack may go, more than any game's has room for
#define STACK_ROOM 0x2000

enum { CAME_BACK = 0, DID_NOT = 1, LEFT = 2, CLOCKED = 3, CODE_CHANGED = 4 };

static void quiet(struct mLogger* logger, int category, enum mLogLevel level, const char* format, va_list args) {
	(void) logger; (void) category; (void) level; (void) format; (void) args;
}
static struct mLogger logger = { .log = quiet };

static struct mCore* core;
static struct ARMCore* cpu;
static struct GBA* gba;
static uint32_t romSize;
static struct ARMMemory memory;   // the emulator's own reads and writes
static uint8_t undo[IMAGE], before[IMAGE], after[IMAGE];

// what a call did
static int watching;
static uint32_t hardware, leftFor, stackLow, stackHigh, stackStart;
// What the link port received from each console and its serial control register (SIOCNT at 0x04000128), five
// halfwords the hardware alone writes, so no function can be given them through memory: whether the call read them,
// which the check then gives other values in later calls
#define LINK_AT 0x04000120u
#define LINK_BYTES 10
static uint32_t linkRead;
// whether a swi has the call in the BIOS, and the stack of the BIOS's own mode, from where it starts down to the
// lowest the swi took it
static int inBios;
static uint32_t biosTop, biosLow;
// the highest place the game's own writes reached in the room the BIOS's stack has, and where that write was (#2524)
static uint32_t ownEnd, ownAt;
static int left;
// whether a DMA the console's clock started wrote to the image
static int clocked;
static uint8_t wasRead[IMAGE];
// each byte of the work memory the original ran as code in this call, and where each mark is to take it off after:
// the code's, and never a value to change, however the function came to read it (#1518)
#define CODE_MARKS 65536
static uint8_t ranAsCode[IMAGE];
static long codeMarks[CODE_MARKS];
static size_t codeMarkCount;
// each byte of the image the check has changed since the image was last given whole, and whether this call ran one
// as code or loaded one as a constant beside its code. A call marks only what it ran itself, so a value one call
// read as data, through a pointer, can be what another's code keeps beside itself: changed, the original takes it
// and the twin, which has the code as C, can't (#2150)
static uint8_t changedByCheck[IMAGE];
static int codeChanged;
// the bytes this call was the first to change, to take their marks off when the call is taken back
#define CHANGE_MARKS 4096
static long changeMarks[CHANGE_MARKS];
static size_t changeMarkCount;
static uint32_t reads[NOTED][2], numbers[NOTED], pairs[NOTED][2];
static size_t readCount, numberCount, pairCount;
// what its instructions read of the cartridge besides the constants the code keeps beside itself, as of a table's
// lists: which of a list's numbers decide where a call goes, to make those up (twin-shapes.mjs, #2521)
static uint32_t tableReads[NOTED][2];
static size_t tableReadCount;
// which of the called function's own instructions ran in this call, a place for every two bytes of it, and how each
// went on, so the check can say which of the original's paths its calls took (twin.mjs)
#define PLACES 0x8000
enum { WENT_ELSEWHERE = 2, WENT_ON = 4 };
static uint8_t ran[PLACES];
static uint32_t ranAt[PLACES];
static size_t ranCount;

// Where each register's value came from, so the check can aim a call at a branch no call took yet (twin.mjs): a
// value read from the image, at `where`, `bytes` long, or the argument `where`, and the steps since that made the
// register's value of it: a number added, a shift, a mask, turning it round, or a multiplication. A load sets it, a
// move carries it, adding or taking away a number or another register, which counts as the number it holds, a shift
// by a number or by a register, which counts the same (#2399), an and with a value from nowhere, a neg or multiplying
// by another register, which counts the same, adds a step, and anything else that changes the register forgets it, as
// does a seventh step. At each comparison of the function's own, the two values and where each came from are kept.
enum { CAME_FROM_NOWHERE = 0, CAME_FROM_MEMORY = 1, CAME_FROM_ARGUMENT = 2 };
enum { STEP_ADD = 1, STEP_LSL = 2, STEP_LSR = 3, STEP_ASR = 4, STEP_AND = 5, STEP_NEG = 6, STEP_ORR = 7, STEP_EOR = 8, STEP_MUL = 9 };
#define STEPS 10
struct origin { uint32_t kind, bytes, where, steps, step[STEPS], by[STEPS]; };
// a step more for where a register's value came from: two numbers added in a row are one
static void stepped(struct origin* o, uint32_t kind, uint32_t by) {
	if (!o->kind) return;
	if (kind == STEP_ADD && o->steps && o->step[o->steps - 1] == STEP_ADD) { o->by[o->steps - 1] += by; return; }
	if (o->steps == STEPS) { o->kind = CAME_FROM_NOWHERE; return; }
	o->step[o->steps] = kind;
	o->by[o->steps++] = by;
}
static struct origin from[16];
// And where a second value came from, for a sum of two that each came from somewhere: the first's, and the other's
// when the first had no second of its own, so a call can be aimed through either, as the right hook rail's place on
// the screen is worked out from a byte and a halfword of its own and a word it shares with its height (#2170)
static struct origin also[16];
// whether what a register holds was worked out from what a called function gave back (#2185): apart from where it came
// from, so a sum of it and a value the call read keeps that one's place in from[] and also[]
static uint8_t answered[16];
// What the function keeps on its own stack: where each word it stored there came from, for the load that reads it
// back, as a function with more values than registers keeps one there across its work (#2059), and each register a
// push keeps there, for the pop that puts it back (#2170). A word that isn't the one stored any more, as after a copy ran
// over the stack, came from nowhere.
#define SLOTS 128
static struct { uint32_t at, value; struct origin o, o2; } slots[SLOTS];
static size_t slotCount;
static void keptOnStack(uint32_t at, uint32_t value, const struct origin* o, const struct origin* o2) {
	size_t i = 0;
	while (i < slotCount && slots[i].at != at) i++;
	if (i == slotCount) {
		if (!o->kind || slotCount == SLOTS) return;
		slotCount++;
	}
	slots[i].at = at; slots[i].value = value; slots[i].o = *o; slots[i].o2 = *o2;
}
static void readFromStack(uint32_t at, uint32_t value, struct origin* o, struct origin* o2) {
	*o = *o2 = (struct origin) { 0 };
	for (size_t i = 0; i < slotCount; i++) if (slots[i].at == at && slots[i].value == value) { *o = slots[i].o; *o2 = slots[i].o2; return; }
}
static uint32_t lastRead, lastReadBytes;
static int lastReadKept;
// The same for what the function stores anywhere else, so the load that reads it back has where it came from, as a
// function that tests a place, stores over it through a pointer and tests it again has to be aimed through the store
// (#2170). A value stored from nowhere the check can change comes from nowhere when it's read back, where it was once
// taken for the value the call started with there. Any write over a kept one forgets it.
#define STORED 64
static struct { uint32_t at, bytes, value; struct origin o, o2; } stored[STORED];
static size_t storedCount, storedNext;
static uint32_t lastWrite, lastWriteBytes;
static int lastWrote;
// where the instruction that ran last read or wrote the call's own stack, or 0 (#2528)
static uint32_t lastOnStack;
static void forgetStored(uint32_t at, uint32_t bytes) {
	for (size_t i = 0; i < storedCount; i++) if (stored[i].at < at + bytes && at < stored[i].at + stored[i].bytes) stored[i].bytes = 0;
}
static void keptStored(uint32_t at, uint32_t bytes, uint32_t value, const struct origin* o, const struct origin* o2) {
	size_t i = 0;
	while (i < storedCount && stored[i].bytes) i++;
	if (i == storedCount && storedCount < STORED) storedCount++;
	else if (i == storedCount) i = storedNext++ % STORED;
	stored[i].at = at; stored[i].bytes = bytes; stored[i].value = value; stored[i].o = *o; stored[i].o2 = *o2;
}
static const uint32_t MASKS[5] = { 0, 0xFF, 0xFFFF, 0, 0xFFFFFFFFu };
static void readStored(uint32_t at, uint32_t bytes, uint32_t value, struct origin* o, struct origin* o2) {
	*o = *o2 = (struct origin) { 0 };
	for (size_t i = 0; i < storedCount; i++) {
		if (stored[i].at == at && stored[i].bytes == bytes && ((stored[i].value ^ value) & MASKS[bytes]) == 0) { *o = stored[i].o; *o2 = stored[i].o2; return; }
	}
}
// whether the function stored at a place in this call, kept or not
static int storedAt(uint32_t at, uint32_t bytes) {
	for (size_t i = 0; i < storedCount; i++) if (stored[i].at == at && stored[i].bytes == bytes) return 1;
	return 0;
}
#define AIMS 256
// a comparison's pc, kind and two values, each value's origin, when in the call it was made, and each value's second
#define AIM_WORDS (4 + 4 * (2 + 2 * STEPS) + 1)
static uint32_t aims[AIMS][AIM_WORDS];
static size_t aimCount;
// How many times each comparison of the function's own was made in this call, a place for every two bytes of it, as
// ran[] has them: each of its first PASSES is kept, a loop's passes each with its own values and where they came from,
// as a loop over the characters tests the partner's bit after the player's (#2399), and the rest are folded together
#define PASSES 8
static uint16_t passes[PLACES];
static uint32_t passedAt[PLACES];
static size_t passedCount;
// Each store of the function's own whose address came from a value the call read or was given, so the check can aim a
// call at a place a later comparison reads by moving the store onto it (#2170): its pc, where it wrote, how many bytes,
// when in the call, and where its address came from. The first of each pc and origin is kept.
#define STORES 128
#define STORE_WORDS (4 + 2 + 2 * STEPS)
static uint32_t stores[STORES][STORE_WORDS];
static size_t storeCount;
static uint32_t stepNow;
static void originWords(uint32_t* at, const struct origin* o) {
	at[0] = o->kind | o->bytes << 8 | o->steps << 16;
	at[1] = o->where;
	for (int i = 0; i < STEPS; i++) { at[2 + 2 * i] = o->step[i]; at[3 + 2 * i] = o->by[i]; }
}
// And each place the call read through an address that came from a value it read or was given, in its own code or a
// function it called, so a struct a moved store is part of moves with it (#2170): where, how many bytes, and where its
// address came from. The first read of each place is kept.
#define LOADS 256
#define LOAD_WORDS (2 + 2 + 2 * STEPS)
static uint32_t loads[LOADS][LOAD_WORDS];
static size_t loadCount;
static void loadedThrough(uint32_t at, uint32_t bytes, const struct origin* o) {
	if (!o->kind || loadCount >= LOADS) return;
	for (size_t i = 0; i < loadCount; i++) if (loads[i][0] == at) return;
	uint32_t* kept = loads[loadCount++];
	kept[0] = at; kept[1] = bytes;
	originWords(kept + 2, o);
}
// where an address a load or a store of the Thumb `op` used came from: its base register's, with the offset added
static struct origin addressOf(uint32_t op, const uint32_t* was) {
	int rb = op >> 3 & 7;
	struct origin address = { 0 };
	if ((op & 0xF000) == 0x5000) {
		int ro = op >> 6 & 7;
		if (from[rb].kind) { address = from[rb]; stepped(&address, STEP_ADD, was[ro]); }
		else if (from[ro].kind) { address = from[ro]; stepped(&address, STEP_ADD, was[rb]); }
	} else {
		uint32_t n = op >> 6 & 31, by = (op & 0xF000) == 0x8000 ? n * 2 : (op & 0x1000) ? n : n * 4;
		address = from[rb];
		if (by) stepped(&address, STEP_ADD, by);
	}
	return address;
}
static void storedThrough(uint32_t pc, uint32_t at, uint32_t bytes, const struct origin* o) {
	if (!o->kind) return;
	for (size_t i = 0; i < storeCount; i++) if (stores[i][0] == pc && stores[i][5] == o->where && stores[i][4] == (o->kind | o->bytes << 8 | o->steps << 16)) return;
	if (storeCount >= STORES) return;
	uint32_t* kept = stores[storeCount++];
	kept[0] = pc; kept[1] = at; kept[2] = bytes; kept[3] = stepNow;
	originWords(kept + 4, o);
}

static long inImage(uint32_t address);
// whether what came from there is a pointer the console's memory held before the call, that leads somewhere in it other
// than what the call was given on the stack (#2528). A pointer the function itself stored comes from where the stored
// one did (readStored), so one that leads to the function's own frame from here was there before the frame was
static int strayed(const struct origin* o) {
	if (o->kind != CAME_FROM_MEMORY || o->bytes != 4 || (o->where >= stackLow && o->where < stackHigh)) return 0;
	uint32_t to = core->rawRead32(core, o->where, -1);
	return inImage(to) >= 0 && !(to >= stackStart && to < stackHigh);
}

// what one Thumb instruction did to the registers' origins, given the registers before it, and whether it's one of
// the called function's own
static void carry(uint32_t op, const uint32_t* was, uint32_t pc, int mine) {
	int handled = -1;
	// the answer a move, a shift, a sum or a mask keeps
	const int low = op >> 3 & 7, rd8 = op >> 8 & 7, high = (op & 7) | (op >> 4 & 8), rm = op >> 3 & 15;
	uint8_t keeps = 0;
	if ((op & 0xE000) == 0x0000) keeps = answered[low] | ((op & 0x1C00) == 0x1800 ? answered[op >> 6 & 7] : 0);
	else if ((op & 0xF000) == 0x3000) keeps = answered[rd8];
	else if ((op & 0xFC00) == 0x4000) keeps = answered[low] | answered[op & 7];
	else if ((op & 0xFF00) == 0x4400) keeps = answered[high] | answered[rm];
	else if ((op & 0xFF00) == 0x4600) keeps = answered[rm];
	uint32_t restored = 0;
	struct origin none = { 0 };
	if ((op & 0xF800) == 0x9800) {
		// a word read back from the function's own stack: where the word it stored there came from
		handled = op >> 8 & 7;
		readFromStack(was[ARM_SP] + (op & 0xFF) * 4, (uint32_t) cpu->gprs[handled], &from[handled], &also[handled]);
	} else if ((op & 0xF800) == 0x9000) {
		// a word kept on the stack, with where it came from
		keptOnStack(was[ARM_SP] + (op & 0xFF) * 4, was[op >> 8 & 7], &from[op >> 8 & 7], &also[op >> 8 & 7]);
	} else if ((op & 0xFE00) == 0xB400) {
		// a push: where each register's value came from kept where it goes, for the pop that puts it back, as a function
		// called keeps r4 and up for its caller (#2170)
		uint32_t at = was[ARM_SP] - 4 * (uint32_t) (__builtin_popcount(op & 0xFF) + (op >> 8 & 1));
		for (int r = 0; r < 8; r++) if (op >> r & 1) { keptOnStack(at, was[r], &from[r], &also[r]); at += 4; }
	} else if ((op & 0xFE00) == 0xBC00) {
		// a pop: each register as it was pushed
		uint32_t at = was[ARM_SP];
		for (int r = 0; r < 8; r++) if (op >> r & 1) { readFromStack(at, (uint32_t) cpu->gprs[r], &from[r], &also[r]); restored |= 1u << r; at += 4; }
	} else if ((op & 0xF800) == 0x4800 || (op & 0xF000) == 0xA000 || (op & 0xF800) == 0x2000) {
		// a number from the pool, an address or a number: nothing the check can change
		handled = op >> 8 & 7;
		from[handled] = also[handled] = none;
	} else if ((op & 0xF000) == 0x5000 || (op & 0xE000) == 0x6000 || (op & 0xF000) == 0x8000) {
		// its own stack reached through a pointer from before the call, as a number the check changed takes it there: what
		// the function pushed is there, which a twin has no reason to have, so no twin can follow it (#2528)
		if (lastOnStack && !left) {
			int rb = op >> 3 & 7, ro = op >> 6 & 7, two = (op & 0xF000) == 0x5000;
			if (strayed(&from[rb]) || strayed(&also[rb]) || (two && (strayed(&from[ro]) || strayed(&also[ro])))) { left = 1; leftFor = lastOnStack; }
		}
		int loads = (op & 0xF000) == 0x5000 ? ((op & 0x200) ? (op & 0xC00) != 0 : (op & 0x800) != 0) : (op & 0x800) != 0;
		if (loads) {
			handled = op & 7;
			// where its address came from, before the load changes the register it's read into
			if (lastReadKept) {
				struct origin address = addressOf(op, was);
				loadedThrough(lastRead, lastReadBytes, &address);
			}
			struct origin read = { CAME_FROM_MEMORY, lastReadBytes, lastRead, 0, { 0 }, { 0 } };
			// a value the function stored there itself comes from where the stored one did
			if (lastReadKept && storedAt(lastRead, lastReadBytes)) readStored(lastRead, lastReadBytes, (uint32_t) cpu->gprs[handled], &from[handled], &also[handled]);
			else { from[handled] = lastReadKept ? read : none; also[handled] = none; }
		} else if (lastWrote) {
			// a store: what it stored and where from, and, for one of the function's own, where its address came from
			int rd = op & 7;
			keptStored(lastWrite, lastWriteBytes, was[rd] & MASKS[lastWriteBytes], &from[rd], &also[rd]);
			if (mine) {
				struct origin address = addressOf(op, was);
				storedThrough(pc, lastWrite, lastWriteBytes, &address);
			}
		}
	} else if ((op & 0xFC00) == 0x1C00) {
		// add or take away a small number, which a move is with none
		int rd = op & 7, rs = op >> 3 & 7, n = op >> 6 & 7;
		from[rd] = from[rs];
		also[rd] = also[rs];
		if (n) stepped(&from[rd], STEP_ADD, (op & 0x200) ? (uint32_t) -n : (uint32_t) n);
		if (n) stepped(&also[rd], STEP_ADD, (op & 0x200) ? (uint32_t) -n : (uint32_t) n);
		handled = rd;
	} else if ((op & 0xFC00) == 0x1800) {
		// add or take away another register: one of the two from somewhere and the other as the number it holds now,
		// a number less a value being the value turned round and the number added (#1570)
		int rd = op & 7, rs = op >> 3 & 7, rn = op >> 6 & 7, sub = (op & 0x200) != 0;
		struct origin o = { 0 }, o2 = { 0 };
		// the other as the number it holds, through a turning round if it's taken away
		const uint32_t byRn = sub ? (uint32_t) -was[rn] : was[rn];
		if (from[rs].kind) {
			o = from[rs];
			stepped(&o, STEP_ADD, byRn);
			if (from[rn].kind) {
				o2 = from[rn];
				if (sub) stepped(&o2, STEP_NEG, 0);
				stepped(&o2, STEP_ADD, was[rs]);
			} else if (also[rs].kind) {
				o2 = also[rs];
				stepped(&o2, STEP_ADD, byRn);
			}
		} else if (from[rn].kind) {
			o = from[rn];
			if (sub) stepped(&o, STEP_NEG, 0);
			stepped(&o, STEP_ADD, was[rs]);
			if (also[rn].kind) {
				o2 = also[rn];
				if (sub) stepped(&o2, STEP_NEG, 0);
				stepped(&o2, STEP_ADD, was[rs]);
			}
		}
		from[rd] = o;
		also[rd] = o2;
		handled = rd;
	} else if ((op & 0xFF00) == 0x4400) {
		// add a high register: the same, as the number the other holds now
		int rd = (op & 7) | (op >> 4 & 8), rs = op >> 3 & 15;
		struct origin o = { 0 }, o2 = { 0 };
		if (from[rd].kind) {
			o = from[rd]; stepped(&o, STEP_ADD, was[rs]);
			if (from[rs].kind) { o2 = from[rs]; stepped(&o2, STEP_ADD, was[rd]); }
			else if (also[rd].kind) { o2 = also[rd]; stepped(&o2, STEP_ADD, was[rs]); }
		} else if (from[rs].kind) {
			o = from[rs]; stepped(&o, STEP_ADD, was[rd]);
			if (also[rs].kind) { o2 = also[rs]; stepped(&o2, STEP_ADD, was[rd]); }
		}
		from[rd] = o;
		also[rd] = o2;
		handled = rd;
	} else if ((op & 0xFFC0) == 0x4240) {
		// a value turned round, 0 less it
		int rd = op & 7, rs = op >> 3 & 7;
		from[rd] = from[rs];
		also[rd] = also[rs];
		stepped(&from[rd], STEP_NEG, 0);
		stepped(&also[rd], STEP_NEG, 0);
		handled = rd;
	} else if ((op & 0xF000) == 0x3000) {
		int rd = op >> 8 & 7, n = op & 0xFF;
		stepped(&from[rd], STEP_ADD, (op & 0x800) ? (uint32_t) -n : (uint32_t) n);
		stepped(&also[rd], STEP_ADD, (op & 0x800) ? (uint32_t) -n : (uint32_t) n);
		handled = rd;
	} else if ((op & 0xFFC0) == 0x4000 || (op & 0xFFC0) == 0x4300 || (op & 0xFFC0) == 0x4040 || (op & 0xFFC0) == 0x4380) {
		// an and, an orr, an eor or a bic of two registers: a value that came from somewhere with the other as the number
		// it holds, a mask or bits set, and where both did, as a sum of two keeps both, so a value with bits set in it
		// can still be aimed at (#2183). A bic is an and with the other's bits turned round
		int rd = op & 7, rs = op >> 3 & 7, bic = (op & 0xFFC0) == 0x4380;
		const uint32_t kind = (op & 0xFFC0) == 0x4300 ? STEP_ORR : (op & 0xFFC0) == 0x4040 ? STEP_EOR : STEP_AND;
		struct origin o = { 0 }, o2 = { 0 };
		if (from[rd].kind) {
			o = from[rd];
			stepped(&o, kind, bic ? ~was[rs] : was[rs]);
			if (also[rd].kind) { o2 = also[rd]; stepped(&o2, kind, bic ? ~was[rs] : was[rs]); }
			else if (from[rs].kind) {
				o2 = from[rs];
				if (bic) stepped(&o2, STEP_EOR, 0xFFFFFFFFu);
				stepped(&o2, kind, was[rd]);
			}
		} else if (from[rs].kind) {
			o = from[rs];
			if (bic) stepped(&o, STEP_EOR, 0xFFFFFFFFu);
			stepped(&o, kind, was[rd]);
			if (also[rs].kind) {
				o2 = also[rs];
				if (bic) stepped(&o2, STEP_EOR, 0xFFFFFFFFu);
				stepped(&o2, kind, was[rd]);
			}
		}
		from[rd] = o;
		also[rd] = o2;
		handled = rd;
	} else if ((op & 0xFFC0) == 0x4340) {
		// a mul: a value that came from somewhere times the number the other holds now, and where both did, each times the
		// other's, as a sum of two keeps both, so a height multiplied by a slope and a speed can still be aimed at (#2379)
		int rd = op & 7, rs = op >> 3 & 7;
		struct origin o = { 0 }, o2 = { 0 };
		if (from[rd].kind) {
			o = from[rd]; stepped(&o, STEP_MUL, was[rs]);
			if (from[rs].kind) { o2 = from[rs]; stepped(&o2, STEP_MUL, was[rd]); }
			else if (also[rd].kind) { o2 = also[rd]; stepped(&o2, STEP_MUL, was[rs]); }
		} else if (from[rs].kind) {
			o = from[rs]; stepped(&o, STEP_MUL, was[rd]);
			if (also[rs].kind) { o2 = also[rs]; stepped(&o2, STEP_MUL, was[rd]); }
		}
		from[rd] = o;
		also[rd] = o2;
		handled = rd;
	} else if ((op & 0xFFC0) == 0x4080 || (op & 0xFFC0) == 0x40C0 || (op & 0xFFC0) == 0x4100) {
		// a shift by a register, an lsl, an lsr or an asr: a shift by the number its low byte holds now, as a loop over the
		// characters tests each one's bit of a byte by the loop's count (#2399)
		int rd = op & 7, rs = op >> 3 & 7;
		uint32_t by = was[rs] & 0xFF, kind = (op & 0xFFC0) == 0x4080 ? STEP_LSL : (op & 0xFFC0) == 0x40C0 ? STEP_LSR : STEP_ASR;
		if (by) { stepped(&from[rd], kind, by); stepped(&also[rd], kind, by); }
		handled = rd;
	} else if ((op & 0xFF00) == 0x4600) {
		int rd = (op & 7) | (op >> 4 & 8), rs = op >> 3 & 15;
		from[rd] = from[rs];
		also[rd] = also[rs];
		handled = rd;
	} else if ((op & 0xE000) == 0x0000 && (op & 0x1800) != 0x1800) {
		// a shift keeps where a value came from: a byte or a halfword made signed is shifted up and down again
		int rd = op & 7, rs = op >> 3 & 7, n = op >> 6 & 31;
		uint32_t kind = (op & 0x1800) == 0 ? STEP_LSL : (op & 0x1800) == 0x800 ? STEP_LSR : STEP_ASR, by = n ? (uint32_t) n : 32;
		from[rd] = from[rs];
		also[rd] = also[rs];
		if (n || (op & 0x1800)) { stepped(&from[rd], kind, by); stepped(&also[rd], kind, by); }
		handled = rd;
	}
	for (int r = 0; r < 15; r++) if (r != handled && !(restored >> r & 1) && (uint32_t) cpu->gprs[r] != was[r]) { from[r] = also[r] = none; answered[r] = 0; }
	if (handled >= 0 && handled < 15) answered[handled] = keeps;
}

// What an instruction compares: 0 for a cmp or 1 for a tst, the registers of its two values, the second -1 for a number,
// and the second's value. False when it compares nothing.
static int comparison(uint32_t op, const uint32_t* r, int* outKind, int* outA, int* outB, uint32_t* outValue) {
	int kind, a, b;
	uint32_t bValue;
	if ((op & 0xF800) == 0x2800) { kind = 0; a = op >> 8 & 7; b = -1; bValue = op & 0xFF; }
	else if ((op & 0xFFC0) == 0x4280) { kind = 0; a = op & 7; b = op >> 3 & 7; bValue = r[b]; }
	else if ((op & 0xFF00) == 0x4500) { kind = 0; a = (op & 7) | (op >> 4 & 8); b = op >> 3 & 15; bValue = r[b]; }
	else if ((op & 0xFFC0) == 0x4200) { kind = 1; a = op & 7; b = op >> 3 & 7; bValue = r[b]; }
	// an AND leaves the flags a TST of the same two registers does, and a shift by a number what a TST of the bits it
	// keeps does, for a branch on zero after it (#1709)
	else if ((op & 0xFFC0) == 0x4000) { kind = 1; a = op & 7; b = op >> 3 & 7; bValue = r[b]; }
	else if ((op & 0xF800) == 0x0800 && (op >> 6 & 31)) { kind = 1; a = op >> 3 & 7; b = -1; bValue = 0xFFFFFFFFu << (op >> 6 & 31); }
	else if ((op & 0xF800) == 0x0000 && (op >> 6 & 31)) { kind = 1; a = op >> 3 & 7; b = -1; bValue = 0xFFFFFFFFu >> (op >> 6 & 31); }
	else return 0;
	*outKind = kind; *outA = a; *outB = b; *outValue = bValue;
	return 1;
}

// the words of a comparison as the reply has it: what it compared, which time in the call it was made there, 0 for
// one of a function it called, and where each value and its second came from
static void compareWords(uint32_t* kept, uint32_t pc, int kind, int a, int b, uint32_t bValue, const uint32_t* r, uint32_t nth) {
	struct origin none = { 0 }, oa = from[a], ob = b >= 0 ? from[b] : none, oa2 = also[a], ob2 = b >= 0 ? also[b] : none;
	const struct origin* both[2] = { &oa, &ob };
	kept[0] = pc; kept[1] = (uint32_t) kind | (uint32_t) (answered[a] | (b >= 0 ? answered[b] : 0)) << 8 | nth << 16; kept[2] = r[a]; kept[3] = bValue;
	for (int side = 0; side < 2; side++) originWords(kept + 4 + side * (2 + 2 * STEPS), both[side]);
	kept[4 + 2 * (2 + 2 * STEPS)] = stepNow;
	originWords(kept + 5 + 2 * (2 + 2 * STEPS), &oa2);
	originWords(kept + 5 + 3 * (2 + 2 * STEPS), &ob2);
}

// What's asked of the code a function calls (#2185): the comparison of the function's own at `beneathPc`, the nth time it
// makes it, and the comparisons made in the last call before it, the last BENEATH of them, kept in turn
#define BENEATH 64
static uint32_t beneathPc, beneathNth, beneathMade, beneathFound, beneathSaid[3];
static uint32_t beneath[BENEATH][AIM_WORDS];
static size_t beneathTotal;
static int lastOwn;
// and what that call was given in r0 to r3, each the number and where it came from, as a division through the BIOS
// compares nothing the check can see
#define GIVEN_WORDS (1 + 2 + 2 * STEPS)
static uint32_t beneathGiven[4][GIVEN_WORDS];
static void madeBeneath(uint32_t pc, uint32_t op, const uint32_t* r) {
	int kind, a, b;
	uint32_t bValue;
	if (!comparison(op, r, &kind, &a, &b, &bValue)) return;
	compareWords(beneath[beneathTotal++ % BENEATH], pc, kind, a, b, bValue, r, 0);
}

// a comparison of the function's own, kept for the check to aim with: a cmp or a tst, its two values and their origins,
// and which time in the call it was made there. Past its first PASSES, one made again from the same places is folded
// into the last kept of them, with the latest values where neither came from anywhere and the first where one did.
// `place` is its place in the function, as ran[] has it.
static void compared(uint32_t pc, uint32_t op, const uint32_t* r, uint32_t place) {
	int kind, a, b;
	uint32_t bValue;
	if (!comparison(op, r, &kind, &a, &b, &bValue)) return;
	if (!passes[place]) passedAt[passedCount++] = place;
	if (passes[place] < 0xFFFF) passes[place]++;
	const uint32_t nth = passes[place];
	struct origin none = { 0 }, oa = from[a], ob = b >= 0 ? from[b] : none;
	for (size_t i = aimCount; nth > PASSES && i-- > 0;) {
		if (aims[i][0] == pc && aims[i][5] == oa.where && aims[i][5 + 2 + 2 * STEPS] == ob.where && aims[i][4] == (oa.kind | oa.bytes << 8 | oa.steps << 16)) {
			if (!oa.kind && !ob.kind) compareWords(aims[i], pc, kind, a, b, bValue, r, nth);
			return;
		}
	}
	if (aimCount >= AIMS) return;
	compareWords(aims[aimCount++], pc, kind, a, b, bValue, r, nth);
}

// where an address is in the image, or -1
static long inImage(uint32_t address) {
	if (address >= 0x02000000u && address < 0x02000000u + EWRAM_BYTES) return EWRAM_AT + (address - 0x02000000u);
	if (address >= 0x03000000u && address < 0x03000000u + IWRAM_BYTES) return IWRAM_AT + (address - 0x03000000u);
	if (address >= 0x05000000u && address < 0x05000000u + PALETTE_BYTES) return PALETTE_AT + (address - 0x05000000u);
	if (address >= 0x06000000u && address < 0x06000000u + VRAM_BYTES) return VRAM_AT + (address - 0x06000000u);
	if (address >= 0x07000000u && address < 0x07000000u + OAM_BYTES) return OAM_AT + (address - 0x07000000u);
	return -1;
}

static void takeImage(uint8_t* image) {
	memcpy(image + EWRAM_AT, gba->memory.wram, EWRAM_BYTES);
	memcpy(image + IWRAM_AT, gba->memory.iwram, IWRAM_BYTES);
	memcpy(image + PALETTE_AT, gba->video.palette, PALETTE_BYTES);
	memcpy(image + VRAM_AT, gba->video.vram, VRAM_BYTES);
	memcpy(image + OAM_AT, gba->video.oam.raw, OAM_BYTES);
}

static void giveImage(const uint8_t* image) {
	memcpy(gba->memory.wram, image + EWRAM_AT, EWRAM_BYTES);
	memcpy(gba->memory.iwram, image + IWRAM_AT, IWRAM_BYTES);
	memcpy(gba->video.palette, image + PALETTE_AT, PALETTE_BYTES);
	memcpy(gba->video.vram, image + VRAM_AT, VRAM_BYTES);
	memcpy(gba->video.oam.raw, image + OAM_AT, OAM_BYTES);
}

static void number(uint32_t value) {
	if (numberCount < NOTED) numbers[numberCount++] = value;
}

// two values the function compared
static void pair(uint32_t one, uint32_t other) {
	if (pairCount < NOTED) {
		pairs[pairCount][0] = one;
		pairs[pairCount++][1] = other;
	}
}

// Whether the instruction running loads the word or halfword at `address` through the program counter, as a Thumb
// ldr rd, [pc, #n] or an ARM ldr rd, [pc, #±n] does: a constant the code keeps beside itself, which is the code's and
// no value the function was given, wherever the code runs, as code a game copied to work memory does (#1518).
static int besideTheCode(uint32_t address) {
	uint32_t pc = cpu->gprs[ARM_PC];
	if (cpu->executionMode == MODE_THUMB) {
		uint32_t op = core->rawRead16(core, pc - WORD_SIZE_THUMB * 2, -1);
		return (op & 0xF800) == 0x4800 && address == (pc & ~3u) + (op & 0xFF) * 4;
	}
	uint32_t op = core->rawRead32(core, pc - WORD_SIZE_ARM * 2, -1);
	// a load of a word or a byte, with an offset written in the instruction, from the program counter
	if ((op & 0x0E1F0000) != 0x041F0000) return 0;
	uint32_t target = op & (1u << 23) ? pc + (op & 0xFFF) : pc - (op & 0xFFF);
	return address == (target & ~3u);
}

// the source each DMA channel was given, as the program wrote it: mGBA keeps 0 in place of one a DMA can't read
static uint32_t dmaAsked[4];
static void asked(uint32_t address, uint32_t value, int bytes) {
	if (address < 0x040000B0u || address >= 0x040000E0u || (address - 0x040000B0u) % 12 >= 4) return;
	uint32_t n = (address - 0x040000B0u) / 12, half = (address - 0x040000B0u) % 12 / 2;
	if (bytes == 4) dmaAsked[n] = value;
	else dmaAsked[n] = half ? (dmaAsked[n] & 0xFFFF) | value << 16 : (dmaAsked[n] & 0xFFFF0000u) | (value & 0xFFFF);
}

// every read and write the processor, the BIOS and DMA make comes through here
static void touched(uint32_t address, int bytes, int write) {
	if (!watching) return;
	// a swi took the call into the BIOS, which reads its own code and keeps a stack of its own, in its own mode. For
	// its work it goes to the game's mode, where what it pushes is on the game's stack, under the call's, and what it
	// reads and writes is the game's memory: an answer a caller keeps on the stack over the call is among it (#2151)
	if (inBios) {
		if (!write && address + bytes <= BIOS_BYTES) return;
		if (cpu->privilegeMode == MODE_SUPERVISOR && address < biosTop && address >= biosTop - STACK_ROOM) {
			if (address < biosLow) biosLow = address;
			return;
		}
	}
	if (write && !inBios && address < biosTop && address >= biosTop - STACK_ROOM && address + bytes > ownEnd) {
		ownEnd = address + (uint32_t) bytes;
		ownAt = address;
	}
	// a DMA given a source it can't read, the BIOS or below the work memory, copies what the bus last held, which
	// mGBA keeps without reading anything: no twin can know it, so the call is one a twin can't follow, left for the
	// source the channel was given
	if (write && gba->performingDMA && !gba->memory.dma[gba->performingDMA >> 1].nextSource && !left) {
		left = 1;
		leftFor = dmaAsked[(gba->performingDMA >> 1) & 3];
	}
	if (!gba->performingDMA && !inBios && address >= stackLow && address < stackHigh) lastOnStack = address;
	long at = inImage(address);
	if (write && at >= 0 && gba->performingDMA && (gba->memory.dma[gba->performingDMA >> 1].reg >> 12 & 3)) clocked = 1;
	if (at >= 0 && inImage(address + bytes - 1) >= 0) {
		// a write: what the function kept of the place before is gone, and a store of its own is noted (carry)
		if (write) {
			forgetStored(address, (uint32_t) bytes);
			if (!gba->performingDMA && !inBios) { lastWrite = address; lastWriteBytes = (uint32_t) bytes; lastWrote = 1; }
		}
		// a constant the code keeps beside itself, in work memory, or code it ran there, is the code's and not a value
		// to change
		if (!write && !gba->performingDMA && (ranAsCode[at] || ranAsCode[at + bytes - 1] || besideTheCode(address))) {
			for (int i = 0; i < bytes; i++) codeChanged |= changedByCheck[at + i];
			number(bytes == 4 ? core->rawRead32(core, address, -1) : core->rawRead16(core, address, -1));
			return;
		}
		// a value the function read from memory, and not from its own stack, is one the check can change
		if (!write && !gba->performingDMA) {
			lastRead = address;
			lastReadBytes = (uint32_t) bytes;
			lastReadKept = !(address >= stackLow && address < stackHigh);
		}
		if (!write && !(address >= stackLow && address < stackHigh) && !wasRead[at] && readCount < NOTED) {
			wasRead[at] = 1;
			reads[readCount][0] = address;
			reads[readCount++][1] = (uint32_t) bytes;
		}
		return;
	}
	if (address >= 0x04000000u && address < 0x04000000u + IO_BYTES) {
		if (!hardware) hardware = address;
		if (!write && address < LINK_AT + LINK_BYTES && address + bytes > LINK_AT) linkRead = 1;
		return;
	}
	if (!write && address >= CARTRIDGE && address - CARTRIDGE + bytes <= romSize) {
		if (!gba->performingDMA && !inBios && tableReadCount < NOTED && !besideTheCode(address)) {
			tableReads[tableReadCount][0] = address;
			tableReads[tableReadCount++][1] = (uint32_t) bytes;
		}
		return;
	}
	if (!left) {
		left = 1;
		leftFor = address;
	}
}

// The console reads and writes a halfword or a word only where one starts, whatever the address says, and turns what
// it read round to make up for it. C has no such thing, so a call that does it is one a twin can't follow.
static int followUnaligned;
// the register a call gives back in, as a hand-written routine's twin says (#1710)
static int givesIn;
// what r4 and up hold as a call starts, when a hand-written routine's twin says it takes them (#1728)
static uint32_t high[4], highCount;
static void aligned(uint32_t address, uint32_t bytes) {
	if (watching && !followUnaligned && (address & (bytes - 1)) && !left) {
		left = 1;
		leftFor = address;
	}
}

// A twin has no clock, so in a call the console's has none either: the display's status bits, which say whether it's
// in the V-blank, an H-blank or the line asked for, and the line it's on, read as they were as the call started, or as
// the check set the status, to start a call outside the V-blank (#1569). What the function writes to the status's
// other bits it reads back.
#define DISPSTAT_AT 0x04000004u
#define VCOUNT_AT 0x04000006u
static uint16_t heldStatus, heldLine;
static uint32_t held(uint32_t address, int bytes, uint32_t value) {
	if (!watching || address >= VCOUNT_AT + 2 || address + bytes <= DISPSTAT_AT) return value;
	uint32_t both = (uint32_t) heldLine << 16 | heldStatus;
	for (int i = 0; i < bytes; i++) {
		uint32_t at = address + i, shift = 8 * i;
		if (at < DISPSTAT_AT || at >= VCOUNT_AT + 2) continue;
		uint32_t keep = at == DISPSTAT_AT ? 0xF8u : at == DISPSTAT_AT + 1 ? 0xFFu : 0u;
		uint32_t byte = (value >> shift & keep) | (both >> 8 * (at - DISPSTAT_AT) & ~keep & 0xFFu);
		value = (value & ~(0xFFu << shift)) | byte << shift;
	}
	return value;
}

static uint32_t load32(struct ARMCore* c, uint32_t address, int* cycles) {
	aligned(address, 4);
	touched(address & ~3u, 4, 0);
	uint32_t value = held(address & ~3u, 4, memory.load32(c, address, cycles));
	// a number the code keeps beside itself
	if (watching && address >= CARTRIDGE) number(value);
	return value;
}
static uint32_t load16(struct ARMCore* c, uint32_t address, int* cycles) { aligned(address, 2); touched(address & ~1u, 2, 0); return held(address & ~1u, 2, memory.load16(c, address, cycles)); }
static uint32_t load8(struct ARMCore* c, uint32_t address, int* cycles) { touched(address, 1, 0); return held(address, 1, memory.load8(c, address, cycles)); }
static void store32(struct ARMCore* c, uint32_t address, int32_t value, int* cycles) {
	asked(address & ~3u, (uint32_t) value, 4);
	aligned(address, 4);
	touched(address & ~3u, 4, 1);
	memory.store32(c, address, value, cycles);
}
static void store16(struct ARMCore* c, uint32_t address, int16_t value, int* cycles) {
	asked(address & ~1u, (uint16_t) value, 2);
	aligned(address, 2);
	touched(address & ~1u, 2, 1);
	memory.store16(c, address, value, cycles);
}
static void store8(struct ARMCore* c, uint32_t address, int8_t value, int* cycles) { touched(address, 1, 1); memory.store8(c, address, value, cycles); }

// the words a push, a pop or a block move reaches
static void touchedMany(uint32_t base, int mask, enum LSMDirection direction, int write) {
	int words = 0;
	for (int i = 0; i < 16; i++) words += mask >> i & 1;
	if (!words) words = 16;
	base &= ~3u;
	uint32_t first = base;
	if (direction == LSM_IB) first = base + 4;
	else if (direction == LSM_DA) first = base - 4 * words + 4;
	else if (direction == LSM_DB) first = base - 4 * words;
	// a push lowers the stack before what it wrote is counted
	if (write && first < stackLow && first >= stackLow - 0x400) stackLow = first;
	for (int i = 0; i < words; i++) touched(first + 4 * i, 4, write);
}
static uint32_t loadMultiple(struct ARMCore* c, uint32_t base, int mask, enum LSMDirection direction, int* cycles) {
	touchedMany(base, mask, direction, 0);
	return memory.loadMultiple(c, base, mask, direction, cycles);
}
static uint32_t storeMultiple(struct ARMCore* c, uint32_t base, int mask, enum LSMDirection direction, int* cycles) {
	touchedMany(base, mask, direction, 1);
	return memory.storeMultiple(c, base, mask, direction, cycles);
}

static uint32_t in32(void) {
	uint8_t b[4];
	if (fread(b, 1, 4, stdin) != 4) exit(0);
	return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t) b[3] << 24;
}

static uint8_t* reply;
static size_t replied, replyRoom;
static void out(const void* bytes, size_t count) {
	if (replied + count > replyRoom) {
		replyRoom = (replied + count) * 2;
		reply = realloc(reply, replyRoom);
		if (!reply) exit(1);
	}
	memcpy(reply + replied, bytes, count);
	replied += count;
}
static void out32(uint32_t value) {
	uint8_t b[4] = { value & 0xFF, value >> 8 & 0xFF, value >> 16 & 0xFF, value >> 24 };
	out(b, 4);
}
// sends the reply to the tools; not named send, as Windows declares one in winsock2.h, which mGBA's headers include there
static void answer(void) {
	fwrite(reply, 1, replied, stdout);
	fflush(stdout);
	replied = 0;
}

// the stack the check asked for, or 0
static uint32_t askedTop;

// the stack a call starts on: the one asked for, or the game's own, a little under where the game has it now
static uint32_t stackTop(void* state) {
	if (askedTop && inImage(askedTop) >= 0 && inImage(askedTop - 0x400) >= 0) return askedTop;
	core->saveState(core, state);
	ARMSetPrivilegeMode(cpu, MODE_SYSTEM);
	uint32_t sp = (cpu->gprs[ARM_SP] & ~7u) - 0x40;
	core->loadState(core, state);
	if (inImage(sp) < 0 || inImage(sp - 0x400) < 0) sp = 0x03007E00;
	return sp;
}

static void call(void* state) {
	uint32_t address = in32(), span = in32(), r[4];
	uint32_t own = address & ~1u;
	if (span > PLACES * 2) span = PLACES * 2;
	for (size_t i = 0; i < ranCount; i++) ran[ranAt[i]] = 0;
	ranCount = 0;
	for (size_t i = 0; i < passedCount; i++) passes[passedAt[i]] = 0;
	passedCount = 0;
	for (int i = 0; i < 4; i++) r[i] = in32();
	uint32_t limit = in32(), onStack = in32(), words[16] = { 0 };
	for (uint32_t i = 0; i < onStack; i++) {
		uint32_t word = in32();
		if (i < 16) words[i] = word;
	}
	if (onStack > 16) onStack = 16;
	takeImage(undo);
	memcpy(before, undo, IMAGE);
	heldStatus = gba->memory.io[(DISPSTAT_AT - 0x04000000u) >> 1];
	heldLine = gba->memory.io[(VCOUNT_AT - 0x04000000u) >> 1];
	uint16_t linkGiven[LINK_BYTES / 2], linkWas[LINK_BYTES / 2];
	int linkSet[LINK_BYTES / 2] = { 0 };
	for (uint32_t changes = in32(); changes; changes--) {
		uint32_t where = in32(), bytes = in32(), value = in32();
		// what the link port received from one console: the hardware's, given once the call's start is kept (below)
		if (where >= LINK_AT && where < LINK_AT + LINK_BYTES && !(where & 1) && bytes == 2) {
			linkGiven[(where - LINK_AT) >> 1] = (uint16_t) value;
			linkSet[(where - LINK_AT) >> 1] = 1;
			continue;
		}
		// the display's status, as the call starts: only its bits that say where the display is
		if (where == DISPSTAT_AT && bytes == 2) {
			heldStatus = (uint16_t) ((heldStatus & ~7u) | (value & 7u));
			continue;
		}
		// and the line it's on, a line of the picture for a call the check starts outside the V-blank (#1729)
		if (where == VCOUNT_AT && bytes == 2) {
			heldLine = (uint16_t) (value & 0xFFu);
			continue;
		}
		long at = inImage(where);
		if (at < 0 || bytes > 4 || inImage(where + bytes - 1) < 0) continue;
		for (uint32_t i = 0; i < bytes; i++) {
			before[at + i] = value >> 8 * i & 0xFF;
			if (!changedByCheck[at + i] && changeMarkCount < CHANGE_MARKS) changeMarks[changeMarkCount++] = at + i;
			changedByCheck[at + i] = 1;
		}
	}
	codeChanged = 0;
	uint32_t top = stackTop(state);
	giveImage(before);
	core->saveState(core, state);
	// after the state is kept, so the hardware is the console's own again once the call is over
	uint16_t sioCntWas = gba->sio.siocnt;
	for (int i = 0; i < LINK_BYTES / 2; i++) {
		linkWas[i] = gba->memory.io[((LINK_AT - 0x04000000u) >> 1) + i];
		if (linkSet[i]) gba->memory.io[((LINK_AT - 0x04000000u) >> 1) + i] = linkGiven[i];
	}
	if (linkSet[4]) gba->sio.siocnt = linkGiven[4];

	int thumb = address & 1;
	ARMSetPrivilegeMode(cpu, MODE_SYSTEM);
	cpu->cpsr.priv = MODE_SYSTEM;
	cpu->halted = 0;
	cpu->cpsr.i = 1;                      // no interrupt runs in the middle of the function
	cpu->cpsr.t = thumb;
	cpu->executionMode = thumb ? MODE_THUMB : MODE_ARM;
	for (int i = 0; i < 4; i++) cpu->gprs[i] = r[i];
	for (uint32_t i = 0; i < highCount; i++) cpu->gprs[4 + i] = high[i];
	ownEnd = ownAt = 0;
	biosTop = biosLow = (uint32_t) cpu->bankedRegisters[BANK_SUPERVISOR][0] & ~3u;
	inBios = 0;
	cpu->gprs[ARM_SP] = top;
	for (uint32_t i = 0; i < onStack; i++) core->rawWrite32(core, top + 4 * i, -1, words[i]);
	cpu->gprs[ARM_LR] = RETURN_TO | 1;
	cpu->gprs[ARM_PC] = address & ~1u;
	if (thumb) ThumbWritePC(cpu); else ARMWritePC(cpu);

	hardware = 0; linkRead = 0; left = 0; clocked = 0; leftFor = 0; readCount = 0; numberCount = 0; pairCount = 0; tableReadCount = 0;
	stackLow = stackStart = top; stackHigh = top + 4 * onStack;
	// the first four arguments come from the call, and r4 and up when the twin says it takes them; the rest from nowhere
	// the check can change
	memset(from, 0, sizeof from);
	memset(also, 0, sizeof also);
	slotCount = 0;
	storedCount = 0; storedNext = 0; storeCount = 0; loadCount = 0;
	for (uint32_t i = 0; i < 4 + highCount; i++) from[i] = (struct origin) { CAME_FROM_ARGUMENT, 4, i, 0, { 0 }, { 0 } };
	aimCount = 0;
	memset(answered, 0, sizeof answered);
	lastOwn = 1;
	beneathMade = beneathFound = 0;
	memset(beneathGiven, 0, sizeof beneathGiven);
	beneathTotal = 0;
	lastReadKept = 0; lastWrote = 0;
	watching = 1;
	uint32_t steps = 0;
	int ended = DID_NOT;
	while (steps < limit) {
		int inThumb = cpu->executionMode == MODE_THUMB;
		uint32_t pc = cpu->gprs[ARM_PC] - (inThumb ? WORD_SIZE_THUMB : WORD_SIZE_ARM);
		if (pc == RETURN_TO) { ended = CAME_BACK; break; }
		// code runs from the cartridge, or from the work memory, where games copy some, or from the BIOS after a swi
		if (pc == 0x00000008u && cpu->privilegeMode == MODE_SUPERVISOR) inBios = 1;
		else if (pc >= BIOS_BYTES) inBios = 0;
		if (!((pc >= CARTRIDGE && pc - CARTRIDGE < romSize) || pc >> 24 == 2 || pc >> 24 == 3 || inBios)) {
			if (!left) { left = 1; leftFor = pc; }
		}
		if (left) { ended = LEFT; break; }
		uint32_t opcode = 0, was[16];
		// back from a function it called, with that one's answer in r0
		int inOwn = pc >= own && pc - own < span;
		if (inOwn && !lastOwn) answered[0] = 1;
		lastOwn = inOwn;
		long codeAt = inImage(pc);
		if (codeAt >= 0 && !ranAsCode[codeAt]) {
			memset(ranAsCode + codeAt, 1, inThumb ? WORD_SIZE_THUMB : WORD_SIZE_ARM);
			for (int i = 0; i < (inThumb ? WORD_SIZE_THUMB : WORD_SIZE_ARM); i++) codeChanged |= changedByCheck[codeAt + i];
			if (codeMarkCount < CODE_MARKS) codeMarks[codeMarkCount++] = codeAt;
		}
		if (inThumb) {
			// what a function compares, a value with a number or with another value, says which numbers are worth giving it
			LOAD_16(opcode, pc & cpu->memory.activeMask, cpu->memory.activeRegion);
			if ((opcode & 0xF800) == 0x2800) pair(cpu->gprs[opcode >> 8 & 7], opcode & 0xFF);
			else if ((opcode & 0xFFC0) == 0x4280) pair(cpu->gprs[opcode & 7], cpu->gprs[opcode >> 3 & 7]);
			else if ((opcode & 0xFF00) == 0x4500) pair(cpu->gprs[(opcode & 7) | (opcode >> 4 & 8)], cpu->gprs[opcode >> 3 & 15]);
			stepNow = steps;
			if (pc >= own && pc - own < span) {
				compared(pc, opcode, (const uint32_t*) cpu->gprs, (pc - own) >> 1);
				// the comparison asked about, and the last call before it, whose own comparisons start again at each
				if (beneathPc && !beneathFound) {
					int kind, a, b;
					uint32_t bValue;
					if (pc == beneathPc && comparison(opcode, (const uint32_t*) cpu->gprs, &kind, &a, &b, &bValue) && ++beneathMade == beneathNth) {
						beneathFound = 1;
						beneathSaid[0] = (uint32_t) kind; beneathSaid[1] = cpu->gprs[a]; beneathSaid[2] = bValue;
					} else if ((opcode & 0xF800) == 0xF000) {
						beneathTotal = 0;
						for (int i = 0; i < 4; i++) {
							beneathGiven[i][0] = cpu->gprs[i];
							originWords(beneathGiven[i] + 1, &from[i]);
						}
					}
				}
			} else if (beneathPc && !beneathFound) madeBeneath(pc, opcode, (const uint32_t*) cpu->gprs);
		} else {
			// and in ARM code a cmp that always runs, with a number, turned as the instruction says, or with another
			// register as it is: code written by hand, as a link's interrupt is, compares that way
			uint32_t arm;
			LOAD_32(arm, pc & cpu->memory.activeMask, cpu->memory.activeRegion);
			if ((arm & 0xFFF00000u) == 0xE3500000u) {
				uint32_t turn = (arm >> 8 & 15) * 2, number = arm & 0xFF;
				pair(cpu->gprs[arm >> 16 & 15], turn ? number >> turn | number << (32 - turn) : number);
			} else if ((arm & 0xFFF00FF0u) == 0xE1500000u) pair(cpu->gprs[arm >> 16 & 15], cpu->gprs[arm & 15]);
		}
		memcpy(was, cpu->gprs, sizeof was);
		lastReadKept = 0; lastWrote = 0; lastOnStack = 0;
		ARMRun(cpu);
		steps++;
		if (inThumb) carry(opcode, was, pc, pc >= own && pc - own < span);
		else for (int r = 0; r < 15; r++) if ((uint32_t) cpu->gprs[r] != was[r]) from[r] = (struct origin) { 0 };
		if (pc >= own && pc - own < span) {
			uint32_t width = inThumb ? WORD_SIZE_THUMB : WORD_SIZE_ARM, place = (pc - own) >> 1;
			uint32_t next = cpu->gprs[ARM_PC] - (cpu->executionMode == MODE_THUMB ? WORD_SIZE_THUMB : WORD_SIZE_ARM);
			if (!ran[place]) ranAt[ranCount++] = place;
			ran[place] |= next == pc + width ? WENT_ON : WENT_ELSEWHERE;
		}
		uint32_t sp = cpu->gprs[ARM_SP];
		if (sp < stackLow && sp >= top - STACK_ROOM) stackLow = sp;
		// a stack that deep is a function calling itself for ever, over the rest of the memory
		else if (sp < top - STACK_ROOM && !left) { left = 1; leftFor = sp; }
	}
	// a write of the game's own where the BIOS kept its stack in this call: what's left there goes by which wrote last, and
	// it's put back below as the BIOS's, which a twin's write isn't, so no twin can follow it (#2524)
	if (!left && ended == CAME_BACK && biosLow < biosTop && ownEnd > (biosLow & ~3u)) { left = 1; leftFor = ownAt; }
	if (left) ended = LEFT;
	else if (ended == CAME_BACK && clocked) ended = CLOCKED;
	else if (ended == CAME_BACK && codeChanged) ended = CODE_CHANGED;
	// a call taken back leaves the image as it was, without what was changed for it
	for (size_t i = 0; ended != CAME_BACK && i < changeMarkCount; i++) changedByCheck[changeMarks[i]] = 0;
	changeMarkCount = 0;
	watching = 0;
	uint32_t gave = cpu->gprs[givesIn];
	for (size_t i = 0; i < readCount; i++) wasRead[inImage(reads[i][0])] = 0;
	// what it read of code it ran from the work memory, as through a pointer it was given, isn't a value to change
	size_t kept = 0;
	for (size_t i = 0; i < readCount; i++) {
		long at = inImage(reads[i][0]);
		int code = 0;
		for (uint32_t b = 0; b < reads[i][1]; b++) code |= ranAsCode[at + b];
		if (!code) { reads[kept][0] = reads[i][0]; reads[kept++][1] = reads[i][1]; }
	}
	readCount = kept;
	// each call marks only the code it ran itself, so the same calls make the same marks
	if (codeMarkCount < CODE_MARKS) for (size_t i = 0; i < codeMarkCount; i++) memset(ranAsCode + codeMarks[i], 0, WORD_SIZE_ARM);
	else memset(ranAsCode, 0, IMAGE);
	codeMarkCount = 0;

	takeImage(after);
	core->loadState(core, state);
	for (int i = 0; i < LINK_BYTES / 2; i++) gba->memory.io[((LINK_AT - 0x04000000u) >> 1) + i] = linkWas[i];
	gba->sio.siocnt = sioCntWas;
	// the stack is the original's own business
	for (uint32_t a = stackLow & ~3u; a < stackHigh; a++) {
		long at = inImage(a);
		if (at >= 0) after[at] = before[at];
	}
	// and so is the BIOS's
	for (uint32_t a = biosLow & ~3u; a < biosTop; a++) {
		long at = inImage(a);
		if (at >= 0) after[at] = before[at];
	}
	giveImage(ended == CAME_BACK ? after : undo);

	out32((uint32_t) ended); out32(gave); out32(steps); out32(hardware); out32(leftFor);
	size_t runsAt = replied + 12, runs = 0;
	out32((uint32_t) readCount); out32((uint32_t) numberCount); out32((uint32_t) pairCount); out32(0); out32((uint32_t) tableReadCount);
	for (size_t i = 0; i < readCount; i++) { out32(reads[i][0]); out32(reads[i][1]); }
	for (size_t i = 0; i < numberCount; i++) out32(numbers[i]);
	for (size_t i = 0; i < pairCount; i++) { out32(pairs[i][0]); out32(pairs[i][1]); }
	for (size_t i = 0; i < tableReadCount; i++) { out32(tableReads[i][0]); out32(tableReads[i][1]); }
	if (ended == CAME_BACK) {
		for (size_t i = 0; i < IMAGE; i++) {
			if (before[i] == after[i]) continue;
			size_t end = i + 1;
			while (end < IMAGE && before[end] != after[end]) end++;
			out32((uint32_t) i); out32((uint32_t) (end - i));
			out(after + i, end - i);
			runs++;
			i = end;
		}
	}
	uint8_t count[4] = { runs & 0xFF, runs >> 8 & 0xFF, runs >> 16 & 0xFF, runs >> 24 & 0xFF };
	memcpy(reply + runsAt, count, 4);
	// what it ran, compared, stored and read through, also for a call that didn't come back, which the check counts
	// nothing of but aims from at the branches it went by before it left (#2170)
	out32((uint32_t) ranCount);
	for (size_t i = 0; i < ranCount; i++) { out32(own + ranAt[i] * 2); out32(ran[ranAt[i]]); }
	out32((uint32_t) aimCount);
	for (size_t i = 0; i < aimCount; i++) for (int w = 0; w < AIM_WORDS; w++) out32(aims[i][w]);
	out32((uint32_t) storeCount);
	for (size_t i = 0; i < storeCount; i++) for (int w = 0; w < STORE_WORDS; w++) out32(stores[i][w]);
	out32((uint32_t) loadCount);
	for (size_t i = 0; i < loadCount; i++) for (int w = 0; w < LOAD_WORDS; w++) out32(loads[i][w]);
	out32(beneathFound);
	if (beneathFound) {
		const size_t kept = beneathTotal < BENEATH ? beneathTotal : BENEATH;
		for (int w = 0; w < 3; w++) out32(beneathSaid[w]);
		out32((uint32_t) kept);
		for (size_t i = 0; i < kept; i++) for (int w = 0; w < AIM_WORDS; w++) out32(beneath[(beneathTotal - kept + i) % BENEATH][w]);
		for (int i = 0; i < 4; i++) for (int w = 0; w < GIVEN_WORDS; w++) out32(beneathGiven[i][w]);
	}
	out32(linkRead);
	answer();
}

// the processor's reads and writes come through here, to see what a call does
static void watchMemory(void) {
	cpu->memory.load32 = load32;
	cpu->memory.load16 = load16;
	cpu->memory.load8 = load8;
	cpu->memory.store32 = store32;
	cpu->memory.store16 = store16;
	cpu->memory.store8 = store8;
	cpu->memory.loadMultiple = loadMultiple;
	cpu->memory.storeMultiple = storeMultiple;
}

// and straight to the emulator, as in a play
static void leaveMemory(void) {
	cpu->memory.load32 = memory.load32;
	cpu->memory.load16 = memory.load16;
	cpu->memory.load8 = memory.load8;
	cpu->memory.store32 = memory.store32;
	cpu->memory.store16 = memory.store16;
	cpu->memory.store8 = memory.store8;
	cpu->memory.loadMultiple = memory.loadMultiple;
	cpu->memory.storeMultiple = memory.storeMultiple;
}

// The functions to see start in play: for every two bytes code can run from, which of them starts there, counted
// from 1, and how many times each has started.
static struct { uint32_t base, size; uint32_t* starts; } places[] = {
	{ 0x08000000, 0, NULL },
	{ 0x03000000, IWRAM_BYTES, NULL },
	{ 0x02000000, EWRAM_BYTES, NULL },
};
#define PLACES_SEEN (sizeof places / sizeof places[0])
static uint32_t* started;
static uint32_t* nextTime;
static uint8_t* endSeen;   // whether each has started in the play's last frame yet
static uint8_t* nthTime;   // which power of three nextTime is
static uint32_t* withMemory;   // which of its starts come with their memory, as 'k' has it
static int sayRest;        // whether the others are said too
static uint32_t watchedCount;

static void watchFunctions(void) {
	uint32_t count = in32();
	watchedCount = count;
	sayRest = 1;
	places[0].size = romSize;
	for (size_t i = 0; i < PLACES_SEEN; i++) {
		free(places[i].starts);
		places[i].starts = calloc(places[i].size / 2 + 1, sizeof(uint32_t));
		if (!places[i].starts) exit(1);
	}
	free(started);
	free(nextTime);
	free(endSeen);
	free(nthTime);
	free(withMemory);
	started = calloc(count + 1, sizeof(uint32_t));
	nextTime = calloc(count + 1, sizeof(uint32_t));
	endSeen = calloc(count + 1, sizeof(uint8_t));
	nthTime = calloc(count + 1, sizeof(uint8_t));
	withMemory = calloc(count + 1, sizeof(uint32_t));
	if (!started || !nextTime || !endSeen || !nthTime || !withMemory) exit(1);
	for (uint32_t which = 0; which < count; which++) {
		uint32_t address = in32() & ~1u;
		nextTime[which] = 1;
		withMemory[which] = ~0u;
		for (size_t i = 0; i < PLACES_SEEN; i++) {
			if (address - places[i].base < places[i].size) places[i].starts[(address - places[i].base) / 2] = which + 1;
		}
	}
	out32(0);
	answer();
}

static void play(void) {
	uint32_t frames = in32();
	uint16_t* buttons = malloc((frames + 1) * sizeof(uint16_t));
	if (!buttons) exit(1);
	for (uint32_t i = 0; i < frames; i++) buttons[i] = (uint16_t) in32();
	uint32_t setCount = in32();
	uint32_t* sets = malloc((setCount + 1) * 4 * sizeof(uint32_t));
	if (!sets) exit(1);
	for (uint32_t i = 0; i < setCount * 4; i++) sets[i] = in32();

	core->reset(core);
	// nothing of a play's reads and writes is looked at, and it runs the same without
	leaveMemory();
	// no frame is drawn, which only the picture would show: the game runs the same
	gba->video.frameskip = gba->video.frameskipCounter = 1 << 30;
	uint32_t nextSet = 0;
	for (uint32_t which = 0; started && nextTime[which]; which++) {
		started[which] = 0;
		nextTime[which] = 1;
		endSeen[which] = 0;
		nthTime[which] = 0;
	}
	for (uint32_t frame = 0; frame < frames; frame++) {
		core->setKeys(core, buttons[frame]);
		for (; nextSet < setCount && sets[nextSet * 4] == frame; nextSet++) {
			// a recording writes to the work memory only
			uint32_t address = sets[nextSet * 4 + 1], bytes = sets[nextSet * 4 + 2], value = sets[nextSet * 4 + 3];
			if (address >> 24 != 2 && address >> 24 != 3) continue;
			if (bytes == 1) core->rawWrite8(core, address, -1, value);
			else if (bytes == 2) core->rawWrite16(core, address, -1, value);
			else core->rawWrite32(core, address, -1, value);
		}
		int32_t frameCounter = gba->video.frameCounter;
		// an instruction at a time, as the proof tools play every frame (original.c)
		while (gba->video.frameCounter == frameCounter) {
			while (cpu->cycles >= cpu->nextEvent) cpu->irqh.processEvents(cpu);
			uint32_t pc = cpu->gprs[ARM_PC] - (cpu->executionMode == MODE_THUMB ? WORD_SIZE_THUMB : WORD_SIZE_ARM);
			for (size_t i = 0; started && i < PLACES_SEEN; i++) {
				if (pc - places[i].base >= places[i].size) continue;
				uint32_t which = places[i].starts[(pc - places[i].base) / 2];
				if (!which) break;
				// its 1st, 3rd, 9th start and so on, and its first in the last frame, where the recording got to
				int counted = ++started[which - 1] == nextTime[which - 1];
				int ending = frame + 1 == frames && !endSeen[which - 1];
				// the 3^n-th is bit n of the starts that come with their memory, and any in the last frame the top one
				const uint32_t bits = (counted && nthTime[which - 1] < 31 ? 1u << nthTime[which - 1] : 0) | (frame + 1 == frames ? 1u << 31 : 0);
				if (counted) {
					nextTime[which - 1] *= 3;
					nthTime[which - 1]++;
				}
				if (ending) endSeen[which - 1] = 1;
				const int whole = (withMemory[which - 1] & bits) != 0;
				if ((counted || ending) && (whole || sayRest)) {
					out32(which - 1); out32(frame); out32(started[which - 1]); out32((uint32_t) whole);
					if (!whole) break;
					for (int r = 0; r < 8; r++) out32((uint32_t) cpu->gprs[r]);
					out32((uint32_t) cpu->gprs[ARM_SP]);
					takeImage(after);
					out(after, IMAGE);
					answer();
				}
				break;
			}
			ARMRun(cpu);
		}
	}
	free(buttons);
	free(sets);
	watchMemory();
	out32(0xFFFFFFFFu);
	out32(frames);
	answer();
}

int main(int argc, char** argv) {
	onWindows(&argv);
	if (argc < 2) {
		fprintf(stderr, "call ROM\n");
		return 2;
	}
	mLogSetDefaultLogger(&logger);
	core = GBACoreCreate();
	core->init(core);
	mCoreInitConfig(core, NULL);
	static color_t video[240 * 160];
	core->setVideoBuffer(core, video, 240);
	if (!mCoreLoadFile(core, argv[1])) {
		fprintf(stderr, "mGBA can't open the copy\n");
		return 1;
	}
	core->reset(core);
	cpu = core->cpu;
	gba = core->board;
	romSize = (uint32_t) gba->memory.romSize;
	memory = cpu->memory;
	watchMemory();
	void* state = malloc(core->stateSize(core));
	if (!state) return 1;

	for (;;) {
		int command = getchar();
		if (command == EOF) break;
		if (command == 'f') {
			for (uint32_t frames = in32(); frames; frames--) core->runFrame(core);
			out32(0);
			answer();
		} else if (command == 'i') {
			out32(stackTop(state));
			out32(romSize);
			// what a call starts with in the registers a function saves for its caller: the game's own as it is now, in the
			// mode a call runs in, which a twin on the console's stack pushes as the original does (#1896)
			core->saveState(core, state);
			ARMSetPrivilegeMode(cpu, MODE_SYSTEM);
			for (int i = 4; i < 12; i++) out32((uint32_t) cpu->gprs[i]);
			core->loadState(core, state);
			out32(RETURN_TO | 1);
			answer();
		} else if (command == 'r') {
			// the hardware's registers as the console has them now, as the calls start from them: each halfword at its
			// distance from 0x04000000, as a version that keeps them itself has them (#1527)
			uint16_t io[sizeof gba->memory.io / 2];
			memcpy(io, gba->memory.io, sizeof io);
			io[0x128 >> 1] = gba->sio.siocnt;
			out(io, sizeof io);
			answer();
		} else if (command == 'm') {
			takeImage(after);
			out(after, IMAGE);
			answer();
		} else if (command == 's') {
			if (fread(after, 1, IMAGE, stdin) != IMAGE) return 1;
			giveImage(after);
			memset(changedByCheck, 0, IMAGE);
			out32(0);
			answer();
		} else if (command == 'u') {
			giveImage(undo);
			out32(0);
			answer();
		} else if (command == 'a') {
			followUnaligned = in32() != 0;
			out32(0);
			answer();
		} else if (command == 'b') {
			beneathPc = in32();
			beneathNth = in32();
			out32(0);
			answer();
		} else if (command == 'g') {
			givesIn = (int) (in32() & 15);
			out32(0);
			answer();
		} else if (command == 'h') {
			uint32_t count = in32(), value;
			highCount = 0;
			for (uint32_t i = 0; i < count; i++) {
				value = in32();
				if (i < 4) high[highCount++] = value;
			}
			out32(0);
			answer();
		} else if (command == 'c') {
			call(state);
		} else if (command == 't') {
			askedTop = in32() & ~3u;
			out32(0);
			answer();
		} else if (command == 'w') {
			watchFunctions();
		} else if (command == 'k') {
			sayRest = in32() != 0;
			for (uint32_t which = 0; which < watchedCount; which++) withMemory[which] = in32();
			out32(0);
			answer();
		} else if (command == 'p') {
			play();
		} else {
			fprintf(stderr, "call doesn't know '%c'\n", command);
			return 2;
		}
	}
	return 0;
}
