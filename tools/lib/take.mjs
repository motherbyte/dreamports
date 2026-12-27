// Which of a game's tasks someone takes next, as `npm run dp -- find <game> --take` says it and /dreamport does it
// (tools/commands/dreamport.md). The rules live here, in code that can be tested, so nobody reads them again on every
// request or follows them a little differently each time.

import { LANGUAGES } from '../../src/lib/languages.mjs';
import { nameKey, pieceName, pieceOf } from '../../src/lib/pieces.mjs';

// a piece's name as it's looked for: its words, without the small ones nobody means
const wordsOf = text => nameKey(text).replace(/[^a-z0-9]+/g, ' ').split(' ').filter(word => word && !['the', 'a', 'an', 'task'].includes(word));

/**
 * The open piece someone means by `named`: its number, as in "#742" or "742", or words of its name, as in
 * "the options", in `language` first and then in any. null when none goes by it.
 */
export function pieceNamed(pieces, named, language) {
  const open = pieces.filter(piece => piece.state === 'open');
  const number = /^#?(\d+)$/.exec(String(named).trim())?.[1];
  if (number) return open.find(piece => piece.number === Number(number)) ?? null;
  const wanted = wordsOf(named);
  if (!wanted.length) return null;
  const said = wanted.join(' ');
  // its whole name first, then every word of it, each in the language asked for before any other
  const whole = piece => wordsOf(pieceOf(piece).name).join(' ') === said || wordsOf(pieceName(piece)).join(' ') === said;
  const every = piece => wanted.every(word => wordsOf(pieceName(piece)).includes(word));
  const inLanguage = piece => pieceOf(piece).language === language;
  for (const fits of [whole, every]) {
    const found = open.filter(fits);
    if (found.length) return found.find(inLanguage) ?? found[0];
  }
  return null;
}

/**
 * What someone signed in as `login` takes next of a game's `pieces`, open and closed, with `free`, `waiting` and
 * `reviewing` as src/lib/pieces.mjs has them, in `language`, which they `languageNamed` or which is the default, and
 * with the piece they `named`, if any. `has(language)` says whether the game has a version in it, and
 * `missing(language)` how many of its parts have no task there yet, which `tasks` would open. `busy` has the numbers
 * of the tasks other sessions on this computer are making now (lib/taking.mjs): those are neither theirs to carry on
 * with nor free, whatever their claims say, as a second session is the same person to GitHub (#1863). `said` has
 * those of them whoever asks has a sentence of their own for, such as the folder a task is made in (#2440).
 * `divided` has, by its number, each part whose functions are in tasks of their own and not all proven yet
 * (lib/part-functions.mjs), with those tasks that are open: the part itself is never handed out, whoever has it, and
 * asking for it gives the next of those (#2784).
 *
 * Returns { do, piece?, language?, notes }: 'carry-on' with a piece that's theirs already, 'take' a free one,
 * 'start-version' when the game has none in `language`, 'open-tasks' when its parts there have no tasks yet, or
 * 'stop' when nothing can be taken. `notes` are sentences on anything that didn't go as asked.
 */
