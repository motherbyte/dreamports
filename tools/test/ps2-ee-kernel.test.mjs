// What the PlayStation 2's kit answers a game that asks the console's own system for something, as a Dreamport runs it
// (kit/ps2/c/ee-kernel.c, #3024): its semaphores, its interrupts held back while they're off, and what stops the game
// because the kit can't do it yet. The function check answers in its place there, which test:ps2-twin tries. Run by
// `npm run check`, with the file built by itself.

import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { loadClang } from '../lib/clang.mjs';
import { REPO } from '../lib/paths.mjs';

const read = path => readFileSync(join(REPO, path));
const TRY = `
#include "ps2-kit.h"
#define SAYS(name) __attribute__((export_name(#name)))
uint64_t ps2_ee_time(void) { return 1000; }
int32_t sif_dma_stat(uint32_t id) { return (int32_t)id; }
uint32_t sif_set_dma(const sif_transfer *transfers, uint32_t count) { return transfers[count - 1].size; }
void sif_set_dchain(int from_interrupt) { (void)from_interrupt; }
uint32_t sif_get_reg(uint32_t which) { return which + 1; }
void sif_set_reg(uint32_t which, uint32_t value) { (void)which, (void)value; }
void *memset(void *to, int value, unsigned long size) { for (unsigned long i = 0; i < size; i++) ((char *)to)[i] = (char)value; return to; }
static int first, second;
static void one(void) { first++; }
static void other(void) { second++; }
SAYS(power) void power(void) { first = second = 0; ee_kernel_power(); }
SAYS(create) int create(int most, int start) { uint32_t asked[6] = { 0, (uint32_t)most, (uint32_t)start, 0, 0, 7 }; return ee_syscall(64, asked); }
SAYS(ask) int ask(int number, int id) { return ee_syscall(number, id); }
SAYS(count) int count(int id) { uint32_t held[6]; return ee_syscall(71, id, held) < 0 ? -1 : (int)(held[0] + 100 * held[1] + 10000 * held[5]); }
SAYS(raise) void raise(int which) { void (*code)(void) = which ? other : one; if (ee_interrupts_on()) code(); else ee_interrupt_waits(code); }
SAYS(ran) int ran(void) { return first + 100 * second; }
SAYS(off) void off(void) { ee_di(); }
SAYS(on) void on(void) { ee_ei(); }
SAYS(get) uint32_t get(int reg) { return ee_mfc0(reg); }
SAYS(set) void set(int reg, uint32_t value) { ee_mtc0(reg, value); }
SAYS(sizes) int sizes(void) { sif_transfer all[2] = { { 0, 0, 16, 0 }, { 0, 0, 48, 0 } }; return ee_syscall(119, all, 2); }
`;

const { runClang } = await loadClang();
const said = [];
const built = await runClang(
  ['clang', '--target=wasm32', '-std=c11', '-O2', '-ffreestanding', '-nostdlib', '-mbulk-memory', '-Wall', '-Wextra', '-Werror', '-Wl,--no-entry', '-o', 'out.wasm', 'try.c', 'ee-kernel.c'],
  { 'try.c': Buffer.from(TRY), ...Object.fromEntries(['ee-kernel.c', 'ps2.h', 'ps2-kit.h', 'floats.h'].map(name => [name, read(`kit/ps2/c/${name}`)])), 'kit.h': read('kit/c/kit.h'), 'console.h': Buffer.from('#include "kit.h"\n') },
  { stdout: () => {}, stderr: text => { if (text) said.push(Buffer.from(text).toString()); } },
).catch(error => { throw new Error(`${error.message}\n${said.join('')}`); });
const kit = new WebAssembly.Instance(new WebAssembly.Module(built['out.wasm']), {}).exports;
const DELETE = 65, SIGNAL = 66, WAIT = 68, POLL = 69;

test('semaphores are counted, and numbered from 0, the lowest one free first', () => {
  kit.power();
  assert.deepEqual([kit.create(3, 1), kit.create(1, 0)], [0, 1]);
  assert.equal(kit.count(0), 1 + 100 * 3 + 10000 * 7);
  assert.equal(kit.ask(WAIT, 0), 0);
  assert.equal(kit.ask(POLL, 0), -1, 'polling one with nothing left is refused');
  assert.equal(kit.ask(SIGNAL, 0), 0);
  assert.equal(kit.ask(-67, 0), 0, 'and an interrupt\'s own code signals it by the number below zero');
  assert.equal(kit.count(0) % 100, 2);
  assert.equal(kit.ask(DELETE, 0), 0);
  assert.equal(kit.ask(SIGNAL, 0), -1, 'one that\'s gone is refused');
  assert.equal(kit.ask(SIGNAL, 300), -1);
  assert.equal(kit.create(1, 1), 0);
});

test('waiting for what nothing would ever signal stops the game, as does what the kit has no answer for', () => {
  kit.power();
  kit.create(1, 0);
  assert.throws(() => kit.ask(WAIT, 0), WebAssembly.RuntimeError);
  assert.throws(() => kit.ask(32, 0), WebAssembly.RuntimeError);
});

test('an interrupt raised while they\'re off waits until they\'re on, once each', () => {
  kit.power();
  kit.raise(0);
  assert.equal(kit.ran(), 1);
  kit.off();
  assert.equal(kit.get(12) & 0x10000, 0);
  kit.raise(1);
  kit.raise(0);
  kit.raise(1);
  assert.equal(kit.ran(), 1);
  kit.on();
  assert.equal(kit.ran(), 102);
  assert.equal(kit.get(12) & 0x10000, 0x10000);
  // Status written turns them on too
  kit.off();
  kit.raise(0);
  kit.set(12, 0x10001);
  assert.equal(kit.ran(), 103);
});

test('Count goes on from what\'s written, and a transfer\'s structure reaches the SIF', () => {
  kit.power();
  assert.equal(kit.get(9), 1000);
  kit.set(9, 5);
  assert.equal(kit.get(9), 5);
  assert.equal(kit.sizes(), 48);
  assert.equal(kit.ask(122, 4), 5);
});
