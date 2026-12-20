// Selective reuse of unaffected passing recordings in `npm run dp -- prove`.
// Tracks non-twin code/config hashes plus transitive static call-graph hashes
// of every twin function executed by a recording so unchanged passing recordings
// are skipped only when neither the kit, harness, non-twin code, nor any executed
// twin (or anything it statically calls) has changed.

import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { cKit } from './c.mjs';
import { hasC } from './dreamport.mjs';
import { LOCAL, gameFolder, proofFolder, sharedProofFolder } from './paths.mjs';
import { twinMarks } from './proofs.mjs';
import { versionTwins } from './twins.mjs';
import { piecesIn } from '../gba/match.mjs';

const CACHE_VERSION = 1;
const CACHE_ROOT = join(LOCAL, 'proofs', 'recording-cache');

const sha1 = data => createHash('sha1').update(data).digest('hex');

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

function hashFileIfExists(hash, label, path) {
  if (!existsSync(path)) return;
  try {
    if (!statSync(path).isFile()) return;
    hash.update(`\0${label}\0`).update(readFileSync(path));
  } catch {}
}

function hashDirFiles(hash, label, dir) {
  if (!existsSync(dir)) return;
  let names = [];
  try {
    names = readdirSync(dir).sort();
  } catch {
    return;
  }
  for (const name of names) {
    const full = join(dir, name);
    try {
      const st = statSync(full);
      if (st.isFile() && /\.(?:[ch]|dat|js|json|html)$/.test(name)) {
        hash.update(`\0${label}/${name}\0`).update(readFileSync(full));
      }
    } catch {}
  }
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
  const base = createHash('sha1').update(`v${CACHE_VERSION}\0${original.sha1}\0${original.console}`);
  const kit = cKit(original.console);
  for (const folder of kit.folders ?? []) hashDirFiles(base, `kit:${folder}`, folder);
  for (const tree of kit.trees ?? []) hashDirFiles(base, `tree:${tree}`, tree);

  const gFolder = gameFolder(game);
  const srcFolder = join(gFolder, 'src');
  if (existsSync(srcFolder)) {
    for (const name of readdirSync(srcFolder).sort()) {
      if (/\.(?:js|mjs)$/.test(name)) hashFileIfExists(base, `src/${name}`, join(srcFolder, name));
    }
  }
  hashFileIfExists(base, 'index.html', join(gFolder, 'index.html'));
  const sharedProof = sharedProofFolder(game);
  const ownProof = proofFolder(game);
  for (const name of ['original.json', 'parts.json', 'route.json', 'saves.json', 'unreachable.json', 'addresses.json', 'libraries.json']) {
    hashFileIfExists(base, `shared/${name}`, join(sharedProof, name));
    if (ownProof !== sharedProof) hashFileIfExists(base, `own/${name}`, join(ownProof, name));
  }

  const vt = versionTwins(game);
  const rawMarks = twinMarks(game, codeMap);
  const nameToKeys = new Map();
  const keyToBody = new Map();
  for (const [key, info] of rawMarks) {
    if (!nameToKeys.has(info.name)) nameToKeys.set(info.name, []);
    nameToKeys.get(info.name).push(key);
  }

  // Hash non-twin code and non-prototype top-level lines; collect twin bodies for call graph.
  const twinFileSet = new Map();
  for (const [file, list] of vt.twinsOf) {
    twinFileSet.set(file, new Set(list.filter(t => t.address !== null).map(t => t.name)));
  }
  for (const file of [...vt.files].sort()) {
    if (!existsSync(file)) continue;
    const text = readFileSync(file, 'utf8');
    const parsed = piecesIn(text);
    const twinNames = twinFileSet.get(file) ?? new Set();
    base.update(`\0file:${file}\0`);
    const top = significantTopLevel(parsed.rest.map(p => p.text).join('\n'));
    if (top) base.update(`\0top\0${top}`);
    for (const fn of parsed.functions) {
      if (!twinNames.has(fn.name)) {
        base.update(`\0nontwin:${fn.name}\0${fn.code}`);
      } else {
        for (const key of nameToKeys.get(fn.name) ?? []) {
          keyToBody.set(key, fn.code);
        }
      }
    }
  }

  // Build static call graph between twins using identifier tokens inside each twin body.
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

  // Transitive fixed-point hash over reachable twins (cycle-safe BFS).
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

  const ramKeys = new Set(codeMap.functions.filter(f => f.bytes).map(f => f.key));
  return {
    originalSha1: original.sha1,
    baseHash: base.digest('hex'),
    effectiveMarks,
    ramKeys,
    seesInstructions: reference.seesInstructions === true,
  };
}

function cachePathOf(game, mode, name) {
  return join(CACHE_ROOT, ...game.split('/'), mode, `${name}.json`);
}

/**
 * Checks whether a passing recording's cached result can be reused safely.
 * Returns `{ result, reportText }` on hit, or null on miss.
 */
export function tryReuseRecording({ game, mode, name, recordingSha1, mainBase, ctx, progress, playedJson, followsData }) {
  if (!ctx) return null;
  const file = cachePathOf(game, mode, name);
  if (!existsSync(file)) return null;
  let cached;
  try {
    cached = JSON.parse(readFileSync(file, 'utf8'));
  } catch {
    return null;
  }
  if (
    cached?.v !== CACHE_VERSION ||
    cached.baseHash !== ctx.baseHash ||
    cached.recordingSha1 !== recordingSha1 ||
    cached.mainBase !== mainBase ||
    !Array.isArray(cached.allRanMarks) ||
    !cached.result
  ) {
    return null;
  }
  if (progress?.original !== ctx.originalSha1 || !progress.recordings?.[name]) {
    return null;
  }
  if (ctx.seesInstructions) {
    if (playedJson?.original !== ctx.originalSha1 || !playedJson.recordings?.[name]) {
      return null;
    }
    if (followsData && !playedJson.content?.[name]) {
      return null;
    }
  }
  for (const [key, mark] of cached.allRanMarks) {
    if ((ctx.effectiveMarks.get(key) ?? null) !== mark) return null;
  }
  return { result: cached.result, reportText: cached.reportText ?? null };
}

/**
 * Saves a passing recording's proof result for future selective reuse when it ran
 * no RAM-generated code, no code outside the code map, and matched every frame.
 */
export function saveReusableRecording({ game, mode, name, recordingSha1, mainBase, ctx, allRanKeys, result, reportText }) {
  if (!ctx || !result || !Array.isArray(allRanKeys)) return false;
  if (
    result.matched !== result.frames ||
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
  const cleanResult = { ...result };
  delete cleanResult.played;
  delete cleanResult.allRanKeys;
  const entry = {
    v: CACHE_VERSION,
    baseHash: ctx.baseHash,
    recordingSha1,
    mainBase,
    allRanMarks: allRanKeys.map(k => [k, ctx.effectiveMarks.get(k) ?? null]),
    result: cleanResult,
    reportText: reportText ?? null,
  };
  const file = cachePathOf(game, mode, name);
  mkdirSync(join(CACHE_ROOT, ...game.split('/'), mode), { recursive: true });
  writeFileSync(file, JSON.stringify(entry));
  return true;
}

/**
 * Removes any stale cached entry for a recording that no longer passes.
 */
export function clearReusableRecording(game, mode, name) {
  rmSync(cachePathOf(game, mode, name), { force: true });
}
