// A module built for Windows imports only files Windows itself has, so the launcher's loader can search only the
// module's folder and System32, never PATH (launcher/loader.c, #2938).
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { buildModule, sharedLibExt } from '../lib/c.mjs';
import { LOCAL } from '../lib/paths.mjs';
import { madeUpKit } from './launcher-shared.mjs';

/** DLL names in a PE file's import table, read from its bytes. */
export function peImportDlls(bytes) {
  const pe = Buffer.from(bytes);
  assert.equal(pe.toString('latin1', 0, 2), 'MZ', 'not a PE file');
  const peOffset = pe.readUInt32LE(0x3c);
  assert.equal(pe.toString('latin1', peOffset, peOffset + 4), 'PE\0\0', 'not a PE file');
  const coff = peOffset + 4;
  const sectionCount = pe.readUInt16LE(coff + 2);
  const optionalSize = pe.readUInt16LE(coff + 16);
  const optional = coff + 20;
  const magic = pe.readUInt16LE(optional);
  assert.ok(magic === 0x10b || magic === 0x20b, `unknown PE optional header magic 0x${magic.toString(16)}`);
  // the import directory is entry 1 of the data directories, after the PE32 or PE32+ fixed fields
  const importRva = pe.readUInt32LE(optional + (magic === 0x20b ? 112 : 96) + 8);
  if (!importRva) return [];
  const sections = [];
  const table = optional + optionalSize;
  for (let i = 0; i < sectionCount; i++) {
    const at = table + i * 40;
    sections.push({
      virtualSize: pe.readUInt32LE(at + 8),
      virtualAddress: pe.readUInt32LE(at + 12),
      rawSize: pe.readUInt32LE(at + 16),
      rawPointer: pe.readUInt32LE(at + 20),
    });
  }
  const offsetOf = rva => {
    for (const section of sections) {
      const span = Math.max(section.virtualSize, section.rawSize);
      if (rva >= section.virtualAddress && rva < section.virtualAddress + span) {
        const at = section.rawPointer + (rva - section.virtualAddress);
        if (at < pe.length) return at;
      }
    }
    return -1;
  };
  const nameAt = at => {
    let end = at;
    while (end < pe.length && pe[end] !== 0) end++;
    return pe.toString('latin1', at, end);
  };
  const names = [];
  const seen = new Set();
  for (let at = offsetOf(importRva); at >= 0 && at + 20 <= pe.length; at += 20) {
    const originalFirstThunk = pe.readUInt32LE(at);
    const nameRva = pe.readUInt32LE(at + 12);
    const firstThunk = pe.readUInt32LE(at + 16);
    if (!originalFirstThunk && !nameRva && !firstThunk) break;
    if (!nameRva) continue;
    const atName = offsetOf(nameRva);
    assert.ok(atName >= 0, 'import DLL name is outside the PE file');
    const name = nameAt(atName);
    if (name && !seen.has(name.toLowerCase())) {
      seen.add(name.toLowerCase());
      names.push(name);
    }
  }
  return names;
}

// files Windows itself ships, which a module may import beside a few more checked against System32 on Windows
const WINDOWS_DLLS = new Set([
  'advapi32.dll', 'bcrypt.dll', 'bcryptprimitives.dll', 'comctl32.dll', 'comdlg32.dll', 'crypt32.dll',
  'dnsapi.dll', 'dwmapi.dll', 'dxgi.dll', 'gdi32.dll', 'gdi32full.dll', 'hid.dll', 'imm32.dll',
  'iphlpapi.dll', 'kernel32.dll', 'kernelbase.dll', 'mpr.dll', 'msacm32.dll', 'msvcrt.dll', 'mswsock.dll',
  'ncrypt.dll', 'netapi32.dll', 'normaliz.dll', 'ntdll.dll', 'ole32.dll', 'oleaut32.dll', 'oledlg.dll',
  'opengl32.dll', 'powrprof.dll', 'psapi.dll', 'rpcrt4.dll', 'secur32.dll', 'setupapi.dll', 'shcore.dll',
  'shell32.dll', 'shlwapi.dll', 'ucrtbase.dll', 'user32.dll', 'userenv.dll', 'uxtheme.dll', 'version.dll',
  'winhttp.dll', 'wininet.dll', 'winmm.dll', 'winspool.drv', 'ws2_32.dll', 'wsock32.dll', 'wtsapi32.dll',
  'xinput1_4.dll',
]);

function windowsHasFile(name) {
  const lower = name.toLowerCase();
  if (WINDOWS_DLLS.has(lower) || /^(api|ext)-ms-win-/.test(lower)) return true;
  return process.platform === 'win32'
    && existsSync(join(process.env.SystemRoot ?? 'C:\\Windows', 'System32', name));
}

function windowsCompiler() {
  const candidates = process.platform === 'win32'
    ? [...new Set([process.env.CC, 'gcc'].filter(Boolean))]
    : ['x86_64-w64-mingw32-gcc', 'x86_64-w64-mingw32-gcc-posix', 'x86_64-w64-mingw32-clang'];
  for (const compiler of candidates) {
    if (spawnSync(compiler, ['--version'], { encoding: 'utf8' }).status === 0) return compiler;
  }
  return null;
}

test('a Windows module imports only files Windows itself has', async t => {
  const compiler = windowsCompiler();
  if (!compiler) {
    t.skip(process.platform === 'win32'
      ? 'no Windows C compiler (gcc) is on this computer'
      : 'no mingw-w64 compiler is on this computer');
    return;
  }
  const work = join(LOCAL, 'tmp', `launcher-win32-imports-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  const previous = process.env.CC;
  try {
    process.env.CC = compiler;
    const kit = madeUpKit();
    const gameSrc = join(work, 'synthetic.c');
    writeFileSync(gameSrc, `
#include "console.h"
#include <stdint.h>

void dp_extra_set(uint32_t index, int32_t enabled) { (void)index; (void)enabled; }
void game_start(void) { (void)kit_save(4); }
void game_step(uint32_t buttons) { (void)buttons; }
void game_draw(void) { uint32_t *px = kit_screen(SCREEN_W, SCREEN_H); if (px) px[0] = 0; }
void game_sound(float *left, float *right, int count) { for (int i = 0; i < count; i++) { left[i] = 0.0f; right[i] = 0.0f; } }
`);
    const meta = {
      gameId: 'synthetic-test',
      title: 'Synthetic Launcher Test',
      consoleId: 'made-up',
      consoleName: 'Made-up console',
      screenWidth: 64,
      screenHeight: 48,
      frameTicks: 1,
      frameClock: 50,
      soundRate: 44100,
      hasTouch: false,
      usesDisc: false,
      buttons: ['A', 'B', 'START', 'UP', 'DOWN', 'LEFT', 'RIGHT'],
      copies: [],
      extras: [],
      hasExtraSet: true,
    };
    const dll = join(work, `synthetic${sharedLibExt('win32')}`);
    await buildModule([...kit.launcherHost.direct, gameSrc], dll, { folders: kit.folders, meta, target: 'win32' });
    const imports = peImportDlls(readFileSync(dll));
    assert.ok(imports.length > 0, 'the module has no imports');
    const foreign = imports.filter(name => !windowsHasFile(name));
    assert.deepEqual(foreign, [], `module imports files Windows does not have: ${foreign.join(', ')}`);
  } finally {
    if (previous === undefined) delete process.env.CC;
    else process.env.CC = previous;
    rmSync(work, { recursive: true, force: true });
  }
});
