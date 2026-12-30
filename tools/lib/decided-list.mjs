// What a game's unreachable.json says of the branch ways the code itself decides, beside what untouched --decided works
// out again from the copy (#2189): a way in the tools' words has to be there word for word, as nobody can check it by
// reading, and one in any other words is a person's to read before it goes in (docs/STANDARD.md#done).

// how each console's reading starts the reason it gives, the branch's address after it (untouched.mjs decidedWhy and
// ps2/decided.mjs decidedMipsWhy), which no other reason in the list starts with
const IN_THE_TOOLS_WORDS = [/^The branch at [0-9A-F]{8} goes by (the flags the instruction at|flags set)/, /^The branch at [0-9A-F]{8} compares what, on every way into it the code allows,/];

/**
 * A list's ways, each [address, way, why], beside what the tools `found`, each the same: { checked, wrong, others }.
 * `checked` are those the tools find the same, word for word, `wrong` those in the tools' words that they don't, and
 * `others` those in any other words, as `--never-written` and a person write them.
 */
export function checkWays(listed, found) {
  const same = new Set(found.map(way => way.join('\n'))), checked = [], wrong = [], others = [];
  for (const way of listed) {
    if (same.has(way.join('\n'))) checked.push(way);
    else if (IN_THE_TOOLS_WORDS.some(words => words.test(way[2]))) wrong.push(way);
    else others.push(way);
  }
  return { checked, wrong, others };
}

/** Of what the tools `found`, each [address, way, why], the ones at `addresses`, as 8 digits of hexadecimal, or all of
 *  them when there are none. Throws when the tools found nothing at one. */
export function namedWays(found, addresses) {
  if (!addresses.length) return found;
  const missing = addresses.filter(address => !found.some(([at]) => at === address));
  if (missing.length) throw new Error(`The code itself doesn't decide the branch at ${missing.join(' or ')}, so nothing was written: npm run dp -- untouched <version> --decided lists those it does.`);
  return found.filter(([at]) => addresses.includes(at));
}
