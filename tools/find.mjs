// npm run dp -- find [<game>] [--take [c|javascript]] [--piece <words or #number>] [--all] [--repo <owner/name>] [--team <owner/name>]: where a game stands, so nobody does the
// same work twice: its lead, its game's issue, its two numbers and its versions' in other languages, its Make page, its team build and team preview,
// and its pieces, the issues under its game's issue, with who has claimed which, the ones free to start and what the
// others wait on (docs/TEAMS.md), and how many notes people have left on it (docs/NOTES.md). <game> is a game's folder or a few words of its name.
// With no game it lists every Dreamport and every game
// claimed with a New Dreamport issue. The numbers come from games/ in this folder, and the claims and pieces from the
// repository's issues, through the GitHub CLI. --repo reads the claims of another copy of the repository, such as a
// fork that tries the claims workflow, and --team names the fork with the lead's team build when it isn't the
// lead's own, such as one of an organisation's. It lists the first few free and waiting pieces of each kind, with how
// many more there are, and --all lists every one. --take says only which task whoever is signed in takes next, by
// /dreamport's rules (lib/take.mjs): the piece --piece names when it can be taken, one that's theirs already, or the
// first free one, in C unless the language is named, with what to run when nothing is free. It leaves a note of the
// task for this folder's session (lib/taking.mjs), so another session on this computer, the same person to GitHub,
// is handed the next one, and one started in the same folder is told the folder is in use. A task whose branch is
// checked out in another folder of this computer is never handed out, note or no note (lib/branches.mjs): it says
// the folder, the branch and its pull request, a draft too, and hands out the next one.
//
// A version that keeps its proofs is made a function at a time (lib/proofs.mjs), and there find goes by each
// function's proof, not by a part's recording: its tasks are groups of functions, one whose functions are all proven
// in this folder isn't offered, as it's done and waits only to be closed, what's missing is a group with a function
// not proven and no task, and it says how many functions have each proof.
// In a big game a part's functions are in tasks of their own (lib/part-functions.mjs), which are handed out in its
// place, and naming the part with --piece gives the next of them.

import { UPSTREAM, pagesOf, signedInAs } from './lib/github.mjs';
import { whatToTake } from './lib/take.mjs';
import { handOut, sessions } from './lib/taking.mjs';
import { agoText, copyName } from './lib/copy.mjs';
import { AT_WORK, copyMaking } from '../src/lib/claims-state.mjs';
import { branchOf, elsewhereText } from './lib/branches.mjs';
import { missingParts } from './tasks.mjs';
import { readClaims, leadOf, teamBuildOf, gatheredIn } from './lib/claims.mjs';
import { readOriginal, readPartsFile } from './lib/proof-files.mjs';
import { dreamports } from './readme.mjs';
import { notesOfGame } from './notes.mjs';
import { gameplayText, pageOf, percentText } from '../src/lib/entries.mjs';
import { nameKey, pieceName, pieceOf, planOf, whatCanStart } from '../src/lib/pieces.mjs';
import { LANGUAGES, OTHER_LANGUAGES, mainLanguage, playOrder, versionOf } from '../src/lib/languages.mjs';
import { existsSync } from 'node:fs';
import { join } from 'node:path';
import { REPO } from './lib/paths.mjs';
import { asksForProofs, countsOf, groupNamed, KINDS, stateOf } from './lib/proofs.mjs';
import { atHand, leftOf, tasksOf, waitsFor, waitsOnTasks } from './lib/part-functions.mjs';
import { heldNoted, heldNow } from './lib/held.mjs';
import { readProof } from './readme.mjs';
import { functionTasks } from './tasks.mjs';
import { readCodeMap } from './lib/proof-files.mjs';

const USAGE = 'Usage: npm run dp -- find [<game>] [--take [c|javascript]] [--piece <words or #number>] [--all] [--repo <owner/name>] [--team <owner/name>]';
// how many free or waiting pieces of a kind are listed before the rest are only counted
const SHOWN = 3;

