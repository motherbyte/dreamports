// npm run dp -- share <game> [--as <preview>] [--about "<what changed>"] [--clip <file>] [--fork <owner/name>] [--yes]:
// publishes a preview of the game as it is in the last commit, on GitHub Pages from the contributor's own fork, at
// <owner>.github.io/<fork>/<preview>/. A preview holds only code: the player gives it their own copy, as on
// dreamports.net. Beside it, apart from it, go the clips prove made of the original next to the Dreamport that show
// what this step changed and keep every rule of docs/STANDARD.md#clips, which only the step's pull request shows: every
// such clip, or the one --clip names, each with its measures beside it for the pull request's check
// (tools/clips-check.mjs). A step that changes the game's code or recordings has at least one, or share refuses it
// (#1030), or the record of a whole proof when it changes no frame (#1060), or, in a game made a function at a time with
// no recording yet, its functions' proofs (#1474). share prints the lines for them, a frame that links the video and a link, and keeps every
// clip's lines for the branch in .dreamports/share/clips.md, to paste as they are, before it waits for Pages. It also
// writes the pull request's text, .dreamports/share/pull-request.md, from the repository's template, with all it
// knows filled in: the issue the branch is for and its milestone, the pull requests in review it starts on top of,
// what --about says changed, the clips, the game's two numbers on main and now, the notes the step adds, and the
// preview (lib/pull-request.mjs). What only whoever made the step can say stays in <angle brackets> to fill in.
// share asks before it publishes and before it switches Pages on; --yes answers yes, once the contributor has said yes.
// npm run dp -- share --check <file>: refuses the pull request's text in <file> when a clip's frame or link is missing,
// or when it links a clip share didn't make for the branch, or has none when the branch changes a game's code or
// recordings, or when a line of it still holds the template's own words, which nobody filled in.

import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readdirSync, readFileSync, statSync, writeFileSync } from 'node:fs';
import { join, resolve, extname, basename, dirname, sep } from 'node:path';
import { createInterface } from 'node:readline/promises';
import { LOCAL, REPO, gameFolder } from './lib/paths.mjs';
import { knownOf, pullRequestText, unfilled } from './lib/pull-request.mjs';
import { versionOf, versionTitle } from '../src/lib/languages.mjs';
import { head, uncommitted, remotes, fileAt, fetchPreviews, pushPreviews, makePreview, BRANCH, CLIPS } from './lib/preview.mjs';
import { clipProblems, staleness, mainBase, clipLinks, reportOf, gamesToShow, changedSince, clipsToShow, repeatedClips, SHOW_IT } from './lib/clips.mjs';
import { RECORD_END, changesOf, readRecord, recordLines, recordLinks, recordProblems, stateAt } from './lib/same-proof.mjs';
import { compareBuildWithMain, proofLines, recordingsAt, standProblems, stepProofs } from './lib/proven-step.mjs';
import { UPSTREAM, api, signedInAs, findFork, hasCommit, pagesOf, turnOnPages, lastBuild, buildPages } from './lib/github.mjs';
import { createForge, loadForgeConfig, resolveLiveForge } from './lib/forge.mjs';
import { creditProblems } from '../.github/credit/credit.mjs';

const NAME = /^[a-z0-9]+(?:-[a-z0-9]+)*$/;
// what the standard asks of a clip: an MP4 video, under about 2 MB
const CLIP_LIMIT = 2_000_000;
const GUIDE = `https://github.com/${UPSTREAM}/blob/main/docs/PREVIEWS.md`;
const USAGE = 'Usage: npm run dp -- share <game> [--as <preview>] [--about "<what changed>"] [--clip <file>] [--fork <owner/name>] [--forge <github|codeberg|radicle>] [--no-wait] [--yes]\n'
  + '       npm run dp -- share --check <the pull request\'s text>';
// every clip shared from the branch, with its lines for the pull request: { branch, clips: [{ key, lines }] }
const SAVED = join(LOCAL, 'share', 'clips.json');
const SAVED_LINES = join(LOCAL, 'share', 'clips.md');
// the pull request's text, with what share knows filled in, and the branch it was written for
const TEXT = join(LOCAL, 'share', 'pull-request.md'), TEXT_FOR = join(LOCAL, 'share', 'pull-request.json');
const TEMPLATE = join(REPO, '.github', 'pull_request_template.md');

