// Selective reuse of unaffected recordings in `npm run dp -- prove`.
// Tracks non-twin code/config hashes plus transitive static call-graph hashes
// of every twin function executed by a recording so unchanged passing recordings
// (and unchanged partial recordings whose missing-twin stops remain absent) are
// skipped only when neither the kit, harness, non-twin code, nor any executed
// twin (or anything it statically calls) has changed. On a cold checkout, also
// reuses unaffected 100%-matching recordings from the git baseline.

import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { join, relative, sep } from 'node:path';
import { cKit } from './c.mjs';
import { hasC } from './dreamport.mjs';
import { LOCAL, REPO, gameFolder, proofFolder, sharedProofFolder } from './paths.mjs';
import { readRows } from './progress.mjs';
import { marksIn, twinMarks } from './proofs.mjs';
import { STRETCHES } from './stretches.mjs';
import { versionTwins } from './twins.mjs';
import { piecesIn } from '../gba/match.mjs';

const CACHE_VERSION = 2;
const CACHE_ROOT = join(LOCAL, 'proofs', 'recording-cache');

const sha1 = data => createHash('sha1').update(data).digest('hex');
const normPosix = p => p.split(sep).join('/');

function stripComments(text) {
  return text.replace(/\/\*[\s\S]*?\*\/|\/\/[^\n]*/g, '');
}

