// A game runs in a process of its own: a crash in it leaves the launcher open and the save whole, and nothing else changes.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { buildModule, sdl3Flags } from '../lib/c.mjs';
import { LOCAL } from '../lib/paths.mjs';
import { ext, launcherIn, madeUpKit } from './launcher-shared.mjs';

const CRASH_AT = 30;
const SAVE_SIZE = 4096;

// straight from C, so nothing catches what it does wrong as the runtime does for a game made from WebAssembly
const GAME = `
#include "console.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif
#ifdef AS_IT_OPENS
/* the launcher has the game open first, and the game's own process second */
static __attribute__((constructor)) void open_once(void) {
  FILE *mark = fopen(getenv("OPENED"), "rb");
  if (mark) abort();
  mark = fopen(getenv("OPENED"), "wb");
  if (mark) fclose(mark);
}
#endif
static uint32_t frames, how, held;
static uint8_t *sav;
static volatile uint32_t none, sum;
static __attribute__((noinline)) uint32_t deeper(uint32_t n) {
  volatile uint32_t mine[256];
  if (n + 1u == none) return n;
  mine[n % 256u] = n;
  sum += deeper(n + 1u);
  return mine[(n + sum) % 256u];
}
void game_start(void) {
  frames = 0;
  held = 0;
  how = (uint32_t)kit_start_number("how", 0);
  sav = kit_save(${SAVE_SIZE});
  fprintf(stderr, "game process %d\\n", (int)getpid());
}
void game_step(uint32_t buttons) {
  frames++;
  held = held * 31u + buttons;
  for (int i = 0; i < ${SAVE_SIZE}; i++) sav[i] = (uint8_t)frames;
  kit_save_write();
  if (frames < ${CRASH_AT}u) return;
  if (how == 1u) *(volatile uint32_t *)(uintptr_t)(none + 16u) = 1u;
  if (how == 2u) abort();
  if (how == 3u) sum = deeper(none);
  if (how == 4u) _Exit(7);
  if (how == 5u) __builtin_trap();
  if (how == 6u) for (;;) sum++;
}
void game_draw(void) {
  uint32_t *px = kit_screen(SCREEN_W, SCREEN_H);
  for (int p = 0; p < SCREEN_W * SCREEN_H; p++) px[p] = 0xFF000000u | ((frames * 2654435761u + held + (uint32_t)p) & 0xFFFFFFu);
}
void game_sound(float *left, float *right, int count) {
  for (int i = 0; i < count; i++) {
    left[i] = (float)((frames * 7u + (uint32_t)i) % 100u) / 200.0f;
    right[i] = -left[i];
  }
}
`;

function play(launcher, args, env = {}) {
  return new Promise(done => {
    const child = spawn(launcher, ['--allow-unsigned', '--headless', '--server-url', 'http://127.0.0.1:1', ...args], {
      env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy', ...env }, stdio: ['ignore', 'pipe', 'pipe'], timeout: 120000,
    });
    let out = '', err = '';
    child.stdout.on('data', data => { out += data; });
    child.stderr.on('data', data => { err += data; });
    child.on('close', (status, signal) => done({ status, signal, out, err }));
  });
}

const isRunning = pid => {
  try {
    process.kill(pid, 0);
    return true;
  } catch {
    return false;
  }
};

async function until(what, true_, ms = 60000) {
  const end = Date.now() + ms;
  while (!true_()) {
    assert.ok(Date.now() < end, `waited too long for ${what}`);
    await new Promise(done => setTimeout(done, 20));
  }
}