export async function run(args) {
  const { rest: words0, repo = UPSTREAM, team, all = false, take, piece } = options(args);
  // a version in another language is found as its game, as in sonic-battle/c
  const rest = words0.map(word => (word.includes('/') ? (() => { try { return versionOf(word).game; } catch { return word; } })() : word));
  const here = new Map(dreamports().map(d => [d.game, d]));
  const key = text => (text ?? '').toLowerCase().replace(/\bdreamport\b/g, '').replace(/[^a-z0-9]+/g, ' ').trim();
  const words = key(rest.join(' '));
  if (take && !words) throw new Error(`--take needs the game.\n${USAGE}`);
  const folder = rest.join('-').toLowerCase();
  const localMatch = Boolean(words && here.has(folder));
  let claims = readClaims(repo);
  const claimsError = error => console.log(`The claims and tasks need ${repo}'s issues, which couldn't be read: ${error.message}\n`);
  let found;
  if (localMatch) {
    found = [folder];
    await claims.prefetchGame(folder, here.get(folder).entry);
    if (!take) {
      // prefetch only this game's issue when showing local info so offline/unauth runs still fall back cleanly
      try {
        claims.gameIssueOf(folder, here.get(folder).entry);
      } catch (error) {
        claimsError(error);
        claims = null;
      }
    }
  } else {
    let claimed = [];
    try {
      claimed = [...claims.leads.keys()];
    } catch (error) {
      claimsError(error);
      claims = null;
    }
    if (take && !claims) return 1;
    if (!words) return list(here, claims);
    found = claimed.includes(folder) ? [folder] : [...new Set([
      ...[...here.values()].filter(d => key(d.entry.title).includes(words) || key(d.game).includes(words)).map(d => d.game),
      ...claimed.filter(g => key(claims.nameOf(g)).includes(words) || key(g).includes(words)),
    ])];
  }
  if (found.length === 1 && take) {
    try {
      return taken(found[0], here.get(found[0]), claims, team, { ...take, named: piece ?? null });
    } catch (error) {
      claimsError(error);
      return 1;
    }
  }
  if (found.length === 1) show(found[0], here.get(found[0]), claims, team, all);
  else if (found.length) console.log(`More than one Dreamport goes by "${rest.join(' ')}": ${found.join(', ')}. npm run dp -- find <folder> shows one.`);
  else if (take) console.log(`Nobody makes a Dreamport of "${rest.join(' ')}" yet, so there's no task to take: it starts as a whole new game.`);
  else {
    console.log(`Nobody makes a Dreamport of "${rest.join(' ')}" yet${claims ? '' : ' in this folder'}. /dreamport starts it for you, as its lead, and so does the New Dreamport form: https://github.com/${repo}/issues/new?template=new-dreamport.yml`);
  }
  return 0;
}

function options(args) {
  const found = { rest: [] };
  for (let i = 0; i < args.length; i++) {
    const arg = args[i];
    if (arg === '--repo' || arg === '--team') {
      if (!/^[\w.-]+\/[\w.-]+$/.test(args[i + 1] ?? '')) throw new Error(`${arg} needs a repository, as owner/name.\n${USAGE}`);
      found[arg.slice(2)] = args[++i];
    } else if (arg === '--all') found.all = true;
    else if (arg === '--take') {
      // the language, when they named one: C is the default, and then a piece in JavaScript will do when C has none
      const named = { c: 'c', javascript: 'js', js: 'js' }[(args[i + 1] ?? '').toLowerCase()];
      if (named) i++;
      found.take = { language: named ?? 'c', languageNamed: Boolean(named) };
    } else if (arg === '--piece') {
      if (!args[i + 1] || args[i + 1].startsWith('--')) throw new Error(`--piece needs a few words of the piece's name, or its number.\n${USAGE}`);
      found.piece = args[++i];
    } else if (arg.startsWith('--')) throw new Error(`find has no ${arg}.\n${USAGE}`);
    else found.rest.push(arg);
  }
  return found;
}

// the console a game here is on, or null
function consoleOf(game) {
  try {
    return readOriginal(game).console;
  } catch {
    return null;
  }
}

// the language of a game's main version (src/lib/languages.mjs): the one here, or for a game not in this folder, JavaScript
// when it has a piece in it, or else the language its pieces are in, as a game that started in C has them in C alone,
// which is also what a game with no pieces yet counts as
function mainOf(local, pieces) {
  if (local) return local.language ?? 'js';
  return mainLanguage([...new Set(pieces.map(t => pieceOf(t).language))]);
}

