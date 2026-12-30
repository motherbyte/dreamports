// Unit tests for Android APK build tooling, ELF64 validation, toolchain discovery, manifest, and Activity bridge.
import assert from 'node:assert/strict';
import { mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import {
  ANDROID_ALLOWED_NEEDED,
  checkAndroidNeededLibs,
  discoverAndroidToolchain,
  makeIconPng,
  parseElf64Info,
  verifyApk,
} from '../../launcher/android/build.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { deflateRawSync } from 'node:zlib';

function makeSyntheticElf64({
  machine = 183,
  pAlign = 16384,
  needed = ['libSDL3.so', 'libm.so', 'libc.so'],
  symbols = ['SDL_main'],
} = {}) {
  const dynstrParts = [Buffer.from([0])];
  const symstrParts = [Buffer.from([0])];
  const neededOffs = needed.map(name => {
    const off = dynstrParts.reduce((s, b) => s + b.length, 0);
    dynstrParts.push(Buffer.from(`${name}\0`, 'utf8'));
    return off;
  });
  const dynstr = Buffer.concat(dynstrParts);
  const symOffs = symbols.map(name => {
    const off = symstrParts.reduce((s, b) => s + b.length, 0);
    symstrParts.push(Buffer.from(`${name}\0`, 'utf8'));
    return off;
  });
  const strtab = Buffer.concat(symstrParts);

  const dynamicEntries = Buffer.alloc((neededOffs.length + 1) * 16);
  neededOffs.forEach((off, idx) => {
    dynamicEntries.writeBigInt64LE(1n, idx * 16);
    dynamicEntries.writeBigUInt64LE(BigInt(off), idx * 16 + 8);
  });

  const dynsymEntries = Buffer.alloc((symOffs.length + 1) * 24);
  symOffs.forEach((off, idx) => {
    const base = (idx + 1) * 24;
    dynsymEntries.writeUInt32LE(off, base);
    dynsymEntries[base + 4] = 1 << 4;
    dynsymEntries.writeUInt16LE(1, base + 6);
  });

  const ehdrSize = 64;
  const phdrOffset = ehdrSize;
  const phdrSize = 56;
  const dynOff = phdrOffset + phdrSize;
  const dynstrOff = dynOff + dynamicEntries.length;
  const dynsymOff = dynstrOff + dynstr.length;
  const strtabOff = dynsymOff + dynsymEntries.length;
  const shOff = strtabOff + strtab.length;
  const total = shOff + 5 * 64;

  const buf = Buffer.alloc(total);
  buf[0] = 0x7f; buf[1] = 0x45; buf[2] = 0x4c; buf[3] = 0x46;
  buf[4] = 2; buf[5] = 1; buf[6] = 1;
  buf.writeUInt16LE(3, 16);
  buf.writeUInt16LE(machine, 18);
  buf.writeUInt32LE(1, 20);
  buf.writeBigUInt64LE(BigInt(phdrOffset), 32);
  buf.writeBigUInt64LE(BigInt(shOff), 40);
  buf.writeUInt16LE(ehdrSize, 52);
  buf.writeUInt16LE(56, 54);
  buf.writeUInt16LE(1, 56);
  buf.writeUInt16LE(64, 58);
  buf.writeUInt16LE(5, 60);

  // PT_LOAD program header
  buf.writeUInt32LE(1, phdrOffset);
  buf.writeBigUInt64LE(BigInt(pAlign), phdrOffset + 48);

  dynamicEntries.copy(buf, dynOff);
  dynstr.copy(buf, dynstrOff);
  dynsymEntries.copy(buf, dynsymOff);
  strtab.copy(buf, strtabOff);

  const writeSh = (idx, type, offset, size, link, entsize) => {
    const o = shOff + idx * 64;
    buf.writeUInt32LE(type, o + 4);
    buf.writeBigUInt64LE(BigInt(offset), o + 24);
    buf.writeBigUInt64LE(BigInt(size), o + 32);
    buf.writeUInt32LE(link, o + 40);
    buf.writeBigUInt64LE(BigInt(entsize), o + 56);
  };
  writeSh(1, 6, dynOff, dynamicEntries.length, 2, 16);
  writeSh(2, 3, dynstrOff, dynstr.length, 0, 0);
  writeSh(3, 11, dynsymOff, dynsymEntries.length, 4, 24);
  writeSh(4, 3, strtabOff, strtab.length, 0, 0);
  return buf;
}

function makeFakeZip(items) {
  const localParts = [];
  const cdParts = [];
  let offset = 0;
  for (const item of items) {
    const nameBuf = Buffer.from(item.name, 'utf8');
    const method = item.store ? 0 : 8;
    const payload = item.store ? item.data : deflateRawSync(item.data);
    const lfh = Buffer.alloc(30);
    lfh.writeUInt32LE(0x04034b50, 0);
    lfh.writeUInt16LE(20, 4);
    lfh.writeUInt16LE(method, 8);
    lfh.writeUInt32LE(payload.length, 18);
    lfh.writeUInt32LE(item.data.length, 22);
    lfh.writeUInt16LE(nameBuf.length, 26);
    localParts.push(lfh, nameBuf, payload);

    const cd = Buffer.alloc(46);
    cd.writeUInt32LE(0x02014b50, 0);
    cd.writeUInt16LE(20, 4);
    cd.writeUInt16LE(20, 6);
    cd.writeUInt16LE(method, 10);
    cd.writeUInt32LE(payload.length, 20);
    cd.writeUInt32LE(item.data.length, 24);
    cd.writeUInt16LE(nameBuf.length, 28);
    cd.writeUInt32LE(offset, 42);
    cdParts.push(cd, nameBuf);
    offset += 30 + nameBuf.length + payload.length;
  }
  const cdBuf = Buffer.concat(cdParts);
  const eocd = Buffer.alloc(22);
  eocd.writeUInt32LE(0x06054b50, 0);
  eocd.writeUInt16LE(items.length, 8);
  eocd.writeUInt16LE(items.length, 10);
  eocd.writeUInt32LE(cdBuf.length, 12);
  eocd.writeUInt32LE(offset, 16);
  return Buffer.concat([...localParts, cdBuf, eocd]);
}

test('Android manifest and Java activity bridge carry required permissions, libraries, cutout mode, and HTTP bridge', () => {
  const manifest = readFileSync(join(REPO, 'launcher', 'android', 'AndroidManifest.xml'), 'utf8');
  assert.match(manifest, /SPDX-License-Identifier:\s*MIT/);
  assert.match(manifest, /android:minSdkVersion="26"/);
  assert.match(manifest, /android:targetSdkVersion="34"/);
  assert.match(manifest, /android\.permission\.INTERNET/);
  assert.match(manifest, /android\.permission\.VIBRATE/);
  assert.match(manifest, /android:extractNativeLibs="true"/);
  assert.match(manifest, /net\.dreamports\.launcher\.DreamportsActivity/);

  const activity = readFileSync(join(REPO, 'launcher', 'android', 'DreamportsActivity.java'), 'utf8');
  assert.match(activity, /SPDX-License-Identifier:\s*MIT/);
  assert.match(activity, /extends SDLActivity/);
  assert.match(activity, /"SDL3",\s*"main"/);
  assert.match(activity, /LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES/);
  assert.match(activity, /setInstanceFollowRedirects\(false\)/);
  assert.match(activity, /public String getNativeLibDir\(\)/);
});

test('ELF64 parser, DT_NEEDED allowlist, toolchain discovery, PNG icon generator, and APK verifier behave cleanly', () => {
  const validElf = makeSyntheticElf64();
  const info = parseElf64Info(validElf);
  assert.equal(info.machineName, 'aarch64');
  assert.equal(info.minLoadAlign, 16384);
  assert.equal(info.loadAlignOk, true);
  assert.deepEqual(info.needed, ['libSDL3.so', 'libm.so', 'libc.so']);
  assert.ok(info.exportedSymbols.has('SDL_main'));
  assert.deepEqual(checkAndroidNeededLibs(info.needed), { ok: true, disallowed: [] });

  assert.equal(ANDROID_ALLOWED_NEEDED.has('libssl.so'), false);
  const badNeeded = checkAndroidNeededLibs(['libSDL3.so', 'libssl.so.3', 'libX11.so.6']);
  assert.equal(badNeeded.ok, false);
  assert.deepEqual(badNeeded.disallowed, ['libssl.so.3', 'libX11.so.6']);

  const badAlign = parseElf64Info(makeSyntheticElf64({ pAlign: 4096 }));
  assert.equal(badAlign.loadAlignOk, false);

  // Toolchain discovery selects newest build-tools & platform & NDK clang cleanly
  const tree = {
    '/sdk/build-tools': ['33.0.1', '35.0.0'],
    '/sdk/platforms': ['android-29', 'android-34'],
    '/sdk/ndk': ['26.1.10909125', '27.2.12479018'],
    '/sdk/ndk/27.2.12479018/toolchains/llvm/prebuilt': ['linux-x86_64'],
  };
  const existing = new Set([
    '/sdk/build-tools',
    '/sdk/platforms',
    '/sdk/build-tools/35.0.0/aapt2',
    '/sdk/build-tools/35.0.0/d8',
    '/sdk/build-tools/35.0.0/zipalign',
    '/sdk/build-tools/35.0.0/apksigner',
    '/sdk/platforms/android-29/android.jar',
    '/sdk/platforms/android-34/android.jar',
    '/sdk/ndk/27.2.12479018/build/cmake/android.toolchain.cmake',
    '/sdk/ndk/27.2.12479018/toolchains/llvm/prebuilt',
    '/sdk/ndk/27.2.12479018/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android26-clang',
    '/sdk/ndk/27.2.12479018/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip',
  ]);
  // Discovery builds paths with path.join, which writes \ on Windows: compare them with /.
  const slashed = p => p.replaceAll('\\', '/');
  const tc = discoverAndroidToolchain(
    { ANDROID_HOME: '/sdk', ANDROID_NDK_LATEST_HOME: '/sdk/ndk/27.2.12479018' },
    {
      abi: 'arm64-v8a',
      existsFn: p => existing.has(slashed(p)),
      readdirFn: p => tree[slashed(p)] ?? [],
    }
  );
  assert.equal(tc.platformApi, 34);
  assert.match(tc.buildToolsDir, /35\.0\.0$/);
  assert.match(tc.clang, /aarch64-linux-android26-clang$/);

  const png = makeIconPng(48);
  assert.deepEqual([...png.subarray(0, 8)], [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);
  assert.equal(png.subarray(12, 16).toString('ascii'), 'IHDR');
  assert.equal(png.readUInt32BE(16), 48);
  assert.equal(png.readUInt32BE(20), 48);
  assert.ok(png.includes(Buffer.from('IEND', 'ascii')));

  // verifyApk accepts well-formed APK and rejects bad PT_LOAD alignment or missing SDL_main
  const work = join(LOCAL, 'tmp', `android-verify-test-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const goodApk = join(work, 'good.apk');
    const sdlElf = makeSyntheticElf64({ needed: ['liblog.so', 'libandroid.so', 'libc.so'], symbols: ['SDL_Init'] });
    const mainElf = makeSyntheticElf64({ needed: ['libSDL3.so', 'libGLESv2.so', 'libc.so'], symbols: ['SDL_main'] });
    const modElf = makeSyntheticElf64({ needed: ['libm.so', 'libc.so'], symbols: ['dp_module_describe'] });

    writeFileSync(goodApk, makeFakeZip([
      { name: 'AndroidManifest.xml', data: Buffer.from('manifest'), store: false },
      { name: 'resources.arsc', data: Buffer.from('arsc'), store: true },
      { name: 'classes.dex', data: Buffer.from('dex'), store: false },
      { name: 'lib/arm64-v8a/libSDL3.so', data: sdlElf, store: true },
      { name: 'lib/arm64-v8a/libmain.so', data: mainElf, store: true },
      { name: 'lib/arm64-v8a/libdp_ghosts_n_goblins.so', data: modElf, store: true },
    ]));
    const rep = verifyApk(goodApk, { abi: 'arm64-v8a', expectedModules: ['ghosts_n_goblins'] });
    assert.equal(rep.libraries['lib/arm64-v8a/libmain.so'].machine, 'aarch64');
    assert.equal(rep.libraries['lib/arm64-v8a/libmain.so'].minLoadAlign, 16384);

    const badApk = join(work, 'bad.apk');
    writeFileSync(badApk, makeFakeZip([
      { name: 'AndroidManifest.xml', data: Buffer.from('manifest'), store: false },
      { name: 'resources.arsc', data: Buffer.from('arsc'), store: true },
      { name: 'classes.dex', data: Buffer.from('dex'), store: false },
      { name: 'lib/arm64-v8a/libSDL3.so', data: sdlElf, store: true },
      { name: 'lib/arm64-v8a/libmain.so', data: makeSyntheticElf64({ pAlign: 4096 }), store: true },
    ]));
    assert.throws(() => verifyApk(badApk, { abi: 'arm64-v8a' }), /16384/);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});