test('a game that crashes leaves the launcher open and its save whole, and plays the same in either process', async t => {
  if (!sdl3Flags()) return t.skip('SDL3 is not here');
  const work = join(LOCAL, 'tmp', `launcher-apart-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(join(work, 'mods'), { recursive: true });
  mkdirSync(join(work, 'entries', 'crash-test'), { recursive: true });
  try {
    const launcher = launcherIn(work), kit = madeUpKit();
    const gameSrc = join(work, 'crash.c'), copy = join(work, 'main.mu'), mod = join(work, 'mods', `crash-test${ext}`);
    writeFileSync(gameSrc, GAME);
    writeFileSync(copy, Buffer.from([1, 2, 3, 4]));
    const meta = {
      gameId: 'crash-test', title: 'Crash Test', consoleId: 'made-up', consoleName: 'Made-up console', screenWidth: 64, screenHeight: 48,
      frameTicks: 1, frameClock: 50, soundRate: 44100, hasTouch: false, usesDisc: false, buttons: ['A', 'B', 'START', 'UP', 'DOWN', 'LEFT', 'RIGHT'],
      copies: [{ id: 'main', label: 'Main ROM', kind: 'cartridge', required: true, extensions: '.mu', maxBytes: 1024 * 1024, versions: [] }],
      extras: [], hasExtraSet: false,
    };
    const early = join(work, `early${ext}`);
    await buildModule([...kit.launcherHost.direct, gameSrc], mod, { folders: kit.folders, meta });
    await buildModule([...kit.launcherHost.direct, gameSrc], early, { folders: kit.folders, meta, computerFlags: ['-DAS_IT_OPENS'] });
    writeFileSync(join(work, 'entries', 'crash-test', 'entry.md'), '---\ntitle: Crash Test\nplatform: Made-up console\nneeds: ROM\nownCopy:\n  confirm: I own Crash Test\n---\n');

    // the same picture, sound and save, and the same number of saves told, in the launcher's process and in its own
    const buttons = join(work, 'buttons.txt');
    writeFileSync(buttons, Array.from({ length: 120 }, (_, i) => `${(i * 5) % 16}\n`).join(''));
    const both = await Promise.all([[], ['--same-process']].map(async (more, i) => {
      const at = name => join(work, `same-${i}-${name}`);
      const run = await play(launcher, [mod, copy, '--profile', at('prof'), '--save', at('sav'), '--buttons', buttons, '--dump', at('picture'), '--dump-sound', at('sound'), ...more]);
      assert.deepEqual([run.status, run.signal], [0, null], run.err);
      return { files: ['picture', 'sound', 'sav'].map(name => readFileSync(at(name))), out: run.out };
    }));
    assert.ok(both[0].files[0].length > 100 * 64 * 48 * 4 && both[0].files[1].length > 0);
    both[0].files.forEach((bytes, i) => assert.ok(bytes.equals(both[1].files[i]), `the ${['picture', 'sound', 'save'][i]} differs`));
    assert.equal(both[0].out, both[1].out);

    // every way to crash: the launcher says so, keeps the last save made whole, offers what is left, and ends well
    const ways = ['a write outside its memory', 'a stop of its own', 'calls with no end', 'ending the program', 'a trap'];
    await Promise.all(ways.map(async (way, i) => {
      const save = join(work, `crash-${i}.sav`), stopped = join(work, `crash-${i}.stopped`);
      const run = await play(launcher, [mod, copy, '--profile', join(work, `crash-prof-${i}`), '--start-point', `how=${i + 1}`, '--save', save, '--dump-stopped', stopped, '--ui-keys', 'ADA']);
      assert.deepEqual([run.status, run.signal], [0, null], `${way} should leave the launcher open: ${run.err}`);
      assert.match(run.err, /The game crashed \((signal \d+|Windows error 0x[0-9A-F]{8}|it ended with code \d+)\)/, way);
      if (i === 3) assert.match(run.err, /it ended with code 7/);
      assert.match(run.out, new RegExp(`^frames=${CRASH_AT - 1} `, 'm'), way);
      assert.ok(statSync(stopped).size > 0, `${way} opens the stopped view`);
      const kept = readFileSync(save);
      assert.equal(kept.length, SAVE_SIZE, way);
      assert.ok(kept.every(byte => byte === CRASH_AT - 1), `${way}: the save is the last frame's, whole`);
      assert.equal(existsSync(`${save}.tmp`), false, way);
      assert.equal(isRunning(Number(/game process (\d+)/.exec(run.err)[1])), false, way);
    }));

    // and without a process of its own the same crash takes the launcher with it, which is what this is for
    const alone = await play(launcher, [mod, copy, '--same-process', '--profile', join(work, 'alone'), '--start-point', 'how=4', '--dump-stopped', join(work, 'alone.stopped'), '--ui-keys', 'ADA']);
    assert.equal(alone.status, 7, alone.err);
    assert.doesNotMatch(alone.err, /The game crashed/);

    // a crash as the game opens isn't tried again inside the launcher, which says so and ends by itself
    const opened = await play(launcher, [early, copy, '--profile', join(work, 'early')], { OPENED: join(work, 'opened') });
    assert.deepEqual([opened.status, opened.signal], [1, null], opened.err);
    assert.match(opened.err, /The game crashed \((signal \d+|Windows error)/);
    assert.doesNotMatch(opened.err, /inside the launcher|game process/);

    // from the catalog, a crash and Quit go back to the catalog, from where the game starts again
    const again = await play(launcher, [
      '--modules-dir', join(work, 'mods'), '--entries-dir', join(work, 'entries'), '--profile', join(work, 'crash-prof-0'), '--start-point', 'how=1',
      '--dump-stopped', join(work, 'again.stopped'), '--ui-keys', 'APDADAPDADABB',
    ]);
    assert.deepEqual([again.status, again.signal], [0, null], again.err);
    assert.equal(again.err.match(/The game crashed/g)?.length, 2, `the game starts, crashes and starts again: ${again.err}`);

    // however the launcher ends, its game ends too, even one that never answers again where the system can see to it
    for (const how of process.platform === 'darwin' ? [0] : [0, 6]) {
      const save = join(work, `killed-${how}.sav`);
      const child = spawn(launcher, [mod, copy, '--allow-unsigned', '--headless', '--profile', join(work, `killed-prof-${how}`), '--start-point', `how=${how}`, '--save', save, '--frames', '100000000'], {
        env: { ...process.env, SDL_VIDEODRIVER: 'dummy', SDL_AUDIODRIVER: 'dummy' }, stdio: ['ignore', 'ignore', 'pipe'],
      });
      let err = '';
      child.stderr.on('data', data => { err += data; });
      try {
        await until('the game to start', () => /game process \d+/.test(err) && existsSync(save));
        const pid = Number(/game process (\d+)/.exec(err)[1]);
        assert.notEqual(pid, child.pid);
        assert.ok(isRunning(pid));
        child.kill('SIGKILL');
        await until('the game to end', () => !isRunning(pid));
        const kept = readFileSync(save);
        assert.equal(kept.length, SAVE_SIZE);
        assert.ok(kept.every(byte => byte === kept[0]), 'the save is whole');
      } finally {
        child.kill('SIGKILL');
      }
    }
  } finally {
    rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
  }
});
