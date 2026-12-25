// For the C kit's test of the link cable (link.mjs): a game that drives the serial port itself, in the way games of the
// time do, but written for this test alone. Each frame it sends a packet, a mark and 12 halfwords, one a transfer, which
// its parent paces with timer 3, and keeps the last whole packet each console sent.

#include "gba.h"
#include "page.h"

enum { IE = 0x100, IF = 0x101, IME = 0x104, TM3CNT = 0x87, MULTI = 0x90, SIOCNT = 0x94, SEND = 0x95, RCNT = 0x9A, WORDS = 13, MARK = 0xFEFE };

static uint16_t io[0x200], packet[WORDS], coming[4][WORDS], got[4][WORDS];
static int sent, at[4], frame, interrupts;

static void interrupt(uint16_t flags) {
  if (flags & 0x40) io[SIOCNT] |= 0x80;   // the parent's timer: the next transfer
  if (!(flags & 0x80)) return;
  interrupts++;
  for (int p = 0; p < 4; p++) {
    const uint16_t word = io[MULTI + p];
    if (at[p] == 0 && word != MARK) continue;
    coming[p][at[p]++] = word;
    if (at[p] < WORDS) continue;
    for (int i = 0; i < WORDS; i++) got[p][i] = coming[p][i];
    at[p] = 0;
  }
  sent++;
  io[SEND] = sent < WORDS ? packet[sent] : 0;
  if (sent == WORDS + 1) io[TM3CNT] = 0;   // one more than the packet, so no mark is ever taken for a word
}

void game_start(void) {
  gba_link_port(io, interrupt);
  io[RCNT] = 0;
  io[SIOCNT] = 0x6003;
  io[IE] = 0xC0;
  io[IME] = 1;
}

void game_step(uint16_t keys) {
  packet[0] = MARK;
  packet[1] = (uint16_t)++frame;
  for (int i = 2; i < WORDS; i++) packet[i] = (uint16_t)(keys * 31 + frame * 7 + i);
  sent = 0;
  io[SEND] = packet[0];
  if (!(gba_link_control(io[SIOCNT]) & 4)) io[TM3CNT] = 0xC0;
}

/** Halfword `word` of the last whole packet from console `player`, what SIOCNT reads as, and the transfers so far. */
EXPORT("link_got") int link_got(int player, int word) { return got[player][word]; }
EXPORT("link_control") int link_control(void) { return gba_link_control(io[SIOCNT]); }
EXPORT("link_kept") int link_kept(void) { return io[SIOCNT]; }
EXPORT("link_transfers") int link_transfers(void) { return interrupts; }
/** The serial port put to another use, or back. */
EXPORT("link_away") void link_away(int away) { io[RCNT] = away ? 0x8000 : 0; }
