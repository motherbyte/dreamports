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
// last one takes it a little after, as long as a transfer lasts, and the last one's time runs behind the rest, by the
// same cycles with 2, 3 and 4 of them, as the consoles linked in mGBA 0.10.5 do, which the original is played in: so its
// packets reach the others a frame later than theirs reach it. There a console's frames also slip a little once it's
// linked, by 2 or 4 cycles whenever an interrupt of the cable comes with a line of the screen, and on the whole more on
// every console than on the parent, which over a long race decides whether a packet is ready in time.

const BETWEEN = 3260, LAST = -114745, SLIP = 0.015, NOBODY = 0xFFFF;

/** The cable between `games`, each what loadGame gave, the parent first. */
export function createCable(games) {
  const ports = games.map(({ game }) => game), last = ports.length - 1, ids = ports.map((_, id) => id);
  // from a transfer's start, in the parent's time, to when each console has it, in its own
  const apart = ids.map(id => (id === 0 ? 0 : id === last ? LAST : BETWEEN));
  let linked = 0;   // the frames every console has been in the mode for
  ports.forEach((port, id) => port.dp_link_join(ports.length, id));
  const after = id => (id ? apart[id] - Math.round(SLIP * linked) : 0);
  const at = id => ports[id].dp_link_at() - after(id);
  const earliest = some => some.reduce((first, id) => (at(id) < at(first) ? id : first));

  function carry(when) {
    if (!ports[0].dp_link_starts(when)) return;
    const sent = [0, 1, 2, 3].map(id => ports[id]?.dp_link_sends() ?? NOBODY);
    ports.forEach((port, id) => port.dp_link_received(when + after(id), ...sent));
  }

  return {
    /** Every console has run its frame, or stopped partway through it at the cable's work: the transfers up to where
     *  they all are, and the rest of each frame. */
    endFrame() {
      const all = ports.every(port => port.dp_link_ready()) ? 1 : 0;
      for (const port of ports) port.dp_link_all_ready(all);
      if (all) linked++;
      for (;;) {
        const waiting = ids.filter(id => ports[id].dp_link_waits()), first = earliest(waiting.length ? waiting : ids);
        const next = ports[0].dp_link_next();
        if (next >= 0 && next <= at(first)) carry(next);
        else if (waiting.length) games[first].goOn();
        else return;
      }
    },
  };
}
