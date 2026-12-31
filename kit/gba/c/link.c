// The link cable between two to four consoles on one page, for a game that drives the serial port itself in its
// multi-player mode, as Nintendo's MultiSio library does. Each console on the page is a WebAssembly of its own, and the
// page is the cable (link.js): once every console has run its frame, the page carries the frame's transfers one by one,
// each a halfword from every console to every console, with the game's own interrupt function run after each. The game
// keeps the port's registers as it keeps the rest of its hardware's and hands them over (gba_link_port); what the port
// itself decides of them is here. A console with no cable has none of it run but the port's own answer.
//
// What the port does follows mGBA 0.10.5's lockstep driver (src/gba/sio/lockstep.c), which the original is played in,
// and GBATEK's SIO Multi-Player Mode: the console with number 0 is the parent, the only one that starts a transfer; the
// port says every console is there once all are in the mode; and a console's number shows from its first transfer on.
#include "gba.h"
#include "page.h"

enum {
  AT_IE = 0x200, AT_IF = 0x202, AT_IME = 0x208, AT_TM3CNT = 0x10E, AT_MULTI = 0x120, AT_SIOCNT = 0x128, AT_SEND = 0x12A, AT_RCNT = 0x134,
  CNT_CHILD = 0x0004, CNT_ALL_READY = 0x0008, CNT_NUMBER = 0x0030, CNT_ERROR = 0x0040, CNT_START = 0x0080, CNT_IRQ = 0x4000,
  IRQ_TIMER3 = 0x0040, IRQ_SERIAL = 0x0080, TIMER_ON = 0x0080, TIMER_IRQ = 0x0040,
};

static uint16_t *port;              // the game's registers, from 0x04000000 on
static void (*port_interrupt)(uint16_t);
static int consoles, me, all_ready, number;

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

static void interrupt(uint16_t flag) {
  if (!(port[AT_IME >> 1] & 1) || !(port[AT_IE >> 1] & flag)) {
    port[AT_IF >> 1] |= flag;   // raised, for when the game lets it in
    return;
  }
  port_interrupt(flag);
}

/** This console joins a cable of `count`, as number `id` from 0. */
EXPORT("dp_link_join") void dp_link_join(int count, int id) {
  consoles = count;
  me = id;
  number = 0;
  all_ready = 0;
}

/** Whether the port is in the multi-player mode. */
EXPORT("dp_link_ready") int dp_link_ready(void) { return in_mode(); }
/** Whether every console's is, as the port says to the game. */
EXPORT("dp_link_all_ready") void dp_link_all_ready(int all) { all_ready = all; }

/** The parent's part before a transfer: one it asked for already starts, or else timer 3, which paces them, runs over
 *  and its interrupt asks. Gives whether a transfer starts. */
EXPORT("dp_link_starts") int dp_link_starts(void) {
  if (!in_mode() || me != 0) return 0;
  if (!(port[AT_SIOCNT >> 1] & CNT_START) && (port[AT_TM3CNT >> 1] & (TIMER_ON | TIMER_IRQ)) == (TIMER_ON | TIMER_IRQ)) interrupt(IRQ_TIMER3);
  return all_ready && (port[AT_SIOCNT >> 1] & CNT_START) != 0;
}

/** The halfword this console sends in the next transfer. */
EXPORT("dp_link_sends") int dp_link_sends(void) { return in_mode() ? port[AT_SEND >> 1] : 0xFFFF; }

/** A transfer over: what each console sent, the start switched off, and the port's interrupt when the game asks. */
EXPORT("dp_link_received") void dp_link_received(int a, int b, int c, int d) {
  if (!in_mode()) return;
  port[AT_MULTI >> 1] = (uint16_t)a;
  port[(AT_MULTI >> 1) + 1] = (uint16_t)b;
  port[(AT_MULTI >> 1) + 2] = (uint16_t)c;
  port[(AT_MULTI >> 1) + 3] = (uint16_t)d;
  port[AT_SIOCNT >> 1] &= (uint16_t)~CNT_START;
  number = me;
  if (port[AT_SIOCNT >> 1] & CNT_IRQ) interrupt(IRQ_SERIAL);
}
