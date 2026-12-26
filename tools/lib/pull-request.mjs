// The text of a step's pull request, with everything the tools already know filled in: its tracking lines, its clips,
// its two numbers before and after, the notes it adds and its preview (tools/share.mjs). What only whoever made the
// step can say stays as the template's own words in <angle brackets>, and `share --check` refuses a text that still
// has any, so a pull request never goes out half filled in.

import { execFileSync, spawnSync } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { proofOf, percentText } from '../../src/lib/entries.mjs';
import { languageOf, versionOf } from '../../src/lib/languages.mjs';
import { notesIn } from '../../src/lib/notes.mjs';
import { UPSTREAM, api, signedInAs } from './github.mjs';
import { createForge, loadForgeConfig, resolveLiveForge } from './forge.mjs';
import { LOCAL, REPO } from './paths.mjs';
import { parseCodeMap } from './proof-files.mjs';
import { currentPortMap } from '../portmap.mjs';
import { parsePartFunctions, partGroups } from './part-functions.mjs';
import { groupNamed, groupsOf, parseProofs } from './proofs.mjs';

/** The issue a branch is for, from its name: numeric id (feat/741-...) or Radicle hex id (feat/a1b2c3d-...), or null. */
export function issueOfBranch(branch) {
  const num = /^[a-z]+\/(\d+)-/.exec(branch ?? '')?.[1];
  if (num) return Number(num) || null;
  const hex = /^[a-z]+\/([0-9a-f]{7,40})-/i.exec(branch ?? '')?.[1];
  return hex ? hex.toLowerCase() : null;
}

/**
 * A game's or a version's proof as a commit has it, measured as the site measures it (src/lib/entries.mjs), or null
 * when the commit has none that adds up. `files` are the commit's, as commitReader gives them. Its port map is made from
 * its code, as the one it keeps can be behind it (tools/portmap.mjs).
 */
export function proofAt(game, files) {
  const { read, list } = files;
  const own = `games/${game}/proof`, shared = `games/${versionOf(game).game}/proof`;
  const json = path => {
    const text = read(path);
    return text === null ? undefined : JSON.parse(text);
  };
  try {
    const recordings = Object.fromEntries(list(`${shared}/recordings`).filter(name => name.endsWith('.json')).map(name => [name.slice(0, -5), json(`${shared}/recordings/${name}`)]));
    return proofOf(game, {
      original: json(`${shared}/original.json`), map: json(`${shared}/code-map.json`), progress: json(`${own}/progress.json`),
      portMap: currentPortMap(game, files), parts: json(`${shared}/parts.json`), proofs: json(`${own}/proofs.json`), recordings,
    });
  } catch {
    return null;
  }
}

// one side of a number's line, as find and the game's page show the number
const ported = proof => (proof?.ported ? percentText(proof.ported.percent) : 'not measured yet');
const gameplay = proof => (proof?.gameplay ? `${percentText(proof.gameplay.percent)}, ${proof.gameplay.proven} of ${proof.gameplay.total} parts` : 'not measured yet');

/**
 * The two lines of numbers, before, as main has them where the branch started, and after, as the commit shared has
 * them, with the parts the step adds: { ported, gameplay }.
 */
export function numberLines(game, before, after) {
  const { language } = versionOf(game), named = language === 'js' ? '' : ` in ${languageOf(language).name}`;
  const proven = proof => new Set((proof?.gameplay?.parts ?? []).filter(part => part.proven).map(part => part.name));
  const had = proven(before), added = [...proven(after)].filter(name => !had.has(name));
  return {
    ported: `Code ported${named}: ${ported(before)} → ${ported(after)}`,
    gameplay: `Gameplay proven${named}: ${gameplay(before)} → ${gameplay(after)}${added.length ? `, adding ${added.join(', ')}` : ''}`,
  };
}

