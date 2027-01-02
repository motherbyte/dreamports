// Tests for PS Vita, PSP, and Nintendo 3DS per-game builds, C coroutine/FAT32 host layers, and bundle formats.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdirSync, rmSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import {
  buildParamSfo,
  buildPbpBuffer,
  generateHandheldSources,
  makeHandheldIconPng,
  parseParamSfo,
  verify3dsx,
  verifyPbp,
  verifyVpk,
  vitaTitleId,
} from '../../launcher/handhelds/build.mjs';
import { COMPUTER_FLAGS, LAUNCHER_DIR, cKit } from '../lib/c.mjs';
import { LOCAL, REPO } from '../lib/paths.mjs';
import { deflateRawSync } from 'node:zlib';

const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');

function writeSimpleZip(items, outPath) {
  const localParts = [];
  const cdParts = [];
  let offset = 0;
  for (const item of items) {
    const nameBuf = Buffer.from(item.name, 'utf8');
    const payload = deflateRawSync(item.data);
    const lfh = Buffer.alloc(30);
    lfh.writeUInt32LE(0x04034b50, 0);
    lfh.writeUInt16LE(20, 4);
    lfh.writeUInt16LE(8, 8);
    lfh.writeUInt32LE(payload.length, 18);
    lfh.writeUInt32LE(item.data.length, 22);
    lfh.writeUInt16LE(nameBuf.length, 26);
    localParts.push(lfh, nameBuf, payload);

    const cd = Buffer.alloc(46);
    cd.writeUInt32LE(0x02014b50, 0);
    cd.writeUInt16LE(20, 4);
    cd.writeUInt16LE(20, 6);
    cd.writeUInt16LE(8, 10);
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
  writeFileSync(outPath, Buffer.concat([...localParts, cdBuf, eocd]));
}

test('Vita, PSP, and 3DS hosts compile cleanly with desktop mock SDKs and pass 60-frame gameplay/audio/save/trophy checks', () => {
  const work = join(LOCAL, 'tmp', `launcher-handhelds-c-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const outBin = join(work, process.platform === 'win32' ? 'test_handhelds.exe' : 'test_handhelds');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    const strictSources = [
      join(LAUNCHER_DIR, 'test_handhelds.c'),
      join(LAUNCHER_DIR, 'handhelds', 'handheld_core.c'),
      join(LAUNCHER_DIR, 'handhelds', 'mock_sdk', 'dp_mock_handheld.c'),
      join(LAUNCHER_DIR, 'host', 'vita.c'),
      join(LAUNCHER_DIR, 'host', 'psp.c'),
      join(LAUNCHER_DIR, 'host', '3ds.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'theme.c'),
    ];
    const kitSources = [
      join(REPO, 'kit', 'c', 'kit.c'),
      join(REPO, 'kit', 'c', 'pause.c'),
      join(REPO, 'kit', 'c', 'host.c'),
      join(REPO, 'kit', 'gba', 'c', 'gba.c'),
      join(REPO, 'kit', 'gba', 'c', 'video.c'),
      join(REPO, 'kit', 'gba', 'c', 'apu.c'),
      join(REPO, 'kit', 'gba', 'c', 'm4a.c'),
      join(REPO, 'kit', 'gba', 'c', 'sound.c'),
      join(REPO, 'kit', 'gba', 'c', 'memory.c'),
      join(REPO, 'kit', 'gba', 'c', 'clock.c'),
      join(REPO, 'kit', 'gba', 'c', 'stack.c'),
      join(REPO, 'kit', 'gba', 'c', 'link.c'),
    ];
    const includes = [
      '-I', LAUNCHER_DIR,
      '-I', join(LAUNCHER_DIR, 'handhelds', 'mock_sdk'),
      '-I', join(LAUNCHER_DIR, 'handhelds', 'mock_sdk', 'vita'),
      '-I', join(LAUNCHER_DIR, 'handhelds', 'mock_sdk', 'psp'),
      '-I', join(LAUNCHER_DIR, 'handhelds', 'mock_sdk', '3ds'),
      '-I', join(REPO, 'kit', 'c'),
      '-I', join(REPO, 'kit', 'gba', 'c'),
    ];
    const consoleDefines = ['-DDP_HH_CONSOLE_GBA=1', '-DDP_HH_CONSOLE_ID=gba', '-DDP_HH_EXT=gba'];

    const objs = [];
    for (let i = 0; i < strictSources.length; i++) {
      const obj = join(work, `strict_${i}.o`);
      objs.push(obj);
      const res = spawnSync(cc, [
        '-std=c11', '-O2', ...COMPUTER_FLAGS,
        '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
        ...stackFlag,
        ...consoleDefines,
        '-DDP_HANDHELD_MOCK', '-DDP_TEST_FAT32_SWAP',
        ...includes, '-c', strictSources[i], '-o', obj,
      ], { encoding: 'utf8', maxBuffer: 1 << 24 });
      assert.equal(res.status, 0, `${cc} failed compiling ${strictSources[i]}:\n${res.stderr}`);
      assert.equal((res.stderr || '').trim(), '', `warnings compiling ${strictSources[i]}:\n${res.stderr}`);
    }
    for (let i = 0; i < kitSources.length; i++) {
      const obj = join(work, `kit_${i}.o`);
      objs.push(obj);
      const res = spawnSync(cc, [
        '-std=c11', '-O2', '-fwrapv', ...COMPUTER_FLAGS,
        '-Wall', '-Wextra', '-Wno-unused-parameter',
        '-DDP_TEST_FAT32_SWAP',
        ...includes, '-c', kitSources[i], '-o', obj,
      ], { encoding: 'utf8', maxBuffer: 1 << 24 });
      assert.equal(res.status, 0, `${cc} failed compiling ${kitSources[i]}:\n${res.stderr}`);
    }

    const link = spawnSync(cc, ['-o', outBin, ...objs, '-lm'], { encoding: 'utf8', maxBuffer: 1 << 24 });
    assert.equal(link.status, 0, `${cc} link failed:\n${link.stderr}`);

    const runDir = join(work, 'run');
    const run = spawnSync(outBin, [runDir], { encoding: 'utf8', maxBuffer: 1 << 24 });
    assert.equal(run.status, 0, `${outBin} failed:\n${run.stdout}\n${run.stderr}`);
    assert.match(run.stdout, /handheld tests passed/);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('NES C kit hosts compile cleanly with desktop mock SDKs and pass picture, buttons, resampled sound, save and setup checks', () => {
  const work = join(LOCAL, 'tmp', `launcher-handhelds-nes-c-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const outBin = join(work, process.platform === 'win32' ? 'test_handhelds_nes.exe' : 'test_handhelds_nes');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    const strictSources = [
      join(LAUNCHER_DIR, 'test_handhelds_nes.c'),
      join(LAUNCHER_DIR, 'handhelds', 'handheld_core.c'),
      join(LAUNCHER_DIR, 'handhelds', 'mock_sdk', 'dp_mock_handheld.c'),
      join(LAUNCHER_DIR, 'host', 'vita.c'),
      join(LAUNCHER_DIR, 'host', 'psp.c'),
      join(LAUNCHER_DIR, 'host', '3ds.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'theme.c'),
    ];
    const nesKit = cKit('nes');
    const kitSources = [
      ...nesKit.sources.filter(f => !f.endsWith('libc.c')),
      join(REPO, 'kit', 'c', 'host.c'),
    ];
    const includes = [
      '-I', LAUNCHER_DIR,
      '-I', join(LAUNCHER_DIR, 'handhelds', 'mock_sdk'),
      '-I', join(LAUNCHER_DIR, 'handhelds', 'mock_sdk', 'vita'),
      '-I', join(LAUNCHER_DIR, 'handhelds', 'mock_sdk', 'psp'),
      '-I', join(LAUNCHER_DIR, 'handhelds', 'mock_sdk', '3ds'),
      ...nesKit.folders.flatMap(f => ['-I', f]),
    ];
    const consoleDefines = ['-DDP_HH_CONSOLE_GBA=0', '-DDP_HH_CONSOLE_ID=nes', '-DDP_HH_EXT=nes', '-DDP_HH_SOUND_RATE=48000'];

    const objs = [];
    for (let i = 0; i < strictSources.length; i++) {
      const obj = join(work, `strict_${i}.o`);
      objs.push(obj);
      const res = spawnSync(cc, [
        '-std=c11', '-O2', ...COMPUTER_FLAGS,
        '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
        ...stackFlag,
        ...consoleDefines,
        '-DDP_HANDHELD_MOCK', '-DDP_TEST_FAT32_SWAP',
        ...includes, '-c', strictSources[i], '-o', obj,
      ], { encoding: 'utf8', maxBuffer: 1 << 24 });
      assert.equal(res.status, 0, `${cc} failed compiling ${strictSources[i]}:\n${res.stderr}`);
      assert.equal((res.stderr || '').trim(), '', `warnings compiling ${strictSources[i]}:\n${res.stderr}`);
    }
    for (let i = 0; i < kitSources.length; i++) {
      const obj = join(work, `kit_${i}.o`);
      objs.push(obj);
      const res = spawnSync(cc, [
        '-std=c11', '-O2', '-fwrapv', ...COMPUTER_FLAGS,
        '-Wall', '-Wextra', '-Wno-unused-parameter',
        ...stackFlag,
        '-DDP_TEST_FAT32_SWAP',
        ...includes, '-c', kitSources[i], '-o', obj,
      ], { encoding: 'utf8', maxBuffer: 1 << 24 });
      assert.equal(res.status, 0, `${cc} failed compiling ${kitSources[i]}:\n${res.stderr}`);
      assert.equal((res.stderr || '').trim(), '', `warnings compiling ${kitSources[i]}:\n${res.stderr}`);
    }

    const link = spawnSync(cc, ['-o', outBin, ...objs, '-lm'], { encoding: 'utf8', maxBuffer: 1 << 24 });
    assert.equal(link.status, 0, `${cc} link failed:\n${link.stderr}`);

    const runDir = join(work, 'run');
    const run = spawnSync(outBin, [runDir], { encoding: 'utf8', maxBuffer: 1 << 24 });
    assert.equal(run.status, 0, `${outBin} failed:\n${run.stdout}\n${run.stderr}`);
    assert.match(run.stdout, /handheld NES tests passed/);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});

test('Handheld metadata codegen, SFO/PBP/VPK/3DSX packagers and verifiers behave cleanly', async () => {
  const tid = vitaTitleId('sonic-battle');
  assert.match(tid, /^DPGM\d{5}$/);
  assert.equal(vitaTitleId('sonic-battle'), tid);
  assert.notEqual(vitaTitleId('sonic-advance-3'), tid);

  const sfoBuf = buildParamSfo({ TITLE_ID: tid, TITLE: 'Sonic Battle', CATEGORY: 'gd', ATTRIBUTE: 0 });
  const parsedSfo = parseParamSfo(sfoBuf);
  assert.equal(parsedSfo.TITLE_ID, tid);
  assert.equal(parsedSfo.TITLE, 'Sonic Battle');
  assert.equal(parsedSfo.CATEGORY, 'gd');
  assert.equal(parsedSfo.ATTRIBUTE, 0);

  const icon = makeHandheldIconPng(128, 128);
  assert.equal(icon.subarray(0, 4).toString('hex'), '89504e47');

  const work = join(LOCAL, 'tmp', `launcher-handhelds-pkg-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const genDir = join(work, 'gen');
    const plan = await generateHandheldSources('sonic-battle', 'vita', genDir);
    assert.equal(plan.meta.gameId, 'sonic-battle');
    assert.equal(plan.meta.consoleId, 'gba');
    assert.ok(plan.defines.includes('-DDP_HH_CONSOLE_GBA=1'));
    assert.ok(plan.gameSources.length > 0 && plan.kitSources.length > 0);

    // NES direct-C games build too, with the plain-kit compile path and .nes extension.
    const nesPlan = await generateHandheldSources('ghosts-n-goblins', 'vita', join(work, 'gen-nes'));
    assert.equal(nesPlan.meta.gameId, 'ghosts-n-goblins');
    assert.equal(nesPlan.meta.consoleId, 'nes');
    assert.equal(nesPlan.meta.screenWidth, 256);
    assert.equal(nesPlan.meta.screenHeight, 240);
    assert.ok(nesPlan.defines.includes('-DDP_HH_CONSOLE_GBA=0'));
    assert.ok(nesPlan.defines.includes('-DDP_HH_CONSOLE_ID=nes'));
    assert.ok(nesPlan.defines.includes('-DDP_HH_EXT=nes'));
    assert.ok(nesPlan.kitSources.some(f => f.endsWith(join('kit', 'nes', 'c', 'nes.c'))));
    assert.ok(nesPlan.gameSources.some(f => f.endsWith(join('ghosts-n-goblins', 'c', 'src', 'main.c'))));

    // A console with no handheld path yet is still refused, naming the ones that work.
    await assert.rejects(() => generateHandheldSources('the-sims', 'vita', genDir), /targets ps2;.*Game Boy Advance \(gba\) and NES \(nes\).*sonic-battle and mega-man/);
    // Games with console-fixed addresses are refused too, naming a direct-C game that does build.
    const twinsGame = 'sonic-advance';
    await assert.rejects(() => generateHandheldSources(twinsGame, 'vita', genDir), /console-fixed addresses.*sonic-battle/);

    // Verify .vpk checks
    const vpkPath = join(work, 'test.vpk');
    const fakeSelf = Buffer.concat([Buffer.from('SCE\0', 'ascii'), Buffer.alloc(32)]);
    writeSimpleZip([
      { name: 'eboot.bin', data: fakeSelf },
      { name: 'sce_sys/param.sfo', data: sfoBuf },
      { name: 'sce_sys/icon0.png', data: icon },
    ], vpkPath);
    const vpkInfo = verifyVpk(vpkPath, tid);
    assert.equal(vpkInfo.titleId, tid);
    assert.throws(() => verifyVpk(vpkPath, 'DPGM00000'), /Unexpected Vita TITLE_ID/);

    // Verify EBOOT.PBP checks
    const pbpPath = join(work, 'EBOOT.PBP');
    const fakeMipsElf = Buffer.alloc(64);
    fakeMipsElf[0] = 0x7f; fakeMipsElf[1] = 0x45; fakeMipsElf[2] = 0x4c; fakeMipsElf[3] = 0x46;
    fakeMipsElf[4] = 1; fakeMipsElf[5] = 1;
    fakeMipsElf.writeUInt16LE(8, 18); // EM_MIPS
    writeFileSync(pbpPath, buildPbpBuffer({
      paramSfo: buildParamSfo({ TITLE: 'Sonic Battle', CATEGORY: 'MG', BOOTABLE: 1 }),
      icon0Png: makeHandheldIconPng(144, 80),
      elfBuf: fakeMipsElf,
    }));
    const pbpInfo = verifyPbp(pbpPath);
    assert.equal(pbpInfo.category, 'MG');

    // Verify 3DS .3dsx + .smdh checks
    const dsxPath = join(work, 'game.3dsx');
    const smdhPath = join(work, 'game.smdh');
    writeFileSync(dsxPath, Buffer.concat([Buffer.from('3DSX', 'ascii'), Buffer.alloc(48)]));
    writeFileSync(smdhPath, Buffer.concat([Buffer.from('SMDH', 'ascii'), Buffer.alloc(0x36C0 - 4)]));
    const ctrInfo = verify3dsx(dsxPath, smdhPath);
    assert.equal(ctrInfo.smdhBytes, 0x36C0);
    writeFileSync(smdhPath, Buffer.from('BAD!'));
    assert.throws(() => verify3dsx(dsxPath, smdhPath), /Invalid 3DS \.smdh/);
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});
