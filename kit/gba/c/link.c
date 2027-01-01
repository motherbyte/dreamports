// The link cable between two to four consoles on one page, for a game that drives the serial port itself in its
// multi-player mode, as Nintendo's MultiSio library does. Each console on the page is a WebAssembly of its own, and the
// page is the cable (link.js): it carries the transfers one by one, each a halfword from every console to every console,
// with the game's own interrupt function run after each, at the time the console's clock (clock.h) has them. A game
// looks at what came in, and gets ready what it sends next, at its own time in each frame, which its work decides, so
// it stops there (gba_link_wait) until the page has carried every transfer before that time, and no other. The game
// keeps the port's registers as it keeps the rest of its hardware's and hands them over (gba_link_port); what the port
// itself decides of them is here. A console with no cable has none of it run but the port's own answer.
//
// What the port does follows mGBA 0.10.5's lockstep driver (src/gba/sio/lockstep.c), which the original is played in,
// and GBATEK's SIO Multi-Player Mode: the console with number 0 is the parent, the only one that starts a transfer; the
// port says every console is there once all are in the mode; and a console's number shows from its first transfer on.
#include "clock.h"
#include "gba.h"
#include "kit.h"
#include "link.h"
#include "page.h"

enum {
  AT_IE = 0x200, AT_IF = 0x202, AT_IME = 0x208, AT_TM3CNT = 0x10E, AT_MULTI = 0x120, AT_SIOCNT = 0x128, AT_SEND = 0x12A, AT_RCNT = 0x134,
  CNT_CHILD = 0x0004, CNT_ALL_READY = 0x0008, CNT_NUMBER = 0x0030, CNT_ERROR = 0x0040, CNT_START = 0x0080, CNT_IRQ = 0x4000,
  IRQ_TIMER3 = 0x0040, IRQ_SERIAL = 0x0080, TIMER_ON = 0x0080, TIMER_IRQ = 0x0040, AT_TM3COUNT = 0x10C,
};

// The interrupts' times, in cycles, as the consoles linked in mGBA have them with the library's interrupt function:
// from timer 3's start, once the store of it is over, to the processor being asked when it runs over; from a transfer
// handed over to the processor being asked; more than any instruction takes; from the processor taking the interrupt to
// the function's start; from there to where it starts the timer again; and what each interrupt, the parent's and the
// others', puts the code it stops back by, whose own memory's waits come on top.
enum { TO_ASK = 5, TO_PROCESSOR = 7, INSTRUCTION = 16, TO_FUNCTION = 44, TO_TIMER = 191, PARENT_INTERRUPT = 259, CHILD_INTERRUPT = 246 };

static uint16_t *port;              // the game's registers, from 0x04000000 on
static void (*port_interrupt)(uint16_t);
static int consoles, me, all_ready, number;
// in the console's time: where its processor is in the link's work of a frame, when that frame's work started, when an
// interrupt now running started, and when timer 3 was last started
static uint64_t now, busy, interrupted, timer_from, timer_over;
static int waiting, interrupting;
static uint64_t asked, taken;       // when the processor was asked for an interrupt of the cable, and when it took it
static uint32_t back;               // the waits of its way back to the code it stops
static int32_t longer;              // how much longer than its usual way the interrupt's function took
// how much later than the clock says the processor's work is, by the interrupts since the V-blank before, and since the
// frame's work started, which waits for the blank lines to be over whatever came in them, but for work in those lines
// that took past their end, when the frame's goes straight on from it
static uint64_t put_back, put_back_from, behind;
static uint64_t blank_over;         // when the work in the blank lines was over
static uint32_t last_look;          // and from there to the frame's work, when none of those lines is left

/** The game's own copy of the registers, by how far each is from 0x04000000, and what runs its interrupt function for
 *  the interrupts in `flags`, as IF has them. */
void gba_link_port(uint16_t *registers, void (*interrupt)(uint16_t flags)) {
  port = registers;
  port_interrupt = interrupt;
}

static int in_mode(void) { return port && !(port[AT_RCNT >> 1] & 0x8000) && (port[AT_SIOCNT >> 1] & 0x3000) == 0x2000; }

int gba_linked(void) { return consoles >= 2; }

