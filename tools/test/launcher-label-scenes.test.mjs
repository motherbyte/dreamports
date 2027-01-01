// The launcher's label rows against the site's (launcher/label_scenes.c, src/scripts/label-scenes/,
// src/scripts/label-rows.mjs, docs/LABELS.md): every scene, the invitations, the softening and the rows' layout,
// drawn by both and held together byte for byte.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { after, test } from 'node:test';
import { KINDS, NAMES, SCENE_H, drawScene } from '../../src/scripts/label-scenes/index.mjs';
import { INVITES, drawInvite } from '../../src/scripts/label-scenes/invite.mjs';
import { steady } from '../../src/scripts/label-scenes/steady.mjs';
import { PLACE, kindOf, layout, seedOf } from '../../src/scripts/label-rows.mjs';
import { COMPUTER_FLAGS, LAUNCHER_DIR } from '../lib/c.mjs';
import { LOCAL } from '../lib/paths.mjs';

const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
const dir = join(LOCAL, 'tmp', `launcher-label-scenes-${process.pid}`);
const SCREENS = [[1280, 760], [640, 400], [1920, 1080], [375, 812], [2560, 1440], [800, 480]];

function runCompile(args) {
  const res = spawnSync(cc, args, { encoding: 'utf8', maxBuffer: 1 << 24 });
  assert.equal(res.status, 0, `${cc} failed:\n${res.stderr}`);
  assert.equal((res.stderr || '').trim(), '', `unexpected compiler warnings:\n${res.stderr}`);
}

let program = '';
function build() {
  if (program) return program;
  mkdirSync(dir, { recursive: true });
  const out = join(dir, process.platform === 'win32' ? 'test_label_scenes.exe' : 'test_label_scenes');
  runCompile([
    '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', ...COMPUTER_FLAGS,
    '-I', LAUNCHER_DIR,
    '-o', out,
    join(LAUNCHER_DIR, 'test_label_scenes.c'),
    join(LAUNCHER_DIR, 'label_scenes.c'),
    ...(process.platform === 'win32' ? [] : ['-lm']),
  ]);
  program = out;
  return out;
}

after(() => rmSync(dir, { recursive: true, force: true }));

let run = 0;
/**
 * What the launcher draws for each case, in order.
 * @param {{line: string, size: number}[]} cases each one's line and how many bytes it gives
 * @returns {Buffer[]}
 */
function drawn(cases) {
  const exe = build();
  const list = join(dir, `cases-${++run}.txt`);
  const file = join(dir, `out-${run}.bin`);
  writeFileSync(list, cases.map((c) => c.line + '\n').join(''));
  const res = spawnSync(exe, [list, file], { encoding: 'utf8' });
  assert.equal(res.status, 0, `test_label_scenes failed:\n${res.stderr}`);
  const all = readFileSync(file);
  rmSync(list);
  rmSync(file);
  assert.equal(all.length, cases.reduce((sum, c) => sum + c.size, 0), 'the launcher wrote as many bytes as the site draws');
  let at = 0;
  return cases.map((c) => all.subarray(at, (at += c.size)));
}

/** Fails at the first pixel that differs, saying where. */
function same(got, want, width, name) {
  if (Buffer.compare(got, Buffer.from(want.buffer, want.byteOffset, want.byteLength)) === 0) return;
  for (let i = 0; i < want.length; i++) {
    if (got[i] === want[i]) continue;
    const px = Math.floor(i / 4);
    const at = px * 4;
    assert.fail(
      `${name}: pixel ${px % width},${Math.floor(px / width)} is ${[...got.subarray(at, at + 4)]} in the launcher and ${[...want.subarray(at, at + 4)]} on the site`,
    );
  }
  assert.fail(`${name}: the launcher drew ${got.length} bytes and the site ${want.length}`);
}

test('every kind of scene is the site\'s, byte for byte, in the places the rows give it', () => {
  const cases = [];
  // the numbers the rows really use, each with the kind its place shows
  for (let r = 0; r < 16; r++) for (let k = 0; k < 9; k++) cases.push({ width: PLACE, kind: kindOf(r, k), seed: seedOf(r, k) });
  for (let kind = 0; kind < KINDS; kind++) {
    for (const seed of [0, 1, 12345, 987654321, 0xdeadbeef, 0xffffffff]) cases.push({ width: PLACE, kind, seed });
    for (const width of [120, 137, 200]) for (const seed of [2, 77, 20240229, 0x80000000, seedOf(kind, width)]) cases.push({ width, kind, seed });
  }
  const got = drawn(cases.map((c) => ({ line: `scene ${c.width} ${c.kind} ${c.seed}`, size: c.width * SCENE_H * 4 })));
  cases.forEach((c, i) => same(got[i], drawScene(c.width, c.kind, c.seed), c.width, `${NAMES[c.kind]} at ${c.width} wide, seed ${c.seed}`));
});

test('a kind out of range wraps round as the site\'s does', () => {
  const cases = [-1, -31, 30, 61].map((kind) => ({ kind, seed: 4242 }));
  const got = drawn(cases.map((c) => ({ line: `scene ${PLACE} ${c.kind} ${c.seed}`, size: PLACE * SCENE_H * 4 })));
  cases.forEach((c, i) => same(got[i], drawScene(PLACE, c.kind, c.seed), PLACE, `kind ${c.kind}`));
});