// Keep top-level declarations that can affect layout, constants, globals, or macros,
// while ignoring #include lines, TWIN_TABLE, and plain function forward prototypes.
function significantTopLevel(restText) {
  const cleaned = stripComments(restText);
  const kept = [];
  for (const raw of cleaned.split('\n')) {
    const line = raw.trim();
    if (!line) continue;
    if (/^#\s*include\b/.test(line)) continue;
    if (line === 'TWIN_TABLE') continue;
    // Plain function forward declaration with no initializer and no struct/union/enum/typedef body.
    if (
      line.endsWith(';') &&
      !line.includes('=') &&
      !/\b(?:struct|union|enum|typedef)\b/.test(line) &&
      !line.startsWith('#') &&
      /^(?:extern\s+)?[A-Za-z_][\w\s*]*\b[A-Za-z_]\w*\s*\([^;{}]*\)\s*;$/.test(line)
    ) {
      continue;
    }
    kept.push(line);
  }
  return kept.join('\n');
}

function hashFileWith(hash, label, readBuf, path) {
  const buf = readBuf(path);
  if (buf !== null) hash.update(`\0${label}\0`).update(buf);
}

function hashDirWith(hash, label, listDir, readBuf, dir) {
  for (const name of listDir(dir)) {
    if (!/\.(?:[ch]|dat|js|json|html)$/.test(name)) continue;
    const buf = readBuf(join(dir, name));
    if (buf !== null) hash.update(`\0${label}/${name}\0`).update(buf);
  }
}

// every JSON file of a folder and the folders inside it
function hashPieces(hash, label, io, dir) {
  for (const name of io.listDir(dir)) {
    if (name.endsWith('.json')) hashFileWith(hash, `${label}/${name}`, p => io.readBuf(p), join(dir, name));
    else hashPieces(hash, `${label}/${name}`, io, join(dir, name));
  }
}

function buildEffectiveMarks(rawMarks, nameToKeys, keyToBody) {
  const callAdj = new Map();
  for (const [key, body] of keyToBody) {
    const callees = new Set();
    for (const m of body.matchAll(/\b([A-Za-z_]\w*)\b/g)) {
      const targets = nameToKeys.get(m[1]);
      if (!targets) continue;
      for (const tk of targets) {
        if (tk !== key) callees.add(tk);
      }
    }
    callAdj.set(key, callees);
  }

  const effectiveMarks = new Map();
  for (const key of rawMarks.keys()) {
    const visited = new Set([key]);
    const queue = [key];
    while (queue.length) {
      const cur = queue.pop();
      for (const next of callAdj.get(cur) ?? []) {
        if (!visited.has(next)) {
          visited.add(next);
          queue.push(next);
        }
      }
    }
    const sorted = [...visited].sort().map(k => [k, rawMarks.get(k)?.mark ?? null]);
    effectiveMarks.set(key, sha1(JSON.stringify(sorted)));
  }
  return effectiveMarks;
}

function diskReader() {
  return {
    readBuf(path) {
      if (!existsSync(path)) return null;
      try {
        return statSync(path).isFile() ? readFileSync(path) : null;
      } catch {
        return null;
      }
    },
    readText(path) {
      const buf = this.readBuf(path);
      return buf ? buf.toString('utf8') : null;
    },
    listDir(dir) {
      if (!existsSync(dir)) return [];
      try {
        return readdirSync(dir).sort();
      } catch {
        return [];
      }
    },
  };
}

function buildContextWith(game, original, codeMap, reference, io, { vtFiles, rawMarks, twinsOf, consoleId }) {
  const base = createHash('sha1').update(`v${CACHE_VERSION}\0${original.sha1}\0${original.console}`);
  const kit = cKit(original.console);
  for (const folder of kit.folders ?? []) hashDirWith(base, `kit:${folder}`, io.listDir, p => io.readBuf(p), folder);
  for (const tree of kit.trees ?? []) hashDirWith(base, `tree:${tree}`, io.listDir, p => io.readBuf(p), tree);

  const gFolder = gameFolder(game);
  const srcFolder = join(gFolder, 'src');
  for (const name of io.listDir(srcFolder)) {
    if (/\.(?:js|mjs)$/.test(name)) hashFileWith(base, `src/${name}`, p => io.readBuf(p), join(srcFolder, name));
  }
  hashFileWith(base, 'index.html', p => io.readBuf(p), join(gFolder, 'index.html'));
  const sharedProof = sharedProofFolder(game);
  const ownProof = proofFolder(game);
  for (const name of ['original.json', 'parts.json', 'route.json', 'saves.json', 'unreachable.json', 'addresses.json', 'libraries.json']) {
    hashFileWith(base, `shared/${name}`, p => io.readBuf(p), join(sharedProof, name));
    if (ownProof !== sharedProof) hashFileWith(base, `own/${name}`, p => io.readBuf(p), join(ownProof, name));
  }
  // and the names it gives, a file for each file of C (proof-pieces.mjs)
  for (const proof of new Set([sharedProof, ownProof])) hashPieces(base, 'names', io, join(proof, 'addresses'));
  // and the parts of the original built another way, a file each (stretches.mjs)
  hashPieces(base, 'stretches', io, join(sharedProof, STRETCHES));

  const nameToKeys = new Map();
  const keyToBody = new Map();
  for (const [key, info] of rawMarks) {
    if (!nameToKeys.has(info.name)) nameToKeys.set(info.name, []);
    nameToKeys.get(info.name).push(key);
  }

  const twinFileSet = new Map();
  for (const [file, list] of twinsOf) {
    twinFileSet.set(file, new Set(list.filter(t => t.address !== null).map(t => t.name)));
  }
  for (const file of [...vtFiles].sort()) {
    const text = io.readText(file);
    if (text === null) continue;
    const parsed = piecesIn(text, [], null, consoleId);
    const twinNames = twinFileSet.get(file) ?? new Set();
    const top = significantTopLevel(parsed.rest.map(p => p.text).join('\n'));
    const nonTwins = [];
    for (const fn of parsed.functions) {
      if (!twinNames.has(fn.name)) {
        nonTwins.push([fn.name, fn.code]);
      } else {
        for (const key of nameToKeys.get(fn.name) ?? []) {
          keyToBody.set(key, fn.code);
        }
      }
    }
    // Skip file marker when a pure-twin file adds no non-twin code or significant top-level lines.
    if (top || nonTwins.length) {
      base.update(`\0file:${normPosix(relative(REPO, file))}\0`);
      if (top) base.update(`\0top\0${top}`);
      for (const [fnName, fnCode] of nonTwins) base.update(`\0nontwin:${fnName}\0${fnCode}`);
    }
  }

  const effectiveMarks = buildEffectiveMarks(rawMarks, nameToKeys, keyToBody);
  const keyByAddress = new Map();
  for (const f of codeMap.functions) {
    if (!f.bytes) keyByAddress.set(f.address >>> 0, f.key);
  }
  const ramKeys = new Set(codeMap.functions.filter(f => f.bytes).map(f => f.key));
  return {
    originalSha1: original.sha1,
    baseHash: base.digest('hex'),
    effectiveMarks,
    nameToKeys,
    keyByAddress,
    ramKeys,
    seesInstructions: reference.seesInstructions === true,
  };
}

/**
 * Computes the base hash and transitive effective marks for a version's C build.
 * Returns null when selective reuse is unavailable (non-C game, no code map, or
 * emulator does not report executed functions).
 */
export function computeProveContext(game, original, codeMap, reference) {
  if (!codeMap || !hasC(game) || !(reference.seesFunctions ?? reference.seesInstructions === true)) {
    return null;
  }
  const io = diskReader();
  const vt = versionTwins(game);
  const rawMarks = twinMarks(game, codeMap);
  return buildContextWith(game, original, codeMap, reference, io, {
    vtFiles: vt.files,
    rawMarks,
    twinsOf: vt.twinsOf,
    consoleId: original.console,
  });
}

// Reads a batch of repository-relative paths at `commit` in a single `git cat-file --batch` call.
function gitBatchReader(commit, prefixes) {
  const relPrefixes = [...new Set(prefixes.map(p => normPosix(relative(REPO, p))).filter(Boolean))];
  const ls = spawnSync('git', ['ls-tree', '-r', '--name-only', commit, '--', ...relPrefixes], { cwd: REPO, encoding: 'utf8', maxBuffer: 64 * 1024 * 1024 });
  if (ls.status !== 0) return null;
  const tracked = ls.stdout.split(/\r?\n/).filter(Boolean);
  const trackedSet = new Set(tracked);
  const blobs = new Map();
  if (tracked.length) {
    const input = tracked.map(p => `${commit}:${p}\n`).join('');
    const cat = spawnSync('git', ['cat-file', '--batch'], { cwd: REPO, input, maxBuffer: 128 * 1024 * 1024 });
    if (cat.status !== 0) return null;
    const out = cat.stdout;
    let pos = 0;
    for (const rel of tracked) {
      const nl = out.indexOf(0x0a, pos);
      if (nl < 0) break;
      const header = out.subarray(pos, nl).toString('utf8');
      pos = nl + 1;
      const parts = header.split(' ');
      if (parts[1] !== 'blob') continue;
      const size = Number(parts[2]);
      blobs.set(rel, out.subarray(pos, pos + size));
      pos += size + 1;
    }
  }
  const relOf = absPath => normPosix(relative(REPO, absPath));
  return {
    tracked,
    has(absPath) {
      return trackedSet.has(relOf(absPath));
    },
    readBuf(absPath) {
      return blobs.get(relOf(absPath)) ?? null;
    },
    readText(absPath) {
      const buf = this.readBuf(absPath);
      return buf ? buf.toString('utf8') : null;
    },
    listDir(dir) {
      const prefix = relOf(dir);
      const lead = prefix ? `${prefix}/` : '';
      const found = new Set();
      for (const p of tracked) {
        if (!p.startsWith(lead)) continue;
        const rest = p.slice(lead.length);
        const slash = rest.indexOf('/');
        found.add(slash < 0 ? rest : rest.slice(0, slash));
      }
      return [...found].sort();
    },
  };
}

/**
 * Computes the prove context at `mainBase` from git history in a single batch read so cold checkouts
 * can safely reuse unaffected 100%-matching recordings from their results on `main`.
 */
export function computeBaselineProveContext(game, original, codeMap, reference, mainBase) {
  if (!mainBase || !codeMap || !hasC(game) || !(reference.seesFunctions ?? reference.seesInstructions === true)) {
    return null;
  }
  try {
    const kit = cKit(original.console);
    const gFolder = gameFolder(game);
    const sharedProof = sharedProofFolder(game);
    const ownProof = proofFolder(game);
    const vt = versionTwins(game);
    const prefixes = [
      ...(kit.folders ?? []),
      ...(kit.trees ?? []),
      gFolder,
      sharedProof,
      ownProof,
      ...vt.files.map(f => f),
    ];
    const io = gitBatchReader(mainBase, prefixes);
    if (!io) return null;
    const srcPrefix = `${normPosix(relative(REPO, join(gFolder, 'src')))}/`;
    const baselineFiles = [...new Set([
      ...vt.files.filter(f => io.has(f)),
      ...io.tracked.filter(rel => rel.startsWith(srcPrefix) && rel.endsWith('.c')).map(rel => join(REPO, rel)),
    ])];
    const twinsOf = new Map();
    for (const file of baselineFiles) {
      const text = io.readText(file) ?? '';
      twinsOf.set(file, piecesIn(text, vt.givenOf(file) ? [] : (vt.shifts ?? []), vt.givenOf(file), original.console).functions);
    }
    const rawMarks = marksIn(codeMap, {
      folder: gFolder,
      files: baselineFiles,
      twinsOf,
      givenOf: vt.givenOf,
      read: p => io.readText(p),
    });
    const ctx = buildContextWith(game, original, codeMap, reference, io, {
      vtFiles: baselineFiles,
      rawMarks,
      twinsOf,
      consoleId: original.console,
    });
    const files = { read: path => io.readText(join(REPO, path)), all: folder => io.tracked.filter(path => path.startsWith(`${folder}/`)) };
    const progress = { original: original.sha1, recordings: readRows(game, files, original.sha1) };
    return { ctx, progress, readText: p => io.readText(p), mainBase };
  } catch {
    return null;
  }
}

function cacheDirOf(game, mode) {
  return join(CACHE_ROOT, ...game.split('/'), mode);
}

function cachePathOf(game, mode, name) {
  return join(cacheDirOf(game, mode), `${name}.json`);
}

function extractMissingKeys(reportText, ctx) {
  if (!reportText) return { ok: true, keys: [] };
  let report;
  try {
    report = JSON.parse(reportText);
  } catch {
    return { ok: false, keys: [] };
  }
  const keys = new Set();
  const errs = Array.isArray(report?.errors) ? report.errors : [];
  for (const err of errs) {
    const text = String(err);
    const addrMatch = /called 0x([0-9A-F]{8}), which has no code/i.exec(text);
    if (addrMatch) {
      const addr = parseInt(addrMatch[1], 16) >>> 0;
      const key = ctx.keyByAddress.get(addr) ?? ctx.keyByAddress.get((addr & ~1) >>> 0);
      if (!key) return { ok: false, keys: [] };
      keys.add(key);
      continue;
    }
    const nameMatch = /called ([A-Za-z_]\w*), which has no code/.exec(text);
    if (nameMatch) {
      const found = ctx.nameToKeys.get(nameMatch[1]);
      if (!found?.length) return { ok: false, keys: [] };
      for (const k of found) keys.add(k);
      continue;
    }
    if (/no code|no twin/i.test(text)) return { ok: false, keys: [] };
  }
  return { ok: true, keys: [...keys].sort() };
}

function savePresentSnapshot(game, mode, ctx) {
  const entries = [...ctx.effectiveMarks.entries()].filter(([, m]) => m !== null).sort(([a], [b]) => (a < b ? -1 : a > b ? 1 : 0));
  const id = sha1(JSON.stringify(entries)).slice(0, 16);
  const dir = cacheDirOf(game, mode);
  const file = join(dir, `_present-${id}.json`);
  if (!existsSync(file)) {
    mkdirSync(dir, { recursive: true });
    writeFileSync(file, JSON.stringify(entries));
  }
  return id;
}

function presentSnapshotMatches(game, mode, presentId, ctx) {
  const file = join(cacheDirOf(game, mode), `_present-${presentId}.json`);
  if (!existsSync(file)) return false;
  let entries;
  try {
    entries = JSON.parse(readFileSync(file, 'utf8'));
  } catch {
    return false;
  }
  if (!Array.isArray(entries)) return false;
  for (const [k, m] of entries) {
    if ((ctx.effectiveMarks.get(k) ?? null) !== m) return false;
  }
  return true;
}

function tryReuseFromGitBaseline({ game, name, recordingSha1, ctx, baseline, playedJson, followsData }) {
  if (!baseline?.ctx || baseline.ctx.baseHash !== ctx.baseHash) return null;
  const mainRec = baseline.progress?.recordings?.[name];
  if (
    !mainRec ||
    baseline.progress.original !== ctx.originalSha1 ||
    mainRec.matched !== mainRec.frames ||
    mainRec.neverInPlay?.length ||
    !Array.isArray(mainRec.functions) ||
    !mainRec.functions.length ||
    mainRec.functions.some(k => ctx.ramKeys.has(k))
  ) {
    return null;
  }
  if (ctx.seesInstructions) {
    if (playedJson?.original !== ctx.originalSha1 || !playedJson.recordings?.[name]) return null;
    if (followsData && !playedJson.content?.[name]) return null;
  }
  const recPath = join(sharedProofFolder(game), 'recordings', `${name}.json`);
  const baseRecText = baseline.readText(recPath);
  if (!baseRecText) return null;
  const baseRecSha1 = sha1(Buffer.from(baseRecText.replace(/\r\n/g, '\n')));
  if (baseRecSha1 !== recordingSha1) return null;
  for (const fnKey of mainRec.functions) {
    const baseMark = baseline.ctx.effectiveMarks.get(fnKey) ?? null;
    const nowMark = ctx.effectiveMarks.get(fnKey) ?? null;
    if (baseMark === null || nowMark !== baseMark) return null;
  }
  const result = {
    frames: mainRec.frames,
    matched: mainRec.frames,
    differs: [],
    soundDiffers: mainRec.soundDiffers ?? [],
    ...(mainRec.onlyInOriginal ? { onlyInOriginal: mainRec.onlyInOriginal } : {}),
    neverInPlay: [],
    ...(mainRec.shows ? { shows: mainRec.shows } : {}),
    ...(mainRec.reached ? { reached: mainRec.reached } : {}),
    ...(mainRec.saves ? { saves: mainRec.saves } : {}),
    unreached: [],
    changed: false,
    functions: mainRec.functions,
  };
  const reportText = `${JSON.stringify({
    game,
    recording: name,
    frames: mainRec.frames,
    matched: mainRec.frames,
    firstDifference: -1,
    differs: [],
    neverInPlay: [],
    errors: [],
    changed: null,
    sound: { heard: true, differs: mainRec.soundDiffers ?? [], firstDifference: null },
    functions: mainRec.functions,
  }, null, 2)}\n`;
  return { result, reportText, source: 'baseline' };
}

/**
 * Checks whether a cached recording result (full pass, unchanged partial, or git-baseline pass)
 * can be reused safely. Returns `{ result, reportText }` on hit, or null on miss. With no `mode`, only the git
 * baseline is looked at, as a game in a browser keeps its own plays by what they ran (played-before.mjs).
 */
export function tryReuseRecording({ game, mode, name, recordingSha1, mainBase, ctx, progress, playedJson, followsData, baseline = null }) {
  if (!ctx) return null;
  const file = mode ? cachePathOf(game, mode, name) : null;
  if (file && existsSync(file)) {
    let cached;
    try {
      cached = JSON.parse(readFileSync(file, 'utf8'));
    } catch {
      cached = null;
    }
    if (
      cached?.v === CACHE_VERSION &&
      cached.baseHash === ctx.baseHash &&
      cached.recordingSha1 === recordingSha1 &&
      cached.mainBase === mainBase &&
      Array.isArray(cached.allRanMarks) &&
      cached.result &&
      progress?.original === ctx.originalSha1 &&
      progress.recordings?.[name] &&
      (!ctx.seesInstructions || (playedJson?.original === ctx.originalSha1 && playedJson.recordings?.[name] && (!followsData || playedJson.content?.[name])))
    ) {
      let ok = true;
      for (const [key, mark] of cached.allRanMarks) {
        if ((ctx.effectiveMarks.get(key) ?? null) !== mark) {
          ok = false;
          break;
        }
      }
      if (ok && cached.partial) {
        if (!Array.isArray(cached.missingKeys) || !cached.presentId) ok = false;
        else {
          for (const mk of cached.missingKeys) {
            if ((ctx.effectiveMarks.get(mk) ?? null) !== null) {
              ok = false;
              break;
            }
          }
          if (ok && !presentSnapshotMatches(game, mode, cached.presentId, ctx)) ok = false;
        }
      }
      if (ok) return { result: cached.result, reportText: cached.reportText ?? null };
    }
  }
  return baseline ? tryReuseFromGitBaseline({ game, name, recordingSha1, ctx, baseline, playedJson, followsData }) : null;
}

/**
 * Saves a recording's proof result for future selective reuse when it ran
 * no RAM-generated code, no code outside the code map, and nothing changed.
 * Partial recordings (`matched < frames`) also record missing twin keys and a
 * shared snapshot of pre-existing twin marks so adding unrelated twins stays cached.
 */
export function saveReusableRecording({ game, mode, name, recordingSha1, mainBase, ctx, allRanKeys, result, reportText }) {
  if (!ctx || !result || !Array.isArray(allRanKeys)) return false;
  if (
    result.changed ||
    result.neverInPlay?.length ||
    result.wrong ||
    result.unreached?.length ||
    result.outsideCodeMap?.cartridge ||
    result.outsideCodeMap?.memory ||
    allRanKeys.some(k => ctx.ramKeys.has(k))
  ) {
    return false;
  }
  const partial = result.matched < result.frames;
  let missingKeys = [];
  let presentId = null;
  if (partial) {
    const parsed = extractMissingKeys(reportText, ctx);
    if (!parsed.ok) return false;
    missingKeys = parsed.keys;
    presentId = savePresentSnapshot(game, mode, ctx);
  }
  const cleanResult = { ...result };
  delete cleanResult.played;
  delete cleanResult.allRanKeys;
  const entry = {
    v: CACHE_VERSION,
    baseHash: ctx.baseHash,
    recordingSha1,
    mainBase,
    partial,
    ...(partial ? { missingKeys, presentId } : {}),
    allRanMarks: allRanKeys.map(k => [k, ctx.effectiveMarks.get(k) ?? null]),
    result: cleanResult,
    reportText: reportText ?? null,
  };
  const file = cachePathOf(game, mode, name);
  mkdirSync(cacheDirOf(game, mode), { recursive: true });
  writeFileSync(file, JSON.stringify(entry));
  return true;
}

/**
 * Removes any stale cached entry for a recording that no longer qualifies for reuse.
 */
export function clearReusableRecording(game, mode, name) {
  rmSync(cachePathOf(game, mode, name), { force: true });
}