// a game's open pieces nobody has claimed: those that can start now, some on top of a pull request in review, and those
// waiting on something (src/lib/pieces.mjs)
const startable = (game, claims, entry, gathered, local) => {
  const pieces = claims.piecesOf(game, entry);
  return whatCanStart(pieces, readPartsFile(game), gathered, { main: mainOf(local, pieces), reviewing: claims.reviewing() });
};
const freeText = (game, claims, entry, local) => {
  const count = claims && startable(game, claims, entry, new Set(), local).free.length;
  return claims ? `${count} free piece${count === 1 ? '' : 's'}` : null;
};

// every Dreamport here and every game claimed, one line each
function list(here, claims) {
  const rows = [...here.values()].map(local => [
    local.game, local.entry.title, leadOf(local.game, claims, local.entry), [
      local.proof?.ported && `code ported${inName(local.language)} ${percentText(local.proof.ported.percent)}`,
      local.proof?.gameplay && `gameplay proven${inName(local.language)} ${percentText(local.proof.gameplay.percent)}`,
      ...local.versions.map(v => v.proof?.ported && `in ${LANGUAGES[v.language].name} ${percentText(v.proof.ported.percent)}`),
      freeText(local.game, claims, local.entry, local),
    ].filter(Boolean).join(', '),
  ]);
  for (const [game, issue] of claims?.leads ?? []) {
    if (!here.has(game)) rows.push([game, `${claims.nameOf(game)} Dreamport`, leadOf(game, claims), `claimed in #${issue.number}, ${freeText(game, claims)}`]);
  }
  if (!rows.length) console.log('No Dreamports yet.');
  const width = column => Math.max(...rows.map(r => (r[column] ?? '').length));
  for (const [game, title, lead, more] of rows) {
    console.log(`${game.padEnd(width(0))}  ${title.padEnd(width(1))}  ${(lead ? `@${lead}` : 'no lead').padEnd(width(2) + 1)}  ${more}`);
  }
  console.log('\nnpm run dp -- find <game> shows one in full: its claims, its free tasks and its team build.');
  console.log('npm run dp -- kit lists each console\'s kit, what the games on it share, and the kit tasks free to take.');
  return 0;
}

/**
 * How a version made a function at a time stands, or null for one made a part at a time: its `groups`, its
 * functions' `states` by key, and `groupOf(piece)`, the group a task is for, by its title. Its groups are its game's
 * parts where the game keeps what each runs (lib/part-functions.mjs), and `played` names those it has proven. In a big
 * game a part's functions are in tasks of their own: `divided(pieces)` gives, by number, each open task of a part that
 * waits on them, with those of them that are open, and `inOrder(pieces)` the pieces as its groups come, so a part's
 * functions come before the next part's recording. `can(piece)` says whether a task can be finished with what's proven
 * now, where the game keeps what calls what (#2807), and `needs(piece)` what one that can't waits for, in a few words.
 * `tasks` are the game's pieces, whose open ones keep the functions they list (lib/held.mjs), or none where nobody asked.
 */
function functionsOf(version, tasks) {
  if (!asksForProofs(version)) return null;
  const codeMap = readCodeMap(version);
  if (!codeMap) return null;
  const groups = tasksOf(version, codeMap, { held: tasks ? heldNow(version, tasks) : heldNoted(version) }), states = new Map(stateOf(version, { codeMap }).map(state => [state.key, state]));
  const played = new Set((readProof(version)?.gameplay?.parts ?? []).filter(part => part.proven).map(part => part.name));
  const groupOf = piece => groupNamed(groups, pieceOf(piece).name), big = groups.some(group => group.divided);
  const divided = pieces => {
    const open = big ? pieces.filter(piece => piece.state === 'open').map(piece => ({ piece, group: groupOf(piece) })) : [];
    return new Map(open.filter(({ group }) => waitsOnTasks(group, states)).map(({ piece, group: part }) => [piece.number, open.filter(({ group }) => group?.of === part.name).map(each => each.piece)]));
  };
  const inOrder = pieces => {
    const at = big ? new Map(pieces.map(piece => [piece, groups.indexOf(groupOf(piece))])) : null;
    const place = piece => (at.get(piece) < 0 ? Infinity : at.get(piece));
    return big ? [...pieces].sort((a, b) => (place(a) === place(b) ? 0 : place(a) - place(b))) : pieces;
  };
  const at = atHand(groups, states), can = piece => at(groupOf(piece));
  const needs = piece => {
    const waits = waitsFor(groupOf(piece), states), some = (n, word) => `${n} ${word}${n === 1 ? '' : 's'}`;
    return [waits.calls.length && `${some(waits.calls.length, 'function')} it calls to be proven`, waits.whys.size && `${some(waits.whys.size, 'function')} no proof reaches yet`].filter(Boolean).join(' and ');
  };
  return { groups, states, played, groupOf, divided, inOrder, can, needs };
}

