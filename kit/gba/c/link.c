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
static uint64_t wait_at;            // when it waits, by the clock alone
static uint64_t asked, taken;       // when the processor was asked for an interrupt of the cable, and when it took it
static uint32_t back;               // the waits of its way back to the code it stops
static uint32_t jump_held;          // the cycles of its jump to the interrupt that a copy it came in took up
static int32_t longer;              // how much longer than its usual way the interrupt's function took
// that of each interrupt since the game last got ready what it sends, which the next ones go by until it does again
enum { PACKET = 32 };
static int32_t usual[PACKET];
static uint32_t since_ready;
static int32_t usual_at(uint32_t n) { return usual[since_ready + n < PACKET ? since_ready + n : PACKET - 1]; }
// how much later than the clock says the processor's work is, by the interrupts since the V-blank before, and since the
// frame's work started, which waits for the blank lines to be over whatever came in them, but for work in those lines
// that took past their end, when the frame's goes straight on from it
static uint64_t put_back, put_back_from, behind;
// the latest lines' H-blank interrupts: when the processor took each, when its line ended, and which line. An interrupt
// of the cable's asked for before the handler looks at what is raised goes first; the line count is read then, so much
// after the cable's was taken, its own function's time but for what it's longer by
enum { LINES_KEPT = 256, TO_LINE_FUNCTION = 54, LOOKS = 28, PARENT_TO_COUNT = 333, CHILD_TO_COUNT = 320 };
// and how long each held the code it stopped, whose way back from its function's end takes so much in the cartridge
enum { LINE = 1232, LINE_DUE = 211, LINE_BACK = 19 };   // and how long before a line ends the processor is asked
static struct { uint64_t taken, over; int line, held; } lines[LINES_KEPT];
static uint32_t lines_count;
static int line_runs;
static uint64_t blank_over;         // when the work in the blank lines was over
static uint32_t last_look;          // and from there to the frame's work, when none of those lines is left
static uint64_t waited;             // when the wait for those lines ended, by the clock,
static uint32_t looks_every, looked, look_to; // how often it looks, how long after the last line its last look came, and
                                    // from there to the wait's end
// the interrupts in those lines, each when it was taken and how much it put back what it stopped by
enum { IN_BLANK = 32 };
static struct { uint64_t taken; uint32_t cycles; } in_blank[IN_BLANK];
static uint32_t in_blank_count;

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
void gba_link_blank_waited(uint32_t every, uint32_t after) {
  waited = gba_clock_now();
  looks_every = every;
  look_to = after;
  looked = (uint32_t)(waited - after - gba_link_line_start()) % every;
}

// how much later the frame's work starts by the first `count` interrupts in the blank lines before it, or sooner: by what
// they put the work in those lines past their end, or else by where they put the looks of the wait for it. One that
// comes before a look moves it and all after it, and the first to find the lines over is the last: the one after an
// interrupt that ran past their end, however late, and one that comes once it has looked holds the work itself
static int64_t late_by(uint32_t count) {
  uint64_t cycles = 0;
  if (blank_over < vblank_before(busy)) return 0;
  for (uint32_t i = 0; i < count; i++) cycles += in_blank[i].cycles;
  const uint64_t started = blank_over + last_look + cycles;
  if (started > busy) return (int64_t)(started - busy);
  if (waited != busy) return 0;
  const uint64_t last = waited - look_to, ended = last - looked;
  uint64_t look = last, held = 0;
  for (uint32_t i = 0; i < count; i++) {
    const uint64_t at = in_blank[i].taken;
    if (at > look) { held += in_blank[i].cycles; continue; }
    look -= (look - at) / looks_every * looks_every;
    look += in_blank[i].cycles;
    if (look < ended) look += (ended - look + looks_every - 1) / looks_every * looks_every;
  }
  return (int64_t)(look + held - last);
}

void gba_link_busy(void) {
  busy = gba_clock_now();
  behind = put_back_from == vblank_before(busy) ? (uint64_t)late_by(in_blank_count) : 0;   // below 0 when sooner
}

static int at_work(uint64_t when) { return when >= busy && busy >= vblank_before(when); }
static uint64_t put_back_at(uint64_t when) { return at_work(when) ? behind : vblank_before(when) == put_back_from ? put_back : 0; }

