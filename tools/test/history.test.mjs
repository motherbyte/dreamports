// Where the project's decisions are kept (lib/history.mjs) and how they're searched (help.mjs --history).
// Run with: node --test tools/test/history.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync, spawnSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { LAST_SHARED, decisionsWith, historyProblems, readDecisions } from '../lib/history.mjs';

const REPO = fileURLToPath(new URL('../../', import.meta.url));
const OLD = '# History\n\nWhat this is, up to #9999.\n\n- Since #12 the door is red.\n- Since the same change the Window is blue, until #2999.\n- Since #30 the door opens, as #2999 says again.\n';

/** A folder with a shared file and `files` in docs/history/, for as long as `use` takes. */
function repository(files, use, shared = OLD) {
  const folder = mkdtempSync(join(tmpdir(), 'history-'));
  try {
    for (const [name, text] of Object.entries({ 'docs/HISTORY.md': shared, ...Object.fromEntries(Object.entries(files).map(([name, text]) => [`docs/history/${name}`, text])) })) {
      mkdirSync(dirname(join(folder, name)), { recursive: true });
      writeFileSync(join(folder, name), text);
    }
    return use(folder);
  } finally {
    rmSync(folder, { recursive: true, force: true });
  }
}

test('every new decision here has a file of its own', () => {
  assert.deepEqual(historyProblems(), []);
});

test('decisions come from both places, the newest first', () => {
  repository({ '2800.md': 'Since #2800 the roof is green.\n', '2801-doors.md': 'Since #2801 the door is gone.\n' }, folder => {
    const all = readDecisions(folder);
    assert.deepEqual(all.map(({ file, issue }) => [file, issue]), [['docs/history/2801-doors.md', 2801], ['docs/history/2800.md', 2800], ['docs/HISTORY.md', 30], ['docs/HISTORY.md', 12], ['docs/HISTORY.md', null]]);
    assert.deepEqual(decisionsWith(['DOOR'], all).map(({ issue }) => issue), [2801, 30, 12]);
    assert.deepEqual(decisionsWith(['door', 'red'], all).map(({ text }) => text), ['Since #12 the door is red.']);
    assert.deepEqual(historyProblems(folder), []);
  });
  repository({}, folder => assert.equal(readDecisions(folder).length, 3));
});

test('a new line in the shared file, a file with another name and one with no issue are said', () => {
  const said = repository({ 'doors.md': 'Since #2800 the door is gone.\n', '2801.md': 'The door is gone.\n', '2802.md': '\n', '0a1b2c3d4e.md': 'Since issue 0a1b2c3d4e the door is gone.\n' }, historyProblems, `${OLD}- Since #${LAST_SHARED + 1} the door is new.\n- Since #${LAST_SHARED} it was old.\n`);
  assert.equal(said.length, 3, said.join('\n'));
  assert.match(said.join('\n'), new RegExp(`docs/HISTORY.md has a new line, for #${LAST_SHARED + 1}. Put it in .*docs/history/${LAST_SHARED + 1}.md`));
  assert.match(said.join('\n'), /docs\/history\/2802\.md is empty/);
  assert.match(said.join('\n'), /docs\/history\/doors\.md isn't named after the issue/);
});

test('two decisions written side by side merge with no conflict, as GitHub merges them', () => {
  repository({}, folder => {
    const git = (...args) => execFileSync('git', ['-C', folder, '-c', 'user.name=a', '-c', 'user.email=a@example.com', '-c', 'core.hooksPath=', ...args], { encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }).trim();
    git('init', '-q', '-b', 'main'); git('add', '.'); git('commit', '-qm', 'start');
    for (const issue of ['2800', '2801']) {
      git('switch', '-qc', issue, 'main');
      mkdirSync(join(folder, 'docs/history'), { recursive: true });
      writeFileSync(join(folder, `docs/history/${issue}.md`), `Since #${issue} something is decided.\n`);
      git('add', '.'); git('commit', '-qm', issue);
    }
    const files = git('ls-tree', '-r', '--name-only', git('merge-tree', '--write-tree', '2800', '2801'));
    assert.deepEqual(files.split('\n'), ['docs/HISTORY.md', 'docs/history/2800.md', 'docs/history/2801.md']);
  });
});

test('help --history prints the decisions with the words, and says when there are none', () => {
  const help = (...words) => spawnSync(process.execPath, [join(REPO, 'tools/dp.mjs'), 'help', ...words], { cwd: REPO, encoding: 'utf8' });
  const found = help('--history', '#2772', 'union');
  assert.equal(found.status, 0, found.stderr);
  assert.match(found.stdout, /^docs\/history\/2772\.md:\nSince #2772 /);
  assert.match(help('--history', 'since').stdout, /\d+ older ones have these words too/);
  const none = help('--history', 'zxqzxq');
  assert.deepEqual([none.status, none.stdout], [1, 'No decision has zxqzxq.\n']);
  assert.match(help('--history').stderr, /Say what to look for/);
  assert.match(help('.gitattributes').stdout, /^\d+ decisions? (has|have) these words: npm run dp -- help --history \.gitattributes/);
});
