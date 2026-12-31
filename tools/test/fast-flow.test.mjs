// Unit tests for /dreamport speed optimizations (#2608): local C draft lifter,
// byte-match permuter, call-graph wave planner, cross-game twin reuse,
// reference emulator disk cache, and selective unaffected recording reuse.
// Run with: node --test tools/test/fast-flow.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, utimesSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { loadClang } from '../lib/clang.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { draftC } from '../lib/draft-c.mjs';
import { candidateMutations, extractFunctionSpan, permuteFunction, scoreMatch } from '../lib/permute-c.mjs';
import { callsInBytes, planCallWaves } from '../lib/call-waves.mjs';
import { findReusableTwins } from '../lib/reuse-twins.mjs';
import { runReference } from '../lib/run-reference.mjs';
import { computeBaselineProveContext, computeProveContext, saveReusableRecording, tryReuseRecording } from '../lib/recording-cache.mjs';
import { hardwareJobs } from '../lib/at-once.mjs';
import { wasmReachableHash } from '../lib/wasm-addresses.mjs';
import { shortHash } from '../gba/libraries.mjs';
import { isTwinsHeaderPath, scopedTwinsHeader } from '../lib/twins.mjs';
import { isOnlyThisGame } from '../ready.mjs';
import { openBuild } from '../gba/twin.mjs';
import { hasWasm2c, wasm2c } from '../lib/wasm2c.mjs';
import { buildsQuickly } from '../lib/c.mjs';
import { playsQuickly } from '../lib/dreamport.mjs';

