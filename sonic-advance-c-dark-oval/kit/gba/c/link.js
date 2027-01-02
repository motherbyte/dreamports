// The link cable between two to four consoles on one page, each a game in C of its own (game.js), for a game that
// drives the serial port itself (link.c). The page steps every console a frame, then calls `endFrame()`, which carries
// the frame's transfers: in each, every console's halfword reaches every console, and the game's own interrupt function
// takes it.
//
// When a transfer comes decides what a game finds: Nintendo's MultiSio library looks once a frame for the packets that
// came in whole, and then gets its next one ready, at a time that depends on the rest of the frame's work. A console that
// looks early after a frame it looked late in misses a packet it would otherwise have. So a console stops at each
// (gba_link_wait, link.c), its frame unfinished, and here the consoles go on in the order of their times, each once the
// transfers before its own are carried. The parent's timer starts each transfer. A console between the parent and the
// last one is asked to take it a little after, as long as a transfer lasts, and the last one's time runs behind the
// rest, by the same cycles with 2, 3 and 4 of them, as the consoles linked in mGBA 0.10.5 do, which the original is
// played in: so its packets reach the others a frame later than theirs reach it. There a console's screen also slips a
// little once it's linked, by 2 cycles whenever a line of it comes with an interrupt of the cable, each console's by its
// own (clock.c).

// from a transfer's start, in the parent's time, to when each other console is asked to take it, in its own; and the
// least from the parent's interrupt function's start to the transfer's
const BETWEEN = 3015, LAST = -114970, SOONEST = 160, NOBODY = 0xFFFF;

/** The cable between `games`, each what loadGame gave, the parent first. */
export function createCable(games) {
  const ports = games.map(({ game }) => game), last = ports.length - 1, ids = ports.map((_, id) => id);
  const apart = ids.map(id => (id === 0 ? 0 : id === last ? LAST : BETWEEN));
  ports.forEach((port, id) => port.dp_link_join(ports.length, id));
  const at = id => ports[id].dp_link_at() - (id ? apart[id] + SOONEST : 0);
  const earliest = some => some.reduce((first, id) => (at(id) < at(first) ? id : first));

  function carry(next) {
    const started = ports[0].dp_link_starts(next);
    if (started < 0) return;
    const sent = [0, 1, 2, 3].map(id => ports[id]?.dp_link_sends() ?? NOBODY);
    for (const id of ids) {
      const when = started + apart[id];
      // one that stopped just before it goes on first
      while (id && ports[id].dp_link_waits() && ports[id].dp_link_at() < when) games[id].goOn();
      ports[id].dp_link_received(when, ...sent);
    }
  }

  // the transfers still to come in the last console's frame, which the parent starts in its next one
  function foresee() {
    for (let n = 0, starts; (starts = ports[0].dp_link_foretells(n)) >= 0 && starts + LAST < ports[last].dp_link_at(); n++) {
      ports[last].dp_link_foreseen(starts + LAST, n);
    }
  }

  return {
    /** Every console has run its frame, or stopped partway through it at the cable's work: the transfers up to where
     *  they all are, and the rest of each frame. */
    endFrame() {
      const all = ports.every(port => port.dp_link_ready()) ? 1 : 0;
      for (const port of ports) port.dp_link_all_ready(all);
      for (;;) {
        const waiting = ids.filter(id => ports[id].dp_link_waits()), first = earliest(waiting.length ? waiting : ids);
        const next = ports[0].dp_link_next();
        if (next >= 0 && next <= at(first)) carry(next);
        else if (waiting.length) games[first].goOn();
        else return foresee();
      }
    },
  };
}