/** SIOCNT as the processor reads it, when the game's copy of it holds `kept`: on a cable in the multi-player mode, the
 *  bits the port itself sets are the cable's. With no cable in that mode, it says all are ready, number 0, and that
 *  another console is the parent, as mGBA 0.10.5's port with nothing in it does (src/gba/sio.c). */
uint16_t gba_link_control(uint16_t kept) {
  if (!in_mode()) return kept;
  if (!gba_linked()) return (uint16_t)((kept & ~(CNT_NUMBER | CNT_ERROR)) | CNT_CHILD | CNT_ALL_READY);
  return (uint16_t)((kept & ~(CNT_CHILD | CNT_ALL_READY | CNT_NUMBER | CNT_ERROR)) | (me ? CNT_CHILD : 0) | (all_ready ? CNT_ALL_READY : 0) | number << 4);
}

void gba_link_wait(uint32_t cycles) {
  if (!gba_linked() || !in_mode()) return;
  now = gba_clock_now() + behind + cycles;
  waiting = 1;
  kit_pause();
  waiting = 0;
}

void gba_link_timer(void) {
  if (interrupting) timer_from = gba_link_held(interrupted, interrupted + (uint64_t)(TO_TIMER + longer));
  else timer_from = now > gba_clock_now() + behind ? now : gba_clock_now() + behind;
}

void gba_link_longer(int32_t cycles) { longer += cycles; }

// the V-blank before `when`, of the latest ones
static uint64_t vblank_before(uint64_t when) {
  uint32_t frame = gba_clock_frame() + 1;
  while (frame && gba_clock_frame_end(frame) > when) frame--;
  return gba_clock_frame_end(frame);
}
void gba_link_blank_over(uint32_t cycles) {
  blank_over = gba_clock_now();
  last_look = cycles;
}

// how much later the frame's work starts by the interrupts in the blank lines before it: only by what they put the work
// in those lines past their end
static uint64_t late_by(uint64_t cycles) {
  const uint64_t started = blank_over + last_look + cycles;
  return blank_over < vblank_before(busy) || started <= busy ? 0 : started - busy;
}

void gba_link_busy(void) {
  busy = gba_clock_now();
  behind = put_back_from == vblank_before(busy) ? late_by(put_back) : 0;
}

static int at_work(uint64_t when) { return when >= busy && busy >= vblank_before(when); }
static uint64_t put_back_at(uint64_t when) { return at_work(when) ? behind : vblank_before(when) == put_back_from ? put_back : 0; }

uint64_t gba_link_really(uint64_t when) { return gba_linked() && in_mode() ? when + put_back_at(when) : when; }

// the processor asked for an interrupt at `when`, which waits for the instruction under way, a copy that runs then, or
// another interrupt's function; gives when the interrupt's own function starts
static uint64_t let_in(uint64_t when) {
  uint64_t later = put_back_at(when);
  asked = when;
  taken = gba_link_let_in(when - later) + later;
  back = gba_link_way_back();
  return gba_link_held(taken, taken + TO_FUNCTION);
}

// when the emulator hands a transfer over that is due at `due`, which it does between two instructions: it counts the
// interrupt's cycles to the processor from there, however late that is (_finishTransfer, lockstep.c). A copy or another
// interrupt's function doesn't keep it waiting.
static uint64_t handed_over(uint64_t due) {
  uint64_t later = put_back_at(due), between = gba_link_let_in(due - later) + later;
  return between - due < INSTRUCTION ? between : due;
}

static void interrupt(uint16_t flag) {
  if (!(port[AT_IME >> 1] & 1) || !(port[AT_IE >> 1] & flag)) {
    port[AT_IF >> 1] |= flag;   // raised, for when the game lets it in
    return;
  }
  interrupting = 1;
  longer = 0;
  port_interrupt(flag);
  interrupting = 0;
  // the console's processor was at its frame's work, which goes on later for it
  gba_link_beside_line(asked, taken);
  uint32_t cycles = (uint32_t)((me ? CHILD_INTERRUPT : PARENT_INTERRUPT) + longer) + back;
  if (at_work(taken)) {
    behind += cycles;
    if (waiting) now += cycles;
    gba_link_sound_later(taken, UINT64_MAX, cycles);
  } else {
    const int before = busy > taken && vblank_before(busy) == vblank_before(taken);
    const uint64_t was = before ? late_by(put_back_at(taken)) : 0;
    put_back = put_back_at(taken) + cycles;
    put_back_from = vblank_before(taken);
    const uint64_t later = before ? late_by(put_back) - was : 0;
    gba_link_sound_later(taken, busy > taken ? busy : UINT64_MAX, cycles);
    if (later) gba_link_sound_later(busy, UINT64_MAX, (uint32_t)later);
    behind += later;
    if (waiting) now += later;
  }
}

