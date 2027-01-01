// Offline Ed25519 release signing tool for Dreamports native game modules and manifests.
// Keeps private keys outside the repository (only .dreamports/tmp/ is permitted for test keys).
//
// SPDX-License-Identifier: MIT

import { createHash, createPrivateKey, createPublicKey, generateKeyPairSync, sign as cryptoSign, verify as cryptoVerify } from 'node:crypto';
import { chmodSync, copyFileSync, existsSync, mkdirSync, readdirSync, readFileSync, statSync, writeFileSync } from 'node:fs';
import { basename, dirname, join, relative, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { leftToDo, proofOf } from '../src/lib/entries.mjs';
import { filesIn } from '../tools/lib/files.mjs';
import { LOCAL, REPO } from '../tools/lib/paths.mjs';
import { progressOf } from '../tools/lib/progress.mjs';
import { keptProofs } from '../tools/lib/proof-pieces.mjs';
import { currentPortMap } from '../tools/portmap.mjs';

const VALID_TARGETS = new Set([
  'linux-x64',
  'linux-arm64',
  'windows-x64',
  'windows-arm64',
  'macos-arm64',
  'macos-x64',
  'android-arm64',
  'android-x64',
]);

function isUnderDir(candidate, root) {
  const rel = relative(resolve(root), resolve(candidate));
  return rel === '' || (!rel.startsWith('..') && !rel.startsWith(sep) && !rel.includes(`..${sep}`));
}

export function assertSafeKeyPath(keyPath) {
  const abs = resolve(keyPath);
  const testTmp = join(LOCAL, 'tmp');
  if (isUnderDir(abs, REPO) && !isUnderDir(abs, testTmp)) {
    throw new Error(`Refusing private key path inside repository: ${abs} (keep release keys outside the repo or in .dreamports/tmp/ for tests).`);
  }
  return abs;
}

export function defaultTargetForExt(filename) {
  if (filename.endsWith('.dll')) return 'windows-x64';
  if (filename.endsWith('.dylib')) return 'macos-arm64';
  return 'linux-x64';
}

export function moduleSigningPayload(moduleBytes, targetTriple, moduleFilename) {
  if (!VALID_TARGETS.has(targetTriple)) {
    throw new Error(`Invalid target triple "${targetTriple}". Expected one of: ${[...VALID_TARGETS].join(', ')}`);
  }
  const digest = createHash('sha512').update(moduleBytes).digest();
  return Buffer.concat([
    Buffer.from('dreamports-module-v1\0', 'utf8'),
    Buffer.from(`${targetTriple}\0`, 'utf8'),
    Buffer.from(`${moduleFilename}\0`, 'utf8'),
    digest,
  ]);
}

export function manifestSigningPayload(manifestBytes) {
  const digest = createHash('sha512').update(manifestBytes).digest();
  return Buffer.concat([
    Buffer.from('dreamports-manifest-v1\0', 'utf8'),
    digest,
  ]);
}

function assertValidLauncherVersion(version) {
  if (typeof version !== 'string' || version.length === 0 || version.length > 31 ||
      !/^[0-9]+\.[0-9]+\.[0-9]+(?:[-+.][0-9A-Za-z.-]+)*$/.test(version)) {
    throw new Error(`Invalid launcher version "${version}". Expected semantic version like 0.1.0 (max 31 chars).`);
  }
}

export function launcherSigningPayload(binBytes, targetTriple, version, filename) {
  if (!VALID_TARGETS.has(targetTriple)) {
    throw new Error(`Invalid target triple "${targetTriple}". Expected one of: ${[...VALID_TARGETS].join(', ')}`);
  }
  assertValidLauncherVersion(version);
  if (!filename || typeof filename !== 'string' || filename.includes('/') || filename.includes('\\')) {
    throw new Error(`Invalid launcher filename "${filename}".`);
  }
  const digest = createHash('sha512').update(binBytes).digest();
  return Buffer.concat([
    Buffer.from('dreamports-launcher-v1\0', 'utf8'),
    Buffer.from(`${targetTriple}\0`, 'utf8'),
    Buffer.from(`${version}\0`, 'utf8'),
    Buffer.from(`${filename}\0`, 'utf8'),
    digest,
  ]);
}

export function keygenOffline(outDir) {
  const safeDir = assertSafeKeyPath(outDir);
  mkdirSync(safeDir, { recursive: true });
  const keyFile = join(safeDir, 'dreamports-release.key');
  const pubFile = join(safeDir, 'dreamports-release.pub');
  assertSafeKeyPath(keyFile);

  const { privateKey, publicKey } = generateKeyPairSync('ed25519');
  const pem = privateKey.export({ format: 'pem', type: 'pkcs8' });
  const rawPub = publicKey.export({ format: 'der', type: 'spki' }).subarray(-32);
  const hexPub = rawPub.toString('hex');

  writeFileSync(keyFile, pem, { mode: 0o600 });
  try {
    chmodSync(keyFile, 0o600);
  } catch {
    // Ignore on filesystems without POSIX modes
  }
  writeFileSync(pubFile, `${hexPub}\n`);
  return { keyFile, pubFile, hexPub, rawPub };
}

function loadPrivateKey(keyPath) {
  const safePath = assertSafeKeyPath(keyPath);
  const pem = readFileSync(safePath, 'utf8');
  return createPrivateKey(pem);
}

export function signModuleFile(modulePath, targetTriple, keyPath) {
  const absMod = resolve(modulePath);
  const bytes = readFileSync(absMod);
  const fname = basename(absMod);
  const key = loadPrivateKey(keyPath);
  const payload = moduleSigningPayload(bytes, targetTriple, fname);
  const sig = cryptoSign(null, payload, key);
  const sigPath = `${absMod}.sig`;
  writeFileSync(sigPath, `${sig.toString('hex')}\n`);
  return { modulePath: absMod, sigPath, sigHex: sig.toString('hex'), payload };
}

export function signLauncherFile(binPath, targetTriple, version, keyPath) {
  const absBin = resolve(binPath);
  const bytes = readFileSync(absBin);
  const fname = basename(absBin);
  const key = loadPrivateKey(keyPath);
  const payload = launcherSigningPayload(bytes, targetTriple, version, fname);
  const sig = cryptoSign(null, payload, key);
  const sigPath = `${absBin}.sig`;
  writeFileSync(sigPath, `${sig.toString('hex')}\n`);
  return { binPath: absBin, sigPath, sigHex: sig.toString('hex'), payload };
}

function readSigBuffer(sigPath) {
  const sigHex = readFileSync(sigPath, 'utf8').trim();
  return /^[0-9a-fA-F]{128}$/.test(sigHex) ? Buffer.from(sigHex, 'hex') : readFileSync(sigPath);
}

function parseEntryFrontmatter(entryPath) {
  if (!existsSync(entryPath)) return {};
  const text = readFileSync(entryPath, 'utf8').replace(/^\uFEFF/, '');
  const m = text.match(/^---\r?\n([\s\S]*?)\r?\n---/);
  if (!m) return {};
  const meta = {};
  for (const line of m[1].split(/\r?\n/)) {
    const kv = line.match(/^([a-zA-Z0-9_]+):\s*(.+)$/);
    if (!kv) continue;
    let val = kv[2].trim();
    if ((val.startsWith('"') && val.endsWith('"')) || (val.startsWith("'") && val.endsWith("'"))) {
      val = val.slice(1, -1);
    }
    if (val === '>' || val === '|') continue;
    meta[kv[1]] = val;
  }
  return meta;
}

function isValidPreviewBytes(buf) {
  if (!Buffer.isBuffer(buf) || buf.length < 16) return null;
  if (buf[0] === 0x89 && buf[1] === 0x50 && buf[2] === 0x4e && buf[3] === 0x47 &&
      buf[4] === 0x0d && buf[5] === 0x0a && buf[6] === 0x1a && buf[7] === 0x0a) {
    return 'png';
  }
  if (buf.subarray(0, 4).toString('ascii') === 'RIFF' &&
      buf.subarray(8, 16).toString('ascii') === 'WEBPVP8L') {
    return 'webp';
  }
  return null;
}

function findRealPreviewFile(gameId, mediaDir, absDir) {
  const candidates = [];
  if (mediaDir) {
    candidates.push(
      join(mediaDir, `${gameId}-dreamport-still.webp`),
      join(mediaDir, `${gameId}-still.webp`),
      join(mediaDir, `${gameId}-dreamport-share.png`),
    );
  }
  candidates.push(
    join(absDir, `${gameId}.webp`),
    join(absDir, `${gameId}.png`),
  );
  for (const p of candidates) {
    if (!existsSync(p) || !statSync(p).isFile()) continue;
    const bytes = readFileSync(p);
    const ext = isValidPreviewBytes(bytes);
    if (ext) return { path: p, ext, bytes };
  }
  return null;
}

function readJsonOptional(filePath) {
  if (!existsSync(filePath) || !statSync(filePath).isFile()) return undefined;
  return JSON.parse(readFileSync(filePath, 'utf8'));
}

function formatSnapshotPart(part) {
  let note = '';
  if (part.proven) {
    if (part.fromStart) note = 'Proven from a start point, not yet from power-on';
  } else if (part.recording && part.frames) {
    const [from, to] = part.frames;
    if (part.difference !== null && part.difference !== undefined) {
      note = `Frames ${from} to ${to} of ${part.recording}, frame ${part.difference} differs`;
    } else if (part.gap !== null && part.gap !== undefined) {
      note = `Frames ${from} to ${to} of ${part.recording}, the Dreamport lacks frames before ${part.gap}`;
    } else if (part.unreached !== null && part.unreached !== undefined) {
      note = `Frames ${from} to ${to} of ${part.recording}, where the original doesn't get to ${part.unreached}`;
    }
  }
  return {
    name: part.name || '',
    recording: part.recording || '',
    note,
    proven: Boolean(part.proven),
    from_frame: part.frames ? part.frames[0] : -1,
    to_frame: part.frames ? part.frames[1] : -1,
  };
}

export function buildProofSnapshot(gameDir, gameId) {
  const sharedProofDir = join(gameDir, 'proof');
  const original = readJsonOptional(join(sharedProofDir, 'original.json'));
  if (!original) return null;

  const map = readJsonOptional(join(sharedProofDir, 'code-map.json'));
  const parts = readJsonOptional(join(sharedProofDir, 'parts.json'));
  const recDir = join(sharedProofDir, 'recordings');
  const recordings = {};
  if (existsSync(recDir)) {
    for (const file of readdirSync(recDir).sort()) {
      if (!file.endsWith('.json')) continue;
      recordings[file.replace(/\.json$/, '')] = readJsonOptional(join(recDir, file));
    }
  }

  const cDir = join(gameDir, 'c', 'proof');
  // a game of this repository's has its port maps made from its code, as the ones it keeps can be behind it
  const ours = resolve(gameDir) === join(REPO, 'games', gameId);
  const portMapOf = (version, dir) => (ours ? currentPortMap(version) : readJsonOptional(join(dir, 'port-map.json')));
  const cPortMap = portMapOf(`${gameId}/c`, cDir), jsPortMap = portMapOf(gameId, sharedProofDir);
  // what its recordings come to, added up from each one's results, as the ones it keeps can be behind them too
  const files = filesIn(gameDir), [cProgress, jsProgress] = ['c/proof', 'proof'].map(own => progressOf(files, { own, shared: 'proof' }));
  const hasC = Boolean(cProgress || cPortMap);
  const hasJs = Boolean(jsProgress || jsPortMap);

  const evalList = [];
  if (hasC || !hasJs) {
    const portMap = cPortMap;
    const progress = cProgress;
    const proofs = keptProofs(files, 'c/proof') ?? undefined;
    const proof = proofOf(`${gameId}/c`, { original, map, progress, portMap, parts, proofs, recordings });
    evalList.push({ language: 'c', label: 'C', portMap, parts, proof });
  }
  if (hasJs) {
    const portMap = jsPortMap;
    const progress = jsProgress;
    const proofs = keptProofs(files, 'proof') ?? undefined;
    const proof = proofOf(gameId, { original, map, progress, portMap, parts, proofs, recordings });
    evalList.push({ language: 'js', label: 'JavaScript', portMap, parts, proof });
  }

  const versions = evalList.map(({ language, label, portMap, parts: hasParts, proof }) => {
    const ported = proof?.ported ? Math.round(proof.ported.percent * 100) : -1;
    const gameplay = proof?.gameplay ? Math.round(proof.gameplay.percent * 100) : -1;
    const outParts = (proof?.gameplay?.parts ?? []).map(formatSnapshotPart);
    return {
      language,
      label,
      ported,
      gameplay,
      has_port_map: Boolean(portMap),
      has_recordings: Boolean(hasParts),
      proven_parts: proof?.gameplay?.proven ?? 0,
      total_parts: proof?.gameplay?.total ?? 0,
      parts: outParts,
    };
  });

  const first = versions[0] || { ported: -1, gameplay: -1, proven_parts: 0, total_parts: 0 };
  const mainEval = evalList[evalList.length - 1];
  const done = Boolean(mainEval?.proof && leftToDo(mainEval.proof).length === 0);

  return {
    version: 1,
    ported: first.ported >= 0 ? first.ported : 0,
    gameplay: first.gameplay,
    proven_parts: first.proven_parts,
    total_parts: first.total_parts,
    done,
    versions,
  };
}

export function signManifestDir({
  modulesDir,
  baseUrl,
  keyPath,
  entriesDir = null,
  mediaDir = null,
  target = null,
  outDir = null,
  launchers = [],
  serial = null,
}) {
  if (serial !== null && serial !== undefined) {
    if (!Number.isSafeInteger(serial) || serial < 1) {
      throw new Error(`Invalid manifest serial "${serial}". Expected a positive integer.`);
    }
  }
  const key = loadPrivateKey(keyPath);
  const pubKey = createPublicKey(key);
  const absDir = resolve(modulesDir);
  const absOut = outDir ? resolve(outDir) : absDir;
  mkdirSync(absOut, { recursive: true });
  const baseClean = baseUrl.replace(/\/+$/, '');
  const absEntries = entriesDir ? resolve(entriesDir) : null;
  let absMedia = mediaDir ? resolve(mediaDir) : null;
  if (!absMedia && absEntries) {
    const fallbackMedia = resolve(absEntries, '..', 'public', 'media');
    if (existsSync(fallbackMedia)) absMedia = fallbackMedia;
  }

  const files = readdirSync(absDir).sort();
  const entries = [];
  for (const name of files) {
    if (!/^[a-z0-9][a-z0-9-]{0,63}\.(so|dylib|dll)$/.test(name)) continue;
    const modPath = join(absDir, name);
    if (!statSync(modPath).isFile()) continue;
    const sigPath = `${modPath}.sig`;
    if (!existsSync(sigPath)) {
      throw new Error(`Module ${name} has no .sig file (${sigPath}). Sign modules before generating the manifest.`);
    }
    const targetTriple = target || defaultTargetForExt(name);
    const modBytes = readFileSync(modPath);
    const sigBuf = readSigBuffer(sigPath);
    const modPayload = moduleSigningPayload(modBytes, targetTriple, name);
    if (!cryptoVerify(null, modPayload, pubKey, sigBuf)) {
      throw new Error(`Signature check failed for ${name} under target "${targetTriple}" with key ${keyPath}.`);
    }

    const gameId = name.replace(/\.(so|dylib|dll)$/, '');
    let meta = {};
    let entrySourcePath = null;
    let gameDir = null;
    if (absEntries) {
      const p1 = join(absEntries, gameId, 'entry.md');
      const p2 = join(absEntries, `${gameId}.entry.md`);
      if (existsSync(p1)) {
        entrySourcePath = p1;
        gameDir = dirname(p1);
        meta = parseEntryFrontmatter(p1);
      } else if (existsSync(p2)) {
        entrySourcePath = p2;
        meta = parseEntryFrontmatter(p2);
      }
    }

    const itemObj = {
      game_id: gameId,
      title: meta.title || gameId,
      platform: meta.platform || '',
      year: meta.year || '',
      developer: meta.developer || '',
      summary: meta.summary || '',
      glow: meta.glow || '',
      target: targetTriple,
      abi_version: 2,
      filename: name,
      url: `${baseClean}/${name}`,
      sig_url: `${baseClean}/${name}.sig`,
      size_bytes: modBytes.length,
      sha256: createHash('sha256').update(modBytes).digest('hex'),
    };

    if (entrySourcePath) {
      const entryFilename = `${gameId}.entry.md`;
      const entryDst = join(absOut, entryFilename);
      if (resolve(entrySourcePath) !== resolve(entryDst)) {
        copyFileSync(entrySourcePath, entryDst);
      }
      const entryBytes = readFileSync(entryDst);
      itemObj.entry_filename = entryFilename;
      itemObj.entry_url = `${baseClean}/${entryFilename}`;
      itemObj.entry_size_bytes = entryBytes.length;
      itemObj.entry_sha256 = createHash('sha256').update(entryBytes).digest('hex');
    }

    const preview = findRealPreviewFile(gameId, absMedia, absDir);
    if (preview) {
      const previewFilename = `${gameId}.${preview.ext}`;
      const previewDst = join(absOut, previewFilename);
      if (resolve(preview.path) !== resolve(previewDst)) {
        copyFileSync(preview.path, previewDst);
      }
      itemObj.preview_filename = previewFilename;
      itemObj.preview_url = `${baseClean}/${previewFilename}`;
      itemObj.preview_size_bytes = preview.bytes.length;
      itemObj.preview_sha256 = createHash('sha256').update(preview.bytes).digest('hex');
    }

    if (gameDir) {
      const snapshot = buildProofSnapshot(gameDir, gameId);
      if (snapshot) {
        const proofFilename = `${gameId}.proof.json`;
        const proofDst = join(absOut, proofFilename);
        const proofText = `${JSON.stringify(snapshot)}\n`;
        writeFileSync(proofDst, proofText);
        const proofBytes = Buffer.from(proofText, 'utf8');
        itemObj.proof_filename = proofFilename;
        itemObj.proof_url = `${baseClean}/${proofFilename}`;
        itemObj.proof_size_bytes = proofBytes.length;
        itemObj.proof_sha256 = createHash('sha256').update(proofBytes).digest('hex');
      }
    }

    entries.push(itemObj);
  }

  const launcherEntries = [];
  for (const item of launchers) {
    const t = item.target || target;
    if (!t || !VALID_TARGETS.has(t)) {
      throw new Error(`Invalid launcher target triple "${t}".`);
    }
    assertValidLauncherVersion(item.version);
    const binPath = resolve(absDir, item.file);
    if (!existsSync(binPath) || !statSync(binPath).isFile()) {
      throw new Error(`Launcher binary not found: ${binPath}`);
    }
    const sigPath = `${binPath}.sig`;
    if (!existsSync(sigPath)) {
      throw new Error(`Launcher ${basename(binPath)} has no .sig file (${sigPath}). Sign launchers before generating the manifest.`);
    }
    const name = basename(binPath);
    const binBytes = readFileSync(binPath);
    const sigBuf = readSigBuffer(sigPath);
    const payload = launcherSigningPayload(binBytes, t, item.version, name);
    if (!cryptoVerify(null, payload, pubKey, sigBuf)) {
      throw new Error(`Signature check failed for launcher ${name} (${item.version}, ${t}) with key ${keyPath}.`);
    }
    launcherEntries.push({
      version: item.version,
      target: t,
      filename: name,
      url: `${baseClean}/${name}`,
      sig_url: `${baseClean}/${name}.sig`,
      size_bytes: binBytes.length,
      sha256: createHash('sha256').update(binBytes).digest('hex'),
    });
  }

  const manifestObj = {
    version: 1,
    ...(serial !== null && serial !== undefined ? { serial } : {}),
    generated_at: new Date().toISOString(),
    modules: entries,
    ...(launcherEntries.length > 0 ? { launchers: launcherEntries } : {}),
  };
  const manifestText = `${JSON.stringify(manifestObj, null, 2)}\n`;
  const manifestPath = join(absOut, 'modules-manifest.json');
  const manifestSigPath = join(absOut, 'modules-manifest.json.sig');
  writeFileSync(manifestPath, manifestText);
  const sig = cryptoSign(null, manifestSigningPayload(Buffer.from(manifestText, 'utf8')), key);
  writeFileSync(manifestSigPath, `${sig.toString('hex')}\n`);
  return { manifestPath, manifestSigPath, entries, launchers: launcherEntries };
}

function usage() {
  console.error([
    'Usage:',
    '  node launcher/sign.mjs --keygen <dir-outside-repo>',
    '  node launcher/sign.mjs --module <file> --target <triple> --key <keyfile>',
    '  node launcher/sign.mjs --launcher <file> --target <triple> --version <ver> --key <keyfile>',
    '  node launcher/sign.mjs --manifest <dir> --base-url <url> --key <keyfile> [--entries-dir <dir>] [--media-dir <dir>] [--target <triple>] [--out <dir>] [--serial <n>] [--include-launcher <target>:<version>:<file>]...',
  ].join('\n'));
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(fileURLToPath(import.meta.url))) {
  const args = process.argv.slice(2);
  const get = (flag) => {
    const idx = args.indexOf(flag);
    return idx >= 0 && idx + 1 < args.length ? args[idx + 1] : null;
  };
  const getAll = (flag) => {
    const out = [];
    for (let i = 0; i + 1 < args.length; i++) {
      if (args[i] === flag) out.push(args[i + 1]);
    }
    return out;
  };
  try {
    const keygenDir = get('--keygen');
    const modPath = get('--module');
    const launcherPath = get('--launcher');
    const manifestDir = get('--manifest');
    if (keygenDir) {
      const res = keygenOffline(keygenDir);
      console.log(`Private key written (mode 0600, keep offline): ${res.keyFile}`);
      console.log(`Public key hex: ${res.hexPub}`);
      console.log(`DP_RELEASE_PUBKEY initializer:\n${[...res.rawPub].map(b => `0x${b.toString(16).padStart(2, '0')}u`).join(', ')}`);
    } else if (modPath) {
      const target = get('--target');
      const key = get('--key');
      if (!target || !key) {
        usage();
        process.exit(2);
      }
      const res = signModuleFile(modPath, target, key);
      console.log(`Signed ${res.modulePath} -> ${res.sigPath}`);
    } else if (launcherPath) {
      const target = get('--target');
      const version = get('--version');
      const key = get('--key');
      if (!target || !version || !key) {
        usage();
        process.exit(2);
      }
      const res = signLauncherFile(launcherPath, target, version, key);
      console.log(`Signed ${res.binPath} (${version}, ${target}) -> ${res.sigPath}`);
    } else if (manifestDir) {
      const baseUrl = get('--base-url');
      const key = get('--key');
      if (!baseUrl || !key) {
        usage();
        process.exit(2);
      }
      const defaultTarget = get('--target');
      const defaultVer = get('--version');
      const launchers = getAll('--include-launcher').map((spec) => {
        const m = /^([a-z0-9]+-[a-z0-9]+):([^:]+):(.+)$/.exec(spec);
        if (m) return { target: m[1], version: m[2], file: m[3] };
        if (!defaultTarget || !defaultVer) {
          throw new Error(`--include-launcher "${spec}" requires <target>:<version>:<file> or --target and --version.`);
        }
        return { target: defaultTarget, version: defaultVer, file: spec };
      });
      const serialArg = get('--serial');
      let serialNum = null;
      if (serialArg !== null) {
        if (!/^[1-9][0-9]*$/.test(serialArg)) {
          throw new Error(`Invalid --serial "${serialArg}". Expected a positive integer.`);
        }
        serialNum = Number(serialArg);
      }
      const res = signManifestDir({
        modulesDir: manifestDir,
        baseUrl,
        keyPath: key,
        entriesDir: get('--entries-dir'),
        mediaDir: get('--media-dir'),
        target: defaultTarget,
        outDir: get('--out'),
        launchers,
        serial: serialNum,
      });
      console.log(`Wrote signed manifest (${res.entries.length} modules, ${res.launchers.length} launchers): ${res.manifestPath}`);
    } else {
      usage();
      process.exit(2);
    }
  } catch (err) {
    console.error(err instanceof Error ? err.message : String(err));
    process.exit(1);
  }
}
