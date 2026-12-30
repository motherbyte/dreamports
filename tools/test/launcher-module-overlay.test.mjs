// Launcher native 1280x760 overlay UIs and Inspect ViewBar rendering and sanitizer tests.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { LAUNCHER_DIR, launcherNetLibs } from '../lib/c.mjs';
import { LOCAL } from '../lib/paths.mjs';
import { compileShared, runCompile } from './launcher-shared.mjs';

test('launcher overlay UIs and Inspect ViewBar render at native 1280x760 with Monocraft, hover, scroll, and zero leaks', () => {
  const work = join(LOCAL, 'tmp', `launcher-overlay-native-${process.pid}`);
  rmSync(work, { recursive: true, force: true });
  mkdirSync(work, { recursive: true });
  try {
    const cc = process.env.CC || (process.platform === 'win32' ? 'gcc' : 'cc');
    const stackFlag = (process.platform !== 'darwin' && (/gcc/i.test(cc) || (process.platform === 'linux' && cc === 'cc')))
      ? ['-Wstack-usage=32768']
      : [];
    const libs = [
      '-lm',
      ...(process.platform === 'linux' ? ['-ldl', '-lpthread'] : process.platform === 'darwin' ? ['-lpthread'] : []),
      ...(process.platform === 'win32' ? ['-lbcrypt'] : []),
    ];
    const srcs = [
      join(LAUNCHER_DIR, 'test_overlay_native.c'),
      join(LAUNCHER_DIR, 'catalog.c'),
      join(LAUNCHER_DIR, 'catalog_ui.c'),
      join(LAUNCHER_DIR, 'osk_ui.c'),
      join(LAUNCHER_DIR, 'video.c'),
      join(LAUNCHER_DIR, 'h264.c'),
      join(LAUNCHER_DIR, 'labels_bg.c'),
      join(LAUNCHER_DIR, 'label_scenes.c'),
      join(LAUNCHER_DIR, 'settings_ui.c'),
      join(LAUNCHER_DIR, 'about_ui.c'),
      join(LAUNCHER_DIR, 'profile_ui.c'),
      join(LAUNCHER_DIR, 'setup_ui.c'),
      join(LAUNCHER_DIR, 'controls.c'),
      join(LAUNCHER_DIR, 'controls_ui.c'),
      join(LAUNCHER_DIR, 'achievements.c'),
      join(LAUNCHER_DIR, 'achievements_ui.c'),
      join(LAUNCHER_DIR, 'downloads.c'),
      join(LAUNCHER_DIR, 'downloads_ui.c'),
      join(LAUNCHER_DIR, 'viewer.c'),
      join(LAUNCHER_DIR, 'viewer_ui.c'),
      join(LAUNCHER_DIR, 'report.c'),
      join(LAUNCHER_DIR, 'report_ui.c'),
      join(LAUNCHER_DIR, 'font.c'),
      join(LAUNCHER_DIR, 'ui_draw.c'),
      join(LAUNCHER_DIR, 'canvas.c'),
      join(LAUNCHER_DIR, 'media.c'),
      join(LAUNCHER_DIR, 'mark.c'),
      join(LAUNCHER_DIR, 'loader.c'),
      join(LAUNCHER_DIR, 'verify.c'),
      join(LAUNCHER_DIR, 'ed25519.c'),
      join(LAUNCHER_DIR, 'profile.c'),
      join(LAUNCHER_DIR, 'profile_archive.c'),
      join(LAUNCHER_DIR, 'copies.c'),
      join(LAUNCHER_DIR, 'disc_hash.c'),
      join(LAUNCHER_DIR, 'net.c'),
    ];
    const out = join(work, process.platform === 'win32' ? 'test_overlay_native.exe' : 'test_overlay_native');
    runCompile([
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
      ...stackFlag,
      '-I', LAUNCHER_DIR,
      '-o', out,
      ...srcs,
      join(LAUNCHER_DIR, 'theme.c'),
      ...launcherNetLibs(),
      ...libs,
    ]);
    const res = spawnSync(out, [], { encoding: 'utf8' });
    assert.equal(res.status, 0, `${out} failed:\n${res.stdout}\n${res.stderr}`);
    assert.ok(res.stdout.includes('overlay native 1280x760 tests passed'), res.stdout);

    if (process.platform !== 'win32') {
      const clangChk = spawnSync('clang', ['--version'], { encoding: 'utf8' });
      if (clangChk.status === 0) {
        const sanBin = join(work, 'test_overlay_native_san');
        const sanBuild = compileShared('clang', [
          '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
          '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
          '-I', LAUNCHER_DIR,
          '-o', sanBin,
          ...srcs,
          join(LAUNCHER_DIR, 'theme.c'),
          ...launcherNetLibs(),
          ...libs,
        ]);
        assert.equal(sanBuild.status, 0, `clang ASan+UBSan build failed:\n${sanBuild.stderr}`);
        const sanRun = spawnSync(sanBin, [], { encoding: 'utf8' });
        assert.equal(sanRun.status, 0, `clang ASan+UBSan run failed:\n${sanRun.stdout}\n${sanRun.stderr}`);
        assert.ok(sanRun.stdout.includes('overlay native 1280x760 tests passed'), sanRun.stdout);
      }
    }

    for (const f of ['settings_ui.c', 'about_ui.c', 'profile_ui.c', 'setup_ui.c', 'controls_ui.c', 'achievements_ui.c', 'downloads_ui.c', 'viewer_ui.c', 'report_ui.c', 'pause_ui.c']) {
      const s = readFileSync(join(LAUNCHER_DIR, f), 'utf8');
      assert.equal(s.includes('FONT5X7'), false, `${f} must not use legacy 5x7 font`);
    }
  } finally {
    rmSync(work, { recursive: true, force: true });
  }
});
