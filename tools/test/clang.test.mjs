// What loads the two WebAssembly toolkits the tools build a game's C with, and changes their text as it loads so they
// take less time (#2666): Clang, whose writes are gathered (../lib/clang.mjs), and Binaryen, whose table of functions is
// made with room (../lib/binaryen.mjs). What Clang makes and says has to stay the same, byte for byte, with one run at
// a time and with several.
// Run with: node --test tools/test/clang.test.mjs

import test from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { gathered, loadClang } from '../lib/clang.mjs';
import { withRoom } from '../lib/binaryen.mjs';
import { REPO } from '../lib/paths.mjs';

const LIBRARY = readFileSync(join(REPO, 'node_modules', '@yowasp', 'clang', 'gen', 'bundle.js'), 'utf8');
const WRITE = 'fd_write: exports0["16"],';

test('Clang\'s JavaScript is changed only when every piece to change is in it exactly once', () => {
  assert.ok(gathered(LIBRARY), 'the version package.json pins has them all');
  assert.equal(gathered(LIBRARY.replace(WRITE, '')), null, 'one missing');
  assert.equal(gathered(`${LIBRARY}\n// ${WRITE}`), null, 'one there twice');
});

// a file each of whose functions is a few lines, with a letter of two bytes in it, enough of them for a tree in pieces
const functions = (name, count) => Array.from({ length: count }, (_, i) => `/* ${name} número ${i} */\nint ${name}${i}(int a, int *out) {\n  for (int j = 0; j < a; j++) out[j] = a * ${i} + j;\n  return a > ${i} ? out[0] : -${i};\n}\n`).join('');
const FILES = { 'few.c': functions('few', 3), 'many.c': functions('many', 25), 'wrong.c': `${functions('fine', 2)}int wrong(void) { return missing; }\n` };
const TARGET = ['clang', '--target=wasm32-unknown-unknown', '-O2'];
const RUNS = [
  [...TARGET, '-c', '-o', 'few.o', 'few.c'],
  [...TARGET, '-g', '-c', '-o', 'many.o', 'many.c'],
  [...TARGET, '-fsyntax-only', '-Xclang', '-ast-dump=json', 'few.c'],
  [...TARGET, '-fsyntax-only', '-Xclang', '-ast-dump=json', 'many.c'],
  [...TARGET, '-c', '-o', 'wrong.o', 'wrong.c'],
];

// one run of the compiler, as everything it gives: its output, what it said, the files it left and whether it failed
async function outcome(runClang, args, files) {
  const out = [], said = [];
  let left = {}, failed = false;
  try {
    left = await runClang(args, files, { stdout: bytes => { if (bytes) out.push(Buffer.from(bytes)); }, stderr: bytes => { if (bytes) said.push(Buffer.from(bytes)); } });
  } catch (error) {
    failed = true;
    left = error.files ?? {};
  }
  const { createHash } = await import('node:crypto'), whole = Buffer.concat(out);
  return {
    out: [whole.length, createHash('sha1').update(whole).digest('hex')], said: Buffer.concat(said).toString('utf8'), failed,
    left: Object.keys(left).sort().map(name => [name, createHash('sha1').update(Buffer.from(left[name])).digest('hex')]),
  };
}

test('Clang makes and says the same with its writes gathered, also with several runs at once', async () => {
  // as its package has it, in a program of its own, one run after another
  const plainly = JSON.parse(execFileSync(process.execPath, ['--input-type=module', '-e', `
    import { runClang, runLLVM } from '@yowasp/clang';
    ${outcome}
    await runLLVM(null, {}, { fetchProgress: () => {} });
    const outcomes = [];
    for (const args of ${JSON.stringify(RUNS)}) outcomes.push(await outcome(runClang, args, ${JSON.stringify(FILES)}));
    console.log(JSON.stringify(outcomes));
  `], { cwd: REPO, encoding: 'utf8', maxBuffer: 1 << 26 }));
  assert.ok(plainly[3].out[0] > 1 << 18, `a tree longer than the buffer starts at: ${plainly[3].out[0]} bytes`);
  assert.ok(plainly[4].failed && /missing/.test(plainly[4].said) && !plainly.slice(0, 4).some(run => run.failed || run.said));
  const { runClang, gathers } = await loadClang();
  assert.equal(gathers, true);
  for (const [i, args] of RUNS.entries()) assert.deepEqual(await outcome(runClang, args, FILES), plainly[i], args.at(-1));
  assert.deepEqual(await Promise.all(RUNS.map(args => outcome(runClang, args, FILES))), plainly, 'all at once');
});

test('Binaryen\'s table is made with room only when it\'s in its text exactly once', () => {
  const table = 'JA=[],l=r=>{var G=JA[r];return G||(JA[r]=G=K6.get(r)),G}';
  assert.equal(withRoom(`var ${table};`), `var ${table.replace('[]', 'new Array(32768).fill(null)')};`);
  for (const other of ['var JA=[];', `var ${table},${table};`]) assert.equal(withRoom(other), other);
});