// the open tasks that can't be finished with what's proven now, as `waiting` lists what waits, and those of `free` that
// can: `madeOf(language)` is how the version in it stands, as functionsOf gives it, or null
function notYet(pieces, divided, madeOf) {
  const held = pieces.filter(piece => piece.state === 'open' && !divided.has(piece.number)).map(piece => ({ piece, made: madeOf(pieceOf(piece).language) })).filter(({ piece, made }) => made && !made.can(piece));
  return held.map(({ piece, made }) => ({ piece, on: [{ name: made.needs(piece) }] }));
}

// a task of functions whose functions all have their proof here: done, and waiting only to be closed
const provenHere = (piece, made) => {
  const group = made?.groupOf(piece);
  return Boolean(group) && !leftOf(group, made.states, made.played);
};

// " in C" after a number of a version in another language than JavaScript, and nothing after JavaScript's
const inName = language => (!language || language === 'js' ? '' : ` in ${LANGUAGES[language].name}`);

// which task whoever is signed in takes next, in a few lines, with what /dreamport needs for its next steps
function taken(game, local, claims, team, { language, languageNamed, named }) {
  const { entry, versions = [] } = local ?? {};
  const home = claims.gameIssueOf(game, entry);
  if (!home) {
    console.log(`Nobody has claimed ${game} with a New Dreamport issue yet, so it has no tasks to take: it starts as a whole new game.`);
    return 0;
  }
  const login = signedInAs(), lead = leadOf(game, claims, entry);
  const pieces = claims.piecesOf(game, entry), main = mainOf(local, pieces);
  const build = lead && teamBuildOf(lead, game, team, { claims });
  const all = startable(game, claims, entry, build ? gatheredIn(build) : new Set(), local);
  const { buildsOn } = all;
  const reviewing = claims.reviewing();
  // a version as the tools name it: the game for its JavaScript, and its folder for another language, such as sonic-battle/c
  const version = wanted => (wanted === 'js' ? game : `${game}/${LANGUAGES[wanted].folder}`);
  const has = wanted => wanted === main || versions.some(v => v.language === wanted);
  // a version made a function at a time goes by its functions' proofs (lib/proofs.mjs)
  const made = new Map();
  const madeOf = wanted => {
    if (!made.has(wanted)) made.set(wanted, has(wanted) ? functionsOf(version(wanted), pieces) : null);
    return made.get(wanted);
  };
  // in each language, in its own order, as the languages come in theirs
  const languages = [...new Set(pieces.map(piece => pieceOf(piece).language))], inLanguage = (list, wanted) => list.filter(piece => pieceOf(piece).language === wanted);
  const divided = new Map(languages.flatMap(wanted => [...madeOf(wanted)?.divided(inLanguage(pieces, wanted)) ?? []]));
  const later = notYet(pieces, divided, madeOf), waiting = [...all.waiting, ...later];
  const free = [...new Set(all.free.map(piece => pieceOf(piece).language))].flatMap(wanted => {
    const theirs = inLanguage(all.free, wanted).filter(piece => !provenHere(piece, madeOf(wanted)) && !later.some(wait => wait.piece === piece));
    return madeOf(wanted)?.inOrder(theirs) ?? theirs;
  });
  const missing = wanted => {
    if (madeOf(wanted)) {
      const { wanted: groups, waiting: more } = functionTasks(madeOf(wanted).groups, madeOf(wanted).states, pieces, wanted, undefined, madeOf(wanted).played, reviewing);
      // none, while tasks would open none, or it would be said to run it again and again (#2758)
      return groups.length ? groups.length + more : 0;
    }
    const proven = new Set((versions.find(v => v.language === wanted)?.proof?.gameplay?.parts ?? []).filter(part => part.proven).map(part => nameKey(part.name)));
    return has(wanted) ? missingParts(planOf(readPartsFile(game)), pieces, wanted, proven, main).length : 0;
  };
  const name = t => `#${t.number} ${pieceName(t)}`;
  // what other sessions on this computer are making, which a claim can't tell from this one's (lib/taking.mjs)
  const nearby = sessions({ over: (repository, number) => repository === claims.repository && (reviewing.has(number) || pieces.some(t => t.number === number && t.state !== 'open')) });
  const inUse = () => {
    const number = nearby.here();
    if (number === null) return false;
    const piece = pieces.find(t => t.number === number);
    console.log(`Nothing can be taken in this folder now: another session on this computer is making ${piece ? name(piece) : `#${number}`} here, and two can't share a folder's files. Run \`npm run dp -- start ${game}\` to open an isolated worktree for this session automatically, or start in a folder of your own.`);
    return true;
  };
  if (inUse()) return 0;
  const busy = nearby.busy(claims.repository);
  // theirs that another copy of the project makes, such as on another computer, which a claim says (lib/copy.mjs, #3074):
  // one that was at work lately isn't what comes next, and one gone quiet comes after this copy's own
  const copy = copyName(), copies = new Map(), away = new Map();
  for (const piece of pieces.filter(t => copy && t.state === 'open' && !reviewing.has(t.number) && (t.assignees ?? []).some(a => a.login?.toLowerCase() === login.toLowerCase()))) {
    const making = copyMaking((piece.twins ?? [piece.number]).flatMap(number => claims.commentsOf(number === piece.number ? piece : { number, id: number })), login);
    if (making?.copy !== copy) copies.set(piece.number, making);
    if (making && making.copy !== copy && Date.now() - making.at < AT_WORK) away.set(piece.number, making);
  }
  for (const number of away.keys()) busy.add(number);
  const ownFirst = [...pieces].sort((a, b) => Boolean(copies.get(a.number)) - Boolean(copies.get(b.number)));
  // the tasks made in another folder of this computer, by where git has their branches (lib/branches.mjs): a note
  // can be lost, or stop counting while its session still works, and this holds without one (#2440)
  const elsewhere = new Map();
  const ask = () => whatToTake({ pieces: ownFirst, free, waiting, reviewing, login, language, languageNamed, named, has, missing, busy, said: new Set([...elsewhere.keys(), ...away.keys()]), divided });
  const handed = handOut({ ask, nearby, repository: claims.repository, busy, branchOf, elsewhere });
  if (handed.inUse !== null) return inUse() ? 0 : 1;
  const { found, at } = handed;
  for (const [number, where] of elsewhere) {
    const piece = pieces.find(t => t.number === number), pull = reviewing.get(number) ?? claims.drafts().get(number);
    console.log(`${piece ? name(piece) : `#${number}`} is being made in another folder of this computer, so it isn't what comes next: ${where.elsewhere.map(elsewhereText).join(', and ')}${pull ? `, with ${claims.drafts().has(number) ? 'draft ' : ''}pull request #${pull}` : ''}. That folder is its session's: nothing in it is to be changed or committed from here, and its branch isn't to be switched to.`);
  }
  const claimLine = number => `npm run dp -- claim ${number}${claims.repository === UPSTREAM ? '' : ` --repo ${claims.repository}`}`;
  for (const [number, making] of away) {
    console.log(`${name(pieces.find(t => t.number === number))} is yours, and is being made in another copy of the project, such as on another computer, which was at work on it ${agoText(making.at)}, so it isn't what comes next. Only if they say that one has stopped for good, ${claimLine(number)} --here takes it over.`);
  }
  const called = LANGUAGES[found.piece ? pieceOf(found.piece).language : found.language ?? language].name;
  for (const note of found.notes) console.log(note);
  if (found.do === 'carry-on') {
    console.log(`Carry on with ${name(found.piece)}, which is yours already.`);
    console.log(`  Its version: ${version(pieceOf(found.piece).language)}, in ${called}`);
    const draft = claims.drafts().get(found.piece.number);
    if (draft) console.log(`  It has draft pull request #${draft}.`);
    if (copies.has(found.piece.number)) {
      const making = copies.get(found.piece.number);
      if (making) console.log(`  Another copy of the project was making it, such as on another computer, and was last at work on it ${agoText(making.at)}: what it didn't push is only there.`);
      console.log(`  To carry on with it in this copy: ${claimLine(found.piece.number)}`);
    }
  } else if (found.do === 'take') {
    console.log(`Take ${name(found.piece)}.`);
    console.log(`  Its version: ${version(pieceOf(found.piece).language)}, in ${called}`);
    // claim sends /claim and waits for the bot's answer to it, however long the bot takes (#1869)
    console.log(`  To claim it: ${claimLine(found.piece.number)}`);
    for (const below of buildsOn(found.piece)) console.log(`  Its branch starts on top of #${below.pull}, which has #${below.number} ${below.name} in review.`);
  } else if (found.do === 'start-version') {
    console.log(`It has no version in ${called} yet. npm run dp -- new ${version(found.language)} starts it, and npm run dp -- tasks ${version(found.language)} --yes opens its tasks: run both, then ask again.`);
  } else if (found.do === 'open-tasks') {
    const need = missing(found.language);
    if (madeOf(found.language)) {
      console.log(`Nothing is free in ${called}, and ${need} group${need === 1 ? '' : 's'} of its functions with something to prove ${need === 1 ? 'has' : 'have'} no task yet. npm run dp -- tasks ${version(found.language)} --yes opens them: run it, then ask again.`);
    } else {
      console.log(`Nothing is free in ${called}, and ${need} of its parts have no task yet. npm run dp -- tasks ${version(found.language)} --yes opens them: run it, then ask again.`);
    }
  } else {
    const held = pieces.filter(t => t.state === 'open' && t.assignees.length);
    console.log(`Nothing can be taken now${languageNamed ? ` in ${called}` : ''}.`);
    for (const t of held.slice(0, SHOWN * 4)) console.log(`  ${name(t)} is @${t.assignees.map(a => a.login).join(', @')}'s${reviewing.has(t.number) ? `, in review in #${reviewing.get(t.number)}` : ''}.`);
    for (const { piece, on } of waiting.slice(0, SHOWN * 4)) console.log(`  ${name(piece)} waits on ${on.map(need => (need.number ? `#${need.number} ${need.name}` : need.name)).join(' and ')}.`);
  }
  // where its branch is on this computer, which is where its work goes on
  if (at?.here) console.log(`  Its branch, ${at.here}, is checked out in this folder: it goes on here.`);
  for (const { branch, count, head } of at?.unpushed ?? []) console.log(`  Its branch, ${branch}, has ${count} commit${count === 1 ? '' : 's'} no remote has yet, the last of them ${head}: it goes on from there, never from main again.`);
  if (at && !at.here && !at.unpushed.length && at.remote.length) console.log(`  Its branch is ${at.remote.join(', ')}.`);
  // a task of functions: what it's made of, and how it's done
  const group = found.piece && madeOf(pieceOf(found.piece).language)?.groupOf(found.piece);
  if (group?.part) {
    // a part of the game: the functions the original runs in it that no part before it has, and its recording
    const states = madeOf(pieceOf(found.piece).language).states, left = group.functions.filter(f => !states.get(f.key)?.kind).length;
    const its = version(pieceOf(found.piece).language), named = JSON.stringify(group.name);
    if (!group.recorded) {
      console.log(`  It's a part of the game with no recording of the original yet, which is where it starts: tools/commands/parts/part-tasks.md says how, and then which functions it's made of.`);
    } else {
      console.log(`  It's a part of the game, and ${group.functions.length} function${group.functions.length === 1 ? '' : 's'} of the original that it runs and no part before it does, ${left} still to prove: npm run dp -- proofs ${its} ${named} lists them.`);
    }
    console.log(`  It's done when npm run dp -- ready ${its} --task ${named} says each has its proof and the part is proven by its recording.`);
  } else if (group) {
    const states = madeOf(pieceOf(found.piece).language).states, left = group.functions.filter(f => !states.get(f.key)?.kind).length;
    const its = version(pieceOf(found.piece).language);
    console.log(`  It's ${group.functions.length} function${group.functions.length === 1 ? '' : 's'} of the original${group.of ? `, of the part ${group.of}` : ''}, ${left} still to prove: npm run dp -- proofs ${its} ${group.first} lists them.`);
    console.log(`  It's done when npm run dp -- ready ${its} --task ${group.first} says each has its proof.`);
  }
  if (found.piece) {
    if (lead && lead.toLowerCase() !== login.toLowerCase()) console.log(`  @${lead} leads the game.`);
    if (build) console.log(`  It has a team build, so its branch starts with npm run dp -- team ${game} join <branch>.`);
  }
  return 0;
}

// the first few of a list, then how many more there are, unless every one was asked for
const firstFew = (lines, all, game) => (all || lines.length <= SHOWN ? lines : [...lines.slice(0, SHOWN), `and ${lines.length - SHOWN} more: npm run dp -- find ${game} --all lists them`]);

// one game in full
function show(game, local, claims, team, all) {
  const { entry, proof, versions = [] } = local ?? {};
  const named = inName(local?.language);
  const home = claims ? claims.gameIssueOf(game, entry) : null;
  // without the claims, the issue the entry names, in the repository Dreamports are made in
  const homeUrl = home?.html_url ?? (!claims && entry?.issue ? `https://github.com/${UPSTREAM}/issues/${entry.issue}` : null);
  const title = entry?.title ?? `${claims?.nameOf(game) ?? game} Dreamport`;
  const lead = leadOf(game, claims, entry);
  const rows = [];
  const row = (label, ...values) => rows.push([label, values.flat().filter(Boolean)]);
  let stacked = false;
  row('Lead', lead ? `@${lead}` : `nobody${home ? ': /claim on its game\'s issue makes you its lead' : ''}`);
  row('Game issue', homeUrl ? `${homeUrl}, which lists its pieces, and where it's talked about` : 'none yet');
  row(`Code ported${named}`, proof?.ported ? percentText(proof.ported.percent) : local ? 'not measured yet: it needs a code map' : 'not measured yet');
  row(`Gameplay proven${named}`, proof?.gameplay ? gameplayText(proof.gameplay) : local ? 'not measured yet: it needs a list of its parts' : 'not measured yet');
  for (const { name, language, proof: theirs } of versions) {
    const called = LANGUAGES[language].name;
    row(`Code ported in ${called}`, theirs?.ported ? `${percentText(theirs.ported.percent)}, in games/${name}/` : 'not measured yet');
    row(`Gameplay proven in ${called}`, theirs?.gameplay ? gameplayText(theirs.gameplay) : 'not measured yet');
  }
  // a version made a function at a time: how many of its functions have each proof
  const byFunction = new Map();
  for (const name of [local?.name, ...versions.map(v => v.name)].filter(Boolean)) {
    const made = functionsOf(name, claims?.piecesOf(game, entry));
    if (!made) continue;
    const counts = countsOf([...made.states.values()]), language = versionOf(name).language;
    byFunction.set(language, made);
    row(`Functions proven${inName(language)}`, `${counts.bytes + counts.memory} of ${counts.functions}, ${counts.bytes} by ${KINDS.bytes} and ${counts.memory} by ${KINDS.memory}: npm run dp -- proofs ${name} lists them`);
  }
  const fromStart = (proof?.gameplay?.parts ?? []).filter(part => part.proven && part.fromStart);
  if (fromStart.length) row('From a start point', fromStart.map(part => part.name), 'each proven again from power-on once the game reaches it');
  if (entry) row('Its page', `https://dreamports.net/dreamports/${pageOf(game)}/`);
  // a Dreamport has a page in the Make row from its capture until every part of it is proven (docs/MAKE.md)
  if (entry?.screen && proof?.gameplay?.percent !== 100) row('Make page', `https://dreamports.net/make/${game}/, with its steps and the pieces free to take`);
  if (entry) {
    const notes = notesOfGame(game).length;
    row('Notes', notes ? `${notes} on what people found making it: npm run dp -- notes ${game} lists them` : 'none yet');
  }
  const build = lead && teamBuildOf(lead, game, team, { claims });
  row('Team build', build ? `${build.url}, which npm run dp -- team ${game} join starts from` : `none yet${lead ? `: @${lead} makes it with npm run dp -- team ${game} start` : ''}`);
  const site = !entry?.preview && build ? pagesOf(build.repository)?.url : null;
  row('Team preview', entry?.preview ?? (site ? `${site}${game}/` : 'none yet'));
  if (claims) {
    const pieces = claims.piecesOf(game, entry);
    const name = t => `#${t.number} ${pieceName(t)}`;
    const taken = pieces.filter(t => t.state === 'open' && t.assignees.length);
    const gathered = build ? gatheredIn(build) : new Set();
    const known = startable(game, claims, entry, gathered, local), { buildsOn, needing, isFoundation } = known;
    // a part's own task waits on its functions' and isn't listed, and one that can't be finished yet waits as others do
    const parts = new Map([...byFunction].flatMap(([language, made]) => [...made.divided(pieces.filter(t => pieceOf(t).language === language))]));
    const later = notYet(pieces, parts, language => byFunction.get(language)), waiting = [...known.waiting, ...later];
    const free = known.free.filter(t => !later.some(wait => wait.piece === t));
    const reviewing = claims.reviewing();
    // a free piece on top of pull requests in review, which its branch starts from
    const onTop = t => (buildsOn(t).length ? `, on top of ${buildsOn(t).map(b => `#${b.pull}, which has #${b.number} ${b.name} in review`).join(' and ')}` : '');
    const done = pieces.filter(t => t.state !== 'open').length;
    const foundation = t => {
      const count = needing(t);
      return isFoundation(t) ? `, a foundation${count ? `, which ${count} ${count === 1 ? 'piece needs' : 'pieces need'}` : ''}` : '';
    };
    row(`Claimed (${taken.length})`, taken.length ? taken.map(t => `${name(t)}: @${t.assignees.map(a => a.login).join(', @')}${reviewing.has(t.number) ? `, in review in #${reviewing.get(t.number)}` : ''}`) : 'nothing');
    // the free pieces in each language, the default's first (src/lib/languages.mjs): a game whose console has a kit in
    // another language lists them apart, even with none, so it shows where a version in that language stands. A game
    // that started in C has no JavaScript version, and lists JavaScript only once it has a piece in it
    const main = mainOf(local, pieces);
    const inOthers = OTHER_LANGUAGES.filter(language => language === main || versions.some(v => v.language === language)
      || pieces.some(t => pieceOf(t).language === language) || existsSync(join(REPO, 'kit', consoleOf(game) ?? '-', LANGUAGES[language].folder)));
    const languages = playOrder([...(main === 'js' || pieces.some(t => pieceOf(t).language === 'js') ? ['js'] : []), ...inOthers]);
    const apart = languages.length > 1 || languages[0] !== 'js';
    for (const language of languages) {
      const made = byFunction.get(language), listed = free.filter(t => pieceOf(t).language === language);
      const theirs = made ? made.inOrder(listed.filter(t => !parts.has(t.number))) : listed;
      const version = language === 'js' ? game : `${game}/${LANGUAGES[language].folder}`;
      const has = language === main || versions.some(v => v.language === language);
      row(`Free${apart ? ` in ${LANGUAGES[language].name}` : ''} (${theirs.length})`, theirs.length ? firstFew(theirs.map(t => `${name(t)}${foundation(t)}${onTop(t)}`), all, game)
        : !has ? `nothing: it has no version in ${LANGUAGES[language].name} yet, which npm run dp -- new ${version} starts, and npm run dp -- tasks ${version} then opens its tasks`
          : known.waiting.some(w => pieceOf(w.piece).language === language) ? 'nothing until what the waiting pieces need is finished'
            : `nothing: npm run dp -- tasks ${version} opens one for each part that has none, and the Task form suggests a new one`);
    }
    if (waiting.length) row(`Waiting (${waiting.length})`, firstFew(waiting.map(({ piece, on }) => `${name(piece)}: needs ${on.map(need => `${need.number ? `#${need.number} ${need.name}` : need.name}${need.pull ? ` (in review in #${need.pull})` : ''}`).join(' and ')}`), all, game));
    stacked = free.some(t => buildsOn(t).length);
    if (done) row(`Done (${done})`, 'listed in its game\'s issue');
  }
  console.log(`${title}, in games/${local?.name ?? game}/${local ? '' : ', not in this folder yet'}\n`);
  const width = Math.max(...rows.map(r => r[0].length)) + 2;
  for (const [label, values] of rows) values.forEach((value, i) => console.log(`  ${(i ? '' : `${label}:`).padEnd(width)}${value}`));
  if (claims) {
    console.log(`\n/claim in a comment on a free task's issue takes it, and /release gives it back. New tasks: https://github.com/${claims.repository}/issues/new?template=task.yml`);
    if (stacked) console.log('A piece on top of a pull request starts from the latest main with that pull request merged in, and its own pull request merges after it (docs/TEAMS.md, Building on a piece in review).');
  }
}