test('both invitations are the site\'s, byte for byte', () => {
  const cases = [];
  for (let words = 0; words < INVITES.length; words++) {
    for (const seed of [0, 1, 99, 0xdeadbeef, 0xffffffff]) cases.push({ words, seed });
    for (let r = 0; r < 12; r++) cases.push({ words, seed: seedOf(r, 2 + r) });
  }
  const got = drawn(cases.map((c) => ({ line: `invite ${c.words} ${c.seed}`, size: PLACE * SCENE_H * 4 })));
  cases.forEach((c, i) => same(got[i], drawInvite(INVITES[c.words], c.seed), PLACE, `${INVITES[c.words]}, seed ${c.seed}`));
});

// the same made-up pixels launcher/test_label_scenes.c makes: mostly solid, some clear, some in between
function madeUp(width, height, seed) {
  let s = seed >>> 0;
  const next = () => {
    s ^= s << 13;
    s >>>= 0;
    s ^= s >>> 17;
    s ^= s << 5;
    s >>>= 0;
    return s;
  };
  const px = new Uint8ClampedArray(width * height * 4);
  for (let i = 0; i < width * height; i++) {
    const v = next();
    const kind = next() % 8;
    px[i * 4] = v & 255;
    px[i * 4 + 1] = (v >>> 8) & 255;
    px[i * 4 + 2] = (v >>> 16) & 255;
    px[i * 4 + 3] = kind === 0 ? 0 : kind === 1 ? v >>> 24 : 255;
  }
  return px;
}

test('softening is the site\'s, byte for byte, on clear pixels and seams too', () => {
  const cases = [
    { width: 240, height: 60, seed: 1, seams: [] },
    { width: 240, height: 60, seed: 2, seams: [0, 120] },
    { width: 97, height: 13, seed: 3, seams: [0, 40, 96] },
    { width: 5, height: 1, seed: 4, seams: [3] },
    { width: 1, height: 4, seed: 5, seams: [0] },
    { width: 480, height: 60, seed: 0xdeadbeef, seams: [0, 240, 720] },
  ];
  const got = drawn(cases.map((c) => ({ line: `soften ${c.width} ${c.height} ${c.seed} ${c.seams.join(' ')}`, size: c.width * c.height * 4 })));
  cases.forEach((c, i) => same(got[i], steady(madeUp(c.width, c.height, c.seed), c.width, c.seams), c.width, `made-up pixels ${c.width} x ${c.height}`));
});

// a row as the site's first launcher builds it for a screen of one pixel to a picture's, with no labels showing
function siteRow(row, r) {
  const { places, invite } = row;
  const lefts = places.map((_, k) => places.slice(0, k).reduce((a, b) => a + b, 0));
  const half = lefts[places.length - 1] + places[places.length - 1];
  const all = new Uint8ClampedArray(half * SCENE_H * 4);
  for (let k = 0; k < places.length; k++) {
    const px = invite?.place === k ? drawInvite(invite.words, seedOf(r, k)) : drawScene(places[k], kindOf(r, k), seedOf(r, k));
    for (let y = 0; y < SCENE_H; y++) all.set(px.subarray(y * places[k] * 4, (y + 1) * places[k] * 4), (y * half + lefts[k]) * 4);
  }
  return { half, pixels: steady(all, half, lefts) };
}

for (const [width, height] of SCREENS) {
  test(`every row of a ${width} x ${height} screen is the site's, byte for byte`, () => {
    const plan = layout(width, height, 0, SCENE_H);
    const rows = plan.map((row, r) => siteRow(row, r));
    const got = drawn(rows.map((row, r) => ({ line: `row ${width} ${height} ${r}`, size: row.half * SCENE_H * 4 })));
    rows.forEach((row, r) => same(got[r], row.pixels, row.half, `row ${r} of ${width} x ${height}`));
  });
}

test('the rows are laid out as the site lays them, with their numbers and kinds', () => {
  const cases = [];
  for (const [width, height] of SCREENS) for (const labels of [0, 1, 3, 7, 20, 60]) cases.push({ width, height, labels });
  for (const width of [1, 100, 119, 120, 239, 240, 241, 359, 360, 481]) cases.push({ width, height: 300, labels: 2 });
  const want = cases.map(({ width, height, labels }) => {
    const out = [];
    const plan = layout(width, height, labels, SCENE_H);
    out.push(plan.length);
    plan.forEach((row, r) => {
      out.push(row.places.length, ...row.places, row.places.reduce((a, b) => a + b, 0));
      out.push(row.labels.length, ...row.labels.flatMap((label) => [label.index, label.place]));
      out.push(row.invite ? row.invite.place : -1, row.invite ? INVITES.indexOf(row.invite.words) : -1);
      row.places.forEach((_, k) => out.push(seedOf(r, k) | 0, kindOf(r, k)));
    });
    return out;
  });
  const got = drawn(cases.map((c, i) => ({ line: `layout ${c.width} ${c.height} ${c.labels}`, size: want[i].length * 4 })));
  cases.forEach((c, i) => {
    const numbers = [];
    for (let at = 0; at < got[i].length; at += 4) numbers.push(got[i].readInt32LE(at));
    assert.deepEqual(numbers, want[i], `${c.width} x ${c.height} with ${c.labels} labels`);
  });
});
