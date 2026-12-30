// Runs `npm run check` in two phases: static checks concurrently, then unit tests alone so
// CPU-sensitive timing tests never compete with typechecking on small runners:
//   Phase 1 (parallel): astro check --minimumSeverity warning, tsc -p worker, in-process dp --check validations
//   Phase 2 (sequential): unit tests (tools/test/unit.mjs)
// Passing `--skip=notes,portmap` skips specific dp checks already verified by `ready.mjs` in the same run.
// Passing `--joined` runs the dp checks alone, or with `--only=readme` that one of them, which read what two games' files share: `ready --joined` does for a merge
// of two sides that each passed all of it (lib/both-passed.mjs).

import { spawn } from 'node:child_process';
import { existsSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = fileURLToPath(new URL('../', import.meta.url));
const BIN = join(ROOT, 'node_modules', '.bin');

function runProcess(name, command, args) {
  return new Promise(resolve => {
    const child = spawn(command, args, {
      cwd: ROOT,
      stdio: ['ignore', 'pipe', 'pipe'],
      shell: process.platform === 'win32' && !existsSync(command),
    });
    const out = [], err = [];
    child.stdout.on('data', chunk => out.push(chunk));
    child.stderr.on('data', chunk => err.push(chunk));
    child.on('error', error => resolve({ name, status: 1, output: error.message }));
    child.on('close', code => {
      const text = `${Buffer.concat(out).toString('utf8')}${Buffer.concat(err).toString('utf8')}`.trim();
      resolve({ name, status: code ?? 1, output: text });
    });
  });
}

const DP_CHECKS = [
  ['portmap', './portmap.mjs'],
  ['results', './results.mjs'],
  ['proofs', './proofs.mjs'],
  ['libraries', './libraries.mjs'],
  ['readme', './readme.mjs'],
  ['commands', './commands.mjs'],
  ['notes', './notes.mjs'],
  ['kit', './kit.mjs'],
];

async function runDpChecks(skip, only) {
  const lines = [];
  const origLog = console.log;
  const origErr = console.error;
  let failed = null;
  for (const [name, modPath] of DP_CHECKS) {
    if (skip.has(name) || (only && only !== name)) continue;
    const captured = [];
    console.log = (...parts) => captured.push(parts.map(String).join(' '));
    console.error = (...parts) => captured.push(parts.map(String).join(' '));
    try {
      const mod = await import(modPath);
      const status = (await mod.run(['--check'])) ?? 0;
      if (captured.length) lines.push(...captured);
      if (status !== 0) {
        failed = name;
        break;
      }
    } catch (error) {
      if (captured.length) lines.push(...captured);
      lines.push(error.message);
      failed = name;
      break;
    } finally {
      console.log = origLog;
      console.error = origErr;
    }
  }
  return { name: failed ? `dp ${failed} --check` : 'dp checks', status: failed ? 1 : 0, output: lines.join('\n') };
}

function astroBin() {
  const mjs = join(ROOT, 'node_modules', 'astro', 'bin', 'astro.mjs');
  if (existsSync(mjs)) return [process.execPath, [mjs]];
  return [join(BIN, process.platform === 'win32' ? 'astro.cmd' : 'astro'), []];
}

function tscBin() {
  const js = join(ROOT, 'node_modules', 'typescript', 'bin', 'tsc');
  if (existsSync(js)) return [process.execPath, [js]];
  return [join(BIN, process.platform === 'win32' ? 'tsc.cmd' : 'tsc'), []];
}

export async function runCheck(args = process.argv.slice(2)) {
  const skipArg = args.find(a => a.startsWith('--skip='));
  const skip = new Set((skipArg ? skipArg.slice(7).split(',') : []).filter(Boolean));
  const joined = args.includes('--joined'), only = args.find(a => a.startsWith('--only='))?.slice(7) ?? null;
  if (only && !DP_CHECKS.some(([name]) => name === only)) throw new Error(`No check goes by "${only}".`);
  const unitArgs = [];
  for (const arg of args) {
    if (arg.startsWith('--exclude=')) unitArgs.push(arg);
    else if (arg.startsWith('--exclude-test=')) unitArgs.push(`--exclude=${arg.slice(15)}`);
  }
  const [astroCmd, astroPrefix] = astroBin();
  const [tscCmd, tscPrefix] = tscBin();

  const results = await Promise.all([
    ...(joined ? [] : [
      runProcess('astro check', astroCmd, [...astroPrefix, 'check', '--minimumSeverity', 'warning']),
      runProcess('tsc -p worker', tscCmd, [...tscPrefix, '-p', 'worker']),
    ]),
    runDpChecks(skip, only),
  ]);
  if (!joined && results.every(res => res.status === 0)) {
    results.push(await runProcess('unit tests', process.execPath, [join(ROOT, 'tools', 'test', 'unit.mjs'), ...unitArgs]));
  }

  let exit = 0;
  for (const res of results) {
    if (res.status !== 0) {
      exit = 1;
      console.error(`\n[${res.name} failed]`);
      if (res.output) console.error(res.output);
    } else if (res.output) {
      console.log(res.output);
    }
  }
  return exit;
}

if (process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1]) {
  process.exit(await runCheck());
}