// `team`, from team.mjs only, is a team build's preview, which shows its pieces, each with the clips of its own pull
// request, so it doesn't need one of its own
export async function run(args, { team = false } = {}) {
  const { game, as: name = game, about = '', clip: clipFile, fork: wanted, forge: wantedTier, yes = false, noWait = false, check } = options(args);
  if (check) return checkText(check);
  if (!game) throw new Error(USAGE);
  if (!NAME.test(name) || name === CLIPS) throw new Error(`A preview's name is lowercase letters, numbers and single dashes, such as ${game}-springs, and isn't "${CLIPS}".`);

  // the commit and the game in it
  const { commit, branch } = head();
  if (!fileAt(commit, `games/${game}/index.html`)) throw new Error(`games/${game}/index.html isn't in your last commit: a preview is made from it.`);
  // a version in another language, such as sonic-battle/c, has the game's entry, and its title names the language
  const { game: own, language } = versionOf(game);
  const title = versionTitle(titleOf(commit, own), language);
  const left = uncommitted(game);
  if (left.length) console.log(`${left.length} changes in games/${game}/, kit/ or public/ aren't committed, so the preview leaves them out:\n${left.slice(0, 6).map(l => `  ${l}`).join('\n')}${left.length > 6 ? '\n  …' : ''}\n`);
  const built = await builtFrom(game, left);

  // Resolve target forge: explicit --forge / DREAMPORTS_FORGE / forge.json active, or automatic fallback when GitHub is unreachable.
  const configuredTier = wantedTier || process.env.DREAMPORTS_FORGE || loadForgeConfig().active;
  let nonGithubForge = configuredTier !== 'github' ? createForge({ tier: configuredTier }) : null;
  let login, fork, pages;
  if (!nonGithubForge) {
    try {
      login = signedInAs();
      fork = findFork(remotes(), wanted);
      pages = pagesOf(fork.repository);
    } catch (error) {
      if (process.env.DREAMPORTS_GH) throw error;
      try {
        const resolved = resolveLiveForge({ mode: 'write' });
        if (resolved.tier === 'github') throw error;
        console.log(`GitHub couldn't be reached (${error.message}); preparing preview and pull request text for ${resolved.tier}.`);
        nonGithubForge = resolved.forge;
      } catch {
        throw error;
      }
    }
  }

  if (nonGithubForge) {
    return shareOnPortableForge({ forge: nonGithubForge, game, name, title, commit, branch, about, clipFile, wanted, yes, team, built });
  }

  if (pages && (pages.type !== 'legacy' || pages.branch !== BRANCH || pages.path !== '/')) {
    throw new Error(`${fork.repository}'s GitHub Pages already publishes something else (${pages.type === 'legacy' ? `the ${pages.branch} branch` : 'with a workflow'}), `
      + `and share needs it to publish the ${BRANCH} branch. Change it in the fork's Settings, under Pages, if you want previews there.`);
  }
  const url = pages?.url ?? predictedAddress(fork);
  const address = `${url}${name}/`;
  // the commit is linked only once GitHub has it, which it doesn't until the work is pushed, as /dreamport does
  const linked = hasCommit(fork.repository, commit);

  // the clips for the step's pull request, each with a frame of it and its measures: only clips prove made, of what
  // this step changed, five seconds or more, that move, of both in the same place when side by side, from a recording
  // that's committed as it was proven, against main as the branch starts from it (lib/clips.mjs)
  const base = mainBase();
  // a step that changes the game's code and no frame has no clip to show: the record of its proof goes in one's place
  const stands = team ? null : standIn(game, commit, base);
  // a video several recordings gave shows once, with the others named beside it (#2075)
  const chosen = sameVideoOnce(chooseClips(game, clipFile, commit, base, { team, stands }));
  for (const clip of chosen.filter(c => c.also.length)) {
    console.log(`Shown once, as the clip of ${clip.recording}: ${clip.also.length === 1 ? 'one more recording' : `${clip.also.length} more recordings`} gave the very same video, ${clip.also.join(', ')}.`);
  }
  const shared = chosen.map(clip => ({ clip, files: clipFiles(game, commit, clip, undefined, base) }));
  const stood = !chosen.length && stands && !stands.problems.length;
  const proof = stood && !stands.functions ? recordFile(game, commit, base, stands.record) : null;
  // and a step that only proves functions (with no recording yet, or only adding twins with no frame changed) names each with its proof (lib/proven-step.mjs)
  const proven = stood && stands.functions ? proofLines(title, stands.functions, { recordings: stands.recordings ?? 0 }) : null;
  const clips = [...shared.flatMap(s => s.files), ...(proof ? [proof] : [])];

  const tip = fetchPreviews(fork.remote);
  const preview = makePreview({ tip, commit, branch, game, title, name, author: login, repository: fork.repository, linked, url, about, guide: GUIDE, clips, built });

  console.log(`A preview of ${title}, from commit ${commit.slice(0, 7)} on ${branch}:\n  ${address}`);
  console.log(`It holds ${preview.files} files, ${(preview.bytes / 1e6).toFixed(1)} MB, and only code: the game, its console's kit and the preview's own pages.`);
  console.log(`Anyone with the link can open it, on ${fork.repository}'s GitHub Pages. It says it hasn't been reviewed, and the player gives it their own copy.`);
  if (shared.length) console.log(`${shared.length === 1 ? 'The clip' : `${shared.length} clips`} for the pull request ${shared.length === 1 ? 'goes' : 'go'} on the same site, apart from the preview, for only the pull request to show: ${shared.map(s => `${url}${s.files[0].path}`).join(', ')}.`);
  if (proof) console.log(`This step changes no frame: all ${stands.record.recordings} recordings came out as main has them. The record of that proof goes on the same site, where the step's clip would, for the pull request to show.`);
  if (proven) console.log(stands.recordings ? `This step only adds proven functions, and ${title} changes no frame of its recordings: ${stands.functions.length === 1 ? 'its function\'s proof goes' : `its ${stands.functions.length} functions\' proofs go`} in the pull request's text, where the step's clip would.` : `This step only proves functions, and ${title} has no recording yet, so nothing of it plays: ${stands.functions.length === 1 ? 'its function\'s proof goes' : `its ${stands.functions.length} functions\' proofs go`} in the pull request's text, where the step's clip would.`);
  if (!linked) console.log(`Commit ${commit.slice(0, 7)} isn't on GitHub yet, so the preview names it without a link.`);
  const turnOn = !pages;
  if (!(await ask(turnOn
    ? `\nGitHub Pages is off for ${fork.repository}. Switch it on, publishing the ${BRANCH} branch, and publish the preview?`
    : '\nPublish it?', yes))) {
    console.log('Nothing was published.');
    return 0;
  }

  pushPreviews(fork.remote, preview.commit);
  if (turnOn) {
    pages = turnOnPages(fork.repository, BRANCH);
    console.log(`GitHub Pages is on for ${fork.repository}.`);
  }
  const siteUrl = pages?.url ?? url;
  // the clips' lines are kept as soon as they're pushed, as their addresses are known, so a slow Pages build never
  // leaves a pull request to write them by hand. A clip kept from before that breaks a rule now goes, and a share with
  // no clip still says so for the branch, which --check reads
  let saved = stillGood(readSaved(), branch, commit, base);
  for (const { clip, files } of shared) saved = keepClip(saved, branch, clip.recording, clipLines(title, clip, files, siteUrl), measuresOf(clip, commit, base), clip.also);
  saved = seenFirst(saved);
  if (!shared.length) saved = keepNone(saved, branch);
  if (proof) saved = keepProof(saved, branch, game, recordLines(title, stands.record, `${siteUrl}${proof.path}`));
  if (proven) saved = keepProof(saved, branch, game, proven);
  mkdirSync(dirname(SAVED), { recursive: true });
  writeFileSync(SAVED, `${JSON.stringify(saved, null, 2)}\n`);
  writeFileSync(SAVED_LINES, `${savedLines(saved)}\n`);
  if (shared.length) {
    console.log(`\nFor the step's pull request, under Clips:\n\n${saved.clips.filter(c => shared.some(s => s.clip.recording === c.key)).map(c => c.lines).join('\n\n').replace(/^/gm, '  ')}`);
    console.log(`\n${saved.clips.length === 1 ? 'Its lines are' : `The lines of all ${saved.clips.length} clips shared from ${branch} are`} in .dreamports/share/clips.md. `
      + 'Paste that file under Clips as it is, frames and links, and check the text with npm run dp -- share --check <the filled-in template> '
      + 'before the pull request goes out or its text changes. Never write a clip\'s lines by hand.');
  }
  if (proof || proven) {
    console.log(`\nFor the step's pull request, under Clips, in place of a clip:\n\n${saved.proofs.find(kept => kept.key === game).lines.replace(/^/gm, '  ')}`);
    console.log('\nIt\'s in .dreamports/share/clips.md. Paste that file under Clips as it is, and check the text with npm run dp -- share --check <the filled-in template>.');
  }
  if (!team) writeText({ game, branch, commit, base, about, preview: `${siteUrl}${name}/`, clips: savedLines(saved), login });
  if (noWait) {
    console.log(`\nPushed preview (Pages building asynchronously): ${siteUrl}${name}/`);
    return 0;
  }
  await waitUntilOnline(fork.repository, preview.commit, `${siteUrl}${name}/preview.json`, preview.made);
  console.log(`\nOnline: ${siteUrl}${name}/`);
  return 0;
}