// the line's interrupt the processor took last before `when` or at it, and how long it held the code it stopped: one the
// clock has run, or, past those, one it will, as they come a line apart. 0 when none came near
static uint64_t line_before(uint64_t when, uint64_t *held) {
  for (uint32_t i = 0; i < LINES_KEPT && i < lines_count; i++) {
    const uint32_t at = (lines_count - 1 - i) % LINES_KEPT;
    if (lines[at].taken > when) continue;
    *held = (uint64_t)lines[at].held;
    const uint64_t due = lines[at].over - LINE_DUE;
    if (when < due + LINE) return lines[at].taken;
    return when - due < 2 * LINE ? due + LINE : 0;
  }
  return 0;
}

// work put back meets the interrupts of the lines that start meanwhile, which the clock has only after it: how much
// later the work at `when`, by the clock, really is when the cable puts it back by `by`
static uint64_t with_lines(uint64_t when, uint64_t by) {
  uint64_t later = by, held = 0, line = when;
  for (;;) {
    line = line_before(line + LINE, &held);
    if (line <= when || line > when + later) return later;
    later += held;
  }
}
// and the same for the work that really is at `when`
static uint64_t really_back_at(uint64_t when) {
  const uint64_t by = put_back_at(when);
  uint64_t later = by;
  if (at_work(when)) for (int i = 0; i < 4; i++) later = with_lines(when - later, by);
  return later;
}

uint64_t gba_link_really(uint64_t when) {
  if (!gba_linked() || !in_mode()) return when;
  return when + (at_work(when) ? with_lines(when, behind) : put_back_at(when));
}

void gba_link_wait(uint32_t cycles) {
  if (!gba_linked() || !in_mode()) return;
  wait_at = gba_clock_now() + cycles;
  now = wait_at + with_lines(wait_at, behind);
  waiting = 1;
  kit_pause();
  waiting = 0;
  since_ready = 0;
}

void gba_link_timer(void) {
  if (interrupting) timer_from = gba_link_held(interrupted, interrupted + (uint64_t)(TO_TIMER + longer));
  else {
    const uint64_t at = gba_clock_now() + with_lines(gba_clock_now(), behind);
    timer_from = now > at ? now : at;
  }
}

// when the work under way at `when` lets an interrupt in. The clock has the work sooner than it really is, but the
// lines' interrupts at their own times, so one it has there isn't what the work is at
static uint64_t work_lets_in(uint64_t when) {
  const uint64_t later = really_back_at(when);
  uint64_t at = when - later, held = 0, line = later ? line_before(at, &held) : 0, more = 0;
  if (line && at < line + held) more = line + held - at;
  return gba_link_let_in(at + more) + later - more;
}

// the processor asked for an interrupt at `when`, which waits for the instruction under way, a copy that runs then, or
// another interrupt's function; gives when the interrupt's own function starts
static uint64_t let_in(uint64_t when) {
  asked = when;
  taken = work_lets_in(when);
  back = gba_link_way_back();
  // one that comes in a copy is taken there and then, and its jump's 2 cycles pass while the copy holds the processor
  jump_held = taken - when >= INSTRUCTION ? 2 : 0;
  // one that comes with a line's, or before its handler looks, goes before it, and one after that waits for it to end
  uint64_t held = 0, line = line_before(when + INSTRUCTION, &held);
  if (line && when > line + LOOKS && when < line + held) { taken = line + held; jump_held = 0; }
  else if (line && when <= line + LOOKS && taken > line) { taken = line; jump_held = 0; }
  return gba_link_held(taken, taken + TO_FUNCTION - jump_held);
}

// when the emulator hands a transfer over that is due at `due`, which it does between two instructions: it counts the
// interrupt's cycles to the processor from there, however late that is (_finishTransfer, lockstep.c). A copy or another
// interrupt's function doesn't keep it waiting.
static uint64_t handed_over(uint64_t due) {
  const uint64_t between = work_lets_in(due);
  return between - due < INSTRUCTION ? between : due;
}

void gba_link_line(int line) {
  if (!gba_linked() || !in_mode()) return;
  const uint64_t over = gba_link_next_line();
  if (over) {
    lines[lines_count % LINES_KEPT].taken = gba_clock_now() - TO_LINE_FUNCTION;
    lines[lines_count % LINES_KEPT].over = over;
    lines[lines_count % LINES_KEPT].held = 0;
    lines[lines_count++ % LINES_KEPT].line = line;
    line_runs = 1;
  }
  gba_line_interrupt(1);
}
void gba_link_line_over(void) {
  if (line_runs) {
    const uint32_t at = (lines_count - 1) % LINES_KEPT;
    lines[at].held = (int)(gba_clock_now() - lines[at].taken) + LINE_BACK;
  }
  line_runs = 0;
  gba_line_interrupt(0);
}

