// Auto-discovers and runs unit tests (.github/*/test.mjs and tools/test/*.test.mjs) for npm run check.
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

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const rawArgs = process.argv.slice(2);
  const excluded = new Set();
  const passArgs = [];
  let hasConcurrency = false;
  for (const arg of rawArgs) {
    if (arg.startsWith('--exclude=')) {
      for (const item of arg.slice(10).split(',').map(s => s.trim()).filter(Boolean)) excluded.add(item);
      continue;
    }
    if (arg.startsWith('--test-concurrency')) hasConcurrency = true;
    passArgs.push(arg);
  }
  const files = unitTests(ROOT).filter(f => !excluded.has(f));
  const concurrencyFlag = hasConcurrency
    ? []
    : [`--test-concurrency=${hardwareJobs({ wanted: Math.max(1, files.length), max: 6, bytesEach: 250 * 1024 * 1024 })}`];
  const result = spawnSync(process.execPath, ['--test', '--test-reporter=dot', ...concurrencyFlag, ...passArgs, ...files], {
    cwd: ROOT,
    stdio: 'inherit',
  });
  process.exit(result.status ?? 1);
}