// The pull request's text for the branch, in .dreamports/share/pull-request.md (lib/pull-request.mjs). One written
// before for the same branch keeps what someone filled in, with the tools' own lines written again.
function writeText(step) {
  const earlier = existsSync(TEXT) && existsSync(TEXT_FOR) && JSON.parse(readFileSync(TEXT_FOR, 'utf8')).branch === step.branch ? readFileSync(TEXT, 'utf8') : null;
  const template = readFileSync(TEMPLATE, 'utf8');
  const text = pullRequestText(template, knownOf(step), earlier);
  writeFileSync(TEXT, text);
  writeFileSync(TEXT_FOR, `${JSON.stringify({ branch: step.branch }, null, 2)}\n`);
  const left = unfilled(text, template).map(line => (line.startsWith('<') ? 'Limitations and follow-up' : line.split(':')[0]));
  console.log(`\nThe pull request's text is in .dreamports/share/pull-request.md, with its tracking lines, its clips, the game's numbers before and after, its notes and its preview filled in.${
    left.length ? ` Still yours to write, where the template's own words stand in <angle brackets>: ${left.join(', ')}.` : ''
  } npm run dp -- share --check .dreamports/share/pull-request.md checks it before it goes out.`);
}

// Codeberg Pages (`pages` branch) and Radicle P2P (local preview commit) path when GitHub Pages isn't the active target.
async function shareOnPortableForge({ forge, game, name, title, commit, branch, about, clipFile, wanted, yes, team, built }) {
  const base = mainBase();
  const stands = team ? null : standIn(game, commit, base);
  const chosen = sameVideoOnce(chooseClips(game, clipFile, commit, base, { team, stands }));
  const shared = chosen.map(clip => ({ clip, files: clipFiles(game, commit, clip, undefined, base) }));
  const stood = !chosen.length && stands && !stands.problems.length;
  const proof = stood && !stands.functions ? recordFile(game, commit, base, stands.record) : null;
  const proven = stood && stands.functions ? proofLines(title, stands.functions) : null;
  const clips = [...shared.flatMap(s => s.files), ...(proof ? [proof] : [])];
  const login = (() => { try { return forge.signedInAs(); } catch { return 'contributor'; } })();

  let siteUrl = null, previewUrl = null;
  if (forge.driver === 'forgejo') {
    const allRemotes = remotes();
    const targetRemote = allRemotes.find(r => r.name === (wanted || forge.remote || 'codeberg'))?.name
      ?? allRemotes.find(r => /codeberg\.org/i.test(r.url))?.name
      ?? (forge.remote || 'codeberg');
    const repoSlug = wanted && wanted.includes('/') ? wanted : forge.repo;
    siteUrl = forge.pagesUrlFor(repoSlug);
    previewUrl = `${siteUrl}${name}/`;
    const tip = fetchPreviews(targetRemote, 'pages');
    const preview = makePreview({ tip, commit, branch, game, title, name, author: login, repository: repoSlug, linked: false, url: siteUrl, about, guide: `${forge.webUrl}/src/branch/main/docs/PREVIEWS.md`, clips, built });
    console.log(`A Codeberg Pages preview of ${title}, from commit ${commit.slice(0, 7)} on ${branch}:\n  ${previewUrl}`);
    if (!(await ask('\nPublish it to Codeberg Pages (`pages` branch)?', yes))) {
      console.log('Nothing was published.');
      return 0;
    }
    pushPreviews(targetRemote, preview.commit, 'pages');
    console.log(`Published to ${targetRemote} branch "pages": ${previewUrl}`);
  } else {
    // Radicle P2P: validate preview contents locally with makePreview without requiring any external Pages server.
    const localUrl = `rad://${forge.rid?.replace(/^rad:/, '') ?? 'local'}/`;
    const preview = makePreview({ tip: null, commit, branch, game, title, name, author: login, repository: forge.repo, linked: false, url: localUrl, about, guide: 'docs/PREVIEWS.md', clips, built });
    siteUrl = localUrl;
    previewUrl = `none (Radicle P2P preview commit ${preview.commit.slice(0, 7)})`;
    console.log(`Built local Radicle preview commit ${preview.commit.slice(0, 7)} (${preview.files} files, ${(preview.bytes / 1e6).toFixed(1)} MB) for ${title}.`);
  }

  let saved = stillGood(readSaved(), branch, commit, base);
  for (const { clip, files } of shared) saved = keepClip(saved, branch, clip.recording, clipLines(title, clip, files, siteUrl), measuresOf(clip, commit, base), clip.also);
  saved = seenFirst(saved);
  if (!shared.length) saved = keepNone(saved, branch);
  if (proof) saved = keepProof(saved, branch, game, recordLines(title, stands.record, `${siteUrl}${proof.path}`));
  if (proven) saved = keepProof(saved, branch, game, proven);
  mkdirSync(dirname(SAVED), { recursive: true });
  writeFileSync(SAVED, `${JSON.stringify(saved, null, 2)}\n`);
  writeFileSync(SAVED_LINES, `${savedLines(saved)}\n`);
  if (!team) writeText({ game, branch, commit, base, about, preview: previewUrl, clips: savedLines(saved), login, forge });
  return 0;
}

