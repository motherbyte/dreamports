// The Game Boy Advance's link cable (kit/gba/c/link.c, link.js), between two to four consoles in Node, each the program
// in link.c, which drives the serial port itself: every console has to take every other's packets whole, each the frame
// after it was sent, and those of the last console a frame later in the consoles before it. One that looks early, after a
// frame it sent late in, has to miss its own packet, as the console does, and a console with no cable takes none.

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
    let keys = 0;
    const goOn = () => game.dp_step(keys);
    return { game, goOn, step(held) { keys = held; goOn(); } };
  };
  const keysOf = (id, frame) => (frame * (id + 3)) % 1024;
  const packet = (id, frame) => [0xFEFE, frame, ...Array.from({ length: WORDS - 2 }, (_, i) => (keysOf(id, frame) * 31 + frame * 7 + i + 2) & 0xFFFF)];

  for (const count of [2, 3, 4]) {
    const games = Array.from({ length: count }, open), cable = createCable(games);
    const wrong = [];
    for (let frame = 1; frame <= FRAMES; frame++) {
      games.forEach(({ step }, id) => step(keysOf(id, frame)));
      cable.endFrame();
      for (const [reader, { game }] of games.entries()) {
        for (let from = 0; from < 4; from++) {
          const late = from === count - 1 && reader !== from ? 2 : 1, sent = frame - late;
          const expected = from >= count || sent < 1 ? new Array(WORDS).fill(0) : packet(from, sent);
          if (expected.some((word, i) => game.link_got(from, i) !== word)) wrong.push(`${reader} from ${from} at frame ${frame}`);
        }
      }
    }
    check(!wrong.length, `${count} consoles: each holds every packet the others sent, over ${FRAMES} frames${wrong.length ? `, but not ${wrong[0]}, one of ${wrong.length}` : ''}`);
    check(games.every(({ game }, id) => game.link_control() === ((game.link_kept() & ~0x7C) | (id ? 4 : 0) | 8 | id << 4)), `${count} consoles: the port tells each its number, and that every console is there`);
    // the last one's work is long for a frame, then short again: it looks before its own packet is whole, and only then
    const lastOne = games.at(-1).game, seen = [];
    for (const work of [0, 60000, 0, 0]) {
      lastOne.link_work(work);
      games.forEach(({ step }) => step(0));
      cable.endFrame();
      seen.push(lastOne.link_seen());
    }
    const everyone = (1 << count) - 1, notItself = everyone & ~(1 << count - 1);
    check(`${seen}` === `${[everyone, everyone, notItself, everyone]}`, `${count} consoles: the last one looks early after a late frame, and misses its own packet then${`${seen}` === `${[everyone, everyone, notItself, everyone]}` ? '' : `, not ${seen}`}`);
    // one of them puts the port to another use: nothing more is sent, and the port says so
    const before = games.map(({ game }) => game.link_transfers());
    games.at(-1).game.link_away(1);
    for (let frame = 1; frame <= 3; frame++) {
      games.forEach(({ step }) => step(0));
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
