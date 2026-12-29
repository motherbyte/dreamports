// Auto-discovers and runs unit tests (.github/*/test.mjs and tools/test/*.test.mjs) for npm run check and test:launcher.
import { spawnSync } from 'node:child_process';
import { existsSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { hardwareJobs } from '../lib/at-once.mjs';

const ROOT = fileURLToPath(new URL('../../', import.meta.url));

/** Sorted repository-relative paths of every unit test under .github/ and tools/test/. */
export function unitTests(root = ROOT) {
  const gh = readdirSync(join(root, '.github'), { withFileTypes: true })
    .filter(entry => entry.isDirectory() && existsSync(join(root, '.github', entry.name, 'test.mjs')))
    .map(entry => `.github/${entry.name}/test.mjs`)
    .sort();
  const tools = readdirSync(join(root, 'tools', 'test'), { withFileTypes: true })
    .filter(entry => entry.isFile() && entry.name.endsWith('.test.mjs'))
    .map(entry => `tools/test/${entry.name}`)
    .sort();
  return [...gh, ...tools];
}

/**
 * Whether a unit test path matches a selector: either an exact repository-relative path, or a prefix such as
 * `launcher` or `launcher-module` that matches `tools/test/<prefix>-*.test.mjs` and `tools/test/<prefix>.test.mjs`.
 */
export function matchesUnit(file, name) {
  if (file === name) return true;
  if (name.includes('/') || name.endsWith('.mjs')) return false;
  return file === `tools/test/${name}.test.mjs` || (file.startsWith(`tools/test/${name}-`) && file.endsWith('.test.mjs'));
}

/** Filters unit test paths by `--only` and `--exclude` selectors, failing when any selector matches nothing. */
export function selectUnitTests(all, { only = [], exclude = [] } = {}) {
  for (const [flag, names] of [['--only', only], ['--exclude', exclude]]) {
    for (const name of names) {
      if (!all.some(file => matchesUnit(file, name))) {
        throw new Error(`${flag}=${name} matched no unit test.`);
      }
    }
  }
  const files = all.filter(file =>
    (!only.length || only.some(name => matchesUnit(file, name)))
    && !exclude.some(name => matchesUnit(file, name)),
  );
  if (!files.length) {
    throw new Error('No unit tests left to run after --only and --exclude.');
  }
  return files;
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const rawArgs = process.argv.slice(2);
  const only = [];
  const exclude = [];
  const passArgs = [];
  let hasConcurrency = false;
  for (const arg of rawArgs) {
    if (arg.startsWith('--only=')) {
      const items = arg.slice(7).split(',').map(s => s.trim()).filter(Boolean);
      if (!items.length) {
        console.error('--only= requires at least one test name or prefix.');
        process.exit(1);
      }
      only.push(...items);
      continue;
    }
    if (arg.startsWith('--exclude=')) {
      const items = arg.slice(10).split(',').map(s => s.trim()).filter(Boolean);
      if (!items.length) {
        console.error('--exclude= requires at least one test name or prefix.');
        process.exit(1);
      }
      exclude.push(...items);
      continue;
    }
    if (arg.startsWith('--test-concurrency')) hasConcurrency = true;
    passArgs.push(arg);
  }
  let files;
  try {
    files = selectUnitTests(unitTests(ROOT), { only, exclude });
  } catch (error) {
    console.error(error.message);
    process.exit(1);
  }
  const concurrencyFlag = hasConcurrency
    ? []
    : [`--test-concurrency=${hardwareJobs({ wanted: Math.max(1, files.length), max: 6, bytesEach: 250 * 1024 * 1024 })}`];
  const result = spawnSync(process.execPath, ['--test', '--test-reporter=dot', ...concurrencyFlag, ...passArgs, ...files], {
    cwd: ROOT,
    stdio: 'inherit',
  });
  process.exit(result.status ?? 1);
}