function options(args) {
  const found = { rest: [] };
  for (let i = 0; i < args.length; i++) {
    const arg = args[i];
    if (['--as', '--about', '--clip', '--fork', '--forge', '--check'].includes(arg)) {
      if (args[i + 1] === undefined) throw new Error(`${arg} needs a value.\n${USAGE}`);
      found[arg.slice(2)] = args[++i];
    } else if (arg === '--yes') found.yes = true;
    else if (arg === '--no-wait') found.noWait = true;
    else if (arg.startsWith('--')) throw new Error(`share has no ${arg}.\n${USAGE}`);
    else found.rest.push(arg);
  }
  if (found.rest.length > 1) throw new Error(USAGE);
  return { ...found, game: found.rest[0] };
}

async function ask(question, yes) {
  if (yes) {
    console.log(`${question} Yes (--yes).`);
    return true;
  }
  if (!process.stdin.isTTY) throw new Error('share asks before it publishes anything: run it in a terminal, or add --yes once you have said yes.');
  const prompt = createInterface({ input: process.stdin, output: process.stdout });
  try {
    return /^y(es)?$/i.test((await prompt.question(`${question} [y/N] `)).trim());
  } finally {
    prompt.close();
  }
}

// A game in C runs as WebAssembly, which the site builds from its C and no commit holds (kit/c/README.md), so a
// preview of one is built here, from the C as it is in the commit: [{ path, bytes }], or [] for a game in JavaScript.
async function builtFrom(game, left) {
  const src = join(gameFolder(game), 'src');
  if (!existsSync(src) || !readdirSync(src).some(name => name.endsWith('.c'))) return [];
  const { buildGame, consoleOfFolder, kitPaths } = await import('./lib/c.mjs');
  // the game's C, and its console's kit in C (kit/c/, with kit/gba/c/ on the Game Boy Advance and kit/nes/c/ on the NES)
  const kits = kitPaths(consoleOfFolder(gameFolder(game)));
  const changed = left.map(line => line.slice(3)).filter(path => path.startsWith(`games/${game}/src/`) || kits.some(kit => path.startsWith(kit)) || path === 'kit/consoles.js');
  if (changed.length) throw new Error(`Commit the C first, as the preview's game is built from it: ${changed.slice(0, 4).join(', ')}${changed.length > 4 ? ', …' : ''}.`);
  mkdirSync(join(LOCAL, 'share'), { recursive: true });
  const out = join(LOCAL, 'share', 'game.wasm');
  await buildGame(gameFolder(game), out);
  return [{ path: 'src/game.wasm', bytes: readFileSync(out) }];
}

