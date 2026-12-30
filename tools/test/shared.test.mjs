// Tests of how a tool that several folders of work share is installed (../lib/shared.mjs): whole or not at all, and
// never over one that's whole, however many install it at once. npm run check runs them.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { test } from 'node:test';
import { install, makeOnce, oneAtATime } from '../lib/shared.mjs';

const inFolder = async work => {
  const root = mkdtempSync(join(tmpdir(), 'dreamports-shared-'));
  try {
    await work(join(root, 'tool', '1.0'), join(root, 'tool'));
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
};
const left = beside => readdirSync(beside).filter(name => name !== 'turn.db');

test('a tool is there whole or not at all, and one that isn\'t whole is replaced', () => inFolder((folder, beside) => {
  const whole = () => ['a', 'b'].every(name => existsSync(join(folder, name)));
  assert.throws(() => install(folder, whole, making => {
    writeFileSync(join(making, 'a'), 'half');
    throw new Error('stopped');
  }), /stopped/);
  assert.deepEqual(left(beside), []);
  mkdirSync(folder);
  writeFileSync(join(folder, 'a'), 'old');
  install(folder, whole, making => ['a', 'b'].forEach(name => writeFileSync(join(making, name), 'new')));
  assert.deepEqual([left(beside), readFileSync(join(folder, 'a'), 'utf8'), whole()], [['1.0'], 'new', true]);
}));

test('one that became whole while another was being made is kept as it is', () => inFolder((folder, beside) => {
  install(folder, () => existsSync(join(folder, 'a')), making => {
    writeFileSync(join(making, 'a'), 'second');
    // another session ends first
    mkdirSync(folder);
    writeFileSync(join(folder, 'a'), 'first');
  });
  assert.deepEqual([readFileSync(join(folder, 'a'), 'utf8'), left(beside)], ['first', ['1.0']]);
}));

test('of several processes that install at once, all go on and none sees files go missing', () => inFolder(async (folder, beside) => {
  const program = `
    import { existsSync, readFileSync, statSync, writeFileSync } from 'node:fs';
    import { install } from ${JSON.stringify(new URL('../lib/shared.mjs', import.meta.url).href)};
    const folder = process.argv[1], names = Array.from({ length: 40 }, (_, i) => folder + '/' + i);
    install(folder, () => names.every(name => existsSync(name)), making => names.forEach((_, i) => writeFileSync(making + '/' + i, 'x')));
    // from here on it's in use: it has to stay the very same folder
    const { ino } = statSync(folder);
    for (const end = Date.now() + 700; Date.now() < end;) {
      if (statSync(folder).ino !== ino) throw new Error('replaced');
      names.forEach(name => readFileSync(name));
    }`;
  const ended = await Promise.all(Array.from({ length: 6 }, () => new Promise(done => {
    const running = spawn(process.execPath, ['--input-type=module', '-e', program, folder], { stdio: ['ignore', 'ignore', 'pipe'] });
    let said = '';
    running.stderr.setEncoding('utf8').on('data', text => { said += text; });
    running.on('close', status => done(status ? said : 'fine'));
  })));
  assert.deepEqual(ended, Array(6).fill('fine'));
  assert.deepEqual(left(beside), ['1.0']);
}));

test('work that takes a while keeps its turn until it ends, and one that failed gives it back', () => inFolder(async (folder, beside) => {
  mkdirSync(beside, { recursive: true });
  // the first builds it, and the rest, which wait, find it built (#2855)
  const program = `
    import { appendFileSync, existsSync, writeFileSync } from 'node:fs';
    import { setTimeout as later } from 'node:timers/promises';
    import { oneAtATime } from ${JSON.stringify(new URL('../lib/shared.mjs', import.meta.url).href)};
    const beside = process.argv[1], made = beside + '/made';
    await oneAtATime(beside, async () => {
      if (existsSync(made)) return;
      appendFileSync(beside + '/builds', 'x');
      await later(300);
      writeFileSync(made, 'whole');
    });`;
  const ended = await Promise.all(Array.from({ length: 4 }, () => new Promise(done => {
    spawn(process.execPath, ['--input-type=module', '-e', program, beside], { stdio: 'ignore' }).on('close', done);
  })));
  assert.deepEqual([ended, readFileSync(join(beside, 'builds'), 'utf8')], [[0, 0, 0, 0], 'x']);
  await assert.rejects(oneAtATime(beside, async () => { throw new Error('stopped'); }), /stopped/);
  assert.equal(await oneAtATime(beside, async () => 'next', { wait: 100 }), 'next');
}));

test('what several folders need at once is made once, in one process and across them (#2870)', () => inFolder(async (folder, beside) => {
  const program = `
    import { appendFileSync, existsSync, writeFileSync } from 'node:fs';
    import { setTimeout as later } from 'node:timers/promises';
    import { makeOnce } from ${JSON.stringify(new URL('../lib/shared.mjs', import.meta.url).href)};
    const beside = process.argv[1];
    const compiler = name => makeOnce(beside, () => (existsSync(beside + '/' + name) ? name : null), async () => {
      appendFileSync(beside + '/made', name);
      await later(150);
      writeFileSync(beside + '/' + name, 'whole');
    }, { doing: 'making ' + name });
    // two of one folder asked for at once, as a file each of two compilers is built with, never wait for each other for good
    const got = await Promise.all([compiler('a'), compiler('b'), compiler('a')]);
    if (got.join('') !== 'aba') throw new Error(got.join(''));`;
  const ended = await Promise.all(Array.from({ length: 4 }, () => new Promise(done => {
    spawn(process.execPath, ['--input-type=module', '-e', program, beside], { stdio: 'ignore' }).on('close', done);
  })));
  assert.deepEqual([ended, [...readFileSync(join(beside, 'made'), 'utf8')].sort()], [[0, 0, 0, 0], ['a', 'b']]);
  // one that couldn't be made says why, and the next one asked for has its turn
  await assert.rejects(makeOnce(beside, () => null, async () => { throw new Error('stopped'); }, { doing: 'making c' }), /stopped/);
  assert.equal(await makeOnce(beside, () => 'there', () => assert.fail('it was there'), { doing: 'making d' }), 'there');
}));