/** This console joins a cable of `count`, as number `id` from 0. */
EXPORT("dp_link_join") void dp_link_join(int count, int id) {
  consoles = count;
  me = id;
  number = 0;
  all_ready = 0;
  gba_link_keep_starts();
}

/** Whether the port is in the multi-player mode. */
EXPORT("dp_link_ready") int dp_link_ready(void) { return in_mode(); }
/** Whether every console's is, as the port says to the game. */
EXPORT("dp_link_all_ready") void dp_link_all_ready(int all) { all_ready = all; }

/** Whether the console waits for the cable partway through its frame, and the time it has reached, in cycles from
 *  power-on: where it waits, or else its frame's end. The parent's is where the function of an interrupt taken as late as
 *  that starts, as dp_link_next gives its transfers. */
EXPORT("dp_link_waits") int dp_link_waits(void) { return waiting; }
EXPORT("dp_link_at") double dp_link_at(void) { return (double)(!waiting ? gba_clock_now() : me ? now : now + TO_FUNCTION); }

static int timer_paces(void) { return (port[AT_TM3CNT >> 1] & (TIMER_ON | TIMER_IRQ)) == (TIMER_ON | TIMER_IRQ); }

/** When the parent starts its next transfer: at once if it asked for one, or else as timer 3, which paces them, runs
 *  over and its interrupt asks. Below 0 for none. */
EXPORT("dp_link_next") double dp_link_next(void) {
  static const uint8_t shifts[4] = { 0, 6, 8, 10 };   // the timer's cycles a count
  if (!in_mode() || me != 0) return -1;
  if (port[AT_SIOCNT >> 1] & CNT_START) return all_ready ? (double)now : -1;
  if (!timer_paces()) return -1;
  timer_over = timer_from + ((uint64_t)(0x10000 - port[AT_TM3COUNT >> 1]) << shifts[port[AT_TM3CNT >> 1] & 3]);
  return (double)let_in(timer_over + TO_ASK);
}

/** The parent's part before the transfer at `when`, which dp_link_next gave. Gives when the transfer starts, in the
 *  parent's time, once the interrupt's function gets to it, or below 0 if none does. */
EXPORT("dp_link_starts") double dp_link_starts(double when) {
  if (!in_mode() || me != 0) return -1;
  uint64_t started = (uint64_t)when;
  if (!(port[AT_SIOCNT >> 1] & CNT_START) && timer_paces()) {
    interrupted = (uint64_t)when;
    timer_from = timer_over;   // it runs on from its count again
    interrupt(IRQ_TIMER3);
    started = gba_link_held(interrupted, interrupted + (uint64_t)(TO_TIMER + longer));
  }
  return all_ready && (port[AT_SIOCNT >> 1] & CNT_START) ? (double)started : -1;
}

/** The halfword this console sends in the next transfer. */
EXPORT("dp_link_sends") int dp_link_sends(void) { return in_mode() ? port[AT_SEND >> 1] : 0xFFFF; }

/** A transfer over, its interrupt asked for at `when` in this console's time, when no instruction keeps it waiting: what
 *  each console sent, the start switched off, and the port's interrupt when the game asks. */
EXPORT("dp_link_received") void dp_link_received(double when, int a, int b, int c, int d) {
  if (!in_mode()) return;
  interrupted = let_in(handed_over((uint64_t)when - TO_PROCESSOR) + TO_PROCESSOR);
  port[AT_MULTI >> 1] = (uint16_t)a;
  port[(AT_MULTI >> 1) + 1] = (uint16_t)b;
  port[(AT_MULTI >> 1) + 2] = (uint16_t)c;
  port[(AT_MULTI >> 1) + 3] = (uint16_t)d;
  port[AT_SIOCNT >> 1] &= (uint16_t)~CNT_START;
  number = me;
  if (port[AT_SIOCNT >> 1] & CNT_IRQ) interrupt(IRQ_SERIAL);
}