test('draftC lifts GBA Thumb, MIPS delay slots, PowerPC, and NES 6502 into structured C', () => {
  // GBA Thumb with literal pool, I/O register, loop, and unmapped data pointer.
  const gbaText = [
    '08001000:  B510      \tpush {r4, lr}',
    '08001002:  4A05      \tldr r2, =0x03000100',
    '08001004:  4B05      \tldr r3, =0x04000000',
    '08001006:  6814      \tldr r4, [r2, #0]',
    '08001008:  801C      \tstrh r4, [r3]',
    '0800100A:  2100      \tmov r1, #0',
    '0800100C:  3101      \tadd r1, #1',
    '0800100E:  2904      \tcmp r1, #4',
    '08001010:  DBFC      \tblt 0x0800100C',
    '08001012:  F000 F805 \tbl 0x08002020  @ HelperFn',
    '08001016:  BC10      \tpop {r4, pc}',
  ].join('\n');
  const gba = draftC({
    console: 'gba',
    key: '08001000',
    name: 'TestGba',
    address: 0x08001000,
    text: gbaText,
    knownTwins: new Map([[0x08002020, 'HelperFn']]),
  });
  assert.match(gba.code, /\/\*\* TestGba, 0x08001000:/);
  assert.match(gba.code, /gUnknown_03000100/);
  assert.match(gba.code, /\*\(volatile uint16_t \*\)0x04000000u/);
  assert.match(gba.code, /do \{[\s\S]*\} while \(\(int32_t\)r1 < 4\);/);
  assert.match(gba.code, /r0 = HelperFn\(r0, r1, r2, r3\);/);
  assert.equal(gba.missingAddresses.gUnknown_03000100, '03000100');

  // MIPS with branch delay slot that clobbers a register read by the branch.
  const mipsText = [
    '80010000:  3C088002  lui     $t0, 0x8002',
    '80010004:  25080010  addiu   $t0, $t0, 16; 0x80020010',
    '80010008:  10800002  beqz    $a0, 0x80010014',
    '8001000C:  24840001  addiu   $a0, $a0, 1',
    '80010010:  0C004020  jal     0x80010080; sum',
    '80010014:  00000000  nop',
    '80010018:  03E00008  jr      $ra',
    '8001001C:  00801021  move    $v0, $a0',
  ].join('\n');
  const mips = draftC({
    console: 'ps1',
    key: '80010000',
    name: 'TestMips',
    address: 0x80010000,
    text: mipsText,
    codeMapNames: new Map([[0x80010080, 'sum']]),
  });
  assert.match(mips.code, /_cond = \(a0 == 0\);/);
  assert.match(mips.code, /a0 = a0 \+ 1;/);
  assert.match(mips.code, /D_80020010/);
  assert.match(mips.code, /v0 = sum\(a0, a1, a2, a3\);/);
  assert.match(mips.code, /v0 = a0;\s*return v0;/);

  // The registers $a0 to $a3 as the last operand, which look like a 6502's hexadecimal numbers.
  const registers = draftC({
    console: 'ps2',
    key: '00100000',
    name: 'TestRegisters',
    address: 0x00100000,
    text: [
      '00100000:  02042021  addu    $a0, $s0, $a0',
      '00100004:  00852823  subu    $a1, $a0, $a1',
      '00100008:  00A6302A  slt     $a2, $a1, $a2',
      '0010000C:  00C73825  or      $a3, $a2, $a3',
      '00100010:  03E00008  jr      $ra',
      '00100014:  24E200A0  addiu   $v0, $a3, 160',
    ].join('\n'),
  });
  for (const line of ['a0 = s0 + a0;', 'a1 = a0 - a1;', 'a2 = (int32_t)a1 < (int32_t)a2;', 'a3 = a2 | a3;', 'v0 = a3 + 160;']) {
    assert.ok(registers.code.includes(line), line);
  }

  // PowerPC (no delay slots).
  const ppcText = [
    '80003100:  3C808010  lis     r4, 0x8010',
    '80003104:  38840020  addi    r4, r4, 32; 0x80100020',
    '80003108:  2C030000  cmpwi   r3, 0',
    '8000310C:  41820008  beq     0x80003114',
    '80003110:  38630005  addi    r3, r3, 5',
    '80003114:  4E800020  blr',
  ].join('\n');
  const ppc = draftC({
    console: 'gamecube',
    key: '80003100',
    name: 'TestPpc',
    address: 0x80003100,
    text: ppcText,
  });
  assert.match(ppc.code, /D_80100020/);
  assert.match(ppc.code, /if \(\(int32_t\)r3 != 0\) \{/);
  assert.match(ppc.code, /return r3;/);

  // NES 6502.
  const nesText = [
    'C100:  A5 10     LDA $10',
    'C102:  18        CLC',
    'C103:  69 01     ADC #$01',
    'C105:  85 10     STA $10',
    'C107:  20 9C C3  JSR $C39C ; helper',
    'C10A:  60        RTS',
  ].join('\n');
  const nes = draftC({
    console: 'nes',
    key: '00000100',
    name: 'TestNes',
    address: 0xC100,
    text: nesText,
  });
  assert.match(nes.code, /\/\* dp:contract TestNes\(\) \*\//);
  assert.match(nes.code, /ram\[0x10u\]/);
  assert.match(nes.code, /sub_0000C39C\(\);/);
});

test('permuteFunction finds an exact match across semantics-preserving C variations', async () => {
  const source = [
    '/** AddSwap, 0x08001000: sample. */',
    'int AddSwap(int a, int b) {',
    '    int x = a + b;',
    '    int y = 2;',
    '    if (a < b) { x = x + y; } else { x -= y; }',
    '    return x;',
    '}',
  ].join('\n');
  const span = extractFunctionSpan(source, 'AddSwap');
  assert.ok(span);
  const muts = candidateMutations(span.text, span.returnType);
  assert.ok(muts.some(m => m.includes('int x;\n    x = a + b;')), 'should split initialized decl');
  assert.ok(muts.some(m => m.includes('b + a')), 'should flip commutative operands');
  assert.ok(muts.some(m => m.includes('b > a')), 'should invert relational operator');
  assert.ok(muts.some(m => m.includes('if (!(a < b))')), 'should invert if-else');
  assert.ok(muts.some(m => m.includes('x += y;')), 'should toggle compound assignment');

  // Simulate a compiler that only matches when both `b + a` and `x += y;` appear.
  const outcome = await permuteFunction({
    sourceText: source,
    functionName: 'AddSwap',
    baselineScore: scoreMatch({ same: false, differing: 4, longer: 2, first: 4 }),
    maxTries: 64,
    evaluate: async candidate => {
      const hasAddFlip = candidate.includes('b + a');
      const hasCompound = candidate.includes('x += y;');
      if (hasAddFlip && hasCompound) return { same: true, differing: 0, longer: 0, first: -1 };
      if (hasAddFlip) return { same: false, differing: 2, longer: 0, first: 8 };
      return { same: false, differing: 4, longer: 2, first: 4 };
    },
  });
  assert.equal(outcome.matched, true);
  assert.ok(outcome.sourceText.includes('b + a'));
  assert.ok(outcome.sourceText.includes('x += y;'));
});

test('planCallWaves extracts call edges across ISAs, collapses SCC cycles, and orders leaves first', () => {
  // Thumb BL at 0x08001000 -> 0x08001100: offset = 0x100 - 4 = 0xFC.
  const makeThumbBl = (from, to) => {
    const off = to - (from + 4);
    const high = 0xF000 | ((off >> 12) & 0x7FF);
    const low = 0xF800 | ((off >> 1) & 0x7FF);
    const b = Buffer.alloc(4);
    b.writeUInt16LE(high, 0);
    b.writeUInt16LE(low, 2);
    return b;
  };
  const validGba = new Set([0x08001000, 0x08001100, 0x08001200, 0x08001210, 0x08001300]);
  assert.deepEqual([...callsInBytes({ console: 'gba', address: 0x08001000, bytes: makeThumbBl(0x08001000, 0x08001100), validAddresses: validGba })], [0x08001100]);

  // MIPS JAL at 0x80010000 -> 0x80010080.
  const jal = Buffer.alloc(4);
  jal.writeUInt32LE((3 << 26) | (0x00010080 >>> 2), 0);
  assert.deepEqual([...callsInBytes({ console: 'ps1', address: 0x80010000, bytes: jal, validAddresses: new Set([0x80010080]) })], [0x80010080]);

  // PPC BL at 0x80003100 -> 0x80003120 (+0x20).
  const ppcBl = Buffer.alloc(4);
  ppcBl.writeUInt32BE((18 << 26) | 0x20 | 1, 0);
  assert.deepEqual([...callsInBytes({ console: 'gamecube', address: 0x80003100, bytes: ppcBl, validAddresses: new Set([0x80003120]) })], [0x80003120]);

  // NES JSR $C39C.
  const nesJsr = Buffer.from([0x20, 0x9C, 0xC3, 0x60]);
  assert.deepEqual([...callsInBytes({ console: 'nes', address: 0xC100, bytes: nesJsr, validAddresses: new Set([0xC39C]) })], [0xC39C]);

  // Wave graph: leaf (0x08001100), mutual cycle (0x08001200 <-> 0x08001210 -> leaf), caller (0x08001000 -> cycle).
  const funcs = [
    { key: '08001000', address: 0x08001000, size: 4 },
    { key: '08001100', address: 0x08001100, size: 4 },
    { key: '08001200', address: 0x08001200, size: 8 },
    { key: '08001210', address: 0x08001210, size: 4 },
    { key: '08001300', address: 0x08001300, size: 4 },
  ];
  const bytesMap = new Map([
    [0x08001000, makeThumbBl(0x08001000, 0x08001200)],
    [0x08001100, Buffer.from([0x70, 0x47, 0x00, 0x00])],
    [0x08001200, Buffer.concat([makeThumbBl(0x08001200, 0x08001210), makeThumbBl(0x08001204, 0x08001100)])],
    [0x08001210, makeThumbBl(0x08001210, 0x08001200)],
    [0x08001300, Buffer.from([0x70, 0x47, 0x00, 0x00])],
  ]);
  const plan = planCallWaves({
    console: 'gba',
    functions: funcs,
    provenKeys: new Set(['08001300']),
    readBytes: f => bytesMap.get(f.address),
  });
  assert.equal(plan.totalUnproven, 4);
  assert.equal(plan.waves.length, 3);
  assert.deepEqual(plan.waves[0].functions.map(f => f.key), ['08001100']);
  assert.equal(plan.waves[1].cyclic, true);
  assert.deepEqual(plan.waves[1].functions.map(f => f.key), ['08001200', '08001210']);
  assert.deepEqual(plan.waves[2].functions.map(f => f.key), ['08001000']);
});

test('findReusableTwins matches unique masked functions, remaps literal pools, and skips ambiguous/unproven ones', () => {
  const fnA = Buffer.alloc(8);
  fnA.writeUInt16LE(0x4800, 0); // ldr r0, [pc, #0]
  fnA.writeUInt16LE(0x4770, 2); // bx lr
  fnA.writeUInt32LE(0x03001110, 4);

  const fnB = Buffer.from(fnA);
  fnB.writeUInt32LE(0x03002220, 4);

  const stub = Buffer.from([0x70, 0x47]); // bx lr (ambiguous if duplicated)
  const fromMap = new Map([[0x08001000, fnA], [0x08001010, stub], [0x08001020, fnA]]);
  const toMap = new Map([[0x08004000, fnB], [0x08004010, stub], [0x08004012, stub]]);

  const res = findReusableTwins({
    console: 'gba',
    fromFunctions: [
      { key: '08001000', address: 0x08001000, size: 8 },
      { key: '08001010', address: 0x08001010, size: 2 },
      { key: '08001020', address: 0x08001020, size: 8 }, // unproven
    ],
    toFunctions: [
      { key: '08004000', address: 0x08004000, size: 8 },
      { key: '08004010', address: 0x08004010, size: 2 },
      { key: '08004012', address: 0x08004012, size: 2 },
    ],
    fromRead: addr => fromMap.get(addr),
    toRead: addr => toMap.get(addr),
    shortHash,
    provenTwins: new Map([
      ['08001000', { name: 'GetState', kind: 'bytes', comment: '/** GetState, 0x08001000: returns state pointer. */', code: 'void *GetState(void) { return &gState; }' }],
      ['08001010', { name: 'NullStub', kind: 'bytes', comment: '/** NullStub, 0x08001010: noop. */', code: 'void NullStub(void) {}' }],
    ]),
    fromAddresses: new Map([['gState', 0x03001110]]),
    toAddresses: new Map(),
  });

  assert.equal(res.matched.length, 1);
  assert.equal(res.matched[0].toKey, '08004000');
  assert.match(res.matched[0].code, /0x08004000/);
  assert.equal(res.discoveredAddresses.gState, '03002220');
  assert.equal(res.skippedAmbiguous, 1);
});

test('runReference caches validated runs and honors cache:false and DP_NO_REF_CACHE', async () => {
  const dir = join(LOCAL, 'tmp', `ref-cache-test-${process.pid}`);
  rmSync(dir, { recursive: true, force: true });
  mkdirSync(dir, { recursive: true });
  const counterFile = join(dir, 'hits.txt');
  const script = `
    const fs = require('node:fs');
    const counter = ${JSON.stringify(counterFile)};
    const soundPath = process.argv.at(-1);
    const n = fs.existsSync(counter) ? Number(fs.readFileSync(counter, 'utf8')) : 0;
    fs.writeFileSync(counter, String(n + 1));
    const head = Buffer.alloc(12);
    head.writeUInt32LE(0x1234, 0);
    head.writeInt32LE(-1, 4);
    head.writeUInt32LE(0, 8);
    const pix = Buffer.alloc(16, 0x11);
    const snd = Buffer.alloc(12);
    snd.writeUInt32LE(2, 0);
    snd.writeInt16LE(100, 4);
    snd.writeInt16LE(-100, 6);
    snd.writeInt16LE(200, 8);
    snd.writeInt16LE(-200, 10);
    fs.writeFileSync(soundPath, snd);
    process.stdout.write(Buffer.concat([head, pix]), () => process.stderr.write('{"rate":1,"fps":1,"sizes":[]}\\n'));
  `;
  const opts = (extra = {}) => ({
    program: process.execPath,
    args: names => ['-e', script, names.sound],
    width: 4,
    height: 2,
    frames: 1,
    buttons: [0],
    pictures: [0],
    sound: true,
    ...extra,
  });
  try {
    const first = await runReference(opts());
    assert.equal(Number(readFileSync(counterFile, 'utf8')), 1);
    assert.deepEqual([...first.hashes], [0x1234]);
    assert.deepEqual([...first.sound.read(0)], [100, -100, 200, -200]);
    first.sound.close();

    const second = await runReference(opts());
    assert.equal(Number(readFileSync(counterFile, 'utf8')), 1, 'cache hit must not spawn emulator again');
    assert.deepEqual([...second.hashes], [0x1234]);
    assert.deepEqual([...second.sound.read(0)], [100, -100, 200, -200]);
    second.sound.close();

    const bypassParam = await runReference(opts({ cache: false }));
    assert.equal(Number(readFileSync(counterFile, 'utf8')), 2);
    bypassParam.sound.close();

    process.env.DP_NO_REF_CACHE = '1';
    const bypassEnv = await runReference(opts());
    assert.equal(Number(readFileSync(counterFile, 'utf8')), 3);
    bypassEnv.sound.close();
  } finally {
    delete process.env.DP_NO_REF_CACHE;
    rmSync(dir, { recursive: true, force: true });
  }
});

test('a kept play of the original is found from another folder, by what its programs hold, and by no name a run alone has', async () => {
  const root = join(LOCAL, 'tmp', `ref-shared-test-${process.pid}`), outside = mkdtempSync(join(tmpdir(), 'dreamports-copy-'));
  rmSync(root, { recursive: true, force: true });
  const counter = join(root, 'runs.txt'), copy = join(outside, 'game.gba');
  // a program of the tools' own, as each folder has its own copy of, a folder of its files, and a person's copy of a game
  const folderWith = (name, core, system) => {
    const folder = join(root, name);
    mkdirSync(join(folder, 'system'), { recursive: true });
    writeFileSync(join(folder, 'core.cjs'), core);
    writeFileSync(join(folder, 'system', 'bios.bin'), system);
    const when = new Date(Date.now() - 1000 * (1 + readdirSync(root).length));
    utimesSync(join(folder, 'core.cjs'), when, when);
    return folder;
  };
  const core = `const fs = require('node:fs'), counter = ${JSON.stringify(counter)};
    fs.appendFileSync(counter, 'x');
    const head = Buffer.alloc(12);
    head.writeUInt32LE(0x1234, 0);
    head.writeInt32LE(-1, 4);
    process.stdout.write(head, () => process.stderr.write('{"rate":1,"fps":1,"sizes":[]}\\n'));`;
  const runs = () => readFileSync(counter, 'utf8').length;
  let run = 0;
  const play = (folder, extra = {}) => {
    const link = `copy-${++run}.gba`, saves = join(root, 'saves', String(run));
    return runReference({
      program: process.execPath, args: () => [join(folder, 'core.cjs'), link], env: { DP_SYSTEM: join(folder, 'system'), DP_SAVE_FOLDER: saves, ...extra },
      stands: { [link]: copy, [saves]: 'saves' }, width: 4, height: 2, frames: 1, buttons: [0],
    });
  };
  try {
    mkdirSync(root, { recursive: true });
    writeFileSync(copy, 'one copy');
    const first = folderWith('first', core, 'bios'), second = folderWith('second', core, 'bios');
    assert.deepEqual([...(await play(first)).hashes], [0x1234]);
    assert.deepEqual([...(await play(second)).hashes], [0x1234]);
    assert.equal(runs(), 1, 'the same programs in another folder, by another run, play nothing again');
    await play(folderWith('newer', `${core}\n// built again`, 'bios'));
    assert.equal(runs(), 2, 'a program that holds something else plays again');
    await play(folderWith('other-system', core, 'another bios'));
    assert.equal(runs(), 3, 'so does one whose own files hold something else');
    writeFileSync(copy, 'another copy');
    await play(first);
    assert.equal(runs(), 4, 'and another copy of the game');
    await play(first, { DP_STARTS: join(root, 'starts.bin') });
    await play(first, { DP_STARTS: join(root, 'starts.bin') });
    assert.equal(runs(), 6, 'a run that writes a file of its own is never taken from a kept one');
  } finally {
    rmSync(root, { recursive: true, force: true });
    rmSync(outside, { recursive: true, force: true });
  }
});

test('recording-cache reuses unaffected recordings and invalidates on executed or transitive twin edits', () => {
  const game = `_fast-flow-cache-${process.pid}/c`;
  const baseGame = `_fast-flow-cache-${process.pid}`;
  const gRoot = join(LOCAL, '..', 'games', baseGame);
  const cSrc = join(gRoot, 'c', 'src');
  const proofDir = join(gRoot, 'proof');
  const cProofDir = join(gRoot, 'c', 'proof');
  rmSync(gRoot, { recursive: true, force: true });
  mkdirSync(cSrc, { recursive: true });
  mkdirSync(proofDir, { recursive: true });
  mkdirSync(cProofDir, { recursive: true });

  const sha = createHash('sha1').update('fake-rom').digest('hex');
  const original = { console: 'gba', name: 'Test', sha1: sha };
  const codeMap = {
    console: 'gba',
    original: sha,
    functions: [
      { key: '08001000', address: 0x08001000, size: 8, name: 'Caller' },
      { key: '08001100', address: 0x08001100, size: 8, name: 'Callee' },
      { key: '08001200', address: 0x08001200, size: 8, name: 'Unrelated' },
    ],
  };
  const ref = { seesFunctions: true, seesInstructions: true };
  writeFileSync(join(proofDir, 'original.json'), JSON.stringify(original));
  writeFileSync(join(proofDir, 'code-map.json'), JSON.stringify(codeMap));
  writeFileSync(join(cSrc, 'main.c'), 'void Caller(void);\nvoid Callee(void);\nvoid game_step(unsigned int b) { (void)b; Caller(); }\nTWIN_TABLE\n');
  writeFileSync(join(cSrc, 'twins.c'), '/** Caller, 0x08001000: calls callee. */\nvoid Caller(void) { Callee(); }\n/** Callee, 0x08001100: helper. */\nvoid Callee(void) {}\n/** Unrelated, 0x08001200: other. */\nvoid Unrelated(void) {}\n');

  const progress = { original: sha, recordings: { demo: { frames: 10, matched: 10, differs: [], functions: ['08001000', '08001100'] } } };
  const playedJson = { original: sha, recordings: { demo: 'abc' }, content: { demo: 'def' } };
  const cacheDir = join(LOCAL, 'proofs', 'recording-cache', ...game.split('/'));

  try {
    const ctx1 = computeProveContext(game, original, codeMap, ref);
    assert.ok(ctx1);
    const saved = saveReusableRecording({
      game,
      mode: 'browser',
      name: 'demo',
      recordingSha1: 'rec1',
      mainBase: 'base1',
      ctx: ctx1,
      allRanKeys: ['08001000'],
      result: { frames: 10, matched: 10, differs: [], soundDiffers: [], neverInPlay: [], wrong: 0, unreached: [], changed: false, outsideCodeMap: { cartridge: 0, memory: 0 }, functions: ['08001000'] },
      reportText: '{"ok":true}\n',
    });
    assert.equal(saved, true);

    // Adding an #include, forward declaration, and editing Unrelated must STILL hit cache.
    writeFileSync(join(cSrc, 'main.c'), '#include "other.h"\nvoid Caller(void);\nvoid Callee(void);\nvoid Unrelated(void);\nvoid game_step(unsigned int b) { (void)b; Caller(); }\nTWIN_TABLE\n');
    writeFileSync(join(cSrc, 'twins.c'), '/** Caller, 0x08001000: calls callee. */\nvoid Caller(void) { Callee(); }\n/** Callee, 0x08001100: helper. */\nvoid Callee(void) {}\n/** Unrelated, 0x08001200: other. */\nvoid Unrelated(void) { int z = 1; (void)z; }\n');
    const ctx2 = computeProveContext(game, original, codeMap, ref);
    assert.equal(ctx2.baseHash, ctx1.baseHash);
    const hit = tryReuseRecording({ game, mode: 'browser', name: 'demo', recordingSha1: 'rec1', mainBase: 'base1', ctx: ctx2, progress, playedJson, followsData: true });
    assert.ok(hit, 'unrelated twin edit and forward prototype should reuse passing recording');

    // Editing transitively called Callee (even though only Caller was in allRanKeys) must invalidate cache.
    writeFileSync(join(cSrc, 'twins.c'), '/** Caller, 0x08001000: calls callee. */\nvoid Caller(void) { Callee(); }\n/** Callee, 0x08001100: helper. */\nvoid Callee(void) { int changed = 1; (void)changed; }\n/** Unrelated, 0x08001200: other. */\nvoid Unrelated(void) { int z = 1; (void)z; }\n');
    const ctx3 = computeProveContext(game, original, codeMap, ref);
    assert.equal(tryReuseRecording({ game, mode: 'browser', name: 'demo', recordingSha1: 'rec1', mainBase: 'base1', ctx: ctx3, progress, playedJson, followsData: true }), null);

    // Editing non-twin game_step must invalidate baseHash and cache.
    writeFileSync(join(cSrc, 'main.c'), '#include "other.h"\nvoid Caller(void);\nvoid Callee(void);\nvoid game_step(unsigned int b) { (void)b; }\nTWIN_TABLE\n');
    const ctx4 = computeProveContext(game, original, codeMap, ref);
    assert.notEqual(ctx4.baseHash, ctx1.baseHash);
    assert.equal(tryReuseRecording({ game, mode: 'browser', name: 'demo', recordingSha1: 'rec1', mainBase: 'base1', ctx: ctx4, progress, playedJson, followsData: true }), null);
  } finally {
    rmSync(gRoot, { recursive: true, force: true });
    rmSync(cacheDir, { recursive: true, force: true });
  }
});

test('scopedTwinsHeader keeps only referenced macros and falls back for TWIN_TABLE or multi-part pastes (#2652)', () => {
  assert.equal(isTwinsHeaderPath('twins.h'), true);
  assert.equal(isTwinsHeaderPath('.dreamports/c/twins/sonic-advance/c/twins.h'), true);
  assert.equal(isTwinsHeaderPath('games/one/c/src/other.h'), false);

  const makeHeader = extra => [
    '#ifndef DREAMPORTS_TWINS_H',
    '#define DREAMPORTS_TWINS_H',
    '#define ADDRESS_UsedFn 0x08001001u',
    '#define ADDRESS_UnusedFn 0x08002001u',
    extra,
    '#define TWINS(TWIN_OF) TWIN_OF(UsedFn) TWIN_OF(UnusedFn)',
    '#define TWIN_CODE(CODE_OF) CODE_OF(UsedFn, 0x08001000u, 16u)',
    '#endif',
  ].filter(Boolean).join('\n');

  const h1 = makeHeader('');
  const h2 = makeHeader('#define ADDRESS_NewUnrelated 0x08003001u');
  const unitCode = Buffer.from('void f(void) { g = CODE(UsedFn); }\n');
  const s1 = scopedTwinsHeader(Buffer.from(h1), [unitCode]).toString('utf8');
  const s2 = scopedTwinsHeader(Buffer.from(h2), [unitCode]).toString('utf8');
  assert.equal(s1, s2, 'unrelated ADDRESS_* addition must not change scoped cache slice');
  assert.match(s1, /#define ADDRESS_UsedFn 0x08001001u/);
  assert.doesNotMatch(s1, /ADDRESS_UnusedFn/);
  assert.doesNotMatch(s1, /#define TWINS\(/);
  assert.doesNotMatch(s1, /#define TWIN_CODE\(/);

  const hChanged = makeHeader('').replace('0x08001001u', '0x08001011u');
  const sChanged = scopedTwinsHeader(Buffer.from(hChanged), [unitCode]).toString('utf8');
  assert.notEqual(sChanged, s1, 'changing a referenced ADDRESS_* macro must invalidate the slice');

  assert.equal(scopedTwinsHeader(Buffer.from(h2), [Buffer.from('TWIN_TABLE\n')]).toString('utf8'), h2);
  assert.equal(scopedTwinsHeader(Buffer.from(h2), [Buffer.from('#define X(a,b) ADDRESS_##a##b\n')]).toString('utf8'), h2);
});

test('isOnlyThisGame ignores staged merge entries from main and detects outside branch edits (#2652)', () => {
  const cwd = mkdtempSync(join(tmpdir(), 'dp-only-game-'));
  try {
    const git = (...args) => execFileSync('git', args, { cwd, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }).trim();
    const put = (path, text) => {
      mkdirSync(dirname(join(cwd, path)), { recursive: true });
      writeFileSync(join(cwd, path), text);
    };
    git('init', '-q', '-b', 'main');
    git('config', 'user.name', 'Test');
    git('config', 'user.email', '1+test@users.noreply.github.com');
    git('config', 'core.autocrlf', 'false');
    git('config', 'core.hooksPath', '.git/hooks');
    git('config', 'commit.gpgsign', 'false');
    put('docs/STATUS.md', 'base\n');
    put('games/one/c/src/a.c', 'int a(void) { return 0; }\n');
    git('add', '.');
    git('commit', '-qm', 'base');

    git('switch', '-qc', 'work');
    put('games/one/c/src/a.c', 'int a(void) { return 1; }\n');
    git('add', '.');
    git('commit', '-qm', 'branch game change');

    git('switch', '-q', 'main');
    put('docs/STATUS.md', 'updated on main\n');
    git('add', '.');
    git('commit', '-qm', 'main docs update');
    const mainSha = git('rev-parse', 'HEAD');

    git('switch', '-q', 'work');
    git('merge', '-q', '--no-commit', 'main');
    assert.equal(isOnlyThisGame(cwd, 'one/c', mainSha), true);

    put('docs/extra.md', 'outside game\n');
    assert.equal(isOnlyThisGame(cwd, 'one/c', mainSha), false);
    rmSync(join(cwd, 'docs/extra.md'));

    put('games/two/c/src/b.c', 'int b(void) { return 0; }\n');
    assert.equal(isOnlyThisGame(cwd, 'one/c', mainSha), false);
  } finally {
    rmSync(cwd, { recursive: true, force: true });
  }
});

test('openBuild skips full-game sequential fallback when definedIn metadata is provided (#2652)', async () => {
  mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
  const root = mkdtempSync(join(LOCAL, 'tmp', 'twin-link-'));
  try {
    const aPath = join(root, 'a.c');
    const badPath = join(root, 'bad.c');
    writeFileSync(aPath, 'void MissingHelper(void);\n/** Foo, 0x08001000: sample. */\nvoid Foo(void) { MissingHelper(); }\n');
    writeFileSync(badPath, 'THIS IS INVALID C SYNTAX {{{\n');
    const build = openBuild({
      root,
      files: [aPath, badPath],
      definedIn: new Map([['Foo', new Set([aPath])]]),
      restWordsOf: new Map(),
      macroDefFiles: new Set(),
      console: 'gba',
      bytes: false,
    });
    const linked = await build.link({ file: aPath, addressOf: () => null });
    assert.equal(linked.error, undefined, `must not compile unrelated bad.c: ${linked.error}`);
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('hardwareJobs adapts cleanly from low-end laptops to multi-core machines', () => {
  const GB = 1e9;
  assert.equal(hardwareJobs({ cores: 2, load: 0.5, free: 1.2 * GB, total: 4 * GB, max: 6, wanted: 10, asked: undefined, envVar: 'DP_TEST_UNSET_JOBS' }), 1);
  assert.equal(hardwareJobs({ cores: 8, load: 0, free: 0.4 * GB, total: 4 * GB, max: 6, wanted: 10, asked: undefined, envVar: 'DP_TEST_UNSET_JOBS' }), 1);
  assert.equal(hardwareJobs({ cores: 1, load: 0, free: 8 * GB, total: 8 * GB, max: 6, wanted: 10, asked: undefined, envVar: 'DP_TEST_UNSET_JOBS' }), 1);
  assert.equal(hardwareJobs({ cores: 16, load: 1, free: 24 * GB, total: 32 * GB, max: 6, wanted: 20, asked: undefined, envVar: 'DP_TEST_UNSET_JOBS' }), 6);
  assert.equal(hardwareJobs({ cores: 16, load: 1, free: 24 * GB, total: 32 * GB, max: 6, wanted: 3, asked: undefined, envVar: 'DP_TEST_UNSET_JOBS' }), 3);
  assert.equal(hardwareJobs({ cores: 16, load: 1, free: 24 * GB, total: 32 * GB, max: 6, wanted: 20, asked: 2, envVar: 'DP_TEST_UNSET_JOBS' }), 2);
});

test('wasmReachableHash ignores unrelated sibling edits and detects callee, data, address, and indirect-table changes', async () => {
  const { runClang } = await loadClang();
  const linkWasm = async src => {
    const built = await runClang(
      ['clang', '--target=wasm32-unknown-unknown', '-O2', '-nostdlib', '-Wl,--no-entry', '-Wl,--allow-undefined', '-Wl,--emit-relocs', '-Wl,--export=fnA', '-Wl,--export=fnB', '-Wl,--export=fnIndirect', '-o', 'out.wasm', 'mod.c'],
      { 'mod.c': Buffer.from(src, 'utf8') },
      { stdout: () => {}, stderr: () => {} },
    );
    return built['out.wasm'];
  };
  const addrMap = name => (name === 'extVal' ? 0x03000100 : null);
  const codeMap = name => (name === 'tblTarget' ? 0x08001001 : name === 'tblOther' ? 0x08001021 : null);
  const baseSrc = `
    extern int extVal;
    int table[2] = { 1, 2 };
    int helper(int x) { return x + 3; }
    int tblTarget(void) { return 7; }
    int tblOther(void) { return 9; }
    int fnB(int y) { return y * 2; }
    int fnA(int x) { return helper(x) + extVal + table[0]; }
    int fnIndirect(int (*fp)(void)) { return fp(); }
  `;
  const modBase = await linkWasm(baseSrc);
  const hashBaseA = wasmReachableHash(modBase, 'fnA', { addressOf: addrMap, codeOf: codeMap });

  // Editing unrelated sibling fnB and inserting fnD before fnA shifts function indices, yet fnA's hash stays identical.
  const siblingSrc = `
    extern int extVal;
    int table[2] = { 1, 2 };
    int fnD(int z) { return z ^ 0x55; }
    int helper(int x) { return x + 3; }
    int tblTarget(void) { return 7; }
    int tblOther(void) { return 9; }
    int fnB(int y) { return y * 9 + fnD(y); }
    int fnA(int x) { return helper(x) + extVal + table[0]; }
    int fnIndirect(int (*fp)(void)) { return fp(); }
  `;
  const modSibling = await linkWasm(siblingSrc);
  assert.equal(wasmReachableHash(modSibling, 'fnA', { addressOf: addrMap, codeOf: codeMap }), hashBaseA);

  // Editing callee helper must invalidate fnA.
  const modHelper = await linkWasm(baseSrc.replace('x + 3', 'x + 4'));
  assert.notEqual(wasmReachableHash(modHelper, 'fnA', { addressOf: addrMap, codeOf: codeMap }), hashBaseA);

  // Changing resolved external address must invalidate fnA.
  assert.notEqual(wasmReachableHash(modBase, 'fnA', { addressOf: name => (name === 'extVal' ? 0x03000200 : null), codeOf: codeMap }), hashBaseA);

  // Changing referenced global data must invalidate fnA.
  const modData = await linkWasm(baseSrc.replace('{ 1, 2 }', '{ 1, 9 }'));
  assert.notEqual(wasmReachableHash(modData, 'fnA', { addressOf: addrMap, codeOf: codeMap }), hashBaseA);

  // Changing a table-referenced function must invalidate fnIndirect (which uses call_indirect).
  const tblExtra = '\nint (*const gTable[2])(void) = { tblTarget, tblOther };\n__attribute__((used)) int keepTable(int i) { return gTable[i](); }\n';
  const modTableBase = await linkWasm(baseSrc + tblExtra);
  const modTableEdit = await linkWasm(baseSrc.replace('return 7;', 'return 8;') + tblExtra);
  assert.notEqual(
    wasmReachableHash(modTableEdit, 'fnIndirect', { addressOf: addrMap, codeOf: codeMap }),
    wasmReachableHash(modTableBase, 'fnIndirect', { addressOf: addrMap, codeOf: codeMap }),
  );
});

test('permuteFunction handles typedef locals, nested switch blocks, plateau expansion, and parallel unique evalIds', async () => {
  const src = [
    'typedef struct { int a, b; } EggSnake;',
    'typedef struct { int x; } Sprite;',
    'int handle(int state, EggSnake *in, Sprite *sp) {',
    '    switch (state) {',
    '        case 0: {',
    '            EggSnake *boss = in;',
    '            Sprite *s = sp;',
    '            return (u8)(boss->a + s->x);',
    '        }',
    '        default:',
    '            return 0;',
    '    }',
    '}',
  ].join('\n');
  const muts = candidateMutations(extractFunctionSpan(src, 'handle').text, 'int');
  assert.ok(muts.some(m => m.indexOf('Sprite *s = sp;') < m.indexOf('EggSnake *boss = in;')), 'should swap typedef pointer locals inside nested switch block');
  assert.ok(muts.some(m => m.includes('((boss->a + s->x) & 0xFF)')), 'should rewrite (u8) cast to mask');

  const seenIds = new Set();
  const outcome = await permuteFunction({
    sourceText: src,
    functionName: 'handle',
    baselineScore: 20000,
    maxTries: 64,
    concurrency: 4,
    evaluate: async (candidate, evalId) => {
      assert.equal(seenIds.has(evalId), false, 'each parallel evaluation must get a unique evalId');
      seenIds.add(evalId);
      const swapped = candidate.indexOf('Sprite *s = sp;') < candidate.indexOf('EggSnake *boss = in;');
      const masked = candidate.includes('((boss->a + s->x) & 0xFF)');
      if (swapped && masked) return { same: true, differing: 0, longer: 0, first: -1 };
      // Step 1 ties baselineScore (plateau) so step 2 requires plateau expansion.
      if (swapped) return { same: false, differing: 2, longer: 0, first: 0 };
      return { same: false, differing: 3, longer: 0, first: 0 };
    },
  });
  assert.equal(outcome.matched, true);
  assert.ok(seenIds.size >= 2);
});

test('recording-cache reuses unchanged partial recordings across new pure-twin files and invalidates when missing or pre-existing twins change', () => {
  const game = `_fast-flow-partial-${process.pid}/c`;
  const baseGame = `_fast-flow-partial-${process.pid}`;
  const gRoot = join(LOCAL, '..', 'games', baseGame);
  const cSrc = join(gRoot, 'c', 'src');
  const proofDir = join(gRoot, 'proof');
  const cProofDir = join(gRoot, 'c', 'proof');
  rmSync(gRoot, { recursive: true, force: true });
  mkdirSync(cSrc, { recursive: true });
  mkdirSync(proofDir, { recursive: true });
  mkdirSync(cProofDir, { recursive: true });

  const sha = createHash('sha1').update('fake-partial-rom').digest('hex');
  const original = { console: 'gba', name: 'PartialTest', sha1: sha };
  const codeMap = {
    console: 'gba',
    original: sha,
    functions: [
      { key: '08001000', address: 0x08001000, size: 8, name: 'Entry' },
      { key: '08001200', address: 0x08001200, size: 8, name: 'Unrelated' },
      { key: '08001300', address: 0x08001300, size: 8, name: 'MissingZone' },
      { key: '08001400', address: 0x08001400, size: 8, name: 'OtherZone' },
    ],
  };
  const ref = { seesFunctions: true, seesInstructions: true };
  writeFileSync(join(proofDir, 'original.json'), JSON.stringify(original));
  writeFileSync(join(proofDir, 'code-map.json'), JSON.stringify(codeMap));
  writeFileSync(join(cSrc, 'main.c'), 'void Entry(void);\nvoid game_step(unsigned int b) { (void)b; Entry(); }\nTWIN_TABLE\n');
  writeFileSync(join(cSrc, 'twins.c'), '/** Entry, 0x08001000: entry. */\nvoid Entry(void) {}\n/** Unrelated, 0x08001200: other. */\nvoid Unrelated(void) {}\n');

  const progress = { original: sha, recordings: { partial: { frames: 20, matched: 12, differs: [[12, 19]], functions: ['08001000'] } } };
  const playedJson = { original: sha, recordings: { partial: 'abc' }, content: { partial: 'def' } };
  const cacheDir = join(LOCAL, 'proofs', 'recording-cache', ...game.split('/'));
  const reportText = JSON.stringify({ errors: ['The game called 0x08001301, which has no code in it yet.'] });

  try {
    const ctx1 = computeProveContext(game, original, codeMap, ref);
    assert.ok(ctx1);
    const saved = saveReusableRecording({
      game,
      mode: 'browser',
      name: 'partial',
      recordingSha1: 'prec1',
      mainBase: 'pbase1',
      ctx: ctx1,
      allRanKeys: ['08001000'],
      result: { frames: 20, matched: 12, differs: [[12, 19]], soundDiffers: [], neverInPlay: [], wrong: 0, unreached: [], changed: false, outsideCodeMap: { cartridge: 0, memory: 0 }, functions: ['08001000'] },
      reportText,
    });
    assert.equal(saved, true);

    // Adding a brand-new pure-twin file for OtherZone (08001400) must still reuse partial recording.
    writeFileSync(join(cSrc, 'new_zone.c'), '/** OtherZone, 0x08001400: unrelated new zone. */\nvoid OtherZone(void) {}\n');
    const ctx2 = computeProveContext(game, original, codeMap, ref);
    assert.equal(ctx2.baseHash, ctx1.baseHash);
    assert.ok(tryReuseRecording({ game, mode: 'browser', name: 'partial', recordingSha1: 'prec1', mainBase: 'pbase1', ctx: ctx2, progress, playedJson, followsData: true }));

    // Implementing the missing twin (08001300) must invalidate partial recording.
    writeFileSync(join(cSrc, 'missing_zone.c'), '/** MissingZone, 0x08001300: now ported. */\nvoid MissingZone(void) {}\n');
    const ctx3 = computeProveContext(game, original, codeMap, ref);
    assert.equal(tryReuseRecording({ game, mode: 'browser', name: 'partial', recordingSha1: 'prec1', mainBase: 'pbase1', ctx: ctx3, progress, playedJson, followsData: true }), null);

    // Editing a pre-existing twin (Unrelated 08001200) must also invalidate partial recording.
    rmSync(join(cSrc, 'missing_zone.c'), { force: true });
    writeFileSync(join(cSrc, 'twins.c'), '/** Entry, 0x08001000: entry. */\nvoid Entry(void) {}\n/** Unrelated, 0x08001200: other. */\nvoid Unrelated(void) { int v = 1; (void)v; }\n');
    const ctx4 = computeProveContext(game, original, codeMap, ref);
    assert.equal(tryReuseRecording({ game, mode: 'browser', name: 'partial', recordingSha1: 'prec1', mainBase: 'pbase1', ctx: ctx4, progress, playedJson, followsData: true }), null);
    assert.equal(typeof computeBaselineProveContext, 'function');
  } finally {
    rmSync(gRoot, { recursive: true, force: true });
    rmSync(cacheDir, { recursive: true, force: true });
  }
});

test('scopedTwinsHeader keeps only referenced macros and falls back for TWIN_TABLE or multi-part pastes (#2652)', () => {
  assert.equal(isTwinsHeaderPath('twins.h'), true);
  assert.equal(isTwinsHeaderPath('.dreamports/c/twins/sonic-advance/c/twins.h'), true);
  assert.equal(isTwinsHeaderPath('games/one/c/src/other.h'), false);

  const makeHeader = extra => [
    '#ifndef DREAMPORTS_TWINS_H',
    '#define DREAMPORTS_TWINS_H',
    '#define ADDRESS_UsedFn 0x08001001u',
    '#define ADDRESS_UnusedFn 0x08002001u',
    extra,
    '#define TWINS(TWIN_OF) TWIN_OF(UsedFn) TWIN_OF(UnusedFn)',
    '#define TWIN_CODE(CODE_OF) CODE_OF(UsedFn, 0x08001000u, 16u)',
    '#endif',
  ].filter(Boolean).join('\n');

  const h1 = makeHeader('');
  const h2 = makeHeader('#define ADDRESS_NewUnrelated 0x08003001u');
  const unitCode = Buffer.from('void f(void) { g = CODE(UsedFn); }\n');
  const s1 = scopedTwinsHeader(Buffer.from(h1), [unitCode]).toString('utf8');
  const s2 = scopedTwinsHeader(Buffer.from(h2), [unitCode]).toString('utf8');
  assert.equal(s1, s2, 'unrelated ADDRESS_* addition must not change scoped cache slice');
  assert.match(s1, /#define ADDRESS_UsedFn 0x08001001u/);
  assert.doesNotMatch(s1, /ADDRESS_UnusedFn/);
  assert.doesNotMatch(s1, /#define TWINS\(/);
  assert.doesNotMatch(s1, /#define TWIN_CODE\(/);

  const hChanged = makeHeader('').replace('0x08001001u', '0x08001011u');
  const sChanged = scopedTwinsHeader(Buffer.from(hChanged), [unitCode]).toString('utf8');
  assert.notEqual(sChanged, s1, 'changing a referenced ADDRESS_* macro must invalidate the slice');

  assert.equal(scopedTwinsHeader(Buffer.from(h2), [Buffer.from('TWIN_TABLE\n')]).toString('utf8'), h2);
  assert.equal(scopedTwinsHeader(Buffer.from(h2), [Buffer.from('#define X(a,b) ADDRESS_##a##b\n')]).toString('utf8'), h2);
});

test('isOnlyThisGame ignores staged merge entries from main and detects outside branch edits (#2652)', () => {
  const cwd = mkdtempSync(join(tmpdir(), 'dp-only-game-'));
  try {
    const git = (...args) => execFileSync('git', args, { cwd, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }).trim();
    const put = (path, text) => {
      mkdirSync(dirname(join(cwd, path)), { recursive: true });
      writeFileSync(join(cwd, path), text);
    };
    git('init', '-q', '-b', 'main');
    git('config', 'user.name', 'Test');
    git('config', 'user.email', '1+test@users.noreply.github.com');
    git('config', 'core.autocrlf', 'false');
    git('config', 'core.hooksPath', '.git/hooks');
    git('config', 'commit.gpgsign', 'false');
    put('docs/STATUS.md', 'base\n');
    put('games/one/c/src/a.c', 'int a(void) { return 0; }\n');
    git('add', '.');
    git('commit', '-qm', 'base');

    git('switch', '-qc', 'work');
    put('games/one/c/src/a.c', 'int a(void) { return 1; }\n');
    git('add', '.');
    git('commit', '-qm', 'branch game change');

    git('switch', '-q', 'main');
    put('docs/STATUS.md', 'updated on main\n');
    git('add', '.');
    git('commit', '-qm', 'main docs update');
    const mainSha = git('rev-parse', 'HEAD');

    git('switch', '-q', 'work');
    git('merge', '-q', '--no-commit', 'main');
    assert.equal(isOnlyThisGame(cwd, 'one/c', mainSha), true);

    put('docs/extra.md', 'outside game\n');
    assert.equal(isOnlyThisGame(cwd, 'one/c', mainSha), false);
    rmSync(join(cwd, 'docs/extra.md'));

    put('games/two/c/src/b.c', 'int b(void) { return 0; }\n');
    assert.equal(isOnlyThisGame(cwd, 'one/c', mainSha), false);
  } finally {
    rmSync(cwd, { recursive: true, force: true });
  }
});

test('openBuild skips full-game sequential fallback when definedIn metadata is provided (#2652)', async () => {
  mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
  const root = mkdtempSync(join(LOCAL, 'tmp', 'twin-link-'));
  try {
    const aPath = join(root, 'a.c');
    const badPath = join(root, 'bad.c');
    writeFileSync(aPath, 'void MissingHelper(void);\n/** Foo, 0x08001000: sample. */\nvoid Foo(void) { MissingHelper(); }\n');
    writeFileSync(badPath, 'THIS IS INVALID C SYNTAX {{{\n');
    const build = openBuild({
      root,
      files: [aPath, badPath],
      definedIn: new Map([['Foo', new Set([aPath])]]),
      restWordsOf: new Map(),
      macroDefFiles: new Set(),
      console: 'gba',
      bytes: false,
    });
    const linked = await build.link({ file: aPath, addressOf: () => null });
    assert.equal(linked.error, undefined, `must not compile unrelated bad.c: ${linked.error}`);
  } finally {
    rmSync(root, { recursive: true, force: true });
  }
});

test('a quick round plays a recording on its own page only when that page plays it as the game\'s does (#2666)', () => {
  const game = 'test-quick-round', folder = join(REPO, 'games', game, 'c', 'src'), main = join(folder, 'main.c'), page = join(folder, 'main.js');
  rmSync(join(REPO, 'games', game), { recursive: true, force: true });
  try {
    mkdirSync(folder, { recursive: true });
    const version = `${game}/c`, waits = 'void game_step(uint16_t keys) { kit_run(AgbMain); }\n';
    writeFileSync(page, "const params = new URLSearchParams(location.search);\nconst fixes = params.has('fixes');\nconst LAYOUT = { buttons: ['select', 'start'] };\n");
    mkdirSync(join(REPO, 'games', game, 'proof'));
    writeFileSync(join(REPO, 'games', game, 'proof', 'original.json'), '{ "console": "gba" }\n');
    // only a game that waits from inside its own functions, with nothing beside it, is built with no pass for its waits
    for (const [code, quickly] of [[waits, true], ['void game_step(uint16_t keys) { Step(); }\n', false], [`${waits}void beside(void) { kit_run_beside(Sound); }\n`, false], [`${waits}void other(void) { kit_pause(); }\n`, false]]) {
      writeFileSync(main, code);
      assert.equal(buildsQuickly(join(REPO, 'games', game, 'c')), quickly, code);
    }
    // one console's, from nothing saved, with no word of its start read by the game's page rather than its C
    assert.equal(playsQuickly(version, {}), true);
    assert.equal(playsQuickly(version, { start: 'unlocked=8&select=1' }), true);
    assert.equal(playsQuickly(version, { start: 'unlocked=8&fixes=1' }), false);
    assert.equal(playsQuickly(version, { saves: { 'game.save': 'report.sav' } }), false);
    assert.equal(playsQuickly(version, { players: 2, others: [[]] }), false);
    writeFileSync(page, "dreamportsProof.neverInPlay = 'the countdown';\n");
    assert.equal(playsQuickly(version, {}), false);
  } finally {
    rmSync(join(REPO, 'games', game), { recursive: true, force: true });
  }
});

test('wasm2c splits output with numOutputs (#2664)', async t => {
  if (!hasWasm2c()) return t.skip('wasm2c not installed');
  mkdirSync(join(LOCAL, 'tmp'), { recursive: true });
  const dir = mkdtempSync(join(LOCAL, 'tmp', 'w2c-split-'));
  try {
    const mod = join(dir, 'm.wasm');
    writeFileSync(mod, Buffer.from([0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00, 0x05, 0x03, 0x01, 0x00, 0x01, 0x07, 0x0a, 0x01, 0x06, 0x6d, 0x65, 0x6d, 0x6f, 0x72, 0x79, 0x02, 0x00]));
    await wasm2c(mod, join(dir, 'game.c'), undefined, { numOutputs: 2 });
    const files = readdirSync(dir).sort();
    assert.ok(files.includes('game.h'), files);
    assert.ok(files.includes('game-impl.h'), files);
    assert.ok(files.includes('game_0.c'), files);
    assert.ok(files.includes('game_1.c'), files);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