// what stands under two headings the template leaves empty, until someone writes there
const CHANGES = '<what changed, in plain words, and any decision that matters>';
const LIMITS = '<what still differs, what wasn\'t checked and what follows, or None when that\'s true>';
const withoutComments = template => template.replace(/<!--[\s\S]*?-->\n?/g, '');
// the label a line starts with, as in "Sources: …", without the language a number's line names, as in "Code ported in C: …"
const labelOf = line => /^([A-Z][A-Za-z/ ]*?)(?: in [A-Z][A-Za-z+#]*)?:/.exec(line)?.[1] ?? null;

/**
 * Whether a pull request for an issue titled `title` finishes its task at the shared commit, and so should write
 * `Closes #<issue>` rather than `Refs #<issue>` (#2087). Returns true when the issue is not a part or function task
 * of a version that keeps its proofs, or when every function in that task has a proof in `proofs` and, for a part
 * task, the part is recorded and proven in `gameplay`.
 */
export function taskCloses(title, { codeMap = null, parts = [], partFunctions = null, proofs = null, gameplay = null } = {}) {
  if (!title || !codeMap || !proofs) return true;
  const groups = partFunctions && parts.length ? partGroups(parts, partFunctions.parts, codeMap) : groupsOf(codeMap);
  const group = groupNamed(groups, title);
  if (!group) return true;
  if (group.part && !group.recorded) return false;
  if (group.functions.some(f => !proofs.functions.has(f.key))) return false;
  if (group.part && gameplay) {
    const proven = new Set((gameplay.parts ?? []).filter(part => part.proven).map(part => part.name));
    if (!proven.has(group.name)) return false;
  }
  return true;
}

/**
 * The pull request's text from the repository's `template`, with what `known` holds filled in: `issue` (with `closes`,
 * false for an unfinished task that uses `Refs`) and its `milestone`, the `branch`, `buildsOn`, the numbers of the
 * pull requests in review the branch starts on top of, `about`, what changed in a sentence or two, `lead`, the game's
 * lead when it's someone else, `clips`, their lines as share keeps them, or '' when it shared none,
 * `numbers` (numberLines), `notes`, the titles of the notes the step adds or changes, and `preview`, its address.
 * Anything not known keeps the template's own words. With `earlier`, a text made before for the same branch, everything
 * someone wrote in it stays, and only the lines the tools know better now are written again: the clips, the numbers,
 * the notes and the preview.
 */
export function pullRequestText(template, known, earlier = null) {
  const { issue, closes = true, milestone, branch, buildsOn = [], about, lead, clips, numbers, notes, preview, siteBuild, startPoints } = known;
  // each line the tools write, by the label it starts with
  const own = {
    Clips: clips === undefined ? undefined : clips ? `Clips:\n\n${clips}\n` : 'Clips: none',
    'Code ported': numbers?.ported,
    'Gameplay proven': numbers?.gameplay,
    Notes: notes ? `Notes: ${notes.length ? notes.map(title => `"${title}"`).join(', ') : 'none'}` : undefined,
    'Site build': siteBuild ? `Site build: ${siteBuild}` : undefined,
    Preview: preview ? `Preview: ${preview}` : undefined,
  };
  const once = {
    Milestone: milestone ? `Milestone: ${milestone}` : undefined,
    Branch: branch ? `Branch: ${branch}, new from the latest main and used only for this issue` : undefined,
    'Start points': startPoints ? `Start points: ${startPoints}` : undefined,
  };
  const lines = (earlier ?? withoutComments(template)).split('\n'), out = [];
  for (let at = 0; at < lines.length; at++) {
    const line = lines[at], label = labelOf(line);
    if (label === 'Clips' && own.Clips !== undefined) {
      out.push(own.Clips);
      // an earlier text holds the clips' own lines under it, up to the numbers
      while (at + 1 < lines.length && labelOf(lines[at + 1]) === null && !lines[at + 1].startsWith('## ')) at++;
    } else if (own[label] !== undefined) out.push(own[label]);
    else if (earlier) out.push(line);
    else if (once[label] !== undefined) out.push(once[label]);
    else if (line.trim() === 'Closes #<issue-number>' && issue) out.push(`${closes ? 'Closes' : 'Refs'} #${issue}`, ...buildsOn.map(number => `Builds on #${number}`));
    else if (line.trim() === '## Changes') out.push(line, '', about || CHANGES, ...(lead ? ['', `The game's lead is @${lead}.`] : []));
    else if (line.trim() === '## Limitations and follow-up') out.push(line, '', LIMITS);
    else out.push(line);
  }
  return `${out.join('\n').replace(/\n{3,}/g, '\n\n').trimEnd()}\n`;
}

/**
 * The lines of a pull request's text that nobody has filled in yet: those that still hold the `template`'s own words,
 * in angle brackets. Only the template's words count, so angle brackets someone wrote, as in a command or a tag, don't.
 */
export function unfilled(text, template) {
  const own = withoutComments(template).split('\n').map(line => line.trim()).filter(line => /<[^<>]+>/.test(line));
  // a long one anywhere in a line, and a short one, such as an issue's number, only in the template's own line
  const long = [CHANGES, LIMITS, ...own.flatMap(line => line.match(/<[^<>]+>/g)).filter(words => words.length >= 14)];
  return text.split('\n').map(line => line.trim()).filter(line => own.includes(line) || long.some(words => line.includes(words)));
}

/**
 * Batch-reads a game's entry, proof files and code, with the kit's shared libraries, from a git commit using one
 * `git ls-tree` and one `git cat-file --batch`, returning `{ read(path), list(folder), all(folder) }`, as files.mjs has
 * them of the files here.
 */
export function commitReader(wanted, game) {
  const base = versionOf(game).game;
  const targets = [`games/${base}/entry.md`, `games/${base}/proof`, `games/${game}`, 'kit'];
  // what the port map reads: the version's page and code, and in the kit, the shared libraries
  const wants = path => (path.startsWith('kit/') ? /^kit\/(?:[^/]+\/)?c\/lib\//.test(path) : /\.(?:md|json|html|c|h|m?js)$/.test(path));
  const files = new Map();
  const listed = spawnSync('git', ['ls-tree', '-r', '-z', '--full-tree', wanted, '--', ...targets], { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 28 });
  if (listed.status === 0 && listed.stdout) {
    const entries = [];
    for (const row of listed.stdout.split('\0').filter(Boolean)) {
      const tab = row.indexOf('\t');
      if (tab < 0) continue;
      const [mode, type, oid] = row.slice(0, tab).split(' ');
      if (type === 'blob' && mode && wants(row.slice(tab + 1))) entries.push([row.slice(tab + 1), oid]);
    }
    if (entries.length) {
      const oids = [...new Set(entries.map(([, oid]) => oid))];
      const batched = execFileSync('git', ['cat-file', '--batch'], { cwd: REPO, input: `${oids.join('\n')}\n`, maxBuffer: 2 ** 28, stdio: ['pipe', 'pipe', 'ignore'] });
      const blobs = new Map();
      let pos = 0;
      for (const oid of oids) {
        const nl = batched.indexOf(10, pos);
        if (nl < 0) break;
        const header = batched.subarray(pos, nl).toString('utf8');
        const parts = header.split(' ');
        pos = nl + 1;
        if (parts[1] === 'missing') continue;
        const size = Number(parts[2]);
        blobs.set(oid, batched.subarray(pos, pos + size).toString('utf8'));
        pos += size + 1;
      }
      for (const [path, oid] of entries) {
        if (blobs.has(oid)) files.set(path, blobs.get(oid));
      }
    }
  }
  const read = path => files.get(path) ?? null;
  const list = folder => {
    const prefix = `${folder.replace(/\/$/, '')}/`;
    return [...files.keys()].filter(path => path.startsWith(prefix) && !path.slice(prefix.length).includes('/')).map(path => path.slice(prefix.length));
  };
  const all = folder => [...files.keys()].filter(path => path.startsWith(`${folder.replace(/\/$/, '')}/`));
  return { read, list, all };
}

/**
 * What the tools know of a step for its pull request's text, as pullRequestText takes it, read from the repository and
 * from GitHub: `game` is the version shared, `commit` what was shared from `branch`, `base` where the branch started
 * on main, or null, and `about`, `preview`, `clips` and optional `login` what share was told and made. What GitHub
 * can't say now is left out, and stays in the text to fill in.
 */
export function knownOf({ game, branch, commit, base, about, preview, clips, login = null, forge = null }) {
  const git = args => execFileSync('git', args, { cwd: REPO, encoding: 'utf8', maxBuffer: 2 ** 28, stdio: ['ignore', 'pipe', 'ignore'] });
  const has = args => {
    try {
      git(args);
      return true;
    } catch {
      return false;
    }
  };
  const atCommit = commitReader(commit, game);
  const atBase = base ? commitReader(base, game) : null;
  const issue = issueOfBranch(branch);
  // the game's lead, when it's someone else than whoever is signed in: whoever its game's issue is assigned to, or else
  // its entry's lead
  const entry = atCommit.read(`games/${versionOf(game).game}/entry.md`) ?? '';
  const rawHome = /^issue:\s*['"]?([0-9a-f]+)['"]?/im.exec(entry)?.[1] ?? null;
  const home = rawHome ? (/^\d+$/.test(rawHome) ? Number(rawHome) : rawHome.toLowerCase()) : null;
  let milestone = null, title = null, buildsOn = [], lead = /^lead:\s*['"]?([\w-]+)/m.exec(entry)?.[1] ?? null;
  const activeForge = forge ?? (process.env.DREAMPORTS_FORGE || loadForgeConfig().active !== 'github' ? createForge() : null);
  const readFromForge = driver => {
    const item = issue ? driver.getIssue(issue) : null;
    milestone = item?.milestone?.title ?? null;
    title = item?.title ?? null;
    lead = (home ? driver.getIssue(home)?.assignees?.[0]?.login : null) ?? lead;
    const who = login ?? (() => { try { return driver.signedInAs(); } catch { return ''; } })();
    if (lead && who && lead.toLowerCase() === who.toLowerCase()) lead = null;
    const carried = sha => sha && has(['merge-base', '--is-ancestor', sha, commit]) && !(base && has(['merge-base', '--is-ancestor', sha, base]));
    buildsOn = (driver.listProposals({ state: 'open' }) ?? [])
      .filter(pull => !pull.draft && pull.head !== branch && carried(pull.headSha))
      .map(pull => pull.number);
  };
  try {
    if (activeForge) {
      readFromForge(activeForge);
    } else {
      const item = issue ? api(`repos/${UPSTREAM}/issues/${issue}`) : null;
      milestone = item?.milestone?.title ?? null;
      title = item?.title ?? null;
      lead = (home ? api(`repos/${UPSTREAM}/issues/${home}`)?.assignees?.[0]?.login : null) ?? lead;
      if (lead && lead.toLowerCase() === (login ?? signedInAs()).toLowerCase()) lead = null;
      // the pull requests in review whose commits the branch carries and main doesn't have, as a piece on top of one starts from it (paginated)
      const carried = sha => has(['merge-base', '--is-ancestor', sha, commit]) && !(base && has(['merge-base', '--is-ancestor', sha, base]));
      const openPulls = [];
      for (let page = 1; ; page++) {
        const batch = api(`repos/${UPSTREAM}/pulls?state=open&per_page=100&page=${page}`) ?? [];
        openPulls.push(...batch);
        if (batch.length < 100) break;
      }
      buildsOn = openPulls.filter(pull => !pull.draft && pull.head.ref !== branch && carried(pull.head.sha)).map(pull => pull.number);
    }
  } catch {
    if (!activeForge && !process.env.DREAMPORTS_GH) {
      try {
        const resolved = resolveLiveForge({ mode: 'read' });
        if (resolved.tier !== 'github') readFromForge(resolved.forge);
      } catch {
        // No live forge can be read now
      }
    }
  }
  const before = atBase ? proofAt(game, atBase) : null, after = proofAt(game, atCommit);
  let closes = true;
  try {
    const { read } = atCommit, own = `games/${game}/proof`, shared = `games/${versionOf(game).game}/proof`;
    const proofsText = read(`${own}/proofs.json`), mapText = read(`${shared}/code-map.json`);
    if (title && proofsText && mapText) {
      const original = read(`${shared}/original.json`) ? JSON.parse(read(`${shared}/original.json`)) : null;
      const codeMap = { ...parseCodeMap(JSON.parse(mapText)), ...(original?.console ? { console: original.console } : {}) };
      const parts = read(`${shared}/parts.json`) ? JSON.parse(read(`${shared}/parts.json`)).parts ?? [] : [];
      const pfText = read(`${shared}/part-functions.json`);
      const partFunctions = pfText ? parsePartFunctions(pfText) : null;
      const proofs = parseProofs(JSON.parse(proofsText));
      closes = taskCloses(title, { codeMap, parts, partFunctions, proofs, gameplay: after?.gameplay ?? null });
    }
  } catch {
    // leave Closes when the proof files can't be read
  }
  // the notes the step adds or changes, by their titles (caching notesIn per folder)
  const changed = base ? git(['diff', '--name-only', '--diff-filter=d', base, commit, '--', 'games/*/notes/*.md', 'kit/*/notes/*.md']).split('\n').filter(Boolean) : [];
  const notesCache = new Map();
  const notes = changed.map(path => {
    const [top, name] = path.split('/');
    const cacheKey = `${top}/${name}`;
    if (!notesCache.has(cacheKey)) notesCache.set(cacheKey, notesIn(REPO, top, name));
    return notesCache.get(cacheKey).find(note => note.path === path)?.title;
  }).filter(Boolean);
  // Auto-fill Site build when `ready` already verified this exact commit, and Start points when no added/changed recording uses a start point.
  let siteBuild = null;
  const readyStamp = join(LOCAL, 'ready', 'last.json');
  if (existsSync(readyStamp)) {
    try {
      const stamp = JSON.parse(readFileSync(readyStamp, 'utf8'));
      if (stamp?.commit === commit && stamp.check && stamp.build) {
        siteBuild = `\`npm run dp -- ready ${stamp.game ?? game}\` (\`npm run check\` and \`npm run build\` passed)`;
      }
    } catch {}
  }
  let startPoints = null;
  if (base) {
    const baseGame = versionOf(game).game;
    const changedRecs = git(['diff', '--name-only', '--diff-filter=d', base, commit, '--', `games/${baseGame}/proof/recordings/*.json`]).split('\n').filter(Boolean);
    const hasStart = changedRecs.some(path => {
      try {
        const text = atCommit[0](path);
        return Boolean(text && JSON.parse(text).start);
      } catch {
        return true;
      }
    });
    if (!hasStart) startPoints = 'none';
  }
  return { issue, closes, milestone, branch, buildsOn, about, lead, clips, numbers: numberLines(game, before, after), notes, preview, ...(siteBuild ? { siteBuild } : {}), ...(startPoints ? { startPoints } : {}) };
}