export function whatToTake({ pieces, free: freeOf, waiting, reviewing, login, language, languageNamed = false, named = null, has, missing, busy = new Set(), said = new Set(), divided = new Map() }) {
  const open = pieces.filter(piece => piece.state === 'open');
  const free = freeOf.filter(piece => !busy.has(piece.number) && !divided.has(piece.number));
  const called = piece => `#${piece.number} ${pieceName(piece)}`;
  // theirs, unless a pull request that isn't a draft has it in review, as that one is finished. One with a draft is
  // still being made, and by whom on this computer is `busy`'s to say (#2440)
  const theirs = piece => Boolean(login) && (piece.assignees ?? []).some(person => person.login?.toLowerCase() === login.toLowerCase()) && !reviewing.has(piece.number) && !busy.has(piece.number);
  const notes = [];
  const made = open.filter(piece => busy.has(piece.number) && !said.has(piece.number));
  if (made.length) notes.push(`${made.map(called).join(', ')} ${made.length === 1 ? 'is' : 'are'} being made by another session on this computer, so ${made.length === 1 ? 'it isn\'t' : 'they aren\'t'} what comes next.`);

  // the piece they named comes first: theirs to carry on with, free to take, or waiting on something free
  if (named) {
    const piece = pieceNamed(open, named, language);
    if (!piece) notes.push(`No open task goes by "${named}".`);
    else if (busy.has(piece.number)) {
      // said above, and they take what comes next
    } else if (divided.has(piece.number)) {
      const its = divided.get(piece.number), own = its.find(theirs), next = own ?? free.find(other => its.includes(other));
      if (next) return { do: own ? 'carry-on' : 'take', piece: next, notes: [`${called(piece)} comes in smaller tasks, and this is ${own ? 'your' : 'the next free'} one of them.`] };
      notes.push(`${called(piece)} comes in smaller tasks, and none of those open is free.`);
      // the next of its tasks may not be open yet, and tasks opens them in the order the parts come
      if (missing(pieceOf(piece).language) > 0) return { do: 'open-tasks', language: pieceOf(piece).language, notes };
    } else if (theirs(piece)) return { do: 'carry-on', piece, notes };
    else if (free.includes(piece)) return { do: 'take', piece, notes };
    else {
      const held = waiting.find(wait => wait.piece === piece);
      const need = held?.on.map(on => free.find(other => other.number === on.number)).find(Boolean);
      if (need) return { do: 'take', piece: need, notes: [`${called(piece)} waits on it.`] };
      notes.push(held ? `${called(piece)} waits on ${held.on.map(on => (on.number ? `#${on.number} ${on.name}` : on.name)).join(' and ')}, and none of that is free.`
        : reviewing.has(piece.number) ? `${called(piece)} is in review in #${reviewing.get(piece.number)}.`
          : `${called(piece)} is @${(piece.assignees ?? []).map(person => person.login).join(', @') || 'someone'}'s.`);
    }
  }

  // one they have already, when it's in the language they work in and waits on nothing. Another of theirs, in the
  // other language or waiting, isn't handed back in its place: it's said, and they take a free one (#1788)
  const held = new Set(waiting.map(wait => wait.piece));
  const own = open.filter(piece => theirs(piece) && !divided.has(piece.number)), ready = own.filter(piece => !held.has(piece));
  const mine = ready.find(piece => pieceOf(piece).language === language);
  if (mine) return { do: 'carry-on', piece: mine, notes };
  const others = own.filter(piece => piece !== mine);
  if (others.length) notes.push(`${others.map(called).join(', ')} ${others.length === 1 ? 'is' : 'are'} yours already, in another language or waiting on something, so ${others.length === 1 ? 'it isn\'t' : 'they aren\'t'} what comes next.`);

  // the first free one, as free comes in the order a player meets the game
  const freeIn = wanted => free.filter(piece => pieceOf(piece).language === wanted);
  if (freeIn(language).length) return { do: 'take', piece: freeIn(language)[0], notes };
  if (!has(language)) return { do: 'start-version', language, notes };
  if (missing(language) > 0) return { do: 'open-tasks', language, notes };
  // nothing in the default language, so the first in JavaScript, unless they asked for the language by name
  if (language !== 'js' && !languageNamed && freeIn('js').length) {
    return { do: 'take', piece: freeIn('js')[0], notes: [...notes, `Nothing is free in ${LANGUAGES[language].name}, so this one is in JavaScript.`] };
  }
  // nothing else to take, so one of theirs in the other language, unless they asked for the language by name
  const other = ready.find(piece => pieceOf(piece).language !== language);
  if (other && !languageNamed) return { do: 'carry-on', piece: other, notes: made.length ? notes.slice(0, 1) : [] };
  return { do: 'stop', notes };
}