// the game's name on the site: the title in its entry, games/<game>/entry.md
function titleOf(commit, game) {
  const text = fileAt(commit, `games/${game}/entry.md`)?.toString('utf8') ?? '';
  return /^title:\s*(.+)$/m.exec(text)?.[1].trim().replace(/^(['"])(.*)\1$/, '$2') ?? game;
}

// where GitHub Pages will put the fork's site: <owner>.github.io/<fork>/, or the owner's own domain if they have one
function predictedAddress(fork) {
  const own = api(`repos/${fork.owner}/${fork.owner}.github.io/pages`);
  const host = own?.cname || `${fork.owner.toLowerCase()}.github.io`;
  return `https://${host}/${fork.name}/`;
}

// the clips for the pull request, which only pull requests may show (docs/STANDARD.md#clips): the one --clip names, or
// every clip prove made that keeps the rules, as a step that changed more than one recording shows each. Only prove's
// own side by side clips, from .dreamports/results/, can go, as clip.mp4: never the Dreamport's alone, dreamport.mp4,
// which shows nothing of whether it does what the original does (#1039).
// A recording that shows nothing this step changed is left out, and a clip of what it changed that breaks a rule stops
// share, as the pull request needs it. A step that changes the game's code or recordings with no clip to show stops it
// too (#1030), unless main doesn't have the game yet, as in its first entry (#1032). [{ file, bytes, still, sideBySide, recording, shows, report }]
export function chooseClips(game, file, commit, base, { team = false, stands = null } = {}) {
  const results = join(LOCAL, 'results', game);
  const mustShow = !team && (gamesToShow(base, commit) ?? []).includes(game.split('/')[0]);
  // with no clip of what the step changed, its proof stands in when it's main's own, or says why it can't
  const standsIn = mustShow && stands && !stands.problems.length;
  const cant = stands?.problems.length ? ` Its proof can't stand in for a clip either: ${stands.problems.join(' ')}` : '';
  const problemsOf = clip => clipProblems(clip.report, clip.report?.recordingFile ? fileAt(commit, clip.report.recordingFile) : null, { sideBySide: clip.sideBySide, base });
  if (file) {
    const clip = proveClip(results, resolve(file));
    const problems = [...problemsOf(clip), ...(clip.still ? [] : [NO_FRAME(clip)])];
    if (problems.length) throw new Error(`${clip.file} can't go in the pull request, so nothing was published:\n${problems.map(p => `  ${p}`).join('\n')}`);
    return [clip];
  }
  const made = existsSync(results) ? readdirSync(results).map(r => join(results, r, 'clip.mp4')).filter(existsSync).sort() : [];
  if (!made.length) {
    if (standsIn) return [];
    if (mustShow) throw new Error(`This step changes ${game.split('/')[0]}'s code or recordings, and prove has made no clip yet, so nothing was published: ${SHOW_IT}.${cant}`);
    console.log(`No clip: npm run dp -- prove ${game} makes them.\n`);
    return [];
  }
  const found = made.map(f => {
    const clip = proveClip(results, f);
    const committed = clip.report?.recordingFile ? fileAt(commit, clip.report.recordingFile) : null;
    const problems = problemsOf(clip);
    // one that would go needs its frame, where one left out for another reason doesn't
    return { clip, stale: staleness(clip.report, committed, { base }), problems: problems.length || clip.still ? problems : [NO_FRAME(clip)] };
  });
  // a change that's only heard has no clip beside one of a change that can be seen (#1194)
  const { shown: good, heard } = clipsToShow(found.filter(f => !f.problems.length).map(f => f.clip), clip => clip.report.clip.changed);
  if (heard.length) console.log(`Left out, as only their sound changed, which a clip has no sound to show, and another clip shows what this step changed: ${heard.map(clip => clip.recording).join(', ')}.`);
  // only clips of what the step changed matter: one of a recording that shows nothing new isn't missing, and one prove
  // made before the last commit or merge of main, such as of a recording a step before this one played, says nothing
  const stale = found.filter(f => f.stale);
  const unchanged = found.filter(f => !f.stale && f.clip.report.clip.changed === null);
  const broken = found.filter(f => f.problems.length && !f.stale && !unchanged.includes(f));
  if (unchanged.length) console.log(`Left out, as they show nothing this step changed: ${unchanged.map(f => f.clip.recording).join(', ')}.`);
  if (stale.length) console.log(`Left out, as prove made them before the last commit or merge of main changed them: ${stale.map(f => f.clip.recording).join(', ')}. Prove them again if they show this step.`);
  // a proof that is main's own file means no clip could show a change, whatever state prove's clips are in, such as
  // all from before a merge of main: its record goes, and nothing is proven again for it (#1062)
  if (!good.length && standsIn) return [];
  if (broken.length && !good.length) {
    throw new Error(`No clip of what this step changed keeps the rules, so nothing was published:\n${broken.map(f => `  ${f.clip.recording}:\n${f.problems.map(p => `    ${p}`).join('\n')}`).join('\n')}`);
  }
  if (broken.length) console.log(`Left out, as they break a rule, though the clips that keep them go:\n${broken.map(f => `  ${f.clip.recording}: ${f.problems.join(' ')}`).join('\n')}\n`);
  if (!good.length && stale.length && !unchanged.length) {
    throw new Error('Every clip prove made is from before the last commit or merge of main changed its recording, so nothing was published: run npm run dp -- prove with every recording, then share again.');
  }
  if (!good.length && mustShow && !standsIn) {
    throw new Error(`This step changes ${game.split('/')[0]}'s code or recordings, but no recording shows anything it changed, so there's no clip of it, and nothing was published: ${SHOW_IT}.${cant}`);
  }
  if (!good.length) console.log('No recording shows anything this step changed, and it changes no game\'s code or recordings, so the preview goes without a clip.\n');
  return good;
}

// Whether something can stand in for a clip of this commit: { record, functions, problems }, with what's in the way as
// sentences. The record of the version's last whole proof does when no frame changed (lib/same-proof.mjs), and then
// `functions` is null. In a game made a function at a time that has no recording yet, so no whole proof to record, the
// proofs of the functions the step adds or changes do, as `functions` (lib/proven-step.mjs). A step that changes the
// game's recordings shows a clip.
function standIn(game, commit, base) {
  const { recordings } = changesOf(changedSince(base, commit) ?? [], game.split('/')[0]);
  if (recordings) return { record: null, functions: null, problems: ['The step changes the game\'s recordings, which a clip always shows.'] };
  const record = readRecord(game);
  const state = stateAt(game, commit, base);
  const problems = recordProblems(record, game, state);
  if (!problems.length || !base) return { record, functions: null, problems };
  const step = stepProofs(game, base, { committed: true });
  if (!step.keeps) return { record, functions: null, problems };
  const count = { main: recordingsAt(game, base), now: recordingsAt(game, commit) };
  const resultsChanged = state.mains !== null && (state.shown ?? state.progress) !== (state.mainsShown ?? state.mains);
  const recorded = Boolean(count.main || count.now);
  const buildProblems = recorded && !step.problems.length && !resultsChanged && !step.changedExisting?.length ? compareBuildWithMain(game, base) : [];
  const stand = standProblems(game, step, count, null, { resultsChanged, buildProblems });
  if (!stand.length) return { record: null, functions: step.functions, recordings: count.now, problems: [] };
  return recorded ? { record, functions: null, problems: [...problems, ...stand] } : { record: null, functions: step.functions, recordings: 0, problems: stand };
}

// whether what was shared in a clip's place for a version still stands for the commit, by its record or by its proofs
const stillStands = (version, commit, base) => !standIn(version, commit, base).problems.length;

// where the record goes on the previews site, beside the game's clips, with the commit and the main it's of
function recordFile(game, commit, base, record, day = new Date().toISOString().slice(0, 10)) {
  return { path: `${CLIPS}/${game}/${day}-${commit.slice(0, 7)}${RECORD_END}`, bytes: Buffer.from(`${JSON.stringify({ ...record, commit, base }, null, 2)}\n`) };
}

// a clip prove made, from its folder in .dreamports/results/<game>/, with its frame and its report
const NO_FRAME = clip => `The clip of ${clip.recording} has no frame beside it, clip.png or clip-middle.png, and a pull request shows a clip by its frame: prove the recording again.`;
function proveClip(results, file) {
  if (basename(file) === 'dreamport.mp4') {
    throw new Error(`${file} is the Dreamport on its own, and a pull request's clip shows the original next to it, every frame matching: share takes clip.mp4, beside it. `
      + 'If that one breaks a rule, port what its frames need and prove it again.');
  }
  if (!file.startsWith(results + sep) || basename(file) !== 'clip.mp4' || dirname(dirname(file)) !== results) {
    throw new Error(`${file} isn't a clip prove made. share takes only prove's own, as .dreamports/results/<game>/<recording>/clip.mp4, which it measured: `
      + 'never a video made another way.');
  }
  if (!existsSync(file)) throw new Error(`${file} isn't there: npm run dp -- prove makes it.`);
  const bytes = statSync(file).size;
  if (bytes > CLIP_LIMIT) throw new Error(`${basename(file)} is ${(bytes / 1e6).toFixed(1)} MB, and a clip stays under 2 MB: a shorter one is lighter.`);
  // a frame for the pull request: prove keeps dreamport.png beside dreamport.mp4, and clip-middle.png beside clip.mp4
  const base = join(dirname(file), basename(file, '.mp4'));
  // (a clip of a linked recording has none yet, which matters only once it's one that goes)
  const still = [`${base}.png`, `${base}-middle.png`].find(existsSync) ?? null;
  const recording = basename(dirname(file));
  // and who the original's own memory says it plays, which a reviewer who doesn't see the pictures can read
  // (src/lib/shows.mjs)
  let report = null;
  try {
    report = JSON.parse(readFileSync(join(dirname(file), 'report.json'), 'utf8'));
  } catch { /* prove didn't finish it */ }
  return { file, bytes, still, sideBySide: basename(file) === 'clip.mp4', recording, shows: report?.shows ?? null, report };
}

const clipHash = clip => (clip._sha1 ??= createHash('sha1').update(readFileSync(clip.file)).digest('hex'));

// what the pull request's check reads of a clip, published beside it: the measures prove made, and what they belong to
function measuresOf(clip, commit, base) {
  const { recording, recordingFile, recordingSha1, clip: measured } = clip.report;
  const { bytes, bitrate, dreamport, ...rest } = measured;
  return {
    clip: 'dreamports', recording, recordingFile, recordingSha1, commit, base, sideBySide: clip.sideBySide,
    video: clipHash(clip), measures: rest,
    // the other recordings that gave this very video, which shows once for them all (#2075)
    ...(clip.also?.length ? { also: clip.also } : {}),
  };
}

// where a clip, its frame and its measures go on the previews site. What's in the clip names it too, so a step's
// second clip, from the same commit, has an address of its own and leaves the first where its pull request shows it
export function clipFiles(game, commit, clip, day = new Date().toISOString().slice(0, 10), base = null) {
  const stamp = `${day}-${commit.slice(0, 7)}-${clipHash(clip).slice(0, 7)}`;
  return [
    { path: `${CLIPS}/${game}/${stamp}${extname(clip.file)}`, file: clip.file },
    ...(clip.still ? [{ path: `${CLIPS}/${game}/${stamp}-still.png`, file: clip.still }] : []),
    ...(clip.report ? [{ path: `${CLIPS}/${game}/${stamp}.json`, bytes: Buffer.from(`${JSON.stringify(measuresOf(clip, commit, base), null, 2)}\n`) }] : []),
  ];
}

// The clips that are one video, as one clip. A step that changes a screen many recordings pass through with the same
// presses has the same frames cut out of each, so the same bytes, which have one address (clipFiles): shown once for
// each recording, a pull request held one video 76 times (#2075). The first of them shows it, `also` names the other
// recordings, and who the original plays is said only when all of them agree, as one video can't show two.
export function sameVideoOnce(clips, hashOf = clipHash) {
  const videos = new Map();
  for (const clip of clips) {
    const hash = hashOf(clip), first = videos.get(hash);
    if (!first) videos.set(hash, { ...clip, also: [] });
    else {
      first.also.push(clip.recording);
      if (JSON.stringify(first.shows ?? null) !== JSON.stringify(clip.shows ?? null)) first.shows = null;
    }
  }
  return [...videos.values()];
}

// the other recordings a clip stands for, as a sentence after its link: all of them when few, or how many and three
const named = names => (names.length > 1 ? `${names.slice(0, -1).join(', ')} and ${names.at(-1)}` : names[0]);
const alsoOf = (also = []) => (!also.length ? ''
  : also.length <= 3 ? ` The very same video came out of ${named(also)} too.`
    : ` The very same video came out of ${also.length} more recordings, ${named(also.slice(0, 3))} among them.`);

// the clip as the pull request shows it: a frame that links the video
export function clipLines(title, clip, clips, siteUrl) {
  const video = `${siteUrl}${clips[0].path}`;
  const who = Object.entries(clip.shows ?? {}).map(([kind, value]) => `, and the original's ${kind} is ${typeof value === 'number' ? `${value}, which its original.json gives no name` : value}`).join('');
  const what = clip.sideBySide ? `, the original on the left and the Dreamport on the right, with the same button presses${who}` : '';
  const name = clip.recording ? `${title}, ${clip.recording}` : title;
  return [
    ...(clips[1] ? [`[![${name}: a frame of the clip](${siteUrl}${clips[1].path})](${video})`, ''] : []),
    `[Watch the clip${clip.recording ? ` of ${clip.recording}` : ''}](${video}) (MP4, ${(clip.bytes / 1e6).toFixed(1)} MB${what})${alsoOf(clip.also)}`,
  ].join('\n');
}

function readSaved() {
  try {
    return JSON.parse(readFileSync(SAVED, 'utf8'));
  } catch {
    return null;
  }
}

// the branch's clips with this one added, or put in place of the one that played the same recording; another
// branch's clips are another step's, and are left out. A proof's record shared from the branch stays beside them.
// One kept from before goes too when it's the same video, or of a recording this clip stands for now, `also`, or one
// that stood for this clip's recording, so a video never shows twice (#2075)
export function keepClip(saved, branch, key, lines, measures, also = []) {
  const kept = saved?.branch === branch ? saved : null;
  const clips = (kept?.clips ?? []).filter(c => c.key !== key && !also.includes(c.key) && !(c.measures?.also ?? []).includes(key)
    && !(measures?.video && c.measures?.video === measures.video));
  return { branch, clips: [...clips, { key, lines, ...(measures ? { measures } : {}) }], ...(kept?.proofs ? { proofs: kept.proofs } : {}) };
}

// the branch's clips that still keep the rules, as the commit and main are now: one shared by mistake, or before the
// rules, or whose recording changed since, goes, rather than staying one the pull request has to show
export function stillGood(saved, branch, commit, base, read = fileAt, stands = version => stillStands(version, commit, base)) {
  if (saved?.branch !== branch) return saved;
  const clips = saved.clips.filter(c => {
    const problems = c.measures ? clipProblems(reportOf(c.measures), read(commit, c.measures.recordingFile), { sideBySide: c.measures.sideBySide, base }) : ['it was shared before share kept its measures'];
    if (problems.length) console.log(`The clip of ${c.key} shared from ${branch} before goes, as ${problems[0].replace(/^./, l => l.toLowerCase())}`);
    return !problems.length;
  });
  // and a proof's record goes once the commit's proof isn't main's any more, or isn't the one recorded
  const proofs = (saved.proofs ?? []).filter(proof => stands(proof.key));
  return { ...saved, clips, ...(saved.proofs ? { proofs } : {}) };
}

// the branch's clips without those of a change that's only heard, when one of them shows a change that can be seen:
// a clip shared before, such as the only one prove had made by then, goes once the step's own is there (#1194)
export function seenFirst(saved) {
  if (!saved?.clips) return saved;
  const { shown, heard } = clipsToShow(saved.clips, c => c.measures?.measures?.changed);
  for (const c of heard) console.log(`The clip of ${c.key} goes, as only its sound changed, which a clip has no sound to show, and another clip shows what this step changed.`);
  return { ...saved, clips: shown };
}

export function keepNone(saved, branch) {
  return saved?.branch === branch ? saved : { branch, clips: [] };
}

// the branch's shared things with this version's proof record added, in place of one shared before for it
export function keepProof(saved, branch, version, lines) {
  const kept = saved?.branch === branch ? saved : { branch, clips: [] };
  return { ...kept, proofs: [...(kept.proofs ?? []).filter(proof => proof.key !== version), { key: version, lines }] };
}

// everything shared from the branch that the pull request shows: its clips, then the records that stand in for one
const shownOf = saved => [...(saved?.clips ?? []), ...(saved?.proofs ?? [])];

export function savedLines(saved) {
  return shownOf(saved).map(c => c.lines).join('\n\n');
}

// the clip and record addresses in the text that nothing saved holds
export function foreignLinks(text, saved) {
  const ours = new Set(shownOf(saved).flatMap(c => [...clipLinks(c.lines), ...recordLinks(c.lines)]));
  return [...new Set([...clipLinks(text), ...recordLinks(text)])].filter(link => !ours.has(link));
}

// the lines of each saved clip or record the text leaves out: [{ key, lines: [the lines missing] }]
export function missingLines(text, saved) {
  const has = new Set(text.split('\n').map(line => line.trim()).filter(Boolean));
  return shownOf(saved)
    .map(c => ({ key: c.key, lines: c.lines.split('\n').map(line => line.trim()).filter(line => line && !has.has(line)) }))
    .filter(c => c.lines.length);
}

// share --check: the pull request's text has every clip shared from this branch, each with its frame and link
function checkText(file) {
  if (!existsSync(file)) throw new Error(`${file} isn't there: give the pull request's text, filled in from .github/pull_request_template.md.`);
  const { branch, commit } = head();
  const saved = readSaved();
  if (saved?.branch !== branch) throw new Error(`Nothing has been shared from ${branch} yet, and a Dreamport's pull request shows its clips: run npm run dp -- share <game> first.`);
  const base = mainBase(), kept = stillGood(saved, branch, commit, base);
  // a clip shared before that no longer keeps the rules, such as after a merge of main, is shared again, not shown
  if (kept.clips.length < saved.clips.length) {
    throw new Error(`A clip shared from ${branch} no longer keeps the rules, as it says above: prove its recording again and run npm run dp -- share <game> again.`);
  }
  // and so is a proof's record that no longer stands in for one
  if ((kept.proofs ?? []).length < (saved.proofs ?? []).length) {
    throw new Error(`What was shared from ${branch} in a clip's place no longer stands in for one, as the commit or main changed since: prove the game with every recording, or the functions that changed, and run npm run dp -- share <game> again.`);
  }
  const text = readFileSync(file, 'utf8');
  const credited = creditProblems([{ where: file, text }]);
  if (credited.length) throw new Error(`Nothing public here credits a coding agent (AGENTS.md): take ${credited.length === 1 ? 'this line' : 'these lines'} out.\n${credited.join('\n')}`);
  if (!saved.clips.length) {
    refuseUnfilled(text);
    if (clipLinks(text).length) throw new Error(`share published no clip from ${branch}, so the text can't link one: take the clips' links out.`);
    // a game the step changes with no clip of it shows the record of its proof, for each version it changes
    const changed = changedSince(base, commit) ?? [], recorded = new Set((saved.proofs ?? []).map(proof => proof.key));
    const games = (gamesToShow(base, commit) ?? []).filter(game => {
      const { versions, recordings } = changesOf(changed, game);
      return recordings || !versions.length || versions.some(version => !recorded.has(version));
    });
    if (games.length) throw new Error(`${branch} changes ${games.join(' and ')}'s code or recordings, and share published no clip of it: ${SHOW_IT}.`);
    if (!(saved.proofs ?? []).length) {
      console.log(`share found no clip to publish from ${branch}, so the text has none to show.`);
      return 0;
    }
  }
  refuseUnfilled(text);
  // a clip share didn't make for this branch, such as one written by hand or kept from another step, never goes
  const foreign = foreignLinks(text, saved);
  if (foreign.length) {
    throw new Error(`The text links ${foreign.length === 1 ? 'a clip' : `${foreign.length} clips`} share didn't make for ${branch}: ${foreign.join(', ')}. `
      + 'Take them out, and paste .dreamports/share/clips.md under Clips as it is.');
  }
  // and a video shows once, whichever recordings gave it (#2075)
  const twice = repeatedClips(text);
  if (twice.length) {
    throw new Error(`The text shows ${twice.length === 1 ? 'a video' : `${twice.length} videos`} more than once: ${twice.join(', ')}. `
      + 'A video is one clip, whichever recordings gave it: paste .dreamports/share/clips.md under Clips as it is.');
  }
  const missing = missingLines(text, saved);
  if (missing.length) {
    throw new Error(`The text leaves out ${missing.length === 1 ? 'a clip\'s lines' : `${missing.length} clips' lines`}. Paste .dreamports/share/clips.md under Clips as it is, `
      + `or put these clips' lines there in place of theirs:\n\n${shownOf(saved).filter(c => missing.some(m => m.key === c.key)).map(c => c.lines).join('\n\n')}`);
  }
  console.log(saved.clips.length
    ? `All ${saved.clips.length === 1 ? 'the clip\'s lines are' : `${saved.clips.length} clips' lines are`} in it, each frame with its link.`
    : 'What share gave in place of a clip is in it.');
  return 0;
}

// a text with a line nobody filled in isn't ready to go out
function refuseUnfilled(text) {
  const left = unfilled(text, readFileSync(TEMPLATE, 'utf8'));
  if (left.length) throw new Error(`${left.length === 1 ? 'A line of the text still holds' : `${left.length} lines of the text still hold`} the template's own words, in <angle brackets>. Write what each asks for, or none where that's true:\n\n${left.join('\n')}`);
}

// waits for GitHub to build the Pages site with the new commit, then for the preview's address to serve it
export async function waitUntilOnline(repository, pushed, probe, made, {
  last = lastBuild, trigger = buildPages, wait = ms => new Promise(done => setTimeout(done, ms)),
  fetch: get = fetch, now = Date.now, write = text => process.stdout.write(text),
} = {}) {
  const started = now();
  let asked = false, errored = 0;
  write('Waiting for GitHub Pages to build it, usually a minute or two');
  for (;;) {
    const build = last(repository);
    if (build?.commit === pushed && build.status === 'built') break;
    if (build?.commit === pushed && build.status === 'errored') {
      // a cancelled build can report errored with no reason briefly while a replacement build starts; wait two more polls before failing
      if (build.error || ++errored >= 3) {
        throw new Error(`\nGitHub couldn't build the Pages site: ${build.error ?? 'it gave no reason'}.`);
      }
    } else {
      errored = 0;
    }
    // a site switched on with the branch already there may need asking once, but never while GitHub is already
    // building or queueing this commit, since asking again cancels the active build (#2087)
    const active = build?.commit === pushed && (build.status === 'building' || build.status === 'queued');
    if (!asked && !active && now() - started > 60_000) {
      trigger(repository);
      asked = true;
    }
    if (now() - started > 10 * 60_000) {
      throw new Error(`\nGitHub hasn't built ${repository}'s Pages site after 10 minutes. Its Actions tab shows the build, called pages-build-deployment, `
        + 'and why it waits.');
    }
    write('.');
    await wait(5000);
  }
  for (const until = now() + 5 * 60_000; now() < until; await wait(5000)) {
    try {
      const served = await (await get(`${probe}?${now()}`, { cache: 'no-store' })).json();
      if (served.made === made) {
        write('\n');
        return;
      }
    } catch {
      // not there yet
    }
    write('.');
  }
  throw new Error(`\nThe site was built, but ${probe} doesn't show the new preview yet: try the address again in a few minutes.`);
}
