// The Game Boy Advance's link cable (kit/gba/c/link.c, link.js), between two to four consoles in Node, each the program
// in link.c, which drives the serial port itself: every console has to hold every other's packets whole, each frame's in
// its order, those of the last console a frame later in the consoles before it, and a console with no cable none.

import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createCable } from '../../../kit/gba/c/link.js';
import { buildWasm, cKit } from '../../lib/c.mjs';
import { madeUpGame } from '../made-up-game.mjs';
import { openPage } from './gba.mjs';

const FRAMES = 60, WORDS = 13;

export async function linkChecks({ work, check }) {
  console.log('\nThe Game Boy Advance\'s link cable in C');
  const kit = cKit('gba'), wasm = await buildWasm([fileURLToPath(new URL('./link.c', import.meta.url)), ...kit.sources], join(work, 'link-gba.wasm'), kit);
  const { rom } = madeUpGame({ size: 1 << 20 });
  const open = () => {
    const { game } = openPage(wasm, rom);
    game.dp_start();
    return { game };
  };
  const keysOf = (id, frame) => (frame * (id + 3)) % 1024;
  const packet = (id, frame) => [0xFEFE, frame, ...Array.from({ length: WORDS - 2 }, (_, i) => (keysOf(id, frame) * 31 + frame * 7 + i + 2) & 0xFFFF)];

  for (const count of [2, 3, 4]) {
    const games = Array.from({ length: count }, open), cable = createCable(games);
    const wrong = [];
    for (let frame = 1; frame <= FRAMES; frame++) {
      games.forEach(({ game }, id) => game.dp_step(keysOf(id, frame)));
      cable.endFrame();
      for (const [reader, { game }] of games.entries()) {
        for (let from = 0; from < 4; from++) {
          const late = from === count - 1 && reader !== from ? 1 : 0, sent = frame - late;
          const expected = from >= count || sent < 1 ? new Array(WORDS).fill(0) : packet(from, sent);
          if (expected.some((word, i) => game.link_got(from, i) !== word)) wrong.push(`${reader} from ${from} at frame ${frame}`);
        }
      }
    }
    check(!wrong.length, `${count} consoles: each holds every packet the others sent, over ${FRAMES} frames${wrong.length ? `, but not ${wrong[0]}, one of ${wrong.length}` : ''}`);
    check(games.every(({ game }, id) => game.link_control() === ((game.link_kept() & ~0x7C) | (id ? 4 : 0) | 8 | id << 4)), `${count} consoles: the port tells each its number, and that every console is there`);
    // one of them puts the port to another use: nothing more is sent, and the port says so
    const before = games.map(({ game }) => game.link_transfers());
    games.at(-1).game.link_away(1);
    for (let frame = 1; frame <= 3; frame++) {
      games.forEach(({ game }) => game.dp_step(0));
      cable.endFrame();
    }
    check(games.every(({ game }, id) => game.link_transfers() === before[id]) && !(games[0].game.link_control() & 8), `${count} consoles: one leaves, and no transfer starts without it`);
  }

  const { game } = open();
  for (let frame = 1; frame <= 3; frame++) game.dp_step(0);
  check(game.link_transfers() === 0 && game.link_control() === ((game.link_kept() & ~0x7C) | 0xC), 'a console with no cable: no transfer, and the port says all are ready and another console is the parent');
  game.link_away(1);
  check(game.link_control() === game.link_kept(), 'a console with no cable: the port in another use reads as the game left it');
}
