// The link cable between two to four consoles on one page, each a game in C of its own (game.js), for a game that
// drives the serial port itself (link.c). The page steps every console a frame, then calls `endFrame()`, which carries
// the frame's transfers: in each, every console's halfword reaches every console, and the game's own interrupt function
// takes it.
//
// A frame has 15 transfers: Nintendo's MultiSio library starts timer 3 over as each frame begins, and paces a transfer
// at every sixteenth of a frame after it, the last of which falls to the next frame's start. A packet of its library's
// is a mark and 12 halfwords, so one sent in a frame is whole by its end. The last console's reaches the consoles before
// it later, as the consoles linked in mGBA show for 2, 3 and 4 of them: so late that its packet's end falls in the next
// frame. Here that's two transfers.

const TRANSFERS = 15, LAST_LATE = 2, NOBODY = 0xFFFF;

/** The cable between `games`, each what loadGame gave, the parent first. */
export function createCable(games) {
  const ports = games.map(({ game }) => game), last = ports.length - 1;
  ports.forEach((port, id) => port.dp_link_join(ports.length, id));
  const late = new Array(LAST_LATE).fill(NOBODY);   // what the last console sent, on its way to those before it
  return {
    /** Every console has run its frame: the frame's transfers. */
    endFrame() {
      const all = ports.every(port => port.dp_link_ready()) ? 1 : 0;
      for (const port of ports) port.dp_link_all_ready(all);
      for (let n = 0; n < TRANSFERS && ports[0].dp_link_starts(); n++) {
        const sent = [0, 1, 2, 3].map(id => ports[id]?.dp_link_sends() ?? NOBODY);
        late.push(sent[last]);
        const before = sent.slice();
        before[last] = late.shift();
        ports.forEach((port, id) => port.dp_link_received(...(id === last ? sent : before)));
      }
    },
  };
}