// the line whose interrupt the cable's, taken at `taken`, puts back past its end, when the page is still to draw it
static void lines_late(void) {
  const uint64_t ended = vblank_before(gba_clock_now()), drawn = waiting || !ended ? ended : vblank_before(ended - 1);
  const uint64_t counted = taken + (uint64_t)((me ? CHILD_TO_COUNT : PARENT_TO_COUNT) + longer);
  for (uint32_t i = 0; i < LINES_KEPT && i < lines_count; i++) {
    const uint32_t at = (lines_count - 1 - i) % LINES_KEPT;
    if (lines[at].over < taken || lines[at].over < drawn) break;
    if (taken <= lines[at].taken && counted >= lines[at].over) gba_line_late(lines[at].line + 1);
  }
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
  if (since_ready < PACKET) usual[since_ready++] = longer;
  // the console's processor was at its frame's work, which goes on later for it
  gba_link_beside_line(asked, jump_held ? asked : taken);
  lines_late();
  uint32_t cycles = (uint32_t)((me ? CHILD_INTERRUPT : PARENT_INTERRUPT) + longer) + back - jump_held;
  if (at_work(taken)) {
    behind += cycles;
    gba_link_sound_later(taken, UINT64_MAX, (int32_t)cycles);
  } else {
    const int before = busy > taken && vblank_before(busy) == vblank_before(taken);
    put_back = put_back_at(taken) + cycles;
    if (put_back_from != vblank_before(taken)) in_blank_count = 0;
    put_back_from = vblank_before(taken);
    const int64_t was = before ? late_by(in_blank_count) : 0;
    if (in_blank_count < IN_BLANK) {
      in_blank[in_blank_count].taken = taken;
      in_blank[in_blank_count++].cycles = cycles;
    }
    const int64_t later = before ? late_by(in_blank_count) - was : 0;
    gba_link_sound_later(taken, busy > taken ? busy : UINT64_MAX, (int32_t)cycles);
    if (later) gba_link_sound_later(busy, UINT64_MAX, (int32_t)later);
    behind += (uint64_t)later;
  }
  if (waiting) now = wait_at + with_lines(wait_at, behind);
}

/** This console joins a cable of `count`, as number `id` from 0. */
EXPORT("dp_link_join") void dp_link_join(int count, int id) {
  consoles = count;
  me = id;
  number = 0;
  all_ready = 0;
  gba_link_keep_starts();
  gba_late_lines();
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

// The last console's time runs behind the parent's, so the transfers that come in the last lines of its frame start only
// in the parent's next one. They come as the timer has them, whatever the consoles do meanwhile, so what they do to the
// lines of this frame's picture can be seen before the page draws it.

/** When the parent starts the transfer that comes `n` after the next, as its timer goes on, or below 0 for none. */
EXPORT("dp_link_foretells") double dp_link_foretells(int n) {
  double next = dp_link_next();
  if (next < 0 || !all_ready || (port[AT_SIOCNT >> 1] & CNT_START)) return -1;
  const uint64_t paced = timer_over - timer_from;
  uint64_t starts = (uint64_t)next + (uint64_t)(TO_TIMER + usual_at(0));
  for (int i = 1; i <= n; i++) starts += paced + (uint64_t)(TO_ASK + TO_FUNCTION + TO_TIMER + usual_at((uint32_t)i));
  return (double)starts;
}
/** The transfer that comes `n` after the next, its interrupt asked for at `when` in this console's time: only the lines of
 *  the picture it makes late. */
EXPORT("dp_link_foreseen") void dp_link_foreseen(double when, int n) {
  if (!in_mode() || !(port[AT_SIOCNT >> 1] & CNT_IRQ) || !(port[AT_IME >> 1] & 1) || !(port[AT_IE >> 1] & IRQ_SERIAL)) return;
  let_in(handed_over((uint64_t)when - TO_PROCESSOR) + TO_PROCESSOR);
  longer = usual_at((uint32_t)n);
  lines_late();
}
